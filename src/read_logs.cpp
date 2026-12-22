#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include "read_logs.h"
#include <ctime>
#include <limits>

int SingleInstantBatteryState::getBatteryStatus() const{
    return batteryStatus;
}
int SingleInstantBatteryState::getPowerStatus() const{
    return powerStatus;
}
int SingleInstantBatteryState::getRemainingTime() const{
    return remainingTime;
}
int SingleInstantBatteryState::getCpuUsage() const{
    return cpuUsage;
}
int SingleInstantBatteryState::getWifiStatus() const{
    return wifiStatus;
}
int SingleInstantBatteryState::getBluetoothStatus() const{
    return bluetoothStatus;
}
int SingleInstantBatteryState::getRamUsage() const{
    return ramUsage;
}

Timestamp SingleInstantBatteryState::getTimeStamp() const{
    return timestamp;
}

void SingleInstantBatteryState::setBatteryStatus(int arg){
    batteryStatus= arg;
}
void SingleInstantBatteryState::setPowerStatus(int arg){
    powerStatus= arg;
}
void SingleInstantBatteryState::setRemainingTime(int arg){
    remainingTime= arg;
}

void SingleInstantBatteryState::setTimeStamp(Timestamp arg){
    timestamp= arg;
}

SingleInstantBatteryState::SingleInstantBatteryState(int bStatus, int pStatus, int rTime, int hours, int minutes, int seconds, int day, int month, int year, int cpuPercent, int wifiState, int bluetoothState, int ramPercent){
    Timestamp the_timestamp= {
        hours, minutes, seconds, day, month, year
    };
    timestamp= the_timestamp;
    batteryStatus= bStatus;
    powerStatus= pStatus;
    remainingTime= rTime;
    cpuUsage= cpuPercent;
    wifiStatus= wifiState;
    bluetoothStatus= bluetoothState;
    ramUsage= ramPercent;
    //
}

void SingleInstantBatteryState::print() const{
    printf("Battery Status: %d\n", batteryStatus);
    printf("Power Status: %d\n", powerStatus);
    printf("Remaining Time: %d\n", remainingTime);
    printf("Date: %d:%d:%d|%d-%d-%d\n", timestamp.hours, timestamp.minutes, timestamp.seconds, timestamp.day, timestamp.month, timestamp.year);
}
void SingleInstantBatteryState::print_simple() const{
    printf("%d, ", batteryStatus);
    printf("%d, ", powerStatus);
    printf("%d, ", remainingTime);
    printf("%d:%d:%d|%d-%d-%d\n", timestamp.hours, timestamp.minutes, timestamp.seconds, timestamp.day, timestamp.month, timestamp.year);
}

SingleInstantBatteryState::~SingleInstantBatteryState(){
    //
}


SingleInstantBatteryState* read_from_log_file(char *filename){
    // Not implemented yet. Use read_from_log_file_vector() instead.
    (void)filename;
    return nullptr;
}


namespace {

    /* Reads one optional comma-separated integer at the end of a log line.
       Returns false when the field is not there. */
    bool readOptionalField(std::istringstream& stream, int& value)
    {
        char comma = 0;
        int parsed = 0;
        if (!(stream >> comma >> parsed) || comma != ',') return false;
        value = parsed;
        return true;
    }

    bool parseLogLine(const std::string& line, SingleInstantBatteryState& row)
    {
        int batteryStatus, powerStatus, remainingTime;
        int hours, minutes, seconds, day, month, year;
        char comma;

        std::istringstream stream(line);

        if (!(stream >> batteryStatus >> comma
                     >> powerStatus >> comma
                     >> remainingTime >> comma
                     >> hours >> comma
                     >> minutes >> comma
                     >> seconds >> comma
                     >> day >> comma
                     >> month >> comma
                     >> year)) {
            std::cerr << "Warning: Invalid line: " << line << '\n';
            return false;
        }

        // The tenth field is the CPU usage in percent. Older rows do not have
        // it, so a missing or invalid value stays unknown (-1). The eleventh
        // field is the Wi-Fi state, the twelfth is the Bluetooth state and the
        // thirteenth is the RAM usage in percent. Each one is only read when
        // the field before it is there. States are 1 for on, 0 for off and -1
        // for unknown. RAM usage is 0..100 or -1 for unknown.
        int cpuUsage = -1;
        int wifiStatus = -1;
        int bluetoothStatus = -1;
        int ramUsage = -1;
        int field = 0;
        if (readOptionalField(stream, field))
        {
            if (field >= 0 && field <= 100) cpuUsage = field;

            if (readOptionalField(stream, field))
            {
                if (field == 0 || field == 1) wifiStatus = field;

                if (readOptionalField(stream, field))
                {
                    if (field == 0 || field == 1) bluetoothStatus = field;

                    if (readOptionalField(stream, field))
                    {
                        if (field >= 0 && field <= 100) ramUsage = field;
                    }
                }
            }
        }

        row = SingleInstantBatteryState(
            batteryStatus,
            powerStatus,
            remainingTime,
            hours,
            minutes,
            seconds,
            day,
            month,
            year,
            cpuUsage,
            wifiStatus,
            bluetoothStatus,
            ramUsage
        );
        return true;
    }

} // namespace

