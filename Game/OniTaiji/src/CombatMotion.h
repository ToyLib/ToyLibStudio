#pragma once

#include "Asset/Animation/AnimationClip.h"
#include "Asset/AssetManager.h"
#include "Asset/Geometry/Mesh.h"
#include <algorithm>
#include <optional>
#include <string>
#include <string_view>

namespace onitaiji {

// 固有技のモーションがない個体は未バインドのままにしてグラフ構築時に検出する。
inline std::optional<int> FindCombatMotion(toy::AssetManager& assets, const std::string& model,
                                           std::string_view motion)
{
    const auto [mount, path] = assets.SplitPath(model);
    const auto mesh = assets.GetMesh(mount, path);
    if (!mesh)
    {
        return {};
    }
    const auto& clips = mesh->GetAnimationClips();
    const auto it = std::ranges::find(clips, motion, &toy::AnimationClip::mName);
    if (it == clips.end())
    {
        return {};
    }
    return static_cast<int>(it - clips.begin());
}

} // namespace onitaiji
