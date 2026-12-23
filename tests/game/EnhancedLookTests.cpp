#include <doctest.h>

#include "Asserts.h"
#include "core/DotNet.h"
#include "core/Numerics.h"
#include "engine/render/Renderer.h"
#include "game/flow/Settings.h"
#include "game/level/EnhancedLook.h"

using namespace Mdk;
using namespace Mdk::Engine::Render;
using namespace Mdk::Game::Flow;
using namespace Mdk::Game::Level;

// The enhanced look: the sun (level.gd _enhance).

namespace
{
    constexpr float Tolerance = 1e-3f;
}

TEST_CASE("EnhancedLookTests.SunShinesAsGodots")
{
    // Godot's light at (-55, 35, 0) degrees shines along (-0.329, -0.819, -0.470): Y up, -Z ahead.
    auto sun = EnhancedLook::SunDirection();

    CHECK_NEAR(-0.329f, sun.X, Tolerance);
    CHECK_NEAR(0.470f, sun.Y, Tolerance);
    CHECK_NEAR(-0.819f, sun.Z, Tolerance);
    CHECK_NEAR(1.f, sun.Length(), Tolerance);
}

TEST_CASE("EnhancedLookTests.StraightDownSunHasNoYaw")
{
    auto sun = EnhancedLook::Sun(-90.f, 35.f);

    CHECK_NEAR(-1.f, sun.Z, Tolerance);
}

TEST_CASE("EnhancedLookTests.LooksPickShading")
{
    CHECK(EnhancedLook::Surfaces(Graphics::Original) == Shading::Original);
    CHECK(EnhancedLook::Surfaces(Graphics::Enhanced) == Shading::Lit);
    CHECK(EnhancedLook::Sprites(Graphics::Enhanced) == Shading::Sprite);
    CHECK(EnhancedLook::Sky(Graphics::Enhanced) == Sampling::Linear);
    CHECK(EnhancedLook::Sky(Graphics::Original) == Sampling::Nearest);
}
