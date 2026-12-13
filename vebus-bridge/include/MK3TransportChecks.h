
#pragma once

#include "MK3Transport.h"
#include "VEBusProtocol.h"

#include "esp_log.h"
#include "esp_timer.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

class MK3TransportChecks
{
public:

    static bool run()
    {
        static const char* TAG = "MK3Test";

        ESP_LOGI(TAG, "Starting MK3 communication test");

        if (!MK3Transport::isConnected())
        {
            ESP_LOGE(TAG, "MK3 is not connected");

            return false;
        }

        const uint8_t request[] = {
            0x02, 0xFF, 0x56, 0xA9
        };

        uint8_t response[64] = {};

        size_t received = 0;


uint8_t discard[64];

size_t discarded = 0;

while (MK3Transport::available() > 0)
{
    size_t count = MK3Transport::read(
        discard,
        sizeof(discard)
    );

    if (count == 0)
    {
        break;
    }

    discarded += count;
}

ESP_LOGI(TAG, "Discarded %u pending RX bytes",
         static_cast<unsigned>(discarded));

        ESP_LOGI(TAG, "Sending MK3 version request");

        ESP_LOG_BUFFER_HEX(TAG, request, sizeof(request));

        esp_err_t result = MK3Transport::send(
            request,
            sizeof(request)
        );

        if (result != ESP_OK)
        {
            ESP_LOGE(TAG, "Version request failed: %s",
                     esp_err_to_name(result));

            return false;
        }

        const int64_t startTime = esp_timer_get_time();

        while ((esp_timer_get_time() - startTime) < 2000000)
        {
            if (!MK3Transport::isConnected() ||
                MK3Transport::hasReceiveError())
            {
                ESP_LOGE(TAG, "MK3 communication interrupted");

                return false;
            }

            received += MK3Transport::read(
                response + received,
                sizeof(response) - received
            );

            if (received >= 1)
            {
                size_t expectedLength = response[0] + 2;

                if (response[0] < 2 ||
                    expectedLength > sizeof(response))
                {
                    ESP_LOGE(TAG, "Invalid response length");

                    return false;
                }

                if (received >= expectedLength)
                {
                    ESP_LOGI(TAG, "MK3 response received");

                    ESP_LOG_BUFFER_HEX(
                        TAG,
                        response,
                        expectedLength
                    );

                    if (!VEBusProtocol::validateFrame(
                            response,
                            expectedLength))
                    {
                        ESP_LOGE(TAG, "Invalid response frame");

                        return false;
                    }

                    if (response[1] != 0xFF ||
                        response[2] != 0x56)
                    {
                        ESP_LOGE(TAG, "Unexpected response type");

                        return false;
                    }

                    ESP_LOGI(TAG, "MK3 version test PASSED");

                    return true;
                }
            }

            vTaskDelay(pdMS_TO_TICKS(10));
        }

        ESP_LOGE(TAG, "MK3 response timeout");

        return false;
    }
};
