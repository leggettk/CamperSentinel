#pragma once

#include <atomic>

#include "esp_err.h"
#include "esp_http_server.h"

class WebServer
{
public:

    static esp_err_t begin();

    static bool isRunning();

private:

    static httpd_handle_t server;

    static std::atomic<bool> running;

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