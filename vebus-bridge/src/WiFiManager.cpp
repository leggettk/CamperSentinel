#include "WiFiManager.h"

#include "esp_log.h"
#include "nvs_flash.h"

#include <cstring>

static const char* TAG = "WiFiManager";

bool WiFiManager::initialized = false;

std::atomic<bool>
    WiFiManager::connected{false};

std::atomic<bool>
    WiFiManager::stationStarted{false};

std::atomic<uint32_t>
    WiFiManager::retryDelayMs{
        WiFiManager::INITIAL_RETRY_MS
    };

    // ==================================================
// Wi-Fi health counters
// ==================================================

std::atomic<uint32_t>
    WiFiManager::connectionAttempts{0};

std::atomic<uint32_t>
    WiFiManager::successfulConnections{0};

std::atomic<uint32_t>
    WiFiManager::disconnections{0};

std::atomic<uint32_t>
    WiFiManager::reconnections{0};

std::atomic<uint32_t>
    WiFiManager::lastDisconnectReason{0};

esp_netif_t*
    WiFiManager::stationNetif = nullptr;

esp_timer_handle_t
    WiFiManager::reconnectTimer = nullptr;


// ==================================================
// Initialization error reporting
// ==================================================

static esp_err_t reportError(
    const char* operation,
    esp_err_t result)
{
    ESP_LOGE(
        TAG,
        "%s failed: %s",
        operation,
        esp_err_to_name(result)
    );

    return result;
}


// ==================================================
// Connection status
// ==================================================

bool WiFiManager::isConnected()
{
    return connected.load();
}


// ==================================================
// IP address
// ==================================================

esp_err_t WiFiManager::getIPAddress(
    esp_ip4_addr_t& address)
{
    address.addr = 0;

    if (!isConnected() || stationNetif == nullptr)
    {
        return ESP_ERR_INVALID_STATE;
    }

    esp_netif_ip_info_t ipInfo = {};

    esp_err_t result = esp_netif_get_ip_info(
        stationNetif,
        &ipInfo
    );

    if (result == ESP_OK)
    {
        address = ipInfo.ip;
    }

    return result;
}


// ==================================================
// Signal strength
// ==================================================

int8_t WiFiManager::getRSSI()
{
    if (!isConnected())
    {
        return -127;
    }

    wifi_ap_record_t apInfo = {};

    if (esp_wifi_sta_get_ap_info(&apInfo) != ESP_OK)
    {
        return -127;
    }

    return apInfo.rssi;
}
// ==================================================
// Wi-Fi health snapshot
// ==================================================

WiFiHealthSnapshot WiFiManager::getHealthSnapshot()
{
    WiFiHealthSnapshot snapshot{};

    snapshot.connected = isConnected();

    if (snapshot.connected)
    {
        snapshot.rssi = getRSSI();

        snapshot.rssiValid =
            snapshot.rssi != -127;
    }

    snapshot.connectionAttempts =
        connectionAttempts.load();

    snapshot.successfulConnections =
        successfulConnections.load();

    snapshot.disconnections =
        disconnections.load();

    snapshot.reconnections =
        reconnections.load();

    snapshot.lastDisconnectReason =
        lastDisconnectReason.load();

    // Recheck connectivity in case Wi-Fi disconnected
    // while collecting the snapshot.

    snapshot.connected = isConnected();

    if (!snapshot.connected)
    {
        snapshot.rssi = -127;
        snapshot.rssiValid = false;
    }

    return snapshot;
}

// ==================================================
// Wi-Fi initialization
// ==================================================

