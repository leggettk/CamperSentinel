#include "WebServer.h"

#include "esp_log.h"
#include "mdns.h"
#include "OTAManager.h"
#include "WiFiSecrets.h"

#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "RollbackManager.h"
#include "esp_app_desc.h"

#include "RemoteLogger.h"
#include <cstdlib>

#include "esp_timer.h"
#include "esp_app_format.h"
#include <cstring>
#include <cstdio>
#include "VEBusMonitor.h"
#include "VEBusProtocol.h"
#include "HealthMonitor.h"

#include <cmath>
#include <inttypes.h>

static const char* TAG = "WebServer";

httpd_handle_t WebServer::server = nullptr;

std::atomic<bool> WebServer::running{false};
std::atomic<bool>
    WebServer::stackMeasurementValid{false};

std::atomic<uint32_t>
    WebServer::minimumFreeStackBytes{0};


bool WebServer::mdnsInitialized = false;

bool WebServer::isRunning()
{
    return running.load();
}

esp_err_t WebServer::beginMDNS()
{
    if (mdnsInitialized)
    {
        return ESP_OK;
    }

    esp_err_t result = mdns_init();

    if (result != ESP_OK)
    {
        return result;
    }

    result = mdns_hostname_set("vebus-bridge");

    if (result == ESP_OK)
    {
        result = mdns_instance_name_set(
            "Camper Sentinel VE.Bus Bridge"
        );
    }

    if (result == ESP_OK)
    {
        result = mdns_service_add(
            nullptr,
            "_http",
            "_tcp",
            80,
            nullptr,
            0
        );
    }

    if (result != ESP_OK)
    {
        mdns_free();

        return result;
    }

    mdnsInitialized = true;

    ESP_LOGI(TAG, "mDNS initialized");
    ESP_LOGI(TAG, "Hostname: vebus-bridge.local");

    return ESP_OK;
}
esp_err_t WebServer::rootHandler(
    httpd_req_t* request)
{
    static const char page[] = R"HTML(
<!DOCTYPE html>
<html lang="en">
<head>
    <meta charset="UTF-8">
    <meta name="viewport"
          content="width=device-width, initial-scale=1">

    <title>Camper Sentinel - VE.Bus Bridge</title>

    <style>
        body {
            background: #111827;
            color: #e5e7eb;
            font-family: Arial, sans-serif;
            max-width: 900px;
            margin: 40px auto;
            padding: 20px;
        }

        h1 {
            color: #60a5fa;
        }

        .card {
            background: #1f2937;
            border-radius: 12px;
            padding: 24px;
            margin-top: 20px;
        }

        .online {
            color: #4ade80;
        }

        .muted {
            color: #9ca3af;
        }

        .warning {
            background: #422006;
            border: 1px solid #f59e0b;
            border-radius: 12px;
            padding: 24px;
            margin-top: 20px;
        }

        .warning h3 {
            color: #fbbf24;
        }

        .hidden {
            display: none;
        }

        .value {
            color: #60a5fa;
            font-weight: bold;
        }

        .error {
            color: #f87171;
        }

        a {
            color: #60a5fa;
        }

        input {
            box-sizing: border-box;
            width: 100%;
            max-width: 400px;
            padding: 12px;
            background: #374151;
            color: white;
            border: 1px solid #4b5563;
            border-radius: 6px;
        }

        button {
            background: #16a34a;
            color: white;
            border: none;
            border-radius: 6px;
            padding: 12px 24px;
            margin-top: 16px;
            cursor: pointer;
            font-size: 16px;
        }

        button:disabled {
            background: #4b5563;
            cursor: not-allowed;
        }
    .recovery {
    background: #450a0a;
    border: 1px solid #ef4444;
    border-radius: 12px;
    padding: 24px;
    margin-top: 20px;
}

.recovery h3 {
    color: #f87171;
}

.ready {
    background: #172554;
    border-color: #60a5fa;
}

.ready h3 {
    color: #60a5fa;
}

.disabled-link {
    color: #6b7280;
    pointer-events: none;
    cursor: not-allowed;
    text-decoration: none;
}

.pending {
    color: #fbbf24;
}
    /* VE.Bus telemetry dashboard */

.telemetry-grid {
    display: grid;
    grid-template-columns:
        repeat(auto-fit, minmax(150px, 1fr));
    gap: 12px;
    margin-top: 12px;
    margin-bottom: 20px;
}

.telemetry-tile {
    background: #111827;
    border: 1px solid #374151;
    border-radius: 8px;
    padding: 16px;
    min-width: 0;
}

.telemetry-label {
    color: #9ca3af;
    font-size: 13px;
    margin-bottom: 8px;
}

.telemetry-value {
    color: #60a5fa;
    font-size: 24px;
    font-weight: bold;
    font-variant-numeric: tabular-nums;
    overflow-wrap: anywhere;
}

.telemetry-unavailable {
    color: #6b7280;
}

.telemetry-section-title {
    color: #d1d5db;
    font-size: 16px;
    margin-top: 24px;
    margin-bottom: 8px;
}

.telemetry-status-row {
    display: flex;
    justify-content: space-between;
    flex-wrap: wrap;
    gap: 12px;
    padding: 10px 0;
    border-bottom: 1px solid #374151;
}

.telemetry-note {
    color: #9ca3af;
    font-size: 12px;
    margin-top: 16px;
}

.telemetry-detail {
    color: #9ca3af;
    font-size: 14px;
    margin-top: 8px;
}
    </style>
</head>

<body>

    <h1>Camper Sentinel</h1>

    <h2>VE.Bus Bridge</h2>
<div id="recoveryBanner"
     class="recovery hidden">

    <h3 id="recoveryTitle">
        Firmware Recovery Required
    </h3>

    <p id="recoveryMessage">
        Automatic firmware rollback was unsuccessful.
    </p>

    <p>
        <strong>
            Do not restart or disconnect power
            from the bridge until the firmware
            condition has been investigated.
        </strong>
    </p>

    <p>
        Firmware uploads and confirmation
        have been disabled.
    </p>

    <p>
        <a href="/logs">
            Open Diagnostic Console
        </a>
    </p>

</div>
    <div id="verificationBanner"
         class="warning hidden">

        <h3>Firmware Verification Required</h3>

        <p>
            New firmware has been installed and is
            awaiting confirmation.
        </p>

        <p>
            Rollback countdown:
            <span id="countdown"
                  class="value">--:--</span>
        </p>

        <p id="healthStatus">
            Checking firmware health...
        </p>

        <input type="password"
               id="otaToken"
               placeholder="OTA Password"
               autocomplete="off">

        <br>

        <button id="confirmButton"
                onclick="confirmFirmware()"
                disabled>
            Confirm Firmware
        </button>

        <p id="confirmStatus"></p>

    </div>

    <div class="card">

        <h3>Web Server Status</h3>

        <p id="connectionStatus"
           class="muted">Connecting...</p>

        <p>Hardware: ESP32-S3</p>

        <p>Interface: Victron MK3-USB-C</p>

    </div>

    <div class="card">

        <h3>Firmware Information</h3>

        <p>
            Version:
            <span id="firmwareVersion"
                  class="value">--</span>
        </p>

        <p>
            Build Date:
            <span id="buildDate"
                  class="value">--</span>
        </p>

        <p>
            Build Time:
            <span id="buildTime"
                  class="value">--</span>
        </p>

        <p>
            Active Partition:
            <span id="partition"
                  class="value">--</span>
        </p>

        <p>
            Verification:
            <span id="verificationStatus"
                  class="value">--</span>
        </p>

        <p>
    <a id="otaLink"
       class="disabled-link"
       aria-disabled="true">
        Firmware Update (OTA)
    </a>
</p>

<p id="otaAvailability"
   class="muted">
    Checking firmware update availability...
</p>
        <p>
            <a href="/logs">
                Diagnostics
            </a>
        </p>
    </div>

    <div class="card" id="telemetryCard">

    <h3>Inverter Telemetry</h3>

    <div class="telemetry-status-row">
        <span>MK3 Communication</span>
        <span id="mk3Status" class="muted">
            Connecting...
        </span>
    </div>

    <div class="telemetry-status-row">
        <span>Operating State</span>
        <span id="inverterState" class="muted">
            Unknown
        </span>
    </div>

    <div class="telemetry-status-row">
        <span>Shore Power</span>
        <span id="shoreStatus" class="muted">
            Unknown
        </span>
    </div>

    <!-- DC Telemetry -->

    <h4 class="telemetry-section-title">
        DC Telemetry
    </h4>

    <p id="dcStatus" class="muted">
        Waiting for DC telemetry...
    </p>

    <div class="telemetry-grid">

        <div class="telemetry-tile">
            <div class="telemetry-label">
                Battery Voltage
            </div>
            <div id="batteryVoltage"
                 class="telemetry-value telemetry-unavailable">
                &mdash;
            </div>
        </div>

        <div class="telemetry-tile">
            <div class="telemetry-label">
                Charging Current
            </div>
            <div id="chargerCurrent"
                 class="telemetry-value telemetry-unavailable">
                &mdash;
            </div>
        </div>

        <div class="telemetry-tile">
            <div class="telemetry-label">
                Inverter Current
            </div>
            <div id="inverterCurrent"
                 class="telemetry-value telemetry-unavailable">
                &mdash;
            </div>
        </div>

        <div class="telemetry-tile">
            <div class="telemetry-label">
                Net Battery Current
            </div>
            <div id="netCurrent"
                 class="telemetry-value telemetry-unavailable">
                &mdash;
            </div>
        </div>

        <div class="telemetry-tile">
            <div class="telemetry-label">
                Net Battery Power
            </div>
            <div id="netPower"
                 class="telemetry-value telemetry-unavailable">
                &mdash;
            </div>
        </div>

    </div>

    <!-- AC Telemetry -->

    <h4 class="telemetry-section-title">
        AC Telemetry
    </h4>

    <p id="acStatus" class="muted">
        Waiting for AC telemetry...
    </p>

    <div class="telemetry-grid">

        <div class="telemetry-tile">

            <div class="telemetry-label">
                AC Input
            </div>

            <div id="inputVoltage"
                 class="telemetry-value telemetry-unavailable">
                &mdash;
            </div>

            <div class="telemetry-detail">
                Current:
                <span id="inputCurrent">&mdash;</span>
            </div>

            <div class="telemetry-detail">
                Apparent Power:
                <span id="inputApparentPower">&mdash;</span>
            </div>

        </div>

        <div class="telemetry-tile">

            <div class="telemetry-label">
                AC Output
            </div>

            <div id="outputVoltage"
                 class="telemetry-value telemetry-unavailable">
                &mdash;
            </div>

            <div class="telemetry-detail">
                Current:
                <span id="outputCurrent">&mdash;</span>
            </div>

            <div class="telemetry-detail">
                Apparent Power:
                <span id="outputApparentPower">&mdash;</span>
            </div>

        </div>

    </div>

    <!-- Communication Diagnostics -->

    <h4 class="telemetry-section-title">
        Communication Diagnostics
    </h4>

    <div class="telemetry-status-row">
        <span>Snapshot Freshness</span>
        <span id="snapshotFreshness" class="muted">
            Unknown
        </span>
    </div>

    <div class="telemetry-status-row">
        <span>Snapshot Age</span>
        <span id="snapshotAge" class="muted">
            &mdash;
        </span>
    </div>

    <div class="telemetry-status-row">
        <span>Consecutive DC Failures</span>
        <span id="dcFailures" class="muted">
            &mdash;
        </span>
    </div>

    <div class="telemetry-status-row">
        <span>Consecutive AC Failures</span>
        <span id="acFailures" class="muted">
            &mdash;
        </span>
    </div>

    <div class="telemetry-status-row">
        <span>Recovery Requested</span>
        <span id="recoveryRequested" class="muted">
            Unknown
        </span>
    </div>

    <p id="telemetryLastUpdate"
       class="telemetry-note">
        Waiting for telemetry API...
    </p>

    <p class="telemetry-note">
        Automatic refresh: 2 seconds.
        Positive net DC current indicates charging.
        Negative net DC current indicates discharging.
        AC apparent power is reported in VA.
    </p>

</div>

<script>

let confirming = false;
let statusRequestInProgress = false;
let firmwareCanConfirm = false;
// ==================================================
// VE.Bus telemetry configuration
// ==================================================

const TELEMETRY_REFRESH_MS = 2000;
const TELEMETRY_REQUEST_TIMEOUT_MS = 4000;

let telemetryRequestInProgress = false;

const dcTelemetryFields = [
    ["batteryVoltage", "V"],
    ["chargerCurrent", "A"],
    ["inverterCurrent", "A"],
    ["netCurrent", "A"],
    ["netPower", "W"]
];

const acTelemetryFields = [
    ["inputVoltage", "V"],
    ["inputCurrent", "A"],
    ["inputApparentPower", "VA"],
    ["outputVoltage", "V"],
    ["outputCurrent", "A"],
    ["outputApparentPower", "VA"]
];
// ==================================================
// VE.Bus telemetry display helpers
// ==================================================

function setTelemetryStatus(id, message, color)
{
    const element =
        document.getElementById(id);

    element.textContent = message;
    element.className = color;
}

function formatTelemetryMeasurement(value, unit)
{
    if (!Number.isFinite(value))
    {
        return "\u2014";
    }

    return value.toFixed(2) + " " + unit;
}

function setTelemetryMeasurement(id, value, unit)
{
    const element =
        document.getElementById(id);

    const available = Number.isFinite(value);

    element.textContent =
        formatTelemetryMeasurement(value, unit);

    element.classList.toggle(
        "telemetry-unavailable",
        !available
    );
}

function formatTelemetryAge(ageMs)
{
    if (!Number.isSafeInteger(ageMs) ||
        ageMs < 0)
    {
        return "\u2014";
    }

    if (ageMs < 1000)
    {
        return ageMs + " ms";
    }

    return (ageMs / 1000).toFixed(2) + " s";
}

function updateTelemetryGroup(fields, data, valid)
{
    for (const [id, unit] of fields)
    {
        setTelemetryMeasurement(
            id,
            valid ? data[id] : null,
            unit
        );
    }
}

function clearTelemetryMeasurements()
{
    updateTelemetryGroup(
        dcTelemetryFields,
        null,
        false
    );

    updateTelemetryGroup(
        acTelemetryFields,
        null,
        false
    );

    setTelemetryStatus(
        "inverterState",
        "Unknown",
        "muted"
    );

    setTelemetryStatus(
        "shoreStatus",
        "Unknown",
        "muted"
    );

    setTelemetryStatus(
        "dcStatus",
        "DC telemetry unavailable",
        "muted"
    );

    setTelemetryStatus(
        "acStatus",
        "AC telemetry unavailable",
        "muted"
    );
}
    // ==================================================
// VE.Bus telemetry response validation
// ==================================================

function isTelemetryCounter(value)
{
    return Number.isSafeInteger(value) &&
           value >= 0;
}

function isTelemetryAge(value)
{
    return value === null ||
           isTelemetryCounter(value);
}

function validateTelemetryGroup(group, fields)
{
    if (!group ||
        typeof group.valid !== "boolean" ||
        !isTelemetryAge(group.ageMs))
    {
        return false;
    }

    if (group.valid &&
        group.ageMs === null)
    {
        return false;
    }

    for (const [field, unit] of fields)
    {
        const value = group[field];

        if (value !== null &&
            !Number.isFinite(value))
        {
            return false;
        }
    }

    return true;
}

function validateTelemetryResponse(data)
{
    if (!data ||
        data.schemaVersion !== 1 ||
        typeof data.initialized !== "boolean" ||
        typeof data.mk3Connected !== "boolean" ||
        typeof data.snapshotFresh !== "boolean" ||
        !isTelemetryCounter(data.snapshotAgeMs))
    {
        return false;
    }

    if (!validateTelemetryGroup(
            data.dc,
            dcTelemetryFields) ||
        !validateTelemetryGroup(
            data.ac,
            acTelemetryFields))
    {
        return false;
    }

    if (typeof data.ac.state !== "string" ||
        typeof data.ac.shoreStatus !== "string")
    {
        return false;
    }

    const diagnostics = data.diagnostics;

    if (!diagnostics ||
        !isTelemetryCounter(
            diagnostics.consecutiveDCFailures) ||
        !isTelemetryCounter(
            diagnostics.consecutiveACFailures) ||
        typeof diagnostics.recoveryRequested !== "boolean")
    {
        return false;
    }

    return true;
}
    // ==================================================
// VE.Bus telemetry unavailable handling
// ==================================================

function setTelemetryUnavailable(message)
{
    clearTelemetryMeasurements();

    setTelemetryStatus(
        "mk3Status",
        "Unknown",
        "muted"
    );

    setTelemetryStatus(
        "snapshotFreshness",
        "Unknown",
        "muted"
    );

    setTelemetryStatus(
        "snapshotAge",
        "\u2014",
        "muted"
    );

    setTelemetryStatus(
        "dcFailures",
        "\u2014",
        "muted"
    );

    setTelemetryStatus(
        "acFailures",
        "\u2014",
        "muted"
    );

    setTelemetryStatus(
        "recoveryRequested",
        "Unknown",
        "muted"
    );

    setTelemetryStatus(
        "telemetryLastUpdate",
        message,
        "telemetry-note error"
    );
}
    // ==================================================
// VE.Bus telemetry rendering
// ==================================================

function renderTelemetry(data)
{
    const diagnostics = data.diagnostics;

    const snapshotFresh =
        data.initialized &&
        data.snapshotFresh;

    const mk3Connected =
        snapshotFresh &&
        data.mk3Connected &&
        !diagnostics.recoveryRequested;

    const dcValid =
        mk3Connected && data.dc.valid;

    const acValid =
        mk3Connected && data.ac.valid;

    // Update MK3 communication status.

    if (!data.initialized)
    {
        setTelemetryStatus(
            "mk3Status",
            "Not Initialized",
            "error"
        );
    }
    else if (!snapshotFresh)
    {
        setTelemetryStatus(
            "mk3Status",
            "Telemetry Stale",
            "error"
        );
    }
    else if (diagnostics.recoveryRequested)
    {
        setTelemetryStatus(
            "mk3Status",
            "Recovery Requested",
            "pending"
        );
    }
    else if (mk3Connected)
    {
        setTelemetryStatus(
            "mk3Status",
            "Connected",
            "online"
        );
    }
    else
    {
        setTelemetryStatus(
            "mk3Status",
            "Disconnected",
            "pending"
        );
    }

    // Update DC measurements.

    updateTelemetryGroup(
        dcTelemetryFields,
        data.dc,
        dcValid
    );

    setTelemetryStatus(
        "dcStatus",
        dcValid
            ? "Valid | Age: " +
              formatTelemetryAge(data.dc.ageMs)
            : "DC telemetry unavailable",
        dcValid ? "online" : "muted"
    );

    // Update AC measurements.

    updateTelemetryGroup(
        acTelemetryFields,
        data.ac,
        acValid
    );

    setTelemetryStatus(
        "acStatus",
        acValid
            ? "Valid | Age: " +
              formatTelemetryAge(data.ac.ageMs)
            : "AC telemetry unavailable",
        acValid ? "online" : "muted"
    );

    // Update inverter operating state.

    setTelemetryStatus(
        "inverterState",
        acValid ? data.ac.state : "Unknown",
        acValid && data.ac.state !== "Unknown"
            ? "value"
            : "muted"
    );

    // Update shore power status.

    let shoreColor = "muted";

    if (acValid)
    {
        if (data.ac.shoreStatus === "Voltage in range")
        {
            shoreColor = "online";
        }
        else if (
            data.ac.shoreStatus !== "Unknown")
        {
            shoreColor = "pending";
        }
    }

    setTelemetryStatus(
        "shoreStatus",
        acValid ? data.ac.shoreStatus : "Unknown",
        shoreColor
    );

    // Update snapshot diagnostics.

    setTelemetryStatus(
        "snapshotFreshness",
        !data.initialized
            ? "Unknown"
            : snapshotFresh ? "Fresh" : "Stale",
        !data.initialized
            ? "muted"
            : snapshotFresh ? "online" : "error"
    );

    setTelemetryStatus(
        "snapshotAge",
        formatTelemetryAge(data.snapshotAgeMs),
        snapshotFresh ? "value" : "muted"
    );

    setTelemetryStatus(
        "dcFailures",
        snapshotFresh
            ? String(diagnostics.consecutiveDCFailures)
            : "\u2014",
        !snapshotFresh
            ? "muted"
            : diagnostics.consecutiveDCFailures > 0
                ? "pending"
                : "online"
    );

    setTelemetryStatus(
        "acFailures",
        snapshotFresh
            ? String(diagnostics.consecutiveACFailures)
            : "\u2014",
        !snapshotFresh
            ? "muted"
            : diagnostics.consecutiveACFailures > 0
                ? "pending"
                : "online"
    );

    setTelemetryStatus(
        "recoveryRequested",
        !snapshotFresh
            ? "Unknown"
            : diagnostics.recoveryRequested
                ? "Yes"
                : "No",
        !snapshotFresh
            ? "muted"
            : diagnostics.recoveryRequested
                ? "pending"
                : "online"
    );

    // Record the last successful API response.

    setTelemetryStatus(
        "telemetryLastUpdate",
        "API response received: " +
            new Date().toLocaleTimeString(),
        "telemetry-note"
    );
}
    // ==================================================
// VE.Bus telemetry API request
// ==================================================

async function updateTelemetry()
{
    if (telemetryRequestInProgress)
    {
        return;
    }

    telemetryRequestInProgress = true;

    try
    {
        const response = await fetch(
            "/api/telemetry",
            {
                cache: "no-store",
                signal: AbortSignal.timeout(
                    TELEMETRY_REQUEST_TIMEOUT_MS
                )
            }
        );

        if (!response.ok)
        {
            throw new Error(
                "HTTP " + response.status
            );
        }

        const data = await response.json();

        if (!validateTelemetryResponse(data))
        {
            throw new Error(
                "Invalid telemetry response"
            );
        }

        renderTelemetry(data);
    }
    catch (error)
    {
        setTelemetryUnavailable(
            "Telemetry unavailable - retrying..."
        );
    }
    finally
    {
        telemetryRequestInProgress = false;
    }
}
    // ==================================================
// VE.Bus automatic telemetry polling
// ==================================================

async function pollTelemetry()
{
    await updateTelemetry();

    setTimeout(
        pollTelemetry,
        TELEMETRY_REFRESH_MS
    );
}
function setOTAAvailability(allowed, message)
{
    const link =
        document.getElementById("otaLink");

    const status =
        document.getElementById("otaAvailability");

    if (allowed === true)
    {
        link.href = "/ota";

        link.classList.remove("disabled-link");

        link.setAttribute("aria-disabled", "false");

        status.className = "online";
    }
    else
    {
        link.removeAttribute("href");

        link.classList.add("disabled-link");

        link.setAttribute("aria-disabled", "true");

        status.className = "muted";
    }

    status.textContent = message;
}

function showRecovery(title, message)
{
    document.getElementById(
        "recoveryTitle"
    ).textContent = title;

    document.getElementById(
        "recoveryMessage"
    ).textContent = message;

    document.getElementById(
        "recoveryBanner"
    ).classList.remove("hidden");
}

function hideRecovery()
{
    document.getElementById(
        "recoveryBanner"
    ).classList.add("hidden");
}

function setVerificationStatus(message, color)
{
    const status =
        document.getElementById("verificationStatus");

    status.textContent = message;
    status.className = color;
}

function formatCountdown(seconds)
{
    const minutes = Math.floor(seconds / 60);
    const remainder = seconds % 60;

    return String(minutes).padStart(2, "0") +
           ":" +
           String(remainder).padStart(2, "0");
}

async function updateFirmwareStatus()
{
    if (statusRequestInProgress)
    {
        return;
    }

    statusRequestInProgress = true;

    const connection =
        document.getElementById("connectionStatus");

    const button =
        document.getElementById("confirmButton");

    const banner =
        document.getElementById("verificationBanner");

    const countdown =
        document.getElementById("countdown");

    const health =
        document.getElementById("healthStatus");

    try
    {
        const response = await fetch(
            "/api/firmware/status",
            {
                cache: "no-store",
                signal: AbortSignal.timeout(4000)
            }
        );

        if (!response.ok)
        {
            throw new Error("Status request failed");
        }

        const data = await response.json();

        connection.textContent = "Online";
        connection.className = "online";

        document.getElementById(
            "firmwareVersion"
        ).textContent = data.version;

        document.getElementById(
            "buildDate"
        ).textContent = data.buildDate;

        document.getElementById(
            "buildTime"
        ).textContent = data.buildTime;

        document.getElementById(
            "partition"
        ).textContent = data.partition;

        // Default to a safe state.

        firmwareCanConfirm = false;

        button.disabled = true;

        banner.classList.add("hidden");
        banner.classList.remove("ready");

        setOTAAvailability(
            false,
            "Firmware updates unavailable."
        );

        // Validate the status API response.

       // Validate the status API response.

if (typeof data.otaInitialized !== "boolean" ||
    typeof data.rollbackInitialized !== "boolean" ||
    typeof data.pendingVerification !== "boolean" ||
    typeof data.recoveryRequired !== "boolean" ||
    typeof data.canConfirm !== "boolean" ||
    typeof data.canUpload !== "boolean" ||
    typeof data.otaUpdating !== "boolean" ||
    !Number.isSafeInteger(data.remainingSeconds) ||
    data.remainingSeconds < 0)
{
    throw new Error("Incomplete firmware status");
}

// Only clear an existing recovery warning after
// receiving a valid firmware status response.

hideRecovery();

        // Rollback Manager unavailable.

        if (!data.rollbackInitialized)
        {
            setVerificationStatus(
                "Rollback Manager Unavailable",
                "error"
            );

            showRecovery(
                "Rollback Manager Unavailable",
                "The firmware verification state " +
                "cannot be determined."
            );

            setOTAAvailability(
                false,
                "Blocked: Rollback Manager unavailable."
            );

            return;
        }

        // Firmware recovery required.

        if (data.recoveryRequired)
        {
            setVerificationStatus(
                "Recovery Required",
                "error"
            );

            showRecovery(
                "Firmware Recovery Required",
                "Firmware verification timed out and " +
                "automatic rollback was unsuccessful " +
                "or unavailable."
            );

            setOTAAvailability(
                false,
                "Blocked: Firmware recovery required."
            );

            return;
        }

        // Firmware awaiting verification.

        if (data.pendingVerification)
        {
            banner.classList.remove("hidden");

            countdown.textContent =
                formatCountdown(
                    data.remainingSeconds
                );

            firmwareCanConfirm =
                data.canConfirm === true &&
                !data.otaUpdating;

            if (firmwareCanConfirm)
            {
                banner.classList.add("ready");

                setVerificationStatus(
                    "Ready for Confirmation",
                    "value"
                );

                health.textContent =
                    "Firmware ready for confirmation.";
            }
            else
            {
                setVerificationStatus(
                    "Pending Verification",
                    "pending"
                );

                health.textContent =
                    "Waiting for verification requirements...";
            }

            button.disabled =
                confirming || !firmwareCanConfirm;

            setOTAAvailability(
                false,
                "Blocked: Confirm current firmware first."
            );

            return;
        }

        // OTA update in progress.

        if (data.otaUpdating)
        {
            setVerificationStatus(
                "Firmware Update in Progress",
                "pending"
            );

            setOTAAvailability(
                false,
                "A firmware update is already in progress."
            );

            return;
        }

        // Normal firmware verification state.

        // Normal firmware verification state.

        setVerificationStatus(
            "No Verification Pending",
            "online"
        );

        // OTA Manager unavailable.

        if (!data.otaInitialized)
        {
            setOTAAvailability(
                false,
                "Blocked: OTA Manager unavailable."
            );

            return;
        }

        // Firmware update availability.

        if (data.canUpload === true)
        {
            setOTAAvailability(
                true,
                "Firmware updates available."
            );
        }
        else
        {
            setOTAAvailability(
                false,
                "The bridge is not permitting firmware updates."
            );
        }
    }
    catch (error)
    {
        connection.textContent =
            "Bridge status unavailable - retrying...";

        connection.className = "muted";

        setVerificationStatus(
            "Unknown",
            "muted"
        );

        countdown.textContent = "--:--";

        health.textContent =
            "Unable to verify firmware status.";

        firmwareCanConfirm = false;

        button.disabled = true;

        setOTAAvailability(
            false,
            "Blocked: Unable to verify bridge status."
        );
    }
    finally
    {
        statusRequestInProgress = false;
    }
}

async function confirmFirmware()
{
if (confirming || !firmwareCanConfirm)
{
    return;
}
    const tokenInput =
        document.getElementById("otaToken");

    const status =
        document.getElementById("confirmStatus");

    const button =
        document.getElementById("confirmButton");

    if (!tokenInput.value)
    {
        status.textContent = "Enter your OTA password.";
        return;
    }

    if (!confirm("Approve this firmware version?"))
    {
        return;
    }

    confirming = true;
    button.disabled = true;

    status.textContent = "Confirming firmware...";

    try
    {
        const response = await fetch(
            "/api/firmware/confirm",
            {
                method: "POST",
                headers: {
                    "X-OTA-Token": tokenInput.value
                },
                signal: AbortSignal.timeout(10000)
            }
        );

        if (!response.ok)
        {
            throw new Error(await response.text());
        }

        status.textContent =
            "Firmware confirmed successfully.";

        tokenInput.value = "";
    }
    catch (error)
    {
        status.textContent =
            "Confirmation failed or uncertain: " +
            error.message;
    }
    finally
    {
        confirming = false;

        await updateFirmwareStatus();
    }
}

async function pollFirmwareStatus()
{
    await updateFirmwareStatus();

    setTimeout(pollFirmwareStatus, 2000);
}

pollFirmwareStatus();

pollTelemetry();

</script>

</script>

</body>
</html>
)HTML";

    httpd_resp_set_type(
        request,
        "text/html; charset=utf-8"
    );

    httpd_resp_set_hdr(
        request,
        "Cache-Control",
        "no-store"
    );

    return httpd_resp_send(
        request,
        page,
        HTTPD_RESP_USE_STRLEN
    );
}
void WebServer::sampleStackHealth()
{
    const uint32_t freeStackBytes =
        static_cast<uint32_t>(
            uxTaskGetStackHighWaterMark(nullptr)
        );

    // Reject measurements outside the configured
    // HTTP task stack size.

    if (freeStackBytes > HTTP_STACK_SIZE_BYTES)
    {
        return;
    }

    minimumFreeStackBytes.store(freeStackBytes);

    stackMeasurementValid.store(true);
}
HTTPHealthSnapshot WebServer::getHealthSnapshot()
{
    HTTPHealthSnapshot snapshot{};

    snapshot.running = isRunning();

    snapshot.stackSizeBytes =
        HTTP_STACK_SIZE_BYTES;

    if (snapshot.running &&
        stackMeasurementValid.load())
    {
        const uint32_t freeStackBytes =
            minimumFreeStackBytes.load();

        if (freeStackBytes <= HTTP_STACK_SIZE_BYTES)
        {
            snapshot.stackMeasurementValid = true;

            snapshot.minimumFreeStackBytes =
                freeStackBytes;

            snapshot.peakUsedStackBytes =
                HTTP_STACK_SIZE_BYTES -
                freeStackBytes;
        }
    }

    return snapshot;
}
esp_err_t WebServer::begin()
{
    if (isRunning())
    {
        return ESP_OK;
    }
    // Reset health measurements for the new HTTP task.

stackMeasurementValid.store(false);

minimumFreeStackBytes.store(0);
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();

    config.server_port = 80;
config.stack_size = HTTP_STACK_SIZE_BYTES;
config.max_uri_handlers = 12;
config.max_resp_headers = 12;
config.lru_purge_enable = true;
config.recv_wait_timeout = 5;
config.send_wait_timeout = 5;

    ESP_LOGI(TAG, "Starting HTTP server");

    esp_err_t result = httpd_start(
        &server,
        &config
    );

    if (result != ESP_OK)
    {
        server = nullptr;

        return result;
    }

    httpd_uri_t rootUri = {};

    rootUri.uri = "/";
    rootUri.method = HTTP_GET;
    rootUri.handler = &WebServer::rootHandler;
    rootUri.user_ctx = nullptr;

    result = httpd_register_uri_handler(
        server,
        &rootUri
    );

    if (result != ESP_OK)
    {
        httpd_stop(server);

        server = nullptr;

        return result;
    }
// Register the OTA firmware update page.
httpd_uri_t otaPageUri = {};

otaPageUri.uri = "/ota";
otaPageUri.method = HTTP_GET;
otaPageUri.handler = &WebServer::otaPageHandler;
otaPageUri.user_ctx = nullptr;

result = httpd_register_uri_handler(
    server,
    &otaPageUri
);

if (result != ESP_OK)
{
    httpd_stop(server);
    server = nullptr;

    return result;
}

// Register the OTA firmware upload endpoint.
httpd_uri_t otaUploadUri = {};

otaUploadUri.uri = "/api/ota";
otaUploadUri.method = HTTP_POST;
otaUploadUri.handler = &WebServer::otaUploadHandler;
otaUploadUri.user_ctx = nullptr;

result = httpd_register_uri_handler(
    server,
    &otaUploadUri
);

if (result != ESP_OK)
{
    httpd_stop(server);
    server = nullptr;

    return result;
}

ESP_LOGI(TAG, "OTA endpoints registered");
// Register firmware status endpoint.
httpd_uri_t firmwareStatusUri = {};

firmwareStatusUri.uri = "/api/firmware/status";
firmwareStatusUri.method = HTTP_GET;
firmwareStatusUri.handler =
    &WebServer::firmwareStatusHandler;
firmwareStatusUri.user_ctx = nullptr;

result = httpd_register_uri_handler(
    server,
    &firmwareStatusUri
);

if (result != ESP_OK)
{
    httpd_stop(server);
    server = nullptr;

    return result;
}

// Register firmware confirmation endpoint.
httpd_uri_t firmwareConfirmUri = {};

firmwareConfirmUri.uri = "/api/firmware/confirm";
firmwareConfirmUri.method = HTTP_POST;
firmwareConfirmUri.handler =
    &WebServer::firmwareConfirmHandler;
firmwareConfirmUri.user_ctx = nullptr;

result = httpd_register_uri_handler(
    server,
    &firmwareConfirmUri
);

if (result != ESP_OK)
{
    httpd_stop(server);
    server = nullptr;

    return result;
}

ESP_LOGI(TAG, "Firmware verification endpoints registered");
// Register VE.Bus telemetry endpoint.

httpd_uri_t telemetryUri = {};

telemetryUri.uri = "/api/telemetry";
telemetryUri.method = HTTP_GET;
telemetryUri.handler = telemetryHandler;
telemetryUri.user_ctx = nullptr;

esp_err_t telemetryResult =
    httpd_register_uri_handler(
        server,
        &telemetryUri
    );

if (telemetryResult != ESP_OK)
{
    ESP_LOGE(
        TAG,
        "Failed to register telemetry endpoint: %s",
        esp_err_to_name(telemetryResult)
    );

    httpd_stop(server);

    server = nullptr;

    return telemetryResult;
}

ESP_LOGI(TAG, "Telemetry endpoint registered");
// Register system health endpoint.

httpd_uri_t healthUri = {};

healthUri.uri = "/api/health";
healthUri.method = HTTP_GET;
healthUri.handler = &WebServer::healthHandler;
healthUri.user_ctx = nullptr;

result = httpd_register_uri_handler(
    server,
    &healthUri
);

if (result != ESP_OK)
{
    ESP_LOGE(
        TAG,
        "Failed to register health endpoint: %s",
        esp_err_to_name(result)
    );

    httpd_stop(server);

    server = nullptr;

    return result;
}

ESP_LOGI(TAG, "Health endpoint registered");
// Register remote logging endpoints.

httpd_uri_t logsUri = {};

logsUri.uri = "/api/logs";
logsUri.method = HTTP_GET;
logsUri.handler = &WebServer::logsHandler;
logsUri.user_ctx = nullptr;

result = httpd_register_uri_handler(
    server,
    &logsUri
);

if (result != ESP_OK)
{
    httpd_stop(server);
    server = nullptr;

    return result;
}

// Register log download endpoint.

httpd_uri_t logsDownloadUri = {};

logsDownloadUri.uri = "/api/logs/download";
logsDownloadUri.method = HTTP_GET;
logsDownloadUri.handler =
    &WebServer::logsDownloadHandler;
logsDownloadUri.user_ctx = nullptr;

result = httpd_register_uri_handler(
    server,
    &logsDownloadUri
);

if (result != ESP_OK)
{
    httpd_stop(server);
    server = nullptr;

    return result;
}

// Register log clearing endpoint.

httpd_uri_t logsClearUri = {};

logsClearUri.uri = "/api/logs/clear";
logsClearUri.method = HTTP_POST;
logsClearUri.handler =
    &WebServer::logsClearHandler;
logsClearUri.user_ctx = nullptr;

result = httpd_register_uri_handler(
    server,
    &logsClearUri
);

if (result != ESP_OK)
{
    httpd_stop(server);
    server = nullptr;

    return result;
}

ESP_LOGI(TAG, "Remote logging endpoints registered");

// Register diagnostic console page.

httpd_uri_t logsPageUri = {};

logsPageUri.uri = "/logs";
logsPageUri.method = HTTP_GET;
logsPageUri.handler = &WebServer::logsPageHandler;
logsPageUri.user_ctx = nullptr;

result = httpd_register_uri_handler(
    server,
    &logsPageUri
);

if (result != ESP_OK)
{
    httpd_stop(server);
    server = nullptr;

    return result;
}

ESP_LOGI(TAG, "Diagnostic console registered");

// All required HTTP endpoints have been registered.
// Publish web server readiness to other tasks.

running.store(true);

result = beginMDNS();

    if (result != ESP_OK)
    {
        ESP_LOGW(
            TAG,
            "mDNS initialization failed: %s",
            esp_err_to_name(result)
        );
    }

    ESP_LOGI(TAG, "HTTP server started");

    return ESP_OK;
}
bool WebServer::authenticateOTA(
    httpd_req_t* request)
{
    char token[128] = {};

    esp_err_t result = httpd_req_get_hdr_value_str(
        request,
        "X-OTA-Token",
        token,
        sizeof(token)
    );

    if (result != ESP_OK ||
        strcmp(token, WiFiSecrets::OTA_TOKEN) != 0)
    {
        ESP_LOGW(TAG, "Unauthorized OTA request");

        httpd_resp_set_status(
            request,
            "401 Unauthorized"
        );

        httpd_resp_set_type(
            request,
            "text/plain"
        );

        httpd_resp_sendstr(
            request,
            "Invalid OTA credentials"
        );

        return false;
    }

    return true;
}
esp_err_t WebServer::otaUploadHandler(
    httpd_req_t* request)
{
    // Authenticate before performing any flash operations.

    if (!authenticateOTA(request))
    {
        return ESP_FAIL;
    }
    // Verify that the OTA Manager is operational.

if (!OTAManager::isInitialized())
{
    ESP_LOGW(
        TAG,
        "OTA upload rejected: OTA Manager unavailable"
    );

    httpd_resp_set_status(
        request,
        "503 Service Unavailable"
    );

    return httpd_resp_sendstr(
        request,
        "OTA Manager unavailable"
    );
}
    // Verify that rollback management is operational.

    if (!RollbackManager::isInitialized())
    {
        httpd_resp_set_status(
            request,
            "503 Service Unavailable"
        );

        return httpd_resp_sendstr(
            request,
            "Rollback Manager unavailable"
        );
    }

    // Reject updates when firmware recovery is required.

    if (RollbackManager::isRecoveryRequired())
    {
        httpd_resp_set_status(
            request,
            "409 Conflict"
        );

        return httpd_resp_sendstr(
            request,
            "Firmware recovery required"
        );
    }

    // Never overwrite a potential rollback image while
    // the currently running firmware is unverified.

    if (RollbackManager::isPendingVerification())
    {
        httpd_resp_set_status(
            request,
            "409 Conflict"
        );

        return httpd_resp_sendstr(
            request,
            "Current firmware must be confirmed first"
        );
    }

    // Reject concurrent firmware updates.

    if (OTAManager::isUpdating())
    {
        httpd_resp_set_status(
            request,
            "409 Conflict"
        );

        return httpd_resp_sendstr(
            request,
            "OTA update already in progress"
        );
    }

    // Validate the upload content type.

    char contentType[64] = {};

    esp_err_t result = httpd_req_get_hdr_value_str(
        request,
        "Content-Type",
        contentType,
        sizeof(contentType)
    );

    if (result != ESP_OK ||
        strcmp(
            contentType,
            "application/octet-stream"
        ) != 0)
    {
        httpd_resp_set_status(
            request,
            "415 Unsupported Media Type"
        );

        return httpd_resp_sendstr(
            request,
            "Expected application/octet-stream"
        );
    }

    // Validate the firmware size.

    if (request->content_len <
        sizeof(esp_image_header_t))
    {
        return httpd_resp_send_err(
            request,
            HTTPD_400_BAD_REQUEST,
            "Firmware image is too small"
        );
    }

    const esp_partition_t* runningPartition =
        esp_ota_get_running_partition();

    const esp_partition_t* updatePartition =
        esp_ota_get_next_update_partition(nullptr);

    if (runningPartition == nullptr ||
        updatePartition == nullptr ||
        runningPartition->address ==
            updatePartition->address)
    {
        return httpd_resp_send_err(
            request,
            HTTPD_500_INTERNAL_SERVER_ERROR,
            "No suitable OTA partition available"
        );
    }

    if (request->content_len >
        updatePartition->size)
    {
        httpd_resp_set_status(
            request,
            "413 Payload Too Large"
        );

        return httpd_resp_sendstr(
            request,
            "Firmware exceeds OTA partition size"
        );
    }

    // Establish upload limits.

    static constexpr int64_t UPLOAD_TIMEOUT_US =
        150LL * 1000000LL;

    static constexpr unsigned int MAX_TIMEOUTS = 3;

    const int64_t uploadStartUs =
        esp_timer_get_time();

    uint8_t buffer[2048];

    size_t remaining = request->content_len;

    unsigned int timeoutCount = 0;

    bool updateStarted = false;

    ESP_LOGI(
        TAG,
        "Authenticated OTA upload received"
    );

    ESP_LOGI(
        TAG,
        "Firmware size: %lu bytes",
        static_cast<unsigned long>(
            request->content_len
        )
    );

    ESP_LOGI(
        TAG,
        "Target partition: %s",
        updatePartition->label
    );

    // Receive and write firmware data.

    while (remaining > 0)
    {
        // Enforce an overall upload deadline.

        if ((esp_timer_get_time() - uploadStartUs) >=
            UPLOAD_TIMEOUT_US)
        {
            ESP_LOGW(
                TAG,
                "Maximum OTA upload duration exceeded"
            );

            if (updateStarted)
            {
                OTAManager::abortUpdate();
            }

            return ESP_FAIL;
        }

        size_t chunkSize =
            remaining < sizeof(buffer)
                ? remaining
                : sizeof(buffer);

        int received = httpd_req_recv(
            request,
            reinterpret_cast<char*>(buffer),
            chunkSize
        );

        if (received == HTTPD_SOCK_ERR_TIMEOUT)
        {
            timeoutCount++;

            if (timeoutCount < MAX_TIMEOUTS)
            {
                continue;
            }

            ESP_LOGW(TAG, "OTA upload timed out");

            if (updateStarted)
            {
                OTAManager::abortUpdate();
            }

            return ESP_FAIL;
        }

        if (received <= 0)
        {
            ESP_LOGW(
                TAG,
                "OTA connection interrupted"
            );

            if (updateStarted)
            {
                OTAManager::abortUpdate();
            }

            return ESP_FAIL;
        }

        timeoutCount = 0;

        // Validate the first firmware byte before
        // starting any flash erase or write operations.

        if (!updateStarted)
        {
            if (buffer[0] != ESP_IMAGE_HEADER_MAGIC)
            {
                ESP_LOGW(
                    TAG,
                    "Invalid firmware image header"
                );

                return httpd_resp_send_err(
                    request,
                    HTTPD_400_BAD_REQUEST,
                    "Invalid ESP firmware image"
                );
            }

            result = OTAManager::startUpdate(
                request->content_len
            );

            if (result != ESP_OK)
            {
                ESP_LOGE(
                    TAG,
                    "Unable to start OTA: %s",
                    esp_err_to_name(result)
                );

                return httpd_resp_send_err(
                    request,
                    HTTPD_500_INTERNAL_SERVER_ERROR,
                    "Unable to start firmware update"
                );
            }

            updateStarted = true;
        }

        // Write the received firmware chunk.

        result = OTAManager::write(
            buffer,
            static_cast<size_t>(received)
        );

        if (result != ESP_OK)
        {
            OTAManager::abortUpdate();

            return httpd_resp_send_err(
                request,
                HTTPD_500_INTERNAL_SERVER_ERROR,
                "Firmware write failed"
            );
        }

        remaining -= static_cast<size_t>(received);
    }

    // Recheck the deadline before installing the image.

    if ((esp_timer_get_time() - uploadStartUs) >=
        UPLOAD_TIMEOUT_US)
    {
        ESP_LOGW(
            TAG,
            "OTA upload deadline exceeded"
        );

        OTAManager::abortUpdate();

        return ESP_FAIL;
    }

    // Validate and select the new firmware.

    result = OTAManager::finishUpdate();

    if (result != ESP_OK)
    {
        ESP_LOGE(
            TAG,
            "OTA validation failed: %s",
            esp_err_to_name(result)
        );

        return httpd_resp_send_err(
            request,
            HTTPD_500_INTERNAL_SERVER_ERROR,
            "Firmware validation or installation failed"
        );
    }

    ESP_LOGI(TAG, "Firmware upload successful");

    httpd_resp_set_type(
        request,
        "application/json"
    );

    httpd_resp_set_hdr(
        request,
        "Cache-Control",
        "no-store"
    );

    result = httpd_resp_sendstr(
        request,
        "{\"success\":true,"
        "\"message\":\"Firmware installed. Restarting.\"}"
    );

    ESP_LOGI(TAG, "Restarting in 2 seconds");

    vTaskDelay(pdMS_TO_TICKS(2000));

    esp_restart();

    return result;
}
esp_err_t WebServer::otaPageHandler(
    httpd_req_t* request)
{
    static const char page[] = R"HTML(
<!DOCTYPE html>
<html lang="en">
<head>
    <meta charset="UTF-8">
    <meta name="viewport"
          content="width=device-width, initial-scale=1">

    <title>VE.Bus Bridge - Firmware Update</title>

    <style>
        body {
            background: #111827;
            color: #e5e7eb;
            font-family: Arial, sans-serif;
            max-width: 700px;
            margin: 40px auto;
            padding: 20px;
        }

        h1 {
            color: #60a5fa;
        }

        .card {
            background: #1f2937;
            border-radius: 12px;
            padding: 24px;
            margin-top: 20px;
        }

        label {
            display: block;
            margin-top: 20px;
            margin-bottom: 8px;
        }

        input {
            box-sizing: border-box;
            width: 100%;
            padding: 12px;
            background: #374151;
            color: #ffffff;
            border: 1px solid #4b5563;
            border-radius: 6px;
        }

        button {
            background: #2563eb;
            color: white;
            border: none;
            border-radius: 6px;
            padding: 12px 24px;
            margin-top: 24px;
            cursor: pointer;
            font-size: 16px;
        }

        button:disabled {
            background: #4b5563;
            cursor: not-allowed;
        }

        progress {
            width: 100%;
            height: 24px;
            margin-top: 24px;
            accent-color: #22c55e;
        }

        #status {
            margin-top: 16px;
            overflow-wrap: anywhere;
        }

        .muted {
            color: #9ca3af;
        }

        a {
            color: #60a5fa;
        }
      .online {
    color: #4ade80;
}

