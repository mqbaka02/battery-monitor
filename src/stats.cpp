#include "stats.h"
#include "hours.h"
#include "read_logs.h"

namespace {

    bool isValidPercentage(int percentage)
    {
        return percentage >= 0 && percentage <= 100;
    }

    bool isValidEpoch(double time)
    {
        return time >= 0.0; // std::mktime() returns -1 on failure
    }

    /* One discharge streak: from the time the battery is unplugged until it
       is plugged back (or until the end of the file). */
    struct Streak
    {
        bool active = false;
        double startTime = 0.0;
        double lastTime = 0.0;
        int startPercentage = 0;
        int lastPercentage = 0;
    };

    /* Adds the decrease rate of one streak, in % per hour. Streaks without a
       decrease or without elapsed time are ignored. */
    void addStreakRate(const Streak& streak, double& rateSum, std::size_t& rateCount)
    {
        if (!streak.active) return;

        const double hours = (streak.lastTime - streak.startTime) / 3600.0;
        const int decrease = streak.startPercentage - streak.lastPercentage;
        if (hours <= 0.0 || decrease <= 0) return;

        rateSum += static_cast<double>(decrease) / hours;
        rateCount++;
    }

} // namespace

BatteryStats computeStats(const std::vector<std::string>& logPaths)
{
    BatteryStats stats;
    stats.logCount = logPaths.size();

    double rateSum = 0.0;
    std::size_t rateCount = 0;

    for (const std::string& path : logPaths)
    {
        const std::vector<SingleInstantBatteryState> rows =
            read_from_log_file_vector(path.c_str());

        stats.recordCount += rows.size();

        Streak streak;

        for (std::size_t i = 0; i < rows.size(); ++i)
        {
            const SingleInstantBatteryState& row = rows[i];
            const double time = getEpochFromTimeStamp(row.getTimeStamp());

            if (isValidEpoch(time) && (!stats.hasStartTime || time < stats.startTime))
            {
                stats.startTime = time;
                stats.hasStartTime = true;
            }

            const int power = row.getPowerStatus();
            const int percentage = row.getBatteryStatus();

            if (power == POWER_ON_BATTERY && isValidPercentage(percentage) && isValidEpoch(time))
            {
                if (!streak.active || time < streak.lastTime)
                {
                    // Start a new streak. Rows that go back in time break the old one.
                    addStreakRate(streak, rateSum, rateCount);
                    streak = Streak{};
                    streak.active = true;
                    streak.startTime = time;
                    streak.lastTime = time;
                    streak.startPercentage = percentage;
                    streak.lastPercentage = percentage;
                }
                else
                {
                    streak.lastTime = time;
                    streak.lastPercentage = percentage;
                }
            }
            else
            {
                // Plugged back in, unknown state, or invalid row ends the streak.
                addStreakRate(streak, rateSum, rateCount);
                streak = Streak{};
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

        // The last streak can end at the end of the file (for example a
        // discharge that runs until the system shuts down).
        addStreakRate(streak, rateSum, rateCount);
    }

    if (rateCount > 0)
    {
        stats.hasBatteryLife = true;
        stats.averageDischargeRatePerHour = rateSum / static_cast<double>(rateCount);
        if (stats.averageDischargeRatePerHour > 0.0)
            stats.averageBatteryLifeSeconds = 3600.0 * 100.0 / stats.averageDischargeRatePerHour;
    }

    return stats;
}
