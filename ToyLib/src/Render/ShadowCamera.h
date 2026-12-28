#pragma once

#include "Render/FrameQueue.h"
#include "Render/LightingManager.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace toy {

//=============================================================================
// ShadowCamera
//  近距離と遠距離でライトの視点を共有する。遠距離側は平行投影の幅と高さをそれぞれ 4 倍にする。
//=============================================================================
struct ShadowCamera
{
    float width;
    float height;
    float nearPlane;
    float farPlane;
    float lightDistance;

    // 指定時は近距離カスケードのテクセル単位でビューの原点を揃える。
    int snapWidth{};
    int snapHeight{};

    std::array<Matrix4, kShadowCascadeCountMax> Build(const Vector3& cameraPosition,
                                                     const Vector3& cameraForward,
                                                     const Vector3& lightDirection) const
    {
        const Vector3 center = cameraPosition + cameraForward * 30.0f;
        const Vector3 eye = center - lightDirection * lightDistance;
        Matrix4 view = Matrix4::CreateLookAt(eye, center, Vector3::UnitY);
        if (snapWidth > 0 && snapHeight > 0)
        {
            const float dx = width / static_cast<float>(snapWidth);
            const float dy = height / static_cast<float>(snapHeight);
            Vector3 origin = view.GetTranslation();
            origin.x = std::floor(origin.x / dx) * dx;
            origin.y = std::floor(origin.y / dy) * dy;
            view.SetTranslation(origin);
        }

        static_assert(kShadowCascadeCountMax == 2);
        return {
            view * Matrix4::CreateOrtho(width, height, nearPlane, farPlane),
            view * Matrix4::CreateOrtho(width * 4.0f, height * 4.0f, nearPlane, farPlane)
        };
    }
};

// SceneUBO と同じ選別順で割り当てる。真下・真上を照らす場合は Z 軸を上にする。
inline int BuildSpotShadows(const SceneLightData& lights, std::array<int, kSpotShadowCount>& indices,
                            std::array<Matrix4, kSpotShadowCount>& matrices)
{
    indices.fill(0);
    int count = 0;
    for (int i = 0; i < lights.numPointLights && count < kSpotShadowCount; ++i)
    {
        const auto& spot = lights.pointLights[i];
        if (!(spot.shadowHalfAngle > 0.f))
        {
            continue;
        }
        const auto dir = spot.direction;
        if (!(dir.LengthSq() > .5f))
        {
            continue;
        }
        const auto pos = spot.position;
        const auto up = std::abs(dir.y) > .99f ? Vector3::UnitZ : Vector3::UnitY;
        const float radius = spot.radius;
        const float angle = std::clamp(spot.shadowHalfAngle, .1f, 89.5f);
        const auto projection = Matrix4::CreatePerspectiveFOV(Math::ToRadians(2.f * angle), 1.f, 1.f,
                                                              std::min(.2f, radius * .02f), radius);
        matrices[count] = Matrix4::CreateLookAt(pos, pos + dir, up) * projection;
        indices[count++] = i + 1;
    }
    return count;
}

} // namespace toy
