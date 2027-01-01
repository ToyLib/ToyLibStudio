#pragma once

#include "KitWorld/Object/StaticObjectDesc.h"
#include "Utils/MathUtil.h"

#include <memory>
#include <vector>

namespace toy { class Application; }

namespace toy::kit {

class StaticObject;

//=============================================================================
// StaticObjectPlacement
//  配置物 1 件の生成設定と位置・向き。実行中の Actor への参照は保持しない。
//  シーン内でまとめて生成する場合は、この配列を MakeStaticObjects() に渡す。
//=============================================================================
struct StaticObjectPlacement
{
    StaticObjectDesc desc;
    Vector3          position{};
    Quaternion       rotation{Quaternion::Identity};
};

// Placement 1件から StaticObject を1体組み立てる
// 生成した配置物は呼び出し側が所有する。シーンで使う間は戻り値を保持する。
std::unique_ptr<StaticObject> MakeStaticObject(toy::Application* app, const StaticObjectPlacement& placement);

// Placement のリストから StaticObject をまとめて組み立てる
std::vector<std::unique_ptr<StaticObject>> MakeStaticObjects(toy::Application* app,
                                                              const std::vector<StaticObjectPlacement>& placements);

} // namespace toy::kit
