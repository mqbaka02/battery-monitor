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
    double averageDischargeRatePerHour = 0.0;    // average decrease rate on battery, % per hour
    double averageBatteryLifeSeconds = 0.0;      // time to drop 100% at the average rate
    bool hasCpuUsage = false;
    double averageCpuUsagePercent = 0.0;        // mean CPU usage over valid rows, weighted by row time, %
    double onBatterySeconds = 0.0;
    double pluggedSeconds = 0.0;
    bool hasWifiStatus = false;
    double wifiOnSeconds = 0.0;                   // time Wi-Fi was on
    bool hasBluetoothStatus = false;
    double bluetoothOnSeconds = 0.0;              // time Bluetooth was on
    bool hasStartTime = false;
    double startTime = 0.0;                      // epoch seconds of the first record
};

/* Reads the given log files and computes the summary values. */
BatteryStats computeStats(const std::vector<std::string>& logPaths);
