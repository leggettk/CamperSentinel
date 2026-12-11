
#include "MK3Transport.h"
#include "USBHost.h"

#include "esp_log.h"
#include "usb/vcp_ftdi.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char* TAG = "MK3Transport";

bool MK3Transport::initialized = false;

cdc_acm_dev_hdl_t MK3Transport::deviceHandle = nullptr;

esp_err_t MK3Transport::begin()
{
    if (initialized)
    {
        return ESP_OK;
    }

    if (!USBHost::isInitialized())
    {
        ESP_LOGE(TAG, "USB host is not initialized");

        return ESP_ERR_INVALID_STATE;
    }

    ESP_LOGI(TAG, "Initializing CDC-ACM driver");

    cdc_acm_host_driver_config_t config = {};

    config.driver_task_stack_size = 4096;
    config.driver_task_priority = 6;
    config.xCoreID = tskNO_AFFINITY;
    config.new_dev_cb = nullptr;

    esp_err_t result = cdc_acm_host_install(&config);

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "CDC-ACM installation failed: %s",
                 esp_err_to_name(result));

        return result;
    }

    initialized = true;

    ESP_LOGI(TAG, "CDC-ACM driver initialized");

    ESP_LOGI(TAG, "Target MK3 VID: 0x%04X PID: 0x%04X",
             VID, PID);

    return ESP_OK;
}
