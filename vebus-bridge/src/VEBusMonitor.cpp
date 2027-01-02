
#include "VEBusMonitor.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "MK3Health.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char* TAG = "VEBusMonitor";

VEBusTelemetry VEBusMonitor::telemetry = {};

VEBusSnapshot VEBusMonitor::publishedSnapshot = {};

SemaphoreHandle_t VEBusMonitor::snapshotMutex = nullptr;

bool VEBusMonitor::initialized = false;

uint32_t VEBusMonitor::lastPollMs = 0;
uint32_t VEBusMonitor::consecutiveDCFailures = 0;

uint32_t VEBusMonitor::consecutiveACFailures = 0;

bool VEBusMonitor::recoveryRequested = false;


esp_err_t VEBusMonitor::begin()
{
    if (initialized)
{
    return ESP_OK;
}

// Create the telemetry snapshot mutex.

snapshotMutex = xSemaphoreCreateMutex();

if (snapshotMutex == nullptr)
{
    ESP_LOGE(TAG, "Failed to create telemetry snapshot mutex");

    return ESP_ERR_NO_MEM;
}

// Initialize telemetry storage.

telemetry = VEBusTelemetry{};

publishedSnapshot = VEBusSnapshot{};

    lastPollMs = 0;

    consecutiveDCFailures = 0;

    consecutiveACFailures = 0;

    recoveryRequested = false;

    initialized = true;

    // Publish the initial monitor state.

publishSnapshot();

    ESP_LOGI(
        TAG,
        "VE.Bus monitor initialized"
    );

    ESP_LOGI(
        TAG,
        "Poll interval: %lu ms",
        static_cast<unsigned long>(
            POLL_INTERVAL_MS
        )
    );

    ESP_LOGI(
        TAG,
        "Request timeout: %lu ms",
        static_cast<unsigned long>(
            REQUEST_TIMEOUT_MS
        )
    );

    ESP_LOGI(
        TAG,
        "Telemetry expiration: %lu ms",
        static_cast<unsigned long>(
            TELEMETRY_TIMEOUT_MS
        )
    );

    ESP_LOGI(
        TAG,
        "Recovery threshold: %lu failures",
        static_cast<unsigned long>(
            MAX_CONSECUTIVE_FAILURES
        )
    );

    return ESP_OK;
}


uint32_t VEBusMonitor::getTimeMs()
{
    return static_cast<uint32_t>(
        esp_timer_get_time() / 1000
    );
}


bool VEBusMonitor::isConnected()
{
    return MK3Transport::isConnected();
}


const VEBusTelemetry& VEBusMonitor::getTelemetry()
{
    return telemetry;
}

// ==================================================
// Publish thread-safe telemetry snapshot
// ==================================================

void VEBusMonitor::publishSnapshot()
{
    if (snapshotMutex == nullptr)
    {
        return;
    }

    VEBusSnapshot snapshot{};

    snapshot.telemetry = telemetry;

    snapshot.initialized = initialized;

    snapshot.recoveryRequested = recoveryRequested;

    snapshot.consecutiveDCFailures =
        consecutiveDCFailures;

    snapshot.consecutiveACFailures =
        consecutiveACFailures;

    snapshot.snapshotTimeMs = getTimeMs();

    if (xSemaphoreTake(
            snapshotMutex,
            pdMS_TO_TICKS(SNAPSHOT_LOCK_TIMEOUT_MS))
        != pdTRUE)
    {
        ESP_LOGW(TAG, "Telemetry snapshot publish timed out");

        return;
    }

    publishedSnapshot = snapshot;

    xSemaphoreGive(snapshotMutex);
}

// ==================================================
// Retrieve thread-safe telemetry snapshot
// ==================================================

bool VEBusMonitor::getSnapshot(VEBusSnapshot& snapshot)
{
    // Default to unavailable data.

    snapshot = VEBusSnapshot{};

    if (snapshotMutex == nullptr)
    {
        return false;
    }

    if (xSemaphoreTake(
            snapshotMutex,
            pdMS_TO_TICKS(SNAPSHOT_LOCK_TIMEOUT_MS))
        != pdTRUE)
    {
        return false;
    }

    // Copy the published snapshot.

    snapshot = publishedSnapshot;

    xSemaphoreGive(snapshotMutex);

    if (!snapshot.initialized)
{
    return false;
}

const uint32_t now = getTimeMs();

// Verify that the published snapshot is still fresh.

const bool snapshotExpired =
    (now - snapshot.snapshotTimeMs) >=
        TELEMETRY_TIMEOUT_MS;

// Verify the current MK3 transport status.

const bool transportHealthy =
    MK3Transport::isConnected() &&
    !MK3Transport::hasReceiveError();

if (snapshotExpired ||
    !transportHealthy ||
    snapshot.recoveryRequested)
{
    snapshot.telemetry.mk3Connected = false;
}

// Validate DC telemetry.

auto& dc = snapshot.telemetry.dc;

if (!snapshot.telemetry.mk3Connected ||
    (dc.valid &&
     (now - dc.lastUpdateMs) >= TELEMETRY_TIMEOUT_MS))
{
    dc.valid = false;
}

// Validate AC telemetry.

auto& ac = snapshot.telemetry.ac;

if (!snapshot.telemetry.mk3Connected ||
    (ac.valid &&
     (now - ac.lastUpdateMs) >= TELEMETRY_TIMEOUT_MS))
{
    ac.valid = false;
}

if (!ac.valid)
{
    ac.state = VEBusState::Unknown;

    ac.shoreStatus = ShorePowerStatus::Unknown;
}

return true;
}

