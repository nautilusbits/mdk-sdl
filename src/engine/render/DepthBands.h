#pragma once

namespace Mdk::Engine::Render
{
    // A draw's share of the depth range: the front's draws cover the back's whatever their
    // depth. The original has no depth buffer: it draws the other arena first and the camera's over
    // it (0x41df35), so the camera's arena (front) covers the other one (back; ArenaBand).
    enum class DepthBand { Front, Back };

}
