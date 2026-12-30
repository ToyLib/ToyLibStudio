#include "FieldScene.h"
#include "Utils/Log.h"
#include <algorithm>

namespace onitaiji {

void FieldScene::BindObjectiveHUD()
{
    const bool village = std::string_view(GetSceneID()) == "Village";
    if (village)
    {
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
    }
    Hud().BindText("Objective", [this, village]() -> std::string
    {
        const auto& phase = Phases().Current();
        const auto& goals = Phases().Objectives();
        if (mPeachNotice > 0.f)
        {
            return "桃を手に入れた！　" + std::to_string(bag->Count("Peach")) + " / 3";
        }
        if (village && phase == "HomeAgain")
        {
            return "故郷の村　帰郷の章を終えた　自由に散策しよう";
        }
        if (village && (phase == "Home" || phase == "OldPromise"))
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
        if (!mStagePeach.targetId.empty() && !mProgress->HasPeach(mGuardian->id))
        {
            return "桃が現れた！　桃を拾おう";
        }
        if (goals.contains("LowerFire"))
        {
            std::string hint;
            int lit{};
            for (const auto& [id, goal] : goals)
            {
                if (id == "StagePeach")
                {
                    continue;
                }
                if (goal.Complete())
                {
                    ++lit;
                }
                else
                {
                    hint += id == "LowerFire" ? " 登山口" : id == "MiddleFire" ? " 中腹" : " 上の折り返し";
                }
            }
            return "青いかがり火を灯せ " + std::to_string(lit) + " / " + std::to_string(goals.size() - goals.count("StagePeach")) + hint;
        }
        if (goals.contains("DinoCamp") && goals.contains("OrcCamp"))
        {
            const auto& west = goals.at("DinoCamp");
            const auto& east = goals.at("OrcCamp");
            return "拠点制圧 " + std::to_string(west.Complete() + east.Complete()) + " / " + std::to_string(goals.size() - goals.count("StagePeach"))
                + "　西のディノ 残り"
                + std::to_string(west.required - west.current) + "　東のオーク 残り"
                + std::to_string(east.required - east.current);
        }
        if (auto it = goals.find("Peaches"); it != goals.end())
        {
            const auto drops = Drops("FieldPeaches");
            auto text = "桃を取り戻そう　" + std::to_string(it->second.current) + " / " + std::to_string(it->second.required)
                + "　残りの敵 " + std::to_string(drops.remaining) + "体";
            if (drops.available)
            {
                text += "　落ちた桃を拾おう（地面に" + std::to_string(drops.available) + "個）";
            }
            return text;
        }
        return {};
    });
    Hud().ShowTextWhen("Objective", [this](auto&)
    {
        return !mGroupFailed && mPlayer && mPlayer->GetStatus() && mPlayer->GetStatus()->hp > 0
            && (!Dialogue() || !Dialogue()->IsPlaying());
    });
}

void FieldScene::UpdateStagePeach()
{
    const auto& goals = Phases().Objectives();
    const auto peach = goals.find("StagePeach");
    if (!mGuardian || peach == goals.end() || peach->second.Complete())
    {
        return;
    }
    if (mProgress->HasPeach(mGuardian->id))
    {
        EmitSignal("OniTaiji.PeachSecured");
        return;
    }
    if (!mStagePeach.targetId.empty() || !mPlayer->IsGrounded())
    {
        return;
    }
    for (const auto& [id, goal] : goals)
    {
        if (id != "StagePeach" && !goal.Complete())
        {
            return;
        }
    }
    const auto feet = mPlayer->GetPosition();
    mStagePeach.targetId = "StagePeach";
    mStagePeach.type = "Object/Peach";
    mStagePeach.position = feet + mPlayer->GetForward() * 1.5f;
    if (PlaceCollectible(mStagePeach, feet))
    {
        return;
    }
    mGroupFailed = true;
    ShowResult({.title = "桃を配置できません", .titleScene = "Title"});
}

void FieldScene::CheckObjectives()
{
    if (Phases().State() && mPlayer && !mPlayer->IsDefeated() && !mGroupFailed)
    {
        UpdateStagePeach();
        if (const auto group = Phases().MissingGroup(2.f); !group.empty() || DropFailed())
        {
            mGroupFailed = true;
            if (DropFailed())
            {
                ShowResult({.title = "桃を配置できません", .titleScene = "Title"});
                return;
            }
            toy::LogError("Missing group %s", group.c_str());
            ShowResult({.title = "敵を配置できません", .titleScene = "Title"});
            return;
        }
    }
}

} // namespace onitaiji
