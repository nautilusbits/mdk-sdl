#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/Dictionary.h"
#include "formats/Arena.h"
#include "formats/BetaDemo.h"
#include "formats/MdkData.h"
#include "formats/Sni.h"
#include "formats/SpriteAnimation.h"
#include "formats/Wav.h"
#include "game/audio/SoundMixer.h"

namespace Mdk::Game::Audio
{
    // A level's sounds by name, from its SNI archives (TRAVERSE.SNI, LEVELnS.SNI,
    // LEVELnO.SNI with the music), converted at the level's load (Preload). Later archives win.
    // Then the sounds the arenas of LEVELnO.MTO carry themselves (ArenaSounds), for the
    // names no archive has: LEVEL7's barricade soldiers (DANT_2, DANT_6) sing SING and TAUNT1 from there.
    class SoundBank
    {
    public:
        explicit SoundBank(std::vector<std::shared_ptr<Formats::Sni>> archives,
            Mdk::Dictionary<std::string, std::vector<byte>> arenaSounds = {});

        static std::shared_ptr<SoundBank> ForLevel(const Formats::MdkData& data, int level,
            const std::vector<std::shared_ptr<Formats::Arena>>& arenas = {});

        // The arenas' own sounds by name; when arenas share a name, the first's, and other sounds with their
        // arena, as HMO_8/SMASH.
        static Mdk::Dictionary<std::string, std::vector<byte>> ArenaSounds(const std::vector<std::shared_ptr<Formats::Arena>>& arenas);

        // A level of the 1996 demo: its own archives only (sounds it lacks stay silent).
        static std::shared_ptr<SoundBank> ForBeta(const Formats::BetaDemo& beta, int number);

        // The sound of a name: an archive's, else the entered arena's own, else the first arena's.
        std::optional<SoundMixer::Entry> Get(const std::string& name);

        // Kurt is in arena: its own sounds are heard. The original had only the loaded arenas' in memory.
        void Enter(const std::string& arena) { _arena = arena; }

        // A sound's replacement by name (the mods' sounds), or null.
        using Replacements = std::function<std::optional<Formats::Wav>(const std::string&)>;

        // Sounds converted from now on play a replacement's samples, with the original's volume and looping.
        void Replace(Replacements replacements) { _replacements = std::move(replacements); }

        // Converts every sound of the archives now (a level's load: none while playing).
        void Preload();

        // Kurt's sprite animations stored with the sounds (the board's K_SURF), or null.
        std::shared_ptr<Formats::SpriteAnimation> Animation(const std::string& name) const;

    private:
        std::vector<std::shared_ptr<Formats::Sni>> _archives;
        std::unordered_map<std::string, std::optional<SoundMixer::Entry>> _cache;
        // Kurt's arena.
        std::string _arena;
        Replacements _replacements;
        Mdk::Dictionary<std::string, std::vector<byte>> _arenaSounds;

        static std::string OwnName(const std::string& arena, const std::string& name) { return arena + "/" + name; }

        // Whether an archive has a sound of this name.
        bool Archived(const std::string& name) const;

        std::optional<SoundMixer::Entry> Cached(const std::string& name);
        std::optional<SoundMixer::Entry> Load(const std::string& name) const;

        // The original, or its replacement.
        SoundMixer::Entry Made(const std::string& name, const Formats::Wav& original, Engine::Audio::Looping looping, int volume) const;
    };
}
