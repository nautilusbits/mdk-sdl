#include "game/kurt/KurtModel.h"

#include <algorithm>
#include <format>
#include <stdexcept>

#include "core/Console.h"
#include "game/Angles.h"
#include "game/level/MaterialResolver.h"
#include "game/mods/ModModels.h"
#include "game/mods/ModSkin.h"

namespace Mdk::Game::Kurt
{
    using Engine::Render::Material;
    using Engine::Render::Pass;
    using Engine::Render::Renderer;
    using Engine::Render::Vertex;

    std::shared_ptr<KurtModel> KurtModel::Load(Renderer& renderer, Level::MaterialResolver& resolver,
        const std::vector<std::shared_ptr<Mods::ModFiles>>& mods, int level, Mods::BlockCache* blocks)
    {
        auto skin = Mods::ModModels::Animated(mods, level, FileName, blocks);
        if (skin == nullptr)
        {
            return nullptr;
        }

        // The GPU's memory or limits: the sprite stays. What was made goes with the level (the
        // resolver may share it).
        try
        {
            return std::shared_ptr<KurtModel>(new KurtModel(renderer, resolver, std::move(skin)));
        }
        catch (const std::runtime_error& e)
        {
            Console::Error().WriteLine(std::format("Mod model {}: {}", FileName, e.what()));
            return nullptr;
        }
    }

    KurtModel::KurtModel(Renderer& renderer, Level::MaterialResolver& resolver, std::shared_ptr<Mods::ModSkin> skin)
        : _renderer(renderer), _skin(std::move(skin)), _shadow(renderer)
    {
        for (const auto& b : _skin->Batches)
        {
            const auto& s = _skin->Surfaces[b.Surface];
            const auto material = s.Image ? resolver.Image(*s.Image, Pass::DoubleSided).Material : resolver.Flat(s.Colour, Pass::DoubleSided).Material;
            _batches.push_back(Batch{static_cast<int>(_vertices.size()), static_cast<int>(b.Corners.size()), material});
            for (const auto corner : b.Corners)
            {
                _vertices.emplace_back(Vector3::Zero(), _skin->Uvs[corner]);
            }
        }

        // The images are on the GPU now.
        for (auto& s : _skin->Surfaces)
        {
            if (s.Image)
            {
                s.Image->Release();
            }
        }

        _mesh = _renderer.CreateDynamicMesh(static_cast<int>(_vertices.size()));
    }

    std::string KurtModel::ClipOf(const std::string& animation) const
    {
        return animation == Turning && !_skin->Has(Turning) ? Standing : animation;
    }

    bool KurtModel::Has(const std::string& animation) const { return _skin->Has(ClipOf(animation)); }

    bool KurtModel::Draw(const Kurt& kurt, const std::string& animation, int frame, const Stance& stance,
        Collision::ArenaSpace& space, float time, const std::optional<Matrix4x4>& ride)
    {
        const auto& [feet, yaw, down] = stance;
        const auto clip = ClipOf(animation);
        if (!_skin->Has(clip))
        {
            _clip.clear();
            return false;
        }

        // A new animation fades in over the last pose.
        if (clip != _clip)
        {
            _shift = Runs(clip) && Runs(_clip) ? _stride - kurt.AnimationFrame * Cadence : 0.f;
            _fading = !_clip.empty();
            _fade = FadeOf(_clip, clip);
            _clip = clip;
            _since = time;
            _skin->Keep();
        }

        // Smooth between the sprite's frames.
        const auto part = kurt.AnimationFrame - MathF::Floor(kurt.AnimationFrame);
        _stride = StrideAt(kurt.AnimationFrame, _shift, RunFrames);
        Mods::ModSkin::Mix mix{.Clip = clip, .Frame = Runs(clip) ? _stride : static_cast<float>(frame) + part, .Other = clip + FastSuffix};
        mix.OtherShare = _skin->Has(mix.Other) ? FastShare(kurt.ForwardSpeed) : 0.f;
        mix.KeptShare = _fading ? FadeShare(time - _since, _fade) : 0.f;
        _fading = mix.KeptShare > 0.f;

        const auto share = EaseShare(time);
        _aim += (AimOf(clip, down) - _aim) * Eased(share, AimEase);
        mix.Turns = Aiming(_aim);

        const auto& posed = _skin->Pose(mix);
        if (ride)
        {
            _slope = Vector2();
        }
        else
        {
            Stand(kurt, feet, yaw, space, share);
        }

        auto at = _vertices.begin();
        for (const auto& b : _skin->Batches)
        {
            for (const auto corner : b.Corners)
            {
                (at++)->Position = Slanted(posed[corner], _slope);
            }
        }

        _world = ride ? *ride : OnFloor(kurt, feet, yaw, space, share);
        _renderer.UpdateMesh(_mesh, _vertices);
        _body.clear();
        for (const auto& b : _batches)
        {
            if (Folded(std::span(_vertices).subspan(b.First, b.Count)))
            {
                continue;
            }

            _renderer.Draw(_mesh, b.First, b.Count, b.Material, 0, _world);
            for (const auto& v : std::span(_vertices).subspan(b.First, b.Count))
            {
                _body.push_back(Vector3::Transform(v.Position, _world));
            }
        }

        // On a board he has none: it flies along as fast as the board.
        if (!ride)
        {
            // Under his hips: lying, they are far from where he stood.
            const auto hips = _skin->At(Hips);
            const auto middle = hips ? Vector3::Transform(*hips, _world) : feet;
            Shade(kurt, Vector3(middle.X, middle.Y, feet.Z), space);
        }

        return true;
    }

