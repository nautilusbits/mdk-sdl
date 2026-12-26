#include <memory>

#include <doctest.h>

#include "core/Files.h"
#include "formats/Arena.h"
#include "game/audio/SoundBank.h"
#include "game/audio/SoundMixer.h"
#include "game/level/LevelData.h"
#include "game/mods/ModSounds.h"
#include "shared/GameData.h"
#include "shared/TempDir.h"

using namespace Mdk::Game::Audio;
using namespace Mdk::Game::Level;
using Mdk::Tests::GameData;

// Some sounds are kept by the arenas of LEVELnO.MTO, not by an SNI archive: LEVEL7's
// barricade soldiers (DANT_6) sing SING and taunt with TAUNT1 from there. The level's bank finds them.

DATA_TEST_CASE("ArenaSoundsTests.TheBarricadeSoldiersSongIsInTheLevelsBank")
{
    auto& data = *GameData::Data();
    LevelData level(data, 7);
    std::shared_ptr<Mdk::Formats::Arena> dant6;
    for (const auto& a : level.Arenas)
    {
        if (a->Name == "DANT_6")
        {
            dant6 = a;
            break;
        }
    }

    REQUIRE(dant6 != nullptr);
    CHECK(dant6->Sounds.ContainsKey("SING"));

    auto bank = SoundBank::ForLevel(data, 7, level.Arenas);
    CHECK(bank->Get("SING").has_value());
    CHECK(bank->Get("TAUNT1").has_value());
    REQUIRE(bank->Get("SING").has_value());
    CHECK(SoundMixer::FullVolume == bank->Get("SING")->Volume);

    // The archives' sounds are as they were; without the arenas the song is missing.
    CHECK(bank->Get("XG_SPOT1").has_value());
    CHECK_FALSE(SoundBank::ForLevel(data, 7)->Get("SING").has_value());
}

// Three arenas of LEVEL3 have a SMASH of their own: HMO_3's and HMO_10's glass, HMO_8's collapse. The
// first arena's played everywhere.
DATA_TEST_CASE("ArenaSoundsTests.AnArenaPlaysItsOwnSoundOfAName")
{
    constexpr int Level = 3;
    const auto& data = *GameData::Data();
    const LevelData level(data, Level);
    const auto bank = SoundBank::ForLevel(data, Level, level.Arenas);
    const auto smash = [&](const std::string& arena)
    {
        bank->Enter(arena);
        return bank->Get("SMASH")->Sound;
    };

    const auto glass = smash("HMO_3");
    const auto collapse = smash("HMO_8");
    CHECK(collapse->Frames() > glass->Frames() * 3 / 2);
    CHECK(smash("HMO_10")->Samples() == glass->Samples());

    // An arena without one plays another's; coming back finds the same sound.
    CHECK(smash("HMO_4") == glass);
    CHECK(smash("HMO_8") == collapse);
}

namespace
{
    using namespace Mdk;

    constexpr int WavRate = 48000;

    // A 16-bit mono WAV of so many frames.
    void WriteWav(const std::string& path, uint frames)
    {
        std::vector<byte> wav;
        const auto text = [&](const char* id) { wav.insert(wav.end(), id, id + 4); };
        const auto number = [&](uint value, int bytes)
        {
            for (int i = 0; i < bytes; i++)
            {
                wav.push_back(static_cast<byte>(value >> (8 * i)));
            }
        };
        text("RIFF"), number(36 + frames * 2, 4), text("WAVE");
        text("fmt "), number(16, 4), number(1, 2), number(1, 2), number(WavRate, 4), number(WavRate * 2, 4), number(2, 2), number(16, 2);
        text("data"), number(frames * 2, 4);
        wav.resize(wav.size() + frames * 2);
        Directory::CreateDirectory(Path::GetDirectoryName(path));
        File::WriteAllBytes(path, wav);
    }
}

