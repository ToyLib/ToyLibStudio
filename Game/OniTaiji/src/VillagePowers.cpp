#include "VillageScene.h"
#include "KitCharacter/Combat/Health.h"
#include "KitGameplay/MovementUtil.h"
#include "Graphics/Effect/ParticleComponent.h"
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

void VillageScene::RevealSeal(bool visible)
{
    auto* seal = PlacedActor("ShadowSeal").Resolve();
    seal->GetComponent<toy::MeshComponent>()->SetVisible(visible);
    seal->GetComponent<toy::PointLightComponent>()->SetEnabled(visible);
    mRevealTime = visible ? kRevealDuration : 0.f;
}

void VillageScene::UpdatePeachPowers(float dt)
{
    if (!mProgress->PeachPowersUnlocked())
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

void VillageScene::UsePeach(const toy::InputState& input)
{
    const auto key = std::ranges::find_if(kPowerKeys, [&](auto button) { return input.Pressed(button); });
    if (key == kPowerKeys.end() || !mProgress->PeachPowersUnlocked())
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
    else if (Phases().Current() == "SealPurified")
    {
        mPeachHint = "この印はもう浄化されている";
        return;
    }
    else if (*key == toy::Button::DPadUp)
    {
        RevealSeal(true);
        PlayParticle("PeachMemory", seal->GetPosition());
        mPeachHint = "雪原の桃が、祠の前に黒い印を映し出した";
    }
    else
    {
        if (mRevealTime <= 0.f)
        {
            mPeachHint = "まず上で黒い印を見つけよう";
            return;
        }
        if (!toy::kit::NearXZ(mPlayer->GetPosition(), seal->GetPosition(), kPurifyRadius))
        {
            mPeachHint = "祠の前の印にもっと近づこう";
            return;
        }
        RevealSeal(false);
        PlayParticle("PeachPurify", seal->GetPosition());
        if (auto* mist = mMist.Resolve())
        {
            if (auto* effect = mist->GetComponent<toy::ParticleComponent>())
            {
                effect->Stop();
            }
        }
        SetLanterns(0);
        EmitSignal("OniTaiji.SealPurified");
        mPeachHint = mShadowFallen ? "山岳の桃が印を浄化した！" : "犬丸「桃太郎、見て！　獣の影が薄くなってる！」";
    }
    mCooldowns[index] = kCooldownSeconds[index];
}

} // namespace onitaiji
