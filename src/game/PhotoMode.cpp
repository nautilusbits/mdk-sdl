#include "game/PhotoMode.h"

#include <filesystem>
#include <format>

#include "core/DotNet.h"
#include "core/Files.h"
#include "engine/platform/Bitmap.h"
#include "engine/platform/GamepadMap.h"
#include "formats/Png.h"
#include "game/Angles.h"
#include "game/dev_tools/ShotName.h"

namespace Mdk::Game
{
    using Engine::Platform::Input;
    using Engine::Platform::Key;
    using Engine::Platform::MenuKey;

    PhotoMode::PhotoMode(Vector3 position, Vector3 forward, float fieldOfView, Subject kurt)
        : _kurt(kurt)
    {
        _camera.Position = position;
        _camera.Yaw = RadiansToDegrees(MathF::Atan2(forward.Y, forward.X));
        _camera.Pitch = RadiansToDegrees(MathF::Asin(Math::Clamp(forward.Z, -1.f, 1.f)));
        _camera.FieldOfView = fieldOfView;
        _camera.Speed = Speed;
    }

    PhotoMode::Request PhotoMode::Update(Input& input, float elapsed)
    {
        _noticeLeft = MathF::Max(_noticeLeft - elapsed, 0.f);
        if (input.WasPressed(MenuKey::Back))
        {
            return Request::Leave;
        }

        _camera.Update(input, elapsed);
        // A gamepad's shoulder buttons rise and sink (they pick items in play).
        auto rise = (input.IsDown(Key::ItemNext) ? 1.f : 0.f) - (input.IsDown(Key::ItemPrevious) ? 1.f : 0.f);
        _camera.Position += Vector3::UnitZ() * (rise * Speed * elapsed);
        Zoom(input, elapsed);
        input.ClearMouse();

        if (input.WasPressed(Key::Sniper) && _kurt != Subject::Absent)
        {
            _kurt = ShowsKurt() ? Subject::Hidden : Subject::Shown;
        }

        return input.WasPressed(Key::Fire) || input.WasPressed(Key::Screenshot) ? Request::Take : Request::None;
    }

    void PhotoMode::Zoom(Input& input, float elapsed)
    {
        // The scope's bindings zoom, the wheel too.
        input.Scoped = true;
        auto held = (input.IsDown(Key::ZoomOut) ? 1.f : 0.f) - (input.IsDown(Key::ZoomIn) ? 1.f : 0.f);
        auto change = held * ZoomRate * elapsed - input.ZoomWheel() * ZoomNotch;
        _camera.FieldOfView = Math::Clamp(_camera.FieldOfView * MathF::Exp(change), FieldLeast, FieldMost);
    }

    std::array<std::string, 2> PhotoMode::Hint(const Input& input) const
    {
        using Engine::Platform::PadButton;
        if (input.LastDevice() == Input::Device::Gamepad)
        {
            return {std::format("Up: {}   Down: {}   Zoom in: {}   Zoom out: {}", input.DescribePad(Key::ItemNext, PadButton::RightShoulder),
                        input.DescribePad(Key::ItemPrevious, PadButton::LeftShoulder), input.DescribePad(Key::ZoomIn), input.DescribePad(Key::ZoomOut)),
                std::format("Photo: {}{}   Back: B", input.DescribePad(Key::Fire), KurtHint(input.DescribePad(Key::Sniper)))};
        }

        return {std::format("Up: E   Down: Q   Faster: {}   Zoom: wheel", input.Describe(Key::Turbo)),
            std::format("Photo: {}{}   Back: Esc", input.DescribeMouse(Key::Fire), KurtHint(input.DescribeMouse(Key::Sniper)))};
    }

    std::string PhotoMode::KurtHint(const std::string& control) const
    {
        if (_kurt == Subject::Absent)
        {
            return "";
        }

        return std::format("   {} Kurt: {}", ShowsKurt() ? "Hide" : "Show", control);
    }

    void PhotoMode::Notify(const std::string& text)
    {
        _notice = text;
        _noticeLeft = NoticeSeconds;
    }

    std::string PhotoMode::PathIn(const std::string& userFolder)
    {
        auto folder = Path::Combine(userFolder, Folder);
        std::error_code ignored;
        std::filesystem::create_directories(std::filesystem::path(reinterpret_cast<const char8_t*>(folder.c_str())), ignored);

        auto name = DevTools::ShotName::Now();
        auto first = Path::Combine(folder, name.substr(0, name.find_last_of('.')));
        auto path = first;
        for (int i = 2; File::Exists(path + Extension); i++)
        {
            path = std::format("{}-{}", first, i);
        }

        return path;
    }

    bool PhotoMode::Convert(const std::string& bitmap, const std::string& png)
    {
        auto image = Engine::Platform::Bitmap::Load(bitmap);
        std::error_code ignored;
        std::filesystem::remove(std::filesystem::path(reinterpret_cast<const char8_t*>(bitmap.c_str())), ignored);
        if (!image.has_value())
        {
            return false;
        }

        try
        {
            File::WriteAllBytes(png, Formats::Png::Encode(image->Width, image->Height, image->Rgba, Formats::Png::Channels::Rgb));
            return true;
        }
        catch (const std::exception&)
        {
            // Not half a picture.
            std::filesystem::remove(std::filesystem::path(reinterpret_cast<const char8_t*>(png.c_str())), ignored);
            return false;
        }
    }
}
