#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>
#include <implot.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <future>
#include <initializer_list>
#include <limits>
#include <string>
#include <unordered_map>
#include <vector>
#include <pwd.h>
#include <unistd.h>
#include "hours.h"
#include "data.h"
#include "read_logs.h"
#include "stats.h"
#include "date_format.h"
#include "estimate.h"
#include "cpu_usage.h"
#include "wifi_status.h"
#include "bluetooth_status.h"
#include "ram_usage.h"

namespace {

    /*Window layout */
    constexpr int WINDOW_WIDTH  = 960;
    constexpr int WINDOW_HEIGHT = 640;

    constexpr ImVec2 BATTERY_PANEL_POS  {0, 0};
    constexpr float  BATTERY_PANEL_WIDTH = 960;
    constexpr float  PLOT_PANEL_MARGIN  = 0.0f; // bottom margin

    /*The battery panel has two text columns and a bar below them.*/
    constexpr float  PANEL_PADDING    = 8.0f; // padding around the panel content
    constexpr float  INFO_START_Y     = 8.0f;
    constexpr int    INFO_LEFT_LINES  = 3;    // capacity, remaining, estimate
    constexpr int    INFO_RIGHT_LINES = 4;    // CPU, RAM, Wi-Fi, Bluetooth
    constexpr float  INFO_COLUMN_GAP  = 24.0f; // space between the two text columns
    constexpr float  BAR_TOP_GAP      = 8.0f; // space between the texts and the battery bar

    /*Right side of the battery panel: Stats button and day selector.*/
    constexpr float  STATS_BUTTON_WIDTH  = 56.0f;
    constexpr float  STATS_BUTTON_OFFSET = 212.0f; // from the panel right edge to the button left
    constexpr float  DAY_COMBO_WIDTH     = 140.0f;
    constexpr float  DAY_COMBO_OFFSET    = 152.0f; // from the panel right edge to the combo left

    constexpr ImGuiWindowFlags PANEL_FLAGS=
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove     | ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;

    /*Battery constants */
    constexpr int BATTERY_MARGIN = 8; // Default Imgui Window padding according to Google
    constexpr int BATTERY_WIDTH  = 960 - 16;
    constexpr int BATTERY_HEIGHT = 5;
    constexpr int BATTERY_BORDER = 1;

    constexpr ImU32 COL_GREEN = IM_COL32(55, 255, 55, 255);
    constexpr ImU32 COL_BLUE  = IM_COL32(55, 55, 255, 255);
    constexpr ImU32 COL_RED   = IM_COL32(255, 55, 55, 255);
    constexpr ImU32 COL_WHITE = IM_COL32(255, 255, 255, 255);

    /*Thickness of the Wi-Fi and Bluetooth plot lines and size of their dots, in pixels*/
    constexpr float RADIO_LINE_THICKNESS = 5.0f;
    constexpr float RADIO_DOT_SIZE       = 4.0f;

    /*Thickness of the CPU and RAM plot lines, in pixels*/
    constexpr float CPU_LINE_THICKNESS = 1.5f;
    constexpr float RAM_LINE_THICKNESS = 1.5f;

    /*Thickness of the battery plot line and size of its dots, in pixels*/
    constexpr float BATTERY_LINE_THICKNESS = 2.0f;
    constexpr float BATTERY_DOT_SIZE       = 3.0f;

    /*Time interval for logging*/
    constexpr int LOG_EVERY_N_FRAMES = 60;

    /*Frame rate cap: keeps the app from using much CPU and battery*/
    constexpr int TARGET_FPS = 60;
    constexpr Uint64 FRAME_TIME_MS = 1000 / TARGET_FPS;

    /*The battery is read once per second, not once per frame*/
    constexpr Uint64 BATTERY_READ_INTERVAL_MS = 1000;

    struct BatteryInfo
    {
        int         percentage;
        int         powerState;
        std::string remaining;
    };

    /*One SDL_GetPowerInfo() call fills all battery fields.*/
    BatteryInfo readBattery()
    {
        const BatterySnapshot snapshot = getBatterySnapshot();
        return { snapshot.percentage, snapshot.powerState, formatRemaining(snapshot.remainingSeconds) };
    }

    ImU32 decideColor(int powerState)
    {
        switch (powerState)
        {
            case POWER_CHARGING:
            case POWER_CHARGED:    return COL_GREEN;

            case POWER_ON_BATTERY: return COL_BLUE;

            default:               return COL_RED;
        }
    }

    void drawBattery(ImDrawList* drawList, ImVec2 position, int percentage, int powerState)
    {
        const ImVec2 outerSize
        (
            BATTERY_WIDTH  + 2 * BATTERY_BORDER,
            BATTERY_HEIGHT + 2 * BATTERY_BORDER
        );
        const ImVec2 innerPos(position.x + BATTERY_BORDER, position.y + BATTERY_BORDER);
        const float  fillWidth = BATTERY_WIDTH * percentage / 100.0f;

        drawList->AddRectFilled(position, ImVec2(position.x + outerSize.x, position.y + outerSize.y), COL_WHITE);
        drawList->AddRectFilled
        (
            innerPos,
            ImVec2(innerPos.x + fillWidth, innerPos.y + BATTERY_HEIGHT),
            decideColor(powerState)
        );
    }

