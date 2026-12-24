#include "game/level/DoorwayPlane.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>

#include "game/level/LevelData.h"

namespace Mdk::Game::Level
{
    using Engine::Render::Primitive;
    using Engine::Render::Vertex;

    namespace
    {
        // A connection record's direction (its angle field, an integer).
        enum class Direction { MinusX = 0, PlusX = 1, MinusY = 2, PlusY = 3, MinusZ = 6, PlusZ = 7 };

        float Along(Vector3 v, int axis) { return axis == 0 ? v.X : axis == 1 ? v.Y : v.Z; }

        std::optional<DoorwayPlane> PlaneOf(const Formats::Dti::Record& record)
        {
            const auto plane = [&record](int axis, float way) { return DoorwayPlane{axis, way, Along(record.Position, axis)}; };
            switch (static_cast<Direction>(std::bit_cast<int>(record.Angle)))
            {
                case Direction::MinusX: return plane(0, -1.0f);
                case Direction::PlusX: return plane(0, 1.0f);
                case Direction::MinusY: return plane(1, -1.0f);
                case Direction::PlusY: return plane(1, 1.0f);
                case Direction::MinusZ: return plane(2, -1.0f);
                case Direction::PlusZ: return plane(2, 1.0f);
                default: return std::nullopt;
            }
        }

        const Formats::Dti::ArenaEntry* EntryOf(const Formats::Dti& dti, const std::string& name)
        {
            const auto it = std::find_if(dti.Arenas.begin(), dti.Arenas.end(), [&name](const auto& entry) { return entry.Name == name; });
            return it == dti.Arenas.end() ? nullptr : &*it;
        }
    }

    std::optional<DoorwayPlane> DoorwayPlane::Between(const Formats::Dti& dti, const std::string& from, const std::string& to)
    {
        const auto* near = EntryOf(dti, from);
        const auto* far = EntryOf(dti, to);
        if (near == nullptr || far == nullptr || near == far)
        {
            return std::nullopt;
        }

        for (const auto& out : near->Records)
        {
            for (const auto& back : far->Records)
            {
                if (out.Type != LevelData::Connection || back.Type != LevelData::Connection || out.Id != back.Id)
                {
                    continue;
                }

                const auto plane = PlaneOf(out);
                const auto opposite = PlaneOf(back);
                const auto agree = plane.has_value() && opposite.has_value() && plane->Axis == opposite->Axis
                    && plane->Way == -opposite->Way && plane->At == opposite->At;
                return agree ? plane : std::nullopt;
            }
        }

        return std::nullopt;
    }

    std::string DoorwayPlane::ArenaBelow(const Formats::Dti& dti, const std::string& arena, Vector3 point)
    {
        const auto* entry = EntryOf(dti, arena);
        if (entry == nullptr)
        {
            return "";
        }

        for (const auto& record : entry->Records)
        {
            const auto isHatch = record.Type == LevelData::Connection && static_cast<Direction>(std::bit_cast<int>(record.Angle)) == Direction::MinusZ;
            const auto isOver = point.X >= record.Position.X && point.X <= record.BoxEnd.X && point.Y >= record.Position.Y
                && point.Y <= record.BoxEnd.Y && point.Z > record.Position.Z;
            if (!isHatch || !isOver)
            {
                continue;
            }

            for (const auto& other : dti.Arenas)
            {
                const auto leads = std::any_of(other.Records.begin(), other.Records.end(),
                    [&record](const auto& back) { return back.Type == LevelData::Connection && back.Id == record.Id; });
                if (&other != entry && leads)
                {
                    return other.Name;
                }
            }
        }

        return "";
    }

    float DoorwayPlane::Past(Vector3 point) const { return (Along(point, Axis) - At) * Way; }

    Vertex DoorwayPlane::Crossing(const Vertex& a, const Vertex& b) const
    {
        const auto from = Past(a.Position);
        const auto share = from / (from - Past(b.Position));
        auto vertex = a;
        vertex.Position = a.Position + (b.Position - a.Position) * share;
        vertex.Uv = a.Uv + (b.Uv - a.Uv) * share;
        return vertex;
    }

    DoorwayPlane::Halves DoorwayPlane::Split(std::span<const Vertex> vertices, Primitive primitive) const
    {
        const size_t corners = primitive == Primitive::Lines ? 2 : 3;
        Halves halves;
        for (size_t first = 0; first + corners <= vertices.size(); first += corners)
        {
            const auto shape = vertices.subspan(first, corners);

            // A broken mod's corner has no side: whole, so the batches keep their vertices.
            const auto isBroken = std::any_of(shape.begin(), shape.end(), [this](const Vertex& v) { return !std::isfinite(Past(v.Position)); });
            if (isBroken || std::all_of(shape.begin(), shape.end(), [this](const Vertex& v) { return Past(v.Position) <= Tolerance; }))
            {
                halves.Before.insert(halves.Before.end(), shape.begin(), shape.end());
                continue;
            }

            if (std::all_of(shape.begin(), shape.end(), [this](const Vertex& v) { return Past(v.Position) >= -Tolerance; }))
            {
                halves.Past.insert(halves.Past.end(), shape.begin(), shape.end());
                continue;
            }

            Clip(shape, -1.0f, halves.Before);
            Clip(shape, 1.0f, halves.Past);
        }

        return halves;
    }

    void DoorwayPlane::Clip(std::span<const Vertex> shape, float side, std::vector<Vertex>& kept) const
    {
        // A triangle leaves 3 or 4 corners, a line 2.
        constexpr size_t MostCorners = 4;
        std::array<Vertex, MostCorners> part;
        size_t count = 0;
        const auto isLine = shape.size() == 2;
        for (size_t i = 0; i < shape.size(); i++)
        {
            const auto& a = shape[i];
            const auto& b = shape[(i + 1) % shape.size()];
            if (Past(a.Position) * side >= 0.0f)
            {
                part[count++] = a;
            }

            // A line has one edge, a triangle's last one closes it.
            const auto isEdge = !isLine || i == 0;
            if (isEdge && Past(a.Position) * Past(b.Position) < 0.0f)
            {
                part[count++] = Crossing(a, b);
            }
        }

        if (isLine && count == 2)
        {
            kept.insert(kept.end(), {part[0], part[1]});
            return;
        }

        for (size_t i = 2; i < count; i++)
        {
            kept.insert(kept.end(), {part[0], part[i - 1], part[i]});
        }
    }
}