// A mod's sound plays in place of the level's, an arena's own under ARENA/NAME; the original's volume stays, and a
// broken file changes nothing.
DATA_TEST_CASE("ArenaSoundsTests.AModReplacesSounds")
{
    using namespace Mdk;
    using namespace std::string_literals;
    constexpr int Level = 3;
    const auto& data = *GameData::Data();
    const LevelData level(data, Level);

    const Tests::TempDir folder("mdk-sounds-");
    const auto sounds = Path::Combine(folder.Path(), "sounds");
    WriteWav(Path::Combine(sounds, "explode.wav"), 100);
    WriteWav(Path::Combine(sounds, "LEVEL3/SMASH.wav"), 200);
    WriteWav(Path::Combine(sounds, "LEVEL3/HMO_8/SMASH.wav"), 300);
    WriteWav(Path::Combine(sounds, "LEVEL4/DOOR.wav"), 400);
    File::WriteAllBytes(Path::Combine(sounds, "LASER1.wav"), std::vector<byte>{1, 2, 3});

    // Its fmt chunk ends early.
    const std::string cut = "RIFF\x14\0\0\0WAVEfmt \2\0\0\0\1\0data\2\0\0\0\0\0"s;
    File::WriteAllBytes(Path::Combine(sounds, "LASER2.wav"), std::vector<byte>(cut.begin(), cut.end()));

    // No whole frame; then A-law, not PCM.
    const std::string half = "RIFF\x25\0\0\0WAVEfmt \x10\0\0\0\1\0\1\0\x80\xbb\0\0\0\x77\1\0\2\0\x10\0data\1\0\0\0\0"s;
    File::WriteAllBytes(Path::Combine(sounds, "LASER3.wav"), std::vector<byte>(half.begin(), half.end()));
    const std::string law = "RIFF\x26\0\0\0WAVEfmt \x10\0\0\0\6\0\1\0\x40\x1f\0\0\x40\x1f\0\0\1\0\x8\0data\2\0\0\0\0\0"s;
    File::WriteAllBytes(Path::Combine(sounds, "COLLECT.wav"), std::vector<byte>(law.begin(), law.end()));

    const auto original = SoundBank::ForLevel(data, Level, level.Arenas);
    const auto bank = SoundBank::ForLevel(data, Level, level.Arenas);
    const auto mods = Game::Mods::ModSounds::Open({Game::Mods::ModFiles::Folder(folder.Path())}, Level);
    bank->Replace([mods](const std::string& name) { return mods->Find(name); });
    bank->Preload();

    CHECK(bank->Get("EXPLODE")->Sound->Frames() == 100);
    CHECK(bank->Get("EXPLODE")->Sound->SampleRate() == WavRate);
    CHECK(bank->Get("EXPLODE")->Volume == original->Get("EXPLODE")->Volume);
    for (const auto& [arena, frames] : {std::pair("HMO_3", 200), std::pair("HMO_8", 300), std::pair("HMO_10", 200)})
    {
        bank->Enter(arena);
        CHECK(bank->Get("SMASH")->Sound->Frames() == frames);
    }

    CHECK(bank->Get("DOOR")->Sound->Samples() == original->Get("DOOR")->Sound->Samples());
    CHECK(bank->Get("LASER1")->Sound->Samples() == original->Get("LASER1")->Sound->Samples());
    CHECK(bank->Get("LASER2")->Sound->Samples() == original->Get("LASER2")->Sound->Samples());
    CHECK(bank->Get("LASER3")->Sound->Samples() == original->Get("LASER3")->Sound->Samples());
    CHECK(bank->Get("COLLECT")->Sound->Samples() == original->Get("COLLECT")->Sound->Samples());
    CHECK(mods->Found().size() == 3);
}

// Together the mods' sounds hold no more than MaxBytes; the rest stay the game's.
DATA_TEST_CASE("ArenaSoundsTests.ModsSoundsHaveABudget")
{
    using Game::Mods::ModSounds;
    constexpr uint LongFrames = WavRate * 59;
    const Tests::TempDir folder("mdk-sounds-");
    const auto count = static_cast<int>(ModSounds::MaxBytes / (LongFrames * sizeof(float)));
    for (int i = 0; i <= count; i++)
    {
        WriteWav(Path::Combine(folder.Path(), "sounds/S" + std::to_string(i) + ".wav"), LongFrames);
    }

    const auto mods = ModSounds::Open({Game::Mods::ModFiles::Folder(folder.Path())}, 3);
    for (int i = 0; i < count; i++)
    {
        CHECK(mods->Find("S" + std::to_string(i)).has_value());
    }

    CHECK_FALSE(mods->Find("S" + std::to_string(count)).has_value());
}
