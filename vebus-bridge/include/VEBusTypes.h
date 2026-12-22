
#pragma once

#include <cstdint>

enum class VEBusState : uint8_t
{
    Down          = 0x00,
    Startup       = 0x01,
    Off           = 0x02,
    Slave         = 0x03,
    InvertingFull = 0x04,
    InvertingHalf = 0x05,
    InvertingAES  = 0x06,
    PowerAssist   = 0x07,
    Bypass        = 0x08,
    Charging      = 0x09,
    Unknown       = 0xFF
};

enum class ShorePowerStatus : uint8_t
{
    Unknown = 0,
    Absent,
    VoltageInRange,
    VoltageOutOfRange
};

struct VEBusDCTelemetry
{
    bool valid = false;

    float batteryVoltage = 0.0f;
    float inverterCurrent = 0.0f;
    float chargerCurrent = 0.0f;
    float netCurrent = 0.0f;
    float netPower = 0.0f;

    uint8_t inverterPeriodRaw = 0;

    uint32_t lastUpdateMs = 0;
};

struct VEBusACTelemetry
{
    bool valid = false;

    float inputVoltage = 0.0f;
    float inputCurrent = 0.0f;
    float inputApparentPower = 0.0f;

    float outputVoltage = 0.0f;
    float outputCurrent = 0.0f;
    float outputApparentPower = 0.0f;

    uint8_t bfFactor = 0;
    uint8_t inverterFactor = 0;
    uint8_t mainsPeriodRaw = 0;
    uint8_t stateRaw = 0xFF;

    VEBusState state = VEBusState::Unknown;

    ShorePowerStatus shoreStatus =
        ShorePowerStatus::Unknown;

    uint32_t lastUpdateMs = 0;
};

struct VEBusTelemetry
{
    VEBusDCTelemetry dc;
    VEBusACTelemetry ac;

    bool mk3Connected = false;
};
struct VEBusSnapshot
{
    VEBusTelemetry telemetry;

    bool initialized = false;

    bool recoveryRequested = false;

    uint32_t consecutiveDCFailures = 0;

    uint32_t consecutiveACFailures = 0;

    uint32_t snapshotTimeMs = 0;
};