// ==================================================
// Communication recovery status
// ==================================================

bool VEBusMonitor::isRecoveryRequested()
{
    return recoveryRequested;
}

uint32_t VEBusMonitor::getConsecutiveDCFailures()
{
    return consecutiveDCFailures;
}

uint32_t VEBusMonitor::getConsecutiveACFailures()
{
    return consecutiveACFailures;
}


// ==================================================
// Invalidate all telemetry
// ==================================================

void VEBusMonitor::invalidateAllTelemetry()
{
    if (telemetry.dc.valid)
    {
        ESP_LOGW(
            TAG,
            "DC telemetry invalidated"
        );
    }

    if (telemetry.ac.valid)
    {
        ESP_LOGW(
            TAG,
            "AC telemetry invalidated"
        );
    }

    telemetry.dc.valid = false;

    telemetry.ac.valid = false;

    telemetry.ac.shoreStatus =
        ShorePowerStatus::Unknown;

    telemetry.ac.state =
        VEBusState::Unknown;

    telemetry.mk3Connected = false;
}


// ==================================================
// Reset communication state
// ==================================================

void VEBusMonitor::resetCommunicationState()
{
    invalidateAllTelemetry();

    consecutiveDCFailures = 0;

    consecutiveACFailures = 0;

    recoveryRequested = false;

    // Allow immediate polling following reconnection.

    lastPollMs =
        getTimeMs() - POLL_INTERVAL_MS;
        // Publish the reset communication state.

publishSnapshot();

    ESP_LOGI(
        TAG,
        "VE.Bus communication state reset"
    );
}
bool VEBusMonitor::requestInfo(
    uint8_t requestType,
    uint8_t expectedPhase,
    uint8_t* response,
    size_t responseCapacity,
    size_t& responseLength
)
{
    responseLength = 0;

    if (!MK3Transport::isConnected() ||
        MK3Transport::hasReceiveError() ||
        response == nullptr ||
        responseCapacity < 17)
    {
        return false;
    }

    // Build the information request.
    uint8_t request[VEBusProtocol::MAX_FRAME_LENGTH] = {};

    size_t requestLength = VEBusProtocol::buildInfoRequest(
        requestType,
        request,
        sizeof(request)
    );

    if (requestLength == 0)
    {
        ESP_LOGE(TAG, "Failed to build information request");

        return false;
    }

    // Discard pending serial data.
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

        if (discarded >= MK3Transport::RX_BUFFER_SIZE)
        {
            ESP_LOGW(TAG, "Unable to clear pending RX data");

            return false;
        }
    }

    ESP_LOGD(TAG, "Sending information request: 0x%02X",
             requestType);

    esp_err_t result = MK3Transport::send(
        request,
        requestLength
    );

    if (result != ESP_OK)
    {
        ESP_LOGW(TAG, "Information request failed: %s",
                 esp_err_to_name(result));

        return false;
    }

    uint8_t frame[VEBusProtocol::MAX_FRAME_LENGTH] = {};

    size_t frameLength = 0;
    size_t expectedLength = 0;

    const uint32_t startMs = getTimeMs();

    while ((getTimeMs() - startMs) < REQUEST_TIMEOUT_MS)
    {
        if (!MK3Transport::isConnected() ||
            MK3Transport::hasReceiveError())
        {
            ESP_LOGW(TAG, "MK3 communication interrupted");

            return false;
        }

        uint8_t byte = 0;

        if (MK3Transport::read(&byte, 1) == 0)
        {
            vTaskDelay(1);

            continue;
        }

        // First byte contains the payload length.
        if (frameLength == 0)
        {
            if (byte < 2 ||
                static_cast<size_t>(byte) + 2 > sizeof(frame))
            {
                continue;
            }

            expectedLength = static_cast<size_t>(byte) + 2;
        }

        frame[frameLength++] = byte;

        if (frameLength < expectedLength)
        {
            continue;
        }

        // A complete candidate frame has arrived.
        if (VEBusProtocol::validateFrame(
                frame,
                frameLength))
        {
            // Information response:
            // 14-byte payload, type 0x20, matching phase.
            if (frameLength == 17 &&
                frame[1] == 0x20 &&
                frame[6] == expectedPhase)
            {
                if (frameLength > responseCapacity)
                {
                    return false;
                }

                for (size_t i = 0; i < frameLength; i++)
                {
                    response[i] = frame[i];
                }

                responseLength = frameLength;

                return true;
            }

            ESP_LOGD(TAG, "Ignoring unrelated MK3 frame");
        }
        else
        {
            ESP_LOGW(TAG, "Invalid MK3 frame received");
        }

        frameLength = 0;
        expectedLength = 0;
    }

    ESP_LOGW(TAG, "Information request 0x%02X timed out",
             requestType);

    return false;
}

