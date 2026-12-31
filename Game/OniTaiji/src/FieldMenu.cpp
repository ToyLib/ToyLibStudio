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

// HP 回復アイテムは、習得済みの最初の HP 回復技と同じ演出を使う。
void ShowItemRecovery(toy::kit::runtime::CharacterRuntime& player, toy::kit::TargetHandle target)
{
    using namespace toy::kit;
    for (const auto& skill : player.Skills())
    {
        if (skill.type == SkillType::Heal && !skill.projectile.empty() &&
            std::ranges::find(skill.effects, GameplayEffectType::HealHP, &GameplayEffectDesc::type) != skill.effects.end())
        {
            player.RequestEffect(skill.projectile, target);
            return;
        }
    }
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

void FieldScene::BindBossGauge(std::string phase, std::string name)
{
    Hud().BindGauge("BossHP", [this, name = std::move(name)](toy::kit::HudGauge& gauge, const Vector3&)
    {
        const auto* boss = dynamic_cast<const toy::kit::Character*>(mBossBody.Resolve());
        if (const auto hp = boss ? boss->GetStatus() : std::nullopt)
        {
            gauge.SetRatio(hp->maxHp > 0 ? float(hp->hp) / hp->maxHp : 0.f);
            gauge.SetText(name + "  " + std::to_string(hp->hp) + " / " + std::to_string(hp->maxHp));
        }
    });
    Hud().ShowGaugeWhen("BossHP", [this, phase = std::move(phase)]
    {
        return Phases().Current() == phase && !mDefeated && mBossBody.Resolve();
    });
}

std::string FieldScene::MemberName(const toy::kit::Character& member) const
{
    if (auto it = Players().find(member.DefinitionId()); it != Players().end() && !it->second.name.empty())
    {
        return it->second.name;
    }
    const auto& names = CharacterNames();
    const auto it = names.find(member.DefinitionId());
    if (it != names.end() && !it->second.empty())
    {
        return it->second;
    }
    // 村の防衛戦では仲間の生成を手動登録するため、自動登録名が残らない。
    for (const auto& guardian : kGuardians)
    {
        if (member.DefinitionId() == guardian.companion)
        {
            return guardian.name;
        }
    }
    return member.DefinitionId();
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
    BindObjectiveHUD();
    BindCommandBar();
    if (mGuardian)
    {
        BindBossGauge("MidBoss", mGuardian->name);
    }
    for (const auto& guardian : kGuardians)
    {
        if (std::ranges::none_of(GetSceneLayoutDesc()->companions, [&](const auto& item)
            { return item.type == guardian.companion; }))
        {
            continue;
        }
        const auto id = std::string(guardian.enemy) + "HP";
        // 出現演出中や退場後はパーティーにいないため、現在の同行者から探す。
        auto findMember = [this, type = guardian.companion]() -> const Character*
        {
            for (const auto& handle : PartyMembers())
            {
                auto* member = dynamic_cast<const Character*>(handle.Resolve());
                if (member && member->DefinitionId() == type && member->GetStatus())
                {
                    return member;
                }
            }
            return nullptr;
        };
        Hud().BindGauge(id, [findMember](HudGauge& gauge, const Vector3&)
        {
            if (const auto* member = findMember())
            {
                const auto hp = member->GetStatus();
                gauge.SetValue(hp->hp, hp->maxHp);
            }
        });
        Hud().ShowGaugeWhen(id, [findMember] { return findMember() != nullptr; });
    }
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
            if (item.id == "Peach" && mProgress->PeachPowersUnlocked())
            {
                content.entries.push_back({item.id, "三つの桃", "L2＋方向キー",
                    "L2＋←　生命で回復　　L2＋↑　記憶で印を発見\nL2＋→　破邪で近くの印を浄化", item.icon,
                    false, "L2を押しながら方向キーで使います。"});
                continue;
            }
            const bool enabled = std::ranges::any_of(party, [&](const TargetHandle& handle) {
                auto* target = dynamic_cast<Character*>(handle.Resolve());
                return target && item_use::CanUse(*bag, item.id, *target) == ItemUseResult::Success;
            });
            content.entries.push_back({item.id, item.name, "× " + std::to_string(stack.count),
                item.description, item.icon, enabled, enabled ? "" : (item.use ? "使える対象がいません。" : "今は使えません。")});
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
            effect::AppliedEffects applied;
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
                applied = report.effects;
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
                applied = report.effects;
                if (auto* player = PlayerRuntime(); player && applied.Amount(GameplayEffectType::HealHP) > 0)
                {
                    ShowItemRecovery(*player, handle);
                }
                EmitSignal(Events::Item::Used, {{"itemId", request.id}, {"targetId", key}});
                if (bag->Count(request.id) != count)
                {
                    EmitSignal(Events::Inventory::Changed, {{"itemId", request.id}, {"count", std::int64_t(bag->Count(request.id))}});
                }
            }
            Hud().UpdateValues();
            CloseMenu(menu);
            RefreshDetailMenu(request.menu, RecoveryMessage(name, applied));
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
        BlockCommandInput();
        return;
    }
    if (input.Down(toy::Button::L2) && CanUsePeaches())
    {
        UsePeach(input);
    }
    ReadCommandInput(input);
    IScene::ProcessInput(input);
}

bool FieldScene::CanTravel() const
{
    return Phases().Current() == "Revisit";
}

std::vector<toy::kit::MenuAction> FieldScene::GetPauseMenuItems()
{
    if (CanTravel())
    {
        std::vector<toy::kit::MenuAction> travel;
        auto add = [&](const char* scene, const char* label, const char* event)
        {
            if (std::string_view(GetSceneID()) != scene)
            {
                travel.push_back({label, [this, event] { EmitSignal(event); }});
            }
        };
        add("Field", "草原へ向かう", "OniTaiji.GoField");
        add("Snow", "雪原へ向かう", "OniTaiji.GoSnow");
        add("Mountain", "山岳へ向かう", "OniTaiji.GoMountain");
        add("Village", "村へ帰る", "OniTaiji.GoVillage");
        return travel;
    }
    if (std::string_view(GetSceneID()) == "Field" && !mProgress->Recruits().Has(Guardian::Inumaru))
    {
        return {};
    }
    return IScene::GetPauseMenuItems();
}

} // namespace onitaiji
