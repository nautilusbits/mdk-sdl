#include <doctest.h>

#include "formats/Model.h"
#include "game/objects/FireParticles.h"

#include <cmath>
#include <limits>
#include <memory>
#include <vector>

using namespace Mdk;
using namespace Mdk::Game::Objects;

// The enhanced look's explosions and shots as particles.
namespace
{
    constexpr int Began = 100;
    // Past the longest smoke.
    constexpr int LongAfter = Began + 60;

    using List = std::vector<std::shared_ptr<MdkObject>>;

    Vector3 Still(MdkObject& obj) { return obj.Position; }

    std::shared_ptr<MdkObject> Explosion()
    {
        auto obj = std::make_shared<MdkObject>();
        obj->EffectFrames = 26;
        obj->Position = Vector3(10.f, 20.f, 30.f);
        return obj;
    }

    std::shared_ptr<MdkObject> Shot(const char* model)
    {
        auto obj = std::make_shared<MdkObject>();
        obj->Model = std::make_shared<Formats::Model>();
        obj->Model->Name = model;
        return obj;
    }
}

TEST_CASE("FireParticlesTests.AnExplosionBurnsAndItsSmokeOutlivesIt")
{
    FireParticles fire;
    const List objects{Explosion()};
    fire.Update(objects, Began, Began, Still);
    CHECK_FALSE(fire.Fire().empty());
    CHECK(fire.Smoke().empty());

    // The object is gone: no fire, still smoke.
    const List none;
    fire.Update(none, Began + 27, Began + 27.f, Still);
    CHECK(fire.Fire().empty());
    CHECK_FALSE(fire.Smoke().empty());

    fire.Update(none, LongAfter, LongAfter, Still);
    CHECK(fire.Smoke().empty());
}

TEST_CASE("FireParticlesTests.AnExplosionBurstsOnce")
{
    FireParticles fire;
    const List objects{Explosion()};
    fire.Update(objects, Began, Began, Still);
    const auto first = fire.Fire().size();
    fire.Update(objects, Began, Began, Still);
    CHECK(fire.Fire().size() == first);
}

TEST_CASE("FireParticlesTests.ALoadedGameHasNoFireOfLater")
{
    FireParticles fire;
    fire.Update(List{Explosion()}, Began, Began, Still);
    fire.Update(List{}, Began - 50, Began - 50.f, Still);
    CHECK(fire.Fire().empty());
    CHECK(fire.Smoke().empty());
}

TEST_CASE("FireParticlesTests.OnlyBoltsGlow")
{
    CHECK(FireParticles::ShotLight(*Shot("BOLT")).has_value());
    CHECK_FALSE(FireParticles::ShotLight(*Shot("MISSILE")).has_value());

    // Only the flat bolt is drawn by particles alone.
    CHECK(FireParticles::Replaces(*Shot("BOLT")));
    CHECK_FALSE(FireParticles::Replaces(*Shot("BIGBOLT")));
}

TEST_CASE("FireParticlesTests.AnExplosionGoesWithItsObject")
{
    FireParticles fire;
    const List objects{Explosion()};
    fire.Update(objects, Began, Began, Still);
    objects[0]->Position = Vector3(10.f, 20.f, -500.f);
    fire.Update(objects, Began + 1, Began + 1.f, Still);
    for (const auto& glow : fire.Fire())
    {
        CHECK(glow.Position.Z < -400.f);
    }
}

TEST_CASE("FireParticlesTests.AFireBurnsInItsBox")
{
    FireParticles fire;
    auto box = Shot("FIRE");
    box->Model->Bounds = {Vector3(-5.f, -5.f, -10.f), Vector3(5.f, 5.f, 10.f)};
    const List boxes{box, Shot("BONEFLC")};
    for (const auto now : {0.f, 7.3f, 1000.f})
    {
        fire.Update(List{}, static_cast<int>(now), now, Still);
        fire.AddFires(boxes, now);
        REQUIRE_FALSE(fire.Fire().empty());
        for (const auto& glow : fire.Fire())
        {
            CHECK(MathF::Abs(glow.Position.X) < 5.f);
            CHECK(MathF::Abs(glow.Position.Z) < 12.f);
        }
    }

    box->Dead = true;
    CHECK_FALSE(FireParticles::IsFire(*box));
}

TEST_CASE("FireParticlesTests.AChargesFireDiesDown")
{
    // What XC leaves behind counts its second in the script's first variable.
    const auto widest = [](float age)
    {
        auto box = Shot("FIRE");
        box->Model->Bounds = {Vector3(-2.f, -2.f, -2.f), Vector3(2.f, 2.f, 2.f)};
        box->Variables[0] = age;
        FireParticles fire;
        fire.Update(List{}, Began, Began, Still);
        fire.AddFires(List{box}, Began);

        float size = 0.f;
        for (const auto& glow : fire.Fire())
        {
            size = Math::Max(size, glow.Size);
        }

        return size;
    };

    CHECK(widest(0.95f) < widest(0.4f) * 0.4f);
    CHECK(widest(0.f) < widest(0.4f));
}

TEST_CASE("FireParticlesTests.AFireKeepsItsFlames")
{
    // The first of two goes out: the other's flames stay where they were.
    auto first = Shot("FIRE");
    auto second = Shot("FIRE");
    first->Model->Bounds = second->Model->Bounds = {Vector3(-2.f, -2.f, -2.f), Vector3(2.f, 2.f, 2.f)};
    first->InstanceId = 7;
    second->InstanceId = 8;

    const auto last = [](const List& boxes)
    {
        FireParticles fire;
        fire.Update(List{}, Began, Began, Still);
        fire.AddFires(boxes, Began);
        return fire.Flames().back().Position;
    };

    CHECK(last(List{first, second}) == last(List{second}));
}

