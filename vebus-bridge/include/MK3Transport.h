
#pragma once

#include <stdint.h>
#include <stddef.h>

#include "esp_err.h"
#include "usb/cdc_acm_host.h"

class MK3Transport
{
public:

    static constexpr uint16_t VID = 0x0403;
    static constexpr uint16_t PID = 0x6015;

    static constexpr uint32_t BAUD_RATE = 2400;

    static constexpr size_t RX_BUFFER_SIZE = 512;
    static constexpr size_t TX_BUFFER_SIZE = 256;

    static esp_err_t begin();

    static esp_err_t connect();

    static void disconnect();

    static bool isConnected();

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

    static bool initialized;
};
