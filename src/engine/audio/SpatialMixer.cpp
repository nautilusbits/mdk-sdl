#include "engine/audio/SpatialMixer.h"

#include <algorithm>

#include "engine/audio/AudioDevice.h"
#include "retroeng/audio/mixer.h"

namespace Mdk::Engine::Audio
{
    namespace Retro = retroeng::audio;

    namespace
    {
        // The original pans hard: a source 30 degrees aside is all but in one ear. Depth counts for this
        // much, so that sounds spread as wide.
        constexpr float Depth = 0.5f;
        // The engine dulls what is behind; raised by this much of its depth, a sound there stays clear.
        constexpr float Lift = 0.6f;
        // What the engine's ears and speakers take from a sound straight ahead, given back.
        constexpr float EarsLoss = 1.6f;
        constexpr float SpeakersLoss = 1.414f;

        // Walls take the highs of an echo first (0 bright, 1 dark).
        constexpr float WallDamping = 0.4f;
        // How much of a sound its room gets.
        constexpr float RoomSend = 1.f;

        // The engine's listener stays at the origin looking down -Z with Y up.
        retroeng::Vec3 Ahead(Vector3 place) { return {place.X, place.Y, -place.Z}; }
    }

    // The distance is kept.
    Vector3 SpatialMixer::Around(Vector3 place) const
    {
        if (_mode == Spatial::Pan)
        {
            return place;
        }

        const auto depth = place.Z * Depth;
        const auto to = Vector3(place.X, place.Y + Lift * std::max(-depth, 0.f), depth);
        const auto length = to.Length();
        return length > 0.f ? to * (place.Length() / length) : place;
    }

    SpatialMixer::SpatialMixer(int sampleRate) : _mixer(std::make_unique<Retro::Mixer>(sampleRate))
    {
        const auto ears = Retro::Listener::at_origin();
        _mixer->set_listener(ears.position, ears.forward, ears.up);
    }

    SpatialMixer::~SpatialMixer() = default;

    void SpatialMixer::SetMode(Spatial mode)
    {
        _mode = mode;
        switch (mode)
        {
            case Spatial::Pan:
                _loss = 1.f;
                _mixer->set_spatializer(Retro::Spatializer::Pan);
                break;
            case Spatial::Headphones:
                _loss = EarsLoss;
                _mixer->set_spatializer(Retro::Spatializer::Binaural);
                break;
            case Spatial::Speakers:
                _loss = SpeakersLoss;
                _mixer->set_spatializer(Retro::Spatializer::Speakers);
                break;
        }
    }

    void SpatialMixer::SetRoom(const std::optional<RoomSound>& room)
    {
        if (room == _room)
        {
            return;
        }

        // Voices send to the room from their start on; the engine glides from one room to the next.
        _room = room;
        const auto now = room.value_or(RoomSound());
        _mixer->set_reverb({now.Decay, WallDamping, now.Level, now.Delay});
    }

    std::shared_ptr<const Retro::Sound> SpatialMixer::CopyOf(const std::shared_ptr<Sound>& sound)
    {
        auto& copy = _copies[sound.get()];
        // A new sound may have a freed one's address.
        if (copy.Of.lock() != sound)
        {
            const auto looping = sound->Looping() == Looping::Forever ? Retro::Looping::Forever : Retro::Looping::Once;
            copy = Copy{sound, std::make_shared<const Retro::Sound>(sound->Samples(), sound->Channels(), sound->SampleRate(), looping)};
        }

        return copy.Sound;
    }

    void SpatialMixer::Start(int id, const std::shared_ptr<Sound>& sound, double seconds, const Heard& heard)
    {
        const auto copy = CopyOf(sound);
        if (!heard.Place)
        {
            const auto voice = _mixer->play(copy, heard.Gain, heard.Pan, heard.Pitch);
            _mixer->set_reverb_send(voice, RoomSend);
            _mixer->seek(voice, seconds);
            _voices[id] = voice;
            return;
        }

        Retro::Emitter3D emitter;
        emitter.position = Ahead(Around(*heard.Place));
        emitter.min_distance = FullTo;
        emitter.max_distance = 2.f * FullTo;
        emitter.rolloff = Retro::Rolloff::Linear;
        emitter.volume = heard.Gain * _loss;
        emitter.pitch = heard.Pitch;
        emitter.radius = _mode == Spatial::Pan ? 0.f : NoDirection;
        emitter.reverb_send = RoomSend;
        emitter.loop = sound->Looping() == Looping::Forever ? Retro::Looping::Forever : Retro::Looping::Once;

        const auto voice = _mixer->play(copy, emitter);
        _mixer->seek(voice, seconds);
        _voices[id] = voice;
    }

    void SpatialMixer::Set(int id, const Heard& heard)
    {
        const auto voice = _voices.at(id);
        _mixer->set_pitch(voice, heard.Pitch);
        if (!heard.Place)
        {
            _mixer->set_volume(voice, heard.Gain);
            _mixer->set_pan(voice, heard.Pan);
            return;
        }

        _mixer->set_volume(voice, heard.Gain * _loss);
        _mixer->set_emitter_position(voice, Ahead(Around(*heard.Place)));
    }

    double SpatialMixer::Stop(int id)
    {
        const auto found = _voices.find(id);
        if (found == _voices.end())
        {
            return 0.;
        }

        const auto seconds = _mixer->playback_time(found->second);
        _mixer->stop(found->second);
        _voices.erase(found);
        return seconds;
    }

    void SpatialMixer::StopAll()
    {
        _mixer->stop_all();
        _voices.clear();

        // A level's sounds go with it.
        std::erase_if(_copies, [](const auto& c) { return c.second.Of.expired(); });
    }

    bool SpatialMixer::IsPlaying(int id) const
    {
        const auto found = _voices.find(id);
        return found != _voices.end() && _mixer->is_playing(found->second);
    }

    void SpatialMixer::AddTo(std::span<float> mix)
    {
        _block.resize(mix.size());
        _mixer->mix(_block.data(), _block.size());
        for (size_t i = 0; i < mix.size(); i++)
        {
            mix[i] += _block[i];
        }
    }
}
