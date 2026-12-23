#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "core/Numerics.h"
#include "engine/render/DebugPanel.h"
#include "engine/render/Renderer.h"
#include "game/objects/ObjectView.h"

namespace Mdk::Game::Objects
{
    class MdkObject;
}

namespace Mdk::Game::DevTools
{
    // An enemy as `debug 3` marks it: its label, and lines from its middle to where it looks and goes.
    struct EnemyTag
    {
        Engine::Render::DebugTag Label;
        Vector3 Middle;
        Vector3 Look;
        std::optional<Vector3> Goal;
    };

    // The nearest enemies before the camera.
    //     812 tri   3 draws
    //   XG_1006    health   40/  50    123 u
    //   chase      speed  12.0   GRUNRUN 12
    class EnemyTags
    {
    public:
        // More labels, or farther ones, could not be read.
        static constexpr size_t MaxTags = 8;
        static constexpr float Reach = 1000.f;

        struct Sight
        {
            Vector3 Eye;
            Vector3 Forward;
            // Whom the chasing ones follow.
            Vector3 Target;
        };

        using CostOf = std::function<Objects::ObjectView::Cost(const Objects::MdkObject&)>;

        static std::vector<EnemyTag> Of(std::span<const std::shared_ptr<Objects::MdkObject>> objects, const Sight& sight, const CostOf& cost);

        // Their lines over the scene, through walls: looks blue, goals red.
        static void DrawLines(Engine::Render::Renderer& renderer, const std::vector<EnemyTag>& tags);

    private:
        static constexpr float LookLength = 20.f;

        static EnemyTag TagOf(const Objects::MdkObject& enemy, const Sight& sight, const CostOf& cost);
        static std::optional<Vector3> GoalOf(const Objects::MdkObject& enemy, Vector3 target);
    };
}
