#include "stats.h"
#include "hours.h"
#include "read_logs.h"

namespace {

    /* A longer gap between two rows is a sleep gap. It is not counted as
       streak time and it starts a new streak. The logger writes every 30 s. */
    constexpr double MAX_STREAK_GAP_SECONDS = 120.0;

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
        double lastTime = 0.0;
        int lastPercentage = 0;
        double hours = 0.0; // streak time, without sleep gaps
        int decrease = 0;   // percentage points dropped in the streak
    };

    /* Adds a streak to the totals. The totals are weighted by streak time:
       final rate = total decrease / total hours. A short streak that drops
       1% adds only a small amount of time, so it does not skew the rate. */
    void endStreak(Streak& streak, double& totalHours, int& totalDecrease)
    {
        if (!streak.active) return;

        if (streak.hours > 0.0 && streak.decrease > 0)
        {
            totalHours += streak.hours;
            totalDecrease += streak.decrease;
        }
        streak = Streak{};
    }

} // namespace

BatteryStats computeStats(const std::vector<std::string>& logPaths)
{
    BatteryStats stats;
    stats.logCount = logPaths.size();

    double totalHours = 0.0;
    int totalDecrease = 0;
    long long cpuSum = 0;
    std::size_t cpuCount = 0;
    double cpuWeightedSum = 0.0; // CPU percent * row seconds
    double cpuWeight = 0.0;      // total row seconds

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

            const int cpu = row.getCpuUsage();
            if (cpu >= 0 && cpu <= 100)
            {
                cpuSum += cpu;
                ++cpuCount;
            }

            const int wifi = row.getWifiStatus();
            if (wifi == 0 || wifi == 1) stats.hasWifiStatus = true;

            const int bluetooth = row.getBluetoothStatus();
            if (bluetooth == 0 || bluetooth == 1) stats.hasBluetoothStatus = true;

            const int power = row.getPowerStatus();
            const int percentage = row.getBatteryStatus();

            if (power == POWER_ON_BATTERY && isValidPercentage(percentage) && isValidEpoch(time))
            {
                const bool sameStreak = streak.active &&
                                        time >= streak.lastTime &&
                                        time - streak.lastTime <= MAX_STREAK_GAP_SECONDS;

                if (sameStreak)
                {
                    const double delta = time - streak.lastTime;
                    streak.hours += delta / 3600.0;

                    const int drop = streak.lastPercentage - percentage;
                    if (drop > 0) streak.decrease += drop;

                    streak.lastTime = time;
                    streak.lastPercentage = percentage;
                }
                else
                {
                    // Start a new streak. Rows that go back in time and long
                    // sleep gaps break the old one.
                    endStreak(streak, totalHours, totalDecrease);
                    streak = Streak{};
                    streak.active = true;
                    streak.lastTime = time;
                    streak.lastPercentage = percentage;
                }
            }
            else
            {
                // Plugged back in, unknown state, or invalid row ends the streak.
                endStreak(streak, totalHours, totalDecrease);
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

            // Sleep gaps are not usage time for CPU, Wi-Fi or Bluetooth.
            if (delta <= MAX_STREAK_GAP_SECONDS)
            {
                const int previousCpu = rows[i - 1].getCpuUsage();
                if (previousCpu >= 0 && previousCpu <= 100)
                {
                    cpuWeightedSum += static_cast<double>(previousCpu) * delta;
                    cpuWeight += delta;
                }

                if (rows[i - 1].getWifiStatus() == 1)
                    stats.wifiOnSeconds += delta;

                if (rows[i - 1].getBluetoothStatus() == 1)
                    stats.bluetoothOnSeconds += delta;
            }
        }

        // The last streak can end at the end of the file (for example a
        // discharge that runs until the system shuts down).
        endStreak(streak, totalHours, totalDecrease);
    }

    if (totalHours > 0.0 && totalDecrease > 0)
    {
        stats.hasBatteryLife = true;
        stats.averageDischargeRatePerHour = static_cast<double>(totalDecrease) / totalHours;
        stats.averageBatteryLifeSeconds = 3600.0 * 100.0 / stats.averageDischargeRatePerHour;
    }

    if (cpuCount > 0)
    {
        stats.hasCpuUsage = true;
        if (cpuWeight > 0.0)
            stats.averageCpuUsagePercent = cpuWeightedSum / cpuWeight;
        else
            stats.averageCpuUsagePercent = static_cast<double>(cpuSum) / static_cast<double>(cpuCount);
    }

    return stats;
}
