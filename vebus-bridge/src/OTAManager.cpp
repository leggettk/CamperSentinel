#include "OTAManager.h"

#include "esp_log.h"
#include "esp_app_desc.h"

static const char* TAG = "OTAManager";

std::atomic<bool> OTAManager::initialized{false};

std::atomic<bool> OTAManager::updating{false};

esp_ota_handle_t OTAManager::otaHandle = 0;

const esp_partition_t*
    OTAManager::updatePartition = nullptr;

size_t OTAManager::bytesWritten = 0;

size_t OTAManager::firmwareSize = 0;

esp_err_t OTAManager::begin()
{
    if (initialized)
    {
        return ESP_OK;
    }

    const esp_partition_t* running =
        esp_ota_get_running_partition();

    const esp_partition_t* next =
        esp_ota_get_next_update_partition(nullptr);

    if (running == nullptr || next == nullptr)
    {
        ESP_LOGE(TAG, "OTA partitions unavailable");

        return ESP_ERR_NOT_FOUND;
    }

    if (running->address == next->address)
    {
        ESP_LOGE(TAG, "Invalid OTA partition layout");

        return ESP_ERR_INVALID_STATE;
    }

    const esp_app_desc_t* app =
        esp_app_get_description();

    ESP_LOGI(TAG, "========== OTA Information ==========");

    ESP_LOGI(TAG, "Project: %s", app->project_name);

    ESP_LOGI(TAG, "Firmware version: %s", app->version);

    ESP_LOGI(TAG, "Build date: %s %s",
             app->date,
             app->time);

    ESP_LOGI(TAG, "ESP-IDF version: %s",
             app->idf_ver);

    ESP_LOGI(TAG, "Running partition: %s",
             running->label);

    ESP_LOGI(TAG, "Running address: 0x%08lx",
             static_cast<unsigned long>(
                 running->address));

    ESP_LOGI(TAG, "Next OTA partition: %s",
             next->label);

    ESP_LOGI(TAG, "Next OTA address: 0x%08lx",
             static_cast<unsigned long>(
                 next->address));

    ESP_LOGI(TAG, "Maximum firmware size: %lu bytes",
             static_cast<unsigned long>(
                 next->size));

    ESP_LOGI(TAG, "=====================================");

    initialized = true;

    return ESP_OK;
}

bool OTAManager::isInitialized()
{
    return initialized.load();
}

bool OTAManager::isUpdating()
{
    return updating.load();
}

size_t OTAManager::getBytesWritten()
{
    return bytesWritten;
}

size_t OTAManager::getFirmwareSize()
{
    return firmwareSize;
}
esp_err_t OTAManager::startUpdate(
    size_t imageSize)
{
    if (!initialized || updating)
    {
        return ESP_ERR_INVALID_STATE;
    }

    if (imageSize == 0)
    {
        return ESP_ERR_INVALID_SIZE;
    }

    const esp_partition_t* running =
        esp_ota_get_running_partition();

    updatePartition =
        esp_ota_get_next_update_partition(nullptr);

    if (running == nullptr ||
        updatePartition == nullptr)
    {
        return ESP_ERR_NOT_FOUND;
    }

    if (running->address == updatePartition->address)
    {
        return ESP_ERR_INVALID_STATE;
    }

    if (imageSize > updatePartition->size)
    {
        ESP_LOGE(TAG, "Firmware exceeds partition size");

        return ESP_ERR_INVALID_SIZE;
    }

    bytesWritten = 0;
    firmwareSize = imageSize;

    ESP_LOGI(TAG, "========== Starting OTA ==========");

    ESP_LOGI(TAG, "Target partition: %s",
             updatePartition->label);

    ESP_LOGI(TAG, "Firmware size: %lu bytes",
             static_cast<unsigned long>(firmwareSize));

    esp_err_t result = esp_ota_begin(
        updatePartition,
        firmwareSize,
        &otaHandle
    );

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "OTA begin failed: %s",
                 esp_err_to_name(result));

        updatePartition = nullptr;
        otaHandle = 0;
        firmwareSize = 0;

        return result;
    }

    updating = true;

    ESP_LOGI(TAG, "OTA partition ready");

    return ESP_OK;
}
esp_err_t OTAManager::write(
    const uint8_t* data,
    size_t length)
{
    if (!updating)
    {
        return ESP_ERR_INVALID_STATE;
    }

    if (data == nullptr || length == 0)
    {
        return ESP_ERR_INVALID_ARG;
    }

    if (length > firmwareSize - bytesWritten)
    {
        ESP_LOGE(TAG, "Firmware size exceeded");

        abortUpdate();

        return ESP_ERR_INVALID_SIZE;
    }

    size_t previousPercent =
        (bytesWritten * 100) / firmwareSize;

    esp_err_t result = esp_ota_write(
        otaHandle,
        data,
        length
    );

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "OTA write failed: %s",
                 esp_err_to_name(result));

        abortUpdate();

        return result;
    }

    bytesWritten += length;

    size_t percent =
        (bytesWritten * 100) / firmwareSize;

    if ((percent / 10) != (previousPercent / 10))
    {
        ESP_LOGI(
            TAG,
            "OTA progress: %lu%% (%lu / %lu bytes)",
            static_cast<unsigned long>(percent),
            static_cast<unsigned long>(bytesWritten),
            static_cast<unsigned long>(firmwareSize)
        );
    }

    return ESP_OK;
}
esp_err_t OTAManager::finishUpdate()
{
    if (!updating)
    {
        return ESP_ERR_INVALID_STATE;
    }

    if (bytesWritten != firmwareSize)
    {
        ESP_LOGE(TAG, "Incomplete firmware upload");

        abortUpdate();

        return ESP_ERR_INVALID_SIZE;
    }

    ESP_LOGI(TAG, "Validating firmware image");

    esp_err_t result = esp_ota_end(otaHandle);

    // esp_ota_end releases the OTA handle.
    otaHandle = 0;
    updating = false;

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "Firmware validation failed: %s",
                 esp_err_to_name(result));

        updatePartition = nullptr;

        return result;
    }

    ESP_LOGI(TAG, "Firmware validation successful");

    result = esp_ota_set_boot_partition(
        updatePartition
    );

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "Boot partition selection failed: %s",
                 esp_err_to_name(result));

        updatePartition = nullptr;

        return result;
    }

    ESP_LOGI(TAG, "Next boot partition: %s",
             updatePartition->label);

    ESP_LOGI(TAG, "OTA update completed successfully");

    ESP_LOGI(TAG, "Restart required");

    updatePartition = nullptr;

    return ESP_OK;
}
void OTAManager::abortUpdate()
{
    if (updating)
    {
        esp_err_t result = esp_ota_abort(otaHandle);

        if (result != ESP_OK)
        {
            ESP_LOGW(TAG, "OTA abort returned: %s",
                     esp_err_to_name(result));
        }

        ESP_LOGW(TAG, "OTA update aborted");
    }

    otaHandle = 0;
    updating = false;
    updatePartition = nullptr;
    bytesWritten = 0;
    firmwareSize = 0;
}