bool VEBusMonitor::pollDC()
{
    uint8_t response[VEBusProtocol::MAX_FRAME_LENGTH] = {};

    size_t responseLength = 0;

    if (!requestInfo(
            0x00,
            0x0C,
            response,
            sizeof(response),
            responseLength))
    {
        MK3Health::recordDCPoll(false);

        ESP_LOGW(TAG, "DC telemetry request failed");

        return false;
    }

    if (!VEBusProtocol::decodeDC(
            response,
            responseLength,
            telemetry.dc,
            getTimeMs()))
    {
        MK3Health::recordDCPoll(false);

        ESP_LOGW(TAG, "DC telemetry decode failed");

        return false;
    }

    MK3Health::recordDCPoll(true);

    printDC();

    return true;
}

bool VEBusMonitor::pollAC()
{
    uint8_t response[VEBusProtocol::MAX_FRAME_LENGTH] = {};

    size_t responseLength = 0;

    if (!requestInfo(
            0x01,
            0x08,
            response,
            sizeof(response),
            responseLength))
    {
        MK3Health::recordACPoll(false);

        ESP_LOGW(TAG, "AC telemetry request failed");

        return false;
    }

    if (!VEBusProtocol::decodeAC(
            response,
            responseLength,
            telemetry.ac,
            getTimeMs()))
    {
        MK3Health::recordACPoll(false);

        ESP_LOGW(TAG, "AC telemetry decode failed");

        return false;
    }

    MK3Health::recordACPoll(true);

    printAC();

    return true;
}

void VEBusMonitor::printDC()
{
    const auto& dc = telemetry.dc;

    ESP_LOGI(TAG, "========== DC Telemetry ==========");

    ESP_LOGI(TAG, "Battery voltage:   %.2f V",
             dc.batteryVoltage);

    ESP_LOGI(TAG, "Inverter current:  %.2f A",
             dc.inverterCurrent);

    ESP_LOGI(TAG, "Charger current:   %.2f A",
             dc.chargerCurrent);

    ESP_LOGI(TAG, "Net DC current:    %.2f A",
             dc.netCurrent);

    ESP_LOGI(TAG, "Net DC power:      %.2f W",
             dc.netPower);
}

void VEBusMonitor::printAC()
{
    const auto& ac = telemetry.ac;

    ESP_LOGI(TAG, "========== AC Telemetry ==========");

    ESP_LOGI(TAG, "Input voltage:     %.2f V",
             ac.inputVoltage);

    ESP_LOGI(TAG, "Input current:     %.2f A",
             ac.inputCurrent);

    ESP_LOGI(TAG, "Input apparent:    %.2f VA",
             ac.inputApparentPower);

    ESP_LOGI(TAG, "Output voltage:    %.2f V",
             ac.outputVoltage);

    ESP_LOGI(TAG, "Output current:    %.2f A",
             ac.outputCurrent);

    ESP_LOGI(TAG, "Output apparent:   %.2f VA",
             ac.outputApparentPower);

    ESP_LOGI(TAG, "Operating state:   %s",
             VEBusProtocol::stateToString(ac.state));

    ESP_LOGI(TAG, "Shore status:      %s",
             VEBusProtocol::shoreStatusToString(
                 ac.shoreStatus));
}

void VEBusMonitor::invalidateStaleTelemetry()
{
    const uint32_t now = getTimeMs();

    const bool connected =
        MK3Transport::isConnected() &&
        !MK3Transport::hasReceiveError();

    telemetry.mk3Connected = connected;

    if (!connected ||
        (telemetry.dc.valid &&
         (now - telemetry.dc.lastUpdateMs) >=
             TELEMETRY_TIMEOUT_MS))
    {
        if (telemetry.dc.valid)
        {
            ESP_LOGW(TAG, "DC telemetry unavailable");
        }

        telemetry.dc.valid = false;
    }

    if (!connected ||
        (telemetry.ac.valid &&
         (now - telemetry.ac.lastUpdateMs) >=
             TELEMETRY_TIMEOUT_MS))
    {
        if (telemetry.ac.valid)
        {
            ESP_LOGW(TAG, "AC telemetry unavailable");
        }

        telemetry.ac.valid = false;
    }

    if (!telemetry.ac.valid)
    {
        telemetry.ac.shoreStatus =
            ShorePowerStatus::Unknown;

        telemetry.ac.state =
            VEBusState::Unknown;
    }
}
// ==================================================
// Evaluate telemetry polling results
// ==================================================

