#include "game/dev_tools/EngineCommands.h"

#include <algorithm>
#include <array>
#include <format>
#include <optional>

#include "core/DotNet.h"
#include "engine/platform/Display.h"
#include "engine/render/Renderer.h"
#include "game/dev_tools/CommandRegistry.h"
#include "game/dev_tools/ICommandTarget.h"
#include "game/dev_tools/ShotName.h"
#include "game/flow/Settings.h"

namespace Mdk::Game::DevTools
{
    using Engine::Platform::FrameLimiter;
    using Engine::Render::Renderer;

    namespace
    {
        // The enums' words, by value.
        constexpr std::array<const char*, 3> VSyncWords{"on", "off", "adaptive"};
        constexpr std::array<const char*, 2> QualityWords{"full", "mobile"};
        constexpr std::array<const char*, 3> StyleWords{"normal", "ascii", "engraving"};
        constexpr std::array<const char*, 3> InkWords{"source", "green", "amber"};
        // The enhanced look's effects: the shadows' choices, and those either on or off.
        constexpr const char* ShadowsWord = "shadows";
        constexpr std::array<const char*, 3> ShadowWords{"off", "sun", "all"};
        constexpr std::array<const char*, 4> EffectWords{"lights", "relief", "occlusion", "haze"};
        constexpr std::array<const char*, 2> SwitchWords{"off", "on"};

        // Settings' volumes, as VolumeOf takes them.
        constexpr std::array<const char*, 3> VolumeWords{"master", "music", "effects"};

        constexpr const char* VSyncUsage = "vsync [on|off|adaptive]";
        constexpr const char* LimitUsage = "fpslimit [off|60|120|144]";
        constexpr const char* ScaleUsage = "scale [auto|50|100|150|200]";
        constexpr const char* GammaUsage = "gamma [x]";
        constexpr const char* QualityUsage = "quality [full|mobile]";
        constexpr const char* StyleUsage = "style [normal|ascii|engraving] [source|green|amber]";
        constexpr const char* VolumeUsage = "volume [master|music|effects] [0-100]";
        constexpr const char* EffectsUsage = "effects [shadows off|sun|all], effects [lights|relief|occlusion|haze on|off]";
        constexpr const char* ShotUsage = "screenshot [file.bmp]";

        constexpr const char* IdleNote = " (no effect in the original look)";

        constexpr const char* AutoWord = "auto";
        constexpr const char* OffWord = "off";
        constexpr const char* ShotExtension = ".bmp";

        std::string Usage(const char* usage) { return std::format("Usage: {}", usage); }

        template <size_t N>
        std::optional<size_t> IndexOf(const std::array<const char*, N>& words, const std::string& word)
        {
            for (size_t i = 0; i < N; i++)
            {
                if (Str::EqualsIgnoreCase(word, words[i]))
                {
                    return i;
                }
            }

            return std::nullopt;
        }

        // One of `choices`, or `zero` for 0.
        template <size_t N>
        std::optional<int> ChoiceOf(const std::array<int, N>& choices, const char* zero, const std::string& word)
        {
            int number = 0;
            if (Str::EqualsIgnoreCase(word, zero))
            {
                return number;
            }

            auto known = Str::TryParseInt(word, number) && std::find(choices.begin(), choices.end(), number) != choices.end();
            return known ? std::optional<int>(number) : std::nullopt;
        }

        template <size_t N>
        std::vector<std::string> Words(const std::array<const char*, N>& words) { return {words.begin(), words.end()}; }

        // Completes the first argument.
        std::function<std::vector<std::string>(size_t)> First(std::vector<std::string> words)
        {
            return [words = std::move(words)](size_t index) { return index == 0 ? words : std::vector<std::string>{}; };
        }
    }

