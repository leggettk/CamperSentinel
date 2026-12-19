#include "RemoteLogger.h"

#include <cstdlib>
#include <cstdio>
#include <cstring>

static const char* TAG = "RemoteLogger";

std::atomic<bool>
    RemoteLogger::initialized{false};

char* RemoteLogger::buffer = nullptr;

size_t RemoteLogger::writePosition = 0;

size_t RemoteLogger::bytesUsed = 0;

SemaphoreHandle_t
    RemoteLogger::mutex = nullptr;

std::atomic<vprintf_like_t>
    RemoteLogger::originalLogger{nullptr};

std::atomic<uint32_t>
    RemoteLogger::droppedMessages{0};

std::atomic<uint32_t>
    RemoteLogger::truncatedMessages{0};


// ==================================================
// Initialization
// ==================================================

esp_err_t RemoteLogger::begin()
{
    if (initialized.load())
    {
        return ESP_OK;
    }

    buffer = static_cast<char*>(
        malloc(BUFFER_SIZE)
    );

    if (buffer == nullptr)
    {
        return ESP_ERR_NO_MEM;
    }

    mutex = xSemaphoreCreateMutex();

    if (mutex == nullptr)
    {
        free(buffer);

        buffer = nullptr;

        return ESP_ERR_NO_MEM;
    }

    writePosition = 0;
    bytesUsed = 0;

    droppedMessages.store(0);
    truncatedMessages.store(0);

    initialized.store(true);

    originalLogger.store(
        esp_log_set_vprintf(
            &RemoteLogger::logHook
        )
    );

    ESP_LOGI(
        TAG,
        "Remote Logger initialized"
    );

    ESP_LOGI(
        TAG,
        "Log buffer size: %lu bytes",
        static_cast<unsigned long>(
            BUFFER_SIZE
        )
    );

    return ESP_OK;
}


// ==================================================
// Logger status
// ==================================================

bool RemoteLogger::isInitialized()
{
    return initialized.load();
}

size_t RemoteLogger::getBufferSize()
{
    return BUFFER_SIZE;
}

size_t RemoteLogger::getBytesUsed()
{
    if (!isInitialized())
    {
        return 0;
    }

    if (xSemaphoreTake(
            mutex,
            pdMS_TO_TICKS(LOCK_TIMEOUT_MS)) != pdTRUE)
    {
        return 0;
    }

    const size_t used = bytesUsed;

    xSemaphoreGive(mutex);

    return used;
}


// ==================================================
// Diagnostic counters
// ==================================================

uint32_t RemoteLogger::getDroppedMessages()
{
    return droppedMessages.load(
        std::memory_order_relaxed
    );
}

uint32_t RemoteLogger::getTruncatedMessages()
{
    return truncatedMessages.load(
        std::memory_order_relaxed
    );
}


// ==================================================
// Circular buffer write
// ==================================================

void RemoteLogger::append(
    const char* data,
    size_t length)
{
    if (data == nullptr || length == 0)
    {
        return;
    }

    if (!isInitialized() || mutex == nullptr)
    {
        droppedMessages.fetch_add(
            1,
            std::memory_order_relaxed
        );

        return;
    }

    // Never block waiting for the log buffer.

    if (xSemaphoreTake(mutex, 0) != pdTRUE)
    {
        droppedMessages.fetch_add(
            1,
            std::memory_order_relaxed
        );

        return;
    }

    if (length > BUFFER_SIZE)
    {
        data += length - BUFFER_SIZE;
        length = BUFFER_SIZE;
    }

    size_t firstChunk =
        BUFFER_SIZE - writePosition;

    if (firstChunk > length)
    {
        firstChunk = length;
    }

    memcpy(
        buffer + writePosition,
        data,
        firstChunk
    );

    const size_t secondChunk =
        length - firstChunk;

    if (secondChunk > 0)
    {
        memcpy(
            buffer,
            data + firstChunk,
            secondChunk
        );
    }

    writePosition =
        (writePosition + length) % BUFFER_SIZE;

    bytesUsed += length;

    if (bytesUsed > BUFFER_SIZE)
    {
        bytesUsed = BUFFER_SIZE;
    }

    xSemaphoreGive(mutex);
}


