#include "FieldScene.h"

namespace onitaiji {

void FieldScene::BindObjectiveHUD()
{
    Hud().BindText("Objective", [this]() -> std::string
    {
        const auto& phase = Phases().Current();
        const auto& goals = Phases().Objectives();
        if (mPeachNotice > 0.f)
        {
            return "桃を手に入れた！　" + std::to_string(bag->Count("Peach")) + " / 3";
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

void FieldScene::CollectStagePeach()
{
    if (!bag || !mGuardian || mGuardians->HasPeach(mGuardian->id))
    {
        return;
    }
    const auto id = mGuardian->id;
    const auto& phase = Phases().Current();
    if (phase != (id == Guardian::Sarukichi ? "SummitReady" : "MidBoss"))
    {
        return;
    }
    // 草原だけは拾う操作で既に所持品に入っている。
    if (id == Guardian::Inumaru ? !bag->Has("Peach") : !bag->Add("Peach"))
    {
        return;
    }
    mGuardians->RecordPeach(id);
    mSnapshot = *bag;
    mPeachNotice = 3.f;
    if (id != Guardian::Inumaru)
    {
        EmitSignal(toy::kit::Events::Inventory::Changed,
            {{"itemId", std::string("Peach")}, {"count", std::int64_t(bag->Count("Peach"))}});
    }
}

void FieldScene::CheckObjectives()
{
    if (Phases().State() && mPlayer && !mPlayer->IsDefeated() && !mGroupFailed)
    {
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
