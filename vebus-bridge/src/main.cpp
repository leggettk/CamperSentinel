
#include "esp_log.h"
#include "esp_system.h"
#include "USBHost.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "VEBusProtocolChecks.h"

#include "MK3Transport.h"

static const char* TAG = "VEBusBridge";

extern "C" void app_main(void)
{
    ESP_LOGI(TAG, "================================");
    ESP_LOGI(TAG, "Camper Sentinel");
    ESP_LOGI(TAG, "VE.Bus Bridge");
    ESP_LOGI(TAG, "Firmware version: 0.1.0");
    ESP_LOGI(TAG, "================================");

    ESP_LOGI(TAG, "Free heap: %lu bytes",
             static_cast<unsigned long>(
                 esp_get_free_heap_size()
             ));

    const bool testsPassed =
        VEBusProtocolChecks::run();

    if (!testsPassed)
    {
        ESP_LOGE(TAG, "Protocol self-tests FAILED");
        ESP_LOGE(TAG, "Bridge initialization halted");
        return;
    }

    ESP_LOGI(TAG, "All protocol self-tests passed");
    ESP_LOGI(TAG, "VE.Bus Bridge ready");


esp_err_t usbResult = USBHost::begin();

if (usbResult != ESP_OK)
{
    ESP_LOGE(TAG, "USB host initialization failed: %s",
             esp_err_to_name(usbResult));

    return;
}

esp_err_t mk3Result = MK3Transport::begin();

if (mk3Result != ESP_OK)
{
    ESP_LOGE(TAG, "MK3 transport initialization failed: %s",
             esp_err_to_name(mk3Result));

    return;
}

    while (true)
    {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
