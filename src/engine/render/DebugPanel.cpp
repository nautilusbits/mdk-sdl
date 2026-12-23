#include "engine/render/DebugPanel.h"

#include <retroeng/core/debug_overlay.h>

namespace Mdk::Engine::Render
{
    std::string DebugFormat::Number(double value, int width, int decimals)
    {
        return retroeng::devtools::format_number(value, width, decimals);
    }

    std::string DebugFormat::Text(std::string_view text, int width) { return retroeng::devtools::format_text(text, width); }
}
