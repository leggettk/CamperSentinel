
#include "VEBusProtocol.h"

// ============================================================
// Frame Construction
// ============================================================

size_t VEBusProtocol::buildFrame(
    uint8_t command,
    const uint8_t* data,
    size_t dataLength,
    uint8_t* output,
    size_t outputCapacity)
{
    if (output == nullptr ||
        dataLength > MAX_PAYLOAD_LENGTH - 2 ||
        (dataLength > 0 && data == nullptr))
    {
        return 0;
    }

    const size_t payloadLength = dataLength + 2;
    const size_t frameLength = payloadLength + 2;

    if (outputCapacity < frameLength)
    {
        return 0;
    }

    output[0] = static_cast<uint8_t>(payloadLength);
    output[1] = MK3_FRAME_TYPE;
    output[2] = command;

    for (size_t i = 0; i < dataLength; ++i)
    {
        output[3 + i] = data[i];
    }

    uint8_t checksum = 0;

    for (size_t i = 0; i < frameLength - 1; ++i)
    {
        checksum += output[i];
    }

    output[frameLength - 1] =
        static_cast<uint8_t>(0 - checksum);

    return frameLength;
}

size_t VEBusProtocol::buildInfoRequest(
    uint8_t requestType,
    uint8_t* output,
    size_t outputCapacity)
{
    if (requestType != DC_REQUEST &&
        requestType != AC_REQUEST)
    {
        return 0;
    }

    return buildFrame(
        'F',
        &requestType,
        1,
        output,
        outputCapacity
    );
}

// ============================================================
// Frame Validation
// ============================================================

bool VEBusProtocol::validateFrame(
    const uint8_t* frame,
    size_t frameLength)
{
    if (frame == nullptr ||
        frameLength < MIN_PAYLOAD_LENGTH + 2 ||
        frameLength > MAX_FRAME_LENGTH)
    {
        return false;
    }

    const size_t payloadLength = frame[0];

    if (payloadLength < MIN_PAYLOAD_LENGTH ||
        payloadLength > MAX_PAYLOAD_LENGTH ||
        frameLength != payloadLength + 2)
    {
        return false;
    }

    uint8_t checksum = 0;

    for (size_t i = 0; i < frameLength; ++i)
    {
        checksum += frame[i];
    }

    return checksum == 0;
}

// ============================================================
// Little-Endian Conversion Helpers
// ============================================================

uint16_t VEBusProtocol::readU16LE(
    const uint8_t* data)
{
    return static_cast<uint16_t>(data[0]) |
           (static_cast<uint16_t>(data[1]) << 8);
}

int16_t VEBusProtocol::readS16LE(
    const uint8_t* data)
{
    const uint16_t value = readU16LE(data);

    if (value >= 0x8000)
    {
        return static_cast<int16_t>(
            static_cast<int32_t>(value) - 65536
        );
    }

    return static_cast<int16_t>(value);
}

uint32_t VEBusProtocol::readU24LE(
    const uint8_t* data)
{
    return static_cast<uint32_t>(data[0]) |
           (static_cast<uint32_t>(data[1]) << 8) |
           (static_cast<uint32_t>(data[2]) << 16);
}

// ============================================================
// DC Telemetry Decoder
// ============================================================

bool VEBusProtocol::decodeDC(
    const uint8_t* frame,
    size_t frameLength,
    VEBusDCTelemetry& telemetry,
    uint32_t nowMs)
{
    if (!validateFrame(frame, frameLength))
    {
        return false;
    }

    if (frame[1] != INFO_FRAME_TYPE ||
        frameLength != INFO_PAYLOAD_LENGTH + 3)
    {
        return false;
    }

    const uint8_t* payload = &frame[2];

    if (payload[4] != DC_PHASE)
    {
        return false;
    }

    VEBusDCTelemetry decoded{};

    decoded.batteryVoltage =
        readU16LE(&payload[5]) / 100.0f;

    decoded.inverterCurrent =
        readU24LE(&payload[7]) / 10.0f;

    decoded.chargerCurrent =
        readU24LE(&payload[10]) / 10.0f;

    decoded.netCurrent =
        decoded.chargerCurrent -
        decoded.inverterCurrent;

    decoded.netPower =
        decoded.batteryVoltage *
        decoded.netCurrent;

    decoded.inverterPeriodRaw = payload[13];

    decoded.lastUpdateMs = nowMs;
    decoded.valid = true;

    telemetry = decoded;

    return true;
}

