#pragma once

#include <stdint.h>
#include <stddef.h>

#include "esp_err.h"

#include "VEBusTypes.h"
#include "VEBusProtocol.h"
#include "MK3Transport.h"

class VEBusMonitor
{
public:

    static constexpr uint32_t POLL_INTERVAL_MS = 2000;

    static constexpr uint32_t REQUEST_TIMEOUT_MS = 1000;

    static constexpr uint32_t TELEMETRY_TIMEOUT_MS = 6000;

    static constexpr uint32_t MAX_CONSECUTIVE_FAILURES = 3;

    static esp_err_t begin();

    static void update();

    static bool pollDC();

    static bool pollAC();

    static bool isConnected();

    static const VEBusTelemetry& getTelemetry();

    // Communication recovery interface.

    static bool isRecoveryRequested();

    static void resetCommunicationState();

    static uint32_t getConsecutiveDCFailures();

    static uint32_t getConsecutiveACFailures();

private:

    static VEBusTelemetry telemetry;

    static bool initialized;

    static uint32_t lastPollMs;

    static uint32_t consecutiveDCFailures;

    static uint32_t consecutiveACFailures;

    static bool recoveryRequested;

    static uint32_t getTimeMs();

    static bool requestInfo(
        uint8_t requestType,
        uint8_t expectedPhase,
        uint8_t* response,
        size_t responseCapacity,
        size_t& responseLength
    );

    static void invalidateStaleTelemetry();

    static void invalidateAllTelemetry();

    static void evaluatePollingResults(
        bool dcSuccess,
        bool acSuccess
    );

    static void printDC();

    static void printAC();
};