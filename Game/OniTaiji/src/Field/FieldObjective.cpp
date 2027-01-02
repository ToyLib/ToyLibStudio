#include "../Audio/EventSound.h"
#include "FieldScene.h"
#include <cmath>
#include "Utils/Log.h"

namespace onitaiji {

namespace
{
// 演出字幕の「話者名＋かぎ括弧」を取り出す。前後の地名、残数、操作案内は目標欄に残す。
std::string ExtractSpeech(std::string& objective)
{
    constexpr std::string_view kSpace = "　";
    constexpr std::string_view kClose = "」";
    std::string message;
    while (true)
    {
        const auto open = objective.find("「");
        if (open == std::string::npos)
        {
            break;
        }
        const auto separator = objective.rfind(kSpace, open);
        const auto start = separator == std::string::npos ? 0 : separator + kSpace.size();
        const auto close = objective.find(kClose, open);
        if (start == open || close == std::string::npos)
        {
            break;
        }
        const auto end = close + kClose.size();
        const auto rest = std::string_view(objective).substr(end);
        if (!rest.empty() && !rest.starts_with(kSpace))
        {
            break;
        }
        if (!message.empty())
        {
            message += '\n';
        }
        message.append(objective, start, end - start);
        if (rest.empty())
        {
            objective.erase(start == 0 ? 0 : separator);
        }
        else
        {
            objective.erase(start, end + kSpace.size() - start);
        }
    }
    return message;
}
}

void FieldScene::BindObjectiveHUD()
{
    BindObjectiveText();
    const auto visible = [this]()
    {
        return !mGroupFailed && mPlayer && mPlayer->GetStatus() && mPlayer->GetStatus()->hp > 0
            && (!Dialogue() || !Dialogue()->IsPlaying());
    };
    Hud().ShowTextWhen("Objective", [visible](auto&) { return visible(); });
    Hud().BindText("Objective", [this, visible]()
    {
        std::string caption;
        auto objective = mObjectiveText && visible() ? mObjectiveText(caption) : std::string{};
        if (auto* dialogue = Dialogue())
        {
            dialogue->SetCaption(caption.empty() ? ExtractSpeech(objective) : caption);
        }
        return objective;
    });
}

void FieldScene::BindObjectiveText()
{
    mObjectiveText = [this](std::string&) -> std::string
    {
        const auto& phase = Phases().Current();
        const auto& goals = Phases().Objectives();
        if (phase == "Revisit")
        {
            const std::string_view scene = GetSceneID();
            const std::string area = scene == "Field" ? "草原" : scene == "Snow" ? "雪原" : "山岳";
            const auto travel = "　［" + ButtonLabel(toy::Button::Start) + "］移動・帰村";
            if (mProgress->ReturningHome())
            {
                return "犬丸と村へ戻ろう　［" + ButtonLabel(toy::Button::Start) + "］村へ帰る";
            }
            if (mHintTime > 0.f)
            {
                return mPeachHint;
            }
            if (mProgress->IsPurified(mGuardian->id))
            {
                return area + "　黒い印を浄化した" + travel;
            }
            const std::string landmark = scene == "Field" ? "御神木" : scene == "Snow" ? "雪の鳥居" : "山頂の鳥居";
            if (mRevealTime > 0.f)
            {
                return landmark + "の前の印に近づき、" + CommandLabel(toy::Button::DPadRight) + "で浄化　残り" +
                    std::to_string(static_cast<int>(std::ceil(mRevealTime))) + "秒";
            }
            return area + "　" + landmark + "の前で" + CommandLabel(toy::Button::DPadUp) + "を使おう" + travel;
        }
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
                + "　西の雪猿 残り"
                + std::to_string(west.required - west.current) + "　東の霜鬼 残り"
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
    };
}

void FieldScene::UpdateStagePeach()
{
    const auto& goals = Phases().Objectives();
    if (!mPeachAnnounced && goals.contains("Peaches") && Drops("FieldPeaches").available)
    {
        mPeachAnnounced = true;
        sound::kAppear.Play(GetApp());
    }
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
        sound::kAppear.Play(GetApp());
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
