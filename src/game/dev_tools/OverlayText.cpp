#include "game/dev_tools/OverlayText.h"

#include <algorithm>
#include <array>
#include <format>
#include <string_view>

#include "core/WorkingSet.h"

namespace Mdk::Game::DevTools
{
    using Engine::Diagnostics::FrameSummary;
    using Engine::Diagnostics::ZoneTime;
    using Engine::Render::DebugFormat;
    using Engine::Render::DebugLine;
    using Engine::Render::DebugTone;
    using Engine::Render::RenderFigures;
    using Engine::Render::RenderStats;

    namespace
    {
        constexpr double Megabyte = 1024.0 * 1024.0;

        // The rows' first words end here.
        constexpr int TitleWidth = 10;

        // A zone's cell: its name, milliseconds, runs and the other threads' mark.
        constexpr int ZoneName = 20;
        constexpr int ZoneMs = 6;
        constexpr int ZoneCalls = 4;
        constexpr const char* ZoneGap = " ";
        constexpr int ZoneColumns = 3;
        constexpr int ZoneRows = 13;

        // Between a row's values.
        constexpr const char* RowGap = "  ";

        constexpr std::array<const char*, ZoneColumns> ZoneHeads{"GAME", "RENDER", "ENHANCED LOOK"};

        // The known zones' places; a space before a name: inside the one above. The last two
        // columns are the engine's, "Scene" the game's draws queued for it.
        constexpr const char* KnownZones[ZoneRows][ZoneColumns] = {
            {"Physics", "Render", "Render enhanced"},
            {"Scripts", " Draw sets", " Point shadow picks"},
            {" Objects", " Render queue", " Sun cascades"},
            {"  Object motion", " Render validate", " Point shadows"},
            {" Arena scripts", " Render uploads", " Cull prepare"},
            {"Audio", " Render submit", " Depth prepass"},
            {"Mix", "", " Scene draws"},
            {"Scene", "", " Post"},
            {" Arenas", "", ""},
            {" Models", "", ""},
            {" Effects", "", ""},
            {" Kurt", "", ""},
            {" HUD", "", ""},
        };

        std::string_view NameOf(std::string_view row)
        {
            auto start = row.find_first_not_of(' ');
            return start == std::string_view::npos ? std::string_view() : row.substr(start);
        }

        bool IsKnown(std::string_view name)
        {
            for (const auto& row : KnownZones)
            {
                if (std::any_of(std::begin(row), std::end(row), [name](const char* zone) { return NameOf(zone) == name; }))
                {
                    return true;
                }
            }

            return false;
        }

        std::string ZoneCell(std::string_view label, const ZoneTime* zone)
        {
            if (label.empty())
            {
                return DebugFormat::Text("", ZoneName + ZoneMs + ZoneCalls + 1);
            }

            return DebugFormat::Text(label, ZoneName) + DebugFormat::Number(zone != nullptr ? zone->Milliseconds : 0.0, ZoneMs, 2)
                + DebugFormat::Number(zone != nullptr ? zone->Calls : 0, ZoneCalls) + (zone != nullptr && zone->IsElsewhere ? "*" : " ");
        }

        // A fixed row for each known zone, at 0 while it doesn't run; the others under them.
        void AddZones(const std::vector<ZoneTime>& zones, std::vector<DebugLine>& lines)
        {
            std::string heads;
            for (const auto* head : ZoneHeads)
            {
                heads += DebugFormat::Text(head, ZoneName + ZoneMs - 2) + "ms" + DebugFormat::Text("", ZoneCalls - 1) + "x " + ZoneGap;
            }

            lines.push_back({heads, DebugTone::Dim});
            for (const auto& row : KnownZones)
            {
                std::string line;
                for (const auto* label : row)
                {
                    auto found = std::find_if(zones.begin(), zones.end(), [label](const ZoneTime& z) { return z.Name == NameOf(label); });
                    line += ZoneCell(label, found != zones.end() ? &*found : nullptr) + ZoneGap;
                }

                lines.push_back({line});
            }

            std::string line;
            auto cells = 0;
            for (const auto& zone : zones)
            {
                if (IsKnown(zone.Name))
                {
                    continue;
                }

                line += ZoneCell(zone.Name, &zone) + ZoneGap;
                if (++cells % ZoneColumns == 0)
                {
                    lines.push_back({line});
                    line.clear();
                }
            }

            if (!line.empty())
            {
                lines.push_back({line});
            }
        }

        // A line in the making: a title, then labels and values.
        class Row
        {
        public:
            explicit Row(std::string_view title) : _line(DebugFormat::Text(title, TitleWidth)) {}

            Row& Number(std::string_view label, double value, int width, int decimals = 0, std::string_view unit = "")
            {
                _line += std::format("{}{}{}{}", label, DebugFormat::Number(value, width, decimals), unit, RowGap);
                return *this;
            }

