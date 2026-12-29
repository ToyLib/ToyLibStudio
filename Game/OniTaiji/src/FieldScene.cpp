#include "ToyLib.h"
#include "FieldScene.h"
#include "KitCharacter/Actions/AttackAction.h"
#include <algorithm>
#include <sstream>

namespace onitaiji {
namespace {
std::string Number(double value)
{
    std::ostringstream text;
    text << value;
    return text.str();
}

std::string RecoveryMessage(const std::string& name, const toy::kit::effect::AppliedEffects& effects)
{
    using toy::kit::GameplayEffectType;
    std::string text;
    if (const auto hp = effects.Amount(GameplayEffectType::HealHP); hp > 0)
    {
        text = "HPが" + Number(hp);
    }
    if (const auto mp = effects.Amount(GameplayEffectType::HealMP); mp > 0)
    {
        if (!text.empty())
        {
            text += "、";
        }
        text += "MPが" + Number(mp);
    }
    return text.empty() ? "使用しました" : name + "の" + text + "回復しました";
}

bool IsMenuMagic(const toy::kit::SkillDesc& skill)
{
    return skill.category == toy::kit::SkillCategory::Magic && skill.type == toy::kit::SkillType::Heal &&
           skill.usableFromMenu;
}

bool HasMenuMagic(const toy::kit::runtime::CharacterRuntime& player, const std::string& id)
{
    return std::ranges::any_of(player.Skills(), [&](const auto& skill) {
        return skill.id == id && IsMenuMagic(skill);
    });
}

std::string Reason(toy::kit::SkillUseResult result)
{
    using toy::kit::SkillUseResult;
    switch (result)
    {
    case SkillUseResult::Success: return {};
    case SkillUseResult::NotLearned: return "まだ覚えていません。";
    case SkillUseResult::NotUsableFromMenu: return "フィールドでのみ使用できます。";
    case SkillUseResult::InvalidTarget: return "対象に使用できません。";
    case SkillUseResult::InsufficientResource: return "MPが足りません。";
    case SkillUseResult::CoolingDown: return "再使用までお待ちください。";
    case SkillUseResult::Busy: return "動作中は使用できません。";
    case SkillUseResult::NoEffect: return "回復の必要がありません。";
    }
    return "使用できません。";
}
} // namespace

std::string FieldScene::MemberName(const toy::kit::Character& member) const
{
    if (auto it = Players().find(member.DefinitionId()); it != Players().end() && !it->second.name.empty())
    {
        return it->second.name;
    }
    const auto& names = CharacterNames();
    const auto it = names.find(member.DefinitionId());
    return it != names.end() && !it->second.empty() ? it->second : member.DefinitionId();
}

// 一覧の表示と選択確定の両方で、現在の所持品・使用者・対象から判定する。
std::string FieldScene::TargetUseReason(const PendingUse& request, const toy::kit::Character& target)
{
    using namespace toy::kit;
    if (request.magic)
    {
        auto* caster = PlayerRuntime();
        return caster && HasMenuMagic(*caster, request.id)
            ? Reason(skill_use::CanUseFromMenu(*caster, request.id, target)) : "使用できません。";
    }
    const auto result = item_use::CanUse(*bag, request.id, target);
    if (result == ItemUseResult::Success)
    {
        return {};
    }
    return result == ItemUseResult::NoEffect ? "回復の必要がありません。" : "使用できません。";
}

void FieldScene::DefineUI()
{
    using namespace toy::kit;
    if (!bag)
    {
        return;
    }
    Hud().BindText("Objective", [this]() -> std::string
    {
        const auto& phase = Phases().Current();
        const auto& goals = Phases().Objectives();
        if (phase == "MasterEvent")
        {
            return "師匠に話しかけよう";
        }
        if (phase == "Arrival")
        {
            return "鬼門の前へ進もう";
        }
        if (phase.starts_with("Wave"))
        {
            int remaining{};
            for (const auto& [id, progress] : goals)
            {
                remaining += progress.required - progress.current;
            }
            return "鬼の軍勢を撃破せよ　第" + phase.substr(4) + "陣 / 3　残り" + std::to_string(remaining) + "体";
        }
        if (phase == "GateReady")
        {
            return "鬼門が開いた！　準備を整えて師匠に話しかけよう";
        }
        if (phase == "SummitReady")
        {
            return "峠の師匠に会おう";
        }
        if (goals.contains("LowerFire"))
        {
            std::string hint;
            int lit{};
            for (const auto& [id, goal] : goals)
            {
                if (goal.Complete())
                {
                    ++lit;
                }
                else
                {
                    hint += id == "LowerFire" ? " 登山口" : id == "MiddleFire" ? " 中腹" : " 上の折り返し";
                }
            }
            return "青いかがり火を灯せ " + std::to_string(lit) + " / " + std::to_string(goals.size()) + hint;
        }
        if (goals.contains("DinoCamp") && goals.contains("OrcCamp"))
        {
            const auto& west = goals.at("DinoCamp");
            const auto& east = goals.at("OrcCamp");
            return "拠点制圧 " + std::to_string(west.Complete() + east.Complete()) + " / " + std::to_string(goals.size())
                + "　西のディノ 残り"
                + std::to_string(west.required - west.current) + "　東のオーク 残り"
                + std::to_string(east.required - east.current);
        }
        if (auto it = goals.find("Peaches"); it != goals.end())
        {
            return "桃を集めよう　" + std::to_string(it->second.current) + " / " + std::to_string(it->second.required);
        }
        return {};
    });
    Hud().ShowTextWhen("Objective", [this](auto&)
    {
        return !mGroupFailed && mPlayer && mPlayer->GetStatus() && mPlayer->GetStatus()->hp > 0
            && (!Dialogue() || !Dialogue()->IsPlaying());
    });
    // IScene::InitScene がキャラクター配置後、HUD 適用前に呼ぶ。KitGear/Menus の provider 名と
    // 登録 ID を一致させる。ToyKit は一覧の表示・再取得時に第2引数を、選択確定時に第3引数を呼ぶ。
    // 道具と魔法は選択内容だけを保持し、PartyTarget で対象が決まってから使用する。
    auto choose = [this](PendingUse request) -> std::string {
        pendingUse = std::move(request);
        return OpenMenu("PartyTarget") ? "" : "対象を選べません。";
    };
    // Inventory.json の一覧は共有の所持品から作る。使える仲間が一人でもいれば選択可能にする。
    RegisterMenuProvider("PlayerInventory", [this] {
        MenuContent content;
        const auto party = PartyMembers();
        if (mPlayer)
        {
            if (const auto hp = mPlayer->GetStatus())
            {
                content.status = "HP " + std::to_string(hp->hp) + " / " + std::to_string(hp->maxHp);
            }
        }
        for (const auto& stack : bag->Items())
        {
            const auto& item = *bag->Catalog().Find(stack.itemId);
            const bool enabled = std::ranges::any_of(party, [&](const TargetHandle& handle) {
                auto* target = dynamic_cast<Character*>(handle.Resolve());
                return target && item_use::CanUse(*bag, item.id, *target) == ItemUseResult::Success;
            });
            content.entries.push_back({item.id, item.name, "× " + std::to_string(stack.count),
                item.description, item.icon, enabled, enabled ? "" : "使える対象がいません。"});
        }
        return content;
    }, [this, choose](const std::string& menu, const std::string& id) {
        return choose({menu, id, bag->Catalog().Find(id)->name, false});
    });

    // Magic.json の一覧は現在のプレイヤーの技から作り、消費量と再使用時間も技の定義から取得する。
    RegisterMenuProvider("PlayerMagic", [this] {
        MenuContent content;
        auto* player = PlayerRuntime();
        if (!player)
        {
            return content;
        }
        if (auto mp = player->Resource("MP").lock())
        {
            content.status = "MP " + std::to_string(int(mp->pool.Value())) + " / " + Number(mp->pool.Max());
        }
        const auto party = PartyMembers();
        for (const auto& skill : player->Skills())
        {
            if (skill.category != SkillCategory::Magic)
            {
                continue;
            }
            auto result = SkillUseResult::InvalidTarget;
            for (const auto& handle : party)
            {
                auto* target = dynamic_cast<Character*>(handle.Resolve());
                if (!target)
                {
                    continue;
                }
                result = IsMenuMagic(skill) ? skill_use::CanUseFromMenu(*player, skill.id, *target)
                                             : SkillUseResult::NotUsableFromMenu;
                // 対象を替えると使える可能性がある場合だけ、次の仲間を調べる。
                if (result != SkillUseResult::NoEffect && result != SkillUseResult::InvalidTarget)
                {
                    break;
                }
            }
            content.entries.push_back({skill.id, skill.name, skill.resource + " " + Number(skill.cost),
                skill.description + "\n再使用時間 " + Number(skill.cooldown) + "秒", skill.icon,
                result == SkillUseResult::Success, Reason(result)});
        }
        return content;
    }, [this, choose](const std::string& menu, const std::string& id) -> std::string {
        if (auto* player = PlayerRuntime())
        {
            for (const auto& skill : player->Skills())
            {
                if (skill.id == id && IsMenuMagic(skill))
                {
                    return choose({menu, id, skill.name, true});
                }
            }
        }
        return "使用できません。";
    });

    // PartyTarget.json では同じキャラクター定義の仲間も区別できるよう、個体 ID を選択キーにする。
    RegisterMenuProvider("PartyMembers", [this] {
        MenuContent content;
        if (!IsMenuOpen(pendingUse.menu))
        {
            return content;
        }
        content.status = pendingUse.label;
        for (const auto& handle : PartyMembers())
        {
            auto* target = dynamic_cast<Character*>(handle.Resolve());
            if (!target)
            {
                continue;
            }
            const auto hp = target->GetStatus();
            auto value = hp ? "HP " + std::to_string(hp->hp) + " / " + std::to_string(hp->maxHp) : "—";
            if (auto mp = target->Resource("MP").lock())
            {
                value += "  MP " + Number(mp->pool.Value()) + " / " + Number(mp->pool.Max());
            }
            const auto reason = TargetUseReason(pendingUse, *target);
            content.entries.push_back({std::to_string(handle.InstanceId()), MemberName(*target), value,
                                       {}, {}, reason.empty(), reason});
        }
        return content;
    }, [this](const std::string& menu, const std::string& key) -> std::string {
        // 一覧表示後に仲間が入れ替わる可能性があるため、確定時に個体 ID で探し直す。
        const auto request = pendingUse;
        if (!IsMenuOpen(request.menu))
        {
            return "使用できません。";
        }
        for (const auto& handle : PartyMembers())
        {
            if (std::to_string(handle.InstanceId()) != key)
            {
                continue;
            }
            auto* target = dynamic_cast<Character*>(handle.Resolve());
            if (!target)
            {
                break;
            }
            if (const auto reason = TargetUseReason(request, *target); !reason.empty())
            {
                return reason;
            }
            const auto name = MemberName(*target);
            std::string feedback;
            if (request.magic)
            {
                auto* caster = PlayerRuntime();
                if (!caster)
                {
                    break;
                }
                const auto report = skill_use::UseFromMenu(*caster, request.id, *target);
                if (report.result != SkillUseResult::Success)
                {
                    return Reason(report.result);
                }
                feedback = RecoveryMessage(name, report.effects);
                EmitSignal(Events::Skill::Used, {{"skillId", request.id}, {"targetId", key}});
            }
            else
            {
                const int count = bag->Count(request.id);
                const auto report = item_use::Use(*bag, request.id, *target);
                if (report.result != ItemUseResult::Success)
                {
                    return "使用できません。";
                }
                feedback = RecoveryMessage(name, report.effects);
                EmitSignal(Events::Item::Used, {{"itemId", request.id}, {"targetId", key}});
                if (bag->Count(request.id) != count)
                {
                    EmitSignal(Events::Inventory::Changed, {{"itemId", request.id}, {"count", std::int64_t(bag->Count(request.id))}});
                }
            }
            Hud().UpdateValues();
            CloseMenu(menu);
            RefreshDetailMenu(request.menu, feedback);
            return {};
        }
        return "対象がいません。";
    });
    // MainMenu.json から Inventory と Magic を開く。C++ から直接開く PartyTarget も読み込んでおく。
    RequireMenu("MainMenu");
    RequireMenu("PartyTarget");
}

void FieldScene::ProcessInput(const toy::InputState& input)
{
    // GameFlow::ProcessInput がフェード完了後、UI が入力を占有していないときに呼ぶ。
    // MainMenu を開いた入力はここで消費し、それ以外は IScene の標準操作に渡す。
    if (input.Pressed(toy::Button::X) && !input.Down(toy::Button::L2) && OpenMenu("MainMenu"))
    {
        return;
    }
    IScene::ProcessInput(input);
}

std::vector<toy::kit::MenuAction> FieldScene::GetPauseMenuItems()
{
    if (std::string_view(GetSceneID()) == "Field" && !mGuardians->Has(Guardian::Inumaru))
    {
        return {};
    }
    return IScene::GetPauseMenuItems();
}

void FieldScene::OnLayoutLoaded()
{
    // 読み込み・検査済みの配置候補のうち、未加入の守護獣だけ生成を抑止する。
    for (const auto& guardian : kGuardians)
    {
        if (Companions().contains(guardian.companion) && !mGuardians->Accompanies(guardian.id, GetSceneID()))
        {
            RegisterCompanion(guardian.companion, [](const toy::kit::PlacementDesc&) {});
        }
    }
}

void FieldScene::TrackBoss(toy::kit::Character& boss)
{
    mBossBody = boss.GetTargetHandle();
    mBossId = boss.DefinitionId();
    mMissingTime = 0.f;
}

bool FieldScene::IsBoss(const toy::kit::Event& event) const
{
    // 通知配信前に退場しても照合できるよう、ハンドルの個体IDを使う。
    return event.source.instanceId != 0 && event.source.instanceId == mBossBody.InstanceId() &&
           event.source.definitionId == mBossId;
}

bool FieldScene::BossMissing(float dt)
{
    if (mBossBody.Resolve())
    {
        mMissingTime = 0.f;
        return false;
    }
    mMissingTime += dt;
    return mMissingTime >= 2.f;
}

void FieldScene::SpawnCharacters()
{
    // IScene::InitScene が開始フェーズを決めた後、NPC の配置前に呼ぶ。
    // Field と Snow の Layout.json はどちらも player.type で Characters/Momotaro.json を指定する。
    mPlayer = SpawnLayoutPlayer({}, {.requiresCombat = true});
    if (!mPlayer)
    {
        // GameFlow.json の Field と Snow はこのイベントで Title に戻る。
        EmitSignal("OniTaiji.PlayerSpawnFailed");
        return;
    }
    constexpr float kViewScale = 1.1f;
    if (auto* orbit = mPlayer->GetOrbitCamera())
    {
        orbit->SetDistanceScale(kViewScale);
    }
    if (auto* follow = mPlayer->GetFollowCamera())
    {
        follow->SetDistance(10.f * kViewScale, 4.f * kViewScale);
        follow->SetTargetDistance(10.f * kViewScale);
    }
    for (const auto& guardian : kGuardians)
    {
        if (std::string_view(GetSceneID()) != guardian.region)
        {
            continue;
        }
        mGuardian = &guardian;
        ConnectSlot(toy::kit::Events::Scenario::Finished, [this](const toy::kit::Event& event)
        {
            if (std::get<std::string>(event.payload.at("eventID")) == mGuardian->scenario)
            {
                SkipRecruitmentGreeting();
            }
        });
        OnEnemySpawned(guardian.enemy, [this](toy::kit::Character& boss)
        {
            TrackBoss(boss);
        });
        ConnectSlot(toy::kit::Events::Character::Died, [this](const toy::kit::Event& event)
        {
            if (Phases().Current() == "MidBoss" && IsBoss(event))
            {
                mDefeated = true;
            }
        });
        break;
    }
    if (GetSceneLayoutDesc()->debugDraw)
    {
        mPlayer->EnableSensorDebugLines();
    }
}

void FieldScene::UnloadScene()
{
    // IScene::Unload から呼ばれる。次のシーンに基準線を残さない。
    if (const auto* layout = GetSceneLayoutDesc(); layout && layout->debugDraw)
    {
        toy::DebugDraw::Clear();
    }
}

void FieldScene::SkipRecruitmentGreeting()
{
    if (mGreetingSkipped || !Dialogue() || !Dialogue()->Supports(mGuardian->scenario))
    {
        return;
    }
    // 初回の台本を残し、再会話の開始点だけをシーン内で切り替える。
    auto talk = GetScenario(mGuardian->scenario);
    if (talk.lines.contains(mGuardian->travel))
    {
        talk.start = mGuardian->travel;
        RegisterScenario(std::move(talk));
        mGreetingSkipped = true;
    }
}

void FieldScene::RegroupAtSummit()
{
    if (!mGuardian || mGuardian->id != Guardian::Sarukichi || !mPlayer || mPlayer->IsDefeated() ||
        (Phases().Current() != "Exploration" && Phases().Current() != "SummitReady"))
    {
        return;
    }
    // 峠で師匠の近くまで来たとき、折り返しに取り残された仲間を広場に呼び戻す。
    const auto& layout = *GetSceneLayoutDesc();
    const auto gate = std::ranges::find(layout.npcs, "Master", &toy::kit::PlacementDesc::targetId);
    if (gate == layout.npcs.end() || (mPlayer->GetPosition() - gate->position).LengthSq() > 25.f)
    {
        return;
    }
    constexpr float kRegroupDistance = 20.f;
    const auto party = PartyMembers();
    for (size_t i = 1; i < party.size(); ++i)
    {
        auto* ally = party[i].Resolve();
        if (!ally || ally->IsDefeated() ||
            (ally->GetPosition() - mPlayer->GetPosition()).LengthSq() <= kRegroupDistance * kRegroupDistance)
        {
            continue;
        }
        Vector3 point = gate->position + Vector3(-3.f * static_cast<float>(i), 0, -3.f);
        if (SnapToTop(point))
        {
            if (auto* character = dynamic_cast<toy::kit::Character*>(ally); character && character->Gravity())
            {
                character->Gravity()->StopAltitudeControl();
            }
            ally->SetPosition(point);
        }
    }
}

void FieldScene::UpdateGuardian(float dt)
{
    // 死亡通知をまとめて受け取った後で判定し、相打ちは敗北を優先する。
    if (!mGuardian || mFinished || !mPlayer || mPlayer->IsDefeated() || Phases().Current() != "MidBoss")
    {
        return;
    }
    if (mDefeated)
    {
        mFinished = true;
        if (!mGuardians->Recruit(mGuardian->id))
        {
            SkipRecruitmentGreeting();
        }
        EmitSignal("OniTaiji.GuardianDefeated");
    }
    else if (BossMissing(dt))
    {
        mFinished = true;
        ShowResult({.title = std::string(mGuardian->name) + "を配置できません", .retry = false, .titleScene = "Title"});
    }
}

void FieldScene::UpdateBeacons()
{
    if (std::string_view(GetSceneID()) != "Mountain" || !GetSceneLayoutDesc())
    {
        return;
    }
    for (const auto& item : GetSceneLayoutDesc()->staticObjects)
    {
        if (item.type != "Object/Beacon" || mLit.contains(item.targetId))
        {
            continue;
        }
        const auto& goals = Phases().Objectives();
        if (Phases().Current() == "Exploration"
            && (!goals.contains(item.targetId) || !goals.at(item.targetId).Complete()))
        {
            continue;
        }
        const auto* target = FindPreviewTarget(item.position);
        if (auto* body = target ? target->prefab.Resolve() : nullptr)
        {
            PlayParticle("Fire", body->GetPosition(), 1.f);
            mLit.insert(item.targetId);
        }
    }
}

void FieldScene::Update(float deltaTime)
{
    if (Phases().State() && mPlayer && !mPlayer->IsDefeated() && !mGroupFailed)
    {
        bool missing{};
        for (const auto& route : Phases().State()->transitions)
        {
            if (route.spawner.empty())
            {
                continue;
            }
            const auto& progress = Phases().Objectives().at(route.objective);
            if (!progress.required || progress.spawned < progress.required || progress.lost)
            {
                missing = true;
                mGroupMissingTime += deltaTime;
                if (mGroupMissingTime >= 2.f)
                {
                    mGroupFailed = true;
                    toy::LogError("Missing group %s (%d/%d, lost %d)", route.spawner.c_str(),
                                  progress.spawned, progress.required, progress.lost);
                    ShowResult({.title = "敵を配置できません", .titleScene = "Title"});
                }
                break;
            }
        }
        if (!missing)
        {
            mGroupMissingTime = 0.f;
        }
    }
    UpdateBeacons();
    RegroupAtSummit();
    UpdateGuardian(deltaTime);
    // ポーズ中を除き、IScene::Tick がプレイヤー更新後に呼ぶ。描画の有無は各 Layout.json の debugDraw に従う。
    if (!mPlayer || !GetSceneLayoutDesc()->debugDraw)
    {
        return;
    }

    // 高さ 0 と 5 に、X 軸と Z 軸に平行な基準線を描く。
    toy::DebugDraw::Clear();
    toy::DebugDraw::Ray(Vector3(0, 0, -100), Vector3::UnitZ, 200.0f);
    toy::DebugDraw::Ray(Vector3(0, 5, -100), Vector3::UnitZ, 200.0f);
    toy::DebugDraw::Ray(Vector3(-100, 0, 0), Vector3::UnitX, 200.0f);
    toy::DebugDraw::Ray(Vector3(-100, 5, 0), Vector3::UnitX, 200.0f);
}

} // namespace onitaiji
