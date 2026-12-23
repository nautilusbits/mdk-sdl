#include "game/dev_tools/GameCommands.h"

#include <array>
#include <filesystem>
#include <format>
#include <fstream>
#include <system_error>

#include "core/DotNet.h"
#include "core/EnumNames.h"
#include "formats/BetaDemo.h"
#include "game/dev_tools/DevSession.h"
#include "game/dev_tools/OverlayText.h"
#include "game/dev_tools/TechInfo.h"
#include "game/flow/EnumNames.h"
#include "game/flow/GameState.h"
#include "game/flow/SaveGames.h"
#include "game/flow/Settings.h"
#include "game/menu/Ui.h"
#include "game/mods/ModCatalog.h"

namespace Mdk::Game::DevTools
{
    namespace
    {
        // C++ has no enum names: a mod's state, by value, in lower case.
        constexpr std::array<const char*, 2> ModStateNames{"on", "off"};
    }

    Flow::Event GameCommands::TakeNext()
    {
        auto next = _next;
        _next = Flow::Event::None;
        return next;
    }

    bool GameCommands::Map(int number, const std::string& arena)
    {
        auto known = Flow::GameState::IndexOf(number) >= 0 || (Formats::BetaDemo::IsBeta(number) && _ui.Beta != nullptr);
        if (!known)
        {
            return false;
        }

        _state.Level = number;
        _state.StartArena = !arena.empty() ? std::optional<std::string>(arena) : std::nullopt;
        _state.Snapshot = std::nullopt;
        _state.Carry = std::nullopt;
        _next = Flow::Event::Play;
        return true;
    }

    bool GameCommands::Load(const std::string& slot)
    {
        auto saved = Flow::SaveGames::In(_ui.UserFolder()).Read(slot);
        if (!saved)
        {
            return false;
        }

        _state.Load(*saved);
        _next = saved->Kind == Flow::SaveKind::BeforeLevel ? Flow::Event::Briefing : Flow::Event::Play;
        return true;
    }

    Switch GameCommands::ToggleGod()
    {
        auto& dev = *_ui.Dev;
        dev.God = Flip(dev.God);
        if (auto level = Level())
        {
            level->SetGod(dev.God);
        }

        return dev.God;
    }

    Switch GameCommands::ToggleNoclip()
    {
        auto& dev = *_ui.Dev;
        dev.Noclip = Flip(dev.Noclip);
        if (auto level = Level())
        {
            level->SetNoclip(dev.Noclip);
        }

        return dev.Noclip;
    }

    Switch GameCommands::ToggleOneHit()
    {
        auto& dev = *_ui.Dev;
        dev.OneHit = Flip(dev.OneHit);
        if (auto level = Level())
        {
            level->SetOneHit(dev.OneHit);
        }

        return dev.OneHit;
    }

    void GameCommands::SetDifficulty(Kurt::Difficulty difficulty)
    {
        _ui.Settings().Difficulty = difficulty;
        if (auto level = Level())
        {
            level->SetDifficulty(difficulty);
        }

        _ui.ApplySettings();
    }

    bool GameCommands::SetLook(Flow::Graphics look)
    {
        _ui.Settings().Graphics = look;
        _ui.ApplySettings();
        auto played = Level();
        if (!played)
        {
            return false;
        }

        auto snapshot = played->Snapshot();
        if (!snapshot)
        {
            return false;
        }

        _state.Level = played->Where().Level;
        _state.Snapshot = snapshot;
        _next = Flow::Event::Play;
        return true;
    }

    void GameCommands::SetAntiAliasing(Engine::Render::AntiAliasing antiAliasing)
    {
        _ui.Settings().AntiAliasing = antiAliasing;
        _ui.ApplySettings();
    }

    void GameCommands::SetStereo(Engine::Render::Stereo stereo, std::optional<float> separation, std::optional<float> convergence)
    {
        auto& settings = _ui.Settings();
        settings.Stereo = stereo;
        if (separation)
        {
            settings.StereoSeparation = Math::Clamp(*separation, 0.f, Engine::Render::StereoModes::MaxSeparation);
        }

        if (convergence)
        {
            settings.StereoConvergence = Math::Clamp(*convergence, 0.f, Engine::Render::StereoModes::MaxConvergence);
        }

        _ui.ApplySettings();
    }

    Flow::Settings& GameCommands::Settings()
    {
        return _ui.Settings();
    }

    void GameCommands::ApplySettings()
    {
        _ui.ApplySettings();
    }

    Engine::Render::EffectQuality GameCommands::Quality()
    {
        return _ui.Renderer().Quality();
    }

    void GameCommands::SetQuality(Engine::Render::EffectQuality quality)
    {
        _ui.Renderer().SetQuality(quality);
    }

    Engine::Render::SceneStyle GameCommands::Style()
    {
        return _ui.Renderer().Style;
    }

    std::optional<std::string> GameCommands::Screenshot(const std::string& path)
    {
        // Tried before the frame: a failed write there would end the game. A file there stays as it is.
        // A bare name goes to the user's folder, writable on phones too.
        auto of = [](const std::string& text) { return std::filesystem::path(reinterpret_cast<const char8_t*>(text.c_str())); };
        auto full = std::filesystem::absolute(of(_ui.UserFolder()) / of(path));
        std::error_code ignored;
        auto isNew = !std::filesystem::exists(full, ignored);
        if (!std::ofstream(full, std::ios::binary | std::ios::app))
        {
            return std::nullopt;
        }

        if (isNew)
        {
            std::filesystem::remove(full, ignored);
        }

        auto name = full.u8string();
        _shot = std::string(name.begin(), name.end());
        return _shot;
    }

    std::string GameCommands::ActionOf(const std::string& control)
    {
        auto key = _ui.Input().ActionOf(control);
        return key ? std::string(EnumNames::Name(*key, Flow::Names::Key)) : "";
    }

    void GameCommands::SetStyle(Engine::Render::SceneStyle style, Engine::Render::GlyphColour colour)
    {
        _ui.Renderer().Style = style;
        _ui.Renderer().Glyphs = colour;
    }

    std::string GameCommands::Stats()
    {
        return OverlayText::Stats(_ui.Dev->Profiler.LastSecond(), _ui.Renderer().Stats(), _ui.Renderer().Figures().Bytes(), MemorySample::Now());
    }

    std::string GameCommands::Version()
    {
        return std::format("{}\n{}", TechInfo::Build(BuildInfo::Current()), TechInfo::Gpu(_ui.Renderer().Gpu()));
    }

    Switch GameCommands::SetFps(std::optional<Switch> value)
    {
        auto shown = _ui.Dev->SetFps(value);
        _ui.Settings().ShowFps = shown == Switch::On;
        _ui.ApplySettings();
        return shown;
    }

    DebugLevel GameCommands::SetDebug(std::optional<DebugLevel> level)
    {
        return _ui.Dev->SetDebug(level);
    }

    Engine::Render::SceneView GameCommands::View()
    {
        return _ui.Renderer().DebugView;
    }

    void GameCommands::SetView(Engine::Render::SceneView view)
    {
        _ui.Renderer().DebugView = view;
    }

    std::vector<std::string> GameCommands::ModList()
    {
        _ui.ScanMods();
        std::vector<std::string> list;
        for (const auto& m : _ui.Mods->Mods)
        {
            auto state = ModStateNames[static_cast<int>(_ui.Settings().StateOf(m.Folder))];
            list.push_back(std::format("{} ({}) {}, priority {}", m.Name, m.Folder, state, m.Priority));
        }

        return list;
    }
}
