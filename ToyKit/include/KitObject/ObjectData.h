#pragma once
#include "KitLight/LocalLightDesc.h"

#include "Asset/Geometry/Polygon.h"
#include "Graphics/Billboard/BillboardComponent.h"
#include "KitParticle/ParticleDefinition.h"
#include "KitScene/PrimitiveDesc.h"

#include <filesystem>
#include <string>
#include <vector>

namespace toy::kit {

// 輪郭の太さと色。factor が 1 より大きく cycleSec が正なら、開始色と終了色の間で色を変える。
struct ObjectOutline
{
    bool operator==(const ObjectOutline&) const = default;
    float factor   { 1 };
    Vector3 start  { Vector3::Zero };
    Vector3 end    { Vector3::Zero };
    float cycleSec { 0 };
};

enum class SimpleShadowMode { Contact, Directional };

// KitGear/Objects の保存データ。配置先の Actor やシーンへの参照は持たない。
struct ObjectData
{
    bool operator==(const ObjectData&) const = default;
    std::string id, model;
    float scale      { 1 };
    Vector3 rotation { Vector3::Zero };
    Vector3 offset   { Vector3::Zero };
    bool toon        { false };
    bool shadow      { true };
    ObjectOutline outline;
    bool wall         { false };
    bool ground       { false };
    bool ceiling      { false };
    bool gravity      { false };
    Vector3 boxOffset { Vector3::Zero };
    Vector3 boxScale  { Vector3::One };
    std::string sound;
    bool loop    { true };
    float volume { 1 };
    std::vector<ParticleRef> particles;
    std::vector<LocalLightDesc> lights;

    // 表示元は model、texture、primitive のいずれか一つ。
    std::string texture;
    std::optional<PrimitiveDesc> primitive;
    Cube PrimitiveBounds() const;
    BillboardFacing facing { BillboardFacing::YAxis };
    BillboardComponent::Pivot pivot { BillboardComponent::Pivot::BottomCenter };
    BillboardComponent::Shading shading { BillboardComponent::Shading::SimpleLit };
    bool fog { true };
    bool alphaMask { true };

    bool simpleShadow { false };
    SimpleShadowMode shadowMode { SimpleShadowMode::Contact };
    float maxStretch { 3.f };
    float shadowScale { 1.f };
    float shadowAlpha { .65f };

    bool IsBillboard() const { return !texture.empty(); }
    Cube BillboardBounds(int width, int height) const;

    // メッシュの中心を基準に判定箱の寸法を調整し、表示用と判定用のオフセットを加える。
    Cube Bounds(Cube mesh) const;
};

std::string ObjectJson(const ObjectData& object);
ObjectData ReadObject(const std::filesystem::path& file);

// 新規作成時は original を省略する。更新時は読み込み直後の ObjectData を渡し、
// 編集中にファイルが変更されていないか確認する。ファイル名の拡張子を除いた部分は ID に揃える。
void SaveObject(const std::filesystem::path& file, const ObjectData& object, const ObjectData* original = nullptr);

} // namespace toy::kit