.error {
    color: #f87171;
}

.pending {
    color: #fbbf24;
}

.value {
    color: #60a5fa;
    font-weight: bold;
}

input:disabled {
    opacity: 0.6;
    cursor: not-allowed;
}      
    </style>
</head>

<body>

    <h1>Camper Sentinel</h1>

    <h2>VE.Bus Bridge - Firmware Update</h2>

    <a href="/">Back to Dashboard</a>
    <div class="card">

    <h3>Current Firmware</h3>

    <p>
        Version:
        <span id="firmwareVersion"
              class="value">--</span>
    </p>

    <p>
        Build Date:
        <span id="buildDate"
              class="value">--</span>
    </p>

    <p>
        Build Time:
        <span id="buildTime"
              class="value">--</span>
    </p>

    <p>
        Active Partition:
        <span id="activePartition"
              class="value">--</span>
    </p>

    <p>
        Update Availability:
        <span id="updateAvailability"
              class="muted">Checking...</span>
    </p>

    <p id="availabilityMessage"
       class="muted">
        Checking bridge firmware status...
    </p>

</div>
    <div class="card">

        <label for="firmware">
            Select Firmware Binary
        </label>

        <input type="file"
               id="firmware"
               accept=".bin">

        <label for="token">
            OTA Password
        </label>

        <input type="password"
               id="token"
               autocomplete="off">

        <button id="uploadButton"
        onclick="uploadFirmware()"
        disabled>
    Upload Firmware
