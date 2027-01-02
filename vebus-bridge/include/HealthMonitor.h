#pragma once

#include <cstddef>
#include <cstdint>

#include "esp_system.h"
#include "WiFiManager.h"
#include "MK3Health.h"
#include "WebServer.h"
// ==================================================
// Runtime health snapshot
// ==================================================

struct HealthSnapshot
{
    // System information

    uint64_t uptimeSeconds = 0;

    esp_reset_reason_t resetReason =
        ESP_RST_UNKNOWN;

    // Internal heap

    size_t internalHeapTotal = 0;
    size_t internalHeapFree = 0;
    size_t internalHeapMinimum = 0;
    size_t internalHeapLargestBlock = 0;

    // External PSRAM heap

    size_t psramTotal = 0;
    size_t psramFree = 0;
    size_t psramMinimum = 0;
    size_t psramLargestBlock = 0;
    // Wi-Fi health

WiFiHealthSnapshot wifi{};
// MK3 lifetime communication statistics

MK3HealthSnapshot mk3{};

// Current VE.Bus communication health

bool vebusSnapshotValid = false;
bool vebusSnapshotFresh = false;

bool mk3Connected = false;
bool mk3RecoveryRequested = false;

uint32_t consecutiveDCFailures = 0;
uint32_t consecutiveACFailures = 0;
// HTTP server health

HTTPHealthSnapshot http{};
};

// ==================================================
// Runtime health monitor
// ==================================================

class HealthMonitor
{
public:

    static HealthSnapshot getSnapshot();

    static void logSnapshot();

    static const char* resetReasonToString(
        esp_reset_reason_t reason
    );
};