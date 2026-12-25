#include "engine/render/Bc7.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>

namespace Mdk::Engine::Render::Bc7 {

namespace {

constexpr int texels_in_block = block_side * block_side;
constexpr int channels = 4;

/// The format's interpolation weights, of 64.
constexpr std::array<int, 16> weights4 = {0,  4,  9,  13, 17, 21, 26, 30,
                                          34, 38, 43, 47, 51, 55, 60, 64};
constexpr std::array<int, 4> weights2 = {0, 21, 43, 64};

using Colour = std::array<float, channels>;

/// The block's texels as floats, channel by channel (the compiler's vectors).
struct Texels {
    float value[channels][texels_in_block];
};

struct Line {
    Colour from{};
    Colour to{};
};

/// A block's bits, the lowest first.
class BitWriter {
public:
    void put(std::uint32_t value, int count) {
        for (int i = 0; i < count; ++i, ++at_) {
            bytes_[at_ >> 3] |= static_cast<std::uint8_t>(((value >> i) & 1u) << (at_ & 7));
        }
    }
    const std::uint8_t* bytes() const { return bytes_; }

private:
    std::uint8_t bytes_[block_bytes] = {};
    int at_ = 0;
};

int interpolate(int from, int to, int weight) {
    return (from * (64 - weight) + to * weight + 32) >> 6;
}

/// The line the first `count` channels' values lie closest to, cut at its
/// outermost texels.
Line fit(const Texels& t, int count) {
    Colour mean{};
    for (int c = 0; c < count; ++c) {
        for (int i = 0; i < texels_in_block; ++i) {
            mean[c] += t.value[c][i];
        }
        mean[c] /= texels_in_block;
    }

    float covariance[channels][channels] = {};
    for (int a = 0; a < count; ++a) {
        for (int b = a; b < count; ++b) {
            float sum = 0.0f;
            for (int i = 0; i < texels_in_block; ++i) {
                sum += (t.value[a][i] - mean[a]) * (t.value[b][i] - mean[b]);
            }
            covariance[a][b] = covariance[b][a] = sum;
        }
    }

    // The main axis, by power iteration from the widest channel's row.
    int widest = 0;
    for (int c = 1; c < count; ++c) {
        widest = covariance[c][c] > covariance[widest][widest] ? c : widest;
    }
    Colour axis{};
    for (int c = 0; c < count; ++c) {
        axis[c] = covariance[widest][c];
    }
    for (int round = 0; round < 6; ++round) {
        Colour next{};
        float largest = 0.0f;
        for (int a = 0; a < count; ++a) {
            for (int b = 0; b < count; ++b) {
                next[a] += covariance[a][b] * axis[b];
            }
            largest = std::max(largest, std::abs(next[a]));
        }
        if (largest <= 0.0f) {
            return Line{mean, mean};
        }
        for (int c = 0; c < count; ++c) {
            axis[c] = next[c] / largest;
        }
    }

    float length = 0.0f;
    for (int c = 0; c < count; ++c) {
        length += axis[c] * axis[c];
    }
    float least = std::numeric_limits<float>::max();
    float most = std::numeric_limits<float>::lowest();
    for (int i = 0; i < texels_in_block; ++i) {
        float along = 0.0f;
        for (int c = 0; c < count; ++c) {
            along += (t.value[c][i] - mean[c]) * axis[c];
        }
        least = std::min(least, along);
        most = std::max(most, along);
    }

    Line line;
    for (int c = 0; c < count; ++c) {
        line.from[c] = std::clamp(mean[c] + axis[c] * least / length, 0.0f, 255.0f);
        line.to[c] = std::clamp(mean[c] + axis[c] * most / length, 0.0f, 255.0f);
    }
    return line;
}

/// The line that fits the texels best where their steps are already chosen
/// (least squares); false when they are all one step.
bool refit(const Texels& t, int first, int count, const std::uint8_t* steps,
           const int* weights, Line& line) {
    float aa = 0.0f;
    float ab = 0.0f;
    float bb = 0.0f;
    Colour a_sum{};
    Colour b_sum{};
    for (int i = 0; i < texels_in_block; ++i) {
        const float b = static_cast<float>(weights[steps[i]]) / 64.0f;
        const float a = 1.0f - b;
        aa += a * a;
        ab += a * b;
        bb += b * b;
        for (int c = 0; c < count; ++c) {
            a_sum[c] += a * t.value[first + c][i];
            b_sum[c] += b * t.value[first + c][i];
        }
    }

    const float determinant = aa * bb - ab * ab;
    if (std::abs(determinant) < 1e-4f) {
        return false;
    }
    for (int c = 0; c < count; ++c) {
        line.from[c] = std::clamp((a_sum[c] * bb - b_sum[c] * ab) / determinant, 0.0f, 255.0f);
        line.to[c] = std::clamp((b_sum[c] * aa - a_sum[c] * ab) / determinant, 0.0f, 255.0f);
    }
    return true;
}

/// Each texel's nearest palette entry in channels `first` to `last`; returns
/// the squared error. Entry by entry over all texels, so it runs as vectors.
template <std::size_t Steps>
int choose(const Texels& t, const float (&palette)[Steps][channels], int first,
           int last, std::uint8_t* steps) {
    float best[texels_in_block];
    std::int32_t nearest[texels_in_block] = {};
    std::fill_n(best, texels_in_block, std::numeric_limits<float>::max());
    for (std::size_t s = 0; s < Steps; ++s) {
        float error[texels_in_block] = {};
        for (int c = first; c < last; ++c) {
            const float entry = palette[s][c];
            for (int i = 0; i < texels_in_block; ++i) {
                const float d = entry - t.value[c][i];
                error[i] += d * d;
            }
        }
        const auto step = static_cast<std::int32_t>(s);
        for (int i = 0; i < texels_in_block; ++i) {
            nearest[i] = error[i] < best[i] ? step : nearest[i];
            best[i] = error[i] < best[i] ? error[i] : best[i];
        }
    }

    float total = 0.0f;
    for (int i = 0; i < texels_in_block; ++i) {
        total += best[i];
        steps[i] = static_cast<std::uint8_t>(nearest[i]);
    }
    return static_cast<int>(total);
}

// ---- Mode 6 -------------------------------------------------------------------

struct Mode6 {
    int error = std::numeric_limits<int>::max();
    /// 7 bits a channel and one shared last bit, for each end.
    int ends[2][channels] = {};
    int last_bit[2] = {};
    std::uint8_t steps[texels_in_block] = {};
};

/// A colour as 7 bits a channel and the last bit that suits all four best.
void quantise(const Colour& colour, int (&bits)[channels], int& last_bit) {
    float best = std::numeric_limits<float>::max();
    for (int p = 0; p < 2; ++p) {
        int tried[channels];
        float error = 0.0f;
        for (int c = 0; c < channels; ++c) {
            tried[c] = std::clamp(
                static_cast<int>(std::lround((colour[c] - static_cast<float>(p)) / 2.0f)), 0, 127);
            const float d = static_cast<float>(tried[c] * 2 + p) - colour[c];
            error += d * d;
        }
        if (error < best) {
            best = error;
            last_bit = p;
            std::copy_n(tried, channels, bits);
        }
    }
}

Mode6 try_mode6(const Texels& t, const Line& line) {
    Mode6 result;
    quantise(line.from, result.ends[0], result.last_bit[0]);
    quantise(line.to, result.ends[1], result.last_bit[1]);

    float palette[weights4.size()][channels];
    for (std::size_t s = 0; s < weights4.size(); ++s) {
        for (int c = 0; c < channels; ++c) {
            palette[s][c] = static_cast<float>(
                interpolate(result.ends[0][c] * 2 + result.last_bit[0],
                            result.ends[1][c] * 2 + result.last_bit[1], weights4[s]));
        }
    }
    result.error = choose(t, palette, 0, channels, result.steps);
    return result;
}

void write(Mode6 m, std::uint8_t* block) {
    // The first texel's highest bit is not stored: its step is a low one.
    if (m.steps[0] >= 8) {
        std::swap(m.ends[0], m.ends[1]);
        std::swap(m.last_bit[0], m.last_bit[1]);
        for (std::uint8_t& step : m.steps) {
            step = static_cast<std::uint8_t>(15 - step);
        }
    }

    BitWriter bits;
    bits.put(1u << 6, 7);
    for (int c = 0; c < channels; ++c) {
        bits.put(static_cast<std::uint32_t>(m.ends[0][c]), 7);
        bits.put(static_cast<std::uint32_t>(m.ends[1][c]), 7);
    }
    bits.put(static_cast<std::uint32_t>(m.last_bit[0]), 1);
    bits.put(static_cast<std::uint32_t>(m.last_bit[1]), 1);
    for (int i = 0; i < texels_in_block; ++i) {
        bits.put(m.steps[i], i == 0 ? 3 : 4);
    }
    std::memcpy(block, bits.bytes(), block_bytes);
}

// ---- Mode 5 -------------------------------------------------------------------

struct Mode5 {
    int error = std::numeric_limits<int>::max();
    /// The channel with steps of its own (0-2), stored in alpha's place.
    int lone = 0;
    int ends[2][channels] = {};
    std::uint8_t steps[texels_in_block] = {};
    std::uint8_t lone_steps[texels_in_block] = {};
};

/// Channels 0-2 of `line` (7 bits) and 3 (8 bits), as the block holds them.
Mode5 try_mode5(const Texels& swapped, int lone, const Line& line) {
    Mode5 result;
    result.lone = lone;
    float palette[weights2.size()][channels];
    int wide[2][channels];
    for (int end = 0; end < 2; ++end) {
        const Colour& colour = end == 0 ? line.from : line.to;
        for (int c = 0; c < channels; ++c) {
            const bool whole = c == channels - 1;
            result.ends[end][c] = static_cast<int>(
                std::lround(whole ? colour[c] : colour[c] * 127.0f / 255.0f));
            wide[end][c] = whole ? result.ends[end][c]
                                 : result.ends[end][c] << 1 | result.ends[end][c] >> 6;
        }
    }
    for (std::size_t s = 0; s < weights2.size(); ++s) {
        for (int c = 0; c < channels; ++c) {
            palette[s][c] =
                static_cast<float>(interpolate(wide[0][c], wide[1][c], weights2[s]));
        }
    }
    result.error = choose(swapped, palette, 0, 3, result.steps) +
                   choose(swapped, palette, 3, 4, result.lone_steps);
    return result;
}

/// The best of mode 5 with channel `lone` on its own.
Mode5 mode5(const Texels& t, int lone) {
    Texels turned = t;
    std::swap(turned.value[lone], turned.value[3]);

    Line line = fit(turned, 3);
    const auto [least, most] =
        std::minmax_element(turned.value[3], turned.value[3] + texels_in_block);
    line.from[3] = *least;
    line.to[3] = *most;
    Mode5 best = try_mode5(turned, lone, line);

    Line own;
    refit(turned, 0, 3, best.steps, weights2.data(), line);
    if (refit(turned, 3, 1, best.lone_steps, weights2.data(), own)) {
        line.from[3] = own.from[0];
        line.to[3] = own.to[0];
    }
    const Mode5 again = try_mode5(turned, lone, line);
    return again.error < best.error ? again : best;
}

void write(Mode5 m, std::uint8_t* block) {
    // As mode 6's: the first texel's steps are low ones.
    if (m.steps[0] >= 2) {
        std::swap_ranges(m.ends[0], m.ends[0] + 3, m.ends[1]);
        for (std::uint8_t& step : m.steps) {
            step = static_cast<std::uint8_t>(3 - step);
        }
    }
    if (m.lone_steps[0] >= 2) {
        std::swap(m.ends[0][3], m.ends[1][3]);
        for (std::uint8_t& step : m.lone_steps) {
            step = static_cast<std::uint8_t>(3 - step);
        }
    }

    BitWriter bits;
    bits.put(1u << 5, 6);
    bits.put(static_cast<std::uint32_t>(m.lone + 1), 2);
    for (int c = 0; c < channels; ++c) {
        const int size = c == channels - 1 ? 8 : 7;
        bits.put(static_cast<std::uint32_t>(m.ends[0][c]), size);
        bits.put(static_cast<std::uint32_t>(m.ends[1][c]), size);
    }
    for (int i = 0; i < texels_in_block; ++i) {
        bits.put(m.steps[i], i == 0 ? 1 : 2);
    }
    for (int i = 0; i < texels_in_block; ++i) {
        bits.put(m.lone_steps[i], i == 0 ? 1 : 2);
    }
    std::memcpy(block, bits.bytes(), block_bytes);
}

}  // namespace

void encode_block(const std::uint8_t* texels, std::uint8_t* block) {
    // Good enough to stop at: about one step a channel.
    constexpr int close = texels_in_block * channels;

    Texels t;
    for (int c = 0; c < channels; ++c) {
        for (int i = 0; i < texels_in_block; ++i) {
            t.value[c][i] = texels[i * channels + c];
        }
    }

    Line line = fit(t, channels);
    Mode6 best = try_mode6(t, line);
    if (best.error > 0 &&
        refit(t, 0, channels, best.steps, weights4.data(), line)) {
        const Mode6 again = try_mode6(t, line);
        best = again.error < best.error ? again : best;
    }
    if (best.error <= close) {
        write(best, block);
        return;
    }

    const Mode5 red = mode5(t, 0);
    const Mode5 green = mode5(t, 1);
    const Mode5& other = red.error < green.error ? red : green;
    if (other.error < best.error) {
        write(other, block);
    } else {
        write(best, block);
    }
}

std::vector<std::uint8_t> encode(const std::uint8_t* rgba, int width, int height) {
    const int across = width / block_side;
    const int down = height / block_side;
    std::vector<std::uint8_t> blocks(static_cast<std::size_t>(across) * down * block_bytes);
    std::uint8_t texels[texels_in_block * channels];
    for (int by = 0; by < down; ++by) {
        for (int bx = 0; bx < across; ++bx) {
            for (int y = 0; y < block_side; ++y) {
                std::memcpy(texels + y * block_side * channels,
                            rgba + ((static_cast<std::size_t>(by) * block_side + y) * width +
                                    static_cast<std::size_t>(bx) * block_side) * channels,
                            block_side * channels);
            }
            encode_block(texels, &blocks[(static_cast<std::size_t>(by) * across + bx) * block_bytes]);
        }
    }
    return blocks;
}

}  // namespace Mdk::Engine::Render::Bc7
