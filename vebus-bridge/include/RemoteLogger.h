#pragma once

#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include <atomic>

#include "esp_err.h"
#include "esp_log.h"

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

class RemoteLogger
{
public:
    static constexpr size_t BUFFER_SIZE =
        32 * 1024;

    static constexpr size_t MAX_MESSAGE_SIZE =
        512;

    static constexpr uint32_t LOCK_TIMEOUT_MS =
        100;

    static esp_err_t begin();

    static bool isInitialized();

    static size_t getBufferSize();

    static size_t getBytesUsed();

    static uint32_t getDroppedMessages();

    static uint32_t getTruncatedMessages();

    // Existing interface retained for compatibility.

    static size_t copyLogs(
        char* destination,
        size_t capacity
    );

    // New interface with explicit error reporting.

    static esp_err_t copyLogs(
        char* destination,
        size_t capacity,
        size_t& copiedLength
    );

    static esp_err_t clear();

private:
    static std::atomic<bool> initialized;

    static char* buffer;

    static size_t writePosition;

    static size_t bytesUsed;

    static SemaphoreHandle_t mutex;

    static std::atomic<vprintf_like_t> originalLogger;

    static std::atomic<uint32_t> droppedMessages;

    static std::atomic<uint32_t> truncatedMessages;

    static int logHook(
        const char* format,
        va_list args
    );

    static void append(
        const char* data,
        size_t length
    );
};