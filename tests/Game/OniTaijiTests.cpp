#include "KitStudio/GearPaths.h"
#include "TestSupport.h"
#include "KitCharacter/StateMachinePresets.h"
#include "../../Game/OniTaiji/Entry.h"
#include "../../Game/OniTaiji/src/MomotaroBehavior.h"

namespace tests {
void RunOniTaijiTests()
{
    const auto game = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() / "Game/OniTaiji";
    toy::AssetManager assets;
    toy::kit::GearPaths::Mount(assets, game);
    // Designer に提示する全候補が実際の役割で初期化できることを確認する。
    for (const auto* name : {"Momotaro", "Master", "Orc", "Ninja"})
    {
        const auto actor = toy::kit::character::ReadCharacter(game / "KitGear/Characters" / (std::string(name) + ".json"));
        const auto kit = toy::kit::runtime::CharacterRegistry::ForRuntime(assets, actor);
        const auto designer = toy::kit::runtime::CharacterRegistry::ForProject(game, actor);
        CHECK(kit.status.read && kit.status.read == designer.status.read);
        CHECK(kit.status.initialize && kit.status.initialize == designer.status.initialize);
        const auto status = kit.status.read(actor.parameters);
        if (actor.id == "Master")
        {
            CHECK(!status);
        }
        else
        {
            CHECK(status && status->maxHp == (actor.id == "Orc" ? 50 : 100));
            CHECK(status->hp == status->maxHp && !status->defeated);
            CHECK(status->despawnOnDeath == (actor.id != "Ninja"));
            auto values = actor.parameters;
            values.SetInt("hp", 0);
            CHECK(designer.status.read(values)->defeated);
        }
        std::set<std::string> choices;
        for (const auto& preset : toy::kit::StateMachinePresets())
        {
            if (!preset.Supports(actor.role))
            {
                continue;
            }
            CHECK(choices.insert(preset.name).second);
            auto graph = preset.build(kit.GraphId(actor));
            kit.Validate(actor, graph);
            for (const auto& row : graph.states)
            {
                CHECK(kit.Create(row, actor.id)->PrepareEnter().empty());
            }
            graph.states.clear();
            CHECK(!preset.build(kit.GraphId(actor)).states.empty());
        }
        CHECK(choices.contains("Empty") && choices.contains("Idle"));
        CHECK(choices.size() == (actor.id == "Orc" ? 4 : 3));
    }
    struct Swimmer final : toy::kit::PlayerStateMachine
    {
        void Configure() override
        {
            State("Field").Behavior("ToyKit.Idle").On("EnterWater", "Swim");
            State("Swim").Lua("Game.Swim").On("LeaveWater", "Field");
        }
    };
    const auto swimmer = Swimmer{}.Build("Swimmer");
    CHECK(swimmer.states.size() == 5 && swimmer.transitions.size() == 7);
    CHECK(swimmer.states.front().behavior == "ToyKit.Idle" && swimmer.states.back().implementation == "Lua");

    const auto player = toy::kit::character::ReadCharacter(game / "KitGear/Characters/Momotaro.json");
    const auto registry = toy::kit::runtime::CharacterRegistry::ForProject(game, player);
    CHECK(player.stateGraph.empty() && registry.GraphId(player) == "Momotaro");
    CHECK(toy::kit::character::CharacterJson(player).find("stateGraph") == std::string::npos);
    const auto& native = registry.nativeGraphs.at("Momotaro");
    registry.Validate(player, native);
    for (const auto& state : native.states)
    {
        CHECK(state.implementation == "C++");
    }
    CHECK(native.initial == "Field" && native.states.size() == 4);
    CHECK(native.transitions.front().operation == toy::kit::runtime::Operation::Reset);
    CHECK(native.transitions.at(2).operation == toy::kit::runtime::Operation::Pop);
    // Designer が先に取得した登録内容と、ゲーム起動後の登録内容が一致する。
    CHECK(!registry.offline && registry.actions.contains("ToyKit.Melee"));
    CHECK(!registry.actions.contains("StarRelay.Magnet"));
    const auto& melee = registry.actions.at("ToyKit.Melee");
    CHECK(melee.Ongoing() && melee.policy.cancelOnDamage && !melee.policy.interruptible);
    CHECK(melee.policy.channels.contains("Movement") && melee.policy.channels.contains("UpperBody"));
    auto peaceful = player;
    peaceful.combat.reset();
    toy::kit::runtime::CharacterRegistry unarmed;
    unarmed.Standard(peaceful);
    CHECK(!unarmed.actions.contains("ToyKit.Melee"));
    const auto before = registry.Metadata("OniTaiji");
    {
        game_entry::OniTaiji::Application gameApp;
        CHECK(gameApp.GetAssetManager()->ResolvePath(toy::Mount::KitGear, "GameFlow.json")
              == "Game/OniTaiji/KitGear/GameFlow.json");
    }
    CHECK(toy::kit::runtime::CharacterRegistry::ForProject(game, player).Metadata("OniTaiji") == before);

    // Designer で保存した割り当てにかかわらず、各 ID から C++ 版と Lua 版を生成できる。
    for (const std::string state : {"Field", "Battle"})
    {
        toy::kit::character::StateDefinition row{state, "OniTaiji.Momotaro." + state, {}, {}};
        const auto native = registry.Create(row, player.id);
        if (state == "Field")
        {
            CHECK(dynamic_cast<onitaiji::MomotaroField*>(native.get()));
        }
        else
        {
            CHECK(dynamic_cast<onitaiji::MomotaroBattle*>(native.get()));
        }

        CHECK(registry.behaviors.at(row.behavior).script == "Momotaro_" + state + ".lua");
        row.implementation = "Lua";
        const auto script = registry.Create(row, player.id);
        CHECK(script->PrepareEnter().empty());
    }
}
} // namespace tests
