#include "FieldScene.h"
#include "Utils/Log.h"
#include "KitCharacter/Combat/Health.h"
#include "KitGameplay/MovementUtil.h"
#include "Graphics/Light/PointLightComponent.h"
#include "Graphics/Mesh/MeshComponent.h"
#include <algorithm>

namespace onitaiji
{

namespace
{
constexpr float kPurifyRadius{4.f};
constexpr float kRevealDuration{12.f};
constexpr std::array kPowerKeys{toy::Button::DPadLeft, toy::Button::DPadUp, toy::Button::DPadRight};
constexpr std::array kCooldownSeconds{15.f, 6.f, 4.f};
}

void FieldScene::OnCharactersPlaced()
{
    if (mGuardian && mGuardian->id != Guardian::Inumaru && Phases().Current() == "Revisit")
    {
        auto* actor = PlacedPrefab(mGuardian->awakening).Resolve();
        if (!actor)
        {
            toy::LogError("%s: missing guardian cast", GetSceneID());
            RequestChange("Title");
            return;
        }
        actor->SetVisible(false);
        actor->SetCollisionEnabled(false);
    }
    // 第一幕でも同じ配置を読むため、印と光は最初に隠す。
    if (mGuardian && !PrepareSeal() && Phases().Current() == "Revisit")
    {
        RequestChange("Title");
    }
}

bool FieldScene::PrepareSeal()
{
    auto* seal = PlacedActor("ShadowSeal").Resolve();
    if (!seal || !seal->GetComponent<toy::MeshComponent>())
    {
        toy::LogError("%s: missing ShadowSeal", GetSceneID());
        return false;
    }
    // 凹凸のある参道で地面に埋まらないよう、再訪の印だけ少し浮かせる。
    if (mGuardian)
    {
        seal->SetPosition(seal->GetPosition() + Vector3(0, .4f, 0));
    }
    auto* light = seal->CreateComponent<toy::PointLightComponent>();
    light->SetLocalOffset(Vector3(0, 1.3f, 0));
    light->SetColor(Vector3(.24f, .67f, 1.f));
    light->SetIntensity(3.f);
    light->SetRadius(5.f);
    RevealSeal(false);
    return true;
}

bool FieldScene::CanUsePeaches()
{
    const auto& phase = Phases().Current();
    return mPlayer && !mPlayer->IsDefeated() && mProgress->PeachPowersUnlocked() &&
        (phase == "PeachPowers" || phase == "SealPurified" || (mGuardian && phase == "Revisit"));
}

void FieldScene::OnSealPurified()
{
    if (!ShowGuardian())
    {
        toy::LogError("%s: cannot start guardian dialogue", GetSceneID());
        RevealSeal(true);
        mPeachHint = "犬丸と一緒に、もう一度浄化しよう";
    }
}

bool FieldScene::ShowGuardian()
{
    // 犬丸は同行中の仲間、翡翠と猿吉は再訪時だけ配置する演者。
    const bool guest = mGuardian->id != Guardian::Inumaru;
    const auto cast = guest ? mGuardian->awakening : mGuardian->companion;
    const auto handle = PlacedPrefab(cast);
    auto* guardian = handle.Resolve();
    auto* seal = PlacedActor("ShadowSeal").Resolve();
    if (!guardian || !seal || !Dialogue())
    {
        return false;
    }
    auto spot = seal->GetPosition();
    auto hero = spot + Vector3(-3.f, 0, 1.f);
    if (!SnapToTop(spot) || !SnapToTop(hero))
    {
        return false;
    }
    const auto previousGuardian = guardian->GetPosition();
    const auto previousHero = mPlayer->GetPosition();
    const auto scale = guardian->GetScale();
    guardian->SetPosition(spot);
    mPlayer->SetPosition(hero);
    const auto finish = [this, handle, scale, guest]()
    {
        if (auto* actor = handle.Resolve())
        {
            actor->SetScale(scale);
            PlayParticle(mGuardian->particle, actor->GetPosition());
            if (guest)
            {
                actor->SetVisible(false);
            }
        }
        PlacedActor("ShadowSeal").Resolve()->GetComponent<toy::PointLightComponent>()->SetEnabled(false);
        mProgress->Purify(mGuardian->id);
        mPeachHint = mGuardian->message;
        mHintTime = 3.f;
    };
    if (guest)
    {
        guardian->SetVisible(true);
    }
    if (!Dialogue()->Play(mGuardian->awakening, {"Momotaro", mPlayer->GetTargetHandle()},
                          {cast, handle}, finish,
                          {.sideDistance = 6.f, .towardFirst = 2.f, .eyeHeight = 2.f, .targetHeight = 1.4f, .duration = .85f}))
    {
        if (guest)
        {
            guardian->SetVisible(false);
        }
        guardian->SetPosition(previousGuardian);
        mPlayer->SetPosition(previousHero);
        return false;
    }
    guardian->SetScale(scale * 2.4f);
    auto* light = seal->GetComponent<toy::PointLightComponent>();
    switch (mGuardian->id)
    {
    case Guardian::Inumaru:
        light->SetColor(Vector3(.55f, 1.f, .32f));
        break;
    case Guardian::Hisui:
        light->SetColor(Vector3(.3f, .8f, 1.f));
        break;
    case Guardian::Sarukichi:
        light->SetColor(Vector3(1.f, .36f, .06f));
        break;
    }
    light->SetIntensity(6.f);
    light->SetEnabled(true);
    PlayParticle(mGuardian->particle, spot);
    return true;
}

void FieldScene::RevealSeal(bool visible)
{
    auto* seal = PlacedActor("ShadowSeal").Resolve();
    seal->GetComponent<toy::MeshComponent>()->SetVisible(visible);
    seal->GetComponent<toy::PointLightComponent>()->SetEnabled(visible);
    mRevealTime = visible ? kRevealDuration : 0.f;
}

void FieldScene::UpdatePeachPowers(float dt)
{
    if (Phases().Current() == "PeachPowers" && !mProgress->PeachPowersUnlocked())
    {
        mProgress->UnlockPeachPowers();
        PlayParticle("PeachLife", mPlayer->GetPosition());
    }
    for (auto& remaining : mCooldowns)
    {
        remaining = std::max(0.f, remaining - dt);
    }
    mHintTime = std::max(0.f, mHintTime - dt);
    if (mRevealTime > 0.f)
    {
        mRevealTime -= dt;
        if (mRevealTime <= 0.f)
        {
            RevealSeal(false);
        }
    }
}

void FieldScene::UsePeach(const toy::InputState& input)
{
    const auto key = std::ranges::find_if(kPowerKeys, [&](auto button) { return input.Pressed(button); });
    if (key == kPowerKeys.end())
    {
        return;
    }
    const auto index = key - kPowerKeys.begin();
    mHintTime = 1.4f;
    if (mCooldowns[index] > 0.f)
    {
        mPeachHint = "桃に力が戻るまで、もう少し待とう";
        return;
    }
    auto* seal = PlacedActor("ShadowSeal").Resolve();
    if (*key == toy::Button::DPadLeft)
    {
        bool healed{};
        for (const auto& member : PartyMembers())
        {
            auto* body = dynamic_cast<toy::kit::Character*>(member.Resolve());
            const auto hp = body ? body->GetStatus() : std::nullopt;
            if (hp && !hp->defeated && hp->hp < hp->maxHp)
            {
                toy::kit::health::Heal(*body, 40);
                PlayParticle("PeachLife", body->GetPosition());
                healed = true;
            }
        }
        if (!healed)
        {
            mPeachHint = "みんな元気だ。回復の必要はない";
            return;
        }
        mPeachHint = "草原の桃がみんなの傷を癒した";
    }
    else if (Phases().Current() == "SealPurified" || (mGuardian && mProgress->IsPurified(mGuardian->id)))
    {
        mPeachHint = "この印はもう浄化されている";
        return;
    }
    else if (*key == toy::Button::DPadUp)
    {
        RevealSeal(true);
        PlayParticle("PeachMemory", seal->GetPosition());
        mPeachHint = mGuardian ? "雪原の桃が黒い印を映し出した" : "雪原の桃が、祠の前に黒い印を映し出した";
    }
    else
    {
        if (mRevealTime <= 0.f)
        {
            mPeachHint = "まずL2＋↑で黒い印を見つけよう";
            return;
        }
        if (!toy::kit::NearXZ(mPlayer->GetPosition(), seal->GetPosition(), kPurifyRadius))
        {
            mPeachHint = "黒い印にもっと近づこう";
            return;
        }
        RevealSeal(false);
        PlayParticle("PeachPurify", seal->GetPosition());
        OnSealPurified();
    }
    mCooldowns[index] = kCooldownSeconds[index];
}

} // namespace onitaiji