    std::string formatDuration(double seconds)
    {
        const long total = static_cast<long>(seconds + 0.5);
        const long hours = total / 3600;
        const long minutes = (total % 3600) / 60;
        const long secs = total % 60;

        char text[64];
        if (hours > 0)
            std::snprintf(text, sizeof(text), "%ldh %02ldm", hours, minutes);
        else if (minutes > 0)
            std::snprintf(text, sizeof(text), "%ldm %02lds", minutes, secs);
        else
            std::snprintf(text, sizeof(text), "%lds", secs);
        return text;
    }

    /* Text for the live estimate from today's log. */
    std::string formatEstimate(const LiveEstimate& estimate)
    {
        char text[128];
        if (estimate.hasDischarge)
        {
            std::snprintf
            (
                text, sizeof(text),
                "Log estimate: %.1f%% per hour, %s to empty",
                estimate.dischargeRatePerHour,
                formatDuration(estimate.timeToEmptySeconds).c_str()
            );
            return text;
        }
        if (estimate.hasCharge)
        {
            std::snprintf
            (
                text, sizeof(text),
                "Log estimate: %.1f%% per hour, %s to full",
                estimate.chargeRatePerHour,
                formatDuration(estimate.timeToFullSeconds).c_str()
            );
            return text;
        }
        return "Log estimate: N/A";
    }

    /*UI utility functions*/
    void beginPanel(const char* name, ImVec2 pos, ImVec2 size)
    {
        ImGui::SetNextWindowPos(pos);
        ImGui::SetNextWindowSize(size);
        ImGui::Begin(name, nullptr, PANEL_FLAGS);
    }

    const char* serviceStateLabel(int state)
    {
        if (state == 1) return "On";
        if (state == 0) return "Off";
        return "N/A";
    }

    /*Texts of the battery panel, measured so the columns can be placed
       from the current text size.*/
    struct BatteryTexts
    {
        std::string capacity;
        std::string remaining;
        std::string estimate;
        std::string cpu;
        std::string ram;
        std::string wifi;
        std::string bluetooth;
        float leftWidth;
        float rightWidth;
    };

    BatteryTexts buildBatteryTexts(const BatteryInfo& battery, const LiveEstimate& estimate,
                                   int cpuUsage, int ramUsage, int wifiState, int bluetoothState)
    {
        BatteryTexts texts;
        char buffer[128];

        std::snprintf(buffer, sizeof(buffer), "Battery capacity : %d%%", battery.percentage);
        texts.capacity = buffer;
        texts.remaining = battery.remaining;
        texts.estimate = formatEstimate(estimate);

        if (cpuUsage >= 0)
            std::snprintf(buffer, sizeof(buffer), "CPU usage: %d%%", cpuUsage);
        else
            std::snprintf(buffer, sizeof(buffer), "CPU usage: N/A");
        texts.cpu = buffer;

        if (ramUsage >= 0)
            std::snprintf(buffer, sizeof(buffer), "RAM usage: %d%%", ramUsage);
        else
            std::snprintf(buffer, sizeof(buffer), "RAM usage: N/A");
        texts.ram = buffer;

        std::snprintf(buffer, sizeof(buffer), "Wi-Fi: %s", serviceStateLabel(wifiState));
        texts.wifi = buffer;

        std::snprintf(buffer, sizeof(buffer), "Bluetooth: %s", serviceStateLabel(bluetoothState));
        texts.bluetooth = buffer;

        texts.leftWidth = std::max
        (
            ImGui::CalcTextSize(texts.capacity.c_str()).x,
            std::max
            (
                ImGui::CalcTextSize(texts.remaining.c_str()).x,
                ImGui::CalcTextSize(texts.estimate.c_str()).x
            )
        );
        texts.rightWidth = std::max
        (
            ImGui::CalcTextSize(texts.cpu.c_str()).x,
            std::max
            (
                ImGui::CalcTextSize(texts.ram.c_str()).x,
                std::max
                (
                    ImGui::CalcTextSize(texts.wifi.c_str()).x,
                    ImGui::CalcTextSize(texts.bluetooth.c_str()).x
                )
            )
        );
        return texts;
    }

    /*Positions that depend on the current text size, so the panel and the plot
       stay correct when the font size changes. No text or control overlaps.*/
    struct BatteryLayout
    {
        float leftX;
        float leftY;
        float rightX;
        float rightY;
        float barY;
        float panelHeight;
    };

    BatteryLayout computeBatteryLayout(float leftWidth, float rightWidth)
    {
        const float lineHeight = ImGui::GetTextLineHeight();
        const float lineStep   = ImGui::GetTextLineHeightWithSpacing();
        const float frameHeight = ImGui::GetFrameHeight();
        const float contentRight = BATTERY_PANEL_WIDTH - PANEL_PADDING;

        // The Stats button and day selector sit at the top right.
        const float controlsLeft = BATTERY_PANEL_WIDTH - STATS_BUTTON_OFFSET;
        const float controlsBottom = INFO_START_Y + frameHeight;

        // Move the left column below the controls when it is too wide.
        const float leftX = PANEL_PADDING;
        const float textStartY = leftX + leftWidth > controlsLeft
            ? controlsBottom + INFO_COLUMN_GAP
            : INFO_START_Y;
        const float leftBottom = textStartY + (INFO_LEFT_LINES - 1) * lineStep + lineHeight;

        // Place the right column after the left column when both fit.
        float rightX = leftX + leftWidth + INFO_COLUMN_GAP;
        float rightY = textStartY;
        if (rightX + rightWidth > contentRight)
        {
            // Too wide to sit side by side: stack the right column below.
            rightX = leftX;
            rightY = leftBottom + INFO_COLUMN_GAP;
        }
        else if (rightX + rightWidth > controlsLeft && rightY == INFO_START_Y)
        {
            // Move the right column below the controls when it hits them.
            rightY = controlsBottom + INFO_COLUMN_GAP;
        }

        const float rightBottom = rightY + (INFO_RIGHT_LINES - 1) * lineStep + lineHeight;
        const float barY = std::max(leftBottom, rightBottom) + BAR_TOP_GAP;
        const float barHeight = BATTERY_HEIGHT + 2 * BATTERY_BORDER;
        return { leftX, textStartY, rightX, rightY, barY, barY + barHeight + PANEL_PADDING };
    }

