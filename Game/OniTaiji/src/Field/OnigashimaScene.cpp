#include "OnigashimaScene.h"
#include "KitUI/HUD/HudWidgets.h"
#include <algorithm>

namespace onitaiji {

namespace
{
bool InsideGate(std::string_view phase)
{
    return phase == "GateReady" || phase == "Duel" || phase == "Victory";
}
}

void OnigashimaScene::Update(float dt)
{
    FieldScene::Update(dt);
    if (mFinished || !mPlayer || mGroupFailed || mLost)
    {
        return;
    }
    if (!mPlayer->IsDefeated())
    {
        if (Phases().Current() == "Arrival" && mPlayer->GetPosition().z <= 21.f)
        {
            EmitSignal("OniTaiji.EnterGate");
        }
        if (InsideGate(Phases().Current()) && !mGateOpen)
        {
            OpenGate();
        }
    }
    if (Phases().Current() == "Victory")
    {
        mFinished = true;
        if (!Dialogue() || !Dialogue()->Play("OniVictory", {"Momotaro", mPlayer->GetTargetHandle()},
                                              {"Master", mMaster}))
        {
            ShowResult({.title = "鬼退治達成", .retry = false, .titleScene = "Title"});
        }
        return;
    }
    if (Phases().Current() != "Duel")
    {
        return;
    }
    if (mWon)
    {
        mDelay += dt;
        if (!mAnnounced && mDelay >= 1.5f)
        {
            mAnnounced = true;
            EmitSignal("OniTaiji.BossDefeated");
        }
    }
    else if (BossMissing(dt))
    {
        mFinished = true;
        ShowResult({.title = "羅刹丸を配置できません", .retry = false, .titleScene = "Title"});
    }
}

void OnigashimaScene::OpenGate()
{
    if (!mProgress->HasAllPeaches() || !bag || bag->Count("Peach") < 3)
    {
        mFinished = true;
        ShowResult({.title = "門を開くには三つの桃が必要です", .retry = false, .titleScene = "Title"});
        return;
    }
    if (SetPlacementActive("OniGate", false))
    {
        mGateOpen = true;
        mRetryPhase = "GateReady";
        mSnapshot = *bag;
        return;
    }
    mFinished = true;
    ShowResult({.title = "鬼門を開けません", .titleScene = "Title"});
}

void OnigashimaScene::OnCharactersPlaced()
{
    // 配置完了直後は出現演出中の仲間が PartyMembers にまだ含まれない。
    mRetryPhase = "Arrival";
    if (InsideGate(Phases().Current()) && mPlayer)
    {
        OpenGate();
        AssembleAtGate(false);
    }
}

void OnigashimaScene::AssembleAtGate(bool outsideOnly)
{
    const auto& layout = *GetSceneLayoutDesc();
    const auto gate = std::ranges::find(layout.staticObjects, "OniGate", &toy::kit::PlacementDesc::targetId);
    if (gate == layout.staticObjects.end())
    {
        return;
    }
    // 初戦は門外の仲間だけを呼び寄せる。再挑戦では全員を門内に並べる。
    constexpr float kGateSpacing = 1.95f;
    constexpr float kInsideDistance = 7.f;
    for (const auto& item : layout.companions)
    {
        auto* ally = dynamic_cast<toy::kit::Character*>(PlacedPrefab(item.targetId).Resolve());
        if (!ally || ally->IsDefeated() || (outsideOnly && ally->GetPosition().z < gate->position.z))
        {
            continue;
        }
        Vector3 point = gate->position + Vector3(std::clamp(item.position.x, -kGateSpacing, kGateSpacing),
                                                 0, -kInsideDistance);
        if (SnapToTop(point))
        {
            if (ally->Gravity())
            {
                ally->Gravity()->StopAltitudeControl();
            }
            ally->SetPosition(point);
        }
    }
}

void OnigashimaScene::DefineUI()
{
    FieldScene::DefineUI();
    Hud().BindGauge("BossHP", [this](toy::kit::HudGauge& gauge, const Vector3&)
    {
        gauge.SetRatio(mMaxHp > 0 ? float(mHp) / mMaxHp : 0.f);
        for (const auto& member : PartyMembers())
        {
            const auto* body = dynamic_cast<const toy::kit::Character*>(member.Resolve());
            if (body && body->GetInt("OniTaiji.LeapTarget").value_or(0))
            {
                gauge.SetText("羅刹丸　跳び込み！　" + MemberName(*body) + "の足元から離れろ");
                return;
            }
        }
        gauge.SetText("羅刹丸  " + std::to_string(mHp) + " / " + std::to_string(mMaxHp));
    });
    Hud().ShowGaugeWhen("BossHP", [this] { return mMaxHp > 0 && !mWon && !mFinished; });
}

void OnigashimaScene::SpawnCharacters()
{
    using namespace toy::kit;
    FieldScene::SpawnCharacters();
    if (!mPlayer)
    {
        return;
    }
    if (InsideGate(Phases().Current()))
    {
        Vector3 gate(0, 0, 11);
        if (SnapToTop(gate))
        {
            mPlayer->SetPosition(gate);
        }
    }
    OnNPCSpawned("Master", [this](Prefab& npc) { mMaster = npc.GetTargetHandle(); });
    OnEnemySpawned("Rasetsumaru", [this](Character& boss)
    {
        if (const auto status = boss.GetStatus())
        {
            AssembleAtGate(true);
            TrackBoss(boss);
            mHp = status->hp;
            mMaxHp = status->maxHp;
            mSnapshot = *bag;
            mDelay = 0.f;
        }
    });
    ConnectSlot(Events::Status::HPChanged, [this](const Event& event)
    {
        if (IsBoss(event))
        {
            mHp = static_cast<int>(std::get<std::int64_t>(event.payload.at("currentHp")));
        }
    });
    ConnectSlot(Events::Character::Died, [this](const Event& event)
    {
        mWon |= IsBoss(event);
    });
}

} // namespace onitaiji
