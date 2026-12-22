#include "../include/hours.h"
#include "../include/cpu_usage.h"
#include "../include/wifi_status.h"
#include "../include/bluetooth_status.h"
#include "../include/ram_usage.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_power.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_timer.h>
#include <limits.h>
#include <pwd.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#include <errno.h>
#include <stdlib.h>
#include <sys/stat.h>

#define PRINT_EVERY_ 30000 // Delay in milliseconds to print records in the file

const bool debug = true;

// const char *get_log_path() {
// 	static char path[PATH_MAX];
// 	const char *homedir = getenv("HOME");

// 	if (homedir == NULL) {
// 		homedir = getpwuid(getuid())->pw_dir;
// 	}

// 	snprintf(path, sizeof(path), "%s", homedir);
// 	return path;
// }

int get_log_directory(char *path, size_t size)
{
    const char *homedir = getenv("HOME");

    if (homedir == NULL || homedir[0] == '\0')
	{
        struct passwd *pw = getpwuid(getuid());

        if (pw == NULL || pw->pw_dir == NULL)
		{
            return -1;
        }

        homedir = pw->pw_dir;
    }

    int length = snprintf(path, size, "%s/battery-monitor-logs", homedir);

    if (length < 0 || (size_t)length >= size)
	{
        fprintf(stderr, "Log directory path is too long.\n");
        return -1;
    }

    if (mkdir(path, 0755) == -1 && errno != EEXIST)
	{
        perror("Could not create log directory");
        return -1;
    }

    struct stat info;

    if (stat(path, &info) == -1 || !S_ISDIR(info.st_mode))
	{
        fprintf(stderr, "Log path exists but is not a directory.\n");
        return -1;
    }

    return 0;
}

int build_log_filename(const char *log_directory, const struct tm *timeinfo,
                       char *filename, size_t size)
{
    int length = snprintf(
        filename,
        size,
        "%s/%d-%d-%d.log",
        log_directory,
        timeinfo->tm_mday, timeinfo->tm_mon + 1, timeinfo->tm_year + 1900
    );

    if (length < 0 || (size_t)length >= size) {
        fprintf(stderr, "Log filename is too long.\n");
        return -1;
    }

    return 0;
}

