#include "TitleScene.h"
#include "KitStudio/GearPaths.h"
#include "PrologueScene.h"
#include "CastActor.h"
#include "KitCharacter/CharacterFactory.h"
#include "ToyLib.h"

namespace onitaiji {

// 指定されたキャラクターを操作や AI の影響を受けない演者として登録する。
void PrologueScene::RegisterCast(const std::string& id, toy::kit::TargetHandle& handle)
{
    // プレイヤーも演者として配置し、操作や戦闘 AI は持たせない。
    RegisterNPC(id, [id, &handle](toy::Application* app, const Vector3& pos, toy::kit::Prefab*)
        -> std::unique_ptr<toy::kit::IAgent>
    {
        auto data = toy::kit::character::LoadCharacter(*app, toy::kit::GearPaths::Character(id));
        if (!data)
        {
            return nullptr;
        }
        auto desc = toy::kit::character::MakeNPCCreateInfo(*data);
        desc.displayName.clear();
        auto actor = std::make_unique<CastActor>(app, desc, pos);
        // レイアウトから実際に生成された個体を、後続の DefineUI で引けるようにする。
        handle = actor->GetBody().GetTargetHandle();
        return actor;
    });
}

// 基本の環境設定に成功した場合だけ、場面に応じてセピア効果を設定する。
bool PrologueScene::ApplyScenarioEnvironment(const std::string& id)
{
    if (!IScene::ApplyScenarioEnvironment(id))
    {
        return false;
    }
    // ナレーションの間だけ通常のステージ設定にセピアを上書きする。
    std::optional<toy::PostEffectDesc> effect;
    if (id == "Narration")
    {
        effect = toy::PostEffectDesc{{toy::PostEffectType::Sepia, 1.f}, {}};
    }
    GetPostEffect().SetPostEffectOverride(effect);
    return true;
}

// 配役名と生成後の参照先を対応付け、レイアウトの読み込みに備える。
void PrologueScene::DefineWorld()
{
    RegisterCast("Momotaro", mHero);
    RegisterCast("Master", mMaster);
}

// 二人を映す構図と会話欄を用意する。演者が欠けている場合はタイトルへ戻る。
void PrologueScene::DefineUI()
{
    auto* hero = mHero.Resolve();
    auto* master = mMaster.Resolve();
    if (!hero || !master)
    {
        SDL_Log("Prologue: missing Momotaro or Master");
        RequestChange(TitleScene::SceneID);
        return;
    }
    // レイアウトのカメラマーカーを優先し、使えない場合は二人の中点を基準に撮る。
    const auto center = (hero->GetPosition() + master->GetPosition()) * .5f;
    if (!UseFixedCamera("OpeningEye", "OpeningTarget"))
    {
        UseFixedCamera(center + Vector3(7.f, 3.f, 1.f), center + Vector3(0, 1.f, 0));
    }

    // ナレーションと会話で共用するメッセージボックスを作る。
    toy::MessageBoxActor::Desc box;
    box.font = StandardFont(24);
    mDialogue = CreateDialogue("MessageBox", box);
}

// 静止時間の後に台本を開始し、再生失敗時や遷移先がない場合はタイトルへ戻る。
void PrologueScene::Update(float dt)
{
    // 冒頭の静止時間が 0 をまたいだフレームで一度だけ再生する。以後は会話側が進行を管理する。
    if (!mDialogue || mIntroSeconds <= 0.f)
    {
        return;
    }
    mIntroSeconds -= dt;
    if (mIntroSeconds > 0.f)
    {
        return;
    }

    const bool started = mDialogue->Play("Prologue", {"Momotaro", mHero}, {"Master", mMaster},
        [this](const std::string& signal) {
            if (!EmitSignal(signal))
            {
                RequestChange(TitleScene::SceneID);
            }
        }, {.duration = 1.f});
    if (!started)
    {
        RequestChange(TitleScene::SceneID);
    }
}

} // namespace onitaiji
