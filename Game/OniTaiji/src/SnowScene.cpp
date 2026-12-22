#include "SnowScene.h"
#include "ToyLib.h"

namespace onitaiji {

// 雪原のプレイ範囲を青い境界で示す。
void SnowScene::OnLayoutLoaded()
{
    // プレイ範囲はレイアウトの読み込み後に確定する。引数は境界の表示色。
    CreatePlayAreaBoundary(Vector3(0.16f, 0.42f, 0.95f));

    // スポットライトの描画テスト。開始地点の師匠と足元の雪を真上から照らす。
    auto lamp = CreateActor<toy::Actor>();
    lamp->SetPosition(Vector3(-1.5f, 8.4f, -2.5f));
    lamp->SetRotation(Quaternion(Vector3::UnitX, Math::ToRadians(90.0f)));

    auto spot = lamp->CreateComponent<toy::SpotLightComponent>();
    spot->SetColor(Vector3(1.0f, 0.55f, 0.18f));
    spot->SetIntensity(3.0f);
    spot->SetRadius(10.0f);
    spot->SetConeAngles(12.0f, 24.0f);
}

//-----------------------------------------------------------------------------
// 草原と同じ師匠に雪原用の台本を割り当て、雪原で使うカメラを登録する。
//-----------------------------------------------------------------------------
void SnowScene::DefineWorld()
{
    RegisterMaster("SnowMasterTalk");
    RegisterSceneCapture("PlayerCamera");
}

// 草原への移動を確認し、承認された場合に GameFlow へ通知する項目を返す。
std::vector<toy::kit::PauseMenuItem> SnowScene::GetPauseMenuItems()
{
    // 草原への移動は確認後にだけ通知する。遷移先は KitGear/GameFlow.json で指定する。
    return {toy::kit::ConfirmedPauseItem(*mConfirm, "草原へ移動", "草原へ移動しますか？",
        [this] { EmitSignal("GoField"); })};
}

// ゲーム内時刻を時計に反映し、原点を通る基準線を描き直す。
void SnowScene::Update(float /*deltaTime*/)
{
    if (!mPlayer)
    {
        return;
    }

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
