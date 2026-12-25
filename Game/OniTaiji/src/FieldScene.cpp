#include "FieldScene.h"
#include "ToyLib.h"
#include "KitGameplay/MovementUtil.h"

namespace onitaiji {

// 草原のプレイ範囲を赤い境界で示す。
void FieldScene::OnLayoutLoaded()
{
    // プレイ範囲はレイアウトの読み込み後に確定する。引数は境界の表示色。
    CreatePlayAreaBoundary(Vector3(1.0f, 0.2f, 0.2f));
}

//-----------------------------------------------------------------------------
// 草原のレイアウトが参照するキャプチャ名を登録する。
//-----------------------------------------------------------------------------
void FieldScene::DefineWorld()
{
    RegisterSceneCapture("FieldMirror");
    RegisterSceneCapture("FieldWater");
}

// 原点を通る基準線を描き直す。
void FieldScene::Update(float /*deltaTime*/)
{
    if (!mPlayer)
    {
        return;
    }

    // 地面付近と高さ 5 の二段に、原点を通る X・Z 方向の基準線を描く。
    toy::DebugDraw::Clear();
    toy::DebugDraw::Ray(Vector3(0, 0, -100), Vector3::UnitZ, 200.0f);
    toy::DebugDraw::Ray(Vector3(0, 5, -100), Vector3::UnitZ, 200.0f);
    toy::DebugDraw::Ray(Vector3(-100, 0, 0), Vector3::UnitX, 200.0f);
    toy::DebugDraw::Ray(Vector3(-100, 5, 0), Vector3::UnitX, 200.0f);
}

} // namespace onitaiji
