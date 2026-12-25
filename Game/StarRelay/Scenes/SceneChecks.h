#pragma once

#include "KitScene/SceneDiagnostics.h"

namespace game_entry::StarRelay {

inline constexpr float DeliveryRadius = 3.5f;
inline constexpr char WelcomeScript[] = "Behaviors/Welcome.lua";
inline constexpr char PulseSound[] = "SE/FireCast.wav";
inline constexpr char HitSound[] = "SE/Hit.wav";
inline constexpr char CollectSound[] = "SE/Cast.wav";

// シーンの診断で、配置を変えたあともクリアできるか確認します。
// 師匠や星がない場合は BlockLayout、既定のカメラで続行できる場合などは Report を使います。
inline void CheckRunLayout(const toy::kit::SceneLayoutDesc& scene, const std::optional<toy::kit::PlayArea>& terrain,
                           toy::kit::SceneDiagnostics& report)
{
    const auto& file = report.layoutFile;
    // Layout で範囲を指定していない場合は、地形の範囲を基準にします。
    const auto& area = scene.playArea ? scene.playArea : terrain;
    auto checkPosition = [&](const std::string& id, const Vector3& p) {
        if (area && (p.x < area->min.x || p.x > area->max.x || p.z < area->min.z || p.z > area->max.z))
        {
            report.Report(file, id, "outside play area");
        }
    };
    if (scene.player)
    {
        checkPosition("player", scene.player->position);
    }
    bool master = false, stars = false;
    for (const auto& npc : scene.npcs)
    {
        if (npc.type != "Master" || npc.targetId != "Master")
        {
            continue;
        }
        master = true;
        checkPosition(npc.type, npc.position);
    }
    if (!master)
    {
        report.BlockLayout("Master", "missing delivery NPC");
    }
    const auto markers = scene.Markers();
    for (const auto& marker : markers.Group("Stars"))
    {
        stars = true;
        checkPosition(marker.id, marker.position);
    }
    for (const auto& marker : markers.Group("Spikes"))
    {
        checkPosition(marker.id, marker.position);
        // トゲの移動経路には、出発点と X または Z が異なる終点が必要です。
        const auto* end = markers.Destination(marker);
        if (!end)
        {
            report.Report(file, marker.id, "missing spike route destination");
        }
        else
        {
            checkPosition(end->id, end->position);
            if (end->position.x == marker.position.x && end->position.z == marker.position.z)
            {
                report.Report(file, marker.id, "same X/Z as " + end->id);
            }
        }
    }
    if (!stars)
    {
        report.BlockLayout("Stars", "no stars to collect");
    }
    const auto* eye = markers.Find("CameraEye");
    const auto* target = markers.Find("CameraTarget");
    if ((eye || target) && (!eye || !target || (eye->position - target->position).IsZero()))
    {
        report.Report(file, "CameraEye/CameraTarget", "need two distinct points, using default camera");
    }
}

inline void CheckRunHud(const toy::kit::HudLayoutDesc& hud, toy::kit::SceneDiagnostics& report)
{
    using toy::kit::HudSlotType;
    // コードから値を結び付けない背景パネルも、ID と種類を明示して検査します。
    for (auto id : {"Header", "Footer"})
    {
        report.RequireWidget(hud, id, HudSlotType::Panel);
    }
}

} // namespace game_entry::StarRelay
