#pragma once

#include "Project.h"
#include "GearEditor/PreviewGuides.h"
#include "Engine/Developer/SensorGuide.h"
#include "Physics/BoundingVolumeComponent.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>

namespace character_designer {

inline constexpr ImU32 BodyColor = IM_COL32(87, 226, 255, 255);
inline constexpr ImU32 AttackColor = IM_COL32(255, 112, 86, 255);
inline constexpr ImU32 VisionColor = IM_COL32(114, 242, 153, 255);
inline constexpr ImU32 NearColor = IM_COL32(255, 208, 93, 255);

// プレビューのActorは原点・回転なし。Yawはメッシュの向きだけを補正する。
// 本体と攻撃はそれぞれ同じ素のメッシュ境界から計算する。
inline toy::Cube ColliderBounds(const toy::Cube& mesh, float scale, const Collider& collider)
{
    using Bounds = toy::BoundingVolumeComponent;
    auto box = Bounds::AdjustedBounds(mesh, Vector3::Zero, Vector3(scale, scale, scale));
    const auto& o = collider.offset;
    const auto& s = collider.scale;
    // Character と同じく、Offset はモデルの Scale に追従させる。
    return Bounds::AdjustedBounds(box, Vector3(o[0], o[1], o[2]) * scale, Vector3(s[0], s[1], s[2]));
}

inline float NearRadius(const CharacterDesc& c)
{
    return std::min(c.vision.distance, c.vision.nearDistance);
}

// キャラクターのマーカーをプレビュー座標に投影し、選択状態を描き分ける。
struct Guides : studio::PreviewGuides
{
    void Marker(const toy::kit::CharacterMarker& marker, bool selected) const
    {
        const auto& p = marker.position;
        const auto camera = Vector3::TransformWithPerspDiv(Vector3(p[0], p[1], p[2]), view, 1);
        if (camera.z <= 0)
        {
            return;
        }
        const auto ndc = Vector3::TransformWithPerspDiv(camera, projection, 1);
        if (!(ndc.z >= 0 && ndc.z <= 1 && std::abs(ndc.x) <= 1 && std::abs(ndc.y) <= 1))
        {
            return;
        }
        const ImVec2 center((1 + ndc.x) * size.x * .5f, (1 - ndc.y) * size.y * .5f);
        const auto color = selected ? IM_COL32(255, 210, 65, 255) : IM_COL32(70, 240, 220, 255);
        draw->AddCircle(center, 8, IM_COL32_BLACK, 0, 4);
        draw->AddCircle(center, 8, color, 0, 2);
        draw->AddCircleFilled(center, 2, color);
        draw->AddText({center.x + 13, center.y - 18}, IM_COL32_BLACK, marker.id.c_str());
        draw->AddText({center.x + 12, center.y - 19}, color, marker.id.c_str());
    }

    void Range(float radius) const
    {
        Vector3 previous(0, 0, radius);
        for (int i = 1; i <= 64; ++i)
        {
            const float angle = Math::TwoPi * i / 64.f;
            const Vector3 next(std::sin(angle) * radius, 0, std::cos(angle) * radius);
            Line(previous, next, IM_COL32(255, 140, 90, 165));
            previous = next;
        }
    }

    void Sensor(const CharacterDesc& c, bool top) const
    {
        toy::DrawSensorGuide(Math::ToRadians(c.vision.fov), c.vision.distance, NearRadius(c), top,
            [&](const Vector3& a, const Vector3& b, bool nearRange)
            {
                Line(a, b, nearRange ? NearColor : VisionColor);
            });
    }
};

} // namespace character_designer
