#include <utility>

#include <doctest.h>

#include "engine/render/Renderer.h"
#include "Asserts.h"

using namespace Mdk;
using namespace Mdk::Engine::Render;

// The stereo modes: their names and the eyes' aspect.
namespace
{
    constexpr float Tolerance = 1e-3f;
    constexpr float Aspect = 4.f / 3.f;
    // Enum.GetValues<Stereo>().Length.
    constexpr size_t StereoCount = static_cast<size_t>(Stereo::Vr) + 1;
}

TEST_CASE("StereoTests.FullWidthHalvesTheEyesAspect")
{
    // Full side by side (VR viewers, PC glasses, crossview): each eye sees its half as it is,
    // so its camera has the half's aspect; half side by side is stretched back by the TV.
    const std::pair<Stereo, float> cases[] = {
        {Stereo::Off, Aspect},
        {Stereo::Sbs, Aspect},
        {Stereo::Interlaced, Aspect},
        {Stereo::Tab, Aspect},
        {Stereo::SbsFull, Aspect / 2.f},
        {Stereo::CrossView, Aspect / 2.f},
        {Stereo::Vr, Aspect / 2.f},
    };
    for (const auto& [mode, expected] : cases)
    {
        CAPTURE(static_cast<int>(mode));
        CHECK_NEAR(expected, StereoModes::EyeAspect(mode, Aspect), Tolerance);
    }
}

TEST_CASE("StereoTests.FullSideBySideParses")
{
    Stereo stereo{};
    CHECK(StereoModes::TryParse("sbsfull", stereo));
    CHECK(Stereo::SbsFull == stereo);
    CHECK(StereoCount == StereoModes::Names.size());
}

TEST_CASE("StereoTests.TheVrViewerParses")
{
    Stereo stereo{};
    CHECK(StereoModes::TryParse("vr", stereo));
    CHECK(Stereo::Vr == stereo);
}

