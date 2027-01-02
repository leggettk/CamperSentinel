#include "MK3Health.h"

// ==================================================
// Lifetime health counters
// ==================================================

std::atomic<uint32_t>
    MK3Health::connectionAttempts{0};

std::atomic<uint32_t>
    MK3Health::successfulConnections{0};

std::atomic<uint32_t>
    MK3Health::failedConnections{0};

std::atomic<uint32_t>
    MK3Health::reconnections{0};

std::atomic<uint32_t>
    MK3Health::connectionLosses{0};

std::atomic<uint32_t>
    MK3Health::recoveryRequests{0};

std::atomic<uint32_t>
    MK3Health::successfulDCPolls{0};

std::atomic<uint32_t>
    MK3Health::failedDCPolls{0};

std::atomic<uint32_t>
    MK3Health::successfulACPolls{0};

std::atomic<uint32_t>
    MK3Health::failedACPolls{0};


// ==================================================
// Connection statistics
// ==================================================

void MK3Health::recordConnectionAttempt()
{
    connectionAttempts.fetch_add(1);
}


void MK3Health::recordConnectionSuccess()
{
    const uint32_t previousConnections =
        successfulConnections.fetch_add(1);

    if (previousConnections > 0)
    {
        reconnections.fetch_add(1);
    }
}


void MK3Health::recordConnectionFailure()
{
    failedConnections.fetch_add(1);
}


void MK3Health::recordConnectionLoss()
{
    connectionLosses.fetch_add(1);
}


// ==================================================
// Communication recovery statistics
// ==================================================

void MK3Health::recordRecoveryRequest()
{
    recoveryRequests.fetch_add(1);
}


// ==================================================
// Telemetry polling statistics
// ==================================================

void MK3Health::recordDCPoll(bool success)
{
    if (success)
    {
        successfulDCPolls.fetch_add(1);
    }
    else
    {
        failedDCPolls.fetch_add(1);
    }
}


void MK3Health::recordACPoll(bool success)
{
    if (success)
    {
        successfulACPolls.fetch_add(1);
    }
    else
    {
        failedACPolls.fetch_add(1);
    }
}


// ==================================================
// Retrieve lifetime health snapshot
// ==================================================

MK3HealthSnapshot MK3Health::getSnapshot()
{
    MK3HealthSnapshot snapshot{};

    snapshot.connectionAttempts =
        connectionAttempts.load();

    snapshot.successfulConnections =
        successfulConnections.load();

    snapshot.failedConnections =
        failedConnections.load();

    snapshot.reconnections =
        reconnections.load();

    snapshot.connectionLosses =
        connectionLosses.load();

    snapshot.recoveryRequests =
        recoveryRequests.load();

    snapshot.successfulDCPolls =
        successfulDCPolls.load();

    snapshot.failedDCPolls =
        failedDCPolls.load();

    snapshot.successfulACPolls =
        successfulACPolls.load();

    snapshot.failedACPolls =
        failedACPolls.load();

    return snapshot;
}