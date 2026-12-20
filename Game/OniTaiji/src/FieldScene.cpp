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
// レイアウトが参照するキャプチャ名と、草原で師匠に話しかけたときの台本を登録する。
//-----------------------------------------------------------------------------
void FieldScene::DefineWorld()
{
    RegisterSceneCapture("FieldMirror");
    RegisterSceneCapture("FieldWater");

    RegisterMaster("MasterTalk");
}

// 雪原への移動を確認し、承認された場合に GameFlow へ通知する項目を返す。
std::vector<toy::kit::PauseMenuItem> FieldScene::GetPauseMenuItems()
{
    // 雪原への移動は確認後にだけ通知する。遷移先は Studio/GameFlow.json で指定する。
    return {toy::kit::ConfirmedPauseItem(*mConfirm, "雪原へ移動", "雪原へ移動しますか？",
        [this] { EmitSignal("GoSnow"); })};
}

// ゲーム内時刻を時計に反映し、原点を通る基準線を描き直す。
void FieldScene::Update(float /*deltaTime*/)
{
    if (!mPlayer) return;

    auto h = GetApp()->GetTimeOfDaySystem()->GetHour();
    auto m = GetApp()->GetTimeOfDaySystem()->GetMinute();
    (void)m;

    // 現在の表示は 1 時間刻みで、分は 00 に固定している。
    mTextComp->SetFormat("時刻 {:02} : {:02}  \n", h, 0);

    // 地面付近と高さ 5 の二段に、原点を通る X・Z 方向の基準線を描く。
    toy::DebugDraw::Clear();
    toy::DebugDraw::Ray(Vector3(0, 0, -100), Vector3::UnitZ, 200.0f);
    toy::DebugDraw::Ray(Vector3(0, 5, -100), Vector3::UnitZ, 200.0f);
    toy::DebugDraw::Ray(Vector3(-100, 0, 0), Vector3::UnitX, 200.0f);
    toy::DebugDraw::Ray(Vector3(-100, 5, 0), Vector3::UnitX, 200.0f);
}

} // namespace onitaiji
