#include "ToyLib.h"
#include "FieldScene.h"
#include "KitCharacter/AttackAction.h"
#include <sstream>

namespace onitaiji {
namespace {
std::string Number(float value)
{
    std::ostringstream text;
    text << value;
    return text.str();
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
    case SkillUseResult::NoEffect: return "HPは満タンです。";
    }
    return "使用できません。";
}
} // namespace

std::string FieldScene::MemberName(const toy::kit::Character& member) const
{
    if (auto it = Players().find(member.DefinitionId()); it != Players().end() && !it->second.name.empty())
        return it->second.name;
    const auto& names = CharacterNames();
    const auto it = names.find(member.DefinitionId());
    return it != names.end() && !it->second.empty() ? it->second : member.DefinitionId();
}

void FieldScene::SetupPlayerMenus(std::shared_ptr<toy::kit::Inventory> bag)
{
    using namespace toy::kit;
    BindInventory(bag);
    auto choose = [this](PendingUse request) -> std::string {
        pendingUse = std::move(request);
        return OpenMenu("PartyTarget") ? "" : "対象を選べません。";
    };
    RegisterMenuProvider("PlayerInventory", [this, bag] {
        MenuContent content;
        const auto party = PartyMembers();
        if (mPlayer)
            if (const auto hp = mPlayer->GetStatus())
                content.status = "HP " + std::to_string(hp->hp) + " / " + std::to_string(hp->maxHp);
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
    }, [bag, choose](const std::string& menu, const std::string& id) {
        return choose({menu, id, bag->Catalog().Find(id)->name, false});
    });

    RegisterMenuProvider("PlayerMagic", [this] {
        MenuContent content;
        auto* player = PlayerRuntime();
        if (!player) return content;
        if (auto mp = player->Resource("MP").lock())
            content.status = "MP " + std::to_string(int(mp->pool.Value())) + " / " + Number(mp->pool.Max());
        const auto party = PartyMembers();
        for (const auto& skill : player->Skills())
        {
            if (skill.category != SkillCategory::Magic) continue;
            auto result = SkillUseResult::InvalidTarget;
            for (const auto& handle : party)
            {
                auto* target = dynamic_cast<Character*>(handle.Resolve());
                if (!target) continue;
                result = skill_use::CanUseFromMenu(*player, skill.id, *target);
                if (result != SkillUseResult::NoEffect && result != SkillUseResult::InvalidTarget) break;
            }
            content.entries.push_back({skill.id, skill.name, skill.resource + " " + Number(skill.cost),
                skill.description + "\n再使用時間 " + Number(skill.cooldown) + "秒", skill.icon,
                result == SkillUseResult::Success, Reason(result)});
        }
        return content;
    }, [this, choose](const std::string& menu, const std::string& id) -> std::string {
        if (auto* player = PlayerRuntime())
            for (const auto& skill : player->Skills())
                if (skill.id == id) return choose({menu, id, skill.name, true});
        return "使用できません。";
    });

    RegisterMenuProvider("PartyMembers", [this, bag] {
        MenuContent content;
        if (!IsMenuOpen(pendingUse.menu)) return content;
        content.status = pendingUse.label;
        auto* caster = PlayerRuntime();
        for (const auto& handle : PartyMembers())
        {
            auto* target = dynamic_cast<Character*>(handle.Resolve());
            if (!target) continue;
            const auto hp = target->GetStatus();
            const auto value = hp ? "HP " + std::to_string(hp->hp) + " / " + std::to_string(hp->maxHp) : "—";
            std::string reason;
            if (pendingUse.magic)
                reason = caster ? Reason(skill_use::CanUseFromMenu(*caster, pendingUse.id, *target)) : "使用できません。";
            else if (item_use::CanUse(*bag, pendingUse.id, *target) != ItemUseResult::Success)
                reason = hp && hp->hp == hp->maxHp ? "HPは満タンです。" : "使用できません。";
            content.entries.push_back({std::to_string(handle.InstanceId()), MemberName(*target), value,
                                       {}, {}, reason.empty(), reason});
        }
        return content;
    }, [this, bag](const std::string& menu, const std::string& key) -> std::string {
        const auto request = pendingUse;
        if (!IsMenuOpen(request.menu)) return "使用できません。";
        for (const auto& handle : PartyMembers())
        {
            if (std::to_string(handle.InstanceId()) != key) continue;
            auto* target = dynamic_cast<Character*>(handle.Resolve());
            if (!target) break;
            const auto name = MemberName(*target);
            int healed;
            if (request.magic)
            {
                auto* caster = PlayerRuntime();
                if (!caster) break;
                const auto report = skill_use::UseFromMenu(*caster, request.id, *target);
                if (report.result != SkillUseResult::Success) return Reason(report.result);
                healed = report.healed;
                EmitSignal(Events::Skill::Used, {{"skillId", request.id}, {"healed", std::int64_t(healed)}, {"targetId", key}});
            }
            else
            {
                const int count = bag->Count(request.id);
                const auto report = item_use::Use(*bag, request.id, *target);
                if (report.result != ItemUseResult::Success) return "使用できません。";
                healed = report.healed;
                EmitSignal(Events::Item::Used, {{"itemId", request.id}, {"healed", std::int64_t(healed)}, {"targetId", key}});
                if (bag->Count(request.id) != count)
                    EmitSignal(Events::Inventory::Changed, {{"itemId", request.id}, {"count", std::int64_t(bag->Count(request.id))}});
            }
            Hud().UpdateValues();
            CloseMenu(menu);
            RefreshDetailMenu(request.menu, name + "のHPが" + std::to_string(healed) + "回復しました");
            return {};
        }
        return "対象がいません。";
    });
}

void FieldScene::ProcessInput(const toy::InputState& input)
{
    if (input.Pressed(toy::Button::X) && !input.Down(toy::Button::L2) && OpenMenu("MainMenu")) return;
    IScene::ProcessInput(input);
}

void FieldScene::SpawnCharacters()
{
    mPlayer = SpawnLayoutPlayer({}, {.requiresCombat = true});
    if (!mPlayer)
    {
        EmitSignal("OniTaiji.PlayerSpawnFailed");
        return;
    }
    if (GetSceneLayoutDesc()->debugDraw) mPlayer->EnableSensorDebugLines();
}

void FieldScene::UnloadScene()
{
    if (const auto* layout = GetSceneLayoutDesc(); layout && layout->debugDraw) toy::DebugDraw::Clear();
}

// 原点を通る基準線を描き直す。
void FieldScene::Update(float /*deltaTime*/)
{
    if (!mPlayer || !GetSceneLayoutDesc()->debugDraw)
    {
        return;
    }

    // 地面付近と高さ 5 の二段に、原点を通る X・Z 方向の基準線を描く。
    toy::DebugDraw::Clear();
    toy::DebugDraw::Ray(Vector3(0, 0, -100), Vector3::UnitZ, 200.0f);
    toy::DebugDraw::Ray(Vector3(0, 5, -100), Vector3::UnitZ, 200.0f);
    toy::DebugDraw::Ray(Vector3(-100, 0, 0), Vector3::UnitX, 200.0f);
    toy::DebugDraw::Ray(Vector3(-100, 5, 0), Vector3::UnitX, 200.0f);
}

} // namespace onitaiji
