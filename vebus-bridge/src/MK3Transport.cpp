
#include "MK3Transport.h"
#include "USBHost.h"

#include "esp_log.h"
#include "usb/vcp_ftdi.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"


StreamBufferHandle_t MK3Transport::rxBuffer = nullptr;

std::atomic<bool> MK3Transport::connected{false};

std::atomic<bool> MK3Transport::disconnectPending{false};

std::atomic<bool> MK3Transport::rxOverflow{false};

static const char* TAG = "MK3Transport";

bool MK3Transport::initialized = false;

cdc_acm_dev_hdl_t MK3Transport::deviceHandle = nullptr;

esp_err_t MK3Transport::begin()
{
    if (initialized)
    {
        return ESP_OK;
    }

    if (!USBHost::isInitialized())
    {
        ESP_LOGE(TAG, "USB host is not initialized");

        return ESP_ERR_INVALID_STATE;
    }

rxBuffer = xStreamBufferCreate(
    RX_BUFFER_SIZE,
    1
);

if (rxBuffer == nullptr)
{
    ESP_LOGE(TAG, "Failed to create RX stream buffer");

    return ESP_ERR_NO_MEM;
}

ESP_LOGI(TAG, "RX stream buffer initialized: %u bytes",
         static_cast<unsigned>(RX_BUFFER_SIZE));

    ESP_LOGI(TAG, "Initializing CDC-ACM driver");

    cdc_acm_host_driver_config_t config = {};

    config.driver_task_stack_size = 4096;
    config.driver_task_priority = 6;
    config.xCoreID = tskNO_AFFINITY;
    config.new_dev_cb = nullptr;

    esp_err_t result = cdc_acm_host_install(&config);

    
if (result != ESP_OK)
{
    ESP_LOGE(TAG, "CDC-ACM installation failed: %s",
             esp_err_to_name(result));

    vStreamBufferDelete(rxBuffer);

    rxBuffer = nullptr;

    return result;
}


    initialized = true;

    ESP_LOGI(TAG, "CDC-ACM driver initialized");

    ESP_LOGI(TAG, "Target MK3 VID: 0x%04X PID: 0x%04X",
             VID, PID);

    return ESP_OK;
}

bool MK3Transport::dataCallback(
    const uint8_t* data,
    size_t length,
    void* userArg
)
{
    (void)userArg;

ESP_LOGI(TAG, "RX callback: %u bytes",
         static_cast<unsigned>(length));

if (data != nullptr && length > 0)
{
    ESP_LOG_BUFFER_HEX(TAG, data, length);
}

    if (rxBuffer == nullptr ||
        data == nullptr ||
        length == 0 ||
        !connected.load() ||
        rxOverflow.load())
    {
        return true;
    }

    size_t written = xStreamBufferSend(
        rxBuffer,
        data,
        length,
        0
    );

    if (written != length)
    {
        rxOverflow.store(true);

        ESP_LOGW(TAG, "RX stream buffer overflow");
    }

    return true;
}

void MK3Transport::eventCallback(
    const cdc_acm_host_dev_event_data_t* event,
    void* userArg
)
{
    (void)userArg;

    if (event == nullptr)
    {
        return;
    }

    switch (event->type)
    {
        case CDC_ACM_HOST_DEVICE_DISCONNECTED:

            connected.store(false);

            disconnectPending.store(true);

            ESP_LOGW(TAG, "MK3 device disconnected");

            break;

        case CDC_ACM_HOST_ERROR:

            ESP_LOGE(TAG, "USB device error: %d",
                     event->data.error);

            connected.store(false);

            disconnectPending.store(true);

            break;

        case CDC_ACM_HOST_SERIAL_STATE:

            if (event->data.serial_state.bFraming ||
                event->data.serial_state.bParity ||
                event->data.serial_state.bOverRun)
            {
                rxOverflow.store(true);

                ESP_LOGW(TAG, "MK3 serial receive error");
            }

            break;

        default:

            break;
    }
}

