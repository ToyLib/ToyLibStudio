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

void FieldScene::SetupPlayerMenus(std::shared_ptr<toy::kit::Inventory> bag)
{
    using namespace toy::kit;
    BindInventory(bag);
    RegisterMenuProvider("PlayerInventory", [this, bag] {
        std::vector<MenuEntry> rows;
        for (const auto& stack : bag->Items())
        {
            const auto& item = *bag->Catalog().Find(stack.itemId);
            const bool enabled = mPlayer && item_use::CanUse(*bag, item.id, *mPlayer) == ItemUseResult::Success;
            rows.push_back({item.id, item.name, "× " + std::to_string(stack.count),
                            item.description, item.icon, enabled});
        }
        const auto status = mPlayer ? mPlayer->GetStatus() : std::nullopt;
        return MenuContent{status ? "HP " + std::to_string(status->hp) + " / " + std::to_string(status->maxHp) : "",
                           std::move(rows)};
    }, [this, bag](const std::string&, const std::string& id) -> std::string {
        if (!mPlayer) return "使用できません";
        const int count = bag->Count(id);
        const auto [result, healed] = item_use::Use(*bag, id, *mPlayer);
        if (result != ItemUseResult::Success) return "使用できません";
        Hud().UpdateValues();
        EmitSignal(Events::Item::Used, {{"itemId", id}, {"healed", std::int64_t(healed)}});
        if (bag->Count(id) != count)
            EmitSignal(Events::Inventory::Changed, {{"itemId", id}, {"count", std::int64_t(bag->Count(id))}});
        return "HPが" + std::to_string(healed) + "回復しました";
    });

    RegisterMenuProvider("PlayerMagic", [this] {
        MenuContent content;
        auto* player = PlayerRuntime();
        if (!player) return content;
        if (auto mp = player->Resource("MP").lock())
            content.status = "MP " + std::to_string(int(mp->pool.Value())) + " / " + Number(mp->pool.Max());
        for (const auto& skill : player->Skills())
        {
            if (skill.category != SkillCategory::Magic) continue;
            const auto result = skill_use::CanUseFromMenu(*player, skill.id);
            content.entries.push_back({skill.id, skill.name, skill.resource + " " + Number(skill.cost),
                skill.description + "\n再使用時間 " + Number(skill.cooldown) + "秒", skill.icon,
                result == SkillUseResult::Success, Reason(result)});
        }
        return content;
    }, [this](const std::string&, const std::string& id) -> std::string {
        auto* player = PlayerRuntime();
        if (!player) return "使用できません。";
        const auto [result, healed] = skill_use::UseFromMenu(*player, id);
        if (result != SkillUseResult::Success) return Reason(result);
        Hud().UpdateValues();
        EmitSignal(Events::Skill::Used, {{"skillId", id}, {"healed", std::int64_t(healed)}});
        return "HPが" + std::to_string(healed) + "回復しました";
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
