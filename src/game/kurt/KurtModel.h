#pragma once

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/Numerics.h"
#include "engine/render/Renderer.h"
#include "game/collision/ArenaSpace.h"
#include "game/kurt/Kurt.h"
#include "game/kurt/KurtShadow.h"
#include "game/mods/ModSkin.h"

namespace Mdk::Game::Level
{
    class MaterialResolver;
}

namespace Mdk::Game::Mods
{
    class BlockCache;
    class ModFiles;
}

namespace Mdk::Game::Kurt
{
    // A mod's 3D Kurt in the levels (models/KURT_LEVEL.glb), lit as the enhanced look's objects,
    // instead of his sprite. The file's animations have the sprite's names (K_RUN) and frames, 24 a
    // second, smooth between them; a looped one ends with its first frame again. What it lacks stays
    // the sprite's.
    //   sprite's animation and frame ─► the file's clip ─► skin posed ─(feet, yaw)─► renderer
    class KurtModel
    {
    public:
        static constexpr const char* FileName = "KURT_LEVEL";

        // The first mod's; null: none, or broken.
        static std::shared_ptr<KurtModel> Load(Engine::Render::Renderer& renderer, Level::MaterialResolver& resolver,
            const std::vector<std::shared_ptr<Mods::ModFiles>>& mods, int level, Mods::BlockCache* blocks);

        // Whether the file has a sprite's animation (or one that stands for it): the sprite's isn't drawn.
        bool Has(const std::string& animation) const;

        // Where Kurt stands and looks: his feet, his yaw and the view's way down (degrees; up: negative).
        struct Stance
        {
            Vector3 Feet;
            float Yaw = 0.f;
            float Down = 0.f;
        };

        // Queues Kurt in a frame of the sprite's animation, at a game time (seconds): on the space's floor, or
        // in a ride's place (OnDeck); false: the file hasn't it.
        bool Draw(const Kurt& kurt, const std::string& animation, int frame, const Stance& stance, Collision::ArenaSpace& space,
            float time, const std::optional<Matrix4x4>& ride);

        // How far down a clip's gun points for a view's way down (degrees): with the view where he holds
        // it up, as the sprite's, which always faced the camera; level where it hangs (running) or he
        // does something else.
        static float AimOf(std::string_view clip, float down);

        // What follows the view, the gun by all of it: his trunk leans by a part, his arm by the rest.
        static std::vector<Mods::ModSkin::Turn> Aiming(float down);

        // A rider's place: on the board's deck, this high in it, leaning and pulled to the eye with it.
        static Matrix4x4 OnDeck(const Matrix4x4& board, float deck) { return Matrix4x4::CreateTranslation(0.f, 0.f, deck) * board; }

        // How far a foot under the floor lifts Kurt (a step up a slope, off his middle); one above it, none.
        //        ／ floor
        //   ──●／   the ball under it ─► up, at most MaxLift
        static float Lift(float ball, float floor) { return Math::Clamp(floor + SoleBelow - ball, 0.f, MaxLift); }

        // The turn that stands a body made for a level floor on a slope: up becomes its normal.
        static Matrix4x4 Tilt(Vector3 normal);

        // The normal a lying body follows: eased from the last one to the floor's, share of the way.
        // Over a gap it keeps the last: level for a moment, he jerked.
        static Vector3 Leaning(Vector3 last, std::optional<Vector3> floor, float share);

        // Whether vertices are shrunk to a point: the chute's lines while folded, not worth a draw.
        static bool Folded(std::span<const Engine::Render::Vertex> vertices);

        // A floor's rise a unit ahead and to the left of a body with this yaw (degrees), at most MaxSlope.
        static Vector2 SlopeOf(Vector3 normal, float yaw);

        // A point of the model on that slope: the legs' follow it, those over the hips stay.
        //    o        o
        //   /|\  ─►  /|\
        //   / \      /|      ／ the feet up and down with the floor
        static Vector3 Slanted(Vector3 point, Vector2 slope);

        // How much of a run's fast steps (K_RUN_FAST) a speed takes: the file's run fits RunPace, the
        // fast one FastPace, so the feet don't slide.
        static float FastShare(float speed) { return Math::Clamp((MathF::Abs(speed) - RunPace) / (FastPace - RunPace), 0.f, 1.f); }

        // How much faster than the sprite's a run's steps go: at the sprite's pace a stride would be 16
        // units, 6.8 m on his scale, and he would float; much faster, he seems to run faster than he does.
        static constexpr float Cadence = 1.25f;

        // The frame (0 to `count`) of a run's clip at Kurt's animation frame, `shift` on.
        static float StrideAt(float frame, float shift, float count);

        // The old animation's share this long (seconds) after a new one began, fading for `length`.
        static float FadeShare(float time, float length = FadeTime) { return time < 0.f ? 0.f : Math::Clamp(1.f - time / length, 0.f, 1.f); }

        // How long an animation fades into another: a jump's crouch is over in two frames, and the
        // chute is gone at once.
        static float FadeOf(std::string_view from, std::string_view to);

        // A muzzle flash: K_MUZZF's frame, where, and the way the gun points.
        struct Flash
        {
            int Frame = 0;
            Vector3 At;
            Vector3 Along;
        };

        // The flash of the last frame drawn; none when the gun doesn't show one.
        std::optional<Flash> FlashOf(const Kurt& kurt, int frame) const;

