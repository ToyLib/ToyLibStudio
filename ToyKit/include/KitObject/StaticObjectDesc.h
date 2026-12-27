#pragma once
#include "KitGameplay/InteractionSpec.h"
#include <optional>
#include "KitLight/LocalLightDesc.h"

#include "Utils/MathUtil.h"

#include <cstdint>
#include <string>
#include <vector>

namespace toy::kit {

//=============================================================================
// StaticObjectDesc
//  配置物のモデル、当たり判定、重力の設定。位置と向きは StaticObjectPlacement で指定する。
//=============================================================================
struct StaticObjectDesc
{
    std::string model;
    bool        toonRender { false };

    // 配置物全体の倍率は actorScale、メッシュ固有の倍率は meshScale で指定する。
    // メッシュの倍率を判定箱にも反映する場合は colliderFromMeshComponent を有効にする。
    float actorScale  { 1.0f };
    float meshScale   { 1.0f };

    // コライダーの構築方法
    //  false: メッシュアセットの頂点配列から直接（actorScale の影響を受けない）
    //  true : MeshComponent（meshScale 適用後）から
    bool colliderFromMeshComponent { false };

    Vector3  colliderOffset { Vector3::Zero };
    Vector3  colliderScale  { Vector3::One };
    uint32_t colliderFlags  { 0 };

    // 地面に沈める/乗せるなど、生成時に一度だけ重力で落ち着かせたい場合に使う
    bool useGravity { false };
    std::vector<LocalLightDesc> lights;
    std::optional<InteractionSpec> interaction;
};

} // namespace toy::kit
