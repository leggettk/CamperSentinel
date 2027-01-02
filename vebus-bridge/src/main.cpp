#include "esp_log.h"
#include "esp_system.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "USBHost.h"
#include "VEBusProtocolChecks.h"
#include "MK3Transport.h"
#include "MK3TransportChecks.h"
#include "VEBusMonitor.h"

#include "WiFiManager.h"
#include "WiFiSecrets.h"
#include "WebServer.h"
#include "OTAManager.h"
#include "RollbackManager.h"
#include "RemoteLogger.h"
#include "HealthMonitor.h"
#include "MK3Health.h"

#include "esp_timer.h"
#include "esp_ota_ops.h"

static const char* TAG = "VEBusBridge";

static constexpr uint32_t MK3_RECONNECT_INTERVAL_MS =
    10000;
    static constexpr uint32_t ROLLBACK_MONITOR_INTERVAL_MS =
    250;

static constexpr uint32_t ROLLBACK_TASK_STACK_SIZE =
    4096;

static constexpr UBaseType_t ROLLBACK_TASK_PRIORITY =
    5;

static TaskHandle_t rollbackTaskHandle = nullptr;

static uint32_t lastMK3ConnectAttemptMs = 0;

static bool mk3Verified = false;

static uint32_t getTimeMs()
{
    return static_cast<uint32_t>(
        esp_timer_get_time() / 1000
    );
}
// ==================================================
// Firmware Rollback Monitoring Task
// ==================================================

static void rollbackMonitorTask(void* parameter)
{
    ESP_LOGI(
        TAG,
        "Independent rollback monitoring task started"
    );

    while (true)
    {
        RollbackManager::update();

        vTaskDelay(
            pdMS_TO_TICKS(
                ROLLBACK_MONITOR_INTERVAL_MS
            )
        );
    }
}


// ==================================================
// Start Rollback Monitoring
// ==================================================

static bool startRollbackMonitor()
{
    if (!RollbackManager::isInitialized())
    {
        ESP_LOGE(
            TAG,
            "Cannot start rollback monitor: "
            "Rollback Manager unavailable"
        );

        return false;
    }

    if (rollbackTaskHandle != nullptr)
    {
        return true;
    }

    BaseType_t result = xTaskCreate(
        rollbackMonitorTask,
        "rollback_monitor",
        ROLLBACK_TASK_STACK_SIZE,
        nullptr,
        ROLLBACK_TASK_PRIORITY,
        &rollbackTaskHandle
    );

    if (result != pdPASS)
    {
        rollbackTaskHandle = nullptr;

        ESP_LOGE(
            TAG,
            "Unable to create rollback monitoring task"
        );

        return false;
    }

    ESP_LOGI(
        TAG,
        "Rollback monitoring task created successfully"
    );

    return true;
}
// ==================================================
// Initialize Network Services
// ==================================================

static bool initializeNetwork()
{
    ESP_LOGI(TAG, "Initializing network services");

    // Initialize OTA independently of network access.

    esp_err_t result = OTAManager::begin();

    if (result != ESP_OK)
    {
        ESP_LOGE(
            TAG,
            "OTA initialization failed: %s",
            esp_err_to_name(result)
        );

        ESP_LOGW(
            TAG,
            "Continuing startup without OTA support"
        );
    }
    else
    {
        ESP_LOGI(TAG, "OTA manager initialized");
    }

    // Initialize Wi-Fi.

    result = WiFiManager::begin(
        WiFiSecrets::SSID,
        WiFiSecrets::PASSWORD
    );

    if (result != ESP_OK)
    {
        ESP_LOGE(
            TAG,
            "Wi-Fi initialization failed: %s",
            esp_err_to_name(result)
        );

        return false;
    }

    // Initialize the web server.

    result = WebServer::begin();

    if (result != ESP_OK)
    {
        ESP_LOGE(
            TAG,
            "Web server initialization failed: %s",
            esp_err_to_name(result)
        );

        return false;
    }

    ESP_LOGI(
        TAG,
        "Network services initialized"
    );

    return true;
}

// ==================================================
// Telemetry Snapshot Startup Self-Test
// ==================================================

