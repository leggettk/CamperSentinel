
#include "USBHost.h"

#include "esp_log.h"
#include "esp_intr_alloc.h"
#include "usb/usb_host.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char* TAG = "USBHost";

bool USBHost::initialized = false;

esp_err_t USBHost::begin()
{
    if (initialized)
    {
        return ESP_OK;
    }

    ESP_LOGI(TAG, "Initializing USB host controller");

    usb_host_config_t config = {};

    config.skip_phy_setup = false;
    config.intr_flags = ESP_INTR_FLAG_LEVEL1;

    esp_err_t result = usb_host_install(&config);

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "USB host installation failed: %s",
                 esp_err_to_name(result));

        return result;
    }

    BaseType_t taskResult = xTaskCreate(
        eventTask,
        "usb_host_events",
        4096,
        nullptr,
        5,
        nullptr
    );

    if (taskResult != pdPASS)
    {
        ESP_LOGE(TAG, "Failed to create USB host event task");

        usb_host_uninstall();

        return ESP_ERR_NO_MEM;
    }

    initialized = true;

    ESP_LOGI(TAG, "USB host controller initialized");

    return ESP_OK;
}

bool USBHost::isInitialized()
{
    return initialized;
}

void USBHost::eventTask(void* arg)
{
    (void)arg;

    ESP_LOGI(TAG, "USB host event task started");

    while (true)
    {
        uint32_t eventFlags = 0;

        esp_err_t result = usb_host_lib_handle_events(
            portMAX_DELAY,
            &eventFlags
        );

        if (result != ESP_OK)
        {
            ESP_LOGE(TAG, "USB host event error: %s",
                     esp_err_to_name(result));

            vTaskDelay(pdMS_TO_TICKS(100));

            continue;
        }

        if (eventFlags & USB_HOST_LIB_EVENT_FLAGS_NO_CLIENTS)
        {
            ESP_LOGI(TAG, "No registered USB clients");

            usb_host_device_free_all();
        }

        if (eventFlags & USB_HOST_LIB_EVENT_FLAGS_ALL_FREE)
        {
            ESP_LOGI(TAG, "All USB devices released");
        }
    }
}
