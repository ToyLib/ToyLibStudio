#include "TestSupport.h"
#include "../../Game/OniTaiji/Actors/PlayerBehavior.h"

namespace tests {
void RunOniTaijiTests()
{
    const auto game = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() / "Game/OniTaiji";
    const auto player = toy::kit::character::ReadCharacter(game / "Studio/Characters/Toby.json");
    const auto registry = toy::kit::runtime::CharacterRegistry::ForProject(game, player);
    const auto graph = toy::kit::runtime::ReadDefinition(game / "Studio/StateGraphs/Player.json");
    registry.Validate(player, graph);

    // Designer で保存した割り当てにかかわらず、各 ID から C++ 版と Lua 版を生成できる。
    for (const std::string state : {"Field", "Battle"})
    {
        toy::kit::character::StateDefinition row{state, "OniTaiji." + state, {}, {}};
        const auto native = registry.Create(row, player.id);
        if (state == "Field")
            CHECK(dynamic_cast<onitaiji::PlayerField*>(native.get()));
        else
            CHECK(dynamic_cast<onitaiji::PlayerBattle*>(native.get()));

        CHECK(registry.behaviors.at(row.behavior).script == "Scripts/Player" + state + ".lua");
        row.implementation = "Lua";
        const auto script = registry.Create(row, player.id);
        CHECK(script->PrepareEnter().empty());
    }
}
} // namespace tests