    void EngineCommands::Register(CommandRegistry& registry, ICommandTarget& target)
    {
        auto* t = &target;
        registry.Add({"vsync", VSyncUsage, [t](const Args& args) { return VSync(*t, args); }, std::nullopt,
            "how frames meet the display's refresh (saved)", First(Words(VSyncWords))});
        registry.Add({"fpslimit", LimitUsage, [t](const Args& args) { return FrameLimit(*t, args); }, std::nullopt,
            "frames a second at most, with vsync off or adaptive (saved)", First({"off", "60", "120", "144"})});
        registry.Add({"scale", ScaleUsage, [t](const Args& args) { return Scale(*t, args); }, std::nullopt,
            "the frame's size, % of the window's (saved)", First({"auto", "50", "100", "150", "200"})});
        registry.Add({"gamma", GammaUsage, [t](const Args& args) { return Gamma(*t, args); }, std::nullopt,
            std::format("the display's gamma, {} to {} (saved)", Str::FromFloat(Renderer::MinGamma), Str::FromFloat(Renderer::MaxGamma)), {}});
        registry.Add({"quality", QualityUsage, [t](const Args& args) { return Quality(*t, args); }, std::nullopt,
            "the enhanced look's shadows and occlusion (this session)", First(Words(QualityWords))});
        registry.Add({"style", StyleUsage, [t](const Args& args) { return Style(*t, args); }, std::nullopt,
            "the scene as text or as an engraving (this session); a colour for ascii",
            [](size_t index) { return index == 0 ? Words(StyleWords) : index == 1 ? Words(InkWords) : std::vector<std::string>{}; }});
        registry.Add({"volume", VolumeUsage, [t](const Args& args) { return Volume(*t, args); }, std::nullopt,
            "the volumes (saved)", First(Words(VolumeWords))});
        registry.Add({"effects", EffectsUsage, [t](const Args& args) { return Effects(*t, args); }, std::nullopt,
            "the enhanced look's effects (saved); the relief switched on reloads the level", First({ShadowsWord, "lights", "relief", "occlusion", "haze"})});
        registry.Add({"screenshot", ShotUsage, [t](const Args& args) { return Screenshot(*t, args); }, std::nullopt,
            "closes the console and saves the picture", {}});
        registry.Add({"stats", "stats", [t](const Args&) { return t->Stats(); }, std::nullopt,
            "the last second's frames, draws and memory", {}});
        registry.Add({"version", "version", [t](const Args&) { return t->Version(); }, std::nullopt,
            "the build and the GPU", {}});
    }

    std::string EngineCommands::VSync(ICommandTarget& target, const Args& args)
    {
        auto& vsync = target.Settings().VSync;
        if (args.size() > 1)
        {
            return Usage(VSyncUsage);
        }

        if (args.size() == 1)
        {
            auto mode = IndexOf(VSyncWords, args[0]);
            if (!mode)
            {
                return Usage(VSyncUsage);
            }

            vsync = static_cast<Engine::Render::VSync>(*mode);
            target.ApplySettings();
        }

        return std::format("vsync {}", VSyncWords[static_cast<size_t>(vsync)]);
    }

    std::string EngineCommands::FrameLimit(ICommandTarget& target, const Args& args)
    {
        auto& limit = target.Settings().FrameLimit;
        if (args.size() > 1)
        {
            return Usage(LimitUsage);
        }

        if (args.size() == 1)
        {
            auto choice = ChoiceOf(FrameLimiter::Limits, OffWord, args[0]);
            if (!choice)
            {
                return Usage(LimitUsage);
            }

            limit = *choice;
            target.ApplySettings();
        }

        auto idle = limit != FrameLimiter::Off && target.Settings().VSync == Engine::Render::VSync::On;
        return std::format("fpslimit {}{}", limit == FrameLimiter::Off ? OffWord : std::to_string(limit), idle ? " (no effect: vsync is on)" : "");
    }

    std::string EngineCommands::Scale(ICommandTarget& target, const Args& args)
    {
        auto& scale = target.Settings().RenderScale;
        if (args.size() > 1)
        {
            return Usage(ScaleUsage);
        }

        if (args.size() == 1)
        {
            auto choice = ChoiceOf(Renderer::Scales, AutoWord, args[0]);
            if (!choice)
            {
                return Usage(ScaleUsage);
            }

            scale = *choice;
            target.ApplySettings();
        }

        return std::format("scale {}", scale == Renderer::AutoScale ? AutoWord : std::to_string(scale));
    }

    std::string EngineCommands::Gamma(ICommandTarget& target, const Args& args)
    {
        auto& gamma = target.Settings().Gamma;
        float value = 0;
        if (args.size() > 1)
        {
            return Usage(GammaUsage);
        }

        if (args.size() == 1)
        {
            // Written so that NaN fails too.
            if (!Str::TryParseFloat(args[0], value) || !(value >= Renderer::MinGamma && value <= Renderer::MaxGamma))
            {
                return std::format("{} ({} to {})", Usage(GammaUsage), Str::FromFloat(Renderer::MinGamma), Str::FromFloat(Renderer::MaxGamma));
            }

            gamma = value;
            target.ApplySettings();
        }

        return std::format("gamma {}", Str::FromFloat(gamma));
    }