int main() {
    time_t rawtime;
    struct tm *timeinfo;

    // Get the current time in seconds since the Unix epoch
    time(&rawtime);

    // Convert to local time format
    timeinfo = localtime(&rawtime);

    char filename[PATH_MAX] = "";
	char log_directory[PATH_MAX];
	
	if (get_log_directory(log_directory, sizeof(log_directory)) != 0) {
        return 1;
    }
	if (build_log_filename(log_directory, timeinfo, filename, sizeof(filename)) != 0) {
        return 1;
    }

    // Date of the current log file, used to switch files at midnight.
    int file_day = timeinfo->tm_mday;
    int file_month = timeinfo->tm_mon + 1;
    int file_year = timeinfo->tm_year + 1900;

    // snprintf(filename, sizeof(filename), "%s/", get_log_path());

    // char date_string[30];
    // snprintf(date_string, sizeof(date_string), "%d-%d-%d", timeinfo->tm_mday, timeinfo->tm_mon + 1, timeinfo->tm_year + 1900);

    if (debug) printf("%s\n", filename);

    // strcat(filename, date_string);
    // strcat(filename, ".log");

    if (debug) printf("File: %s\n", filename);

    SDL_Event event;
    bool running = true;

    Uint32 last_time = SDL_GetTicks();
    const Uint32 delay_interval = PRINT_EVERY_;

    FILE *recorded_data = fopen(filename, "a");
    if (recorded_data == NULL)
	{
        if (debug) printf("Can't open file in append mode");
        return -1;
    }

	// Read the battery once, then write the same values to the log.
	const BatterySnapshot first = getBatterySnapshot();
	int old_power_state = first.powerState;

	// CPU usage is measured between two log writes. The first row has no
	// previous sample, so its CPU usage is unknown (-1).
	CpuUsageTracker cpuUsage;
	const int firstCpu = cpuUsage.sample();
	const int firstWifi = readWifiStatus();
	const int firstBluetooth = readBluetoothStatus();
	const int firstRam = readRamUsage();
	int last_wifi = firstWifi;
	int last_bluetooth = firstBluetooth;

	// print once at start
	fprintf(recorded_data, "%d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d\n", first.percentage, first.powerState, first.remainingSeconds, timeinfo->tm_hour, timeinfo->tm_min, timeinfo->tm_sec, timeinfo->tm_mday, timeinfo->tm_mon + 1, 1900 + timeinfo->tm_year, firstCpu, firstWifi, firstBluetooth, firstRam);

	fflush(recorded_data);
	fclose(recorded_data);

	if (debug) printf("%d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d\n", first.percentage, first.powerState, first.remainingSeconds, timeinfo->tm_hour, timeinfo->tm_min, timeinfo->tm_sec, timeinfo->tm_mday, timeinfo->tm_mon + 1, 1900 + timeinfo->tm_year, firstCpu, firstWifi, firstBluetooth, firstRam);

	while (running)
	{
		while (SDL_PollEvent(&event))
		{
			if (event.type == SDL_EVENT_QUIT)
			{
				running = false;
			}
		}

		Uint32 current_time = SDL_GetTicks();

		// Read the battery once per check, so all logged values come from
		// the same SDL_GetPowerInfo() call.
		const BatterySnapshot current = getBatterySnapshot();
		const bool state_changed = current.powerState != old_power_state;
		const bool periodic_due = current_time - last_time >= delay_interval;

		// Write every 30 s in all power states, and right away when the
		// power state changes.
		if (periodic_due || state_changed)
		{
			// Update the time
			time(&rawtime);
			timeinfo = localtime(&rawtime);

			// Move to the new date file when the day changes.
			if (timeinfo->tm_mday != file_day ||
			    timeinfo->tm_mon + 1 != file_month ||
			    timeinfo->tm_year + 1900 != file_year)
			{
				if (build_log_filename(log_directory, timeinfo, filename, sizeof(filename)) != 0)
					return 1;
				file_day = timeinfo->tm_mday;
				file_month = timeinfo->tm_mon + 1;
				file_year = timeinfo->tm_year + 1900;
				if (debug) printf("New day, switching to %s\n", filename);
			}

			// Wi-Fi and Bluetooth are checked only on the 30 s record.
			// A record on a power state change keeps the last checked values.
			// The 30 s timer is not reset by a state change, so the periodic
			// record and the checks stay on time.
			if (periodic_due)
			{
				last_time = current_time;
				last_wifi = readWifiStatus();
				last_bluetooth = readBluetoothStatus();
			}

			const int cpuPercent = cpuUsage.sample();
			const int wifiStatus = last_wifi;
			const int bluetoothStatus = last_bluetooth;
			const int ramPercent = readRamUsage();

			FILE *recorded_data = fopen(filename, "a");
			if (recorded_data == NULL) {
				if (debug) printf("Can't open file in append mode");
				return -1;
			}

			// write in the file
			fprintf(recorded_data, "%d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d\n",
					current.percentage, current.powerState, current.remainingSeconds,
					timeinfo->tm_hour, timeinfo->tm_min, timeinfo->tm_sec,
					timeinfo->tm_mday, timeinfo->tm_mon + 1,
					1900 + timeinfo->tm_year, cpuPercent, wifiStatus, bluetoothStatus,
					ramPercent);
			// force the writing immediately by flushing the buffer
			fflush(recorded_data);
			fclose(recorded_data);

			// print on the command line for debugging
			if (debug) printf("%d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d\n", current.percentage, current.powerState, current.remainingSeconds, timeinfo->tm_hour, timeinfo->tm_min, timeinfo->tm_sec, timeinfo->tm_mday, timeinfo->tm_mon + 1, 1900 + timeinfo->tm_year, cpuPercent, wifiStatus, bluetoothStatus, ramPercent);
			// format: percentage, state, remaining, hh, mm, ss, dd, MM, yyyy, cpu percent, wifi, bluetooth, ram percent
			// cpu percent is -1 when unknown
			// ram percent is -1 when unknown
			// wifi is 1 for on, 0 for off, -1 when unknown
			// bluetooth is 1 for on, 0 for off, -1 when unknown
			// remaining is in seconds (SDL_GetPowerInfo), -1 when unknown

			old_power_state = current.powerState;
		}
		SDL_Delay(500);
  	}

  	return 0;
}