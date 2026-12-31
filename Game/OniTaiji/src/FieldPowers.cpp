#include "FieldScene.h"
#include "Utils/Log.h"
#include "KitCharacter/Combat/Health.h"
#include "KitGameplay/MovementUtil.h"
#include "Graphics/Light/PointLightComponent.h"
#include "Graphics/Mesh/MeshComponent.h"
#include "Graphics/Mesh/PrimitiveComponent.h"
#include <cmath>
#include <algorithm>

namespace onitaiji
{

namespace
{
constexpr std::array kGlowIds{"FieldGlow", "SnowGlow", "MountainGlow"};
const std::array kGlowColors{Vector3(.26f, 1.f, .38f), Vector3(.42f, .78f, 1.f), Vector3(1.f, .23f, .08f)};

// 会話でフィールドが停止している間も、三つの桃だけ同じ拍子で光らせる。
class ResonanceActor final : public toy::Actor
{
public:
    ResonanceActor(toy::Application* app, Vector3 center, std::array<toy::ActorHandle, 3> peaches)
        : Actor(app), mCenter(center), mPeaches(peaches)
    {
        SetUpdateWhilePaused(true);
        for (std::size_t i = 0; i < mPeaches.size(); ++i)
        {
            auto* peach = mPeaches[i].Resolve();
            auto* mesh = peach->GetComponent<toy::MeshComponent>();
            mesh->SetContourColor(kGlowColors[i]);
            mesh->SetContourFactor(1.08f);
            auto* light = peach->CreateComponent<toy::PointLightComponent>();
            light->SetColor(kGlowColors[i]);
            light->SetRadius(4.f);
            light->SetEnabled(false);
            auto* ray = peach->CreateComponent<toy::PrimitiveComponent>();
            ray->SetCylinder(.045f, 24.f);
            ray->SetLocalPositon(Vector3(0, 12.f, 0));
            ray->SetColor(kGlowColors[i]);
            ray->SetDrawMode(toy::PrimitiveDrawMode::Unlit);
            ray->SetVisible(false);
        }
    }

    void OnUpdate(float dt) override
    {
        mTime += dt;
        const float pulse = .5f + .5f * std::sin(mTime * 5.f);
        for (std::size_t i = 0; i < mPeaches.size(); ++i)
        {
            const float rise = std::clamp((mTime - .28f * i) / .8f, 0.f, 1.f);
            auto* peach = mPeaches[i].Resolve();
            if (!peach || rise <= 0.f)
            {
                continue;
            }
            peach->SetPosition(mCenter + Vector3((static_cast<float>(i) - 1.f) * 1.1f,
                1.25f + rise * (1.1f + .14f * pulse + (i == 1 ? .45f : 0.f)), 0));
            peach->SetScale(rise * (.67f + .1f * pulse));
            peach->GetComponent<toy::MeshComponent>()->SetVisible(true);
            auto* light = peach->GetComponent<toy::PointLightComponent>();
            light->SetEnabled(true);
            light->SetIntensity(rise * (2.f + 4.f * pulse));
            peach->GetComponent<toy::PrimitiveComponent>()->SetVisible(mTime > 1.6f);
        }
    }

    void Finish()
    {
        for (const auto& handle : mPeaches)
        {
            if (auto* peach = handle.Resolve())
            {
                peach->DestroyActor();
            }
        }
        DestroyActor();
    }

private:
    Vector3 mCenter{};
    std::array<toy::ActorHandle, 3> mPeaches{};
    float mTime{};
};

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
    if (mGuardian)
    {
        for (const auto* id : kGlowIds)
        {
            auto* peach = PlacedActor(id).Resolve();
            auto* mesh = peach ? peach->GetComponent<toy::MeshComponent>() : nullptr;
            if (!mesh)
            {
                toy::LogError("%s: missing %s", GetSceneID(), id);
                RequestChange("Title");
                return;
            }
            mesh->SetVisible(false);
        }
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

FieldScene::PeachSlots FieldScene::AvailablePeaches() const
{
    if (!mPlayer || mPlayer->IsDefeated() || !mProgress->PeachPowersUnlocked())
    {
        return {};
    }
    const auto& phase = Phases().Current();
    if (phase == "GrandmotherFound" || phase == "VillageWave1" ||
        phase == "VillageWave3Purified" || phase == "VillageWaveBoss")
    {
        return {true, false, false};
    }
    if (phase == "GrandmotherHealed")
    {
        return {false, true, false};
    }
    if (phase.starts_with("VillageWave2"))
    {
        return {true, true, false};
    }
    if (phase == "VillageWave3")
    {
        return {true, false, true};
    }
    if (phase == "PeachPowers" || phase == "SealPurified" || (mGuardian && phase == "Revisit"))
    {
        return {true, true, true};
    }
    return {};
}

bool FieldScene::CanUsePeaches() const
{
    return std::ranges::any_of(AvailablePeaches(), [](bool enabled) { return enabled; });
}

bool FieldScene::PeachPressed(const toy::InputState& input, toy::Button button) const
{
    const auto key = std::ranges::find(kPowerKeys, button);
    return key != kPowerKeys.end() && input.Down(toy::Button::L2) && input.Pressed(button) &&
        AvailablePeaches()[key - kPowerKeys.begin()];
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
        mResonancePending = mProgress->Purify(mGuardian->id);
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

void FieldScene::StartResonance()
{
    mResonancePending = false;
    const auto dog = PlacedPrefab("InumaruCompanion");
    auto* companion = dog.Resolve();
    if (!companion || !mPlayer)
    {
        toy::LogError("%s: missing resonance cast", GetSceneID());
        RequestChange("Title");
        return;
    }
    const auto spot = PlacedActor("ShadowSeal").Resolve()->GetPosition();
    auto ground = spot;
    if (SnapToTop(ground))
    {
        companion->SetPosition(ground);
    }
    const auto center = (mPlayer->GetPosition() + companion->GetPosition()) * .5f;
    std::array<toy::ActorHandle, 3> peaches;
    for (std::size_t i = 0; i < peaches.size(); ++i)
    {
        peaches[i] = PlacedActor(kGlowIds[i]);
    }
    auto* effect = CreateActor<ResonanceActor>(center, peaches);
    const auto finish = [this, handle = effect->GetHandle()]()
    {
        if (auto* actor = handle.Resolve())
        {
            static_cast<ResonanceActor*>(actor)->Finish();
        }
        mProgress->ReturnHome();
        mHintTime = 0.f;
    };
    if (!Dialogue()->Play("PeachResonance", {"Momotaro", mPlayer->GetTargetHandle()},
                          {"InumaruCompanion", dog}, finish,
                          {.sideDistance = 6.f, .towardFirst = 1.f, .eyeHeight = 1.5f, .targetHeight = 1.9f}))
    {
        toy::LogError("%s: cannot play PeachResonance", GetSceneID());
        finish();
    }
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
    const auto key = std::ranges::find_if(kPowerKeys, [&](auto button) { return PeachPressed(input, button); });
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
    else if (Phases().Current().starts_with("VillageWave3"))
    {
        if (*key != toy::Button::DPadRight || !PurifyRift())
        {
            mHintTime = 0.f;
            return;
        }
    }
    else if (Phases().Current().starts_with("VillageWave2"))
    {
        if (*key != toy::Button::DPadUp || !RevealPack())
        {
            return;
        }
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
