#include "formats/Font.h"

#include "formats/BinReader.h"

namespace Mdk::Formats
{
    std::shared_ptr<Font> Font::Parse(std::span<const byte> data, int spaceWidth)
    {
        auto font = std::shared_ptr<Font>(new Font(spaceWidth));
        for (auto c = 0; c < CharacterCount; c++)
        {
            auto offset = static_cast<int>(Bin::U32(data, c * 4));
            if (offset == 0)
            {
                continue;
            }

            // The offset comes straight from the file and is used to index the span
            // unchecked below. A crafted or truncated font gives an offset past the
            // end (or, via the int cast of a value >= 2^31, a negative one). Reject
            // any glyph header that does not fit, as the C# would throw on.
            if (offset < 0 || static_cast<size_t>(offset) + 3 > data.size())
            {
                continue;
            }

            int ascent = static_cast<sbyte>(data[offset]);
            int descent = static_cast<sbyte>(data[offset + 1]);
            int width = data[offset + 2];
            auto size = (ascent + descent + 1) * width;
            if (size < 0 || static_cast<size_t>(offset) + 3 + static_cast<size_t>(size) > data.size())
            {
                continue;
            }
            font->Glyphs[c] = Glyph{ascent, descent, width, Bin::Slice(data, offset + 3, size)};
        }

        return font;
    }

    int Font::Width(std::span<const byte> text) const
    {
        auto width = 0;
        for (auto c : text)
        {
            width += Glyphs[c] ? Glyphs[c]->Width : _spaceWidth;
        }

        return width;
    }
}
