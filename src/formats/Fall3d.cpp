#include "formats/Fall3d.h"

#include <algorithm>

namespace Mdk::Formats
{
    std::vector<byte> Fall3d::Haze(const Bni& bni, const std::string& name)
    {
        constexpr uint RowGroups = HazeWidth / HazeGroup;
        const auto groups = [](uint count, uint room)
        {
            if (count > room)
            {
                throw InvalidDataException("haze record longer than its row");
            }

            return static_cast<int>(count) * HazeGroup;
        };

        std::vector<byte> pixels(HazeWidth * HazeRows);
        BinReader r(*bni.Bytes(), bni.Entries().At(name).Offset + static_cast<int>(sizeof(uint)));
        for (auto row = 0; row < HazeRows; row++)
        {
            auto left = groups(r.U32(), RowGroups);
            auto leftBytes = r.Buffer(left);
            std::copy(leftBytes.begin(), leftBytes.end(), pixels.begin() + row * HazeWidth);
            auto middle = groups(r.U32(), RowGroups - left / HazeGroup);
            auto right = groups(r.U32(), RowGroups - (left + middle) / HazeGroup);
            auto rightBytes = r.Buffer(right);
            std::copy(rightBytes.begin(), rightBytes.end(), pixels.begin() + row * HazeWidth + left + middle);
        }

        return pixels;
    }

    std::vector<byte> Fall3d::HazeCover(std::span<const byte> haze, std::span<const float> white)
    {
        constexpr auto Channels = 4;
        constexpr auto Full = 255.f;
        constexpr auto Cells = HazeWidth / CellWidth;
        std::vector<float> sums(Cells * (HazeRows / CellRows));
        for (auto i = 0; i < HazeWidth * HazeRows; i++)
        {
            sums[i / HazeWidth / CellRows * Cells + i % HazeWidth / CellWidth] += haze[i] < white.size() ? white[haze[i]] : 0.f;
        }

        std::vector<byte> rgba(sums.size() * Channels);
        for (size_t i = 0; i < rgba.size(); i++)
        {
            rgba[i] = static_cast<byte>(MathF::Round(sums[i / Channels] * Full / (CellWidth * CellRows)));
        }

        return rgba;
    }

    std::vector<std::string> Fall3d::Pickups(const Bni& bni, const std::string& name)
    {
        std::vector<std::string> names;
        if (!bni.Has(name))
        {
            return names;
        }

        auto& entry = bni.Entries().At(name);
        auto& bytes = *bni.Bytes();
        for (auto offset = entry.Offset; offset + PickupNameLength <= entry.Offset + entry.Size && bytes[offset] != 0; offset += PickupNameLength)
        {
            names.push_back(Bin::Ascii(bytes, offset, PickupNameLength));
        }

        return names;
    }
}