static bool testTelemetrySnapshot()
{
    ESP_LOGI(TAG, "Testing telemetry snapshot");

    VEBusSnapshot snapshot{};

    if (!VEBusMonitor::getSnapshot(snapshot))
    {
        ESP_LOGE(TAG, "Snapshot retrieval FAILED");

        return false;
    }

    if (!snapshot.initialized ||
        snapshot.telemetry.mk3Connected ||
        snapshot.telemetry.dc.valid ||
        snapshot.telemetry.ac.valid ||
        snapshot.recoveryRequested ||
        snapshot.consecutiveDCFailures != 0 ||
        snapshot.consecutiveACFailures != 0 ||
        snapshot.telemetry.ac.state != VEBusState::Unknown ||
        snapshot.telemetry.ac.shoreStatus != ShorePowerStatus::Unknown)
    {
        ESP_LOGE(TAG, "Unexpected initial snapshot state");

        return false;
    }

    ESP_LOGI(TAG, "Snapshot retrieval PASSED");

    ESP_LOGI(TAG, "Initial telemetry validity PASSED");

    ESP_LOGI(TAG, "Initial communication state PASSED");

    ESP_LOGI(TAG, "Initial failure counters PASSED");

    ESP_LOGI(TAG, "Telemetry snapshot self-test PASSED");

    return true;
}
// ==================================================
// Initialize VE.Bus Services
// ==================================================

static bool initializeVEBus()
{
    ESP_LOGI(TAG, "Initializing VE.Bus services");

    if (!VEBusProtocolChecks::run())
    {
        ESP_LOGE(TAG, "Protocol self-tests FAILED");

        return false;
    }

    ESP_LOGI(TAG, "All protocol self-tests passed");

    esp_err_t result = USBHost::begin();

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "USB host initialization failed: %s",
                 esp_err_to_name(result));

        return false;
    }

    result = MK3Transport::begin();

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "MK3 transport initialization failed: %s",
                 esp_err_to_name(result));

        return false;
    }

    ESP_LOGI(TAG, "VE.Bus services initialized");

    return true;
}

// ==================================================
// Connect to MK3 Interface
// ==================================================

static bool connectMK3()
{
    MK3Health::recordConnectionAttempt();

    ESP_LOGI(TAG, "Attempting MK3 connection");

    esp_err_t result = MK3Transport::connect();

    if (result != ESP_OK)
    {
        MK3Health::recordConnectionFailure();

        ESP_LOGW(
            TAG,
            "MK3 connection failed: %s",
            esp_err_to_name(result)
        );

        return false;
    }

    // Allow the MK3 interface to stabilize.

    vTaskDelay(pdMS_TO_TICKS(500));

    // Verify communication with the MK3.

    if (!MK3TransportChecks::run())
    {
        MK3Health::recordConnectionFailure();

        ESP_LOGE(
            TAG,
            "MK3 communication test failed"
        );

        MK3Transport::disconnect();

        return false;
    }

    // Verify that the transport is still healthy.

    if (!MK3Transport::isConnected() ||
        MK3Transport::hasReceiveError())
    {
        MK3Health::recordConnectionFailure();

        ESP_LOGW(
            TAG,
            "MK3 transport became unavailable "
            "during verification"
        );

        MK3Transport::disconnect();

        return false;
    }

    // Reset failure counters and invalidate
    // telemetry from the previous connection.

    VEBusMonitor::resetCommunicationState();

    MK3Health::recordConnectionSuccess();

    ESP_LOGI(
        TAG,
        "MK3 communication verified!"
    );

    ESP_LOGI(
        TAG,
        "Starting continuous VE.Bus monitoring"
    );

    return true;
}

// ==================================================
// Maintain MK3 Connection
// ==================================================

