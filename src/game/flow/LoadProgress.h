#pragma once

#include <functional>
#include <optional>
#include <string>

#include "core/TimeSpan.h"

namespace Mdk::Game::Flow
{
    // How far a level's loading is (0 to 1), for the loading screen's bar: redrawn at most
    // every Every, as each redraw waits for the display.
    class LoadProgress
    {
    public:
        static constexpr TimeSpan Every = std::chrono::milliseconds(100);

        // draw: how far, and what takes long ("": nothing).
        using Draw = std::function<void(float, const std::string&)>;

        LoadProgress(Draw draw, std::function<TimeSpan()> clock)
            : _draw(std::move(draw)), _clock(std::move(clock)) {}

        // Timed by the wall clock.
        explicit LoadProgress(Draw draw);

        void Report(float done);

        // Says what takes long, until told otherwise.
        void Note(const std::string& note);

    private:
        Draw _draw;
        std::function<TimeSpan()> _clock;
        std::optional<TimeSpan> _drawn;
        float _done = 0.f;
        std::string _note;
    };
}
