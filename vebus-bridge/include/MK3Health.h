#pragma once

#include <stdint.h>
#include <atomic>

// ==================================================
// MK3 health snapshot
// ==================================================

struct MK3HealthSnapshot
{
    uint32_t connectionAttempts = 0;
    uint32_t successfulConnections = 0;
    uint32_t failedConnections = 0;
    uint32_t reconnections = 0;
    uint32_t connectionLosses = 0;

    uint32_t recoveryRequests = 0;

    uint32_t successfulDCPolls = 0;
    uint32_t failedDCPolls = 0;

    uint32_t successfulACPolls = 0;
    uint32_t failedACPolls = 0;
};

// ==================================================
// MK3 health statistics
// ==================================================

class MK3Health
{
public:

    static MK3HealthSnapshot getSnapshot();

    static void recordConnectionAttempt();

    static void recordConnectionSuccess();

    static void recordConnectionFailure();

    static void recordConnectionLoss();

    static void recordRecoveryRequest();

    static void recordDCPoll(bool success);

    static void recordACPoll(bool success);

private:

    static std::atomic<uint32_t> connectionAttempts;

    static std::atomic<uint32_t> successfulConnections;

    static std::atomic<uint32_t> failedConnections;

    static std::atomic<uint32_t> reconnections;

    static std::atomic<uint32_t> connectionLosses;

    static std::atomic<uint32_t> recoveryRequests;

    static std::atomic<uint32_t> successfulDCPolls;

    static std::atomic<uint32_t> failedDCPolls;

    static std::atomic<uint32_t> successfulACPolls;

    static std::atomic<uint32_t> failedACPolls;
};