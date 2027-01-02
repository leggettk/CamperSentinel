#include "HealthMonitor.h"
#include "VEBusMonitor.h"

#include <inttypes.h>

#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_log.h"

static const char* TAG = "HealthMonitor";

// ==================================================
// Collect runtime health snapshot
// ==================================================

HealthSnapshot HealthMonitor::getSnapshot()
{
    HealthSnapshot snapshot{};

    // System information

    snapshot.uptimeSeconds =
        static_cast<uint64_t>(
            esp_timer_get_time()
        ) / 1000000ULL;

    snapshot.resetReason = esp_reset_reason();

    // Internal byte-addressable heap

    constexpr uint32_t internalCaps =
        MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;

    snapshot.internalHeapTotal =
        heap_caps_get_total_size(internalCaps);

    snapshot.internalHeapFree =
        heap_caps_get_free_size(internalCaps);

    snapshot.internalHeapMinimum =
        heap_caps_get_minimum_free_size(internalCaps);

    snapshot.internalHeapLargestBlock =
        heap_caps_get_largest_free_block(internalCaps);

    // External PSRAM heap

    constexpr uint32_t psramCaps =
        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;

    snapshot.psramTotal =
        heap_caps_get_total_size(psramCaps);

    snapshot.psramFree =
        heap_caps_get_free_size(psramCaps);

    snapshot.psramMinimum =
        heap_caps_get_minimum_free_size(psramCaps);

    snapshot.psramLargestBlock =
    heap_caps_get_largest_free_block(psramCaps);

// Wi-Fi health

snapshot.wifi =
    WiFiManager::getHealthSnapshot();

// MK3 lifetime communication statistics

snapshot.mk3 =
    MK3Health::getSnapshot();

// Current VE.Bus communication health

VEBusSnapshot vebusSnapshot{};

if (VEBusMonitor::getSnapshot(vebusSnapshot))
{
    snapshot.vebusSnapshotValid = true;

    const uint32_t nowMs =
        static_cast<uint32_t>(
            esp_timer_get_time() / 1000
        );

    snapshot.vebusSnapshotFresh =
        (nowMs - vebusSnapshot.snapshotTimeMs) <
            VEBusMonitor::TELEMETRY_TIMEOUT_MS;

    if (snapshot.vebusSnapshotFresh)
    {
        snapshot.mk3Connected =
            vebusSnapshot.telemetry.mk3Connected;

        snapshot.mk3RecoveryRequested =
            vebusSnapshot.recoveryRequested;

        snapshot.consecutiveDCFailures =
            vebusSnapshot.consecutiveDCFailures;

        snapshot.consecutiveACFailures =
            vebusSnapshot.consecutiveACFailures;
    }
}
// HTTP server health

snapshot.http =
    WebServer::getHealthSnapshot();
return snapshot;
}
// ==================================================
// Convert reset reason to readable text
// ==================================================

const char* HealthMonitor::resetReasonToString(
    esp_reset_reason_t reason)
{
    switch (reason)
    {
        case ESP_RST_UNKNOWN:
            return "Unknown";

        case ESP_RST_POWERON:
            return "Power On";

        case ESP_RST_EXT:
            return "External Reset";

        case ESP_RST_SW:
            return "Software Reset";

        case ESP_RST_PANIC:
            return "Exception / Panic";

        case ESP_RST_INT_WDT:
            return "Interrupt Watchdog";

        case ESP_RST_TASK_WDT:
            return "Task Watchdog";

        case ESP_RST_WDT:
            return "Other Watchdog";

        case ESP_RST_DEEPSLEEP:
            return "Deep Sleep Wakeup";

        case ESP_RST_BROWNOUT:
            return "Brownout";

        case ESP_RST_SDIO:
            return "SDIO Reset";

        default:
            return "Unrecognized Reset Reason";
    }
}
// ==================================================
// Log runtime health snapshot
// ==================================================

