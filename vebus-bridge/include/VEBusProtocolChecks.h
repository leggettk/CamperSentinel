
#pragma once

#include <cmath>
#include <cstring>

#include "esp_log.h"
#include "VEBusProtocol.h"

namespace VEBusProtocolChecks
{
    inline constexpr const char* TAG = "VEBusTest";

    inline bool nearlyEqual(
        float actual,
        float expected,
        float tolerance = 0.01f)
    {
        return std::fabs(actual - expected) <= tolerance;
    }

    inline bool run()
    {
        unsigned passed = 0;
        unsigned failed = 0;

        auto check = [&](bool result, const char* name)
        {
            if (result)
            {
                ++passed;
                ESP_LOGI(TAG, "PASS: %s", name);
            }
            else
            {
                ++failed;
                ESP_LOGE(TAG, "FAIL: %s", name);
            }
        };

        ESP_LOGI(TAG, "Starting VE.Bus protocol tests");

        uint8_t buffer[VEBusProtocol::MAX_FRAME_LENGTH]{};

        // ====================================================
        // Request Construction
        // ====================================================

        const uint8_t versionRequest[] = {
            0x02, 0xFF, 0x56, 0xA9
        };

        size_t length = VEBusProtocol::buildFrame(
            'V', nullptr, 0, buffer, sizeof(buffer)
        );

        check(
            length == sizeof(versionRequest) &&
            std::memcmp(
                buffer, versionRequest, length
            ) == 0,
            "MK3 version request"
        );

        const uint8_t dcRequest[] = {
            0x03, 0xFF, 0x46, 0x00, 0xB8
        };

        length = VEBusProtocol::buildInfoRequest(
            VEBusProtocol::DC_REQUEST,
            buffer,
            sizeof(buffer)
        );

        check(
            length == sizeof(dcRequest) &&
            std::memcmp(buffer, dcRequest, length) == 0,
            "DC information request"
        );

        const uint8_t acRequest[] = {
            0x03, 0xFF, 0x46, 0x01, 0xB7
        };

        length = VEBusProtocol::buildInfoRequest(
            VEBusProtocol::AC_REQUEST,
            buffer,
            sizeof(buffer)
        );

        check(
            length == sizeof(acRequest) &&
            std::memcmp(buffer, acRequest, length) == 0,
            "AC information request"
        );

        // ====================================================
        // Captured MK3 Version Response
        // ====================================================

        const uint8_t versionResponse[] = {
            0x07, 0xFF, 0x56, 0x28, 0xDB,
            0x11, 0x00, 0x00, 0x90
        };

        check(
            VEBusProtocol::validateFrame(
                versionResponse,
                sizeof(versionResponse)
            ),
            "MK3 version response checksum"
        );

        // ====================================================
        // Captured DC Telemetry
        // ====================================================

        const uint8_t dcFrame[] = {
            0x0F, 0x20, 0xB5, 0xB2, 0xC8,
            0x01, 0x0C, 0x23, 0x05, 0x09,
            0x00, 0x00, 0x00, 0x00, 0x00,
            0x45, 0x1F
        };

        VEBusDCTelemetry dc{};

        check(
            VEBusProtocol::validateFrame(
                dcFrame, sizeof(dcFrame)
            ),
            "DC frame checksum"
        );

        check(
            VEBusProtocol::decodeDC(
                dcFrame, sizeof(dcFrame), dc, 1000
            ),
            "DC frame decoding"
        );

        check(dc.valid, "DC telemetry valid");

        check(
            nearlyEqual(dc.batteryVoltage, 13.15f),
            "DC battery voltage"
        );

        check(
            nearlyEqual(dc.inverterCurrent, 0.9f),
            "DC inverter current"
        );

        check(
            nearlyEqual(dc.chargerCurrent, 0.0f),
            "DC charger current"
        );

        check(
            nearlyEqual(dc.netCurrent, -0.9f),
            "DC net current"
        );

        check(
            nearlyEqual(dc.netPower, -11.835f),
            "DC net power"
        );

        check(
            dc.inverterPeriodRaw == 69,
            "DC inverter period"
        );

        check(
            dc.lastUpdateMs == 1000,
            "DC telemetry timestamp"
        );

        // ====================================================
        // Captured AC Telemetry - Inverting
        // ====================================================

        const uint8_t acFrame[] = {
            0x0F, 0x20, 0x01, 0x01, 0x00,
            0x04, 0x08, 0xA7, 0x00, 0x00,
            0x00, 0xE1, 0x2E, 0x15, 0x00,
            0x00, 0xF8
        };

        VEBusACTelemetry ac{};

        check(
            VEBusProtocol::validateFrame(
                acFrame, sizeof(acFrame)
            ),
            "AC frame checksum"
        );

        check(
            VEBusProtocol::decodeAC(
                acFrame, sizeof(acFrame), ac, 2000
            ),
            "AC frame decoding"
        );

        check(ac.valid, "AC telemetry valid");

        check(
            nearlyEqual(ac.inputVoltage, 1.67f),
            "AC input voltage"
        );

        check(
            nearlyEqual(ac.inputCurrent, 0.0f),
            "AC input current"
        );

        check(
            nearlyEqual(ac.outputVoltage, 120.01f),
            "AC output voltage"
        );

        check(
            nearlyEqual(ac.outputCurrent, 0.21f),
            "AC output current"
        );

        check(
            nearlyEqual(ac.outputApparentPower, 25.2021f),
            "AC output apparent power"
        );

        check(
            ac.state == VEBusState::InvertingFull,
            "AC inverter state"
        );

        check(
            ac.shoreStatus == ShorePowerStatus::Absent,
            "Shore power absent"
        );

        check(
            ac.lastUpdateMs == 2000,
            "AC telemetry timestamp"
        );

        // ====================================================
        // Invalid Frame Tests
        // ====================================================

        uint8_t corruptFrame[sizeof(dcFrame)];

        std::memcpy(
            corruptFrame, dcFrame, sizeof(dcFrame)
        );

        corruptFrame[7] ^= 0x01;

        check(
            !VEBusProtocol::validateFrame(
                corruptFrame, sizeof(corruptFrame)
            ),
            "Reject invalid checksum"
        );

        check(
            !VEBusProtocol::decodeDC(
                corruptFrame,
                sizeof(corruptFrame),
                dc,
                3000
            ),
            "Reject corrupt DC telemetry"
        );

        check(
            dc.lastUpdateMs == 1000,
            "Preserve last good DC timestamp"
        );

        check(
            !VEBusProtocol::validateFrame(
                dcFrame, sizeof(dcFrame) - 1
            ),
            "Reject truncated frame"
        );

        check(
            !VEBusProtocol::decodeDC(
                acFrame, sizeof(acFrame), dc, 3000
            ),
            "Reject AC frame as DC telemetry"
        );

        check(
            !VEBusProtocol::decodeAC(
                dcFrame, sizeof(dcFrame), ac, 3000
            ),
            "Reject DC frame as AC telemetry"
        );

        check(
            VEBusProtocol::buildInfoRequest(
                0x99, buffer, sizeof(buffer)
            ) == 0,
            "Reject unsupported request"
        );

        check(
            VEBusProtocol::buildInfoRequest(
                VEBusProtocol::DC_REQUEST,
                buffer,
                2
            ) == 0,
            "Reject insufficient buffer"
        );

        check(
            !VEBusProtocol::validateFrame(nullptr, 0),
            "Reject null frame"
        );

        // ====================================================
        // Test Summary
        // ====================================================

        ESP_LOGI(TAG, "================================");
        ESP_LOGI(TAG, "Tests passed: %u", passed);
        ESP_LOGI(TAG, "Tests failed: %u", failed);
        ESP_LOGI(TAG, "================================");

        return failed == 0;
    }
}
