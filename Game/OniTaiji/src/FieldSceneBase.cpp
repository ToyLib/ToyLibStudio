#include "TitleScene.h"
#include "FieldSceneBase.h"
#include "PlayerHud.h"
#include <utility>

namespace onitaiji {

void FieldSceneBase::DefineUI()
{
    // HUD 更新のたびに、HP はキャラクター本体、MP と待ち時間は同じ個体の魔法から取得する。
    BindPlayerHud(Hud(), [this]() -> std::optional<PlayerHudValues> {
        const auto magic = mMagic.lock();
        auto* runtime = PlayerRuntime();
        if (!magic || !runtime || !runtime->GetBody().IsActive())
        {
            return std::nullopt;
        }
        return PlayerHudValues{runtime->GetBody().GetStatus(), magic->pool.Value(),
                               magic->pool.Max(), magic->cooldown.Progress()};
    });
    CreateInteractionHint("InteractionHint");
    toy::MessageBoxActor::Desc box;
    box.font = StandardFont(24);
    auto choices = toy::kit::StandardUI::Menu();
    choices.layout.size = Vector2(250, 0);
    CreateDialogue("DialogueBox", box, choices);
}

// Momotaro の生成失敗時はタイトルへ戻り、生成後は致死ダメージを監視する。
void FieldSceneBase::SpawnCharacters()
{
    mPlayer = SpawnLayoutPlayer("Momotaro", {
        .requiresCombat = true,
        .fallbackPlacement = {Vector3(0, 30, 0), Quaternion(Vector3::UnitY, Math::ToRadians(180.f))},
    });
    // 操作対象が生成できない状態で進行しない。Update 側もシーン切替までの間は処理を止める。
    if (!mPlayer)
    {
        RequestChange(TitleScene::SceneID);
        return;
    }
    mMagic = Momotaro::Magic(*PlayerRuntime());
    mPlayer->EnableSensorDebugLines();
}

// 最初の敵配置で読み込んだ難易度を、以降の配置にも使う。
void FieldSceneBase::ConfigureEnemySpawner(toy::kit::SpawnerDesc& desc)
{
    // 難易度の読み込みは一度だけ。各 Spawner には個別に同じ倍率を適用する。
    if (!mDifficulty)
    {
        mDifficulty = LoadDifficulty(GetApp()->GetAssetManager()->ResolvePath(toy::Mount::Assets, "Settings/Difficulty.json").string());
    }
    mDifficulty->Apply(desc);
}

} // namespace onitaiji
