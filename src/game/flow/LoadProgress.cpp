#include "game/flow/LoadProgress.h"

#include <algorithm>
#include <chrono>

namespace Mdk::Game::Flow
{
    LoadProgress::LoadProgress(Draw draw)
        : LoadProgress(std::move(draw), [start = std::chrono::steady_clock::now()]
            {
                return std::chrono::duration_cast<TimeSpan>(std::chrono::steady_clock::now() - start);
            })
    {
    }

    void LoadProgress::Report(float done)
    {
        _done = std::clamp(done, 0.f, 1.f);
        auto now = _clock();
        if (_drawn.has_value() && now - *_drawn < Every)
        {
            return;
        }

        _drawn = now;
        _draw(_done, _note);
    }

    void LoadProgress::Note(const std::string& note)
    {
        _note = note;
        Report(_done);
    }
}
