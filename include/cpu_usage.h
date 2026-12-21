#pragma once

/* CPU usage from /proc/stat. Values are whole percents (0..100).
   -1 means unknown. */
class CpuUsageTracker
{
public:
    /* Reads /proc/stat and returns the CPU usage since the previous sample.
       Returns -1 on the first sample, when /proc/stat cannot be read, or
       when no CPU time passed. */
    int sample();

private:
    bool hasPrevious = false;
    unsigned long long previousTotal = 0;
    unsigned long long previousIdle = 0;
};
