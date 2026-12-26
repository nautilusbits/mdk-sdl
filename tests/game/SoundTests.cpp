#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include <doctest.h>

#include "Asserts.h"
#include "core/Numerics.h"
#include "engine/audio/AudioDevice.h"
#include "formats/Bni.h"
#include "formats/Cmi.h"
#include "game/audio/RoomEcho.h"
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

// 3D sound: a voice with a place goes through the engine's mixer, one without never does.
namespace
{
    // What a hum sounds like, left and right (the sums of squares), as start plays it.
    std::pair<double, double> HeardFrom(const std::function<void(AudioDevice&, std::shared_ptr<Sound>)>& start, Spatial mode)
    {
        const std::string path = "sound_3d_test.wav";
        {
            AudioDevice device(Output::Muted);
            device.Surround = mode;
            std::vector<float> hum(Rate);
            for (size_t i = 0; i < hum.size(); i++)
            {
                hum[i] = 0.3f * std::sin(static_cast<float>(i) * 0.35f);
            }

            start(device, std::make_shared<Sound>(std::move(hum), 1, Rate, Looping::Forever));
            device.Record(path);
            device.Update(0.5f);
        }

        constexpr int HeaderFloats = 11;
        std::ifstream file(path, std::ios::binary);
        std::vector<float> samples(Rate + HeaderFloats);
        file.read(reinterpret_cast<char*>(samples.data()), static_cast<std::streamsize>(samples.size() * sizeof(float)));
        file.close();
        std::remove(path.c_str());

        auto heard = std::pair{0., 0.};
        for (size_t i = HeaderFloats; i + 1 < samples.size(); i += 2)
        {
            heard.first += samples[i] * samples[i];
            heard.second += samples[i + 1] * samples[i + 1];
        }

        return heard;
    }

    // At a place from the ears.
    std::pair<double, double> HeardFrom(Vector3 place, Spatial mode, float pan)
    {
        return HeardFrom([&](AudioDevice& device, std::shared_ptr<Sound> hum)
        {
            device.Place(device.Play(std::move(hum), 1.f), 1.f, 1.f, pan, place);
        }, mode);
    }
}

TEST_CASE("SoundTests.HearsSoundsAroundThePlayer")
{
    const Vector3 right(50.f, 0.f, 0.f);
    const Vector3 ahead(0.f, 0.f, 50.f);
    const Vector3 behind(0.f, 0.f, -50.f);
    for (const auto mode : {Spatial::Headphones, Spatial::Speakers})
    {
        CAPTURE(static_cast<int>(mode));
        const auto side = HeardFrom(right, mode, 1.f);
        CHECK(side.second > side.first * 1.5);

        const auto middle = HeardFrom(ahead, mode, 0.f);
        CHECK(middle.first > 0.);
        CHECK(middle.first == doctest::Approx(middle.second).epsilon(0.02));

        // Panning couldn't tell these two.
        CHECK(HeardFrom(behind, mode, 0.f).first < middle.first * 0.95);
    }

    // The far ear still hears: panned, it's all but deaf.
    CHECK(HeardFrom(right, Spatial::Headphones, 1.f).first > HeardFrom(right, Spatial::Pan, 1.f).first * 10.);
    CHECK(HeardFrom(ahead, Spatial::Pan, 0.f).first == doctest::Approx(HeardFrom(behind, Spatial::Pan, 0.f).first));
}

// Noise as the game's sounds are (11 kHz): 3D sound is neither quieter than the original's in front, nor
// narrow, nor behind a wall when it comes from behind.
TEST_CASE("SoundTests.KeepsSoundsAroundLoudAndClear")
{
    const auto noise = [](Vector3 place, Spatial mode, float pan)
    {
        return HeardFrom([&](AudioDevice& device, const std::shared_ptr<Sound>&)
        {
            constexpr int GameRate = 11025;
            std::minstd_rand random;
            std::uniform_real_distribution<float> loud(-0.2f, 0.2f);
            std::vector<float> samples(GameRate);
            std::generate(samples.begin(), samples.end(), [&] { return loud(random); });
            device.Place(device.Play(std::make_shared<Sound>(std::move(samples), 1, GameRate, Looping::Forever), 1.f), 1.f, 1.f, pan, place);
        }, mode);
    };
    const auto db = [](double to, double from) { return 10. * std::log10(to / from); };
    const auto panned = noise(Vector3(0.f, 0.f, 50.f), Spatial::Pan, 0.f);
    for (const auto mode : {Spatial::Headphones, Spatial::Speakers})
    {
        CAPTURE(static_cast<int>(mode));
        const auto ahead = noise(Vector3(0.f, 0.f, 50.f), mode, 0.f);
        const auto behind = noise(Vector3(0.f, 0.f, -50.f), mode, 0.f);
        const auto aside = noise(Vector3(25.f, 0.f, 43.3f), mode, 0.5f);
        MESSAGE("ahead ", db(ahead.first, panned.first), " behind ", db(behind.first, ahead.first), " 30 degrees aside ", db(aside.second, aside.first));
        CHECK(std::abs(db(ahead.first, panned.first)) < 1.5);
        CHECK(db(behind.first, ahead.first) > -3.);
        CHECK(db(aside.second, aside.first) > 6.);
    }
}

