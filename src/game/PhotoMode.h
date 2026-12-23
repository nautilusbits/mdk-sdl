#pragma once

#include <array>
#include <optional>
#include <string>

#include "core/Numerics.h"
#include "engine/platform/Input.h"
#include "game/FreeCamera.h"

namespace Mdk::Game
{
    // Photo mode (the pause menu): the level stands still, a free camera flies around it from
    // where the game's was, without the HUD. A photo is a PNG in the user folder's photos.
    //   pause menu ──► PhotoMode ──Back──► the game goes on
    //                    └─ Take ──► photos/mdk-20261223-154500.png
    class PhotoMode
    {
    public:
        // What the player asked for this frame.
        enum class Request { None, Take, Leave };

        // Kurt can be hidden (his frames only show his back); in sniper mode he isn't drawn.
        enum class Subject { Shown, Hidden, Absent };

        PhotoMode(Vector3 position, Vector3 forward, float fieldOfView, Subject kurt);

        const FreeCamera& Camera() const { return _camera; }

        bool ShowsKurt() const { return _kurt == Subject::Shown; }

        // A frame of the camera's flight (the time of the clock: the game's stands still).
        Request Update(Engine::Platform::Input& input, float elapsed);

        // Lines naming the bound keys, or the gamepad's buttons when it was used last.
        std::array<std::string, 2> Hint(const Engine::Platform::Input& input) const;

        // The text shown instead for a while (Notify), or null.
        const std::string* Notice() const { return _noticeLeft > 0.f ? &_notice : nullptr; }
        void Notify(const std::string& text);

        // The path without its extension of a photo taken now, in a folder of the user's; a
        // second one within a second gets a number.
        static std::string PathIn(const std::string& userFolder);

        // The renderer's BMP becomes the PNG; false when either can't be read or written.
        static bool Convert(const std::string& bitmap, const std::string& png);

        static constexpr const char* Extension = ".png";
        static constexpr const char* RawExtension = ".bmp";
        // In the user folder.
        static constexpr const char* Folder = "photos";

    private:
        static constexpr float Speed = 15.f;
        static constexpr float FieldLeast = 10.f;
        static constexpr float FieldMost = 100.f;
        // The field's change: its share a second while a key is held, and per wheel notch.
        static constexpr float ZoomRate = 1.f;
        static constexpr float ZoomNotch = 0.1f;
        static constexpr float NoticeSeconds = 2.5f;

        FreeCamera _camera;
        Subject _kurt;
        std::string _notice;
        float _noticeLeft = 0;

        // "   Hide Kurt: LT" by what the key does now, or "".
        std::string KurtHint(const std::string& control) const;

        void Zoom(Engine::Platform::Input& input, float elapsed);
    };
}
