#include "TitleScene.h"
#include "KitCore/ProjectPaths.h"
#include "StoryScene.h"

namespace onitaiji {

// 固定カメラでの演出を組み立て、台本の終了シグナルを GameFlow に渡す。
void StoryScene::DefineWorld()
{
    // ここで必要なのは立ち姿のアニメーションだけなので、操作用の Player は生成しない。
    auto a = CreateActor<toy::Actor>();
    auto mesh = a->CreateComponent<toy::SkeletalMeshComponent>();
    mesh->SetMesh(GetApp()->GetAssetManager()->GetMesh(toy::Mount::ToyKit, "Models/Hero/hero_m.gltf"));
    a->SetScale(1.0f);
    a->SetPosition(Vector3(0.0f, 0.0f, 0.0f));
    Quaternion q = Quaternion::Identity;
    a->SetRotation(q);
    mesh->Animation()->Play(17);

    auto font = StandardFont(20);
    // メッセージボックス生成
    toy::MessageBoxActor::Desc d;
    d.layout.anchor = toy::UIAnchor::Bottom;
    d.layout.offset = Vector2(0, -20);
    d.layout.size   = Vector2(680, 180);
    d.padding = Vector2(18, 14);
    d.frame.bgAlpha = 0.6f;
    d.lineGapPx = 3;
    d.font = font;
    d.textColor = Vector3(0.8, 0.8, 0.8);

    mMsgActor = CreateActor<toy::MessageBoxActor>(d);

    // メッセージに添える選択肢（位置はメッセージボックスが右上に合わせる）
    auto choiceDesc = toy::kit::StandardUI::Menu();
    choiceDesc.font = font;
    choiceDesc.layout.size = Vector2(220.0f, 0.0f);   // 高さは項目数から自動
    choiceDesc.allowCancel = false;                   // どちらかを必ず選ばせる
    mMsgActor->AttachChoiceList(CreateActor<toy::ChoiceListActor>(choiceDesc));

    try
    {
        toy::kit::ScenarioCatalog scenarios;
        scenarios.Load(toy::kit::ProjectPaths::Base(*GetApp()->GetAssetManager()));
        mScenario.Play(
            *mMsgActor, scenarios.Get("Story"),
            [this](const std::string &signal) {
                // 台本の終了シグナルに遷移先がなければ、入力待ちのまま残らずタイトルに戻る。
                if (!EmitSignal(signal))
                {
                    RequestChange(TitleScene::SceneID);
                }
            },
            {}, EnvironmentHandler());
    }
    catch (const std::exception& error)
    {
        SDL_Log("Story: %s", error.what());
        RequestChange(TitleScene::SceneID);
    }

    // 定点カメラ
    UseFixedCamera(Vector3(0.0f, 1.5f, -3.0f), Vector3(0.0f, 1.5f, 0.0f));
}

} // namespace onitaiji
