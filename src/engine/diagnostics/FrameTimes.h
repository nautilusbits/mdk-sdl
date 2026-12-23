#pragma once

#include <array>

namespace Mdk::Engine::Diagnostics
{
    // The frames of about the last second: how many a second, the mean and the longest time.
    struct FrameSummary
    {
        float FramesPerSecond = 0;
        float Average = 0;
        float Longest = 0;
    };

    // The newest frames' times in a ring: adding one allocates nothing.
    class FrameTimes
    {
    public:
        void Add(float milliseconds);

        // The newest frames that fit in a second (at least one).
        FrameSummary Summary() const;

    private:
        static constexpr float Second = 1000.0f;
        // Holds a whole second up to this many frames a second.
        static constexpr int Capacity = 2048;

        std::array<float, Capacity> _times{};
        int _next = 0;
        int _count = 0;
    };
}