    float KurtModel::AimOf(std::string_view clip, float down)
    {
        const auto aims = std::ranges::find(Aimed, clip) != Aimed.end();
        return aims ? Math::Clamp(down, -MaxAim, MaxAim) : 0.f;
    }

    std::vector<Mods::ModSkin::Turn> KurtModel::Aiming(float down)
    {
        static constexpr std::array Trunk{"CHEST", "NECK", "HEAD", "UPERARM-L", "WRIST-L", "HAND-L", "UPERARM-R", "WRIST-R", "HAND-R", Muzzle};
        static constexpr std::array Arm{"UPERARM-R", "WRIST-R", "HAND-R", Muzzle};
        return {{Trunk, "CHEST", down * TrunkShare}, {Arm, "UPERARM-R", down * (1.f - TrunkShare)}};
    }

    float KurtModel::StrideAt(float frame, float shift, float count)
    {
        const auto at = frame * Cadence + shift;
        return at - MathF::Floor(at / count) * count;
    }

    void KurtModel::Shade(const Kurt& kurt, Vector3 feet, Collision::ArenaSpace& space)
    {
        const auto down = Vector3::UnitZ() * KurtShadow::FadeHeight;
        const auto crossing = [&](Vector3 point, float above)
        {
            const auto floor = space.FloorCrossing(point + Vector3::UnitZ() * above, point - down);
            return floor ? std::optional(floor->Point.Z) : std::nullopt;
        };

        // Objects aren't in the arena's faces: standing on one, his own height is the floor's.
        const auto middle = crossing(feet, MaxLift);
        if (kurt.OnFloor && (!middle || feet.Z - *middle > MaxLift))
        {
            _shadow.Draw(_body, feet, 0.f, [&](Vector3) { return std::optional(feet.Z); });
            return;
        }

        if (middle)
        {
            // Up a slope its far end is higher than his feet.
            _shadow.Draw(_body, feet, feet.Z - *middle, [&](Vector3 point) { return crossing(point, ShadowRise); });
        }
    }

    bool KurtModel::Folded(std::span<const Vertex> vertices)
    {
        constexpr float Point = 0.05f;
        return std::ranges::all_of(vertices, [&](const Vertex& v) { return (v.Position - vertices.front().Position).Length() < Point; });
    }

    Matrix4x4 KurtModel::OnFloor(const Kurt& kurt, Vector3 feet, float yaw, Collision::ArenaSpace& space, float share)
    {
        auto world = Matrix4x4::CreateRotationZ(DegreesToRadians(yaw));
        if (Lies(kurt.Current))
        {
            const auto reach = Vector3::UnitZ() * MaxLift;
            const auto floor = space.FloorCrossing(feet + reach, feet - reach);
            const auto normal = floor ? std::optional(floor->Normal()) : std::nullopt;
            _leaning = Leaning(_leaning, normal, Eased(share, LeanEase));
            world = world * Tilt(_leaning);
        }
        else
        {
            _leaning = Vector3::UnitZ();
        }

        world = world * Matrix4x4::CreateTranslation(feet);
        const auto lift = kurt.OnFloor ? LiftOf(space, feet, world) : 0.f;
        _lift += (lift - _lift) * share;
        return world * Matrix4x4::CreateTranslation(0.f, 0.f, _lift);
    }

    float KurtModel::EaseShare(float time)
    {
        constexpr float Pause = 0.25f;
        const auto passed = time - _eased;
        _eased = time;
        return passed < 0.f || passed > Pause ? 1.f : 1.f - MathF::Exp(-passed / FloorEase);
    }

    void KurtModel::Stand(const Kurt& kurt, Vector3 feet, float yaw, Collision::ArenaSpace& space, float share)
    {
        Vector2 slope;
        if (kurt.OnFloor && !Lies(kurt.Current))
        {
            const auto reach = Vector3::UnitZ() * MaxLift;
            const auto floor = space.FloorCrossing(feet + reach, feet - reach);
            slope = floor ? SlopeOf(floor->Normal(), yaw) : slope;
        }

        _slope += (slope - _slope) * share;
    }

