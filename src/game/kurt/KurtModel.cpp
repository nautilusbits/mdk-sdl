#include "game/kurt/KurtModel.h"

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
        const std::vector<std::shared_ptr<Mods::ModFiles>>& mods, int level)
    {
        auto skin = Mods::ModModels::Animated(mods, level, FileName);
        return skin != nullptr ? std::shared_ptr<KurtModel>(new KurtModel(renderer, resolver, std::move(skin))) : nullptr;
    }

    KurtModel::KurtModel(Renderer& renderer, Level::MaterialResolver& resolver, std::shared_ptr<Mods::ModSkin> skin)
        : _renderer(renderer), _skin(std::move(skin))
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

        _mesh = _renderer.CreateDynamicMesh(static_cast<int>(_vertices.size()));
    }

    bool KurtModel::Draw(const Kurt& kurt, const std::string& animation, int frame, Vector3 feet, float yaw,
        Collision::ArenaSpace& space)
    {
        const std::string clip = animation == Turning && !_skin->Has(Turning) ? Standing : animation;
        if (!_skin->Has(clip))
        {
            _clip.clear();
            return false;
        }

        // A new animation fades in over the last pose.
        if (clip != _clip)
        {
            _fading = !_clip.empty();
            _clip = clip;
            _skin->Keep();
        }

        // Smooth between the sprite's frames.
        const auto part = kurt.AnimationFrame - MathF::Floor(kurt.AnimationFrame);
        Mods::ModSkin::Mix mix{.Clip = clip, .Frame = static_cast<float>(frame) + part, .Other = clip + FastSuffix};
        mix.OtherShare = _skin->Has(mix.Other) ? FastShare(kurt.ForwardSpeed) : 0.f;
        mix.KeptShare = _fading ? FadeShare(kurt.StateTime) : 0.f;
        _fading = mix.KeptShare > 0.f;

        const auto& posed = _skin->Pose(mix);
        auto at = _vertices.begin();
        for (const auto& b : _skin->Batches)
        {
            for (const auto corner : b.Corners)
            {
                (at++)->Position = posed[corner];
            }
        }

        _world = Matrix4x4::CreateRotationZ(DegreesToRadians(yaw)) * Matrix4x4::CreateTranslation(feet);
        if (kurt.OnFloor)
        {
            _world = _world * Matrix4x4::CreateTranslation(0.f, 0.f, LiftOf(space));
        }

        _renderer.UpdateMesh(_mesh, _vertices);
        for (const auto& b : _batches)
        {
            _renderer.Draw(_mesh, b.First, b.Count, b.Material, 0, _world);
        }

        return true;
    }

    float KurtModel::LiftOf(Collision::ArenaSpace& space) const
    {
        auto lift = 0.f;
        for (const auto* joint : Balls)
        {
            const auto local = _skin->At(joint);
            if (!local)
            {
                continue;
            }

            const auto ball = Vector3::Transform(*local, _world);
            const auto reach = Vector3::UnitZ() * MaxLift;
            Vector3 floor;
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
        if (kurt.Muzzle)
        {
            return Flash{kurt.Muzzle->Frame, at};
        }

        // The sprite has the flash painted in: every other frame, K_SHOT's even ones, K_RUNFIR's odd.
        const auto even = frame % 2 == 0;
        const auto shows = (kurt.Current == Kurt::State::Shot && even) || (kurt.Current == Kurt::State::RunFire && !even);
        return shows ? std::optional<Flash>(Flash{frame / 2, at}) : std::nullopt;
    }
}