esp_err_t WiFiManager::begin(
    const char* ssid,
    const char* password)
{
    if (initialized)
    {
        return ESP_OK;
    }

    if (ssid == nullptr || password == nullptr)
    {
        return ESP_ERR_INVALID_ARG;
    }

    if (strlen(ssid) == 0 ||
        strlen(ssid) > 32 ||
        strlen(password) > 64)
    {
        return ESP_ERR_INVALID_ARG;
    }

    ESP_LOGI(TAG, "Initializing Wi-Fi");

    connected.store(false);
    stationStarted.store(false);
    retryDelayMs.store(INITIAL_RETRY_MS);

    // Initialize non-volatile storage.

    esp_err_t result = nvs_flash_init();

    if (result != ESP_OK)
    {
        return reportError(
            "NVS initialization",
            result
        );
    }

    // Initialize TCP/IP networking.

    result = esp_netif_init();

    if (result != ESP_OK)
    {
        return reportError(
            "TCP/IP initialization",
            result
        );
    }

    // Create the default event loop.

    result = esp_event_loop_create_default();

    if (result != ESP_OK &&
        result != ESP_ERR_INVALID_STATE)
    {
        return reportError(
            "Event loop creation",
            result
        );
    }

    // Create the Wi-Fi station interface.

    stationNetif =
        esp_netif_create_default_wifi_sta();

    if (stationNetif == nullptr)
    {
        return reportError(
            "Station interface creation",
            ESP_FAIL
        );
    }

    // Initialize the Wi-Fi driver.

    wifi_init_config_t initConfig =
        WIFI_INIT_CONFIG_DEFAULT();

    result = esp_wifi_init(&initConfig);

    if (result != ESP_OK)
    {
        return reportError(
            "Wi-Fi driver initialization",
            result
        );
    }

    // Create the reconnect timer.

    esp_timer_create_args_t timerArgs = {};

    timerArgs.callback =
        &WiFiManager::reconnectTimerCallback;

    timerArgs.arg = nullptr;

    timerArgs.dispatch_method = ESP_TIMER_TASK;

    timerArgs.name = "wifi_retry";

    result = esp_timer_create(
        &timerArgs,
        &reconnectTimer
    );

    if (result != ESP_OK)
    {
        return reportError(
            "Reconnect timer creation",
            result
        );
    }

    // Register Wi-Fi events.

    result = esp_event_handler_register(
        WIFI_EVENT,
        ESP_EVENT_ANY_ID,
        &WiFiManager::eventHandler,
        nullptr
    );

    if (result != ESP_OK)
    {
        return reportError(
            "Wi-Fi event registration",
            result
        );
    }

    // Register IP address events.

    result = esp_event_handler_register(
        IP_EVENT,
        ESP_EVENT_ANY_ID,
        &WiFiManager::eventHandler,
        nullptr
    );

    if (result != ESP_OK)
    {
        return reportError(
            "IP event registration",
            result
        );
    }

    // Keep credentials in RAM.

    result = esp_wifi_set_storage(
        WIFI_STORAGE_RAM
    );

    if (result != ESP_OK)
    {
        return reportError(
            "Wi-Fi storage configuration",
            result
        );
    }

    // Configure the wireless network.

    wifi_config_t wifiConfig = {};

    memcpy(
        wifiConfig.sta.ssid,
        ssid,
        strlen(ssid)
    );

    memcpy(
        wifiConfig.sta.password,
        password,
        strlen(password)
    );

    wifiConfig.sta.threshold.authmode =
        WIFI_AUTH_WPA2_PSK;

    result = esp_wifi_set_mode(WIFI_MODE_STA);

    if (result != ESP_OK)
    {
        return reportError(
            "Wi-Fi mode configuration",
            result
        );
    }

    result = esp_wifi_set_config(
        WIFI_IF_STA,
        &wifiConfig
    );

    if (result != ESP_OK)
    {
        return reportError(
            "Wi-Fi station configuration",
            result
        );
    }

    // Start the Wi-Fi driver.

    result = esp_wifi_start();

    if (result != ESP_OK)
    {
        return reportError(
            "Wi-Fi startup",
            result
        );
    }

    initialized = true;

    ESP_LOGI(TAG, "Wi-Fi manager initialized");

    ESP_LOGI(
        TAG,
        "Reconnect interval: %lu - %lu ms",
        static_cast<unsigned long>(
            INITIAL_RETRY_MS
        ),
        static_cast<unsigned long>(
            MAX_RETRY_MS
        )
    );

    return ESP_OK;
}


// ==================================================
// Attempt Wi-Fi connection
// ==================================================

void WiFiManager::attemptConnection()
{
    if (!stationStarted.load() || isConnected())
    {
        return;
    }

    connectionAttempts.fetch_add(1);

ESP_LOGI(TAG, "Attempting Wi-Fi connection");

esp_err_t result = esp_wifi_connect();

    if (result != ESP_OK)
    {
        ESP_LOGW(
            TAG,
            "Connection request failed: %s",
            esp_err_to_name(result)
        );

        scheduleReconnect();
    }
}


