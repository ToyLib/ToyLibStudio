#include "PeachCommands.h"
#include "ToyLib.h"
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
// 会話でフィールドが停止している間も、三つの桃だけ同じ拍子で光らせる。
class ResonanceActor final : public toy::Actor
{
public:
    ResonanceActor(toy::Application* app, Vector3 center, std::array<toy::ActorHandle, 3> peaches,
                   const toy::kit::StageGlow& glow)
        : Actor(app), mCenter(center), mPeaches(peaches), mGlow(glow)
    {
        SetUpdateWhilePaused(true);
        for (std::size_t i = 0; i < mPeaches.size(); ++i)
        {
            auto* peach = mPeaches[i].Resolve();
            const auto& rgb = mGlow.colors[i];
            const Vector3 color(rgb[0], rgb[1], rgb[2]);
            auto* mesh = peach->GetComponent<toy::MeshComponent>();
            mesh->SetContourColor(color);
            mesh->SetContourFactor(1.08f);
            auto* light = peach->CreateComponent<toy::PointLightComponent>();
            light->SetColor(color);
            light->SetRadius(4.f);
            light->SetEnabled(false);
            auto* ray = peach->CreateComponent<toy::PrimitiveComponent>();
            ray->SetCylinder(.045f, 24.f);
            ray->SetLocalPositon(Vector3(0, 12.f, 0));
            ray->SetColor(color);
            ray->SetDrawMode(toy::PrimitiveDrawMode::Unlit);
            ray->SetVisible(false);
        }
    }

