#include "engine/diagnostics/FrameTimes.h"

#include <algorithm>

namespace Mdk::Engine::Diagnostics
{
    void FrameTimes::Add(float milliseconds)
    {
        _times[_next] = milliseconds;
        _next = (_next + 1) % Capacity;
        _count = std::min(_count + 1, Capacity);
    }

    FrameSummary FrameTimes::Summary() const
    {
        float total = 0;
        float longest = 0;
        int frames = 0;
        while (frames < _count)
        {
            // Backwards from the newest.
            const float time = _times[(_next - 1 - frames + Capacity) % Capacity];
            if (frames > 0 && total + time > Second)
            {
                break;
            }

            total += time;
            longest = std::max(longest, time);
            frames++;
        }

        if (total <= 0)
        {
            return {};
        }

        return {static_cast<float>(frames) * Second / total, total / static_cast<float>(frames), longest};
    }
}
