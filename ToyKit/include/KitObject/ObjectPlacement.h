#pragma once

#include "KitObject/ObjectData.h"
#include "KitScene/SceneLayoutDesc.h"

namespace toy {
class Actor;
class MeshComponent;
}

namespace toy::kit {

// Object Designer のプレビューとシーン配置で同じ見た目を使う。
void ApplyObjectShadow(Actor& actor, const ObjectData& data, const Cube& bounds, bool preview);
void ApplyObjectBillboard(BillboardComponent& board, const ObjectData& data);
void ApplyObjectMesh(MeshComponent& mesh, const ObjectData& data);

// Actor の所有権は呼び出し側に残す。配置のスケールは定義値を上書きし、回転は定義値と合成する。
// 素材を取得できない場合は Actor を変更せずに戻る。成功時は表示用のコンポーネントを新たに追加する。
void PlaceObject(Actor& actor, const ObjectData& data, const ScenePlacement& item);

} // namespace toy::kit
