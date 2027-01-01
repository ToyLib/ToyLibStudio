#include "KitWorld/Object/StaticObjectPlacement.h"
#include "KitWorld/Object/StaticObject.h"

namespace toy::kit {

// モデルなどの共通設定で本体を生成し、配置ごとの位置と向きを適用する。
std::unique_ptr<StaticObject> MakeStaticObject(toy::Application* app, const StaticObjectPlacement& placement)
{
    auto obj = std::make_unique<StaticObject>(app, placement.desc);
    obj->SetPosition(placement.position);
    obj->SetRotation(placement.rotation);
    return obj;
}

// 返す配列の添字は配置データの並びに対応する。
std::vector<std::unique_ptr<StaticObject>> MakeStaticObjects(toy::Application* app,
                                                              const std::vector<StaticObjectPlacement>& placements)
{
    std::vector<std::unique_ptr<StaticObject>> objects;
    objects.reserve(placements.size());

    for (const auto& placement : placements)
    {
        objects.push_back(MakeStaticObject(app, placement));
    }
    return objects;
}

} // namespace toy::kit