TEST_CASE("FireParticlesTests.ALateFireStaysSmooth")
{
    // The shader's noise multiplies both numbers: large ones run out of digits and the flames turn to blocks.
    constexpr float Smooth = 100.f;
    auto box = Shot("FIRE");
    box->Model->Bounds = {Vector3(-2.f, -2.f, -2.f), Vector3(2.f, 2.f, 2.f)};
    box->InstanceId = 4000;

    FireParticles fire;
    fire.Update(List{}, 0, 0.f, Still);
    fire.AddFires(List{box}, 0.f);
    REQUIRE_FALSE(fire.Fire().empty());
    for (const auto& glow : fire.Fire())
    {
        CHECK(glow.Seed < Smooth);
        CHECK(glow.Spin < Smooth);
    }
}

TEST_CASE("FireParticlesTests.HotAirOutlastsTheFlash")
{
    // The air shakes over an explosion, then calms down; a fire's as long as it burns.
    FireParticles fire;
    const auto shaking = [&fire](int age)
    {
        auto explosion = Explosion();
        explosion->EffectTime = static_cast<float>(age);
        FireParticles alone;
        alone.Update(List{explosion}, Began + age, Began + static_cast<float>(age), Still);
        return alone.Haze().empty() ? 0.f : alone.Haze().front().Colour.W;
    };

    CHECK(shaking(8) > 0.f);
    CHECK(shaking(30) < shaking(8));
    CHECK(shaking(50) == 0.f);

    auto box = Shot("FIRE");
    box->Model->Bounds = {Vector3(-2.f, -2.f, -2.f), Vector3(2.f, 2.f, 2.f)};
    box->Variables[0] = 0.4f;
    fire.Update(List{}, Began, Began, Still);
    fire.AddFires(List{box}, Began);
    REQUIRE(fire.Haze().size() == 1);
    CHECK(fire.Haze().front().Flame > 0.f);
    CHECK(fire.Haze().front().Position.Z > box->Position.Z);
}

TEST_CASE("FireParticlesTests.ATrailCoolsToSmoke")
{
    auto puff = std::make_shared<Game::Scripts::Effects::Effect>();
    puff->Kind = Game::Scripts::Effects::Kind::Trail;
    puff->Life = Game::Scripts::Effects::TrailLife;
    const std::vector effects{puff};

    FireParticles fire;
    fire.Update(List{}, Began, Began, Still);
    fire.AddTrails(effects, 1.f);
    CHECK(fire.Fire().size() == 1);

    puff->Life = 1.f;
    fire.Update(List{}, Began, Began, Still);
    fire.AddTrails(effects, 1.f);
    CHECK(fire.Fire().empty());
    CHECK(fire.Smoke().size() == 1);

    // Behind a hit's spark, none.
    puff->Life = Game::Scripts::Effects::TrailLife;
    puff->Source = Game::Scripts::Effects::Source::Spark;
    fire.Update(List{}, Began, Began, Still);
    fire.AddTrails(effects, 1.f);
    CHECK(fire.Fire().empty());
    CHECK(fire.Smoke().empty());
}

TEST_CASE("FireParticlesTests.NoTonguesSeenFromAbove")
{
    auto box = Shot("FIRE");
    box->Model->Bounds = {Vector3(-5.f, -5.f, -10.f), Vector3(5.f, 5.f, 10.f)};
    const List boxes{box};

    FireParticles fire;
    fire.SeenAlong(-Vector3::UnitZ());
    fire.Update(List{}, Began, Began, Still);
    fire.AddFires(boxes, Began);
    CHECK_FALSE(fire.Flames().empty());
    for (const auto& glow : fire.Fire())
    {
        CHECK((glow.Flame == 0.f || glow.Colour.X == 0.f));
    }
}

TEST_CASE("FireParticlesTests.ABrokenSaveDrawsNothingBroken")
{
    constexpr auto Nan = std::numeric_limits<float>::quiet_NaN();
    auto timeless = Explosion();
    timeless->EffectTime = Nan;
    auto sizeless = Explosion();
    sizeless->Scale = Nan;
    auto nowhere = Explosion();
    nowhere->Position.X = Nan;
    auto flat = Shot("FIRE");
    flat->Model->Bounds = {Vector3(0.f, 0.f, -5.f), Vector3(0.f, 0.f, 5.f)};

    FireParticles fire;
    fire.Update(List{timeless, sizeless, nowhere}, Began, Began, Still);
    fire.AddFires(List{flat}, Began);
    for (const auto glows : {fire.Fire(), fire.Flames(), fire.Smoke()})
    {
        for (const auto& glow : glows)
        {
            CHECK(std::isfinite(glow.Position.LengthSquared() + glow.Size + glow.Colour.X + glow.Colour.W + glow.Flame));
        }
    }

    fire.Update(List{}, LongAfter, LongAfter, Still);
    CHECK(fire.Smoke().empty());
}

TEST_CASE("FireParticlesTests.FiresAreCapped")
{
    auto box = Shot("FIRE");
    box->Model->Bounds = {Vector3(-5.f, -5.f, -10.f), Vector3(5.f, 5.f, 10.f)};

    FireParticles fire;
    fire.Update(List{}, Began, Began, Still);
    fire.AddFires(List(100000, box), Began);
    CHECK(fire.Fire().size() < 5000);
}
