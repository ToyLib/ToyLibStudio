#include "TestSupport.h"
#include "../../Game/OniTaiji/Entry.h"
#include "../../Game/OniTaiji/src/TobyBehavior.h"

namespace tests {
void RunOniTaijiTests()
{
    const auto game = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() / "Game/OniTaiji";
    const auto player = toy::kit::character::ReadCharacter(game / "Studio/Characters/Toby.json");
    const auto registry = toy::kit::runtime::CharacterRegistry::ForProject(game, player);
    const auto graph = toy::kit::runtime::ReadDefinition(game / "Studio/StateGraphs/Toby.json");
    registry.Validate(player, graph);
    const auto& native = registry.nativeGraphs.at("Toby");
    registry.Validate(player, native);
    CHECK(native.initial == "Field" && native.states.size() == 4);
    CHECK(native.transitions.front().operation == toy::kit::runtime::Operation::Reset);
    CHECK(native.transitions.at(2).operation == toy::kit::runtime::Operation::Pop);
    // Designer が先に取得した登録内容と、ゲーム起動後の登録内容が一致する。
    CHECK(!registry.offline && registry.actions.contains("OniTaiji.Toby.Slash"));
    CHECK(!registry.actions.contains("StarRelay.Magnet"));
    const auto before = registry.Metadata("OniTaiji");
    {
        game_entry::OniTaiji::Application gameApp;
    }
    CHECK(toy::kit::runtime::CharacterRegistry::ForProject(game, player).Metadata("OniTaiji") == before);

    // Designer で保存した割り当てにかかわらず、各 ID から C++ 版と Lua 版を生成できる。
    for (const std::string state : {"Field", "Battle"})
    {
        toy::kit::character::StateDefinition row{state, "OniTaiji.Toby." + state, {}, {}};
        const auto native = registry.Create(row, player.id);
        if (state == "Field")
            CHECK(dynamic_cast<onitaiji::TobyField*>(native.get()));
        else
            CHECK(dynamic_cast<onitaiji::TobyBattle*>(native.get()));

        CHECK(registry.behaviors.at(row.behavior).script == "Toby_" + state + ".lua");
        row.implementation = "Lua";
        const auto script = registry.Create(row, player.id);
        CHECK(script->PrepareEnter().empty());
    }
}
} // namespace tests