static void maintainMK3Connection()
{
    const bool transportConnected =
        MK3Transport::isConnected();

    const bool transportError =
        MK3Transport::hasReceiveError();

    const bool recoveryRequested =
        VEBusMonitor::isRecoveryRequested();

    // Everything is operating normally.

    if (transportConnected &&
        !transportError &&
        mk3Verified &&
        !recoveryRequested)
    {
        return;
    }

    // Handle loss of a previously verified connection.

if (mk3Verified)
{
    MK3Health::recordConnectionLoss();

    if (recoveryRequested)
        {
            ESP_LOGW(
                TAG,
                "MK3 recovery requested by VE.Bus monitor"
            );

            ESP_LOGW(
                TAG,
                "DC failures: %lu, AC failures: %lu",
                static_cast<unsigned long>(
                    VEBusMonitor::getConsecutiveDCFailures()
                ),
                static_cast<unsigned long>(
                    VEBusMonitor::getConsecutiveACFailures()
                )
            );
        }
        else if (transportError)
        {
            ESP_LOGW(
                TAG,
                "MK3 transport receive error detected"
            );
        }
        else
        {
            ESP_LOGW(
                TAG,
                "MK3 communication lost"
            );
        }

        mk3Verified = false;

        // Immediately invalidate existing telemetry.

        VEBusMonitor::resetCommunicationState();

        // Release the existing USB connection.

        MK3Transport::disconnect();

        // Begin the reconnection waiting period.

        lastMK3ConnectAttemptMs = getTimeMs();

        ESP_LOGI(
            TAG,
            "Next MK3 reconnection attempt in %lu ms",
            static_cast<unsigned long>(
                MK3_RECONNECT_INTERVAL_MS
            )
        );

        return;
    }

    // Enforce the reconnection interval.

    const uint32_t now = getTimeMs();

    if ((now - lastMK3ConnectAttemptMs) <
        MK3_RECONNECT_INTERVAL_MS)
    {
        return;
    }

    lastMK3ConnectAttemptMs = now;

    ESP_LOGI(
        TAG,
        "Attempting MK3 reconnection"
    );

    // Ensure any previous connection is released.

    MK3Transport::disconnect();

    // Reconnect and verify communication.

    mk3Verified = connectMK3();

    lastMK3ConnectAttemptMs = getTimeMs();

    if (mk3Verified)
    {
        ESP_LOGI(
            TAG,
            "MK3 communication restored"
        );
    }
    else
    {
        ESP_LOGW(
            TAG,
            "MK3 reconnection unsuccessful"
        );
    }
}
// ==================================================
// Main Application
// ==================================================