    Vector2 KurtModel::SlopeOf(Vector3 normal, float yaw)
    {
        // A floor's back face counts as its front; its rise a unit along x and y is -n.xy / n.z.
        const auto up = normal.Z < 0.f ? normal * -1.f : normal;
        const auto rise = Vector2(-up.X, -up.Y) / MathF::Max(up.Z, LevelSine);
        const auto steep = rise.Length();
        const auto kept = steep > MaxSlope ? rise * (MaxSlope / steep) : rise;

        const auto [sin, cos] = MathF::SinCos(DegreesToRadians(yaw));
        return Vector2(kept.X * cos + kept.Y * sin, kept.Y * cos - kept.X * sin);
    }

    Vector3 KurtModel::Slanted(Vector3 point, Vector2 slope)
    {
        const auto share = Math::Clamp((HipHeight - point.Z) / (HipHeight - KneeHeight), 0.f, 1.f);
        point.Z += (point.X * slope.X + point.Y * slope.Y) * share;
        return point;
    }

    float KurtModel::FadeOf(std::string_view from, std::string_view to)
    {
        const auto closes = from.starts_with(ChutePrefix) && !to.starts_with(ChutePrefix);
        const auto jumps = std::ranges::find(Jumps, to) != Jumps.end();
        return closes || jumps ? QuickFade : FadeTime;
    }

    bool KurtModel::Lies(Kurt::State state)
    {
        switch (state)
        {
            case Kurt::State::Slip:
            case Kurt::State::Slide:
            case Kurt::State::SlideFast:
            case Kurt::State::SlideBrake:
            case Kurt::State::Knocked:
            case Kurt::State::Dead:
            case Kurt::State::GetUp:
            case Kurt::State::HardLand:
                return true;
            default:
                return false;
        }
    }

    Vector3 KurtModel::Leaning(Vector3 last, std::optional<Vector3> floor, float share)
    {
        if (!floor)
        {
            return last;
        }

        // A floor's back face counts as its front.
        const auto up = floor->Z < 0.f ? *floor * -1.f : *floor;
        const auto between = Vector3::Lerp(last, up, share);
        return between.Length() < LevelSine ? up : Vector3::Normalize(between);
    }

    Matrix4x4 KurtModel::Tilt(Vector3 normal)
    {
        // A floor's back face counts as its front.
        const auto up = normal.Z < 0.f ? normal * -1.f : normal;
        const auto axis = Vector3::Cross(Vector3::UnitZ(), up);
        const auto sine = axis.Length();
        if (sine < LevelSine)
        {
            return Matrix4x4::Identity();
        }

        return Matrix4x4::CreateFromAxisAngle(axis / sine, MathF::Atan2(sine, up.Z));
    }

    float KurtModel::LiftOf(Collision::ArenaSpace& space, Vector3 feet, const Matrix4x4& world) const
    {
        const auto reach = Vector3::UnitZ() * MaxLift;
        Vector3 floor;
        auto lift = space.Floor(feet + reach, feet - reach, floor) ? Math::Clamp(floor.Z - feet.Z, 0.f, MaxLift) : 0.f;
        for (const auto* joint : Balls)
        {
            const auto local = _skin->At(joint);
            if (!local)
            {
                continue;
            }

            const auto ball = Vector3::Transform(Slanted(*local, _slope), world);
            if (space.Floor(ball + reach, ball - reach, floor))
            {
                lift = MathF::Max(lift, Lift(ball.Z, floor.Z));
            }
        }

        return lift;
    }

    std::optional<KurtModel::Flash> KurtModel::FlashOf(const Kurt& kurt, int frame) const
    {
        const auto muzzle = _skin->At(Muzzle);
        if (!muzzle)
        {
            return std::nullopt;
        }

        const auto at = Vector3::Transform(*muzzle, _world);
        const auto along = Vector3::TransformNormal(Vector3::UnitX(), Matrix4x4::CreateRotationY(DegreesToRadians(_aim)) * _world);
        if (kurt.Muzzle)
        {
            return Flash{kurt.Muzzle->Frame, at, along};
        }

        // The sprite has the flash painted in: every other frame, K_SHOT's even ones, K_RUNFIR's odd.
        const auto even = frame % 2 == 0;
        const auto shows = (kurt.Current == Kurt::State::Shot && even) || (kurt.Current == Kurt::State::RunFire && !even);
        return shows ? std::optional<Flash>(Flash{frame / 2, at, along}) : std::nullopt;
    }
}
