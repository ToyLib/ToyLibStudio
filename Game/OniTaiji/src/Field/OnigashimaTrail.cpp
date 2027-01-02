#include "OnigashimaScene.h"
#include "../MagakageActions.h"
#include "../Audio/CombatSound.h"
#include "../Audio/EventSound.h"
#include "Camera/OrbitCameraComponent.h"
#include "KitGameplay/MovementUtil.h"

namespace onitaiji
{

bool OnigashimaScene::IsThirdAct(std::string_view phase)
{
    return StoryCheckpoint::IsIslandFinalAct(phase);
}

bool OnigashimaScene::IsBattlePhase() const
{
    const auto& phase = Phases().Current();
    return phase.starts_with("IslandAltarFinal") || phase == "IslandAltarBattle" || phase == "IslandAltarAwakened" || phase == "IslandAltarDuel" ||
        phase == "IslandVanguard" || phase == "IslandFlank" || FieldScene::IsBattlePhase();
}

FieldScene::PeachSlots OnigashimaScene::PhasePeaches() const
{
    const auto& phase = Phases().Current();
    if (phase.starts_with("IslandAltarCore"))
    {
        return {phase == "IslandAltarCoreLife", phase == "IslandAltarCoreMemory", phase == "IslandAltarCorePurify"};
    }
    return {(IsThirdAct(phase) && IsBattlePhase()) || phase == "IslandGateLife",
            phase == "IslandGateMemory", phase == "IslandGatePurify"};
}

std::string OnigashimaScene::TrailObjective() const
{
    const auto& phase = Phases().Current();
    if (phase.starts_with("IslandAltarMercy"))
    {
        return phase == "IslandAltarMercyChoice" ? ButtonLabel(toy::InputAction::Confirm) + "　刀を納める" : "";
    }
    if (phase.starts_with("IslandAltarCore"))
    {
        return CoreObjective();
    }
    if (phase == "Landing")
    {
        return mDirection.cuts.at("Landing").CaptionAt(mIslandCut.Elapsed());
    }
    if (phase == "Landed")
    {
        return "犬丸「鬼門の方だよ！」　青い光をたどってお爺さんの匂いを追おう";
    }
    if (phase == "IslandAmbush")
    {
        return "犬丸「待って！　匂いが消えた……影の獣だ！」";
    }
    if (phase == "IslandAltarFinalClones")
    {
        const auto& goal = Phases().Objectives().at(phase);
        return "影の分身　残り " + std::to_string(goal.required - goal.current) + " 体　" +
            (mHintTime > 0.f ? mPeachHint : "三獣とともに分身を倒そう　" + CommandLabel(toy::Button::DPadLeft) + " で回復");
    }
    if (phase.starts_with("IslandAltarFinal"))
    {
        if (const auto* boss = mBossEncounter.Resolve())
        {
            const int cast = boss->GetInt(magakage::kCasting).value_or(0);
            if (cast > 0 && cast <= static_cast<int>(magakage::kSpells.size()))
            {
                return magakage::kSpells[cast - 1].warning;
            }
        }
        return mHintTime > 0.f ? mPeachHint : "最終決戦　犬丸、翡翠、猿吉と禍影・桃太郎に挑もう　" + CommandLabel(toy::Button::DPadLeft) + " で回復";
    }
    if (phase == "IslandAltarTransform")
    {
        return mDirection.cuts.at("Unfold").CaptionAt(mTransformation.Elapsed());
    }
    if (phase == "IslandAltarAwakened")
    {
        if (const auto* boss = mBossEncounter.Resolve())
        {
            const int attack = boss->GetInt("OniTaiji.CalamityAttack").value_or(0);
            if (attack == 1)
            {
                return "六翼連弾　狙われた場所から離れよう！";
            }
            if (attack == 2)
            {
                return "紅蓮砲　赤い予告線の横へ逃げよう！";
            }
        }
        return mHintTime > 0.f ? mPeachHint : "災い・第二形態　三獣とともに戦おう　" + CommandLabel(toy::Button::DPadLeft) + " で回復";
    }
    if (phase == "IslandAltarBattle")
    {
        return mHintTime > 0.f ? mPeachHint : "犬丸、翡翠、猿吉とともに災いに立ち向かおう　" + CommandLabel(toy::Button::DPadLeft) + " で回復";
    }
    if (phase == "IslandAltarDuel")
    {
        return mHintTime > 0.f ? mPeachHint : "犬丸、翡翠、猿吉とともに師匠を止めよう　" + CommandLabel(toy::Button::DPadLeft) + " で回復";
    }
    if (IsBattlePhase())
    {
        const auto& goal = Phases().Objectives().at(phase);
        const std::string wave = phase == "IslandVanguard" ? "第一陣　翡翠「正面から来るわ！」" :
            "第二陣　猿吉「後ろにもいるぞ！」";
        return wave + "　残り " + std::to_string(goal.required - goal.current) + " 体　" +
            (mHintTime > 0.f ? mPeachHint : CommandLabel(toy::Button::DPadLeft) + " で回復");
    }
    if (phase.starts_with("IslandAltar"))
    {
        return AltarObjective();
    }
    return GateObjective();
}

// F9 と再挑戦では、上陸演出を経由せず坂の上から始める。
void OnigashimaScene::AssembleOnTrail()
{
    const auto* marker = FindMarker("ScentBreak");
    if (!marker)
    {
        RequestChange("Title");
        return;
    }
    auto center = marker->position;
    if (Phases().Current() == "IslandClear")
    {
        center.z -= 6.f;
    }
    if (Phases().Current().starts_with("IslandGate"))
    {
        center = mDoorOrigin + Vector3(0, 0, 7);
    }
    if (Phases().Current().starts_with("IslandAltar"))
    {
        center = PlacedActor("OniAltar").Resolve()->GetPosition() + Vector3(0, 0, 13);
    }
    if (IsCalamityPhase(Phases().Current()))
    {
        // 納刀時は三獣が横からのカメラに重ならないよう後方に集める。
        const bool mercy = Phases().Current().starts_with("IslandAltarMercy");
        center = mCalamityLanding + Vector3(0, 0, mercy ? 14.f : 10.f);
    }
    SnapToTop(center);
    mPlayer->SetPosition(center);
    toy::kit::FaceDirectionXZ(*mPlayer, Vector3(0, 0, -1));
    for (const auto& guardian : kGuardians)
    {
        if (auto* ally = PlacedPrefab(guardian.companion).Resolve())
        {
            const float x = guardian.id == Guardian::Inumaru ? -2.f : guardian.id == Guardian::Hisui ? 0.f : 2.f;
            auto point = center + Vector3(x, 0, guardian.id == Guardian::Hisui ? 2.f : -2.f);
            SnapToTop(point);
            point.y += guardian.id == Guardian::Hisui ? 2.f : 0.f;
            ally->SetPosition(point);
            toy::kit::FaceDirectionXZ(*ally, Vector3(0, 0, -1));
        }
    }
    if (auto* orbit = mPlayer->GetOrbitCamera())
    {
        orbit->InheritView(center + Vector3(0, 6, 9), center + Vector3(0, 1, -5));
    }
}

void OnigashimaScene::UpdateIslandTrail(float dt)
{
    const auto& phase = Phases().Current();
    // 会話終了から次の演出開始までの隙間にも、追従カメラを割り込ませない。
    SetCutsceneActive(phase == "IslandAltarCoreSpirit" || phase == "IslandAltarCoreMark" ||
                      phase == "IslandAltarCoreOffer" || phase.starts_with("IslandAltarCoreShadow") ||
                      phase.starts_with("IslandAltarMercy"));
    if (phase == "IslandAltarCalamity" || (IsCalamityPhase(phase) && !mDescentReady))
    {
        UpdateCalamity(dt);
        if (phase == "IslandAltarCalamity")
        {
            return;
        }
    }
    if (phase.starts_with("IslandAltarMercy"))
    {
        UpdateMercy(dt);
        return;
    }
    if (phase.starts_with("IslandAltarFinal"))
    {
        UpdateFinalBattle(dt);
    }
    if (phase == "IslandAltarBattle" || phase == "IslandAltarAwakened" || phase.starts_with("IslandAltarFinal"))
    {
        // 祭壇と灯籠の隙間に押し込まれないよう、奥行きだけを制限する。
        const float altarZ = PlacedActor("OniAltar").Resolve()->GetPosition().z;
        const auto keepInCourt = [altarZ](toy::kit::Prefab* actor, float clearance)
        {
            if (actor)
            {
                auto point = actor->GetPosition();
                if (point.z < altarZ + clearance)
                {
                    point.z = altarZ + clearance;
                    actor->SetPosition(point);
                }
            }
        };
        constexpr float kPartyClearance = 4.5f;
        constexpr float kBossClearance = 5.5f;
        keepInCourt(mPlayer, kPartyClearance);
        keepInCourt(mBossEncounter.Resolve(), kBossClearance);
        for (const auto& clone : mClones.Members())
        {
            keepInCourt(clone.Resolve(), kPartyClearance);
        }
        for (const auto& guardian : kGuardians)
        {
            keepInCourt(PlacedPrefab(guardian.companion).Resolve(), kPartyClearance);
        }
    }
    if (phase.starts_with("IslandAltarCore"))
    {
        UpdateCore(dt);
        return;
    }
    if (phase == "IslandAltarTransform")
    {
        UpdateTransformation(dt);
        return;
    }
    if (IsBattlePhase())
    {
        if (phase == "IslandAltarDuel" && !mCaptivePlaced)
        {
            UpdateAltar(dt);
        }
        if (mLastPack != phase)
        {
            mLastPack = phase;
            mRetryPhase = phase;
            mCheckpoint.Capture(*bag);
            if (phase == "IslandAltarFinalReturn")
            {
                mClones.Reset();
                mHintTime = 2.5f;
                mPeachHint = "犬丸「分身は全部消えたよ！　あれが本物だ！」";
                sound::kShadowRevive.Play(GetApp());
            }
            else if (phase == "IslandAltarDuel")
            {
                sound::kStaff.Play(GetApp());
            }
            else
            {
                sound::kShadowSpawn.Play(GetApp());
            }
        }
        return;
    }
    if (phase == "IslandGateOpen" || phase.starts_with("IslandAltar"))
    {
        UpdateAltar(dt);
        return;
    }
    if (phase == "IslandClear" || phase.starts_with("IslandGate"))
    {
        UpdateIslandGate(dt);
        return;
    }
    const auto* marker = FindMarker("ScentBreak");
    if (!marker)
    {
        toy::LogError("Onigashima: missing ScentBreak marker");
        RequestChange("Title");
        return;
    }
    auto target = marker->position;
    if (phase == "IslandAmbush")
    {
        if (mIslandCut.BeginPhase(Phases().Current()))
        {
            mIslandCut.Wait(2.2f);
            sound::kGrowl.Play(GetApp());
            target.z -= 7.f;
            SnapToTop(target);
            PlayParticle("ShadowWave", target);
            toy::kit::FaceTowardPointXZ(*mPlayer, target);
        }
        if (mIslandCut.Update(dt, *GetApp()->GetCameraManager(), mIslandView))
        {
            EmitSignal("OniTaiji.IslandAttack");
        }
        return;
    }

    const auto origin = mPlayer->GetPosition();
    if (toy::kit::NearXZ(origin, target, 4.f))
    {
        EmitSignal("OniTaiji.ScentLost");
        return;
    }
    // 道を外れても、足元から匂いの途切れた地点まで光が続くようにする。
    mScentTimer -= dt;
    if (mScentTimer <= 0.f)
    {
        mScentTimer = .65f;
        const auto direction = toy::kit::DirectionTowardPointXZ(*mPlayer, target);
        for (float distance : {3.f, 6.f, 9.f})
        {
            const bool last = toy::kit::NearXZ(origin, target, distance);
            auto point = last ? target : origin + direction * distance;
            if (SnapToTop(point))
            {
                PlayParticle("PeachMemory", point + Vector3(0, .25f, 0), .35f);
            }
            if (last)
            {
                break;
            }
        }
    }
}

} // namespace onitaiji
