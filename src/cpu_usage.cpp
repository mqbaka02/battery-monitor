#include "cpu_usage.h"
#include <cstdio>

namespace {

    struct CpuTimes
    {
        unsigned long long total = 0; // all CPU time, in clock ticks
        unsigned long long idle = 0;  // idle time, in clock ticks
    };

    /* Reads the first line of /proc/stat:
       cpu user nice system idle iowait irq softirq steal guest guest_nice */
    bool readCpuTimes(CpuTimes& times)
    {
        FILE* file = std::fopen("/proc/stat", "r");
        if (!file) return false;

        char line[512];
        const bool haveLine = std::fgets(line, sizeof(line), file) != nullptr;
        std::fclose(file);
        if (!haveLine) return false;

        unsigned long long user = 0, nice = 0, system = 0, idle = 0;
        unsigned long long iowait = 0, irq = 0, softirq = 0, steal = 0;

        const int fields = std::sscanf(
            line, "cpu %llu %llu %llu %llu %llu %llu %llu %llu",
            &user, &nice, &system, &idle, &iowait, &irq, &softirq, &steal
        );
        if (fields < 4) return false; // user, nice, system and idle are needed

        times.total = user + nice + system + idle + iowait + irq + softirq + steal;
        times.idle = idle + iowait;
        return true;
    }

} // namespace

int CpuUsageTracker::sample()
{
    CpuTimes current;
    if (!readCpuTimes(current))
    {
        hasPrevious = false;
        return -1;
    }

    if (!hasPrevious || current.total <= previousTotal || current.idle < previousIdle)
    {
        previousTotal = current.total;
        previousIdle = current.idle;
        hasPrevious = true;
        return -1;
    }

    const unsigned long long totalDelta = current.total - previousTotal;
    const unsigned long long idleDelta = current.idle - previousIdle;

    previousTotal = current.total;
    previousIdle = current.idle;

    const unsigned long long busyDelta = totalDelta > idleDelta ? totalDelta - idleDelta : 0;
    double usage = 100.0 * static_cast<double>(busyDelta) / static_cast<double>(totalDelta);
    if (usage < 0.0) usage = 0.0;
    if (usage > 100.0) usage = 100.0;

    return static_cast<int>(usage + 0.5);
}
