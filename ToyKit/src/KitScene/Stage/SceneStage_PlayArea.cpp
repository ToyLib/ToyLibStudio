#include "KitScene/Stage/SceneStage.h"
#include "KitScene/IScene.h"
#include "Graphics/Mesh/UnlitMeshComponent.h"
#include "KitWorld/Prefab/Prefab.h"
#include <algorithm>
#include <cmath>

namespace toy::kit {

void SceneStage::ConstrainToPlayArea(Prefab& prefab) const
{
    if (mPlayArea)
    {
        prefab.SetPositionBoundsXZ(mPlayArea->min, mPlayArea->max);
    }
}

void SceneStage::FollowBoundaryPlayer(const Prefab* player)
{
    if (mFollowPlayer && player)
    {
        UpdatePlayAreaBoundary(player->GetPosition());
    }
}

void SceneStage::CreatePlayAreaBoundary(const Vector3& color, bool followPlayer)
{
    if (!mPlayArea || !mPlayAreaBoundary.empty())
    {
        return;
    }
    mFollowPlayer = followPlayer;

    const auto& [min, max] = *mPlayArea;
    const float width = max.x - min.x;
    const float depth = max.z - min.z;
    if (!std::isfinite(width) || !std::isfinite(depth) || width <= 0.0f || depth <= 0.0f)
    {
        return;
    }

    constexpr int dashesPerSection = 4;
    constexpr float edgeInset = 0.04f;
    constexpr float stripWidth = 0.28f;
    constexpr float heightOffset = 0.08f;

    auto* actor = mScene.CreateActor<Actor>();
    const auto addEdge = [&](const Vector3& start, const Vector3& along,
                             const Vector3& inward, float length)
    {
        // 大きく拡縮した地形でも辺ごとの描画区間数を抑える。
        const float dashSpacing = std::max(2.0f, length / 2048.0f);
        const float dashLength = dashSpacing * 0.625f;
        const float sectionLength = dashesPerSection * dashSpacing;
        for (float offset = 0.0f; offset < length; offset += sectionLength)
        {
            const float end = std::min(offset + sectionLength, length);
            std::vector<Vector3> triangles;
            for (float dash = offset; dash < end; dash += dashSpacing)
            {
                const auto a = start + along * (dash + std::min(0.25f, (end - dash) * 0.25f))
                                     + inward * edgeInset;
                const auto b = start + along * std::min(dash + 0.25f + dashLength, end)
                                     + inward * edgeInset;
                const auto strip = inward * stripWidth;
                Vector3 corners[] = {a, b, b + strip, a + strip};
                bool onGround = true;
                for (auto& corner : corners)
                {
                    if (!SnapToTerrain(corner, heightOffset))
                    {
                        onGround = false;
                        break;
                    }
                }
                if (onGround)
                {
                    triangles.insert(triangles.end(), {
                        corners[0], corners[1], corners[2],
                        corners[0], corners[2], corners[3],
                    });
                }
            }

            if (!triangles.empty())
            {
                auto* mesh = actor->CreateComponent<UnlitMeshComponent>(100, VisualLayer::Effect3D);
                // 境界線専用 Actor に判定用の体積はない。各区間の表示はプレイヤーとの距離で決める。
                mesh->SetDisableFrustumCulling(true);
                mesh->SetStyle({.color = color, .depthWrite = false, .useFog = true});
                mesh->SetAlphaMultiplier(0.0f);
                mesh->SetTriangles(triangles);
                mPlayAreaBoundary.push_back({mesh, start + along * offset, start + along * end});
            }
        }
    };

    addEdge(Vector3(min.x, 0.0f, min.z), Vector3::UnitX, Vector3::UnitZ, width);
    addEdge(Vector3(min.x, 0.0f, max.z), Vector3::UnitX, Vector3::UnitZ * -1.0f, width);
    addEdge(Vector3(min.x, 0.0f, min.z), Vector3::UnitZ, Vector3::UnitX, depth);
    addEdge(Vector3(max.x, 0.0f, min.z), Vector3::UnitZ, Vector3::UnitX * -1.0f, depth);
}

void SceneStage::UpdatePlayAreaBoundary(const Vector3& observerPosition)
{
    constexpr float visibleDistance = 22.0f;
    constexpr float fullOpacityDistance = 6.0f;
    for (const auto& section : mPlayAreaBoundary)
    {
        const float dx = observerPosition.x - std::clamp(observerPosition.x, section.start.x, section.end.x);
        const float dz = observerPosition.z - std::clamp(observerPosition.z, section.start.z, section.end.z);
        const float distance = std::sqrt(dx * dx + dz * dz);
        const float t = std::clamp((visibleDistance - distance) / (visibleDistance - fullOpacityDistance),
                                   0.0f, 1.0f);
        section.mesh->SetAlphaMultiplier(t * t * (3.0f - 2.0f * t));
    }
}

} // namespace toy::kit
