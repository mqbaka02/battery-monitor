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

int getHours(int seconds);

int getMinutes(int seconds);

int getRestSeconds(int seconds);

std::string getRemaining(void);
int getBatteryPercentage();

int getPowerState();