extern "C" void app_main(void)
{
        // Initialize remote logging before other services.

    esp_err_t loggerResult = RemoteLogger::begin();

    if (loggerResult != ESP_OK)
    {
        ESP_LOGW(TAG, "Remote Logger initialization failed: %s",
                 esp_err_to_name(loggerResult));
    }
    ESP_LOGI(TAG, "================================");
    ESP_LOGI(TAG, "Camper Sentinel");
    ESP_LOGI(TAG, "VE.Bus Bridge");
    ESP_LOGI(TAG, "================================");

    ESP_LOGI(TAG, "Free heap: %lu bytes",
             static_cast<unsigned long>(
                 esp_get_free_heap_size()
             ));

    // Initialize firmware rollback management first.

   esp_err_t rollbackResult = RollbackManager::begin();

if (rollbackResult != ESP_OK)
{
    ESP_LOGE(
        TAG,
        "Rollback initialization failed: %s",
        esp_err_to_name(rollbackResult)
    );

    const esp_partition_t* runningPartition =
        esp_ota_get_running_partition();

    esp_ota_img_states_t imageState =
        ESP_OTA_IMG_UNDEFINED;

    esp_err_t stateResult = ESP_ERR_INVALID_STATE;

    if (runningPartition != nullptr)
    {
        stateResult = esp_ota_get_state_partition(
            runningPartition,
            &imageState
        );
    }

    // Only automatically roll back firmware that
    // is positively identified as unverified.

    if (stateResult == ESP_OK &&
        imageState == ESP_OTA_IMG_PENDING_VERIFY)
    {
        ESP_LOGE(
            TAG,
            "Unverified firmware cannot initialize "
            "rollback management"
        );

        if (esp_ota_check_rollback_is_possible())
        {
            ESP_LOGW(
                TAG,
                "Attempting automatic firmware rollback"
            );

            const esp_err_t result =
                esp_ota_mark_app_invalid_rollback_and_reboot();

            // A successful rollback does not return.

            ESP_LOGE(
                TAG,
                "Automatic rollback failed: %s",
                esp_err_to_name(result)
            );
        }
        else
        {
            ESP_LOGE(
                TAG,
                "No valid rollback image available"
            );
        }
    }
    else
    {
        ESP_LOGW(
            TAG,
            "Automatic rollback not attempted: "
            "pending verification not established"
        );
    }

    ESP_LOGE(
        TAG,
        "Rollback management unavailable"
    );

    ESP_LOGW(
        TAG,
        "Continuing startup with firmware "
        "updates and confirmation disabled"
    );
}
// Start independent firmware rollback monitoring.

const bool rollbackMonitorReady =
    rollbackResult == ESP_OK &&
    startRollbackMonitor();

if (!rollbackMonitorReady &&
    RollbackManager::isInitialized())
{
    ESP_LOGW(
        TAG,
        "Independent rollback monitoring unavailable"
    );

    ESP_LOGW(
        TAG,
        "Using main-loop rollback monitoring fallback"
    );
}
// Initialize telemetry snapshot storage before
// starting any services that may consume it.

const esp_err_t monitorResult =
    VEBusMonitor::begin();

const bool monitorReady =
    monitorResult == ESP_OK &&
    testTelemetrySnapshot();

if (!monitorReady)
{
    if (monitorResult != ESP_OK)
    {
        ESP_LOGE(
            TAG,
            "VE.Bus monitor initialization failed: %s",
            esp_err_to_name(monitorResult)
        );
    }
    else
    {
        ESP_LOGE(
            TAG,
            "VE.Bus telemetry snapshot self-test failed"
        );
    }
}
else
{
    ESP_LOGI(
        TAG,
        "VE.Bus telemetry snapshot storage ready"
    );
}
    // Start network services independently of VE.Bus.

    const bool networkReady = initializeNetwork();

    if (!networkReady)
    {
        ESP_LOGW(TAG, "Network services unavailable");
    }

    // Initialize inverter communication.

    const bool vebusReady =
    monitorReady && initializeVEBus();

    if (vebusReady)
{
    mk3Verified = connectMK3();

    lastMK3ConnectAttemptMs = getTimeMs();

    if (!mk3Verified)
    {
        ESP_LOGW(TAG, "MK3 currently unavailable");

        ESP_LOGI(TAG, "Automatic reconnection enabled");
    }
}
else
{
    ESP_LOGW(TAG, "VE.Bus services unavailable");
}

 // ==================================================
// Report Startup Status
// ==================================================

ESP_LOGI(TAG, "========== Startup Summary ==========");

ESP_LOGI(
    TAG,
    "Remote Logger: %s",
    RemoteLogger::isInitialized()
        ? "READY"
        : "FAILED"
);

ESP_LOGI(
    TAG,
    "Rollback Manager: %s",
    RollbackManager::isInitialized()
        ? "READY"
        : "FAILED"
);

ESP_LOGI(
    TAG,
    "Rollback Monitor: %s",
    rollbackMonitorReady
        ? "INDEPENDENT TASK"
        : (RollbackManager::isInitialized()
            ? "MAIN LOOP FALLBACK"
            : "UNAVAILABLE")
);

ESP_LOGI(
    TAG,
    "OTA Manager: %s",
    OTAManager::isInitialized()
        ? "READY"
        : "FAILED"
);

ESP_LOGI(
    TAG,
    "Network Services: %s",
    networkReady
        ? "READY"
        : "FAILED"
);

ESP_LOGI(
    TAG,
    "Wi-Fi Connection: %s",
    WiFiManager::isConnected()
        ? "CONNECTED"
        : "NOT CONNECTED"
);

ESP_LOGI(
    TAG,
    "Web Server: %s",
    WebServer::isRunning()
        ? "READY"
        : "UNAVAILABLE"
);

ESP_LOGI(
    TAG,
    "VE.Bus Services: %s",
    vebusReady
        ? "READY"
        : "FAILED"
);

ESP_LOGI(
    TAG,
    "MK3 Connection: %s",
    mk3Verified &&
    MK3Transport::isConnected() &&
    !MK3Transport::hasReceiveError()
        ? "VERIFIED"
        : "NOT VERIFIED"
);

ESP_LOGI(
    TAG,
    "Firmware Verification: %s",
    !RollbackManager::isInitialized()
        ? "UNKNOWN"
        : RollbackManager::isRecoveryRequired()
            ? "RECOVERY REQUIRED"
            : RollbackManager::isPendingVerification()
                ? "PENDING"
                : "NOT REQUIRED"
);

ESP_LOGI(
    TAG,
    "Free heap: %lu bytes",
    static_cast<unsigned long>(
        esp_get_free_heap_size()
    )
);

ESP_LOGI(TAG, "=====================================");
// ==================================================
// Initial runtime health baseline
// ==================================================

HealthMonitor::logSnapshot();

// Main application loop.

while (true)
{
    // Fallback rollback monitoring if the
    // independent task could not be created.

    if (!rollbackMonitorReady &&
        RollbackManager::isInitialized())
    {
        RollbackManager::update();
    }

    if (vebusReady)
{
    // Maintain and recover MK3 communication.

    maintainMK3Connection();

    // Only poll a verified MK3 connection.

    if (mk3Verified)
    {
        VEBusMonitor::update();
    }
    else
    {
        VEBusMonitor::updateDisconnected();
    }
}
else if (monitorReady)
{
    // Maintain unavailable telemetry even if
    // VE.Bus service initialization failed.

    VEBusMonitor::updateDisconnected();
}

    vTaskDelay(pdMS_TO_TICKS(100));
}
}