    /* ImGui lays out items line by line: after each text, ItemSize() moves the
       cursor to the start of the next line and resets the cursor X to the
       window content edge. Set the position again for every text, so each
       text stays in its column. */
    void textColumn(float x, float y, std::initializer_list<const char*> lines)
    {
        const float lineStep = ImGui::GetTextLineHeightWithSpacing();
        int line = 0;
        for (const char* text : lines)
        {
            ImGui::SetCursorPos(ImVec2(x, y + line * lineStep));
            ImGui::TextUnformatted(text);
            ++line;
        }
    }

    /* Draws the battery readout and bar. */
    void batterySection(const BatteryInfo& battery, const BatteryTexts& texts,
                        const BatteryLayout& layout)
    {
        // Left column: battery texts.
        textColumn(layout.leftX, layout.leftY,
                   { texts.capacity.c_str(), texts.remaining.c_str(), texts.estimate.c_str() });

        // Right column: CPU and RAM usage, Wi-Fi and Bluetooth states.
        textColumn(layout.rightX, layout.rightY,
                   { texts.cpu.c_str(), texts.ram.c_str(), texts.wifi.c_str(), texts.bluetooth.c_str() });

        // Battery bar across the bottom of the panel.
        ImGui::SetCursorPos(ImVec2(layout.leftX, layout.barY));
        drawBattery
        (
            ImGui::GetWindowDrawList(),
            ImGui::GetCursorScreenPos(),
            battery.percentage,
            battery.powerState
        );
        ImGui::Dummy
        (
            ImVec2
            (
                BATTERY_WIDTH + 2 * BATTERY_BORDER,
                BATTERY_HEIGHT + 2 * BATTERY_BORDER
            )
        );
    }

    struct Segment
    {
        size_t start;
        size_t count;
        int power;
    };

    std::vector<Segment> buildSegments(const PlotSeries& series)
    {
        std::vector<Segment> segs;
        const size_t n= series.x.size();

        if (n< 2) return segs;

        size_t start= 0;
        for (size_t i= 1; i< n; i++)
        {
            if (series.power[i] != series.power[start]) //if the power state changes
            {
                segs.push_back({start, i - start + 1, series.power[start]}); //
                start= i;
            }
        }
        segs.push_back({start, n - start, series.power[start]});

        return segs;
    }

    const char* powerLabel(int powerState)
    {
        switch (powerState)
        {
            case POWER_CHARGING:
            case POWER_CHARGED:    return "Charging / AC";

            case POWER_ON_BATTERY: return "On battery";

            default:               return "Unknown";
        }
    }

    /* Plot data for one service state. A horizontal line covers each period
       when the service is on. Dots mark the rows where the state changes. */
    struct ServiceLine
    {
        std::vector<double> lineX;
        std::vector<double> lineY;
        std::vector<double> dotX;
        std::vector<double> dotY;
    };

    ServiceLine buildServiceLine(const std::vector<double>& x,
                                 const std::vector<int>& status,
                                 double onLevel)
    {
        ServiceLine result;
        const size_t n = x.size();
        if (n == 0 || status.size() != n) return result;

        const double gap = std::numeric_limits<double>::quiet_NaN();
        int previous = -2; // no previous row yet
        bool running = false;

        for (size_t i = 0; i < n; ++i)
        {
            int state = status[i];
            if (state != 0 && state != 1) state = -1;
            if (state == previous) continue;

            if (running)
            {
                // Close the on line at the first row where the service is
                // no longer on.
                result.lineX.push_back(x[i]);
                result.lineY.push_back(onLevel);
                result.lineX.push_back(gap);
                result.lineY.push_back(gap);
                running = false;
            }

            if (state == 1)
            {
                running = true;
                result.lineX.push_back(x[i]);
                result.lineY.push_back(onLevel);
            }

            // A dot marks a state change. The first row is the starting
            // state, not a change, so an off service has no dot at the start.
            if (previous != -2)
            {
                result.dotX.push_back(x[i]);
                result.dotY.push_back(onLevel);
            }
            previous = state;
        }

        if (running)
        {
            // The service is still on at the last row.
            result.lineX.push_back(x.back());
            result.lineY.push_back(onLevel);
        }
        return result;
    }

    void plotServiceLine(const char* label, const char* dotLabel,
                         const ServiceLine& line, const ImVec4& color)
    {
        if (line.lineX.size() >= 2)
        {
            ImPlot::SetNextLineStyle(color, RADIO_LINE_THICKNESS);
            ImPlot::PlotLine(label, line.lineX.data(), line.lineY.data(),
                             static_cast<int>(line.lineX.size()));
        }
        else
        {
            // No on period in this log. Add an empty item so the label still
            // shows in the legend.
            const double gap = std::numeric_limits<double>::quiet_NaN();
            ImPlot::PlotLine(label, &gap, &gap, 1);
        }
        if (!line.dotX.empty())
        {
            ImPlot::SetNextMarkerStyle(ImPlotMarker_Circle, RADIO_DOT_SIZE, color, -1.0f);
            ImPlot::PlotScatter(dotLabel, line.dotX.data(), line.dotY.data(),
                                static_cast<int>(line.dotX.size()));
        }
    }

