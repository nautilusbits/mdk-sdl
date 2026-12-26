#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <doctest.h>

#include "Asserts.h"
#include "core/Numerics.h"
#include "engine/audio/AudioDevice.h"
#include "formats/Bni.h"
#include "formats/Cmi.h"
#include "game/audio/SoundMixer.h"
#include "game/collision/ArenaSpace.h"
#include "game/kurt/Kurt.h"
#include "game/level/LevelData.h"
#include "game/level/TriangleGroups.h"
#include "game/objects/MdkObject.h"
#include "game/scripts/ScriptRuntime.h"
#include "shared/GameData.h"

using namespace Mdk;
using namespace Mdk::Engine::Audio;
using namespace Mdk::Game::Audio;
using namespace Mdk::Game::Collision;
using namespace Mdk::Game::Level;
using namespace Mdk::Game::Objects;
using namespace Mdk::Game::Scripts;
using Mdk::Tests::GameData;
using KurtPlayer = Mdk::Game::Kurt::Kurt;

// The mixer's laws, on a muted device (nothing reaches the speakers).
namespace
{
    constexpr int Rate = 44100;
    // -25 dB, the floor of the volume law.
    constexpr float FloorGain = 0.05623f;

    std::shared_ptr<Sound> Tone(float seconds, Looping looping)
    {
        return std::make_shared<Sound>(std::vector<float>(static_cast<int>(Rate * seconds)), 1, Rate, looping);
    }

    // A mixer whose every name plays entry.
    std::shared_ptr<SoundMixer> MixerOf(AudioDevice& device, SoundMixer::Entry entry)
    {
        return std::make_shared<SoundMixer>(device, [entry](const std::string&) { return std::optional<SoundMixer::Entry>(entry); });
    }
}

TEST_CASE("SoundTests.VolumeIsLinearInDecibelsAndNeverSilent")
{
    CHECK_PRECISION(1.0f, SoundMixer::Gain(SoundMixer::FullVolume), 4);
    CHECK_PRECISION(FloorGain, SoundMixer::Gain(0), 4);

    // Half volume: -12.5 dB.
    CHECK_PRECISION(std::pow(10.0f, -12.5f / 20.0f), SoundMixer::Gain(SoundMixer::FullVolume / 2.0f), 3);
}

TEST_CASE("SoundTests.OneShotEndsAndLoopKeepsPlaying")
{
    AudioDevice device(Output::Muted);
    auto once = device.Play(Tone(0.1f, Looping::Once), 1.0f);
    auto loop = device.Play(Tone(0.1f, Looping::Forever), 1.0f);
    device.Update(0.2f);
    CHECK_FALSE(device.IsPlaying(once));
    CHECK(device.IsPlaying(loop));
}

// A mod's sound can be of one frame or none: a loop of one (96 kHz, over two frames a step) stays its one
// level, an empty one ends.
TEST_CASE("SoundTests.LoopsOfHardlyAnyFrames")
{
    const std::string path = "sound_loop_test.wav";
    constexpr int HighRate = 96000;
    constexpr float Level = 0.25f;
    {
        AudioDevice device(Output::Muted);
        device.Play(std::make_shared<Sound>(std::vector<float>{Level}, 1, HighRate, Looping::Forever), 1.f, 1.f, 0.f, Bus::Music);
        device.Record(path);
        device.Update(0.05f);
    }

    // After the music's filter has settled.
    constexpr int Settled = 44 + 200 * sizeof(float);
    std::ifstream file(path, std::ios::binary);
    file.seekg(Settled);
    auto off = 0;
    for (float sample = 0.f; file.read(reinterpret_cast<char*>(&sample), sizeof(sample));)
    {
        off += std::abs(sample - Level) > 0.01f;
    }

    file.close();
    std::remove(path.c_str());
    CHECK(off == 0);

    AudioDevice device(Output::Muted);
    const auto empty = device.Play(std::make_shared<Sound>(std::vector<float>{}, 1, HighRate, Looping::Forever), 1.f, 1.f, 0.f, Bus::Music);
    device.Update(0.05f);
    CHECK_FALSE(device.IsPlaying(empty));
}

