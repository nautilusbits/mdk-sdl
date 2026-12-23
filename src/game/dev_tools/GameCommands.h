#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "game/dev_tools/ICommandTarget.h"
#include "game/flow/Screen.h"

namespace Mdk::Game::Flow
{
    class GameState;
}

namespace Mdk::Game::Menu
{
    class Ui;
}

namespace Mdk::Game::DevTools
{
    // The console's commands on any screen (Game): those of the level go to `level`, the screen's
    // level or null. Commands that leave the screen (map, load, quit, a new look) set the event the
    // game takes after the frame (TakeNext).
    class GameCommands : public ICommandTarget
    {
    public:
        GameCommands(Menu::Ui& ui, Flow::GameState& state, std::function<std::shared_ptr<ILevelTarget>()> level)
            : _ui(ui), _state(state), _level(std::move(level)) {}

        std::shared_ptr<ILevelTarget> Level() override { return _level(); }

        // Game time runs this much faster, on every screen (C#: private set).
        float TimeScale() const override { return _timeScale; }

        // The event a command asked for (once), Event.None if none.
        Flow::Event TakeNext();

        bool Map(int number, const std::string& arena) override;

        bool Load(const std::string& slot) override;

        Switch ToggleGod() override;

        Switch ToggleNoclip() override;

        Switch ToggleOneHit() override;

        void SetDifficulty(Kurt::Difficulty difficulty) override;

        // The level reloads as it is (a full save) in the new look, when it can be saved.
        bool SetLook(Flow::Graphics look) override;

        void SetAntiAliasing(Engine::Render::AntiAliasing antiAliasing) override;

        void SetStereo(Engine::Render::Stereo stereo, std::optional<float> separation = std::nullopt,
            std::optional<float> convergence = std::nullopt) override;

        void SetTimeScale(float scale) override { _timeScale = scale; }

        Flow::Settings& Settings() override;

        void ApplySettings() override;

        Engine::Render::EffectQuality Quality() override;

        void SetQuality(Engine::Render::EffectQuality quality) override;

        Engine::Render::SceneStyle Style() override;

        void SetStyle(Engine::Render::SceneStyle style, Engine::Render::GlyphColour colour) override;

        std::optional<std::string> Screenshot(const std::string& path) override;

        std::string ActionOf(const std::string& control) override;

        // The picture a command asked for, null for none.
        const std::optional<std::string>& Shot() const { return _shot; }

        // The picture asked for (once).
        std::optional<std::string> TakeShot() { return std::exchange(_shot, std::nullopt); }

        std::string Stats() override;

        std::string Version() override;

        Switch SetFps(std::optional<Switch> value) override;

        DebugLevel SetDebug(std::optional<DebugLevel> level) override;

        Engine::Render::SceneView View() override;

        void SetView(Engine::Render::SceneView view) override;

        void Quit() override { _next = Flow::Event::Quit; }

        std::vector<std::string> ModList() override;

    private:
        Menu::Ui& _ui;
        Flow::GameState& _state;
        std::function<std::shared_ptr<ILevelTarget>()> _level;
        Flow::Event _next = Flow::Event::None;
        float _timeScale = 1.f;
        std::optional<std::string> _shot;

        static Switch Flip(Switch value) { return value == Switch::On ? Switch::Off : Switch::On; }
    };
}