    /* Replaces unknown values (NaN) so the CPU and RAM lines are continuous.
       Known values on both sides are joined by a straight line. When only one
       side has known values, the line stays level from or to that value. */
    std::vector<double> fillGaps(const std::vector<double>& values)
    {
        std::vector<double> filled = values;
        const size_t n = filled.size();
        size_t first = n;
        size_t last = n;
        for (size_t i = 0; i < n; ++i)
        {
            if (!std::isfinite(filled[i])) continue;
            if (first == n) first = i;
            last = i;
        }
        if (first == n) return {}; // no known value

        for (size_t i = 0; i < first; ++i) filled[i] = filled[first];
        for (size_t i = last + 1; i < n; ++i) filled[i] = filled[last];

        size_t previous = first;
        for (size_t i = first + 1; i <= last; ++i)
        {
            if (!std::isfinite(filled[i])) continue;
            if (i - previous > 1)
            {
                const double startValue = filled[previous];
                const double endValue = filled[i];
                const double span = static_cast<double>(i - previous);
                for (size_t j = previous + 1; j < i; ++j)
                {
                    const double t = static_cast<double>(j - previous) / span;
                    filled[j] = startValue + (endValue - startValue) * t;
                }
            }
            previous = i;
        }
        return filled;
    }

    /* Draws a line for values that can be unknown (NaN). Unknown values are
       filled so the line stays continuous. When there is no data, an empty
       item keeps the legend entry. */
    void plotFilledLine(const char* label, const std::vector<double>& x,
                        const std::vector<double>& values,
                        const ImVec4& color, float thickness)
    {
        const int n = static_cast<int>(x.size());
        const std::vector<double> filled =
            n > 0 && static_cast<int>(values.size()) == n
                ? fillGaps(values)
                : std::vector<double>{};
        if (!filled.empty())
        {
            ImPlot::SetNextLineStyle(color, thickness);
            ImPlot::PlotLine(label, x.data(), filled.data(), n);
        }
        else
        {
            const double gap = std::numeric_limits<double>::quiet_NaN();
            ImPlot::PlotLine(label, &gap, &gap, 1);
        }
    }

    void plotSection_(const PlotSeries& series, const std::vector<Segment>& segments, bool& fitXAxis)
    {
        // ImPlot uses a fixed default height (300 px) for size.y == 0.
        // Pass -1 so the plot fills the whole plot panel.
        if (!ImPlot::BeginPlot("Battery usage", ImVec2(-1.0f, -1.0f))) return;

        // Log rows store local wall-clock time. getEpochFromTimeStamp() converts
        // them with mktime(), so ImPlot must format axis labels in local time.
        ImPlotStyle& style = ImPlot::GetStyle();
        style.Use24HourClock = true;   // 13:45 instead of 1:45pm
        style.UseISO8601     = true;  // true gives 2026-01-29 instead of 01/29/2026
        style.UseLocalTime   = true;  // axis labels use the same local time as the log

        ImPlot::SetupAxis(ImAxis_X1);
        ImPlot::SetupAxisScale(ImAxis_X1, ImPlotScale_Time);
        ImPlot::SetupAxisLimits(ImAxis_Y1, 0, 100);

        const int n = (int)series.x.size();
        if (n > 0)
        {
            // Refit when another log is selected; otherwise keep the user's view.
            ImPlot::SetupAxisLimits(
                ImAxis_X1,
                series.x.front(),
                series.x.back(),
                fitXAxis ? ImPlotCond_Always : ImPlotCond_Once
            );
            ImPlot::SetupAxisLimitsConstraints(ImAxis_Y1, 0, 100);
            fitXAxis = false;
        }

        // Shaded areas first, so the line is drawn on top
        for (const Segment& seg : segments)
        {
            if (seg.count < 2) continue;

            const ImVec4 color = ImGui::ColorConvertU32ToFloat4(decideColor(seg.power));
            ImPlot::SetNextFillStyle(color, 0.35f);
            ImPlot::PlotShaded
            (
                powerLabel(seg.power),
                series.x.data() + seg.start,
                series.y.data() + seg.start,
                (int)seg.count,
                0.0
            );
        }

        if (n > 0)
        {
            ImPlot::SetNextLineStyle(ImVec4(1, 1, 1, 1), BATTERY_LINE_THICKNESS);
            ImPlot::SetNextMarkerStyle(ImPlotMarker_Circle, BATTERY_DOT_SIZE,
                                       ImVec4(1, 1, 1, 1), -1.0f);
            ImPlot::PlotLine("Battery %", series.x.data(), series.y.data(), n);
        }

        // CPU and RAM usage lines, in other colors. They are plain lines
        // (stroke only, no fill). Unknown values are filled so the lines stay
        // continuous.
        plotFilledLine("CPU %", series.x, series.cpu,
                       ImVec4(1.0f, 0.65f, 0.15f, 1.0f), CPU_LINE_THICKNESS);
        plotFilledLine("RAM %", series.x, series.ram,
                       ImVec4(0.20f, 0.85f, 0.65f, 1.0f), RAM_LINE_THICKNESS);

        // Wi-Fi is drawn at 40% and Bluetooth at 20% on the y axis.
        // A horizontal line covers each period when the service is on.
        if (n > 0 && static_cast<int>(series.wifi.size()) == n)
        {
            const ServiceLine wifi = buildServiceLine(series.x, series.wifi, 40.0);
            plotServiceLine("Wi-Fi", "##wifi_dots", wifi, ImVec4(0.30f, 0.70f, 1.0f, 1.0f));
        }
        if (n > 0 && static_cast<int>(series.bluetooth.size()) == n)
        {
            const ServiceLine bluetooth = buildServiceLine(series.x, series.bluetooth, 20.0);
            plotServiceLine("Bluetooth", "##bluetooth_dots", bluetooth,
                            ImVec4(0.70f, 0.40f, 1.0f, 1.0f));
        }

        ImPlot::EndPlot();
    }

