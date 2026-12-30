#include "RiverScene.h"
#include "KitGameplay/MovementUtil.h"
#include "Camera/CameraManager.h"
#include "Engine/Core/Application.h"
#include "Graphics/Mesh/MeshComponent.h"
#include "Utils/Log.h"
#include <algorithm>
#include <cmath>

namespace onitaiji
{

namespace
{
constexpr float kLookUpstream{1.2f};
constexpr float kDriftSeconds{7.f};
constexpr float kRevealEnd{kLookUpstream + kDriftSeconds + 1.7f};
constexpr auto kPeach{"RiverPeach"};
}

void RiverScene::DefineWorld()
{
    RegisterInumaruCast();
}

void RiverScene::BindObjectiveText()
{
    Hud().BindText("Objective", [this]() -> std::string
    {
        if (Phases().Current() == "Approach")
        {
            return "清流　川辺で待つ犬丸に近づこう";
        }
        if (Phases().Current() == "MarkedPeach")
        {
            return "清流　黒い印のある大きな桃が岸に流れ着いた";
        }
        if (mPeachTime < kLookUpstream)
        {
            return "清流　犬丸はじっと川上を見つめている";
        }
        if (mPeachTime < kLookUpstream + kDriftSeconds * .75f)
        {
            return "ドンブラコ、ドンブラコと、大きな桃が流れてきました。";
        }
        return "桃太郎「……あの黒い印、犬丸の首輪にあったのと同じだ」";
    });
}

void RiverScene::OnCharactersPlaced()
{
    auto* peach = PlacedActor(kPeach).Resolve();
    const auto* shore = FindMarker("PeachShallows");
    auto* mesh = peach ? peach->GetComponent<toy::MeshComponent>() : nullptr;
    if (!mesh || !shore)
    {
        toy::LogError("River: missing RiverPeach or PeachShallows");
        RequestChange("Title");
        return;
    }
    // 演出専用の桃には当たり判定も採取操作も持たせない。
    mesh->SetVisible(Phases().Current() != "Approach");
    mUpstream = peach->GetPosition();
    mShallows = shore->position;
    if (Phases().Current() == "MarkedPeach")
    {
        mPeachTime = kRevealEnd;
        peach->SetPosition(mShallows);
    }
}

void RiverScene::ProcessInput(const toy::InputState& input)
{
    if (Phases().Current() == "Riverbank")
    {
        ProcessPlayerInput({}, false);
        return;
    }
    FieldScene::ProcessInput(input);
}

void RiverScene::Update(float dt)
{
    FieldScene::Update(dt);
    // 水面の光だけを下流へ送る。モデル側の繰り返し幅は 12 メートル。
    if (auto* current = PlacedActor("RiverCurrent").Resolve())
    {
        mCurrentOffset = std::fmod(mCurrentOffset + dt * 1.8f, 12.f);
        current->SetPosition(Vector3(mCurrentOffset, 0, 0));
    }
    if (Phases().Current() == "Riverbank" || Phases().Current() == "MarkedPeach")
    {
        UpdatePeach(dt);
    }
    else if (mPlayer && Phases().Current() == "Approach")
    {
        const auto* dog = PlacedPrefab("InumaruCompanion").Resolve();
        if (dog && toy::kit::NearXZ(mPlayer->GetPosition(), dog->GetPosition(), 3.5f))
        {
            EmitSignal("OniTaiji.FoundInumaru");
        }
    }
}

void RiverScene::UpdatePeach(float dt)
{
    auto* peach = PlacedActor(kPeach).Resolve();
    if (!peach)
    {
        RequestChange("Title");
        return;
    }
    const bool drifting = Phases().Current() == "Riverbank";
    auto* camera = GetApp()->GetCameraManager();
    if (drifting && mPeachTime == 0.f)
    {
        peach->GetComponent<toy::MeshComponent>()->SetVisible(true);
        mPeachView = camera->BeginTemporaryView(mUpstream + Vector3(6, 3, 3), mUpstream, .9f);
    }

    mPeachTime += dt;
    // 岸で流れが緩むにつれて、裏側の印がこちらを向く。
    const float t = std::clamp((mPeachTime - kLookUpstream) / kDriftSeconds, 0.f, 1.f);
    const float travel = t * (1.5f - .5f * t * t);
    const float turn = t * t * (3.f - 2.f * t);
    auto pos = mUpstream + (mShallows - mUpstream) * travel;
    pos.y += .085f * std::sin(3.6f * mPeachTime);
    pos.z += .38f * std::sin(Math::Pi * travel);
    peach->SetPosition(pos);
    const Quaternion yaw(Vector3::UnitY, -Math::Pi * (1.f - turn) + .08f * std::sin(mPeachTime));
    const Quaternion roll(Vector3::UnitZ, .07f * std::sin(2.7f * mPeachTime));
    peach->SetRotation(Quaternion::Concatenate(yaw, roll));

    if (!drifting)
    {
        return;
    }
    if (!mReturning && mPeachTime >= kRevealEnd)
    {
        camera->ReturnTemporaryView(mPeachView, .75f);
        mReturning = true;
    }
    else if (!mReturning && mPeachTime >= kLookUpstream)
    {
        // 犬丸の手前を通る間は水面側にカメラを置く。
        const float close = std::clamp((t - .7f) / .3f, 0.f, 1.f);
        const auto eye = pos + Vector3(6.f - 4.65f * turn, 3.05f, 3.f + 1.5f * close);
        camera->RetargetTemporaryView(mPeachView, eye, pos + Vector3(0, .58f * turn, 0), 0.f);
    }
    const auto state = camera->UpdateTemporaryView(mPeachView, dt);
    if (mReturning && (state == toy::CameraManager::ViewState::Restored ||
                       state == toy::CameraManager::ViewState::Inactive))
    {
        mPeachView = 0;
        EmitSignal("OniTaiji.PeachArrived");
    }
}

void RiverScene::UnloadScene()
{
    if (mPeachView)
    {
        GetApp()->GetCameraManager()->CancelTemporaryView(mPeachView);
    }
    FieldScene::UnloadScene();
}

} // namespace onitaiji
