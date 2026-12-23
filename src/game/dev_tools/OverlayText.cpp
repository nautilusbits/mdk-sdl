#include "game/dev_tools/OverlayText.h"

#include <array>
#include <format>

#include "core/DotNet.h"
#include "core/WorkingSet.h"

namespace Mdk::Game::DevTools
{
    namespace
    {
        // C++ has no enum names: the profiler's sections, by value, in lower case.
        constexpr std::array<const char*, Engine::Diagnostics::SectionCount> SectionNames{"scene", "render", "physics", "scripts", "audio"};
    }

    MemorySample MemorySample::Now()
    {
        // No GC in C++: no heap, no collections.
        return {0, Mdk::WorkingSet(), {}};
    }

    std::vector<std::string> OverlayText::Lines(const OverlaySample& sample)
    {
        const auto& profiler = *sample.Profiler;
        std::vector<std::string> sectionTexts;
        for (auto s = 0; s < Engine::Diagnostics::SectionCount; s++)
        {
            sectionTexts.push_back(std::format("{} {}", SectionNames[s], Format(profiler.Milliseconds(static_cast<Engine::Diagnostics::Section>(s)), "0.0")));
        }

        auto sections = Str::Join("  ", sectionTexts);
        const auto& memory = sample.Memory;

        std::vector<std::string> lines{
            std::format("FPS {} ({} ms)", Format(profiler.FramesPerSecond(), "0"), Format(profiler.FrameMilliseconds(), "0.0")),
            std::format("{} ms", sections),
            std::format("draw calls {}, triangles {}, GPU wait {} ms", sample.Render.DrawCalls, sample.Render.Triangles, Format(sample.Render.GpuWait, "0.0")),
            std::format("working set {} MB", Format(memory.WorkingSet / Megabyte, "0.0")),
        };
        lines.insert(lines.end(), sample.System.begin(), sample.System.end());
        lines.insert(lines.end(), sample.Screen.begin(), sample.Screen.end());
        return lines;
    }

    std::string OverlayText::Stats(const Engine::Diagnostics::FrameSummary& frames, const Engine::Render::RenderStats& render,
        const MemorySample& memory)
    {
        return std::format("{}, {} triangles, working set {} MB", Fps(frames, render.DrawCalls), render.Triangles,
            Format(memory.WorkingSet / Megabyte, "0.0"));
    }

    std::string OverlayText::Fps(const Engine::Diagnostics::FrameSummary& frames, int drawCalls)
    {
        return std::format("{} FPS  {} ms  max {}  {} draws", Format(frames.FramesPerSecond, "0"), Format(frames.Average, "0.0"),
            Format(frames.Longest, "0.0"), drawCalls);
    }

    std::vector<std::string> OverlayText::Level(const Placement& kurt, int objects, const std::string& state)
    {
        auto feet = kurt.Feet;
        return {
            std::format("Kurt {} {} {} yaw {} {}", Format(feet.X, "0.00"), Format(feet.Y, "0.00"), Format(feet.Z, "0.00"), Format(kurt.Yaw, "0"), state),
            std::format("level {} arena {}, objects {}", kurt.Level, kurt.Arena, objects),
        };
    }

    std::string OverlayText::Format(double value, const std::string& format)
    {
        // "0", "0.0", "0.00": as many decimals as zeros after the point, rounded half away from zero.
        auto point = Str::IndexOf(format, '.');
        auto decimals = point < 0 ? 0 : static_cast<int>(format.size()) - point - 1;
        auto scale = std::pow(10.0, decimals);
        return std::format("{:.{}f}", Math::RoundAwayFromZero(value * scale) / scale, decimals);
    }
}