    /*Frame plumbing */
    /** Returns false once the user asks to quit. */
    bool pumpEvents()
    {
        bool running = true;
        SDL_Event event;
        while (SDL_PollEvent(&event))
        {
            ImGui_ImplSDL3_ProcessEvent(&event);
            if (event.type == SDL_EVENT_QUIT) running = false;
        }
        return running;
    }

    void beginImGuiFrame()
    {
        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
    }

    void renderFrame(SDL_Renderer* renderer)
    {
        ImGui::Render();
        SDL_SetRenderDrawColor(renderer, 25, 25, 25, 255);
        SDL_RenderClear(renderer);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
        SDL_RenderPresent(renderer);
    }

    void logBattery(FILE* file, int frame, const BatteryInfo& battery)
    {
        if (file && frame % LOG_EVERY_N_FRAMES == 0)
            fprintf
            (
                file,
                "Frame : %d, battery : %d%%, %s\n",
                frame,
                battery.percentage,
                battery.remaining.c_str()
            );
    }

    struct LogFile
    {
        std::string name;
        std::string path;
        long dateKey; // yyyymmdd, used to sort by day
        std::string label; // date of the first record in a readable format
    };

    struct FileStamp
    {
        bool exists = false;
        std::uintmax_t size = 0;
        std::filesystem::file_time_type modified{};

        bool operator==(const FileStamp& other) const
        {
            return exists == other.exists &&
                   size == other.size &&
                   modified == other.modified;
        }

        bool operator!=(const FileStamp& other) const
        {
            return !(*this == other);
        }
    };

    /* The logger saves files as <day>-<month>-<year>.log in this folder. */
    std::string getLogDirectory()
    {
        const char* home = std::getenv("HOME");
        if (!home || home[0] == '\0')
        {
            struct passwd* pw = getpwuid(getuid());
            if (pw && pw->pw_dir) home = pw->pw_dir;
        }
        if (!home || home[0] == '\0') return "";
        return std::string(home) + "/battery-monitor-logs";
    }

    std::string getTodayLogName()
    {
        const std::time_t now = std::time(nullptr);
        const std::tm* t = std::localtime(&now);
        if (!t) return "";

        char name[64];
        std::snprintf
        (
            name, sizeof(name), "%d-%d-%d.log",
            t->tm_mday, t->tm_mon + 1, t->tm_year + 1900
        );
        return name;
    }

    bool parseLogName(const std::string& name, long& dateKey)
    {
        const std::string ext = ".log";
        if (name.size() <= ext.size() ||
            name.compare(name.size() - ext.size(), ext.size(), ext) != 0)
            return false;

        const std::string stem = name.substr(0, name.size() - ext.size());
        int day = 0, month = 0, year = 0, used = 0;
        if (std::sscanf(stem.c_str(), "%d-%d-%d%n", &day, &month, &year, &used) != 3)
            return false;
        if (used != static_cast<int>(stem.size())) return false;
        if (day < 1 || day > 31 || month < 1 || month > 12 || year < 1970)
            return false;

        dateKey = static_cast<long>(year) * 10000 + month * 100 + day;
        return true;
    }

    std::string formatLogLabel(const std::string& path, long dateKey)
    {
        Timestamp timestamp{};
        if (readFirstTimestamp(path.c_str(), timestamp))
            return formatDateTimestamp(timestamp);

        // Fallback: use the date from the file name at midnight.
        const int day = static_cast<int>(dateKey % 100);
        const int month = static_cast<int>((dateKey / 100) % 100);
        const int year = static_cast<int>(dateKey / 10000);

        std::tm time{};
        time.tm_mday  = day;
        time.tm_mon   = month - 1;
        time.tm_year  = year - 1900;
        time.tm_isdst = -1;
        if (std::mktime(&time) == static_cast<std::time_t>(-1)) return path;
        return formatDate(time);
    }

    /* Lists log files. First-record labels are cached by path so the files
       are not opened again for the day selector. */
    std::vector<LogFile> listLogs(const std::string& directory,
                                  std::unordered_map<std::string, std::string>& labelCache)
    {
        std::vector<LogFile> logs;
        if (directory.empty()) return logs;

        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator(directory, ec))
        {
            if (ec) break;

            std::error_code typeEc;
            if (!entry.is_regular_file(typeEc) || typeEc) continue;

            const std::string name = entry.path().filename().string();
            long key = 0;
            if (!parseLogName(name, key)) continue;

            const std::string path = entry.path().string();
            auto cached = labelCache.find(path);
            if (cached == labelCache.end())
            {
                const std::string label = formatLogLabel(path, key);
                cached = labelCache.emplace(path, label).first;
            }
            logs.push_back({ name, path, key, cached->second });
        }