</button>

        <progress id="progress"
                  value="0"
                  max="100">
        </progress>

       <div id="status">
    Waiting for bridge status...
</div>

        <p class="muted">
            Maximum firmware size: 6 MB.
            Do not disconnect power during an update.
        </p>

    </div>

<script>

const MAX_FIRMWARE_SIZE = 6291456;

let firmwareCanUpload = false;
let uploadInProgress = false;
let restartPending = false;
let statusRequestInProgress = false;


// ==================================================
// Upload control state
// ==================================================

function updateControls()
{
    const busy =
        uploadInProgress || restartPending;

    document.getElementById(
        "uploadButton"
    ).disabled =
        busy || !firmwareCanUpload;

    document.getElementById(
        "firmware"
    ).disabled = busy;

    document.getElementById(
        "token"
    ).disabled = busy;
}


// ==================================================
// Firmware update availability
// ==================================================

function setAvailability(allowed, title, message, color)
{
    firmwareCanUpload = allowed === true;

    const availability =
        document.getElementById(
            "updateAvailability"
        );

    availability.textContent = title;
    availability.className = color;

    document.getElementById(
        "availabilityMessage"
    ).textContent = message;

    updateControls();
}


// ==================================================
// Retrieve firmware status
// ==================================================

async function checkFirmwareStatus()
{
    if (statusRequestInProgress || restartPending)
    {
        return false;
    }

    statusRequestInProgress = true;

    try
    {
        const response = await fetch(
            "/api/firmware/status",
            {
                cache: "no-store",
                signal: AbortSignal.timeout(4000)
            }
        );

        if (!response.ok)
        {
            throw new Error(
                "Firmware status request failed"
            );
        }

        const data = await response.json();

        // Reject incomplete status responses.

if (typeof data.otaInitialized !== "boolean" ||
    typeof data.rollbackInitialized !== "boolean" ||
    typeof data.pendingVerification !== "boolean" ||
    typeof data.recoveryRequired !== "boolean" ||
    typeof data.otaUpdating !== "boolean" ||
    typeof data.canUpload !== "boolean")
        {
            throw new Error(
                "Incomplete firmware status response"
            );
        }

        document.getElementById(
            "firmwareVersion"
        ).textContent = data.version;

        document.getElementById(
            "buildDate"
        ).textContent = data.buildDate;

        document.getElementById(
            "buildTime"
        ).textContent = data.buildTime;

        document.getElementById(
            "activePartition"
        ).textContent = data.partition;

        // Rollback Manager unavailable.

        if (!data.rollbackInitialized)
        {
            setAvailability(
                false,
                "Unavailable",
                "Rollback Manager is unavailable.",
                "error"
            );

            return false;
        }

        // Firmware recovery required.

        if (data.recoveryRequired)
        {
            setAvailability(
                false,
                "Recovery Required",
                "Firmware recovery is required. " +
                "Do not restart or disconnect power.",
                "error"
            );

            return false;
        }

        // Firmware awaiting verification.

        if (data.pendingVerification)
        {
            setAvailability(
                false,
                "Verification Pending",
                "Confirm the current firmware from " +
                "the dashboard before uploading.",
                "pending"
            );

            return false;
        }

        // Another OTA update is running.

        if (data.otaUpdating)
        {
            setAvailability(
                false,
                "Update in Progress",
                "Another firmware update is in progress.",
                "pending"
            );

            return false;
        }
// OTA Manager unavailable.

if (!data.otaInitialized)
{
    setAvailability(
        false,
        "Unavailable",
        "OTA Manager unavailable. " +
        "Firmware uploads are disabled.",
        "error"
    );

    return false;
}
        // Final server authorization check.

        if (data.canUpload !== true)
        {
            setAvailability(
                false,
                "Blocked",
                "The bridge is not permitting updates.",
                "error"
            );

            return false;
        }

        setAvailability(
            true,
            "Available",
            "The bridge is ready for a firmware update.",
            "online"
        );

        return true;
    }
    catch (error)
    {
        setAvailability(
            false,
            "Unknown",
            "Unable to verify bridge status. " +
            "Firmware uploads are disabled.",
            "error"
        );

        return false;
    }
    finally
    {
        statusRequestInProgress = false;
    }
}


