#pragma once

#include <atomic>
#include <stdint.h>

#include "esp_err.h"
#include "esp_http_server.h"

// ==================================================
// HTTP server health snapshot
// ==================================================

struct HTTPHealthSnapshot
{
    bool running = false;
    bool stackMeasurementValid = false;

    uint32_t stackSizeBytes = 0;
    uint32_t minimumFreeStackBytes = 0;
    uint32_t peakUsedStackBytes = 0;
};
class WebServer
{
public:
    static constexpr uint32_t HTTP_STACK_SIZE_BYTES =
    8192;
    static esp_err_t begin();

    static bool isRunning();
    static HTTPHealthSnapshot getHealthSnapshot();

private:

    static httpd_handle_t server;

    static std::atomic<bool> running;
    // HTTP task stack monitoring

static std::atomic<bool> stackMeasurementValid;

static std::atomic<uint32_t> minimumFreeStackBytes;

static void sampleStackHealth();

    static bool mdnsInitialized;

    static esp_err_t beginMDNS();

    static esp_err_t rootHandler(
        httpd_req_t* request
    );

    static bool authenticateOTA(
        httpd_req_t* request
    );

    static esp_err_t otaPageHandler(
        httpd_req_t* request
    );

    static esp_err_t otaUploadHandler(
        httpd_req_t* request
    );

    static esp_err_t firmwareStatusHandler(
        httpd_req_t* request
    );
    static esp_err_t telemetryHandler(httpd_req_t* req);
    static esp_err_t healthHandler(httpd_req_t* req);

    static esp_err_t firmwareConfirmHandler(
        httpd_req_t* request
    );

    static esp_err_t logsHandler(
        httpd_req_t* request
    );

    static esp_err_t logsDownloadHandler(
        httpd_req_t* request
    );

    static esp_err_t logsClearHandler(
        httpd_req_t* request
    );

    static esp_err_t logsPageHandler(
        httpd_req_t* request
    );
};