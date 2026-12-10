
#pragma once

#include <cstdint>
#include <cstddef>

#include "VEBusTypes.h"

class VEBusProtocol
{
public:

    // MK3 communication constants
    static constexpr uint32_t BAUD_RATE = 2400;

    static constexpr size_t MIN_PAYLOAD_LENGTH = 2;
    static constexpr size_t MAX_PAYLOAD_LENGTH = 64;
    static constexpr size_t MAX_FRAME_LENGTH = 66;

    static constexpr size_t INFO_PAYLOAD_LENGTH = 14;

    // MK3 frame identifiers
    static constexpr uint8_t MK3_FRAME_TYPE = 0xFF;
    static constexpr uint8_t INFO_FRAME_TYPE = 0x20;

    // Information request types
    static constexpr uint8_t DC_REQUEST = 0x00;
    static constexpr uint8_t AC_REQUEST = 0x01;

    // Information response phases
    static constexpr uint8_t DC_PHASE = 0x0C;
    static constexpr uint8_t AC_PHASE = 0x08;

    // Communication timing
    static constexpr uint32_t POLL_INTERVAL_MS = 2000;
    static constexpr uint32_t REQUEST_TIMEOUT_MS = 1000;
    static constexpr uint32_t TELEMETRY_TIMEOUT_MS = 6000;

    // Construct an MK3 command frame
    static size_t buildFrame(
        uint8_t command,
        const uint8_t* data,
        size_t dataLength,
        uint8_t* output,
        size_t outputCapacity
    );

    // Construct an information request
    static size_t buildInfoRequest(
        uint8_t requestType,
        uint8_t* output,
        size_t outputCapacity
    );

    // Validate a complete MK3 frame
    static bool validateFrame(
        const uint8_t* frame,
        size_t frameLength
    );

    // Decode DC information frame
    static bool decodeDC(
        const uint8_t* frame,
        size_t frameLength,
        VEBusDCTelemetry& telemetry,
        uint32_t nowMs
    );

    // Decode AC information frame
    static bool decodeAC(
        const uint8_t* frame,
        size_t frameLength,
        VEBusACTelemetry& telemetry,
        uint32_t nowMs
    );

    // Human-readable status descriptions
    static const char* stateToString(
        VEBusState state
    );

    static const char* shoreStatusToString(
        ShorePowerStatus status
    );

private:

    // Little-endian conversion helpers
    static uint16_t readU16LE(
        const uint8_t* data
    );

    static int16_t readS16LE(
        const uint8_t* data
    );

    static uint32_t readU24LE(
        const uint8_t* data
    );

    static VEBusState decodeState(
        uint8_t rawState
    );

    static ShorePowerStatus detectShorePower(
        float inputVoltage
    );
};
