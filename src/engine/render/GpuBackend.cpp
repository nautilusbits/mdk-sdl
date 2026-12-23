#include "engine/render/GpuBackend.h"

#include "core/DotNet.h"

#include <algorithm>

namespace Mdk::Engine::Render
{
    std::vector<GpuBackend> GpuBackends::On(Platform::Os os)
    {
        switch (os)
        {
        case Platform::Os::Windows:
            return {GpuBackend::Auto, GpuBackend::Direct3D12, GpuBackend::Vulkan};
        case Platform::Os::MacOs:
            return {GpuBackend::Auto, GpuBackend::Metal};
        case Platform::Os::Android:
            return {GpuBackend::Vulkan};
        default:
            return {GpuBackend::Auto, GpuBackend::Vulkan};
        }
    }

    GpuBackend GpuBackends::Resolve(GpuBackend wanted, Platform::Os os)
    {
        const auto backends = On(os);
        return std::find(backends.begin(), backends.end(), wanted) != backends.end() ? wanted : backends[0];
    }

    std::optional<GpuBackend> GpuBackends::Parse(const std::string& text)
    {
        const auto lower = Str::ToLower(text);
        if (lower == "d3d12" || lower == "direct3d12")
        {
            return GpuBackend::Direct3D12;
        }

        if (lower == "vulkan")
        {
            return GpuBackend::Vulkan;
        }

        if (lower == "metal")
        {
            return GpuBackend::Metal;
        }

        if (lower == "auto")
        {
            return GpuBackend::Auto;
        }

        return std::nullopt;
    }

    std::string GpuBackends::Name(GpuBackend backend)
    {
        // backend.ToString() for the others.
        switch (backend)
        {
        case GpuBackend::Direct3D12:
            return "Direct3D 12";
        case GpuBackend::Vulkan:
            return "Vulkan";
        case GpuBackend::Metal:
            return "Metal";
        default:
            return "Auto";
        }
    }

    std::string PresentModes::Name(VSync mode)
    {
        switch (mode)
        {
        case VSync::Off:
            return "IMMEDIATE";
        case VSync::Adaptive:
            return "MAILBOX";
        default:
            return "VSYNC";
        }
    }
}
