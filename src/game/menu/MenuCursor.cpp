#include "game/menu/MenuCursor.h"

#include <algorithm>
#include <array>

#include "engine/platform/Window.h"
#include "formats/BinReader.h"
#include "formats/Fti.h"
#include "formats/Palette.h"
#include "formats/SpriteAnimation.h"
#include "formats/Texture.h"
#include "game/menu/Ui.h"
#include "game/mods/ModImages.h"

namespace Mdk::Game::Menu
{
    void MenuCursor::Apply(Ui& ui)
    {
        auto [width, height] = ui.Window().Size();
        auto scale = Math::Max(ToInt(MathF::Min(width / ScreenView::Size.X, height / ScreenView::Size.Y)), 1);
        if (auto image = Build(*ui.Fti, scale))
        {
            if (const auto picture = Picture(ui))
            {
                image = Fit(*picture, *image);
            }

            ui.Window().SetCursor(image->Rgba, image->Width, image->Height, image->HotX, image->HotY);
        }
    }

    std::optional<Formats::Png::Image> MenuCursor::Picture(Ui& ui)
    {
        const auto mods = ui.CanvasMods();
        if (mods == nullptr)
        {
            return std::nullopt;
        }

        // Named only: the sprite is no texture to be told by its pixels.
        auto image = mods->Image(Sprite, Formats::Texture{}, Formats::Palette{});
        mods->Trim();
        return image ? std::optional(Formats::Png::Image{image->Width, image->Height, std::move(image->Rgba)}) : std::nullopt;
    }

    MenuCursor::Image MenuCursor::Fit(const Formats::Png::Image& picture, const Image& original)
    {
        Image fitted{std::vector<byte>(original.Rgba.size()), original.Width, original.Height, original.HotX, original.HotY};
        for (auto y = 0; y < fitted.Height; y++)
        {
            // The picture's pixels under this one, at least one.
            const auto top = y * picture.Height / fitted.Height;
            const auto bottom = Math::Max((y + 1) * picture.Height / fitted.Height, top + 1);
            for (auto x = 0; x < fitted.Width; x++)
            {
                const auto left = x * picture.Width / fitted.Width;
                const auto right = Math::Max((x + 1) * picture.Width / fitted.Width, left + 1);
                std::array<long long, Channels> sum{};
                for (auto py = top; py < bottom; py++)
                {
                    for (auto px = left; px < right; px++)
                    {
                        for (auto c = 0; c < Channels; c++)
                        {
                            sum[c] += picture.Rgba[(py * picture.Width + px) * Channels + c];
                        }
                    }
                }

                const auto alpha = sum[Channels - 1];
                if (alpha == 0)
                {
                    continue;
                }

                // The window wants straight alpha.
                const auto at = (y * fitted.Width + x) * Channels;
                for (auto c = 0; c < Channels - 1; c++)
                {
                    fitted.Rgba[at + c] = static_cast<byte>(Math::Min(sum[c] * Opaque / alpha, static_cast<long long>(Opaque)));
                }

                fitted.Rgba[at + Channels - 1] = static_cast<byte>(alpha / ((bottom - top) * (right - left)));
            }
        }

        return fitted;
    }

    std::optional<MenuCursor::Image> MenuCursor::Build(const Formats::Fti& fti, int scale)
    {
        if (!fti.Has(Sprite))
        {
            return std::nullopt;
        }

        auto animation = Formats::SpriteAnimation::Parse(Sprite, Formats::Share(fti.GetBytes(Sprite)), SpriteOffset);
        if (animation->FrameCount() < 1)
        {
            return std::nullopt;
        }

        auto frame = animation->GetFrame(0);
        auto palette = Formats::Palette::FromRgb(fti.GetBytes("SYS_PAL"))->Rgba;
        auto w = frame.Image->Width * scale;
        auto h = frame.Image->Height * scale;
        std::vector<byte> rgba(static_cast<size_t>(w * h * Channels));
        for (auto y = 0; y < h; y++)
        {
            for (auto x = 0; x < w; x++)
            {
                auto index = frame.Image->Indices[y / scale * frame.Image->Width + x / scale];
                if (index == 0)
                {
                    continue;
                }

                auto at = (y * w + x) * Channels;
                std::copy_n(palette.begin() + index * Channels, Channels - 1, rgba.begin() + at);
                rgba[at + Channels - 1] = Opaque;
            }
        }

        return Image{rgba, w, h, Math::Clamp(frame.HotspotX * scale, 0, w - 1), Math::Clamp(frame.HotspotY * scale, 0, h - 1)};
    }
}