// ============================================================
// AC Telemetry Decoder
// ============================================================

bool VEBusProtocol::decodeAC(
    const uint8_t* frame,
    size_t frameLength,
    VEBusACTelemetry& telemetry,
    uint32_t nowMs)
{
    if (!validateFrame(frame, frameLength))
    {
        return false;
    }

    if (frame[1] != INFO_FRAME_TYPE ||
        frameLength != INFO_PAYLOAD_LENGTH + 3)
    {
        return false;
    }

    const uint8_t* payload = &frame[2];

    if (payload[4] != AC_PHASE)
    {
        return false;
    }

    VEBusACTelemetry decoded{};

    decoded.bfFactor = payload[0];
    decoded.inverterFactor = payload[1];

    decoded.stateRaw = payload[3];
    decoded.state = decodeState(decoded.stateRaw);

    decoded.inputVoltage =
        readU16LE(&payload[5]) / 100.0f;

    decoded.inputCurrent =
        (readS16LE(&payload[7]) / 100.0f) *
        decoded.bfFactor;

    decoded.outputVoltage =
        readU16LE(&payload[9]) / 100.0f;

    decoded.outputCurrent =
        (readS16LE(&payload[11]) / 100.0f) *
        decoded.inverterFactor;

    decoded.inputApparentPower =
        decoded.inputVoltage *
        decoded.inputCurrent;

    decoded.outputApparentPower =
        decoded.outputVoltage *
        decoded.outputCurrent;

    decoded.mainsPeriodRaw = payload[13];

    decoded.shoreStatus =
        detectShorePower(decoded.inputVoltage);

    decoded.lastUpdateMs = nowMs;
    decoded.valid = true;

    telemetry = decoded;

    return true;
}

// ============================================================
// Inverter State Decoder
// ============================================================

VEBusState VEBusProtocol::decodeState(
    uint8_t rawState)
{
    if (rawState <=
        static_cast<uint8_t>(VEBusState::Charging))
    {
        return static_cast<VEBusState>(rawState);
    }

    return VEBusState::Unknown;
}

// ============================================================
// Shore Power Detection
// ============================================================

ShorePowerStatus VEBusProtocol::detectShorePower(
    float inputVoltage)
{
    if (inputVoltage < 10.0f)
    {
        return ShorePowerStatus::Absent;
    }

    if (inputVoltage >= 104.0f &&
        inputVoltage <= 132.0f)
    {
        return ShorePowerStatus::VoltageInRange;
    }

    return ShorePowerStatus::VoltageOutOfRange;
}

// ============================================================
// State Descriptions
// ============================================================

const char* VEBusProtocol::stateToString(
    VEBusState state)
{
    switch (state)
    {
        case VEBusState::Down:
            return "Down";

        case VEBusState::Startup:
            return "Startup";

        case VEBusState::Off:
            return "Off";

        case VEBusState::Slave:
            return "Slave";

        case VEBusState::InvertingFull:
            return "Inverting - Full";

        case VEBusState::InvertingHalf:
            return "Inverting - Half";

        case VEBusState::InvertingAES:
            return "Inverting - AES";

        case VEBusState::PowerAssist:
            return "PowerAssist";

        case VEBusState::Bypass:
            return "Bypass";

        case VEBusState::Charging:
            return "Charging";

        default:
            return "Unknown";
    }
}

const char* VEBusProtocol::shoreStatusToString(
    ShorePowerStatus status)
{
    switch (status)
    {
        case ShorePowerStatus::Absent:
            return "Absent";

        case ShorePowerStatus::VoltageInRange:
            return "Voltage in range";

        case ShorePowerStatus::VoltageOutOfRange:
            return "Voltage out of range";

        default:
            return "Unknown";
    }
}
