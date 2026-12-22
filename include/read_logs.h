#pragma once
#include<stdio.h>
#include<vector>
#include<cstdio>
#include<cstdint>

typedef struct
{
    int hours;
    int minutes;
    int seconds;
    int day;
    int month;
    int year;
} Timestamp;

typedef struct
{
    int* x; //array
    int *y; //array
    int count;
} PairDataWithCount;

struct PlotSeries {
    std::vector<double> x;
    std::vector<double> y;
    std::vector<int> power;
    std::vector<double> cpu; // CPU usage in percent, NaN when unknown
    std::vector<int> wifi; // Wi-Fi state: 1 on, 0 off, -1 when unknown
    std::vector<int> bluetooth; // Bluetooth state: 1 on, 0 off, -1 when unknown
    std::vector<double> ram; // RAM usage in percent, NaN when unknown
};


class SingleInstantBatteryState {

    private:
    int batteryStatus;
    int powerStatus; //charging, discharging, fully charged
    int remainingTime; // In seconds (SDL_GetPowerInfo), -1 when unknown
    int cpuUsage; // CPU usage in percent, -1 when unknown
    int wifiStatus; // Wi-Fi state: 1 on, 0 off, -1 when unknown
    int bluetoothStatus; // Bluetooth state: 1 on, 0 off, -1 when unknown
    int ramUsage; // RAM usage in percent, -1 when unknown
    Timestamp timestamp;


    public:
    SingleInstantBatteryState(int batteryStatus, int powerStatus, int remainingTime, int hours, int minutes, int secconds, int day, int month, int year, int cpuPercent = -1, int wifiState = -1, int bluetoothState = -1, int ramPercent = -1);
    int getBatteryStatus() const;
    int getPowerStatus() const;
    int getRemainingTime() const;
    int getCpuUsage() const;
    int getWifiStatus() const;
    int getBluetoothStatus() const;
    int getRamUsage() const;
    Timestamp getTimeStamp() const;

    void setBatteryStatus(int arg);
    void setPowerStatus(int arg);
    void setRemainingTime(int arg);
    void setTimeStamp(Timestamp arg);

    void print() const;
    void print_simple() const;
    

    ~SingleInstantBatteryState();
};

/* Not implemented yet. Returns nullptr; use read_from_log_file_vector(). */
SingleInstantBatteryState* read_from_log_file(char *filename);
std::vector<SingleInstantBatteryState> read_from_log_file_vector(const char *filename);

/* Reads complete log rows starting at byte offset `offset`. Stops before a
   last line that has no newline yet. Sets `newOffset` to the byte position
   after the last row read. */
std::vector<SingleInstantBatteryState> readLogRowsFrom(const char *filename,
                                                       std::uintmax_t offset,
                                                       std::uintmax_t& newOffset);
bool readFirstTimestamp(const char *filename, Timestamp& timestamp);
int getSecondsFromTimeStamp(Timestamp t);
double getEpochFromTimeStamp(Timestamp t);
PairDataWithCount getXYandCount(std::vector<SingleInstantBatteryState> s);

PlotSeries getXY(const std::vector<SingleInstantBatteryState>& data);
