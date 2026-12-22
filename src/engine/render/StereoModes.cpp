#include "engine/render/Renderer.h"

#include "core/DotNet.h"

namespace Mdk::Engine::Render
{
    bool StereoModes::TryParse(const std::string& name, Stereo& stereo)
    {
        const auto key = Str::Replace(Str::Replace(Str::ToLower(Str::Trim(name)), "_", ""), " ", "");
        if (key == "off")
        {
            stereo = Stereo::Off;
            return true;
        }

        if (key == "sbs" || key == "sidebyside")
        {
            stereo = Stereo::Sbs;
            return true;
        }

        if (key == "sbsfull" || key == "sidebysidefull")
        {
            stereo = Stereo::SbsFull;
            return true;
        }

        if (key == "cross" || key == "crossview")
        {
            stereo = Stereo::CrossView;
            return true;
        }

        if (key == "int" || key == "interlaced")
        {
            stereo = Stereo::Interlaced;
            return true;
        }

        if (key == "intr" || key == "interlacedreversed" || key == "interlacedreverse")
        {
            stereo = Stereo::InterlacedReversed;
            return true;
        }

        if (key == "tab" || key == "topandbottom" || key == "overunder")
        {
            stereo = Stereo::Tab;
            return true;
        }

        if (key == "tabr" || key == "tabreversed" || key == "topandbottomreversed" || key == "topandbottomreverse" || key == "overunderreversed")
        {
            stereo = Stereo::TabReversed;
            return true;
        }

        if (key == "vr" || key == "vrviewer" || key == "vrviewerphone")
        {
            stereo = Stereo::Vr;
            return true;
        }

        stereo = Stereo::Off;
        return false;
    }
}
