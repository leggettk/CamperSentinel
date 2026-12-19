#pragma once

#include <stdint.h>
#include <atomic>

#include "esp_err.h"
#include "esp_ota_ops.h"

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

class RollbackManager
{
public:
    static constexpr uint32_t MIN_UPTIME_MS =
        30000;

    static constexpr uint32_t VERIFY_TIMEOUT_MS =
        300000;

    static esp_err_t begin();

    static void update();

    static bool isInitialized();

    static bool isPendingVerification();

    static bool isRecoveryRequired();

    static bool canConfirm();

    static uint32_t getRemainingTimeMs();

    static esp_err_t confirmFirmware();

private:
    static std::atomic<bool> initialized;

    static std::atomic<bool> pendingVerification;

    static std::atomic<bool> recoveryRequired;

    static uint32_t verificationStartMs;

    static SemaphoreHandle_t verificationMutex;

    static uint32_t getTimeMs();
};