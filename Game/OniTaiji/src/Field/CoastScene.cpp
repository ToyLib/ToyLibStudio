#include "KitScenario/Cutscene/ShotSequence.h"
#include "BoatSeats.h"
#include "CoastScene.h"
#include "../Audio/CombatSound.h"
#include "../Audio/EventSound.h"
#include "Physics/GravityComponent.h"
#include <algorithm>
#include "Camera/OrbitCameraComponent.h"
#include "KitGameplay/MovementUtil.h"
#include "Utils/Log.h"
#include <cmath>

namespace onitaiji
{

void CoastScene::OnLayoutLoaded()
{
    mDirection = toy::kit::DirectionDocument(Paths(), GetSceneID()).Baseline();
    // 海岸では配置した三獣全員が同行するため、再訪時の同行制限を適用しない。
}

void CoastScene::OnCharactersPlaced()
{
    const auto* horizon = FindMarker("Horizon");
    auto* boat = PlacedActor("CoastBoat").Resolve();
    auto* surf = PlacedActor("CoastSurf").Resolve();
    if (!mPlayer || !horizon || !FindMarker("Pier") || !FindMarker("BeachLine") || !boat || !surf)
    {
        toy::LogError("Coast: missing shore placement");
        RequestChange("Title");
        return;
    }
    if (IsBattlePhase() || Phases().Current() == "ShoreClear")
    {
        GatherParty();
    }
    mBoatOrigin = boat->GetPosition();
    mSurfOrigin = surf->GetPosition();
    if (auto* camera = mPlayer->GetOrbitCamera())
    {
        const auto origin = mPlayer->GetPosition();
        // 仲間の向こうに鬼ヶ島の双峰が見えるよう、視線を水平線側に寄せる。
        const auto forward = toy::kit::DirectionTowardPointXZ(*mPlayer, horizon->position);
        camera->InheritView(origin + Vector3(0, 5.5f, 9), origin + forward * 7.f + Vector3(0, 2.8f, 0));
    }
}

void CoastScene::BindObjectiveText()
{
    mObjectiveText = [this](std::string&) -> std::string
    {
        const auto& phase = Phases().Current();
        if (phase == "ShoreClear")
        {
            return NearPier() ? "黒潮の浜　" + ButtonLabel(toy::InputAction::Confirm) + "　舟を調べる" :
                "黒潮の浜　影の軍勢を撃退した！　桟橋の舟を調べよう";
        }
        if (phase == "Sailing")
        {
            if (mSailing.Elapsed() < mDirection.cuts.at("Sailing").shots.at(0).duration)
            {
                return "犬丸「みんな乗ったよ、桃太郎！」";
            }
            return mSailing.Elapsed() < mDirection.cuts.at("Sailing").Duration() ? "桃太郎「行こう、鬼ヶ島へ！　お爺さんを迎えに！」" :
                "第三幕　鬼ヶ島へ";
        }
        if (IsBattlePhase())
        {
            const auto& wave = Phases().Objectives().at(phase);
            return "黒潮の浜　第" + phase.substr(4) + "陣　残り " +
                std::to_string(wave.required - wave.current) + " 体　" +
                (mHintTime > 0.f ? mPeachHint : "三獣と影の軍勢を撃退しよう　" + CommandLabel(toy::Button::DPadLeft) + " で回復");
        }
        if (phase == "BlackTide")
        {
            if (mLanding.Elapsed() >= mDirection.cuts.at("BlackTide").shots.at(0).duration)
            {
                return "翡翠「波の下に影が！」　猿吉「浜で迎え撃つぞ！」";
            }
            return "黒潮の浜　犬丸「桃太郎、海の色が……。島の方から、あの霧の匂いがする」";
        }
        return "黒潮の浜　朱の幟を目印に、桟橋の舟を見に行こう";
    };
}

void CoastScene::Update(float dt)
{
    FieldScene::Update(dt);
    mTide = std::fmod(mTide + dt * 1.6f, 2.f * Math::Pi);
    if (auto* boat = PlacedActor("CoastBoat").Resolve())
    {
        boat->SetPosition(mBoatOrigin + Vector3(0, .085f * std::sin(mTide), .12f * std::cos(mTide)));
        boat->SetRotation(Quaternion(Vector3::UnitZ, .045f * std::cos(mTide)));
    }
    if (auto* surf = PlacedActor("CoastSurf").Resolve())
    {
        surf->SetPosition(mSurfOrigin + Vector3(.25f * std::cos(mTide), 0, .32f * std::sin(mTide)));
    }
    mSpawnDelay.Update(dt);
    if (!mPlayer || mLost || mGroupFailed)
    {
        return;
    }
    const auto& phase = Phases().Current();
    if (phase == "Sailing")
    {
        UpdateDeparture(dt);
    }
    else if (phase == "Shore")
    {
        if (NearPier())
        {
            EmitSignal("OniTaiji.CoastAlarm");
        }
    }
    else if (phase == "BlackTide")
    {
        UpdateLanding(dt);
    }
    else if (IsBattlePhase())
    {
        mRetryPhase = phase;
    }
}

void CoastScene::DefineWorld()
{
    RegisterCast("ShadowBeast", [this](const toy::kit::CharacterDesc& motion)
    {
        mRunClip = motion.ResolveMotions().chase;
    }, "SurfBeast");
    OnEnemySpawned("ShadowBeast", [this](toy::kit::Character& enemy)
    {
        PlayParticle("ShadowBurst", enemy.GetPosition());
        if (mSpawnDelay.IsReady())
        {
            sound::kShadowSpawn.Play(GetApp());
            mSpawnDelay.Start(.5f);
        }
    });
}

FieldScene::PeachSlots CoastScene::PhasePeaches() const
{
    return {IsBattlePhase(), false, false};
}

bool CoastScene::AllowsPause() const
{
    const auto& phase = Phases().Current();
    return phase != "BlackTide" && phase != "Sailing" &&
        FieldScene::AllowsPause();
}

void CoastScene::ProcessInput(const toy::InputState& input)
{
    const auto& phase = Phases().Current();
    const bool board = phase == "ShoreClear" && NearPier() &&
        input.Pressed(toy::InputAction::Confirm) && !input.Down(toy::Button::L2);
    if (board)
    {
        EmitSignal("OniTaiji.BoardBoat");
    }
    if (board || phase == "BlackTide" || phase == "Sailing")
    {
        BlockCommandInput();
        ProcessPlayerInput({}, false);
        return;
    }
    FieldScene::ProcessInput(input);
}

void CoastScene::GatherParty()
{
    const auto center = FindMarker("BeachLine")->position;
    const auto target = center + Vector3(0, 0, -10);
    mPlayer->SetPosition(center);
    toy::kit::FaceTowardPointXZ(*mPlayer, target);
    for (const auto& guardian : kGuardians)
    {
        if (auto* actor = PlacedPrefab(guardian.companion).Resolve())
        {
            const float x = guardian.id == Guardian::Inumaru ? -3.f : guardian.id == Guardian::Hisui ? 0.f : 3.f;
            actor->SetPosition(center + Vector3(x, x == 0.f ? 2.f : 0.f, -2.f));
            toy::kit::FaceTowardPointXZ(*actor, target);
        }
    }
    if (auto* orbit = mPlayer->GetOrbitCamera())
    {
        orbit->InheritView(center + Vector3(0, 8, 10), center + Vector3(0, 1, -3));
    }
}

void CoastScene::UpdateLanding(float dt)
{
    auto* camera = GetApp()->GetCameraManager();
    if (!mLanding.Started())
    {
        const auto& cut = mDirection.cuts.at("BlackTide");
        const float wave = cut.shots.at(0).duration;
        std::vector<toy::kit::cutscene::Cutscene> tracks;
        auto& shots = tracks.emplace_back();
        sound::kGrowl.Play(GetApp());
        toy::kit::cutscene::StageShot(shots, cut.shots.at(0), Vector3::Zero);
        shots.Wait(wave).Do([this]() { sound::kDarkMist.Play(GetApp()); });
        toy::kit::cutscene::StageShot(shots, cut.shots.at(1), Vector3::Zero);
        shots.Wait(cut.shots.at(1).duration);

        // 沖から走る演者を、波打ち際で当たり判定のある第一陣に引き継ぐ。
        constexpr std::array kCast{"Left", "Center", "Right"};
        for (size_t i = 0; i < kCast.size(); ++i)
        {
            auto* beast = dynamic_cast<toy::kit::Character*>(PlacedPrefab(cut.parallel.at(kCast[i]).target).Resolve());
            if (!beast)
            {
                continue;
            }
            const float x = (static_cast<float>(i) - 1.f) * 4.f;
            beast->SetCollisionEnabled(false);
            beast->SetPositionBoundsXZ(Vector3(-17, 0, -16), Vector3(17, 0, 0));
            if (auto* gravity = beast->Gravity())
            {
                gravity->SetTickEnabled(false);
            }
            beast->PlayAnimation(mRunClip);
            beast->SetPosition(Vector3(x, -3, -15));
            toy::kit::FaceTowardPointXZ(*beast, Vector3(x, 0, 5));
            const auto [start, end] = cut.Interval(kCast[i]);
            tracks.emplace_back().Wait(start).Do([this, x]()
            {
                PlayParticle("ShadowWave", Vector3(x, 0, -14), .65f);
            }).Tween(end - start, [beast, x](float t)
            {
                beast->SetPosition(Vector3(x, -3.f + 3.f * std::min(1.f, t * 3.f), -15.f + 12.5f * t));
            });
        }
        mLanding.Parallel(std::move(tracks));
    }
    if (mLanding.Update(dt, *camera, mCoastView))
    {
        GatherParty();
        toy::kit::cutscene::CancelView(*camera, mCoastView);
        EmitSignal("OniTaiji.ShadowsLanded");
    }
}

bool CoastScene::NearPier() const
{
    const auto* pier = FindMarker("Pier");
    return mPlayer && pier && toy::kit::NearXZ(mPlayer->GetPosition(), pier->position, 3.f);
}

void CoastScene::UpdateDeparture(float dt)
{
    auto* boat = PlacedActor("CoastBoat").Resolve();
    const auto* horizon = FindMarker("Horizon");
    if (!boat || !horizon)
    {
        return;
    }
    auto* camera = GetApp()->GetCameraManager();
    const auto& cut = mDirection.cuts.at("Sailing");
    if (!mBoarded)
    {
        // 戦闘不能の仲間も、浜を離れる前に合流させる。
        for (const auto& item : GetSceneLayoutDesc()->companions)
        {
            auto* member = PlacedPrefab(item.targetId).Resolve();
            if (!member || member->IsDefeated())
            {
                Companions().at(item.type)(item);
            }
        }
        GetActorHud().SetNameBoardsVisible(false);
        for (size_t i = 0; i < cut.shots.size(); ++i)
        {
            const auto& shot = cut.shots[i];
            // 最後の遠景だけ、注視点を水平線のマーカーから測る。
            const auto focus = i + 1 == cut.shots.size() ? horizon->position : mBoatOrigin;
            mSailing.Shot(mBoatOrigin + toy::kit::cutscene::ShotOffset(shot.eye), focus + toy::kit::cutscene::ShotOffset(shot.target), shot.blend)
                .Wait(shot.duration);
        }
    }
    const bool finished = mSailing.Update(dt, *camera, mCoastView);

    // 桟橋を離れながら船首を光の柱へ向け、船体の揺れを乗員にも反映する。
    const float castOff = cut.shots.at(0).duration;
    const float t = std::clamp((mSailing.Elapsed() - castOff) / (cut.Duration() - castOff), 0.f, 1.f);
    const auto course = horizon->position - mBoatOrigin;
    const float yaw = std::atan2(course.x, -course.z);
    const auto forward = Vector3(std::sin(yaw), 0, -std::cos(yaw));
    const auto origin = boat->GetPosition() + forward * (22.f * t * t * (2.f - t));
    const auto rotation = Quaternion::Concatenate(boat->GetRotation(),
        Quaternion(Vector3::UnitY, -yaw * std::min(1.f, t * 3.f)));
    boat->SetPosition(origin);
    boat->SetRotation(rotation);
    auto seat = [&](toy::kit::Character& rider, Vector3 offset)
    {
        if (!mBoarded)
        {
            rider.SetMovable(false);
            rider.SetCollisionEnabled(false);
            rider.SetPositionBoundsXZ(Vector3(-17, 0, -50), Vector3(17, 0, 22));
            if (auto* gravity = rider.Gravity())
            {
                gravity->SetTickEnabled(false);
            }
        }
        rider.SetPosition(origin + Vector3::Transform(offset, rotation));
        toy::kit::FaceTowardPointXZ(rider, rider.GetPosition() + forward);
    };
    seat(*mPlayer, kBoatSeats[0]);
    for (size_t i = 0; i < kGuardians.size(); ++i)
    {
        if (auto* ally = dynamic_cast<toy::kit::Character*>(PlacedPrefab(kGuardians[i].companion).Resolve()))
        {
            seat(*ally, kBoatSeats[i + 1]);
        }
    }
    mBoarded = true;
    if (finished)
    {
        EmitSignal("OniTaiji.GoOnigashima");
    }
}

void CoastScene::UnloadScene()
{
    mLanding.Cancel(*GetApp()->GetCameraManager(), mCoastView);
    mSailing.Reset();
    mBoarded = false;
    FieldScene::UnloadScene();
}

} // namespace onitaiji
