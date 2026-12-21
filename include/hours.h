#pragma once
#include<string>

/* Power states returned by getPowerState(). Keep these in one place so the
   implementation and the UI always agree on the values. */
enum PowerState
{
    POWER_UNKNOWN    = 0,
    POWER_ON_BATTERY = 1,
    POWER_CHARGING   = 2,
    POWER_CHARGED    = 3
};

/* One battery read. A single SDL_GetPowerInfo() call fills all fields. */
struct BatterySnapshot
{
    int percentage;        // -1 when unknown
    int powerState;        // PowerState value
    int remainingSeconds;  // -1 when unknown
};

int getHours(int seconds);

int getMinutes(int seconds);

int getRestSeconds(int seconds);

BatterySnapshot getBatterySnapshot();

/* Formats a remaining time in seconds. -1 means unknown. */
std::string formatRemaining(int remainingSeconds);

std::string getRemaining(void);
int getBatteryPercentage();

int getPowerState();