void HealthMonitor::logSnapshot()
{
    const HealthSnapshot snapshot = getSnapshot();

    ESP_LOGI(TAG, "================================");
    ESP_LOGI(TAG, "Runtime Health Snapshot");
    ESP_LOGI(TAG, "================================");

    ESP_LOGI(
        TAG,
        "Uptime: %" PRIu64 " seconds",
        snapshot.uptimeSeconds
    );

    ESP_LOGI(
        TAG,
        "Reset reason: %s (%d)",
        resetReasonToString(snapshot.resetReason),
        static_cast<int>(snapshot.resetReason)
    );

    ESP_LOGI(TAG, "Internal heap:");

    ESP_LOGI(
        TAG,
        "  Total: %zu bytes",
        snapshot.internalHeapTotal
    );

    ESP_LOGI(
        TAG,
        "  Free: %zu bytes",
        snapshot.internalHeapFree
    );

    ESP_LOGI(
        TAG,
        "  Minimum free: %zu bytes",
        snapshot.internalHeapMinimum
    );

    ESP_LOGI(
        TAG,
        "  Largest free block: %zu bytes",
        snapshot.internalHeapLargestBlock
    );

    ESP_LOGI(TAG, "External PSRAM heap:");

    ESP_LOGI(
        TAG,
        "  Total: %zu bytes",
        snapshot.psramTotal
    );

    ESP_LOGI(
        TAG,
        "  Free: %zu bytes",
        snapshot.psramFree
    );

    ESP_LOGI(
        TAG,
        "  Minimum free: %zu bytes",
        snapshot.psramMinimum
    );

    ESP_LOGI(
        TAG,
        "  Largest free block: %zu bytes",
        snapshot.psramLargestBlock
    );
ESP_LOGI(TAG, "Wi-Fi health:");

ESP_LOGI(
    TAG,
    "  Connected: %s",
    snapshot.wifi.connected ? "Yes" : "No"
);

if (snapshot.wifi.rssiValid)
{
    ESP_LOGI(
        TAG,
        "  RSSI: %d dBm",
        static_cast<int>(snapshot.wifi.rssi)
    );
}
else
{
    ESP_LOGI(TAG, "  RSSI: Unavailable");
}

ESP_LOGI(
    TAG,
    "  Connection attempts: %" PRIu32,
    snapshot.wifi.connectionAttempts
);

ESP_LOGI(
    TAG,
    "  Successful connections: %" PRIu32,
    snapshot.wifi.successfulConnections
);

ESP_LOGI(
    TAG,
    "  Disconnections: %" PRIu32,
    snapshot.wifi.disconnections
);

ESP_LOGI(
    TAG,
    "  Reconnections: %" PRIu32,
    snapshot.wifi.reconnections
);

ESP_LOGI(
    TAG,
    "  Last disconnect reason: %" PRIu32,
    snapshot.wifi.lastDisconnectReason
);
ESP_LOGI(TAG, "MK3 communication health:");

ESP_LOGI(
    TAG,
    "  Snapshot available: %s",
    snapshot.vebusSnapshotValid ? "Yes" : "No"
);

ESP_LOGI(
    TAG,
    "  Snapshot fresh: %s",
    snapshot.vebusSnapshotFresh ? "Yes" : "No"
);

if (snapshot.vebusSnapshotFresh)
{
    ESP_LOGI(
        TAG,
        "  Connected: %s",
        snapshot.mk3Connected ? "Yes" : "No"
    );

    ESP_LOGI(
        TAG,
        "  Recovery requested: %s",
        snapshot.mk3RecoveryRequested ? "Yes" : "No"
    );

    ESP_LOGI(
        TAG,
        "  Consecutive DC failures: %" PRIu32,
        snapshot.consecutiveDCFailures
    );

    ESP_LOGI(
        TAG,
        "  Consecutive AC failures: %" PRIu32,
        snapshot.consecutiveACFailures
    );
}
else
{
    ESP_LOGI(TAG, "  Current status: Unavailable");
}

ESP_LOGI(
    TAG,
    "  Connection attempts: %" PRIu32,
    snapshot.mk3.connectionAttempts
);

ESP_LOGI(
    TAG,
    "  Successful connections: %" PRIu32,
    snapshot.mk3.successfulConnections
);

ESP_LOGI(
    TAG,
    "  Failed connections: %" PRIu32,
    snapshot.mk3.failedConnections
);

ESP_LOGI(
    TAG,
    "  Reconnections: %" PRIu32,
    snapshot.mk3.reconnections
);

ESP_LOGI(
    TAG,
    "  Connection losses: %" PRIu32,
    snapshot.mk3.connectionLosses
);

ESP_LOGI(
    TAG,
    "  Recovery requests: %" PRIu32,
    snapshot.mk3.recoveryRequests
);

ESP_LOGI(
    TAG,
    "  Successful DC polls: %" PRIu32,
    snapshot.mk3.successfulDCPolls
);

ESP_LOGI(
    TAG,
    "  Failed DC polls: %" PRIu32,
    snapshot.mk3.failedDCPolls
);

ESP_LOGI(
    TAG,
    "  Successful AC polls: %" PRIu32,
    snapshot.mk3.successfulACPolls
);

ESP_LOGI(
    TAG,
    "  Failed AC polls: %" PRIu32,
    snapshot.mk3.failedACPolls
);
ESP_LOGI(TAG, "HTTP server health:");

ESP_LOGI(
    TAG,
    "  Running: %s",
    snapshot.http.running ? "Yes" : "No"
);

ESP_LOGI(
    TAG,
    "  Configured stack: %" PRIu32 " bytes",
    snapshot.http.stackSizeBytes
);

if (snapshot.http.stackMeasurementValid)
{
    ESP_LOGI(
        TAG,
        "  Minimum free stack: %" PRIu32 " bytes",
        snapshot.http.minimumFreeStackBytes
    );

    ESP_LOGI(
        TAG,
        "  Peak used stack: %" PRIu32 " bytes",
        snapshot.http.peakUsedStackBytes
    );
}
else
{
    ESP_LOGI(
        TAG,
        "  Stack measurement: Unavailable"
    );
}
    ESP_LOGI(TAG, "================================");
}