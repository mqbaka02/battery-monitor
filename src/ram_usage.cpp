#include "ram_usage.h"
#include <cstdio>
#include <cstring>

/* Reads /proc/meminfo. The used memory is MemTotal - MemAvailable.
   When MemAvailable is not there, MemFree + Buffers + Cached is used. */
int readRamUsage()
{
    FILE* file = std::fopen("/proc/meminfo", "r");
    if (!file) return -1;

    unsigned long long total = 0;
    unsigned long long available = 0;
    unsigned long long freeMem = 0;
    unsigned long long buffers = 0;
    unsigned long long cached = 0;
    bool hasTotal = false;
    bool hasAvailable = false;
    bool hasFree = false;

    char line[256];
    while (std::fgets(line, sizeof(line), file))
    {
        char key[64];
        unsigned long long value = 0;
        if (std::sscanf(line, "%63s %llu", key, &value) != 2) continue;

        if (std::strcmp(key, "MemTotal:") == 0)
        {
            total = value;
            hasTotal = true;
        }
        else if (std::strcmp(key, "MemAvailable:") == 0)
        {
            available = value;
            hasAvailable = true;
        }
        else if (std::strcmp(key, "MemFree:") == 0)
        {
            freeMem = value;
            hasFree = true;
        }
        else if (std::strcmp(key, "Buffers:") == 0)
        {
            buffers = value;
        }
        else if (std::strcmp(key, "Cached:") == 0)
        {
            cached = value;
        }
    }
    std::fclose(file);

    if (!hasTotal || total == 0) return -1;
    if (!hasAvailable)
    {
        if (!hasFree) return -1;
        available = freeMem + buffers + cached;
    }

    if (available > total) available = total;
    const unsigned long long used = total - available;
    double usage = 100.0 * static_cast<double>(used) / static_cast<double>(total);
    if (usage < 0.0) usage = 0.0;
    if (usage > 100.0) usage = 100.0;

    return static_cast<int>(usage + 0.5);
}
