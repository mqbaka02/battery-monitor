#pragma once
#include <cstddef>
#include <string>
#include <vector>

/* Summary computed from all log files. Times are in seconds. */
struct BatteryStats
{
    std::size_t logCount = 0;                    // number of log files
    std::size_t recordCount = 0;                 // number of log rows read
    bool hasBatteryLife = false;
    double averageBatteryLifeSeconds = 0.0;      // average valid remaining time while on battery
    double onBatterySeconds = 0.0;
    double pluggedSeconds = 0.0;
    bool hasStartTime = false;
    double startTime = 0.0;                      // epoch seconds of the first record
};

/* Reads the given log files and computes the summary values. */
BatteryStats computeStats(const std::vector<std::string>& logPaths);
