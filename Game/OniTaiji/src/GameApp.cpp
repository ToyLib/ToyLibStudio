#include "Audio/Footsteps.h"
#include "Audio/CombatSound.h"
#include "../Entry.h"
#include "Momotaro.h"
#include "BossActions.h"
#include "CalamityActions.h"
#include "MagakageActions.h"
#include "ToyLib.h"
#include "Field/OnigashimaScene.h"
#include "Field/MountainScene.h"
#include "Village/VillageScene.h"
#include "Field/RiverScene.h"
#include "Field/CoastScene.h"
#include "TitleScene.h"
#include "StoryScene.h"
#include "KitCharacter/Combat/Health.h"

namespace game_entry::OniTaiji {

namespace {
void BindCombatSounds(toy::Application* app, toy::kit::Character& body, const toy::kit::CharacterDesc& data)
{
    using namespace onitaiji::sound;
    using Role = toy::kit::CharacterRole;
    if (data.role == Role::Player)
    {
        body.OnDamaged().Connect([app](const auto&) { kDamage.Play(app); });
        return;
    }
    const bool calamity = data.id == "Calamity" || data.id == "CalamityAwakened";
    if (data.role == Role::Enemy)
    {
        const bool boss = data.id == "Rasetsumaru" || data.id == "ShadowOni" ||
            data.id == "MasterBoss" || data.id == "MagakageBoss" || calamity;
        const auto defeat = boss ? kBossDefeat : (data.id == "ShadowBeast" || data.id == "MagakageClone") ? kShadowVanish : kDefeat;
        body.OnDamaged().Connect([app, &body, defeat](const toy::kit::DamageEvent& event)
        {
            if (event.remainingHp == 0)
            {
                defeat.PlayAt(app, body.GetPosition());
            }
        });
    }

    // 攻撃の判定開始は一動作につき一度。多段攻撃や複数体への命中でも音を重ねない。
    if (data.id == "Sarukichi" || data.id == "SarukichiCompanion" || data.id == "MasterBoss")
    {
        body.OnAttackActive().Connect([app, &body](const auto&) { kStaff.PlayAt(app, body.GetPosition()); });
    }
    else if (data.id == "MagakageBoss" || data.id == "MagakageClone")
    {
        body.OnAttackActive().Connect([app, &body](const auto&) { kShadowSlash.PlayAt(app, body.GetPosition()); });
    }
    else if (data.id == "Inumaru" || data.id == "InumaruCompanion")
    {
        body.OnAttackActive().Connect([app, &body](const auto&) { kGrowl.PlayAt(app, body.GetPosition()); });
    }
    else if (data.id == "Rasetsumaru" || data.id == "ShadowOni" || calamity)
    {
        std::optional<int> roar;
        if (const auto it = data.motions.custom.find("roar"); it != data.motions.custom.end())
        {
            roar = it->second;
        }
        body.OnAttackActive().Connect([app, &body, roar](const toy::kit::AttackActiveEvent& event)
        {
            const int special = body.GetInt("OniTaiji.CalamityAttack").value_or(0);
            if (special == 1)
            {
                return;
            }
            const auto& cue = special == 2 ? kSealBreak : roar == event.clipIndex ? kRoar : kSlam;
            cue.PlayAt(app, body.GetPosition());
        });
    }
}

void RegisterStatus(toy::kit::runtime::CharacterRegistry& registry)
{
    registry.binders.emplace_back([](auto& bindings, toy::Application* app, toy::kit::Character& body, const auto& data)
    {
        BindCombatSounds(app, body, data);
        if (data.flight && (data.id == "Hisui" || data.id == "HisuiCompanion"))
        {
            auto& launch = bindings.actions.at("ToyKit.TakeOff").handler;
            launch = [app, start = launch](auto& actor, const auto& request)
            {
                if (!start(actor, request))
                {
                    return false;
                }
                onitaiji::sound::kWing.PlayAt(app, actor.GetPosition());
                return true;
            };
        }
        onitaiji::sound::BindFootsteps(app, body, data);
        // HP が減った個体だけに、攻撃や飛行のモーションを変えずに残像を付ける。
        body.OnDamaged().Connect([&body](const toy::kit::DamageEvent&)
        {
            if (auto* actor = body.GetActorHandle().Resolve())
            {
                if (auto* mesh = actor->GetComponent<toy::SkeletalMeshComponent>())
                {
                    constexpr float kDamageTrailSeconds{0.16f};
                    mesh->PlayTrail(kDamageTrailSeconds);
                }
            }
        });
        if (data.role == toy::kit::CharacterRole::Companion &&
            (data.id == "InumaruCompanion" || data.id == "SarukichiCompanion"))
        {
            bindings.groundFollowOffset = data.id == "InumaruCompanion" ? -1.5f : 1.5f;
        }
        if (data.role == toy::kit::CharacterRole::Companion && data.id == "HisuiCompanion")
        {
            bindings.groundFollowOffset = 0.f;
        }
        return toy::kit::runtime::CharacterRegistry::Resident{};
    });
    registry.status = {toy::kit::health::ReadStatus, toy::kit::health::InitializeStatus};
}
} // namespace

// 本編と Designer でステータス処理と固有技を共有する。
Application::Application() : GameApplication("OniTaiji", DisplayName, ProjectMount)
{
    // ここでは登録関数を渡す。個体ごとの初期化は ToyKit が CharacterRuntime を構築するときに行う。
    toy::kit::runtime::CharacterRegistry::AddModule("OniTaiji", RegisterStatus);
    toy::kit::runtime::CharacterRegistry::AddModule("OniTaiji", onitaiji::RegisterBossActions);
    toy::kit::runtime::CharacterRegistry::AddModule("OniTaiji", onitaiji::RegisterCalamityActions);
    toy::kit::runtime::CharacterRegistry::AddModule("OniTaiji", onitaiji::magakage::Register);
    Register<onitaiji::Momotaro>();
}

std::string Application::ConfigureGame(toy::kit::GameFlow& flow)
{
    using namespace toy::kit;
    // StartProject が既定値と作品イベントを登録した後、GameFlow.json を読む前に呼ばれる。
    // KitGear/Items の定義を使って所持品を作り、各 FieldScene に同じインスタンスを渡す。
    session.Start(flow, ProjectDefinitions().Items(), onitaiji::TitleScene::SceneID);
    // F9 のシーン一覧は初登場順。再訪する村は一つの項目にまとめる。
    flow.RegisterScene(onitaiji::TitleScene::SceneID, [progress = session.progress, items = session.inventory]
    {
        return std::make_unique<onitaiji::TitleScene>(progress, items);
    });
    flow.RegisterScene<onitaiji::PrologueScene>();
    session.RegisterField<onitaiji::FieldScene>(flow, "Field");
    session.RegisterField<onitaiji::FieldScene>(flow, "Snow");
    session.RegisterField<onitaiji::MountainScene>(flow, "Mountain");
    session.RegisterField<onitaiji::OnigashimaScene>(flow, "Onigashima");
    flow.RegisterScene<onitaiji::EndingScene>();
    session.RegisterField<onitaiji::VillageScene>(flow, onitaiji::VillageScene::SceneID);
    session.RegisterField<onitaiji::RiverScene>(flow, onitaiji::RiverScene::SceneID);
    session.RegisterField<onitaiji::CoastScene>(flow, onitaiji::CoastScene::SceneID);
    SetDefaultFlowScene<onitaiji::FieldScene>(session.inventory, session.progress);

    // ToyKit のポーズメニューからタイトルへ戻るときの遷移先。フィールドの MainMenu とは別に扱う。
    flow.EnablePauseMenu({.titleScene = onitaiji::TitleScene::SceneID});
    return {}; // 初期シーンと遷移先は KitGear/GameFlow.json に従う。
}

} // namespace game_entry::OniTaiji