    void OnUpdate(float dt) override
    {
        mTime += dt;
        const float pulse = .5f + .5f * std::sin(mTime * mGlow.pulseSpeed);
        for (std::size_t i = 0; i < mPeaches.size(); ++i)
        {
            const float rise = std::clamp((mTime - mGlow.stagger * i) / mGlow.seconds, 0.f, 1.f);
            auto* peach = mPeaches[i].Resolve();
            if (!peach || rise <= 0.f)
            {
                continue;
            }
            peach->SetPosition(mCenter + Vector3((static_cast<float>(i) - 1.f) * mGlow.spacing,
                mGlow.height + rise * (mGlow.rise + .14f * pulse + (i == 1 ? .45f : 0.f)), 0));
            peach->SetScale(rise * (.67f + .1f * pulse));
            peach->GetComponent<toy::MeshComponent>()->SetVisible(true);
            auto* light = peach->GetComponent<toy::PointLightComponent>();
            light->SetEnabled(true);
            light->SetIntensity(rise * (mGlow.intensity + mGlow.pulseIntensity * pulse));
            peach->GetComponent<toy::PrimitiveComponent>()->SetVisible(mTime > mGlow.beamDelay);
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
    toy::kit::StageGlow mGlow;
    float mTime{};
};

constexpr float kPurifyRadius{4.f};
constexpr float kRevealDuration{12.f};
}

void FieldScene::OnCharactersPlaced()
{
    if (mGuardian && mGuardian->id != Guardian::Inumaru && mProgress->CanRevisit())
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
    return PhasePeaches();
}

FieldScene::PeachSlots FieldScene::PhasePeaches() const
{
    return mGuardian && Phases().Current() == "Revisit" ? PeachSlots{true, true, true} : PeachSlots{};
}

bool FieldScene::CanUsePeaches() const
{
    return std::ranges::any_of(AvailablePeaches(), [](bool enabled) { return enabled; });
}

bool FieldScene::PeachPressed(const toy::InputState& input, toy::Button button) const
{
    const auto key = std::ranges::find(kPeachCommands, button, &PeachCommand::button);
    return key != kPeachCommands.end() && input.Down(toy::Button::L2) && input.Pressed(button) &&
        AvailablePeaches()[key - kPeachCommands.begin()];
}

const toy::kit::ScenarioStaging* FieldScene::FindStaging(const std::string& scenario) const
{
    if (!Dialogue() || !Dialogue()->Supports(scenario))
    {
        return nullptr;
    }
    const auto& stage = GetScenario(scenario).staging;
    return stage ? &*stage : nullptr;
}

void FieldScene::PlayStageSound(const toy::kit::ScenarioStaging& stage)
{
    if (stage.sound && !stage.sound->path.empty())
    {
        const auto& sound = *stage.sound;
        const auto slash = sound.path.find('/');
        toy::kit::PlaySE(GetApp(), sound.path.substr(0, slash), sound.path.substr(slash + 1),
                         {.volume = sound.volume});
    }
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
    auto* body = guardian ? guardian->GetActorHandle().Resolve() : nullptr;
    auto* model = body ? body->GetComponent<toy::SkeletalMeshComponent>() : nullptr;
    if (!model || !seal || !Dialogue())
    {
        return false;
    }
    const auto* staging = FindStaging(mGuardian->awakening);
    if (!staging || !staging->firstXZ || !staging->secondXZ)
    {
        toy::LogError("%s: missing guardian staging", mGuardian->awakening);
        return false;
    }
    const auto& stage = *staging;
    const auto origin = seal->GetPosition();
    auto spot = origin + Vector3((*stage.secondXZ)[0], 0, (*stage.secondXZ)[1]);
    auto hero = origin + Vector3((*stage.firstXZ)[0], 0, (*stage.firstXZ)[1]);
    if (!SnapToTop(spot) || !SnapToTop(hero))
    {
        return false;
    }
    const auto previousGuardian = guardian->GetPosition();
    const auto previousHero = mPlayer->GetPosition();
    const auto scale = model->GetLocalScale();
    guardian->SetPosition(spot);
    mPlayer->SetPosition(hero);
    const auto finish = [this, handle, scale, guest, stage]()
    {
        if (auto* actor = handle.Resolve())
        {
            if (auto* body = actor->GetActorHandle().Resolve())
            {
                if (auto* mesh = body->GetComponent<toy::SkeletalMeshComponent>())
                {
                    mesh->SetLocalScale(scale);
                }
            }
            if (stage.particles && !stage.particles->end.empty())
            {
                PlayParticle(stage.particles->end, actor->GetPosition());
            }
            if (guest)
            {
                actor->SetVisible(false);
            }
        }
        PlacedActor("ShadowSeal").Resolve()->GetComponent<toy::PointLightComponent>()->SetEnabled(false);
        if (mProgress->Purify(mGuardian->id))
        {
            EmitSignal("OniTaiji.RegionPurified");
        }
        if (stage.message)
        {
            mPeachHint = stage.message->text;
            mHintTime = stage.message->seconds;
        }
    };
    if (guest)
    {
        guardian->SetVisible(true);
    }
    if (!Dialogue()->Play(mGuardian->awakening, {"Momotaro", mPlayer->GetTargetHandle()},
                          {cast, handle}, finish))
    {
        if (guest)
        {
            guardian->SetVisible(false);
        }
        guardian->SetPosition(previousGuardian);
        mPlayer->SetPosition(previousHero);
        return false;
    }
    if (stage.secondScale)
    {
        model->SetLocalScale(*stage.secondScale);
    }
    if (stage.light)
    {
        auto* light = seal->GetComponent<toy::PointLightComponent>();
        const auto& color = stage.light->color;
        light->SetColor(Vector3(color[0], color[1], color[2]));
        light->SetIntensity(stage.light->intensity);
        light->SetEnabled(true);
    }
    PlayStageSound(stage);
    if (stage.particles)
    {
        const auto& particles = *stage.particles;
        if (!particles.intro.empty())
        {
            PlayParticle(particles.intro, origin + Vector3(0, particles.height, 0));
        }
        if (!particles.start.empty())
        {
            PlayParticle(particles.start, spot);
        }
    }
    return true;
}

void FieldScene::StartResonance(const std::string& scenario)
{
    const auto dog = PlacedPrefab("InumaruCompanion");
    auto* companion = dog.Resolve();
    const auto* stage = FindStaging(scenario);
    if (!companion || !mPlayer || !stage || !stage->glow || !stage->secondXZ)
    {
        toy::LogError("%s: missing resonance cast", GetSceneID());
        RequestChange("Title");
        return;
    }
    const auto spot = PlacedActor("ShadowSeal").Resolve()->GetPosition();
    const auto& offset = *stage->secondXZ;
    auto ground = spot + Vector3(offset[0], 0, offset[1]);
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
    auto* effect = CreateActor<ResonanceActor>(center, peaches, *stage->glow);
    const auto finish = [this, handle = effect->GetHandle()]()
    {
        if (auto* actor = handle.Resolve())
        {
            static_cast<ResonanceActor*>(actor)->Finish();
        }
        mProgress->ReturnHome();
        mHintTime = 0.f;
    };
    if (!Dialogue()->Play(scenario, {"Momotaro", mPlayer->GetTargetHandle()},
                          {"InumaruCompanion", dog}, finish))
    {
        toy::LogError("%s: cannot play %s", GetSceneID(), scenario.c_str());
        finish();
        return;
    }
    PlayStageSound(*stage);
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
    const auto key = std::ranges::find_if(kPeachCommands, [&](const auto& command)
    {
        return PeachPressed(input, command.button);
    });
    if (key == kPeachCommands.end())
    {
        return;
    }
    const auto index = key - kPeachCommands.begin();
    mHintTime = 1.4f;
    if (mCooldowns[index] > 0.f)
    {
        mPeachHint = "桃に力が戻るまで、もう少し待とう";
        return;
    }
    if (key->button == kLifeCommand.button)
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
    else if (!UseSealPower(key->button))
    {
        return;
    }
    if (!mGuardian || key->button != kPurifyCommand.button)
    {
        key->cue.Play(GetApp());
    }
    mCooldowns[index] = key->cooldown;
}

bool FieldScene::UseSealPower(toy::Button button)
{
    if (mGuardian && mProgress->IsPurified(mGuardian->id))
    {
        mPeachHint = "この印はもう浄化されている";
        return false;
    }
    auto* seal = PlacedActor("ShadowSeal").Resolve();
    if (button == kMemoryCommand.button)
    {
        RevealSeal(true);
        PlayParticle("PeachMemory", seal->GetPosition());
        mPeachHint = "雪原の桃が黒い印を映し出した";
    }
    else
    {
        if (mRevealTime <= 0.f)
        {
            mPeachHint = "まず" + CommandLabel(toy::Button::DPadUp) + "で黒い印を見つけよう";
            return false;
        }
        if (!toy::kit::NearXZ(mPlayer->GetPosition(), seal->GetPosition(), kPurifyRadius))
        {
            mPeachHint = "黒い印にもっと近づこう";
            return false;
        }
        RevealSeal(false);
        OnSealPurified();
    }
    return true;
}

} // namespace onitaiji
