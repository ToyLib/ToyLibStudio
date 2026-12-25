#include "TitleScene.h"
#include "ToyLib.h"

namespace onitaiji {

// タイトルの視点を固定し、決定入力を待つメニューを生成する。
void TitleScene::DefineWorld()
{
    // 定点カメラ（Renderer のデフォルトビューと同じアングル）
    UseFixedCamera(Vector3(0.0f, 0.5f, -3.0f), Vector3(0.0f, 0.0f, 10.0f));

    // 開始確認メニュー（A / Start で開く）
    auto menuDesc = toy::kit::StandardUI::Menu();
    menuDesc.layout.anchor = toy::UIAnchor::Bottom;
    menuDesc.layout.offset = Vector2(0.0f, -80.0f);
    menuDesc.layout.size   = Vector2(240.0f, 0.0f);   // 高さは項目数から自動
    mMenu = CreateActor<toy::ChoiceListActor>(menuDesc);
}

// A または Start で確認を開き、開始が選ばれた場合だけ Start シグナルを送る。
void TitleScene::ProcessInput(const toy::InputState& input)
{
    // メニューを開いた後は UIStack が入力を受け取る。ここでは最初の決定だけを見る。
    const bool openMenu = input.Pressed(toy::Button::A) || input.Pressed(toy::Button::Start);
    if (!openMenu)
    {
        return;
    }

    mMenu->Show({ "次へ進む", "やめる" }, [this](int index) {
        // 「やめる」はタイトルに留まり、次のシーンへの遷移を要求しない。
        if (index == 0)
        {
            EmitSignal("OniTaiji.Started");
        }
    });
}

} // namespace onitaiji
