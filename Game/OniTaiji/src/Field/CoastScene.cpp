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
    // 海岸では配置した三獣全員が同行する。村を経由しない F9 のときだけ出発時点を復元。
    if (!mDirectStart)
    {
        return;
    }
    mProgress->RestoreActThree();
    if (!bag || !bag->Add("Kibidango", StoryProgress::kDepartureDumplings))
    {
        toy::LogError("Coast: cannot restore provisions");
        RequestChange("Title");
    }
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
    Hud().BindText("Objective", [this]() -> std::string
    {
        const auto& phase = Phases().Current();
        if (phase == "ShoreClear")
        {
            return NearPier() ? "黒潮の浜　A　舟を調べる" :
                "黒潮の浜　影の軍勢を撃退した！　桟橋の舟を調べよう";
        }
        if (phase == "Sailing")
        {
            if (mDepartureTime < 3.f)
            {
                return "犬丸「みんな乗ったよ、桃太郎！」";
            }
            return mDepartureTime < kSailingDuration ? "桃太郎「行こう、鬼ヶ島へ！　お爺さんを迎えに！」" :
                "第三幕　鬼ヶ島へ";
        }
        if (IsBattlePhase())
        {
            const auto& wave = Phases().Objectives().at(phase);
            return "黒潮の浜　第" + phase.substr(4) + "陣　残り " +
                std::to_string(wave.required - wave.current) + " 体　" +
                (mHintTime > 0.f ? mPeachHint : "三獣と影の軍勢を撃退しよう　L2＋← で回復");
        }
        if (phase == "BlackTide")
        {
            if (mLandingTime >= 3.f)
            {
                return "翡翠「波の下に影が！」　猿吉「浜で迎え撃つぞ！」";
            }
            return "黒潮の浜　犬丸「桃太郎、海の色が……。島の方から、あの霧の匂いがする」";
        }
        return "黒潮の浜　朱の幟を目印に、桟橋の舟を見に行こう";
    });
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
    mSpawnDelay = std::max(0.f, mSpawnDelay - dt);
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
    RegisterCast("ShadowBeast", [this](const toy::kit::MotionDesc& motion)
    {
        mRunClip = motion.chase;
    }, "SurfBeast");
    OnEnemySpawned("ShadowBeast", [this](toy::kit::Character& enemy)
    {
        PlayParticle("ShadowBurst", enemy.GetPosition());
        if (mSpawnDelay <= 0.f)
        {
            sound::kShadowSpawn.Play(GetApp());
            mSpawnDelay = .5f;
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
    return phase != "BlackTide" && (phase != "Sailing" || mDepartureTime >= kSailingDuration) &&
        FieldScene::AllowsPause();
}

void CoastScene::ProcessInput(const toy::InputState& input)
{
    const auto& phase = Phases().Current();
    const bool board = phase == "ShoreClear" && NearPier() &&
        input.Pressed(toy::Button::A) && !input.Down(toy::Button::L2);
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
    mGathered = true;
}

void CoastScene::UpdateLanding(float dt)
{
    auto* camera = GetApp()->GetCameraManager();
    const float previous = mLandingTime;
    mLandingTime += dt;
    if (previous == 0.f)
    {
        sound::kGrowl.Play(GetApp());
        mCoastView = camera->BeginTemporaryView(Vector3(-4, 3, 3), Vector3(0, 1, -14), .85f);
    }
    if (previous < 3.f && mLandingTime >= 3.f)
    {
        sound::kDarkMist.Play(GetApp());
        if (mCoastView)
        {
            camera->RetargetTemporaryView(mCoastView, Vector3(0, 5, 9), Vector3(0, 1, -4), 2.5f);
        }
    }
    // 沖から走る演者を、波打ち際で当たり判定のある第一陣に引き継ぐ。
    constexpr std::array kCast{"SurfLeft", "SurfCenter", "SurfRight"};
    for (int i = 0; i < 3; ++i)
    {
        auto* beast = dynamic_cast<toy::kit::Character*>(PlacedPrefab(kCast[i]).Resolve());
        if (!beast)
        {
            continue;
        }
        const float x = (i - 1) * 4.f;
        if (previous == 0.f)
        {
            beast->SetCollisionEnabled(false);
            beast->SetPositionBoundsXZ(Vector3(-17, 0, -16), Vector3(17, 0, 0));
            if (auto* gravity = beast->Gravity())
            {
                gravity->SetTickEnabled(false);
            }
            beast->PlayAnimation(mRunClip);
            toy::kit::FaceTowardPointXZ(*beast, Vector3(x, 0, 5));
        }
        const float start = i == 1 ? 3.f : 3.35f;
        const float t = std::clamp((mLandingTime - start) / (6.f - start), 0.f, 1.f);
        const auto position = Vector3(x, -3.f + 3.f * std::min(1.f, t * 3.f), -15.f + 12.5f * t);
        beast->SetPosition(position);
        if (previous < start && mLandingTime >= start)
        {
            PlayParticle("ShadowWave", Vector3(x, 0, -14), .65f);
        }
    }
    if (mCoastView)
    {
        camera->UpdateTemporaryView(mCoastView, dt);
    }
    if (mLandingTime >= 6.f && !mGathered)
    {
        GatherParty();
        if (mCoastView)
        {
            camera->CancelTemporaryView(mCoastView);
            mCoastView = 0;
        }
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
        ApplyNameBoardDistance({.maxDistance = 1.f});
        mCoastView = camera->BeginTemporaryView(mBoatOrigin + Vector3(8, 5, 5),
            mBoatOrigin + Vector3(0, 1.6f, 0), 0.f);
    }
    const float previous = mDepartureTime;
    mDepartureTime = std::min(kSailingDuration, mDepartureTime + dt);
    constexpr float kCastOff = 3.f;
    constexpr float kWideShot = 5.f;
    if (previous < kCastOff && mDepartureTime >= kCastOff && mCoastView)
    {
        camera->RetargetTemporaryView(mCoastView, mBoatOrigin + Vector3(-1, 5, 9),
            mBoatOrigin + Vector3(1, 1, -3), kWideShot - kCastOff);
    }
    if (previous < kWideShot && mDepartureTime >= kWideShot && mCoastView)
    {
        camera->RetargetTemporaryView(mCoastView, mBoatOrigin + Vector3(-1, 5, 1),
            horizon->position - Vector3(0, 4, 0), kSailingDuration - kWideShot);
    }

    // 桟橋を離れながら船首を光の柱へ向け、船体の揺れを乗員にも反映する。
    const float t = std::max(0.f, mDepartureTime - kCastOff) / (kSailingDuration - kCastOff);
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
    seat(*mPlayer, Vector3(0, .83f, -1.71f));
    for (const auto& guardian : kGuardians)
    {
        if (auto* ally = dynamic_cast<toy::kit::Character*>(PlacedPrefab(guardian.companion).Resolve()))
        {
            const auto offset = guardian.id == Guardian::Hisui ? Vector3(0, 2.7f, 1.9f) :
                Vector3(guardian.id == Guardian::Inumaru ? -.68f : .68f, .34f, .85f);
            seat(*ally, offset);
        }
    }
    mBoarded = true;
    if (mCoastView)
    {
        camera->UpdateTemporaryView(mCoastView, dt);
    }
}

void CoastScene::UnloadScene()
{
    if (mCoastView)
    {
        GetApp()->GetCameraManager()->CancelTemporaryView(mCoastView);
    }
    FieldScene::UnloadScene();
}

} // namespace onitaiji
