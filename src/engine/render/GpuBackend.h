#pragma once

#include "engine/platform/Display.h"

#include <optional>
#include <string>
#include <vector>

namespace Mdk::Engine::Render
{
    // SDL_GPU's driver: chosen by SDL (Auto) or asked for (Options, Display; --gpu).
    enum class GpuBackend { Auto, Direct3D12, Vulkan, Metal };

    // The backends per OS and their SDL names. One that fails (or isn't on the OS) falls back
    // to SDL's choice.
    //   Windows: Direct3D 12, Vulkan   Linux: Vulkan   macOS: Metal   Android: Vulkan only
    struct GpuBackends
    {
        static std::vector<GpuBackend> On(Platform::Os os);

        // The backend asked for if the OS has it, else the OS's first.
        static GpuBackend Resolve(GpuBackend wanted, Platform::Os os);

        // --gpu's names: d3d12 (or direct3d12), vulkan, metal, auto; null if none.
        static std::optional<GpuBackend> Parse(const std::string& text);

        static std::string Name(GpuBackend backend);
    };

    // How frames meet the display's refresh: VSync on (SDL_GPU_PRESENTMODE_VSYNC), off
    // (IMMEDIATE: may tear) or adaptive (MAILBOX: no tearing, no waiting; the newest frame shows).
    enum class VSync { On, Off, Adaptive };

    class PresentModes
    {
    public:
        // SDL's name of a mode, without its prefix.
        static std::string Name(VSync mode);
    };

    // The GPU device: its backend, name and driver version (empty when SDL doesn't tell).
    struct GpuInfo
    {
        GpuBackend Backend = GpuBackend::Auto;
        std::string Device;
        std::string DriverVersion;

        bool operator==(const GpuInfo&) const = default;
    };
}
