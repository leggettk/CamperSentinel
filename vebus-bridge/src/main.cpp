
#include "esp_log.h"
#include "esp_system.h"
#include "USBHost.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "VEBusProtocolChecks.h"

#include "MK3Transport.h"
#include "MK3TransportChecks.h"
#include "VEBusMonitor.h"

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
esp_err_t monitorResult = VEBusMonitor::begin();

if (monitorResult != ESP_OK)
{
    ESP_LOGE(TAG, "VE.Bus monitor initialization failed: %s",
             esp_err_to_name(monitorResult));

    return;
}

ESP_LOGI(TAG, "Attempting MK3 connection");

esp_err_t connectResult = MK3Transport::connect();

if (connectResult == ESP_OK)
{
    vTaskDelay(pdMS_TO_TICKS(500));

    if (MK3TransportChecks::run())
    {
        ESP_LOGI(TAG, "MK3 communication verified!");

        vTaskDelay(pdMS_TO_TICKS(250));

        ESP_LOGI(TAG, "Requesting DC telemetry");

        bool dcSuccess = VEBusMonitor::pollDC();

        vTaskDelay(pdMS_TO_TICKS(250));

        ESP_LOGI(TAG, "Requesting AC telemetry");

        bool acSuccess = VEBusMonitor::pollAC();

        ESP_LOGI(TAG, "========== Telemetry Test ==========");

        ESP_LOGI(TAG, "DC telemetry: %s",
                 dcSuccess ? "PASSED" : "FAILED");

        ESP_LOGI(TAG, "AC telemetry: %s",
                 acSuccess ? "PASSED" : "FAILED");

        ESP_LOGI(TAG, "====================================");
    }
    else
    {
        ESP_LOGE(TAG, "MK3 communication test failed");
    }

    MK3Transport::disconnect();
}
else
{
    ESP_LOGW(TAG, "MK3 connection failed: %s",
             esp_err_to_name(connectResult));
}


    while (true)
    {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
