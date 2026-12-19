#include "stats.h"
#include "hours.h"
#include "read_logs.h"

namespace {

    // The logger writes the value from SDL_GetPowerInfo() as the remaining
    // time, in seconds (-1 when the value is unknown). Ignore unknown values
    // and values that are too large to be a real battery life estimate.
    constexpr int MAX_VALID_REMAINING_SECONDS = 24 * 60 * 60; // 24 hours

    bool isValidRemainingTime(int power, int remaining)
    {
        return power == POWER_ON_BATTERY &&
               remaining > 0 &&
               remaining <= MAX_VALID_REMAINING_SECONDS;
    }

} // namespace

BatteryStats computeStats(const std::vector<std::string>& logPaths)
{
    BatteryStats stats;
    stats.logCount = logPaths.size();

    double remainingSum = 0.0;
    std::size_t remainingCount = 0;

    for (const std::string& path : logPaths)
    {
        const std::vector<SingleInstantBatteryState> rows =
            read_from_log_file_vector(path.c_str());

        stats.recordCount += rows.size();

        for (std::size_t i = 0; i < rows.size(); ++i)
        {
            const SingleInstantBatteryState& row = rows[i];
            const double time = getEpochFromTimeStamp(row.getTimeStamp());

            if (!stats.hasStartTime || time < stats.startTime)
            {
                stats.startTime = time;
                stats.hasStartTime = true;
            }

            const int power = row.getPowerStatus();
            const int remaining = row.getRemainingTime();
            if (isValidRemainingTime(power, remaining))
            {
                remainingSum += remaining;
                remainingCount++;
            }

            if (i == 0) continue;

            // Time between two rows belongs to the power state of the earlier row.
            const double previousTime = getEpochFromTimeStamp(rows[i - 1].getTimeStamp());
            const double delta = time - previousTime;
            if (delta <= 0.0) continue;

            const int previousPower = rows[i - 1].getPowerStatus();
            if (previousPower == POWER_ON_BATTERY)
                stats.onBatterySeconds += delta;
            else if (previousPower == POWER_CHARGING || previousPower == POWER_CHARGED)
                stats.pluggedSeconds += delta;
        }
    }

    if (remainingCount > 0)
    {
        stats.hasBatteryLife = true;
        stats.averageBatteryLifeSeconds = remainingSum / static_cast<double>(remainingCount);
    }

    return stats;
}