// ==================================================
// Firmware status polling
// ==================================================

async function pollFirmwareStatus()
{
    if (!uploadInProgress && !restartPending)
    {
        await checkFirmwareStatus();
    }

    setTimeout(pollFirmwareStatus, 2000);
}


// ==================================================
// Upload failure handling
// ==================================================

async function handleUploadFailure(message)
{
    const status =
        document.getElementById("status");

    status.textContent = message;
    status.className = "error";

    // Require a fresh status response before
    // allowing another upload.

    firmwareCanUpload = false;

    updateControls();

    await checkFirmwareStatus();

    uploadInProgress = false;

    updateControls();
}


// ==================================================
// Firmware upload
// ==================================================

async function uploadFirmware()
{
    if (uploadInProgress ||
        restartPending ||
        !firmwareCanUpload ||
        statusRequestInProgress)
    {
        return;
    }

    const file =
        document.getElementById("firmware").files[0];

    const token =
        document.getElementById("token").value;

    const progress =
        document.getElementById("progress");

    const status =
        document.getElementById("status");

    status.className = "";

    // Validate file selection.

    if (!file)
    {
        status.textContent =
            "Select a firmware file.";

        return;
    }

    if (!file.name.toLowerCase().endsWith(".bin"))
    {
        status.textContent =
            "Select a .bin file.";

        return;
    }

    if (file.size === 0 ||
        file.size > MAX_FIRMWARE_SIZE)
    {
        status.textContent =
            "Invalid firmware size.";

        return;
    }

    if (!token)
    {
        status.textContent =
            "Enter your OTA password.";

        return;
    }

    // Prevent duplicate submissions.

    uploadInProgress = true;

    updateControls();

    const approved = confirm(
        "Install firmware and restart the bridge?\n\n" +
        "File: " + file.name + "\n" +
        "Size: " + file.size.toLocaleString() + " bytes"
    );

    if (!approved)
    {
        uploadInProgress = false;

        updateControls();

        return;
    }

    // Recheck server status immediately before upload.

    status.textContent =
        "Checking firmware update availability...";

    const allowed = await checkFirmwareStatus();

    if (!allowed)
    {
        uploadInProgress = false;

        status.textContent =
            "Upload blocked. Check update availability.";

        status.className = "error";

        updateControls();

        return;
    }

    progress.value = 0;

    status.textContent =
        "Starting firmware upload...";

    try
    {
        const xhr = new XMLHttpRequest();

        xhr.open("POST", "/api/ota", true);

        xhr.setRequestHeader(
            "Content-Type",
            "application/octet-stream"
        );

        xhr.setRequestHeader(
            "X-OTA-Token",
            token
        );

        xhr.timeout = 180000;

        // Upload progress.

        xhr.upload.onprogress = function(event)
        {
            if (event.lengthComputable)
            {
                const percent = Math.round(
                    event.loaded * 100 / event.total
                );

                progress.value = percent;

                status.textContent =
                    "Uploading firmware: " +
                    percent + "%";
            }
        };

        xhr.upload.onload = function()
        {
            status.textContent =
                "Upload complete. Validating firmware...";
        };

        // Server response.

        xhr.onload = function()
        {
            if (xhr.status === 200)
            {
                restartPending = true;
                uploadInProgress = false;
                firmwareCanUpload = false;

                progress.value = 100;

                status.className = "online";

                status.textContent =
                    "Firmware installed successfully. " +
                    "Bridge restarting...";

                document.getElementById(
                    "token"
                ).value = "";

                setAvailability(
                    false,
                    "Restarting",
                    "Return to the dashboard to verify " +
                    "and confirm the new firmware.",
                    "pending"
                );

                updateControls();

                setTimeout(function()
                {
                    window.location.href = "/";
                }, 20000);
            }
            else
            {
                handleUploadFailure(
                    "Update failed (HTTP " +
                    xhr.status + "): " +
                    xhr.responseText
                );
            }
        };

        // Connection failures.

        xhr.onerror =
        xhr.ontimeout =
        xhr.onabort = function()
        {
            handleUploadFailure(
                "Upload result uncertain. " +
                "Check the bridge firmware version " +
                "and verification status before retrying."
            );
        };

        xhr.send(file);
    }
    catch (error)
    {
        await handleUploadFailure(
            "Unable to start upload: " +
            error.message
        );
    }
}