esp_err_t MK3Transport::connect()
{
    if (!initialized)
    {
        return ESP_ERR_INVALID_STATE;
    }

    if (connected.load() &&
        !disconnectPending.load())
    {
        return ESP_OK;
    }

    if (deviceHandle != nullptr)
    {
        disconnect();

        if (deviceHandle != nullptr)
        {
            return ESP_ERR_INVALID_STATE;
        }
    }

    disconnectPending.store(false);
    rxOverflow.store(false);

    xStreamBufferReset(rxBuffer);

    ESP_LOGI(TAG, "Searching for Victron MK3");

    cdc_acm_host_device_config_t config = {};

    config.connection_timeout_ms = CONNECT_TIMEOUT_MS;
    config.out_buffer_size = TX_BUFFER_SIZE;
    config.in_buffer_size = 0;
    config.event_cb = eventCallback;
    config.data_cb = dataCallback;
    config.user_arg = nullptr;

    esp_err_t result = ftdi_vcp_open(
        PID,
        0,
        &config,
        &deviceHandle
    );

    if (result != ESP_OK)
    {
        deviceHandle = nullptr;

        ESP_LOGW(TAG, "MK3 open failed: %s",
                 esp_err_to_name(result));

        return result;
    }

    ESP_LOGI(TAG, "MK3 USB device opened");

    cdc_acm_line_coding_t lineCoding = {};

    lineCoding.dwDTERate = BAUD_RATE;
    lineCoding.bCharFormat = 0;
    lineCoding.bParityType = 0;
    lineCoding.bDataBits = 8;

    result = cdc_acm_host_line_coding_set(
        deviceHandle,
        &lineCoding
    );

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "Serial configuration failed: %s",
                 esp_err_to_name(result));

        disconnect();

        return result;
    }

    // Disable FTDI hardware and software flow control.
    result = cdc_acm_host_send_custom_request(
        deviceHandle,
        0x40,
        0x02,
        0,
        0,
        0,
        nullptr
    );

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "Flow control configuration failed: %s",
                 esp_err_to_name(result));

        disconnect();

        return result;
    }


result = cdc_acm_host_send_custom_request(
    deviceHandle,
    0x40,       // Vendor request, host to device
    0x01,       // FTDI modem control
    0x0303,     // Assert both DTR and RTS
    0x0000,     // Single-port interface
    0,
    nullptr
);


if (result != ESP_OK)
{
    ESP_LOGE(TAG, "Control line configuration failed: %s",
             esp_err_to_name(result));

    disconnect();

    return result;
}

ESP_LOGI(TAG, "MK3 control lines: DTR=1 RTS=1");

    connected.store(true);

    if (disconnectPending.load())
    {
        disconnect();

        return ESP_ERR_INVALID_STATE;
    }

    ESP_LOGI(TAG, "MK3 serial configured: 2400 8N1");
    ESP_LOGI(TAG, "MK3 connected");

    return ESP_OK;
}

void MK3Transport::disconnect()
{
    connected.store(false);

    if (deviceHandle != nullptr)
    {
        esp_err_t result = cdc_acm_host_close(
            deviceHandle
        );

        if (result != ESP_OK)
        {
            ESP_LOGE(TAG, "MK3 close failed: %s",
                     esp_err_to_name(result));

            disconnectPending.store(true);

            return;
        }

        deviceHandle = nullptr;
    }

    if (rxBuffer != nullptr)
    {
        xStreamBufferReset(rxBuffer);
    }

    disconnectPending.store(false);
    rxOverflow.store(false);

    ESP_LOGI(TAG, "MK3 connection released");
}

bool MK3Transport::isConnected()
{
    return connected.load() &&
           !disconnectPending.load();
}

esp_err_t MK3Transport::send(
    const uint8_t* data,
    size_t length
)
{
    if (!isConnected() ||
        deviceHandle == nullptr ||
        rxOverflow.load())
    {
        return ESP_ERR_INVALID_STATE;
    }

    if (data == nullptr || length == 0)
    {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t result = cdc_acm_host_data_tx_blocking(
        deviceHandle,
        data,
        length,
        TX_TIMEOUT_MS
    );

    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "MK3 transmit failed: %s",
                 esp_err_to_name(result));

        connected.store(false);
        disconnectPending.store(true);

        return result;
    }

    ESP_LOG_BUFFER_HEX_LEVEL(
        TAG,
        data,
        length,
        ESP_LOG_DEBUG
    );

    return ESP_OK;
}

size_t MK3Transport::available()
{
    if (!isConnected() ||
        rxBuffer == nullptr ||
        rxOverflow.load())
    {
        return 0;
    }

    return xStreamBufferBytesAvailable(rxBuffer);
}

size_t MK3Transport::read(
    uint8_t* buffer,
    size_t length
)
{
    if (!isConnected() ||
        rxBuffer == nullptr ||
        buffer == nullptr ||
        length == 0 ||
        rxOverflow.load())
    {
        return 0;
    }

    size_t received = xStreamBufferReceive(
        rxBuffer,
        buffer,
        length,
        0
    );

    if (!isConnected() || rxOverflow.load())
    {
        return 0;
    }

    return received;
}
bool MK3Transport::hasReceiveError()
{
    return rxOverflow.load();
}