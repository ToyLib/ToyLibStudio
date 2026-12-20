#include "KitStudio/StudioPaths.h"
#include "TitleScene.h"
#include "FieldSceneBase.h"
#include "PlayerHud.h"
#include "KitUI/HUD/HudWidgets.h"
#include <utility>

namespace onitaiji {

// 標準フォントで文字用の Actor を作り、HUD に表示条件と配置を登録する。
toy::TextSpriteComponent* FieldSceneBase::CreateHudText(const std::string& id, const toy::UIRect& fallback, toy::kit::HudBindings::Visible visible)
{
    auto font = StandardFont(24);
    return toy::kit::CreateHudText(*CreateActor<toy::Actor>(), Hud(), id, fallback, font, std::move(visible));
}

// 時計を黄色で表示し、配置指定がないときは画面右上に置く。
toy::TextSpriteComponent* FieldSceneBase::CreateClock()
{
    auto* text = CreateHudText("Clock", {Vector2(1100, 10), Vector2(160, 32)});
    text->SetColor(Vector3(1, 1, 0));
    return text;
}

// 師匠の近くで Toby が接地し、行動できるときに会話を受け付ける。
void FieldSceneBase::RegisterMaster(const std::string& eventID)
{
    // 会話相手と操作キャラの役割は草原・雪原で共通。台本だけを各シーンから受け取る。
    RegisterNPCTalk("Master", {
        .scenario = eventID,
        .playerRole = "Toby",
        .radius = 3.5f,
        .prompt = "［" + ButtonLabel(toy::Button::A) + "］師匠に話しかける",
        .available = [this] { return mPlayer && mPlayer->IsMovable() && mPlayer->IsGrounded(); },
        .onEnd = [this](const std::string& signal) {
            EmitSignal(signal);
        }
    });
}

//-----------------------------------------------------------------------------
// DefineUI — 時刻表示・師匠との会話・移動確認ダイアログ
//-----------------------------------------------------------------------------
void FieldSceneBase::DefineUI()
{
    // HUD 更新のたびに、HP はキャラクター本体、MP と待ち時間は同じ個体の魔法から取得する。
    BindPlayerHud(Hud(), [this]() -> std::optional<PlayerHudValues> {
        const auto magic = mMagic.lock();
        auto* runtime = PlayerRuntime();
        if (!magic || !runtime || !runtime->GetBody().IsActive()) return std::nullopt;
        const auto& body = runtime->GetBody();
        return PlayerHudValues{body.GetHp(), body.GetMaxHp(), magic->pool.Value(),
                               magic->pool.Max(), magic->cooldown.Progress()};
    });
    auto fnt = StandardFont(24);
    mTextComp = CreateClock();

    CreateInteractionHint("InteractionHint", {Vector2(470, 590), Vector2(340, 32)}, fnt);

    toy::MessageBoxActor::Desc box;
    box.font = fnt;
    box.layout.anchor = toy::UIAnchor::Bottom;
    box.layout.offset = Vector2(0, -24);
    box.layout.size = Vector2(720, 160);
    auto choices = toy::kit::StandardUI::Menu();
    choices.layout.size = Vector2(250, 0);
    CreateDialogue("DialogueBox", box, choices);

    // シーン移動の確認ダイアログ（ポーズメニューの「移動」から開く）
    toy::ConfirmDialogActor::Desc confirmDesc;
    confirmDesc.font = StandardFont();
    confirmDesc.pauseGame = true;   // 確認中はキャラや時間を止める
    mConfirm = CreateActor<toy::ConfirmDialogActor>(confirmDesc);
}

// Toby の魔法を HUD から参照できるように登録し、ゲームの Lua 定義を読み込む。
void FieldSceneBase::ConfigureRuntime(toy::kit::runtime::CharacterRegistry& registry)
{
    // Field と Battle の Lua 版は C++ 版の Action 一覧を引き継ぐため、先に C++ を登録する。
    RegisterToby(registry, &mMagic);
    registry.LoadScripts(toy::kit::StudioPaths::Base(*GetApp()->GetAssetManager()));
}

// Toby の生成失敗時はタイトルへ戻り、生成後は致死ダメージを監視する。
void FieldSceneBase::SpawnCharacters()
{
    mPlayer = SpawnLayoutPlayer("Toby", {
        .requiresCombat = true,
        .fallbackPlacement = {Vector3(0, 30, 0), Quaternion(Vector3::UnitY, Math::ToRadians(180.f))},
    });
    // 操作対象が生成できない状態で進行しない。Update 側もシーン切替までの間は処理を止める。
    if (!mPlayer)
    {
        RequestChange(TitleScene::SceneID);
        return;
    }
    mPlayer->EnableSensorDebugLines();

    // 死亡時の演技は TobyState が担当する。シーン側では GameFlow に終了を伝える。
    mPlayer->OnDamaged().Connect([this](const toy::kit::DamageEvent& damage)
    {
        if (damage.remainingHp == 0) EmitSignal("Dead");
    });
}

// 最初の敵配置で読み込んだ難易度を、以降の配置にも使う。
void FieldSceneBase::ConfigureEnemySpawner(toy::kit::SpawnerDesc& desc)
{
    // 難易度の読み込みは一度だけ。各 Spawner には個別に同じ倍率を適用する。
    if (!mDifficulty)
        mDifficulty = LoadDifficulty(GetApp()->GetAssetManager()->ResolvePath(toy::Mount::Assets, "Settings/Difficulty.json").string());
    mDifficulty->Apply(desc);
}

} // namespace onitaiji
