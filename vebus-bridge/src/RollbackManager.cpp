#include "RollbackManager.h"

#include "esp_log.h"
#include "esp_timer.h"

#include "WiFiManager.h"
#include "WebServer.h"

static const char* TAG = "RollbackManager";

std::atomic<bool>
    RollbackManager::initialized{false};

std::atomic<bool>
    RollbackManager::pendingVerification{false};

std::atomic<bool>
    RollbackManager::recoveryRequired{false};

SemaphoreHandle_t
    RollbackManager::verificationMutex = nullptr;

uint32_t
    RollbackManager::verificationStartMs = 0;


// ==================================================
// System time
// ==================================================

uint32_t RollbackManager::getTimeMs()
{
    return static_cast<uint32_t>(
        esp_timer_get_time() / 1000
    );
}


// ==================================================
// Initialization
// ==================================================

esp_err_t RollbackManager::begin()
{
    if (initialized.load())
    {
        return ESP_OK;
    }

    if (verificationMutex == nullptr)
    {
        verificationMutex =
            xSemaphoreCreateMutex();

        if (verificationMutex == nullptr)
        {
            return ESP_ERR_NO_MEM;
        }
    }

    pendingVerification.store(false);
    recoveryRequired.store(false);

    const esp_partition_t* running =
        esp_ota_get_running_partition();

    if (running == nullptr)
    {
        ESP_LOGE(
            TAG,
            "Unable to identify running partition"
        );

        return ESP_ERR_NOT_FOUND;
    }

    ESP_LOGI(
        TAG,
        "Running partition: %s",
        running->label
    );

    esp_ota_img_states_t state;

    esp_err_t result =
        esp_ota_get_state_partition(
            running,
            &state
        );

    if (result == ESP_ERR_NOT_FOUND)
    {
        ESP_LOGI(
            TAG,
            "No OTA verification state found"
        );

        initialized.store(true);

        return ESP_OK;
    }

    if (result != ESP_OK)
    {
        ESP_LOGE(
            TAG,
            "Unable to read OTA state: %s",
            esp_err_to_name(result)
        );

        return result;
    }

    ESP_LOGI(
        TAG,
        "OTA image state: %d",
        static_cast<int>(state)
    );

    if (state == ESP_OTA_IMG_PENDING_VERIFY)
    {
        verificationStartMs = getTimeMs();

        pendingVerification.store(true);

        ESP_LOGW(
            TAG,
            "New firmware awaiting verification"
        );

        ESP_LOGW(
            TAG,
            "Confirmation timeout: %lu seconds",
            static_cast<unsigned long>(
                VERIFY_TIMEOUT_MS / 1000
            )
        );

        ESP_LOGI(
            TAG,
            "Rollback image available: %s",
            esp_ota_check_rollback_is_possible()
                ? "YES"
                : "NO"
        );
    }
    else
    {
        ESP_LOGI(
            TAG,
            "Firmware does not require verification"
        );
    }

    initialized.store(true);

    return ESP_OK;
}


// ==================================================
// Manager status
// ==================================================

bool RollbackManager::isInitialized()
{
    return initialized.load();
}

bool RollbackManager::isPendingVerification()
{
    return pendingVerification.load();
}

bool RollbackManager::isRecoveryRequired()
{
    return recoveryRequired.load();
}


// ==================================================
// Verification countdown
// ==================================================

uint32_t RollbackManager::getRemainingTimeMs()
{
    if (!isPendingVerification() ||
        isRecoveryRequired())
    {
        return 0;
    }

    uint32_t elapsed =
        getTimeMs() - verificationStartMs;

    if (elapsed >= VERIFY_TIMEOUT_MS)
    {
        return 0;
    }

    return VERIFY_TIMEOUT_MS - elapsed;
}


// ==================================================
// Firmware confirmation eligibility
// ==================================================

bool RollbackManager::canConfirm()
{
    if (!isInitialized() ||
        !isPendingVerification() ||
        isRecoveryRequired())
    {
        return false;
    }

    uint32_t elapsed =
        getTimeMs() - verificationStartMs;

    if (elapsed < MIN_UPTIME_MS ||
        elapsed >= VERIFY_TIMEOUT_MS)
    {
        return false;
    }

    if (!WiFiManager::isConnected())
    {
        return false;
    }

    if (!WebServer::isRunning())
    {
        return false;
    }

    return true;
}


// ==================================================
// Confirm new firmware
// ==================================================

esp_err_t RollbackManager::confirmFirmware()
{
    if (!isInitialized() ||
        verificationMutex == nullptr)
    {
        return ESP_ERR_INVALID_STATE;
    }

    if (xSemaphoreTake(
            verificationMutex,
            pdMS_TO_TICKS(1000)) != pdTRUE)
    {
        return ESP_ERR_TIMEOUT;
    }

    // Recheck after acquiring the mutex.

    if (!canConfirm())
    {
        xSemaphoreGive(verificationMutex);

        return ESP_ERR_INVALID_STATE;
    }

    ESP_LOGI(TAG, "Confirming new firmware");

    esp_err_t result =
        esp_ota_mark_app_valid_cancel_rollback();

    if (result == ESP_OK)
    {
        pendingVerification.store(false);

        recoveryRequired.store(false);

        ESP_LOGI(
            TAG,
            "Firmware marked VALID"
        );

        ESP_LOGI(
            TAG,
            "Firmware verification complete"
        );
    }
    else
    {
        ESP_LOGE(
            TAG,
            "Firmware confirmation failed: %s",
            esp_err_to_name(result)
        );
    }

    xSemaphoreGive(verificationMutex);

    return result;
}


// ==================================================
// Automatic rollback monitoring
// ==================================================

void RollbackManager::update()
{
    if (!isInitialized() ||
        !isPendingVerification() ||
        isRecoveryRequired() ||
        verificationMutex == nullptr)
    {
        return;
    }

    if (getRemainingTimeMs() > 0)
    {
        return;
    }

    if (xSemaphoreTake(
            verificationMutex,
            pdMS_TO_TICKS(1000)) != pdTRUE)
    {
        return;
    }

    // Recheck after acquiring the mutex.

    if (!isPendingVerification() ||
        isRecoveryRequired() ||
        getRemainingTimeMs() > 0)
    {
        xSemaphoreGive(verificationMutex);

        return;
    }

    ESP_LOGE(
        TAG,
        "Firmware verification timed out"
    );

    ESP_LOGW(
        TAG,
        "Checking rollback availability"
    );

    if (esp_ota_check_rollback_is_possible())
    {
        ESP_LOGW(
            TAG,
            "Attempting firmware rollback"
        );

        esp_err_t result =
            esp_ota_mark_app_invalid_rollback_and_reboot();

        // A successful rollback does not return.

        ESP_LOGE(
            TAG,
            "Rollback failed: %s",
            esp_err_to_name(result)
        );
    }
    else
    {
        ESP_LOGE(
            TAG,
            "No valid rollback image available"
        );
    }

    // Preserve the pending verification state.
    // Prevent repeated automatic rollback attempts.

    recoveryRequired.store(true);

    xSemaphoreGive(verificationMutex);

    ESP_LOGE(
        TAG,
        "================================"
    );

    ESP_LOGE(
        TAG,
        "FIRMWARE RECOVERY REQUIRED"
    );

    ESP_LOGE(
        TAG,
        "Firmware verification not completed"
    );

    ESP_LOGE(
        TAG,
        "Automatic rollback unavailable"
    );

    ESP_LOGE(
        TAG,
        "USB firmware recovery may be required"
    );

    ESP_LOGE(
        TAG,
        "================================"
    );
}