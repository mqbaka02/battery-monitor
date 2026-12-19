#pragma once
#include <ctime>
#include <string>
#include "read_logs.h"

/* Human-readable date formats. */
enum class DateFormat
{
    ShortWeekday, // "Sat. 19 Dec. [2026] 13:21"
    LongWeekday,  // "Saturday 19 December 2026 13:21"
    Iso,          // "2026-12-19 13:21"
    ShortDate,    // "Sat. 19 Dec. [2026]"
    LongDate      // "Saturday 19 December 2026"
};

/* Formats broken-down local time. */
std::string formatDate(const std::tm& time, DateFormat format = DateFormat::ShortWeekday);

/* Formats epoch seconds as local time. Returns "Unknown" on failure. */
std::string formatDateEpoch(double epochSeconds, DateFormat format = DateFormat::ShortWeekday);

/* Formats a timestamp from a log row. */
std::string formatDateTimestamp(const Timestamp& timestamp, DateFormat format = DateFormat::ShortWeekday);
