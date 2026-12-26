#pragma once

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "formats/Wav.h"
#include "game/mods/ModCatalog.h"
#include "game/mods/ModFiles.h"

namespace Mdk::Game::Mods
{
    // The enabled mods' sounds for a level: per name, the first mod's sounds/LEVELn/NAME.wav, else its
    // sounds/NAME.wav (names ignore case). A sound only one arena has under a shared name is ARENA/NAME.
    //   mods/m/sounds/EXPLODE.wav              every level
    //   mods/m/sounds/LEVEL3/HMO_8/SMASH.wav   HMO_8's own, not the level's other SMASH
    class ModSounds
    {
    public:
        static constexpr const char* FolderName = "sounds";

        // The most all of a level's replacements hold once converted (floats).
        static constexpr size_t MaxBytes = size_t{128} << 20;

        // The sounds replaced, by name.
        const std::vector<std::string>& Found() const { return _found; }

        static std::shared_ptr<ModSounds> Open(const std::vector<std::shared_ptr<ModFiles>>& mods, int level);

        // A sound's replacement, or null (none, or a broken one: says why).
        std::optional<Formats::Wav> Find(const std::string& name);

    private:
        static constexpr const char* Extension = ".wav";
        static constexpr char Separator = '/';
        static constexpr int MinRate = 4000;
        static constexpr int MaxRate = 96000;
        static constexpr int MaxSeconds = 60;

        using FilesByName = std::map<std::string, ModFile, FolderLess>;

        // A mod's sounds by name.
        struct Index
        {
            FilesByName Level;
            FilesByName Names;
        };

        std::vector<Index> _mods;
        std::vector<std::string> _found;
        // Converted bytes given so far.
        size_t _bytes = 0;

        const ModFile* FileOf(const std::string& name) const;

        // Throws InvalidDataException when the game can't play it.
        static Formats::Wav Read(const ModFile& file);
    };
}
