#include "wifi_status.h"
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <string>
#include <vector>
#include <net/if.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

    bool pathExists(const std::string& path)
    {
        struct stat info;
        return stat(path.c_str(), &info) == 0;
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

    /* Reads interface names from /proc/net/wireless. Returns false when the
       file cannot be opened. */
    bool readWirelessInterfacesFromProc(std::vector<std::string>& names)
    {
        std::ifstream file("/proc/net/wireless");
        if (!file.is_open()) return false;

        std::string line;
        int lineNumber = 0;
        while (std::getline(file, line))
        {
            ++lineNumber;
            if (lineNumber <= 2) continue; // two header lines

            const std::size_t colon = line.find(':');
            if (colon == std::string::npos) continue;

            const std::string text = line.substr(0, colon);
            const std::size_t first = text.find_first_not_of(" \t");
            if (first == std::string::npos) continue;
            const std::size_t last = text.find_last_not_of(" \t");
            names.push_back(text.substr(first, last - first + 1));
        }
        return true;
    }

    /* Fallback: scans /sys/class/net for wireless interfaces. Returns false
       when /sys/class/net cannot be opened. */
    bool readWirelessInterfacesFromSys(std::vector<std::string>& names)
    {
        DIR* dir = opendir("/sys/class/net");
        if (!dir) return false;

        while (struct dirent* entry = readdir(dir))
        {
            const std::string name = entry->d_name;
            if (name == "." || name == "..") continue;

            const std::string base = "/sys/class/net/" + name;
            if (pathExists(base + "/wireless") || pathExists(base + "/phy80211"))
                names.push_back(name);
        }
        closedir(dir);
        return true;
    }

    /* 1 = interface up, 0 = interface down, -1 = state unknown. */
    int interfaceState(const std::string& name)
    {
        const int fd = socket(AF_INET, SOCK_DGRAM, 0);
        if (fd >= 0)
        {
            struct ifreq request;
            std::memset(&request, 0, sizeof(request));
            std::strncpy(request.ifr_name, name.c_str(), IFNAMSIZ - 1);
            const int result = ioctl(fd, SIOCGIFFLAGS, &request);
            close(fd);
            if (result == 0) return (request.ifr_flags & IFF_UP) != 0 ? 1 : 0;
        }

        // Read flags from sysfs: hex bit mask, IFF_UP is 0x1.
        const std::string text = readSmallFile("/sys/class/net/" + name + "/flags");
        if (text.empty()) return -1;

        char* end = nullptr;
        const unsigned long flags = std::strtoul(text.c_str(), &end, 16);
        if (end == text.c_str()) return -1;
        return (flags & IFF_UP) != 0 ? 1 : 0;
    }

    /* Checks rfkill switches for Wi-Fi. Returns true when at least one Wi-Fi
       switch exists. Sets blocked to true when all Wi-Fi switches are blocked. */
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
            if (readSmallFile(base + "/type") != "wlan") continue;

            found = true;
            const std::string soft = readSmallFile(base + "/soft");
            const std::string hard = readSmallFile(base + "/hard");
            if (soft == "0" && hard == "0") anyUnblocked = true;
        }
        closedir(dir);

        if (found) blocked = !anyUnblocked;
        return found;
    }

} // namespace

int readWifiStatus()
{
    // rfkill is the radio on/off switch. When all Wi-Fi switches are blocked,
    // Wi-Fi is off.
    bool rfkillBlocked = false;
    if (readRfkill(rfkillBlocked) && rfkillBlocked) return 0;

    bool inspected = false;
    std::vector<std::string> interfaces;
    if (readWirelessInterfacesFromProc(interfaces)) inspected = true;
    if (interfaces.empty() && readWirelessInterfacesFromSys(interfaces)) inspected = true;
    if (!inspected) return -1; // could not inspect the system

    // No wireless interface at all: Wi-Fi is off.
    if (interfaces.empty()) return 0;

    bool hasUnknown = false;
    for (const std::string& name : interfaces)
    {
        const int state = interfaceState(name);
        if (state == 1) return 1;
        if (state < 0) hasUnknown = true;
    }
    return hasUnknown ? -1 : 0;
}