// ==================================================
// ESP-IDF logging hook
// ==================================================

int RemoteLogger::logHook(
    const char* format,
    va_list args)
{
    char message[MAX_MESSAGE_SIZE];

    // Preserve the original arguments for serial output.

    va_list copy;

    va_copy(copy, args);

    const int length = vsnprintf(
        message,
        sizeof(message),
        format,
        copy
    );

    va_end(copy);

    if (length > 0)
    {
        size_t storedLength =
            static_cast<size_t>(length);

        if (storedLength >= sizeof(message))
        {
            storedLength =
                sizeof(message) - 1;

            truncatedMessages.fetch_add(
                1,
                std::memory_order_relaxed
            );
        }

        append(message, storedLength);
    }
    else if (length < 0)
    {
        droppedMessages.fetch_add(
            1,
            std::memory_order_relaxed
        );
    }

    // Preserve the original serial logging output.

    const vprintf_like_t logger =
        originalLogger.load();

    if (logger != nullptr)
    {
        return logger(format, args);
    }

    return vprintf(format, args);
}


// ==================================================
// Log snapshot - compatibility interface
// ==================================================

size_t RemoteLogger::copyLogs(
    char* destination,
    size_t capacity)
{
    size_t copiedLength = 0;

    const esp_err_t result = copyLogs(
        destination,
        capacity,
        copiedLength
    );

    if (result != ESP_OK)
    {
        return 0;
    }

    return copiedLength;
}


// ==================================================
// Log snapshot - explicit error reporting
// ==================================================

esp_err_t RemoteLogger::copyLogs(
    char* destination,
    size_t capacity,
    size_t& copiedLength)
{
    copiedLength = 0;

    if (destination == nullptr ||
        capacity == 0)
    {
        return ESP_ERR_INVALID_ARG;
    }

    destination[0] = '\0';

    if (!isInitialized() ||
        mutex == nullptr)
    {
        return ESP_ERR_INVALID_STATE;
    }

    if (xSemaphoreTake(
            mutex,
            pdMS_TO_TICKS(LOCK_TIMEOUT_MS)) != pdTRUE)
    {
        return ESP_ERR_TIMEOUT;
    }

    size_t length = bytesUsed;

    if (length >= capacity)
    {
        length = capacity - 1;
    }

    // Start at the oldest byte in the requested data.

    const size_t start =
        (writePosition + BUFFER_SIZE - length)
        % BUFFER_SIZE;

    size_t firstChunk =
        BUFFER_SIZE - start;

    if (firstChunk > length)
    {
        firstChunk = length;
    }

    if (firstChunk > 0)
    {
        memcpy(
            destination,
            buffer + start,
            firstChunk
        );
    }

    const size_t secondChunk =
        length - firstChunk;

    if (secondChunk > 0)
    {
        memcpy(
            destination + firstChunk,
            buffer,
            secondChunk
        );
    }

    destination[length] = '\0';

    copiedLength = length;

    xSemaphoreGive(mutex);

    return ESP_OK;
}


// ==================================================
// Clear log buffer
// ==================================================

esp_err_t RemoteLogger::clear()
{
    if (!isInitialized() ||
        mutex == nullptr)
    {
        return ESP_ERR_INVALID_STATE;
    }

    if (xSemaphoreTake(
            mutex,
            pdMS_TO_TICKS(LOCK_TIMEOUT_MS)) != pdTRUE)
    {
        return ESP_ERR_TIMEOUT;
    }

    writePosition = 0;
    bytesUsed = 0;

    xSemaphoreGive(mutex);

    return ESP_OK;
}