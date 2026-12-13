
#pragma once

#include <stdint.h>
#include <stddef.h>
#include <atomic>

#include "esp_err.h"
#include "usb/cdc_acm_host.h"

#include "freertos/FreeRTOS.h"
#include "freertos/stream_buffer.h"

class MK3Transport
{
public:

    static constexpr uint16_t VID = 0x0403;
    static constexpr uint16_t PID = 0x6015;

    static constexpr uint32_t BAUD_RATE = 2400;

    static constexpr size_t RX_BUFFER_SIZE = 512;
    static constexpr size_t TX_BUFFER_SIZE = 256;

    static constexpr uint32_t CONNECT_TIMEOUT_MS = 1000;
    static constexpr uint32_t TX_TIMEOUT_MS = 1000;

    static esp_err_t begin();

    static esp_err_t connect();

    static void disconnect();

    static bool isConnected();
    static bool hasReceiveError();
    static esp_err_t send(
        const uint8_t* data,
        size_t length
    );

    static size_t available();

    static size_t read(
        uint8_t* buffer,
        size_t length
    );

private:

    static cdc_acm_dev_hdl_t deviceHandle;

    static StreamBufferHandle_t rxBuffer;

    static bool initialized;

    static std::atomic<bool> connected;
    static std::atomic<bool> disconnectPending;
    static std::atomic<bool> rxOverflow;

    static bool dataCallback(
        const uint8_t* data,
        size_t length,
        void* userArg
    );

    static void eventCallback(
        const cdc_acm_host_dev_event_data_t* event,
        void* userArg
    );
};
