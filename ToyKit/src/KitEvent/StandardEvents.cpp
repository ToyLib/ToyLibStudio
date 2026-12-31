#include "KitEvent/StandardEvents.h"
#include "KitCharacter/Definition/CharacterDesc.h"
#include <iterator>

namespace toy::kit {
std::span<const EventDesc> StandardEvents()
{
    using Type = EventFieldType;
    static const EventFieldDesc role{"role", Type::String, true,
        {std::begin(character::RoleNames), std::end(character::RoleNames)}};
    static const EventFieldDesc scene{"sceneId", Type::String};
    static const EventFieldDesc phase{"phaseId", Type::String};
    static const EventFieldDesc scenario{"eventID", Type::String};

    // 退出時にも届くよう、Scene と Phase の境界通知は親の範囲に送る。
    static const EventDesc definitions[] = {
        {Events::Interaction::Activated, "配置への操作が成立した", EventScope::Scene, {{"placementId", Type::String}}},
        {Events::Attack::Hit, "攻撃で HP を減らした", EventScope::Scene,
            {{"victimId", Type::String}, {"victimInstanceId", Type::String},
             {"amount", Type::Integer}, {"remainingHp", Type::Integer}}},
        {Events::Character::Greeted, "挨拶した", EventScope::Self, {}},
        {Events::Character::ExitRequested, "指定した個体に退場を要求した", EventScope::Target, {}},
        {Events::Character::Exited, "キャラクターが退場した", EventScope::Scene, {role}},
        {Events::Character::Died, "キャラクターが死亡した", EventScope::Scene, {role}},
        {Events::Character::Damaged, "キャラクターがダメージを受けた", EventScope::Scene,
            {role, {"amount", Type::Integer}, {"remainingHp", Type::Integer}}},
        {Events::Status::HPChanged, "HP が変化した", EventScope::Scene,
            {role, {"previousHp", Type::Integer}, {"currentHp", Type::Integer}}},
        {Events::Item::Collected, "アイテムを取得した", EventScope::Scene,
            {{"itemId", Type::String}, {"collectorId", Type::String, false}, {"dropId", Type::String, false}}},
        {Events::Skill::Used, "技を使用した", EventScope::Scene,
            {{"skillId", Type::String}, {"targetId", Type::String}}},
        {Events::Item::Used, "アイテムを使用した", EventScope::Scene,
            {{"itemId", Type::String}, {"targetId", Type::String}}},
        {Events::Inventory::Changed, "変更後の所持数", EventScope::Scene,
            {{"itemId", Type::String}, {"count", Type::Integer}}},
        {Events::Inventory::Full, "所持上限のため取得できなかった", EventScope::Scene,
            {{"itemId", Type::String}}},
        {Events::Phase::ScreenFinished, "画面演出が終了した", EventScope::Scene, {scene, phase}},
        {Events::Phase::Entered, "フェーズに入った", EventScope::Scene, {scene, phase}},
        {Events::Phase::Exited, "フェーズを出た", EventScope::Scene, {scene, phase}},
        {Events::Scene::Entered, "シーンに入った", EventScope::Game, {scene}},
        {Events::Scene::Exited, "シーンを出た", EventScope::Game, {scene}},
        {Events::Scenario::Started, "会話を開始した", EventScope::Scene, {scenario}},
        {Events::Scenario::LineShown, "会話の行を表示した", EventScope::Scene, {scenario, {"lineId", Type::String}}},
        {Events::Scenario::Finished, "会話を終了した", EventScope::Scene, {scenario}}
    };
    return definitions;
}
} // namespace toy::kit
