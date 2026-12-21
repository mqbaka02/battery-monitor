#pragma once
#include <vector>
#include "read_logs.h"

/* Estimate from the recent log rows. Rates are positive, in % per hour. */
struct LiveEstimate
{
    bool hasDischarge = false;
    double dischargeRatePerHour = 0.0;
    double timeToEmptySeconds = 0.0;

    bool hasCharge = false;
    double chargeRatePerHour = 0.0;
    double timeToFullSeconds = 0.0;
};

/* Uses up to the last hour of rows that have the same power state as the last
   row (discharging or charging). Returns no estimate when the rate cannot be
   computed, for example when the percentage did not change yet. */
LiveEstimate computeLiveEstimate(const std::vector<SingleInstantBatteryState>& rows);
