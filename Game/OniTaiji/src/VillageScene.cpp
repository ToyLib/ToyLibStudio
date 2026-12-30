#include "VillageScene.h"
#include "Utils/Log.h"
#include <algorithm>

namespace onitaiji
{

void VillageScene::BindObjectiveText()
{
    // 帰郷時と祠を調べた後の両方で、祖父母の会話目標が必要になる。
    const auto& phases = Phases().Desc().phases;
    for (const auto* phase : {"Home", "OldPromise"})
    {
        const auto state = phases.find(phase);
        for (const auto* id : {"Grandfather", "Grandmother"})
        {
            if (state == phases.end() || std::ranges::none_of(state->second.transitions,
                [id](const auto& transition) { return transition.objective == id; }))
            {
                toy::LogError("Village: missing objective %s/%s", phase, id);
                RequestChange("Title");
                return;
            }
        }
    }

    Hud().BindText("Objective", [this]() -> std::string
    {
        const auto& phase = Phases().Current();
        const auto& goals = Phases().Objectives();
        if (phase == "HomeAgain")
        {
            return "故郷の村　帰郷の章を終えた　自由に散策しよう";
        }
        if (phase == "Home" || phase == "OldPromise")
        {
            if (auto it = goals.find("Grandfather"); it != goals.end() && it->second.Complete())
            {
                return "井戸のそばのお婆さんに話しかけよう";
            }
            if (auto it = goals.find("Grandmother"); it != goals.end() && it->second.Complete())
            {
                return "茅葺きの家の前のお爺さんに話しかけよう";
            }
            return phase == "Home" ? "故郷の村　お爺さんとお婆さんにただいまを言おう"
                                   : "師匠と同じ桃の紋だ……　二人に話を聞いてみよう";
        }
        if (phase == "FindShrine")
        {
            return "石灯籠をたどり、村の奥の祠を調べよう";
        }
        return {};
    });
}

} // namespace onitaiji