// Switched while sounds play: they go on, a one-shot still ends, and Stop ends either.
TEST_CASE("SoundTests.SwitchesTheKindOf3DSoundWhilePlaying")
{
    AudioDevice device(Output::Muted);
    const auto once = device.Play(Tone(1.f, Looping::Once), 1.f);
    const auto loop = device.Play(Tone(0.1f, Looping::Forever), 1.f);
    device.Place(once, 1.f, 1.f, 0.f, Vector3(0.f, 0.f, 9.f));
    device.Place(loop, 1.f, 1.f, 0.f, Vector3(0.f, 0.f, 9.f));
    for (const auto mode : {Spatial::Pan, Spatial::Headphones, Spatial::Speakers, Spatial::Pan})
    {
        device.Surround = mode;
        device.Update(0.2f);
        CHECK(device.IsPlaying(once));
        CHECK(device.IsPlaying(loop));
    }

    // 0.8 s are over: it went on from where it was.
    device.Surround = Spatial::Headphones;
    device.Update(0.3f);
    device.Update(0.1f);
    CHECK_FALSE(device.IsPlaying(once));
    CHECK(device.IsPlaying(loop));

    device.Stop(loop);
    CHECK_FALSE(device.IsPlaying(loop));
    device.StopAll();
}

// A room answers every effect, with a place or without, and goes on after the sound; music and no room don't.
TEST_CASE("SoundTests.RoomsEchoAfterTheSound")
{
    const auto after = [](Bus bus, std::optional<Vector3> place, std::optional<RoomSound> room)
    {
        const std::string path = "sound_echo_test.wav";
        constexpr float Click = 0.1f;
        {
            AudioDevice device(Output::Muted);
            device.Echo = room;
            std::vector<float> hum(static_cast<size_t>(Rate * Click), 0.f);
            for (size_t i = 0; i < hum.size(); i++)
            {
                hum[i] = 0.3f * std::sin(static_cast<float>(i) * 0.35f);
            }

            const auto voice = device.Play(std::make_shared<Sound>(std::move(hum), 1, Rate, Looping::Once), 1.f, 1.f, 0.f, bus);
            if (place)
            {
                device.Place(voice, 1.f, 1.f, 0.f, *place);
            }

            device.Update(0.2f);
            device.Record(path);
            device.Update(0.2f);
        }

        constexpr int HeaderBytes = 44;
        std::ifstream file(path, std::ios::binary);
        file.seekg(HeaderBytes);
        auto heard = 0.;
        for (float sample = 0.f; file.read(reinterpret_cast<char*>(&sample), sizeof(sample));)
        {
            heard += sample * sample;
        }

        file.close();
        std::remove(path.c_str());
        return heard;
    };

    const RoomSound hall{.Decay = 2.f, .Level = 0.5f, .Delay = 0.03f};
    CHECK(after(Bus::Effects, std::nullopt, hall) > 0.01);
    CHECK(after(Bus::Effects, Vector3(5.f, 0.f, 9.f), hall) > 0.01);
    CHECK(after(Bus::Music, std::nullopt, hall) == 0.);
    CHECK(after(Bus::Effects, std::nullopt, std::nullopt) == 0.);
}

// A hall echoes longer and later than a corridor; the open hardly at all.
TEST_CASE("SoundTests.HallsEchoLongerThanCorridors")
{
    using Mdk::Game::Audio::RoomEcho;
    const auto listen = [](float wall, bool sky)
    {
        RoomEcho echo;
        echo.Listen(Vector3::Zero(), 1.f, [&](Vector3, Vector3 to) -> std::optional<Vector3>
        {
            return sky && to.Z >= 0.f ? std::nullopt : std::optional(Vector3::Normalize(to) * wall);
        });
        return echo.Room();
    };

    const auto corridor = listen(6.f, false);
    const auto hall = listen(100.f, false);
    CHECK(hall.Decay > corridor.Decay * 3.f);
    CHECK(hall.Delay > corridor.Delay);
    CHECK(corridor.Decay < 0.7f);
    CHECK(listen(100.f, true).Level < hall.Level * 0.2f);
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
    device.Surround = Spatial::Headphones;
    auto sound = Tone(1.f, Looping::Forever);
    const std::weak_ptr<Sound> kept = sound;
    device.Place(device.Play(std::move(sound), 1.f), 1.f, 1.f, 0.f, Vector3(0.f, 0.f, 9.f));
    device.Update(0.1f);
    device.StopAll();
    CHECK(kept.expired());
}

// The whole way from a level's place to the ears: a sound left of the listener is louder on the left.
TEST_CASE("SoundTests.TurnsPlacesToTheListener")
{
    for (const auto mode : {Spatial::Pan, Spatial::Headphones, Spatial::Speakers})
    {
        CAPTURE(static_cast<int>(mode));
        const auto heard = HeardFrom([](AudioDevice& device, std::shared_ptr<Sound> hum)
        {
            // Looking down -X, right is +Y.
            auto mixer = MixerOf(device, SoundMixer::Entry{std::move(hum), SoundMixer::FullVolume});
            mixer->ListenerForward = -Vector3::UnitX();
            mixer->ListenerRight = Vector3::UnitY();
            mixer->PlayAt("A", Vector3(0.f, -15.f, 0.f));
        }, mode);
        CHECK(heard.first > heard.second * 1.5);
    }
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
