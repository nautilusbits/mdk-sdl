#include "engine/audio/SpatialMixer.h"

#include "engine/audio/AudioDevice.h"
#include "retroeng/audio/mixer.h"

namespace Mdk::Engine::Audio
{
    namespace Retro = retroeng::audio;

    namespace
    {
        // The engine's listener stays at the origin looking down -Z with Y up.
        retroeng::Vec3 Ahead(Vector3 place) { return {place.X, place.Y, -place.Z}; }
    }

    SpatialMixer::SpatialMixer(int sampleRate) : _mixer(std::make_unique<Retro::Mixer>(sampleRate))
    {
        const auto ears = Retro::Listener::at_origin();
        _mixer->set_listener(ears.position, ears.forward, ears.up);
    }

    SpatialMixer::~SpatialMixer() = default;

    void SpatialMixer::SetMode(Spatial mode)
    {
        _mixer->set_spatializer(mode == Spatial::Headphones ? Retro::Spatializer::Binaural : Retro::Spatializer::Speakers);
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
        Retro::Emitter3D emitter;
        emitter.position = Ahead(heard.Place);
        emitter.min_distance = FullTo;
        emitter.max_distance = 2.f * FullTo;
        emitter.rolloff = Retro::Rolloff::Linear;
        emitter.volume = heard.Gain;
        emitter.pitch = heard.Pitch;
        emitter.radius = NoDirection;
        emitter.loop = sound->Looping() == Looping::Forever ? Retro::Looping::Forever : Retro::Looping::Once;

        const auto voice = _mixer->play(CopyOf(sound), emitter);
        _mixer->seek(voice, seconds);
        _voices[id] = voice;
    }

    void SpatialMixer::Set(int id, const Heard& heard)
    {
        const auto voice = _voices.at(id);
        _mixer->set_volume(voice, heard.Gain);
        _mixer->set_pitch(voice, heard.Pitch);
        _mixer->set_emitter_position(voice, Ahead(heard.Place));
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