// ==================================================
// Page initialization
// ==================================================

updateControls();

pollFirmwareStatus();

</script>

</body>
</html>
)HTML";

    httpd_resp_set_type(
        request,
        "text/html; charset=utf-8"
    );

    httpd_resp_set_hdr(
        request,
        "Cache-Control",
        "no-store"
    );

    return httpd_resp_send(
        request,
        page,
        HTTPD_RESP_USE_STRLEN
    );
}
// ==================================================
// JSON Telemetry Helpers
// ==================================================

static void formatTelemetryValue(
    char* buffer,
    size_t bufferSize,
    bool valid,
    double value)
{
    if (!valid || !std::isfinite(value))
    {
        snprintf(buffer, bufferSize, "null");

        return;
    }

    snprintf(buffer, bufferSize, "%.2f", value);
}
static void formatTelemetryAge(
    char* buffer,
    size_t bufferSize,
    bool valid,
    uint32_t nowMs,
    uint32_t lastUpdateMs)
{
    if (!valid)
    {
        snprintf(buffer, bufferSize, "null");

        return;
    }

    const uint32_t ageMs =
        nowMs - lastUpdateMs;

    snprintf(
        buffer,
        bufferSize,
        "%" PRIu32,
        ageMs
    );
}
// ==================================================
// VE.Bus Telemetry API
// ==================================================

