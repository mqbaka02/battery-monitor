#include "estimate.h"
#include "hours.h"
#include <cstddef>

namespace {

    constexpr double LIVE_WINDOW_SECONDS = 3600.0; // use the last hour of rows

    bool isValidPercentage(int percentage)
    {
        return percentage >= 0 && percentage <= 100;
    }

    bool isValidEpoch(double time)
    {
        return time >= 0.0; // std::mktime() returns -1 on failure
    }

} // namespace

LiveEstimate computeLiveEstimate(const std::vector<SingleInstantBatteryState>& rows)
{
    LiveEstimate estimate;
    if (rows.empty()) return estimate;

    const SingleInstantBatteryState& lastRow = rows.back();
    const int power = lastRow.getPowerStatus();
    const int lastPercentage = lastRow.getBatteryStatus();
    const double lastTime = getEpochFromTimeStamp(lastRow.getTimeStamp());

    if (power != POWER_ON_BATTERY && power != POWER_CHARGING) return estimate;
    if (!isValidPercentage(lastPercentage) || !isValidEpoch(lastTime)) return estimate;

    // Walk back from the newest row. Stop at the start of the current power
    // streak, at rows older than one hour, or at invalid rows.
    const double windowStart = lastTime - LIVE_WINDOW_SECONDS;
    double firstTime = lastTime;
    int firstPercentage = lastPercentage;

    for (std::size_t i = rows.size(); i-- > 0; )
    {
        const SingleInstantBatteryState& row = rows[i];
        if (row.getPowerStatus() != power) break;

        const double time = getEpochFromTimeStamp(row.getTimeStamp());
        if (!isValidEpoch(time) || time > lastTime || time < windowStart) break;

        const int percentage = row.getBatteryStatus();
        if (!isValidPercentage(percentage)) break;

        firstTime = time;
        firstPercentage = percentage;
    }

    const double hours = (lastTime - firstTime) / 3600.0;
    if (hours <= 0.0) return estimate;

    if (power == POWER_ON_BATTERY)
    {
        const int decrease = firstPercentage - lastPercentage;
        if (decrease <= 0) return estimate; // no measured drain yet

        estimate.hasDischarge = true;
        estimate.dischargeRatePerHour = static_cast<double>(decrease) / hours;
        estimate.timeToEmptySeconds = lastPercentage * 3600.0 / estimate.dischargeRatePerHour;
    }
    else // POWER_CHARGING
    {
        const int increase = lastPercentage - firstPercentage;
        if (increase <= 0) return estimate; // no measured charge yet

        estimate.hasCharge = true;
        estimate.chargeRatePerHour = static_cast<double>(increase) / hours;
        estimate.timeToFullSeconds =
            (100 - lastPercentage) * 3600.0 / estimate.chargeRatePerHour;
    }

    return estimate;
}
