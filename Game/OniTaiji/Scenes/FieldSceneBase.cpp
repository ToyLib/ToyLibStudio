#include "TitleScene.h"
#include "FieldSceneBase.h"
#include "../UI/PlayerHud.h"
#include "KitUI/HUD/HudWidgets.h"
#include <utility>

namespace onitaiji {

toy::TextSpriteComponent* FieldSceneBase::CreateHudText(const std::string& id, const toy::UIRect& fallback, toy::kit::HudBindings::Visible visible)
{
    auto font = StandardFont(24);
    return toy::kit::CreateHudText(*CreateActor<toy::Actor>(), Hud(), id, fallback, font, std::move(visible));
}

toy::TextSpriteComponent* FieldSceneBase::CreateClock()
{
    auto* text = CreateHudText("Clock", {Vector2(1100, 10), Vector2(160, 32)});
    text->SetColor(Vector3(1, 1, 0));
    return text;
}

void FieldSceneBase::RegisterMaster(const std::string& eventID)
{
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

void FieldSceneBase::ConfigureRuntime(toy::kit::runtime::CharacterRegistry& registry)
{
    auto assets = GetApp()->GetAssetManager()->ResolvePath(toy::Mount::Assets, {});
    RegisterPlayer(registry, &mMagic);
    registry.LoadScripts(assets);
}

void FieldSceneBase::SpawnCharacters()
{
    mPlayer = SpawnLayoutPlayer("Toby", {
        .requiresCombat = true,
        .fallbackPlacement = {Vector3(0, 30, 0), Quaternion(Vector3::UnitY, Math::ToRadians(180.f))},
    });
    if (!mPlayer)
    {
        RequestChange(TitleScene::SceneID);
        return;
    }
    mPlayer->EnableSensorDebugLines();

    mPlayer->OnDamaged().Connect([this](const toy::kit::DamageEvent& damage)
    {
        if (damage.remainingHp == 0) EmitSignal("Dead");
    });
}

void FieldSceneBase::ConfigureEnemySpawner(toy::kit::SpawnerDesc& desc)
{
    if (!mDifficulty)
        mDifficulty = LoadDifficulty(GetApp()->GetAssetManager()->ResolvePath(toy::Mount::Assets, "Settings/Difficulty.json").string());
    mDifficulty->Apply(desc);
}

} // namespace onitaiji
