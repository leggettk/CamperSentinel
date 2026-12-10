
#include "esp_log.h"
#include "esp_system.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "VEBusProtocolChecks.h"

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

    while (true)
    {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