// ==================================================
// Schedule automatic reconnection
// ==================================================

void WiFiManager::scheduleReconnect()
{
    if (!stationStarted.load() ||
        isConnected() ||
        reconnectTimer == nullptr)
    {
        return;
    }

    if (esp_timer_is_active(reconnectTimer))
    {
        return;
    }

    uint32_t delayMs = retryDelayMs.load();

    esp_err_t result = esp_timer_start_once(
        reconnectTimer,
        static_cast<uint64_t>(delayMs) * 1000ULL
    );

    if (result != ESP_OK)
    {
        ESP_LOGW(
            TAG,
            "Unable to schedule reconnect: %s",
            esp_err_to_name(result)
        );

        return;
    }

    ESP_LOGI(
        TAG,
        "Next Wi-Fi connection attempt in %lu seconds",
        static_cast<unsigned long>(delayMs / 1000)
    );

    // Exponential backoff, limited to 60 seconds.

    uint32_t nextDelay = delayMs * 2;

    if (nextDelay > MAX_RETRY_MS)
    {
        nextDelay = MAX_RETRY_MS;
    }

    retryDelayMs.store(nextDelay);
}


// ==================================================
// Reconnect timer callback
// ==================================================

void WiFiManager::reconnectTimerCallback(
    void* arg)
{
    (void)arg;

    attemptConnection();
}


// ==================================================
// Wi-Fi and IP event handling
// ==================================================

void WiFiManager::eventHandler(
    void* arg,
    esp_event_base_t eventBase,
    int32_t eventId,
    void* eventData)
{
    (void)arg;

    if (eventBase == WIFI_EVENT)
    {
        switch (eventId)
        {
            case WIFI_EVENT_STA_START:
            {
                stationStarted.store(true);

                retryDelayMs.store(
                    INITIAL_RETRY_MS
                );

                ESP_LOGI(TAG, "Wi-Fi station started");

                attemptConnection();

                break;
            }

            case WIFI_EVENT_STA_DISCONNECTED:
{
    connected.store(false);

    const auto* event =
        static_cast<
            wifi_event_sta_disconnected_t*
        >(eventData);

    // Record Wi-Fi health statistics.

    disconnections.fetch_add(1);

    lastDisconnectReason.store(
        event
            ? static_cast<uint32_t>(event->reason)
            : 0U
    );

    ESP_LOGW(
        TAG,
        "Wi-Fi disconnected, reason: %u",
        event ?
            static_cast<unsigned>(event->reason)
            : 0U
    );

    scheduleReconnect();

    break;
}

            case WIFI_EVENT_STA_STOP:
            {
                stationStarted.store(false);

                connected.store(false);

                if (reconnectTimer != nullptr)
                {
                    esp_timer_stop(reconnectTimer);
                }

                ESP_LOGW(TAG, "Wi-Fi station stopped");

                break;
            }

            default:
                break;
        }
    }
    else if (eventBase == IP_EVENT)
    {
        if (eventId == IP_EVENT_STA_GOT_IP)
        {
            const auto* event =
                static_cast<ip_event_got_ip_t*>(
                    eventData
                );

            if (event == nullptr ||
                event->esp_netif != stationNetif ||
                !stationStarted.load())
            {
                return;
            }

           // Detect a transition to connected.

const bool wasConnected =
    connected.exchange(true);

if (!wasConnected)
{
    const uint32_t previousConnections =
        successfulConnections.fetch_add(1);

    if (previousConnections > 0)
    {
        reconnections.fetch_add(1);
    }
}

            retryDelayMs.store(
                INITIAL_RETRY_MS
            );

            if (reconnectTimer != nullptr)
            {
                esp_timer_stop(reconnectTimer);
            }

            ESP_LOGI(TAG, "Wi-Fi connected");

            ESP_LOGI(
                TAG,
                "IP address: " IPSTR,
                IP2STR(&event->ip_info.ip)
            );

            ESP_LOGI(
                TAG,
                "Signal strength: %d dBm",
                static_cast<int>(getRSSI())
            );
        }
        else if (eventId == IP_EVENT_STA_LOST_IP)
        {
            connected.store(false);

            ESP_LOGW(TAG, "Wi-Fi IP address lost");

            // The Wi-Fi association may still be active.
            // Allow DHCP to recover the IP address.
        }
    }
}