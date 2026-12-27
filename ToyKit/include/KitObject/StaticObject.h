#pragma once

#include "KitPrefab/Prefab.h"
#include "KitEvent/EventBus.h"
#include "KitObject/StaticObjectDesc.h"
#include "ToyLib.h"

namespace toy::kit {
struct ObjectAsset;
struct PlacementDesc;

//=============================================================================
// StaticObject
//  建物や家具などの配置物。メッシュとコライダーを持ち、必要に応じて重力を適用する。
//  表示と当たり判定は個別に切り替えられる。
//=============================================================================
class StaticObject : public Prefab
{
public:
    StaticObject(toy::Application* app, const StaticObjectDesc& desc);
    static std::unique_ptr<StaticObject> Place(toy::Application* app, const ObjectAsset& asset,
                                               const PlacementDesc& item);
    ~StaticObject() override = default;
    // 配置物と同じ寿命の購読。退場済みの個体には反応させない。
    void ConnectSceneSlot(EventBus& bus, const SceneSlotDesc& desc, Slot handler);

    //-------------------------------------------------------------------
    // 表示と衝突判定の切り替え
    //-------------------------------------------------------------------
    // 非表示にして通り抜けられるようにする場合は、SetCollisionEnabled(false) も呼ぶ。
    void SetVisible(bool visible) override;
    void SetCollisionEnabled(bool enabled) override;

    // アニメーションを持たないため何もしない
    void PlayAnimation(int /*clipIndex*/, toy::AnimFlags /*flags*/ = toy::AnimFlags::None) override {}
    void CrossFadeAnimation(int /*clipIndex*/, float /*blendDuration*/,
                            toy::AnimFlags /*flags*/ = toy::AnimFlags::None) override {}

private:
    std::vector<Connection> mSlots;
    friend class EffectActor;
    explicit StaticObject(toy::Application* app) : Prefab(app) {}

    toy::MeshComponent*     mMesh     { nullptr };
    toy::ColliderComponent* mCollider { nullptr };
};

} // namespace toy::kit