// A level's sounds leave the memory with it.
TEST_CASE("SoundTests.StoppedVoicesLetTheirSoundsGo")
{
    AudioDevice device(Output::Muted);
    auto sound = Tone(1.f, Looping::Forever);
    const std::weak_ptr<Sound> kept = sound;
    device.Play(std::move(sound), 1.f);
    device.Update(0.1f);
    device.StopAll();
    CHECK(kept.expired());
}

// The whole way from a level's place to the ears: a sound left of the listener is louder on the left.
TEST_CASE("SoundTests.PansPlacesToTheListener")
{
    const std::string path = "sound_pan_test.wav";
    {
        AudioDevice device(Output::Muted);
        const auto hum = std::make_shared<Sound>(std::vector<float>(Rate, 0.3f), 1, Rate, Looping::Forever);

        // Looking down -X, right is +Y.
        const auto mixer = MixerOf(device, SoundMixer::Entry{hum, SoundMixer::FullVolume});
        mixer->ListenerRight = Vector3::UnitY();
        mixer->PlayAt("A", Vector3(0.f, -15.f, 0.f));
        device.Record(path);
        device.Update(0.1f);
    }

    constexpr int HeaderBytes = 44;
    std::ifstream file(path, std::ios::binary);
    file.seekg(HeaderBytes);
    auto left = 0.;
    auto right = 0.;
    for (float frame[2] = {}; file.read(reinterpret_cast<char*>(frame), sizeof(frame));)
    {
        left += frame[0] * frame[0];
        right += frame[1] * frame[1];
    }

    file.close();
    std::remove(path.c_str());
    CHECK(left > 0.);
    CHECK(left > right * 1.5);
}

TEST_CASE("SoundTests.OncePlaysOnlyWhenSilent")
{
    AudioDevice device(Output::Muted);
    auto mixer = MixerOf(device, SoundMixer::Entry{Tone(1.0f, Looping::Once), SoundMixer::FullVolume});
    CHECK(mixer->Play("A") != 0);
    CHECK(mixer->Play("A", SoundMixer::Start::Once) == 0);
    CHECK(mixer->Play("A", SoundMixer::Start::New) != 0);
}

TEST_CASE("SoundTests.FarSoundsFallToTheFloor")
{
    AudioDevice device(Output::Muted);
    auto mixer = MixerOf(device, SoundMixer::Entry{Tone(1.0f, Looping::Forever), SoundMixer::FullVolume});
    mixer->ListenerPosition = Vector3::Zero();
    auto near = mixer->PlayAt("A", Vector3(10.0f, 0.0f, 0.0f));
    auto far = mixer->PlayAt("A", Vector3(300.0f, 0.0f, 0.0f));
    CHECK_PRECISION(1.0f, device.GainOf(near), 3);
    CHECK_PRECISION(FloorGain, device.GainOf(far), 3);
}

// A sound following an object (play_sound flag 0x10) stops when the object is removed
// (sound_mixer.gd: its player goes with the object).
DATA_TEST_CASE("SoundTests.FollowingSoundStopsWithItsObject")
{
    constexpr int Level = 3;
    constexpr int Following = 0x10;
    auto& data = *GameData::Data();
    AudioDevice device(Output::Muted);
    auto mixer = MixerOf(device, SoundMixer::Entry{Tone(1.0f, Looping::Forever), SoundMixer::FullVolume});
    auto space = std::make_shared<ArenaSpace>();
    auto number = std::to_string(Level);
    auto kurt = std::make_shared<KurtPlayer>(*space, *mixer, [](auto) { return 1; });
    auto runtime = std::make_shared<ScriptRuntime>(std::make_shared<LevelData>(data, Level),
        Formats::Cmi::Load(data.PathOf("TRAVERSE/LEVEL" + number + "/LEVEL" + number + ".CMI")),
        Formats::Bni::Load(data.PathOf("TRAVERSE/TRAVSPRT.BNI")), space, std::make_shared<TriangleGroups>(), mixer, kurt);
    auto obj = std::make_shared<MdkObject>();
    runtime->PlaySound(*obj, "A", Following, Formats::Scripts::Operand{});
    CHECK(mixer->IsPlaying("A"));

    runtime->Remove(*obj);

    CHECK_FALSE(mixer->IsPlaying("A"));
}
