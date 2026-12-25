#include "game/level/ReliefMap.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace Mdk::Game::Level
{
    namespace
    {
        constexpr int Channels = 4;
        constexpr float ByteMax = 255.f;
        // Rec. 709's luminance.
        constexpr float RedShare = 0.2126f;
        constexpr float GreenShare = 0.7152f;
        constexpr float BlueShare = 0.0722f;
        // A normal's -1..1 is stored as 1..255 around 128.
        constexpr float Middle = 128.f;
        constexpr float Spread = 127.f;
        // How far a lamp flattens what is around it, in the game's own texels, and the share of lamp
        // texels in that reach that is enough: one in three.
        constexpr int LampReach = 2;
        constexpr float LampSpread = 3.f;

        int Wrap(int i, int size) { return ((i % size) + size) % size; }

        // The next index around a tile: a division per texel would cost more than the rest.
        int Next(int i, int size) { return i + 1 == size ? 0 : i + 1; }

        // The mean of each texel's 2 radius + 1 neighbours along its row, then down its column: running
        // sums, so a wide blur costs no more than a narrow one; the columns' all in step, a row at a time.
        void Even(std::vector<float>& heights, int width, int height, int radius)
        {
            const auto share = 1.f / static_cast<float>(2 * radius + 1);
            std::vector<float> across(heights.size());
            for (int y = 0; y < height; y++)
            {
                const auto* from = &heights[static_cast<size_t>(y) * width];
                auto* to = &across[static_cast<size_t>(y) * width];
                auto sum = 0.f;
                for (int i = -radius; i <= radius; i++)
                {
                    sum += from[Wrap(i, width)];
                }

                auto next = Wrap(radius + 1, width);
                auto last = Wrap(-radius, width);
                for (int x = 0; x < width; x++)
                {
                    to[x] = sum * share;
                    sum += from[next] - from[last];
                    next = Next(next, width);
                    last = Next(last, width);
                }
            }

            const auto row = [&](int y) { return &across[static_cast<size_t>(Wrap(y, height)) * width]; };
            std::vector<float> sums(static_cast<size_t>(width));
            for (int i = -radius; i <= radius; i++)
            {
                const auto* from = row(i);
                for (int x = 0; x < width; x++)
                {
                    sums[x] += from[x];
                }
            }

            for (int y = 0; y < height; y++)
            {
                auto* to = &heights[static_cast<size_t>(y) * width];
                const auto* next = row(y + radius + 1);
                const auto* last = row(y - radius);
                for (int x = 0; x < width; x++)
                {
                    to[x] = sums[x] * share;
                    sums[x] += next[x] - last[x];
                }
            }
        }

        // How far a value is between two others, 0-1.
        float Between(float value, const float (&range)[2])
        {
            return std::clamp((value - range[0]) / (range[1] - range[0]), 0.f, 1.f);
        }

        // How much of a lamp a texel is, 0-1: yellow and blue ones, not a pale wall or orange rock.
        float LampOf(const byte* texel, float luminance)
        {
            const auto most = std::max({texel[0], texel[1], texel[2]});
            if (most == 0)
            {
                return 0.f;
            }

            const auto least = std::min({texel[0], texel[1], texel[2]});
            const auto saturation = static_cast<float>(most - least) / static_cast<float>(most);
            return Between(saturation, ReliefMap::LampStrong) * Between(luminance, ReliefMap::LampBright);
        }

        // The colour textures are sRGB, their relief layer too: a value goes in encoded.
        std::array<byte, 256> EncodedBytes()
        {
            std::array<byte, 256> bytes{};
            for (size_t i = 0; i < bytes.size(); i++)
            {
                const auto linear = static_cast<float>(i) / ByteMax;
                const auto encoded = linear <= 0.0031308f ? linear * 12.92f : 1.055f * std::pow(linear, 1.f / 2.4f) - 0.055f;
                bytes[i] = static_cast<byte>(std::lround(encoded * ByteMax));
            }

            return bytes;
        }
    }

    std::vector<byte> ReliefMap::Of(std::span<const byte> rgba, int width, int height, int scale)
    {
        static const auto encoded = EncodedBytes();

        const auto count = static_cast<size_t>(width) * height;
        std::vector<float> heights(count);
        std::vector<float> lamps;
        for (size_t i = 0; i < count; i++)
        {
            const auto* texel = &rgba[i * Channels];
            heights[i] = (texel[0] * RedShare + texel[1] * GreenShare + texel[2] * BlueShare) / ByteMax;
            const auto lamp = LampOf(texel, heights[i]);
            if (lamp <= 0.f)
            {
                continue;
            }

            // Most textures have none: no memory and no blur for them.
            lamps.resize(count);
            lamps[i] = lamp;
        }

        // Twice: a box's corners show as steps.
        const auto radius = static_cast<int>(std::lround(EvenOut * static_cast<float>(scale)));
        for (int pass = 0; pass < 2; pass++)
        {
            Even(heights, width, height, radius);
        }

        // Over a lamp's pale heart and its rim too.
        if (!lamps.empty())
        {
            Even(lamps, width, height, LampReach * scale);
        }

        // Across two texels: half the difference is the slope.
        const auto depth = Depth * static_cast<float>(scale) * 0.5f;
        std::vector<byte> relief(count * Channels);
        for (int y = 0; y < height; y++)
        {
            const auto row = static_cast<size_t>(y) * width;
            const auto above = static_cast<size_t>(Wrap(y - 1, height)) * width;
            const auto below = static_cast<size_t>(Wrap(y + 1, height)) * width;
            for (int x = 0, before = width - 1; x < width; before = x++)
            {
                const auto steep = lamps.empty() ? depth : depth * (1.f - std::min(lamps[row + x] * LampSpread, 1.f));
                const auto right = (heights[row + before] - heights[row + Next(x, width)]) * steep;
                const auto down = (heights[above + x] - heights[below + x]) * steep;
                const auto share = Spread / std::sqrt(right * right + down * down + 1.f);
                const auto stored = [share](float part) { return encoded[static_cast<size_t>(Middle + part * share + 0.5f)]; };

                auto* texel = &relief[(row + x) * Channels];
                texel[0] = stored(right);
                texel[1] = stored(down);
                texel[2] = stored(1.f);
                texel[3] = Roughness;
            }
        }

        return relief;
    }
}