std::vector<SingleInstantBatteryState> readLogRowsFrom(const char* filename,
                                                       std::uintmax_t offset,
                                                       std::uintmax_t& newOffset)
{
    std::vector<SingleInstantBatteryState> the_data;
    newOffset = offset;

    std::ifstream file(filename, std::ios::binary);

    if (!file.is_open()) {
        std::cerr << "Error: Could not open file " << filename << '\n';
        return the_data;
    }

    file.seekg(static_cast<std::streamoff>(offset));
    if (!file) return the_data;

    std::string line;

    while (std::getline(file, line)) {
        // A last line without a newline may still be written by the logger.
        if (file.eof()) break;

        newOffset += static_cast<std::uintmax_t>(line.size()) + 1; // includes '\n'

        if (line.empty()) continue;

        SingleInstantBatteryState row(0, 0, 0, 0, 0, 0, 0, 0, 0);
        if (parseLogLine(line, row)) the_data.push_back(row);
    }

    return the_data;
}

std::vector<SingleInstantBatteryState> read_from_log_file_vector(const char* filename)
{
    std::uintmax_t newOffset = 0;
    return readLogRowsFrom(filename, 0, newOffset);
}

bool readFirstTimestamp(const char* filename, Timestamp& timestamp)
{
    std::ifstream file(filename);
    if (!file.is_open()) return false;

    std::string line;
    while (std::getline(file, line))
    {
        if (line.empty()) continue;

        int batteryStatus, powerStatus, remainingTime;
        int hours, minutes, seconds, day, month, year;
        char comma;

        std::istringstream stream(line);
        if (!(stream >> batteryStatus >> comma
                     >> powerStatus >> comma
                     >> remainingTime >> comma
                     >> hours >> comma
                     >> minutes >> comma
                     >> seconds >> comma
                     >> day >> comma
                     >> month >> comma
                     >> year))
            return false;

        timestamp = { hours, minutes, seconds, day, month, year };
        return true;
    }

    return false;
}

int getSecondsFromTimeStamp(Timestamp t)
{
    return t.seconds + t.minutes * 60 + t.hours * 3600;
}

PairDataWithCount getXYandCount(std::vector<SingleInstantBatteryState> data)
{
    int count = static_cast<int>(data.size());
    int *x = new int[count];
    int *y = new int[count];
    printf("Total count: %d", count);
    PairDataWithCount result= {x, y, count};
    int counter= 0;
    for (const auto& item: data)
    {
        printf("Counter: %d", counter);
        y[counter]= item.getBatteryStatus();
        x[counter]= getSecondsFromTimeStamp(item.getTimeStamp());

        counter++;
    }

    return result;
}

double getEpochFromTimeStamp(Timestamp t)
{
    std::tm tm{};
    tm.tm_sec  = t.seconds;
    tm.tm_min  = t.minutes;
    tm.tm_hour = t.hours;
    tm.tm_mday = t.day;
    tm.tm_mon  = t.month - 1;     // tm_mon is 0-11
    tm.tm_year = t.year - 1900;   // tm_year is years since 1900
    tm.tm_isdst = -1;             // let mktime detect daylight saving time
    return (double)std::mktime(&tm); // log rows store local wall-clock time
}

PlotSeries getXY(const std::vector<SingleInstantBatteryState>& data)
{
    PlotSeries result;
    result.x.reserve(data.size());
    result.y.reserve(data.size());
    result.power.reserve(data.size());
    result.cpu.reserve(data.size());
    result.wifi.reserve(data.size());
    result.bluetooth.reserve(data.size());
    result.ram.reserve(data.size());

    for (const auto& item : data) {
        result.x.push_back(getEpochFromTimeStamp(item.getTimeStamp()));
        result.y.push_back(item.getBatteryStatus());
        result.power.push_back(item.getPowerStatus());
        const int cpu = item.getCpuUsage();
        result.cpu.push_back(cpu >= 0 ? static_cast<double>(cpu)
                                      : std::numeric_limits<double>::quiet_NaN());
        result.wifi.push_back(item.getWifiStatus());
        result.bluetooth.push_back(item.getBluetoothStatus());
        const int ram = item.getRamUsage();
        result.ram.push_back(ram >= 0 ? static_cast<double>(ram)
                                      : std::numeric_limits<double>::quiet_NaN());
    }
    return result;
}