    std::string EngineCommands::Quality(ICommandTarget& target, const Args& args)
    {
        if (args.size() > 1)
        {
            return Usage(QualityUsage);
        }

        if (args.size() == 1)
        {
            auto quality = IndexOf(QualityWords, args[0]);
            if (!quality)
            {
                return Usage(QualityUsage);
            }

            target.SetQuality(static_cast<Engine::Render::EffectQuality>(*quality));
        }

        auto idle = target.Settings().Graphics == Flow::Graphics::Original;
        return std::format("quality {}{}", QualityWords[static_cast<size_t>(target.Quality())], idle ? IdleNote : "");
    }

    std::string EngineCommands::Style(ICommandTarget& target, const Args& args)
    {
        using Engine::Render::GlyphColour;
        using Engine::Render::SceneStyle;

        if (args.empty())
        {
            return std::format("style {}", StyleWords[static_cast<size_t>(target.Style())]);
        }

        auto style = IndexOf(StyleWords, args[0]);
        auto coloured = args.size() == 2;
        auto colour = coloured ? IndexOf(InkWords, args[1]) : std::optional<size_t>(0);
        if (args.size() > 2 || !style || !colour || (coloured && static_cast<SceneStyle>(*style) != SceneStyle::Ascii))
        {
            return Usage(StyleUsage);
        }

        target.SetStyle(static_cast<SceneStyle>(*style), static_cast<GlyphColour>(*colour));
        return std::format("style {}", Str::ToLower(Str::Join(" ", args)));
    }

    std::string EngineCommands::Volume(ICommandTarget& target, const Args& args)
    {
        auto& settings = target.Settings();
        if (args.empty())
        {
            return std::format("volume master {}, music {}, effects {}", settings.MasterVolume, settings.MusicVolume, settings.EffectsVolume);
        }

        auto bus = IndexOf(VolumeWords, args[0]);
        if (!bus || args.size() > 2)
        {
            return Usage(VolumeUsage);
        }

        auto& volume = VolumeOf(settings, *bus);
        if (args.size() == 2)
        {
            int value = 0;
            if (!Str::TryParseInt(args[1], value) || value < 0 || value > Flow::Settings::MaxVolume)
            {
                return Usage(VolumeUsage);
            }

            volume = value;
            target.ApplySettings();
        }

        return std::format("volume {} {}", VolumeWords[*bus], volume);
    }

    int& EngineCommands::VolumeOf(Flow::Settings& settings, size_t bus)
    {
        const std::array<int*, VolumeWords.size()> volumes{&settings.MasterVolume, &settings.MusicVolume, &settings.EffectsVolume};
        return *volumes[bus];
    }

    std::string EngineCommands::Effects(ICommandTarget& target, const Args& args)
    {
        auto& effects = target.Settings().Effects;
        const std::array<Engine::Render::Effect*, EffectWords.size()> switches{&effects.Lights, &effects.Relief, &effects.Occlusion,
            &effects.Haze};
        if (args.size() == 2)
        {
            const auto isShadows = Str::EqualsIgnoreCase(args[0], ShadowsWord);
            const auto effect = IndexOf(EffectWords, args[0]);
            const auto value = isShadows ? IndexOf(ShadowWords, args[1]) : IndexOf(SwitchWords, args[1]);
            if (!value || (!isShadows && !effect))
            {
                return Usage(EffectsUsage);
            }

            if (isShadows)
            {
                effects.Shadows = static_cast<Engine::Render::ShadowLights>(*value);
            }
            else
            {
                *switches[*effect] = static_cast<Engine::Render::Effect>(*value);
            }

            target.ApplySettings();
        }
        else if (!args.empty())
        {
            return Usage(EffectsUsage);
        }

        auto text = std::format("effects {} {}", ShadowsWord, ShadowWords[static_cast<size_t>(effects.Shadows)]);
        for (size_t i = 0; i < switches.size(); i++)
        {
            text += std::format(", {} {}", EffectWords[i], SwitchWords[static_cast<size_t>(*switches[i])]);
        }

        const auto isIdle = target.Settings().Graphics == Flow::Graphics::Original;
        return text + (isIdle ? IdleNote : "");
    }

    std::string EngineCommands::Screenshot(ICommandTarget& target, const Args& args)
    {
        auto path = !args.empty() ? Str::Join(" ", args) : ShotName::Now();
        auto name = path.substr(path.find_last_of("/\\") + 1);
        if (name.find('.') == std::string::npos)
        {
            path += ShotExtension;
        }

        if (!Str::EndsWith(Str::ToLower(path), ShotExtension))
        {
            return Usage(ShotUsage);
        }

        auto full = target.Screenshot(path);
        return full ? std::format("Saving {}", *full) : std::format("Can't save {}", path);
    }
}