            Row& Text(std::string_view label, std::string_view value, int width)
            {
                _line += std::format("{}{}{}", label, DebugFormat::Text(value, width), RowGap);
                return *this;
            }

            // Draw calls and triangles: "scene  120/   7000".
            Row& Pair(std::string_view label, const RenderFigures::Group& group)
            {
                _line += std::format("{}{}/{}{}", label, DebugFormat::Number(group.DrawCalls, 5), DebugFormat::Number(group.Triangles, 7), RowGap);
                return *this;
            }

            const std::string& Done() const { return _line; }

        private:
            std::string _line;
        };

        const char* Name(Switch value) { return value == Switch::On ? "on" : "off"; }
    }

    MemorySample MemorySample::Now()
    {
        // No GC in C++: no heap, no collections.
        return {0, Mdk::WorkingSet(), {}};
    }

    std::vector<DebugLine> OverlayText::Lines(const OverlaySample& sample)
    {
        const auto& frames = sample.Frames;
        const auto& figures = sample.Figures;

        std::vector<DebugLine> lines;
        lines.push_back({sample.System.empty() ? "" : sample.System.front(), DebugTone::Dim});
        lines.push_back({Row("FPS")
                .Number("", frames.FramesPerSecond, 6)
                .Number("frame ", frames.Average, 6, 1, " ms avg")
                .Number("", frames.Longest, 6, 1, " ms max")
                .Done(), DebugTone::Mark});
        AddZones(sample.Zones, lines);
        lines.push_back({Row("Memory")
                .Number("working set ", static_cast<double>(sample.Memory.WorkingSet) / Megabyte, 6, 1, " MB")
                .Number("GPU textures ", figures.Textures, 5)
                .Number("", static_cast<double>(figures.TextureBytes) / Megabyte, 6, 1, " MB")
                .Number("meshes ", figures.Meshes, 5)
                .Number("", static_cast<double>(figures.MeshBytes) / Megabyte, 6, 1, " MB")
                .Done()});
        lines.push_back({Row("Render")
                .Number("draws ", sample.Render.DrawCalls, 6)
                .Number("triangles ", sample.Render.Triangles, 9)
                .Number("GPU wait ", sample.Render.GpuWait, 5, 1, " ms")
                .Number("uploads ", figures.Uploads, 7)
                .Done()});
        lines.push_back({Row("Draws/tri")
                .Pair("scene", figures.Scene)
                .Pair("shadows", figures.Shadows)
                .Pair("HUD", figures.Canvas)
                .Pair("post", figures.Post)
                .Done()});
        for (size_t i = 1; i < sample.System.size(); i++)
        {
            lines.push_back({Row("Display").Done() + sample.System[i]});
        }

        for (const auto& line : sample.Screen)
        {
            lines.push_back({line});
        }

        return lines;
    }

    std::string OverlayText::Stats(const FrameSummary& frames, const RenderStats& render, long long gpuBytes, const MemorySample& memory)
    {
        return std::format("{}  working set {:.1f} MB", Fps(frames, render, gpuBytes), static_cast<double>(memory.WorkingSet) / Megabyte);
    }

    std::string OverlayText::Fps(const FrameSummary& frames, const RenderStats& render, long long gpuBytes)
    {
        return std::format("{} FPS  {} ms  {} draws  {} triangles  {} MB GPU", DebugFormat::Number(frames.FramesPerSecond, 4),
            DebugFormat::Number(frames.Average, 5, 1), DebugFormat::Number(render.DrawCalls, 5), DebugFormat::Number(render.Triangles, 8),
            DebugFormat::Number(static_cast<double>(gpuBytes) / Megabyte, 6, 1));
    }

    std::vector<std::string> OverlayText::Level(const LevelSample& level)
    {
        constexpr int ArenaWidth = 12;
        const auto& kurt = level.Kurt;
        return {
            Row("Level")
                .Number("", kurt.Level, 3)
                .Text("arena ", kurt.Arena, ArenaWidth)
                .Text("2nd arena ", level.Second.empty() ? "-" : level.Second, ArenaWidth)
                .Number("objects ", level.Objects, 4)
                .Done(),
            Row("Enemies")
                .Number("alive ", level.Alive, 3)
                .Number("killed ", level.Kills, 3)
                .Number("of ", level.Enemies, 3)
                .Done(),
            Row("Kurt")
                .Number("", kurt.Feet.X, 8, 2)
                .Number("", kurt.Feet.Y, 8, 2)
                .Number("", kurt.Feet.Z, 8, 2)
                .Number("yaw ", kurt.Yaw, 4)
                .Text("", level.State, 11)
                .Number("health ", level.Health, 4)
                .Text("god ", Name(level.God), 3)
                .Text("noclip ", Name(level.Noclip), 3)
                .Done(),
        };
    }
}