    private:
        // The clips he holds the gun up in.
        static constexpr std::array<std::string_view, 5> Aimed{"K_STILL", "K_SHOT", "K_RUNFIR", "K_SIDE", "K_TRN45"};
        // The gun's most, up or down: past it the arm would go through him.
        static constexpr float MaxAim = 60.f;
        // The trunk's part of it.
        static constexpr float TrunkShare = 0.35f;
        // The gun eases to a new way by e in this long (seconds).
        static constexpr float AimEase = 0.05f;
        // The joint at the gun's end.
        static constexpr const char* Muzzle = "MUZZLE";
        static constexpr const char* Hips = "ABDOMEN";
        // The feet's joints: their balls, this high over the soles.
        static constexpr std::array<const char*, 2> Balls{"TOE-L", "TOE-R"};
        static constexpr float SoleBelow = 0.08f;
        static constexpr float MaxLift = 1.f;
        static constexpr float ShadowRise = 3.f;
        // The slope moves what is under the knees in full, what is over the hips not at all.
        static constexpr float KneeHeight = 1.25f;
        static constexpr float HipHeight = 2.3f;
        static constexpr float MaxSlope = 1.f;
        // The slope and the lift ease to a new floor's by e in this long (seconds).
        static constexpr float FloorEase = 0.06f;
        // Lying, he turns to a new floor by e in this long: a tunnel's triangles meet at sharp edges.
        static constexpr float LeanEase = 0.2f;
        // A floor leaning less than this is level.
        static constexpr float LevelSine = 0.001f;
        // Kurt's running and turbo speeds (units/s).
        static constexpr float RunPace = 20.f;
        static constexpr float FastPace = 40.f;
        static constexpr const char* FastSuffix = "_FAST";
        static constexpr float RunFrames = 24.f;
        static constexpr float FadeTime = 0.12f;
        static constexpr float QuickFade = 0.03f;
        // Turning on the spot: the sprite steps round with the yaw, the model stands and turns.
        static constexpr const char* Turning = "K_TRN45";
        static constexpr const char* Standing = "K_STILL";

        // The file's clip for a sprite's animation.
        std::string ClipOf(const std::string& animation) const;
        // Both chute animations' (K_CHUTE, K_CHUTEC) and both jumps' names.
        static constexpr std::string_view ChutePrefix = "K_CHUTE";
        static constexpr std::array<std::string_view, 2> Jumps{"K_JUMP", "K_RJMP"};

        struct Batch
        {
            int First = 0;
            int Count = 0;
            Engine::Render::Material Material;
        };

        KurtModel(Engine::Render::Renderer& renderer, Level::MaterialResolver& resolver, std::shared_ptr<Mods::ModSkin> skin);

        Engine::Render::Renderer& _renderer;
        std::shared_ptr<Mods::ModSkin> _skin;
        KurtShadow _shadow;
        int _mesh = 0;
        std::vector<Batch> _batches;
        std::vector<Engine::Render::Vertex> _vertices;
        // The triangles' corners in the world that cast his shadow.
        std::vector<Vector3> _body;
        // Whether an animation is a run, firing or not.
        static bool Runs(std::string_view clip) { return clip == "K_RUN" || clip == "K_RUNFIR"; }

        // Whether he lies or sits: his whole body follows the floor's slope, not only his feet.
        static bool Lies(Kurt::State state);

        // Eases the slope under his feet to the floor's; level in the air and lying.
        void Stand(const Kurt& kurt, Vector3 feet, float yaw, Collision::ArenaSpace& space, float share);

        // His place on the floor: lying along it, or lifted by a foot under it.
        Matrix4x4 OnFloor(const Kurt& kurt, Vector3 feet, float yaw, Collision::ArenaSpace& space, float share);

        // His shadow, on the floor or what he stands on (a lift, a crate).
        void Shade(const Kurt& kurt, Vector3 feet, Collision::ArenaSpace& space);

        // How much of an ease this frame makes; all of it after a pause or a jump in time.
        float EaseShare(float time);

        // The same for an ease of another length (seconds) than FloorEase.
        static float Eased(float share, float length) { return 1.f - MathF::Pow(1.f - share, FloorEase / length); }

        // The most his place or a foot needs, the model posed and placed. On a slope the game's own
        // feet are under the floor: counted by the feet alone, he rose with each step.
        float LiftOf(Collision::ArenaSpace& space, Vector3 feet, const Matrix4x4& world) const;

        // The last frame's animation (empty: the sprite's), since when, and whether the one before still
        // fades. Not Kurt's StateTime: it stands on the snowboard and in a slide.
        std::string _clip;
        // The run's frame drawn last, and what keeps the legs in step from one run to another (firing
        // starts the animation again).
        float _stride = 0.f;
        float _shift = 0.f;
        float _since = 0.f;
        float _fade = FadeTime;
        bool _fading = false;
        // The slope his legs follow, his lift, and when they were eased.
        Vector2 _slope;
        float _lift = 0.f;
        // The floor's normal his lying body follows.
        Vector3 _leaning = Vector3::UnitZ();
        float _eased = 0.f;
        // How far down his gun points (degrees).
        float _aim = 0.f;
        // The last frame's place in the world.
        Matrix4x4 _world;
    };
}
