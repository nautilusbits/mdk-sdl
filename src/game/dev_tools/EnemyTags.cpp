#include "game/dev_tools/EnemyTags.h"

#include <algorithm>
#include <format>
#include <string>

#include "game/Angles.h"
#include "game/objects/MdkObject.h"
#include "game/scripts/GameStats.h"

namespace Mdk::Game::DevTools
{
    using Engine::Render::DebugFormat;
    using Engine::Render::DebugTone;
    using Engine::Render::Material;
    using Engine::Render::Pass;
    using Engine::Render::Vertex;
    using Objects::MdkObject;

    namespace
    {
        constexpr Vector4 LookColour{0.2f, 0.9f, 1.f, 1.f};
        constexpr Vector4 GoalColour{1.f, 0.3f, 0.2f, 1.f};

        // The movement commands (ObjectMotion::UpdateCommand).
        enum MoveCommand : int
        {
            Still = 0,
            Formation = 1,
            Chase = 6,
            Alarm = 15,
            Chain = 30,
            Near = 43,
            Projectile = 61,
            Attached = 74,
            GoTo = 78,
            Forward = 88,
            Advance = 197,
            Jump = 229,
        };

        std::string DoingOf(int command)
        {
            switch (command)
            {
                case Still: return "still";
                case Formation: return "formation";
                case Chase: return "chase";
                case Alarm: return "alarm";
                case Chain: return "chain";
                case Near: return "near";
                case Projectile: return "projectile";
                case Attached: return "attached";
                case GoTo: return "go to";
                case Forward: return "forward";
                case Advance: return "advance";
                case Jump: return "jump";
                default: return std::format("move {}", command);
            }
        }
    }

    std::vector<EnemyTag> EnemyTags::Of(std::span<const std::shared_ptr<MdkObject>> objects, const Sight& sight, const CostOf& cost)
    {
        std::vector<std::pair<float, const MdkObject*>> near;
        for (const auto& o : objects)
        {
            const auto distance = o->DistanceTo(sight.Eye);
            const auto isAhead = Vector3::Dot(o->Position - sight.Eye, sight.Forward) > 0.f;
            if (o->Dead || !o->Visible || o->Health <= 0 || distance > Reach || !isAhead || !Scripts::GameStats::IsEnemy(o->TypeName))
            {
                continue;
            }

            near.emplace_back(distance, o.get());
        }

        std::sort(near.begin(), near.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        near.resize(std::min(near.size(), MaxTags));

        std::vector<EnemyTag> tags;
        for (const auto& [distance, enemy] : near)
        {
            tags.push_back(TagOf(*enemy, sight, cost));
        }

        return tags;
    }

    EnemyTag EnemyTags::TagOf(const MdkObject& enemy, const Sight& sight, const CostOf& cost)
    {
        // Its box as it stands: the top and the middle over its place.
        const auto box = enemy.Model != nullptr ? enemy.PoseBounds() : Formats::Box{};
        const auto up = [&enemy](float z) { return Vector3(0.f, 0.f, z * enemy.Scale + enemy.Lift()); };
        const auto middle = enemy.Position + up((box.Min.Z + box.Max.Z) / 2.f);
        const auto yaw = DegreesToRadians(enemy.Yaw);

        const auto drawn = cost(enemy);
        const auto name = std::format("{}_{}", enemy.TypeName, enemy.InstanceId);
        const auto animation = enemy.Animation != nullptr ? std::format("{} {}", enemy.Animation->Name, enemy.AnimationFrame) : "-";

        EnemyTag tag;
        tag.Label.At = enemy.Position + up(box.Max.Z);
        tag.Label.Lines = {
            {std::format("{} tri {} draws", DebugFormat::Number(drawn.Triangles, 5), DebugFormat::Number(drawn.DrawCalls, 3)), DebugTone::Dim},
            {std::format("{} health {}/{} {} u", DebugFormat::Text(name, 12), DebugFormat::Number(enemy.Health, 4),
                 DebugFormat::Number(std::max(enemy.MaxHealth, enemy.Health), 4), DebugFormat::Number(enemy.DistanceTo(sight.Eye), 5)),
                DebugTone::Mark},
            {std::format("{} speed {}  {}", DebugFormat::Text(DoingOf(enemy.MoveCommand), 12), DebugFormat::Number(enemy.Speed, 5, 1), animation)},
        };
        tag.Middle = middle;
        tag.Look = middle + Vector3(MathF::Cos(yaw), MathF::Sin(yaw), 0.f) * LookLength;
        tag.Goal = GoalOf(enemy, sight.Target);
        return tag;
    }

    std::optional<Vector3> EnemyTags::GoalOf(const MdkObject& enemy, Vector3 target)
    {
        switch (enemy.MoveCommand)
        {
            case Chase:
                return target;
            case Near:
            case GoTo:
            case Advance:
            case Jump:
                return enemy.MoveDestination;
            case Formation:
            case Attached:
                return enemy.Leader != nullptr ? std::optional(enemy.Leader->Position) : std::nullopt;
            default:
                return std::nullopt;
        }
    }

    void EnemyTags::DrawLines(Engine::Render::Renderer& renderer, const std::vector<EnemyTag>& tags)
    {
        const auto line = [&renderer](Vector3 from, Vector3 to, Vector4 colour)
        {
            constexpr int Ends = 2;
            auto mesh = 0;
            auto first = 0;
            auto vertices = renderer.Stream(Ends, mesh, first);
            if (vertices.empty())
            {
                return;
            }

            vertices[0] = Vertex(from, Vector2::Zero());
            vertices[1] = Vertex(to, Vector2::Zero());
            renderer.DrawLines(mesh, first, Ends, Material::Flat(colour, Pass::OnTop));
        };

        for (const auto& tag : tags)
        {
            line(tag.Middle, tag.Look, LookColour);
            if (tag.Goal.has_value())
            {
                line(tag.Middle, *tag.Goal, GoalColour);
            }
        }
    }
}
