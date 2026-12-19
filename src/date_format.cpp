#include "date_format.h"
#include <cstdio>

namespace {

    const char* const SHORT_WEEKDAYS[] =
    {
        "Sun.", "Mon.", "Tue.", "Wed.", "Thu.", "Fri.", "Sat."
    };

    const char* const LONG_WEEKDAYS[] =
    {
        "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"
    };

    const char* const SHORT_MONTHS[] =
    {
        "Jan.", "Feb.", "Mar.", "Apr.", "May", "Jun.",
        "Jul.", "Aug.", "Sep.", "Oct.", "Nov.", "Dec."
    };

    const char* const LONG_MONTHS[] =
    {
        "January", "February", "March", "April", "May", "June",
        "July", "August", "September", "October", "November", "December"
    };

    bool isValidTime(const std::tm& time)
    {
        return time.tm_wday >= 0 && time.tm_wday <= 6 &&
               time.tm_mon >= 0 && time.tm_mon <= 11 &&
               time.tm_mday >= 1 && time.tm_mday <= 31;
    }

} // namespace

std::string formatDate(const std::tm& time, DateFormat format)
{
    if (!isValidTime(time)) return "Unknown";

    const int year = time.tm_year + 1900;
    char text[96];

    switch (format)
    {
        case DateFormat::LongWeekday:
            std::snprintf
            (
                text, sizeof(text), "%s %d %s %d %02d:%02d",
                LONG_WEEKDAYS[time.tm_wday], time.tm_mday, LONG_MONTHS[time.tm_mon],
                year, time.tm_hour, time.tm_min
            );
            break;

        case DateFormat::Iso:
            std::snprintf
            (
                text, sizeof(text), "%04d-%02d-%02d %02d:%02d",
                year, time.tm_mon + 1, time.tm_mday, time.tm_hour, time.tm_min
            );
            break;

        case DateFormat::ShortDate:
            std::snprintf
            (
                text, sizeof(text), "%s %d %s [%d]",
                SHORT_WEEKDAYS[time.tm_wday], time.tm_mday, SHORT_MONTHS[time.tm_mon], year
            );
            break;

        case DateFormat::LongDate:
            std::snprintf
            (
                text, sizeof(text), "%s %d %s %d",
                LONG_WEEKDAYS[time.tm_wday], time.tm_mday, LONG_MONTHS[time.tm_mon], year
            );
            break;

        case DateFormat::ShortWeekday:
        default:
            std::snprintf
            (
                text, sizeof(text), "%s %d %s [%d] %02d:%02d",
                SHORT_WEEKDAYS[time.tm_wday], time.tm_mday, SHORT_MONTHS[time.tm_mon],
                year, time.tm_hour, time.tm_min
            );
            break;
    }

    return text;
}

std::string formatDateEpoch(double epochSeconds, DateFormat format)
{
    const std::time_t time = static_cast<std::time_t>(epochSeconds);
    const std::tm* local = std::localtime(&time);
    if (!local) return "Unknown";
    return formatDate(*local, format);
}

std::string formatDateTimestamp(const Timestamp& timestamp, DateFormat format)
{
    std::tm time{};
    time.tm_sec   = timestamp.seconds;
    time.tm_min   = timestamp.minutes;
    time.tm_hour  = timestamp.hours;
    time.tm_mday  = timestamp.day;
    time.tm_mon   = timestamp.month - 1;
    time.tm_year  = timestamp.year - 1900;
    time.tm_isdst = -1;

    if (std::mktime(&time) == static_cast<std::time_t>(-1)) return "Unknown";
    return formatDate(time, format);
}
