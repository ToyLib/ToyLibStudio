#pragma once

#include "KitWorld/Object/ObjectAsset.h"
#include "KitScene/Layout/SceneLayoutDesc.h"

namespace toy {
class Actor;
class MeshComponent;
class BillboardComponent;
class PrimitiveComponent;
}

namespace toy::kit {

// Object Designer のプレビューとシーン配置で同じ見た目を使う。
bool ApplyPrimitive(PrimitiveComponent& visual, const PrimitiveDesc& desc);
void ApplyObjectShadow(Actor& actor, const ObjectDesc& data, const Cube& bounds, bool preview);
void ApplyObjectBillboard(BillboardComponent& board, const ObjectDesc& data);
void ApplyObjectMesh(MeshComponent& mesh, const ObjectDesc& data);

// Actor の所有権は呼び出し側に残す。配置のスケールは定義値を上書きし、回転は定義値と合成する。
// 素材を取得できない場合は Actor を変更せずに戻る。成功時は表示用のコンポーネントを新たに追加する。
bool PlaceObject(Actor& actor, const ObjectAsset& asset, const PlacementDesc& item);

} // namespace toy::kit
