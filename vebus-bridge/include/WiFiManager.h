#pragma once

#include <stdint.h>
#include <atomic>

#include "esp_err.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "esp_timer.h"

class WiFiManager
{
public:

    static constexpr uint32_t INITIAL_RETRY_MS =
        5000;

    static constexpr uint32_t MAX_RETRY_MS =
        60000;

    static esp_err_t begin(
        const char* ssid,
        const char* password
    );

    static bool isConnected();

    static esp_err_t getIPAddress(
        esp_ip4_addr_t& address
    );

    static int8_t getRSSI();

private:

    static bool initialized;

    static std::atomic<bool> connected;

    static std::atomic<bool> stationStarted;

    static std::atomic<uint32_t> retryDelayMs;

    static esp_netif_t* stationNetif;

    static esp_timer_handle_t reconnectTimer;

    static void attemptConnection();

    static void scheduleReconnect();

    static void reconnectTimerCallback(
        void* arg
    );

    static void eventHandler(
        void* arg,
        esp_event_base_t eventBase,
        int32_t eventId,
        void* eventData
    );
};