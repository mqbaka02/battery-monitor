#include "bluetooth_status.h"
#include <cstdio>
#include <dirent.h>
#include <fstream>
#include <string>

namespace {

    /* Runs a shell command and reads its standard output. */
    bool runCommand(const char* command, std::string& output)
    {
        FILE* pipe = popen(command, "r");
        if (!pipe) return false;

        char buffer[256];
        while (std::fgets(buffer, sizeof(buffer), pipe)) output += buffer;
        return pclose(pipe) != -1;
    }

    bool contains(const std::string& text, const char* part)
    {
        return text.find(part) != std::string::npos;
    }

    std::string readSmallFile(const std::string& path)
    {
        std::ifstream file(path);
        if (!file.is_open()) return {};

        std::string value;
        std::getline(file, value);
        while (!value.empty() &&
               (value.back() == '\n' || value.back() == '\r' ||
                value.back() == ' ' || value.back() == '\t'))
            value.pop_back();
        return value;
    }

    /* Checks rfkill switches for Bluetooth. Returns true when at least one
       Bluetooth switch exists. Sets blocked to true when all are blocked. */
    bool readRfkill(bool& blocked)
    {
        DIR* dir = opendir("/sys/class/rfkill");
        if (!dir) return false;

        bool found = false;
        bool anyUnblocked = false;
        while (struct dirent* entry = readdir(dir))
        {
            const std::string name = entry->d_name;
            if (name.rfind("rfkill", 0) != 0) continue;

            const std::string base = "/sys/class/rfkill/" + name;
            if (readSmallFile(base + "/type") != "bluetooth") continue;

            found = true;
            const std::string soft = readSmallFile(base + "/soft");
            const std::string hard = readSmallFile(base + "/hard");
            if (soft == "0" && hard == "0") anyUnblocked = true;
        }
        closedir(dir);

        if (found) blocked = !anyUnblocked;
        return found;
    }

    /* True when /sys/class/bluetooth exists and lists no adapter. */
    bool hasNoAdapter()
    {
        DIR* dir = opendir("/sys/class/bluetooth");
        if (!dir) return false;

        bool hasAdapter = false;
        while (struct dirent* entry = readdir(dir))
        {
            if (entry->d_name[0] == 'h' && entry->d_name[1] == 'c' &&
                entry->d_name[2] == 'i')
                hasAdapter = true;
        }
        closedir(dir);
        return !hasAdapter;
    }

} // namespace

int readBluetoothStatus()
{
    std::string output;

    // BlueZ: bluetoothctl reports the adapter power state.
    if (runCommand("timeout 2 bluetoothctl show 2>/dev/null", output))
    {
        if (contains(output, "Powered: yes")) return 1;
        if (contains(output, "Powered: no")) return 0;
        if (contains(output, "No default controller")) return 0;
    }

    // Older BlueZ: hciconfig shows if the adapter is up.
    output.clear();
    if (runCommand("timeout 2 hciconfig 2>/dev/null", output))
    {
        if (contains(output, "UP RUNNING")) return 1;
        if (contains(output, "DOWN")) return 0;
    }

    // Fall back to rfkill when the tools do not tell the state.
    bool rfkillBlocked = false;
    if (readRfkill(rfkillBlocked)) return rfkillBlocked ? 0 : 1;

    // No adapter and no rfkill switch: Bluetooth is off.
    if (hasNoAdapter()) return 0;

    return -1;
}