esp_err_t WebServer::telemetryHandler(httpd_req_t* req)
{
    sampleStackHealth();
    httpd_resp_set_type(req, "application/json");

    httpd_resp_set_hdr(
        req,
        "Cache-Control",
        "no-store"
    );

    VEBusSnapshot snapshot{};

    if (!VEBusMonitor::getSnapshot(snapshot))
    {
        httpd_resp_set_status(
            req,
            "503 Service Unavailable"
        );

        return httpd_resp_sendstr(
            req,
            "{\"error\":\"Telemetry snapshot unavailable\"}"
        );
    }

    const uint32_t nowMs =
        static_cast<uint32_t>(
            esp_timer_get_time() / 1000
        );

    const uint32_t snapshotAgeMs =
        nowMs - snapshot.snapshotTimeMs;

    const bool snapshotFresh =
    snapshotAgeMs < VEBusMonitor::TELEMETRY_TIMEOUT_MS;

const auto& dc = snapshot.telemetry.dc;
const auto& ac = snapshot.telemetry.ac;

const bool mk3Connected =
    snapshotFresh &&
    snapshot.telemetry.mk3Connected &&
    !snapshot.recoveryRequested;

const bool dcValid =
    mk3Connected &&
    dc.valid &&
    (nowMs - dc.lastUpdateMs) <
        VEBusMonitor::TELEMETRY_TIMEOUT_MS;

const bool acValid =
    mk3Connected &&
    ac.valid &&
    (nowMs - ac.lastUpdateMs) <
        VEBusMonitor::TELEMETRY_TIMEOUT_MS;

    // DC telemetry buffers.

    char dcAge[16];
    char batteryVoltage[32];
    char inverterCurrent[32];
    char chargerCurrent[32];
    char netCurrent[32];
    char netPower[32];

    // AC telemetry buffers.

    char acAge[16];
    char inputVoltage[32];
    char inputCurrent[32];
    char inputApparentPower[32];
    char outputVoltage[32];
    char outputCurrent[32];
    char outputApparentPower[32];

    // Format DC telemetry.

    formatTelemetryAge(
        dcAge, sizeof(dcAge),
        dcValid, nowMs, dc.lastUpdateMs
    );

    formatTelemetryValue(
        batteryVoltage, sizeof(batteryVoltage),
        dcValid, dc.batteryVoltage
    );

    formatTelemetryValue(
        inverterCurrent, sizeof(inverterCurrent),
        dcValid, dc.inverterCurrent
    );

    formatTelemetryValue(
        chargerCurrent, sizeof(chargerCurrent),
        dcValid, dc.chargerCurrent
    );

    formatTelemetryValue(
        netCurrent, sizeof(netCurrent),
        dcValid, dc.netCurrent
    );

    formatTelemetryValue(
        netPower, sizeof(netPower),
        dcValid, dc.netPower
    );

    // Format AC telemetry.

    formatTelemetryAge(
        acAge, sizeof(acAge),
        acValid, nowMs, ac.lastUpdateMs
    );

    formatTelemetryValue(
        inputVoltage, sizeof(inputVoltage),
        acValid, ac.inputVoltage
    );

    formatTelemetryValue(
        inputCurrent, sizeof(inputCurrent),
        acValid, ac.inputCurrent
    );

    formatTelemetryValue(
        inputApparentPower, sizeof(inputApparentPower),
        acValid, ac.inputApparentPower
    );

    formatTelemetryValue(
        outputVoltage, sizeof(outputVoltage),
        acValid, ac.outputVoltage
    );

    formatTelemetryValue(
        outputCurrent, sizeof(outputCurrent),
        acValid, ac.outputCurrent
    );

    formatTelemetryValue(
        outputApparentPower, sizeof(outputApparentPower),
        acValid, ac.outputApparentPower
    );

    const char* state =
        acValid
            ? VEBusProtocol::stateToString(ac.state)
            : "Unknown";

    const char* shoreStatus =
        acValid
            ? VEBusProtocol::shoreStatusToString(ac.shoreStatus)
            : "Unknown";

    // Serialize telemetry snapshot.

    char response[1536];

    const int length = snprintf(
        response,
        sizeof(response),

        "{"
            "\"schemaVersion\":1,"
            "\"initialized\":%s,"
            "\"mk3Connected\":%s,"
            "\"snapshotAgeMs\":%" PRIu32 ","
            "\"snapshotFresh\":%s,"

            "\"dc\":{"
                "\"valid\":%s,"
                "\"ageMs\":%s,"
                "\"batteryVoltage\":%s,"
                "\"inverterCurrent\":%s,"
                "\"chargerCurrent\":%s,"
                "\"netCurrent\":%s,"
                "\"netPower\":%s"
            "},"

            "\"ac\":{"
                "\"valid\":%s,"
                "\"ageMs\":%s,"
                "\"inputVoltage\":%s,"
                "\"inputCurrent\":%s,"
                "\"inputApparentPower\":%s,"
                "\"outputVoltage\":%s,"
                "\"outputCurrent\":%s,"
                "\"outputApparentPower\":%s,"
                "\"state\":\"%s\","
                "\"shoreStatus\":\"%s\""
            "},"

            "\"diagnostics\":{"
                "\"consecutiveDCFailures\":%" PRIu32 ","
                "\"consecutiveACFailures\":%" PRIu32 ","
                "\"recoveryRequested\":%s"
            "}"
        "}",

        snapshot.initialized ? "true" : "false",
        mk3Connected ? "true" : "false",
        snapshotAgeMs,
        snapshotFresh ? "true" : "false",

        dcValid ? "true" : "false",
        dcAge,
        batteryVoltage,
        inverterCurrent,
        chargerCurrent,
        netCurrent,
        netPower,

        acValid ? "true" : "false",
        acAge,
        inputVoltage,
        inputCurrent,
        inputApparentPower,
        outputVoltage,
        outputCurrent,
        outputApparentPower,
        state,
        shoreStatus,

        snapshot.consecutiveDCFailures,
        snapshot.consecutiveACFailures,
        snapshot.recoveryRequested ? "true" : "false"
    );

    // Prevent incomplete JSON responses.

    if (length < 0 ||
        static_cast<size_t>(length) >= sizeof(response))
    {
        ESP_LOGE(TAG, "Telemetry JSON serialization failed");

        httpd_resp_set_status(
            req,
            "500 Internal Server Error"
        );

        return httpd_resp_sendstr(
            req,
            "{\"error\":\"Telemetry serialization failed\"}"
        );
    }

    return httpd_resp_send(
        req,
        response,
        length
    );
}
esp_err_t WebServer::healthHandler(
    httpd_req_t* req)
{
    sampleStackHealth();

    const HealthSnapshot snapshot =
        HealthMonitor::getSnapshot();

    // Format optional Wi-Fi measurements.

    char rssi[16] = "null";

    if (snapshot.wifi.rssiValid)
    {
        snprintf(
            rssi,
            sizeof(rssi),
            "%d",
            static_cast<int>(snapshot.wifi.rssi)
        );
    }

    // Format optional VE.Bus measurements.

    const char* mk3Connected = "null";
    const char* recoveryRequested = "null";

    char dcFailures[16] = "null";
    char acFailures[16] = "null";

    if (snapshot.vebusSnapshotValid &&
        snapshot.vebusSnapshotFresh)
    {
        mk3Connected =
            snapshot.mk3Connected ? "true" : "false";

        recoveryRequested =
            snapshot.mk3RecoveryRequested ?
                "true" : "false";

        snprintf(
            dcFailures,
            sizeof(dcFailures),
            "%" PRIu32,
            snapshot.consecutiveDCFailures
        );

        snprintf(
            acFailures,
            sizeof(acFailures),
            "%" PRIu32,
            snapshot.consecutiveACFailures
        );
    }

    // Format optional HTTP stack measurements.

    char minimumFreeStack[16] = "null";
    char peakUsedStack[16] = "null";

    if (snapshot.http.stackMeasurementValid)
    {
        snprintf(
            minimumFreeStack,
            sizeof(minimumFreeStack),
            "%" PRIu32,
            snapshot.http.minimumFreeStackBytes
        );

        snprintf(
            peakUsedStack,
            sizeof(peakUsedStack),
            "%" PRIu32,
            snapshot.http.peakUsedStackBytes
        );
    }

    // Construct the JSON response.

    char response[2048];

    const int length = snprintf(
        response,
        sizeof(response),

        "{"
            "\"schemaVersion\":1,"

            "\"system\":{"
                "\"uptimeSeconds\":%" PRIu64 ","
                "\"resetReason\":%d,"
                "\"resetReasonText\":\"%s\""
            "},"

            "\"memory\":{"
                "\"internal\":{"
                    "\"totalBytes\":%zu,"
                    "\"freeBytes\":%zu,"
                    "\"minimumFreeBytes\":%zu,"
                    "\"largestFreeBlockBytes\":%zu"
                "},"
                "\"psram\":{"
                    "\"totalBytes\":%zu,"
                    "\"freeBytes\":%zu,"
                    "\"minimumFreeBytes\":%zu,"
                    "\"largestFreeBlockBytes\":%zu"
                "}"
            "},"

            "\"wifi\":{"
                "\"connected\":%s,"
                "\"rssi\":%s,"
                "\"connectionAttempts\":%" PRIu32 ","
                "\"successfulConnections\":%" PRIu32 ","
                "\"disconnections\":%" PRIu32 ","
                "\"reconnections\":%" PRIu32 ","
                "\"lastDisconnectReason\":%" PRIu32
            "},"

            "\"mk3\":{"
                "\"snapshotValid\":%s,"
                "\"snapshotFresh\":%s,"
                "\"connected\":%s,"
                "\"recoveryRequested\":%s,"
                "\"consecutiveDCFailures\":%s,"
                "\"consecutiveACFailures\":%s,"
                "\"connectionAttempts\":%" PRIu32 ","
                "\"successfulConnections\":%" PRIu32 ","
                "\"failedConnections\":%" PRIu32 ","
                "\"reconnections\":%" PRIu32 ","
                "\"connectionLosses\":%" PRIu32 ","
                "\"recoveryRequests\":%" PRIu32 ","
                "\"successfulDCPolls\":%" PRIu32 ","
                "\"failedDCPolls\":%" PRIu32 ","
                "\"successfulACPolls\":%" PRIu32 ","
                "\"failedACPolls\":%" PRIu32
            "},"

            "\"http\":{"
                "\"running\":%s,"
                "\"stackMeasurementValid\":%s,"
                "\"stackSizeBytes\":%" PRIu32 ","
                "\"minimumFreeStackBytes\":%s,"
                "\"peakUsedStackBytes\":%s"
            "}"
        "}",

        // System

        snapshot.uptimeSeconds,
        static_cast<int>(snapshot.resetReason),
        HealthMonitor::resetReasonToString(
            snapshot.resetReason
        ),

        // Internal memory

        snapshot.internalHeapTotal,
        snapshot.internalHeapFree,
        snapshot.internalHeapMinimum,
        snapshot.internalHeapLargestBlock,

        // PSRAM

        snapshot.psramTotal,
        snapshot.psramFree,
        snapshot.psramMinimum,
        snapshot.psramLargestBlock,

        // Wi-Fi

        snapshot.wifi.connected ? "true" : "false",
        rssi,
        snapshot.wifi.connectionAttempts,
        snapshot.wifi.successfulConnections,
        snapshot.wifi.disconnections,
        snapshot.wifi.reconnections,
        snapshot.wifi.lastDisconnectReason,

        // MK3 current communication state

        snapshot.vebusSnapshotValid ?
            "true" : "false",

        snapshot.vebusSnapshotFresh ?
            "true" : "false",

        mk3Connected,
        recoveryRequested,
        dcFailures,
        acFailures,

        // MK3 lifetime statistics

        snapshot.mk3.connectionAttempts,
        snapshot.mk3.successfulConnections,
        snapshot.mk3.failedConnections,
        snapshot.mk3.reconnections,
        snapshot.mk3.connectionLosses,
        snapshot.mk3.recoveryRequests,
        snapshot.mk3.successfulDCPolls,
        snapshot.mk3.failedDCPolls,
        snapshot.mk3.successfulACPolls,
        snapshot.mk3.failedACPolls,

        // HTTP server

        snapshot.http.running ?
            "true" : "false",

        snapshot.http.stackMeasurementValid ?
            "true" : "false",

        snapshot.http.stackSizeBytes,
        minimumFreeStack,
        peakUsedStack
    );

    // Reject formatting errors or truncated JSON.

    if (length < 0 ||
        static_cast<size_t>(length) >= sizeof(response))
    {
        ESP_LOGE(
            TAG,
            "Health JSON formatting failed"
        );

        return httpd_resp_send_err(
            req,
            HTTPD_500_INTERNAL_SERVER_ERROR,
            "Health JSON formatting failed"
        );
    }

    // Prevent clients from caching health data.

    httpd_resp_set_type(
        req,
        "application/json"
    );

    httpd_resp_set_hdr(
        req,
        "Cache-Control",
        "no-store"
    );

    const esp_err_t result =
        httpd_resp_send(
            req,
            response,
            length
        );

    // Capture stack usage incurred during this request.

    sampleStackHealth();

    return result;
}
esp_err_t WebServer::firmwareStatusHandler(
    httpd_req_t* request)
{
    sampleStackHealth();
    const esp_app_desc_t* app =
        esp_app_get_description();

    const esp_partition_t* partition =
        esp_ota_get_running_partition();

    const bool otaInitialized =
        OTAManager::isInitialized();

    const bool rollbackInitialized =
        RollbackManager::isInitialized();

    const bool pending =
        RollbackManager::isPendingVerification();

    const bool recoveryRequired =
        RollbackManager::isRecoveryRequired();

    const bool otaUpdating =
        OTAManager::isUpdating();

    const bool canConfirm =
        rollbackInitialized &&
        pending &&
        !recoveryRequired &&
        !otaUpdating &&
        RollbackManager::canConfirm();

    const bool canUpload =
        otaInitialized &&
        rollbackInitialized &&
        !pending &&
        !recoveryRequired &&
        !otaUpdating;

    const uint32_t remaining =
        RollbackManager::getRemainingTimeMs();

    char response[768];

    const int length = snprintf(
        response,
        sizeof(response),
        "{"
        "\"version\":\"%s\","
        "\"buildDate\":\"%s\","
        "\"buildTime\":\"%s\","
        "\"partition\":\"%s\","
        "\"otaInitialized\":%s,"
        "\"rollbackInitialized\":%s,"
        "\"pendingVerification\":%s,"
        "\"recoveryRequired\":%s,"
        "\"canConfirm\":%s,"
        "\"canUpload\":%s,"
        "\"otaUpdating\":%s,"
        "\"remainingSeconds\":%lu"
        "}",
        app->version,
        app->date,
        app->time,
        partition != nullptr
            ? partition->label
            : "unknown",
        otaInitialized ? "true" : "false",
        rollbackInitialized ? "true" : "false",
        pending ? "true" : "false",
        recoveryRequired ? "true" : "false",
        canConfirm ? "true" : "false",
        canUpload ? "true" : "false",
        otaUpdating ? "true" : "false",
        static_cast<unsigned long>(
            (remaining + 999) / 1000
        )
    );

    // Ensure that the complete JSON response
    // fits within the response buffer.

    if (length < 0 ||
        static_cast<size_t>(length) >= sizeof(response))
    {
        ESP_LOGE(
            TAG,
            "Firmware status response formatting failed"
        );

        return httpd_resp_send_err(
            request,
            HTTPD_500_INTERNAL_SERVER_ERROR,
            "Unable to generate firmware status"
        );
    }

    httpd_resp_set_type(
        request,
        "application/json"
    );

    httpd_resp_set_hdr(
        request,
        "Cache-Control",
        "no-store"
    );

    return httpd_resp_send(
        request,
        response,
        length
    );
}
esp_err_t WebServer::firmwareConfirmHandler(
    httpd_req_t* request)
{
    if (!authenticateOTA(request))
    {
        return ESP_FAIL;
    }

    if (!RollbackManager::isInitialized())
    {
        httpd_resp_set_status(
            request,
            "503 Service Unavailable"
        );

        return httpd_resp_sendstr(
            request,
            "Rollback Manager unavailable"
        );
    }

    if (RollbackManager::isRecoveryRequired())
    {
        httpd_resp_set_status(
            request,
            "409 Conflict"
        );

        return httpd_resp_sendstr(
            request,
            "Firmware recovery required"
        );
    }

    if (!RollbackManager::isPendingVerification())
    {
        return httpd_resp_send_err(
            request,
            HTTPD_400_BAD_REQUEST,
            "No firmware awaiting verification"
        );
    }

    if (OTAManager::isUpdating())
    {
        httpd_resp_set_status(
            request,
            "409 Conflict"
        );

        return httpd_resp_sendstr(
            request,
            "OTA update already in progress"
        );
    }

    if (!RollbackManager::canConfirm())
    {
        return httpd_resp_send_err(
            request,
            HTTPD_400_BAD_REQUEST,
            "Firmware verification requirements not met"
        );
    }

    esp_err_t result =
        RollbackManager::confirmFirmware();

    if (result != ESP_OK)
    {
        ESP_LOGE(
            TAG,
            "Firmware confirmation failed: %s",
            esp_err_to_name(result)
        );

        return httpd_resp_send_err(
            request,
            HTTPD_500_INTERNAL_SERVER_ERROR,
            "Unable to confirm firmware"
        );
    }

    ESP_LOGI(
        TAG,
        "Firmware confirmed through web interface"
    );

    httpd_resp_set_type(
        request,
        "application/json"
    );

    httpd_resp_set_hdr(
        request,
        "Cache-Control",
        "no-store"
    );

    return httpd_resp_sendstr(
        request,
        "{\"success\":true,"
        "\"message\":\"Firmware confirmed successfully\"}"
    );
}
esp_err_t WebServer::logsHandler(
    httpd_req_t* request)
{
    if (!authenticateOTA(request))
    {
        return ESP_FAIL;
    }

    if (!RemoteLogger::isInitialized())
    {
        httpd_resp_set_status(
            request,
            "503 Service Unavailable"
        );

        return httpd_resp_sendstr(
            request,
            "Remote Logger unavailable"
        );
    }

    const size_t capacity =
        RemoteLogger::BUFFER_SIZE + 1;

    char* snapshot = static_cast<char*>(
        malloc(capacity)
    );

    if (snapshot == nullptr)
    {
        return httpd_resp_send_err(
            request,
            HTTPD_500_INTERNAL_SERVER_ERROR,
            "Unable to allocate log buffer"
        );
    }

    size_t length = 0;

    esp_err_t result = RemoteLogger::copyLogs(
        snapshot,
        capacity,
        length
    );

    // Verify that the snapshot was successful.

    if (result != ESP_OK)
    {
        free(snapshot);

        if (result == ESP_ERR_TIMEOUT)
        {
            httpd_resp_set_status(
                request,
                "503 Service Unavailable"
            );

            return httpd_resp_sendstr(
                request,
                "Log buffer busy. Try again."
            );
        }

        ESP_LOGE(
            TAG,
            "Unable to copy remote logs: %s",
            esp_err_to_name(result)
        );

        return httpd_resp_send_err(
            request,
            HTTPD_500_INTERNAL_SERVER_ERROR,
            "Unable to retrieve remote logs"
        );
    }

    // Prepare diagnostic statistics.

    char bufferSize[24];
    char bytesUsed[24];
    char droppedMessages[24];
    char truncatedMessages[24];

    snprintf(
        bufferSize,
        sizeof(bufferSize),
        "%lu",
        static_cast<unsigned long>(
            RemoteLogger::getBufferSize()
        )
    );

    snprintf(
        bytesUsed,
        sizeof(bytesUsed),
        "%lu",
        static_cast<unsigned long>(length)
    );

    snprintf(
        droppedMessages,
        sizeof(droppedMessages),
        "%lu",
        static_cast<unsigned long>(
            RemoteLogger::getDroppedMessages()
        )
    );

    snprintf(
        truncatedMessages,
        sizeof(truncatedMessages),
        "%lu",
        static_cast<unsigned long>(
            RemoteLogger::getTruncatedMessages()
        )
    );

    // Configure the HTTP response.

    httpd_resp_set_type(
        request,
        "text/plain; charset=utf-8"
    );

    httpd_resp_set_hdr(
        request,
        "Cache-Control",
        "no-store"
    );

    httpd_resp_set_hdr(
        request,
        "X-Log-Buffer-Size",
        bufferSize
    );

    httpd_resp_set_hdr(
        request,
        "X-Log-Bytes-Used",
        bytesUsed
    );

    httpd_resp_set_hdr(
        request,
        "X-Log-Dropped-Messages",
        droppedMessages
    );

    httpd_resp_set_hdr(
        request,
        "X-Log-Truncated-Messages",
        truncatedMessages
    );

    result = httpd_resp_send(
        request,
        snapshot,
        length
    );

    free(snapshot);

    return result;
}
esp_err_t WebServer::logsDownloadHandler(
    httpd_req_t* request)
{
    httpd_resp_set_hdr(
        request,
        "Content-Disposition",
        "attachment; filename=\"vebus-bridge.log\""
    );

    return logsHandler(request);
}
esp_err_t WebServer::logsClearHandler(
    httpd_req_t* request)
{
    if (!authenticateOTA(request))
    {
        return ESP_FAIL;
    }

    if (!RemoteLogger::isInitialized())
    {
        httpd_resp_set_status(
            request,
            "503 Service Unavailable"
        );

        return httpd_resp_sendstr(
            request,
            "Remote Logger unavailable"
        );
    }

    // Attempt to clear the circular buffer.

    esp_err_t result = RemoteLogger::clear();

    if (result != ESP_OK)
    {
        if (result == ESP_ERR_TIMEOUT)
        {
            httpd_resp_set_status(
                request,
                "503 Service Unavailable"
            );

            return httpd_resp_sendstr(
                request,
                "Log buffer busy. Try again."
            );
        }

        ESP_LOGE(
            TAG,
            "Unable to clear remote logs: %s",
            esp_err_to_name(result)
        );

        return httpd_resp_send_err(
            request,
            HTTPD_500_INTERNAL_SERVER_ERROR,
            "Unable to clear remote logs"
        );
    }

    // Record successful clearing as the first
    // diagnostic event following the operation.

    ESP_LOGI(
        TAG,
        "Remote log buffer cleared successfully"
    );

    httpd_resp_set_type(
        request,
        "application/json"
    );

    httpd_resp_set_hdr(
        request,
        "Cache-Control",
        "no-store"
    );

    return httpd_resp_sendstr(
        request,
        "{\"success\":true,"
        "\"message\":\"Log buffer cleared\"}"
    );
}
esp_err_t WebServer::logsPageHandler(
    httpd_req_t* request)
{
    static const char* html = R"HTML(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport"
      content="width=device-width, initial-scale=1.0">

<title>VE.Bus Bridge - Diagnostics</title>

<style>
    * {
        box-sizing: border-box;
    }

    body {
        background: #0f172a;
        color: #e2e8f0;
        font-family: Arial, sans-serif;
        margin: 0;
        padding: 24px;
    }

    .container {
        max-width: 1400px;
        margin: auto;
    }

    h1 {
        margin-bottom: 6px;
    }

    .subtitle {
        color: #94a3b8;
        margin-bottom: 24px;
    }

    .card {
        background: #1e293b;
        border: 1px solid #334155;
        border-radius: 12px;
        padding: 18px;
        margin-bottom: 16px;
    }

    .toolbar {
        display: flex;
        flex-wrap: wrap;
        align-items: center;
        gap: 10px;
    }

    input {
        background: #0f172a;
        color: #e2e8f0;
        border: 1px solid #475569;
        border-radius: 6px;
        padding: 10px;
    }

    button, .button {
        background: #2563eb;
        color: white;
        border: none;
        border-radius: 6px;
        padding: 10px 16px;
        cursor: pointer;
        text-decoration: none;
        font-size: 14px;
    }

    button:hover, .button:hover {
        background: #1d4ed8;
    }

    .secondary {
        background: #475569;
    }

    .danger {
        background: #b91c1c;
    }

    .status {
        color: #94a3b8;
        font-size: 14px;
        margin-top: 14px;
    }

    .online {
        color: #4ade80;
    }

    .offline {
        color: #f87171;
    }

    #console {
        background: #020617;
        border: 1px solid #334155;
        border-radius: 8px;
        padding: 16px;
        height: 65vh;
        min-height: 300px;
        overflow: auto;
        white-space: pre-wrap;
        overflow-wrap: anywhere;
        font-family: Consolas, monospace;
        font-size: 13px;
        line-height: 1.5;
        color: #cbd5e1;
    }

    .log-info {
        color: #86efac;
    }

    .log-warning {
        color: #facc15;
    }

    .log-error {
        color: #f87171;
    }

    .log-debug {
        color: #94a3b8;
    }
        .stats-grid {
    display: grid;
    grid-template-columns:
        repeat(auto-fit, minmax(180px, 1fr));
    gap: 12px;
    margin-bottom: 16px;
}