void VEBusMonitor::evaluatePollingResults(
    bool dcSuccess,
    bool acSuccess)
{
    // Evaluate DC telemetry.

    if (dcSuccess)
    {
        if (consecutiveDCFailures > 0)
        {
            ESP_LOGI(
                TAG,
                "DC communication recovered after "
                "%lu consecutive failures",
                static_cast<unsigned long>(
                    consecutiveDCFailures
                )
            );
        }

        consecutiveDCFailures = 0;
    }
    else
    {
        if (consecutiveDCFailures <
            MAX_CONSECUTIVE_FAILURES)
        {
            consecutiveDCFailures++;
        }

        ESP_LOGW(
            TAG,
            "Consecutive DC failures: %lu/%lu",
            static_cast<unsigned long>(
                consecutiveDCFailures
            ),
            static_cast<unsigned long>(
                MAX_CONSECUTIVE_FAILURES
            )
        );
    }

    // Evaluate AC telemetry.

    if (acSuccess)
    {
        if (consecutiveACFailures > 0)
        {
            ESP_LOGI(
                TAG,
                "AC communication recovered after "
                "%lu consecutive failures",
                static_cast<unsigned long>(
                    consecutiveACFailures
                )
            );
        }

        consecutiveACFailures = 0;
    }
    else
    {
        if (consecutiveACFailures <
            MAX_CONSECUTIVE_FAILURES)
        {
            consecutiveACFailures++;
        }

        ESP_LOGW(
            TAG,
            "Consecutive AC failures: %lu/%lu",
            static_cast<unsigned long>(
                consecutiveACFailures
            ),
            static_cast<unsigned long>(
                MAX_CONSECUTIVE_FAILURES
            )
        );
    }

    // Determine whether communication recovery
    // is required.

    if (consecutiveDCFailures >=
        MAX_CONSECUTIVE_FAILURES ||
    consecutiveACFailures >=
        MAX_CONSECUTIVE_FAILURES)
{
    if (!recoveryRequested)
    {
        MK3Health::recordRecoveryRequest();
    }

    recoveryRequested = true;

        ESP_LOGE(
            TAG,
            "VE.Bus communication recovery requested"
        );

        ESP_LOGE(
            TAG,
            "DC failures: %lu, AC failures: %lu",
            static_cast<unsigned long>(
                consecutiveDCFailures
            ),
            static_cast<unsigned long>(
                consecutiveACFailures
            )
        );

        invalidateAllTelemetry();
    }
}
void VEBusMonitor::update()
{
    if (!initialized)
    {
        return;
    }

    // Suspend polling while communication
    // recovery is required.

    if (recoveryRequested)
    {
        publishSnapshot();

        return;
    }

    // Check connection and telemetry freshness.

    invalidateStaleTelemetry();

    if (!telemetry.mk3Connected)
    {
        publishSnapshot();

        return;
    }

    const uint32_t now = getTimeMs();

    // Enforce polling interval.

    if ((now - lastPollMs) < POLL_INTERVAL_MS)
    {
        publishSnapshot();

        return;
    }

    lastPollMs = now;

    // Request DC telemetry.

    const bool dcSuccess = pollDC();

    // Check connection and telemetry validity.

    invalidateStaleTelemetry();

    if (!telemetry.mk3Connected)
    {
        publishSnapshot();

        return;
    }

    // Allow a short interval between requests.

    vTaskDelay(pdMS_TO_TICKS(100));

    // Verify connection before sending another request.

    invalidateStaleTelemetry();

    if (!telemetry.mk3Connected)
    {
        publishSnapshot();

        return;
    }

    // Request AC telemetry.

    const bool acSuccess = pollAC();

    // Check validity again after polling.

    invalidateStaleTelemetry();

    if (!telemetry.mk3Connected)
    {
        publishSnapshot();

        return;
    }

    // Evaluate both polling results.

    evaluatePollingResults(
        dcSuccess,
        acSuccess
    );

    // Publish the completed polling cycle,
    // including communication health.

    publishSnapshot();
}
// ==================================================
// Maintain snapshot while MK3 is unavailable
// ==================================================

void VEBusMonitor::updateDisconnected()
{
    if (!initialized)
    {
        return;
    }

    // Ensure unverified or disconnected MK3
    // connections cannot expose valid telemetry.

    invalidateAllTelemetry();

    // Maintain the snapshot heartbeat.

    publishSnapshot();
}