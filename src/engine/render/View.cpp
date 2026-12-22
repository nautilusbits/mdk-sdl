#include "engine/render/Renderer.h"

namespace Mdk::Engine::Render
{
    Matrix4x4 ViewCamera::SkyDirections() const
    {
        const auto forward = Vector3::Normalize(Forward);
        const auto right = Vector3::Normalize(Vector3::Cross(forward, Up));
        const auto up = Vector3::Cross(right, forward);
        const auto across = right / Projection.M11;
        const auto upwards = up / Projection.M22;
        const auto centre = forward + right * (Projection.M31 / Projection.M11) + up * (Projection.M32 / Projection.M22);
        return Matrix4x4(
            across.X, across.Y, across.Z, 0.0f,
            upwards.X, upwards.Y, upwards.Z, 0.0f,
            centre.X, centre.Y, centre.Z, 0.0f,
            0.0f, 0.0f, 0.0f, 1.0f);
    }

    View View::Eye(float side, float separation, float convergence) const
    {
        if (!Camera.has_value() || side == 0.0f)
        {
            return *this;
        }

        const auto& camera = *Camera;
        const auto right = Vector3::Normalize(Vector3::Cross(camera.Forward, camera.Up));
        const auto position = Position + right * (side * separation * 0.5f);
        const auto view = Matrix4x4::CreateLookAt(position, position + camera.Forward, camera.Up);
        auto projection = camera.Projection;
        if (convergence > 0.0f)
        {
            // Shifts the frustum sideways so the eyes' rays meet at the convergence distance
            // (the same off-centre projection the scope uses).
            const auto shift = -side * separation * camera.Near / (2.0f * convergence);
            projection.M31 += shift * projection.M11 / camera.Near;
        }

        // The sky's rays follow the eye's frustum too: its panorama stays at infinity (the eyes'
        // directions at a pixel differ as a camera axis' would, not as a finite surface's).
        const auto rotation = Matrix4x4::CreateLookAt(Vector3::Zero(), camera.Forward, camera.Up);
        Matrix4x4 clipToDirection;
        Matrix4x4::Invert(rotation * projection, clipToDirection);
        return View{view * projection, clipToDirection, position, camera};
    }
}
