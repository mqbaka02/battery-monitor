#include <SDL3/SDL.h>
#include "hours.h"

int getHours(int seconds)
{
    int hours= ((seconds) - (seconds%3600)) / 3600;
    return hours;
}

int getMinutes(int seconds)
{
    int rest= (seconds%3600);
    int minutes= (rest - (rest%60)) / 60;
    return minutes;
}

int getRestSeconds(int seconds)
{
    return (seconds%3600) % 60;
}

BatterySnapshot getBatterySnapshot()
{
    BatterySnapshot snapshot{ -1, POWER_UNKNOWN, -1 };

    if (!SDL_Init(0)) {
        printf("SDL_Init Error: %s\n", SDL_GetError());
        return snapshot;
    }

    int secs = -1;
    int pct = -1;
    SDL_PowerState state = SDL_GetPowerInfo(&secs, &pct);

    snapshot.percentage = pct;
    snapshot.remainingSeconds = secs;

    switch(state)
    {
        case SDL_POWERSTATE_ON_BATTERY:
            snapshot.powerState = POWER_ON_BATTERY;
            break;
        case SDL_POWERSTATE_CHARGING:
            snapshot.powerState = POWER_CHARGING;
            break;
        case SDL_POWERSTATE_CHARGED:
            snapshot.powerState = POWER_CHARGED;
            break;
        default:
            snapshot.powerState = POWER_UNKNOWN;
            break;
    }

    return snapshot;
}

std::string formatRemaining(int remainingSeconds) {
    if (remainingSeconds != -1) {
        return("Time remaining: " + std::to_string(getHours(remainingSeconds)) + " hours " + std::to_string(getMinutes(remainingSeconds)) + " minutes " + std::to_string(getRestSeconds(remainingSeconds)) + " seconds\n");
    } else {
        return("Time remaining: unknown\n");
    }
}

std::string getRemaining(void) {
    return formatRemaining(getBatterySnapshot().remainingSeconds);
}

int getBatteryPercentage()
{
    return getBatterySnapshot().percentage;
}

int getPowerState()
{
    return getBatterySnapshot().powerState;
}
