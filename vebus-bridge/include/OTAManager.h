#pragma once

#include <stdint.h>
#include <stddef.h>
#include <atomic>

#include "esp_err.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"

class OTAManager
{
public:

    static esp_err_t begin();

    static bool isInitialized();

    static esp_err_t startUpdate(
        size_t firmwareSize
    );

    static esp_err_t write(
        const uint8_t* data,
        size_t length
    );

    static esp_err_t finishUpdate();

    static void abortUpdate();

    static bool isUpdating();

    static size_t getBytesWritten();

    static size_t getFirmwareSize();

private:

    static std::atomic<bool> initialized;

    static std::atomic<bool> updating;

    static esp_ota_handle_t otaHandle;

    static const esp_partition_t* updatePartition;

    static size_t bytesWritten;

    static size_t firmwareSize;
};