        std::sort
        (
            logs.begin(), logs.end(),
            [](const LogFile& a, const LogFile& b)
            {
                if (a.dateKey != b.dateKey) return a.dateKey > b.dateKey;
                return a.name < b.name;
            }
        );
        return logs;
    }

    FileStamp getFileStamp(const std::string& path)
    {
        FileStamp stamp;
        if (path.empty()) return stamp;

        std::error_code ec;
        if (!std::filesystem::exists(path, ec) || ec) return stamp;

        stamp.exists = true;
        stamp.size = std::filesystem::file_size(path, ec);
        if (ec)
        {
            stamp.size = 0;
            ec.clear();
        }
        stamp.modified = std::filesystem::last_write_time(path, ec);
        return stamp;
    }

    struct AppState
    {
        std::string logDirectory;
        std::string todayPath;
        long todayKey = 0;
        std::vector<LogFile> allLogs;
        std::vector<LogFile> recentLogs; // up to three logs before today
        PlotSeries plots;
        std::vector<Segment> segments;
        std::string selectedPath;
        std::string selectedLabel;
        FileStamp selectedStamp;
        FileStamp todayStamp;
        std::vector<SingleInstantBatteryState> todayRows;
        std::uintmax_t todayOffset = 0; // bytes of today's log already read
        LiveEstimate estimate;
        std::unordered_map<std::string, std::string> labelCache;
        bool fitXAxis = true;
        bool showAllLogs = false;
        bool showStats = false;
        bool statsPending = false;
        std::future<BatteryStats> pendingStats;
        BatteryStats stats;
        Uint64 lastLogCheck = 0;
    };

    std::string labelForPath(const AppState& app, const std::string& path)
    {
        if (path == app.todayPath) return "Today";

        for (const LogFile& log : app.allLogs)
        {
            if (log.path == path) return log.label;
        }

        const std::string name = std::filesystem::path(path).filename().string();
        long key = 0;
        parseLogName(name, key);
        return formatLogLabel(path, key);
    }

    void refreshLogs(AppState& app)
    {
        app.allLogs = listLogs(app.logDirectory, app.labelCache);
        app.recentLogs.clear();
        for (const LogFile& log : app.allLogs)
        {
            if (log.dateKey < app.todayKey && app.recentLogs.size() < 3)
                app.recentLogs.push_back(log);
        }
    }

    void loadLog(AppState& app, const std::string& path)
    {
        std::vector<SingleInstantBatteryState> s = read_from_log_file_vector(path.c_str());
        app.plots = getXY(s);
        app.segments = buildSegments(app.plots);
    }

    void clearLog(AppState& app)
    {
        app.plots = PlotSeries{};
        app.segments.clear();
        app.fitXAxis = true;
    }

    /* Reads new rows of today's log and updates the live estimate. Also
       updates the plot when "Today" is the selected log. */
    void refreshTodayData(AppState& app)
    {
        if (app.todayPath.empty())
        {
            app.todayStamp = FileStamp{};
            app.todayRows.clear();
            app.todayOffset = 0;
            app.estimate = LiveEstimate{};
            if (app.selectedPath == app.todayPath) clearLog(app);
            return;
        }

        app.todayStamp = getFileStamp(app.todayPath);
        if (!app.todayStamp.exists)
        {
            app.todayRows.clear();
            app.todayOffset = 0;
        }
        else
        {
            // The file only grows. Start again if it became smaller.
            if (app.todayStamp.size < app.todayOffset)
            {
                app.todayRows.clear();
                app.todayOffset = 0;
            }

            if (app.todayStamp.size > app.todayOffset)
            {
                std::uintmax_t newOffset = app.todayOffset;
                const std::vector<SingleInstantBatteryState> newRows =
                    readLogRowsFrom(app.todayPath.c_str(), app.todayOffset, newOffset);
                app.todayOffset = newOffset;
                app.todayRows.insert(app.todayRows.end(), newRows.begin(), newRows.end());
            }
        }

        app.estimate = computeLiveEstimate(app.todayRows);

        if (app.selectedPath == app.todayPath)
        {
            app.selectedStamp = app.todayStamp;
            if (app.todayStamp.exists)
            {
                app.plots = getXY(app.todayRows);
                app.segments = buildSegments(app.plots);
            }
            else
            {
                clearLog(app);
            }
        }
    }

    void selectLog(AppState& app, const std::string& path)
    {
        app.selectedPath = path;
        app.selectedLabel = labelForPath(app, path);
        app.fitXAxis = true;

        if (path == app.todayPath)
        {
            refreshTodayData(app);
            return;
        }

        app.selectedStamp = getFileStamp(path);
        if (app.selectedStamp.exists) loadLog(app, path);
        else clearLog(app);
    }

    /* Updates todayPath and todayKey. Returns true when the date changed. */
    bool updateTodayPath(AppState& app)
    {
        const std::string todayName = getTodayLogName();
        const std::string path =
            app.logDirectory.empty() || todayName.empty()
                ? ""
                : app.logDirectory + "/" + todayName;

        if (path == app.todayPath) return false;

        app.todayPath = path;
        parseLogName(todayName, app.todayKey);
        return true;
    }

    void initLogState(AppState& app)
    {
        app.logDirectory = getLogDirectory();
        app.todayPath.clear();
        updateTodayPath(app);
        refreshLogs(app);

        app.lastLogCheck = SDL_GetTicks();
        selectLog(app, app.todayPath);
    }

    /* Reload today's log when the logger adds new rows. Move to the new
       date file when the day changes. */
    void refreshTodayLog(AppState& app)
    {
        const Uint64 nowTicks = SDL_GetTicks();
        if (nowTicks - app.lastLogCheck < 1000) return;
        app.lastLogCheck = nowTicks;

        const bool wasToday = app.selectedPath == app.todayPath;
        if (updateTodayPath(app))
        {
            // The old today file is now a past log. Show the new day as Today.
            app.todayStamp = FileStamp{};
            app.todayRows.clear();
            app.todayOffset = 0;
            if (wasToday) selectLog(app, app.todayPath);
            else refreshTodayData(app);
            refreshLogs(app);
            return;
        }

        if (app.todayPath.empty()) return;

        if (getFileStamp(app.todayPath) != app.todayStamp)
            refreshTodayData(app);
    }

    /* Day selector at the top right of the battery panel. */
    void daySelectorSection(AppState& app)
    {
        ImGui::SetCursorPos(ImVec2(BATTERY_PANEL_WIDTH - DAY_COMBO_OFFSET, INFO_START_Y));
        ImGui::SetNextItemWidth(DAY_COMBO_WIDTH);
        if (ImGui::BeginCombo("##log_select", app.selectedLabel.c_str()))
        {
            if (ImGui::IsWindowAppearing()) refreshLogs(app);

            if (ImGui::Selectable("Today", app.selectedPath == app.todayPath))
                selectLog(app, app.todayPath);

            for (const LogFile& log : app.recentLogs)
            {
                const bool selected = app.selectedPath == log.path;
                if (ImGui::Selectable(log.label.c_str(), selected))
                    selectLog(app, log.path);
            }

            ImGui::Separator();

            if (ImGui::Selectable("More records"))
            {
                app.showAllLogs = true;
                refreshLogs(app);
            }

            ImGui::EndCombo();
        }
    }

    /* Stats button at the left of the day selector. */
    void statsButtonSection(AppState& app)
    {
        ImGui::SetCursorPos(ImVec2(BATTERY_PANEL_WIDTH - STATS_BUTTON_OFFSET, INFO_START_Y));
        if (ImGui::Button("Stats", ImVec2(STATS_BUTTON_WIDTH, 0.0f)) && !app.statsPending)
        {
            refreshLogs(app);

            std::vector<std::string> paths;
            paths.reserve(app.allLogs.size());
            for (const LogFile& log : app.allLogs) paths.push_back(log.path);

            // Reading all logs can take a while, so compute in the background.
            app.pendingStats = std::async(std::launch::async, computeStats, paths);
            app.statsPending = true;
            app.showStats = true;
        }
    }

    /* Submit this after the plot so the window stays on top of it. */
    void statsSection(AppState& app, int cpuUsage)
    {
        // Pick up the background result when it is ready.
        if (app.statsPending && app.pendingStats.valid() &&
            app.pendingStats.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        {
            app.stats = app.pendingStats.get();
            app.statsPending = false;
        }

        if (!app.showStats) return;

        ImGui::SetNextWindowSize(ImVec2(300, 330), ImGuiCond_FirstUseEver);
        if (ImGui::Begin("Stats", &app.showStats))
        {
            if (app.statsPending)
            {
                ImGui::TextUnformatted("Computing stats...");
            }
            else
            {
                ImGui::Text("Logs recorded: %zu", app.stats.logCount);
                ImGui::Text("Log entries: %zu", app.stats.recordCount);

                if (app.stats.hasBatteryLife)
                {
                    ImGui::Text(
                        "Average discharge rate: %.1f%% per hour",
                        app.stats.averageDischargeRatePerHour
                    );
                    ImGui::Text(
                        "Average battery life: %s",
                        formatDuration(app.stats.averageBatteryLifeSeconds).c_str()
                    );
                }
                else
                {
                    ImGui::TextUnformatted("Average discharge rate: N/A");
                    ImGui::TextUnformatted("Average battery life: N/A");
                }

                if (app.stats.hasCpuUsage)
                    ImGui::Text(
                        "Average CPU usage: %.1f%%",
                        app.stats.averageCpuUsagePercent
                    );
                else
                    ImGui::TextUnformatted("Average CPU usage: N/A");

                if (cpuUsage >= 0)
                    ImGui::Text("Current CPU usage: %d%%", cpuUsage);
                else
                    ImGui::TextUnformatted("Current CPU usage: N/A");

                if (app.stats.hasWifiStatus)
                    ImGui::Text(
                        "Wi-Fi usage: %s",
                        formatDuration(app.stats.wifiOnSeconds).c_str()
                    );
                else
                    ImGui::TextUnformatted("Wi-Fi usage: N/A");

                if (app.stats.hasBluetoothStatus)
                    ImGui::Text(
                        "Bluetooth usage: %s",
                        formatDuration(app.stats.bluetoothOnSeconds).c_str()
                    );
                else
                    ImGui::TextUnformatted("Bluetooth usage: N/A");

                ImGui::Text(
                    "Time on battery: %s",
                    formatDuration(app.stats.onBatterySeconds).c_str()
                );
                ImGui::Text(
                    "Time plugged: %s",
                    formatDuration(app.stats.pluggedSeconds).c_str()
                );

                if (app.stats.hasStartTime)
                    ImGui::Text(
                        "Recording started: %s",
                        formatDateEpoch(app.stats.startTime).c_str()
                    );
                else
                    ImGui::TextUnformatted("Recording started: N/A");
            }
        }
        ImGui::End();
    }

    void plotPanelSection(AppState& app, const ImGuiIO& io, float plotTop)
    {
        // Remove the default padding for the next window
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));

        beginPanel
        (
            "Plot",
            ImVec2(0, plotTop),
            ImVec2(io.DisplaySize.x, io.DisplaySize.y - plotTop - PLOT_PANEL_MARGIN)
        );
        // The next line is needed whenever we use PushStyleVar
        ImGui::PopStyleVar();
        plotSection_(app.plots, app.segments, app.fitXAxis);
        ImGui::End();
    }

    /* Submit this after the plot so the list stays on top of it. */
    void moreRecordsSection(AppState& app)
    {
        ImGui::SetNextWindowSize(ImVec2(280, 340), ImGuiCond_FirstUseEver);
        if (ImGui::Begin("More records", &app.showAllLogs))
        {
            if (app.allLogs.empty())
            {
                ImGui::TextUnformatted("No log files found.");
            }
            else
            {
                for (const LogFile& log : app.allLogs)
                {
                    const bool selected = app.selectedPath == log.path;
                    if (ImGui::Selectable(log.label.c_str(), selected))
                    {
                        selectLog(app, log.path);
                        app.showAllLogs = false;
                    }
                }
            }
        }
        ImGui::End();
    }

    bool initWindow(SDL_Window*& window, SDL_Renderer*& renderer)
    {
        if (!SDL_Init(SDL_INIT_VIDEO))
        {
            fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
            return false;
        }

        window = SDL_CreateWindow("SDL3 + ImGui", WINDOW_WIDTH, WINDOW_HEIGHT, 0);
        renderer = window ? SDL_CreateRenderer(window, nullptr) : nullptr;
        if (!renderer)
        {
            fprintf(stderr, "Window/renderer creation failed: %s\n", SDL_GetError());
            SDL_Quit();
            return false;
        }
        return true;
    }

    void shutdownWindow(SDL_Window* window, SDL_Renderer* renderer)
    {
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
    }

    void initImGui(SDL_Window* window, SDL_Renderer* renderer)
    {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImPlot::CreateContext();
        ImGui::StyleColorsDark();
        ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
        ImGui_ImplSDLRenderer3_Init(renderer);
    }

    void shutdownImGui()
    {
        ImGui_ImplSDLRenderer3_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        ImPlot::DestroyContext();
        ImGui::DestroyContext();
    }

    FILE* openFrameLog()
    {
        FILE* logFile = fopen("temp_logs/log.txt", "a");
        if (!logFile) fprintf(stderr, "Warning: could not open log.txt, logging disabled\n");
        return logFile;
    }

    void runApp(AppState& app, SDL_Renderer* renderer, FILE* logFile)
    {
        const ImGuiIO& io = ImGui::GetIO();
        int frameCount = 0;

        BatteryInfo battery = readBattery();
        // CPU usage is measured between two reads, so the first value is
        // unknown (-1) until the next read.
        CpuUsageTracker cpuTracker;
        int cpuUsage = cpuTracker.sample();
        int ramUsage = readRamUsage();
        int wifiState = readWifiStatus();
        int bluetoothState = readBluetoothStatus();
        Uint64 lastBatteryRead = SDL_GetTicks();

        while (pumpEvents())
        {
            const Uint64 frameStart = SDL_GetTicks();

            beginImGuiFrame();

            if (frameStart - lastBatteryRead >= BATTERY_READ_INTERVAL_MS)
            {
                battery = readBattery();
                cpuUsage = cpuTracker.sample();
                ramUsage = readRamUsage();
                wifiState = readWifiStatus();
                bluetoothState = readBluetoothStatus();
                lastBatteryRead = frameStart;
            }
            refreshTodayLog(app);

            // Recompute the panel and plot sizes from the current text size.
            const BatteryTexts texts = buildBatteryTexts(
                battery, app.estimate, cpuUsage, ramUsage, wifiState, bluetoothState);
            const BatteryLayout layout = computeBatteryLayout(texts.leftWidth, texts.rightWidth);
            beginPanel
            (
                "Battery",
                BATTERY_PANEL_POS,
                ImVec2(BATTERY_PANEL_WIDTH, layout.panelHeight)
            );
            batterySection(battery, texts, layout);
            statsButtonSection(app);
            daySelectorSection(app);
            ImGui::End();

            plotPanelSection(app, io, BATTERY_PANEL_POS.y + layout.panelHeight);

            if (app.showAllLogs) moreRecordsSection(app);
            statsSection(app, cpuUsage);

            renderFrame(renderer);
            logBattery(logFile, ++frameCount, battery);

            // Cap the frame rate so the app does not drain the battery.
            const Uint64 frameElapsed = SDL_GetTicks() - frameStart;
            if (frameElapsed < FRAME_TIME_MS)
                SDL_Delay(static_cast<Uint32>(FRAME_TIME_MS - frameElapsed));
        }
    }

} // namespace

int main()
{
    SDL_Window*   window   = nullptr;
    SDL_Renderer* renderer = nullptr;
    if (!initWindow(window, renderer)) return 1;

    AppState app;
    initLogState(app);
    initImGui(window, renderer);

    FILE* logFile = openFrameLog();

    // Path is relative to the working directory (see data.h)
    const PairData data = read_pairs("temp_logs/data.txt");

    runApp(app, renderer, logFile);

    if (logFile) fclose(logFile);

    shutdownImGui();
    shutdownWindow(window, renderer);
    return 0;
}