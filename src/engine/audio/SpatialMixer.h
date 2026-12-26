#pragma once

#include <memory>
#include <span>
#include <unordered_map>
#include <vector>

#include "core/Numerics.h"
#include "retroeng/audio/voice_stealing.h"

namespace retroeng::audio
{
    class Mixer;
    class Sound;
}

namespace Mdk::Engine::Audio
{
    class Sound;

    // How sounds with a place are heard: panned left and right (the original), as ears hear them in
    // headphones (delay, head shadow, height), or by two speakers (what is behind sounds duller).
    enum class Spatial { Pan, Headphones, Speakers };

    // Voices with a place through RetroEng's mixer, for Spatial's other two; distance and Doppler are
    // the caller's. Ids are the caller's too.
    //   sound ──gain, pitch──► place around the ears ──► left, right ──► added to the caller's mix
    class SpatialMixer
    {
    public:
        // How a voice sounds now: its place is from the ears, x right, y up, z ahead (units).
        struct Heard
        {
            float Gain = 0.f;
            float Pitch = 1.f;
            Vector3 Place;
        };

        explicit SpatialMixer(int sampleRate);
        ~SpatialMixer();
        SpatialMixer(const SpatialMixer&) = delete;
        SpatialMixer& operator=(const SpatialMixer&) = delete;

        void SetMode(Spatial mode);

        // Starts a voice this far (seconds) into its sound.
        void Start(int id, const std::shared_ptr<Sound>& sound, double seconds, const Heard& heard);

        void Set(int id, const Heard& heard);

        // Stops a voice; how far into its sound it was (seconds).
        double Stop(int id);

        void StopAll();

        bool Has(int id) const { return _voices.contains(id); }

        // Whether a voice of Start's still sounds.
        bool IsPlaying(int id) const;

        // Adds stereo samples to a mix.
        void AddTo(std::span<float> mix);

    private:
        // Nearer than this (units) a sound has no direction: on the camera it would jump about.
        static constexpr float NoDirection = 4.f;
        // The caller's gain has the distance in it already: none is lost up to here.
        static constexpr float FullTo = 1.0e6f;

        // The engine's copy of a sound, made once.
        struct Copy
        {
            std::weak_ptr<Sound> Of;
            std::shared_ptr<const retroeng::audio::Sound> Sound;
        };

        std::shared_ptr<const retroeng::audio::Sound> CopyOf(const std::shared_ptr<Sound>& sound);

        std::unique_ptr<retroeng::audio::Mixer> _mixer;
        std::unordered_map<int, retroeng::audio::VoiceHandle> _voices;
        std::unordered_map<const Sound*, Copy> _copies;
        std::vector<float> _block;
        // The mode's loudness, made up for.
        float _loss = 1.f;
    };
}