.stat {
    background: #0f172a;
    border: 1px solid #334155;
    border-radius: 8px;
    padding: 16px;
}

.stat-label {
    color: #94a3b8;
    font-size: 13px;
    margin-bottom: 8px;
}

.stat-value {
    color: #60a5fa;
    font-size: 24px;
    font-weight: bold;
}

.stat-good {
    color: #4ade80;
}

.stat-warning {
    color: #facc15;
}

.stat-error {
    color: #f87171;
}

.stat-unknown {
    color: #94a3b8;
}

.buffer-progress {
    width: 100%;
    height: 18px;
    accent-color: #22c55e;
}

.stats-note {
    color: #94a3b8;
    font-size: 12px;
    margin-top: 12px;
}
</style>
</head>

<body>

<div class="container">

    <h1>Diagnostic Console</h1>

    <div class="subtitle">
        Camper Sentinel | VE.Bus Bridge
    </div>

    <div class="card">

        <div class="toolbar">

            <input
                id="token"
                type="password"
                placeholder="OTA password"
                autocomplete="off">

            <button onclick="connectLogs()">
                Connect
            </button>

            <button
                id="pauseButton"
                class="secondary"
                onclick="togglePause()">
                Pause
            </button>

            <button
                class="secondary"
                onclick="downloadLogs()">
                Download
            </button>

            <button
                class="danger"
                onclick="clearLogs()">
                Clear
            </button>

            <a class="button secondary" href="/">
                Dashboard
            </a>

        </div>

        <br>

        <div class="toolbar">

            <input
                id="filter"
                type="text"
                placeholder="Filter log messages..."
                oninput="renderLogs()">

            <label>
                <input
                    id="autoScroll"
                    type="checkbox"
                    checked>
                Auto-scroll
            </label>

        </div>

        <div id="status" class="status">
            Enter password to connect.
        </div>

    </div>
    <div class="card">

    <h3>Remote Logger Statistics</h3>

    <div class="stats-grid">

        <div class="stat">
            <div class="stat-label">
                Buffer Capacity
            </div>

            <div id="bufferCapacity"
                 class="stat-value stat-unknown">
                --
            </div>
        </div>

        <div class="stat">
            <div class="stat-label">
                Buffer Used
            </div>

            <div id="bufferUsed"
                 class="stat-value stat-unknown">
                --
            </div>
        </div>

        <div class="stat">
            <div class="stat-label">
                Buffer Utilization
            </div>

            <div id="bufferUtilization"
                 class="stat-value stat-unknown">
                --
            </div>
        </div>

        <div class="stat">
            <div class="stat-label">
                Dropped Messages
            </div>

            <div id="droppedMessages"
                 class="stat-value stat-unknown">
                --
            </div>
        </div>

        <div class="stat">
            <div class="stat-label">
                Truncated Messages
            </div>

            <div id="truncatedMessages"
                 class="stat-value stat-unknown">
                --
            </div>
        </div>

    </div>

    <progress id="bufferProgress"
              class="buffer-progress"
              value="0"
              max="100">
    </progress>

    <div id="statsStatus"
         class="stats-note">
        Waiting for logger statistics...
    </div>

    <div class="stats-note">
        Diagnostic counters accumulate since startup.
        Clearing logs does not reset these counters.
        Older logs are overwritten when the buffer is full.
    </div>

</div>
    <div id="console">
        Waiting for connection...
    </div>

</div>

<script>

let connected = false;
let paused = false;
let refreshing = false;
let clearing = false;

let rawLogs = "";
let activeToken = "";

let refreshGeneration = 0;

function setStatus(message, online)
{
    const status = document.getElementById("status");

    status.textContent = message;

    status.className =
        "status " + (online ? "online" : "offline");
}

function getHeaders()
{
    return {
        "X-OTA-Token": activeToken
    };
}
function readNumericHeader(response, name)
{
    const value = response.headers.get(name);

    if (value === null ||
        !/^\d+$/.test(value))
    {
        return null;
    }

    const number = Number(value);

    if (!Number.isSafeInteger(number) ||
        number < 0)
    {
        return null;
    }

    return number;
}

function setStat(id, value, color)
{
    const element =
        document.getElementById(id);

    element.textContent = value;

    element.className =
        "stat-value " + color;
}

function markStatisticsStale(message)
{
    document.getElementById(
        "statsStatus"
    ).textContent = message;
}

function resetStatistics()
{
    setStat(
        "bufferCapacity",
        "--",
        "stat-unknown"
    );

    setStat(
        "bufferUsed",
        "--",
        "stat-unknown"
    );

    setStat(
        "bufferUtilization",
        "--",
        "stat-unknown"
    );

    setStat(
        "droppedMessages",
        "--",
        "stat-unknown"
    );

    setStat(
        "truncatedMessages",
        "--",
        "stat-unknown"
    );

    document.getElementById(
        "bufferProgress"
    ).value = 0;

    markStatisticsStale(
        "Logger statistics unavailable."
    );
}

function updateStatistics(response)
{
    const capacity = readNumericHeader(
        response,
        "X-Log-Buffer-Size"
    );

    const used = readNumericHeader(
        response,
        "X-Log-Bytes-Used"
    );

    const dropped = readNumericHeader(
        response,
        "X-Log-Dropped-Messages"
    );

    const truncated = readNumericHeader(
        response,
        "X-Log-Truncated-Messages"
    );

    if (capacity === null ||
        capacity === 0 ||
        used === null ||
        used > capacity ||
        dropped === null ||
        truncated === null)
    {
        resetStatistics();

        return;
    }

    const utilization =
        (used * 100) / capacity;

    setStat(
        "bufferCapacity",
        capacity.toLocaleString() + " B",
        "stat-good"
    );

    setStat(
        "bufferUsed",
        used.toLocaleString() + " B",
        ""
    );

    setStat(
        "bufferUtilization",
        utilization.toFixed(1) + "%",
        utilization >= 90
            ? "stat-warning"
            : "stat-good"
    );

    setStat(
        "droppedMessages",
        dropped.toLocaleString(),
        dropped > 0
            ? "stat-warning"
            : "stat-good"
    );

    setStat(
        "truncatedMessages",
        truncated.toLocaleString(),
        truncated > 0
            ? "stat-warning"
            : "stat-good"
    );

    document.getElementById(
        "bufferProgress"
    ).value = utilization;

    document.getElementById(
        "statsStatus"
    ).textContent =
        "Statistics updated: " +
        new Date().toLocaleTimeString();
}
async function connectLogs()
{
    if (clearing)
    {
        return;
    }

    const token =
        document.getElementById("token").value;

    if (!token)
    {
        setStatus("Password required.", false);

        return;
    }

    // Invalidate outstanding refresh responses.

    refreshGeneration++;

    activeToken = token;

    connected = true;
    paused = false;

    rawLogs = "";

    renderLogs();

    resetStatistics();

    document.getElementById(
        "pauseButton"
    ).textContent = "Pause";

    setStatus("Connecting...", true);

    await refreshLogs();
}

async function refreshLogs()
{
    if (!connected ||
        paused ||
        refreshing ||
        clearing)
    {
        return;
    }

    refreshing = true;

    const generation = refreshGeneration;

    try
    {
        const response = await fetch(
            "/api/logs",
            {
                headers: getHeaders(),
                cache: "no-store",
                signal: AbortSignal.timeout(5000)
            }
        );

        // Ignore responses from an outdated request.

        if (generation !== refreshGeneration)
        {
            return;
        }

        if (response.status === 401)
        {
            connected = false;
            activeToken = "";

            rawLogs = "";

            renderLogs();

            resetStatistics();

            setStatus(
                "Invalid password.",
                false
            );

            return;
        }

        if (!response.ok)
        {
            throw new Error(
                "HTTP " + response.status +
                ": " + await response.text()
            );
        }

        const logs = await response.text();

        // Recheck after reading the response body.

        if (generation !== refreshGeneration ||
            paused ||
            clearing)
        {
            return;
        }

        rawLogs = logs;

        updateStatistics(response);

        renderLogs();

        const bytes = readNumericHeader(
            response,
            "X-Log-Bytes-Used"
        );

        setStatus(
            "Connected | " +
            (bytes === null
                ? "Unknown"
                : bytes.toLocaleString()) +
            " bytes | Updated " +
            new Date().toLocaleTimeString(),
            true
        );
    }
    catch (error)
    {
        if (generation !== refreshGeneration)
        {
            return;
        }

        markStatisticsStale(
            "Statistics may be outdated. " +
            "Waiting for connection..."
        );

        setStatus(
            "Connection error: " +
            error.message,
            false
        );
    }
    finally
    {
        refreshing = false;
    }
}

function renderLogs()
{
    const consoleElement =
        document.getElementById("console");

    const filter =
        document.getElementById("filter")
            .value.toLowerCase();

    const previousScroll =
        consoleElement.scrollTop;

    const lines = rawLogs
        .replace(/\x1b\[[0-9;]*m/g, "")
        .split("\n");

    const fragment =
        document.createDocumentFragment();

    for (const line of lines)
    {
        if (filter &&
            !line.toLowerCase().includes(filter))
        {
            continue;
        }

        const element =
            document.createElement("div");

        element.textContent = line;

        if (line.startsWith("E "))
        {
            element.className = "log-error";
        }
        else if (line.startsWith("W "))
        {
            element.className = "log-warning";
        }
        else if (line.startsWith("I "))
        {
            element.className = "log-info";
        }
        else if (line.startsWith("D "))
        {
            element.className = "log-debug";
        }

        fragment.appendChild(element);
    }

    consoleElement.replaceChildren(fragment);

    if (document.getElementById("autoScroll").checked)
    {
        consoleElement.scrollTop =
            consoleElement.scrollHeight;
    }
    else
    {
        consoleElement.scrollTop = previousScroll;
    }
}

function togglePause()
{
    if (clearing)
    {
        return;
    }

    paused = !paused;

    // Invalidate any outstanding refresh.

    refreshGeneration++;

    document.getElementById(
        "pauseButton"
    ).textContent =
        paused ? "Resume" : "Pause";

    if (paused)
    {
        setStatus(
            "Log refresh paused.",
            true
        );

        markStatisticsStale(
            "Statistics paused."
        );
    }
    else
    {
        setStatus(
            "Resuming log refresh...",
            true
        );

        refreshLogs();
    }
}

async function downloadLogs()
{
    if (!connected)
    {
        setStatus("Connect first.", false);
        return;
    }

    try
    {
        const response = await fetch(
            "/api/logs/download",
            {
                headers: getHeaders(),
                cache: "no-store",
                signal: AbortSignal.timeout(10000)
            }
        );

        if (!response.ok)
        {
            throw new Error(
                "HTTP " + response.status
            );
        }

        const blob = await response.blob();

        const url = URL.createObjectURL(blob);

        const link = document.createElement("a");

        link.href = url;
        link.download = "vebus-bridge.log";

        document.body.appendChild(link);

        link.click();

        link.remove();

        setTimeout(
            () => URL.revokeObjectURL(url),
            1000
        );
    }
    catch (error)
    {
        setStatus(
            "Download failed: " + error.message,
            false
        );
    }
}

async function clearLogs()
{
    if (!connected)
    {
        setStatus(
            "Connect first.",
            false
        );

        return;
    }

    if (clearing)
    {
        return;
    }

    if (!confirm(
        "Clear all stored diagnostic logs?\n\n" +
        "Diagnostic counters will be retained."
    ))
    {
        return;
    }

    clearing = true;

    // Prevent an outstanding refresh from restoring
    // old log entries after the clear operation.

    refreshGeneration++;

    setStatus(
        "Clearing remote logs...",
        true
    );

    try
    {
        const response = await fetch(
            "/api/logs/clear",
            {
                method: "POST",
                headers: getHeaders(),
                cache: "no-store",
                signal: AbortSignal.timeout(5000)
            }
        );

        if (response.status === 401)
        {
            connected = false;
            activeToken = "";

            rawLogs = "";

            renderLogs();

            resetStatistics();

            setStatus(
                "Invalid password.",
                false
            );

            return;
        }

        if (!response.ok)
        {
            throw new Error(
                "HTTP " + response.status +
                ": " + await response.text()
            );
        }

        const result = await response.json();

        if (result.success !== true)
        {
            throw new Error(
                "Clear operation not confirmed"
            );
        }

        rawLogs = "";

        renderLogs();

        markStatisticsStale(
            "Logs cleared. Awaiting fresh statistics."
        );

        setStatus(
            "Remote logs cleared successfully.",
            true
        );
    }
    catch (error)
    {
        markStatisticsStale(
            "Clear result uncertain. " +
            "Waiting for fresh statistics."
        );

        setStatus(
            "Clear failed or uncertain: " +
            error.message,
            false
        );
    }
    finally
    {
        clearing = false;

        if (connected && !paused)
        {
            await refreshLogs();
        }
    }
}

setInterval(refreshLogs, 2000);

</script>

</body>
</html>
)HTML";

    httpd_resp_set_type(
        request,
        "text/html; charset=utf-8"
    );

    httpd_resp_set_hdr(
        request,
        "Cache-Control",
        "no-store"
    );

    return httpd_resp_send(
        request,
        html,
        HTTPD_RESP_USE_STRLEN
    );
}