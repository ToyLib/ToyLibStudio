#include "KitCutscene/ShotSequence.h"
#include "../Audio/EventSound.h"
#include "VillageScene.h"
#include "Utils/Log.h"
#include "Engine/Core/Application.h"
#include "KitGameplay/MovementUtil.h"
#include "Graphics/Light/PointLightComponent.h"
#include "Graphics/Mesh/PrimitiveComponent.h"
#include <algorithm>
#include <cmath>

namespace onitaiji
{

namespace
{
const Vector3 kCrestOffset(0, 2.38f, 1.65f);
const std::array kColors{Vector3(.26f, 1.f, .38f), Vector3(.42f, .78f, 1.f), Vector3(1.f, .23f, .08f)};
}

void VillageScene::PreparePeachLights()
{
    for (std::size_t i = 0; i < kPeaches.size(); ++i)
    {
        auto* peach = PlacedActor(kPeaches[i]).Resolve();
        auto* mesh = peach->GetComponent<toy::MeshComponent>();
        auto* light = peach->CreateComponent<toy::PointLightComponent>();
        light->SetColor(kColors[i]);
        light->SetLocalOffset(Vector3(0, .6f, .85f));
        light->SetRadius(4.f);
        light->SetEnabled(false);
        mesh->SetContourFactor(1.06f);
        mesh->SetContourColor(kColors[i]);
    }
}

bool VillageScene::LightShrine(bool opened)
{
    auto* shrine = PlacedActor("PeachShrine").Resolve();
    if (!shrine)
    {
        RequestChange("Title");
        return false;
    }
    auto* beam = shrine->CreateComponent<toy::PrimitiveComponent>();
    beam->SetCylinder(.14f, 16.f);
    beam->SetLocalPositon(Vector3(0, 8, 0));
    beam->SetDrawMode(toy::PrimitiveDrawMode::Unlit);
    beam->SetColor(Vector3(1.f, .86f, .54f));
    beam->SetBlendAdd(true);
    auto* light = shrine->CreateComponent<toy::PointLightComponent>();
    light->SetLocalOffset(Vector3(0, 2, 2));
    light->SetColor(Vector3(1.f, .58f, .2f));
    light->SetIntensity(4.f);
    light->SetRadius(8.f);
    beam->SetVisible(!opened);
    if (opened)
    {
        light->SetLocalOffset(Vector3(0, 3, 4));
        light->SetIntensity(3.f);
    }
    return true;
}

void VillageScene::UpdateNight(float dt)
{
    auto* camera = GetApp()->GetCameraManager();
    if (!mNight.mCut.Started())
    {
        const auto& shots = mDirection.cuts.at("NightShrine").shots;
        const float duration = shots.at(0).duration;
        mNight.mCut.Wait(mDirection.cuts.at("NightShrine").cues.at("Caption1")).Do([this]()
        {
            // 別のカメラが使用中でも、桃の演出と進行は一度だけ開始する。
            toy::PostEffectDesc glow{};
            glow.stage0 = {.type = toy::PostEffectType::Bloom, .intensity = .55f};
            GetPostEffect().SetPostEffectOverride(glow);
            sound::kResonance.Play(GetApp());
        });
        const auto center = mPlayer->GetPosition() + Vector3(0, 1.4f, 0);
        toy::kit::cutscene::StageShot(mNight.mCut, shots.at(0), center);
        mNight.mCut.Tween(duration, [this, center, duration](float progress)
        {
            const float t = progress * duration;
            // 一つずつ袋から浮かび、桃太郎の周りを回ってから手元へ戻る。
            for (std::size_t i = 0; i < kPeaches.size(); ++i)
            {
                const float age = t - .55f * i;
                if (age <= 0.f)
                {
                    continue;
                }
                auto* peach = PlacedActor(kPeaches[i]).Resolve();
                auto* mesh = peach->GetComponent<toy::MeshComponent>();
                auto* light = peach->GetComponent<toy::PointLightComponent>();
                light->SetEnabled(true);
                mesh->SetVisible(true);
                const float rise = std::clamp(std::min(age, duration - t) / .8f, 0.f, 1.f);
                const float angle = t * 1.1f + i * 2.094395f;
                peach->SetScale(.85f * rise);
                peach->SetPosition(center + Vector3(1.7f * std::cos(angle), .5f + .35f * std::sin(age * 3.f),
                                                   1.7f * std::sin(angle)) * rise);
                light->SetIntensity(rise * (3.f + std::sin(age * 5.f)));
            }
        }).Do([this]()
        {
            for (const auto* id : kPeaches)
            {
                auto* peach = PlacedActor(id).Resolve();
                peach->GetComponent<toy::MeshComponent>()->SetVisible(false);
                if (auto* light = peach->GetComponent<toy::PointLightComponent>())
                {
                    light->SetEnabled(false);
                }
            }
            if (!LightShrine(false))
            {
                return;
            }
            sound::kGlow.Play(GetApp());
        });
        toy::kit::cutscene::StageShot(mNight.mCut, shots.at(1), PlacedActor("PeachShrine").Resolve()->GetPosition());
        mNight.mCut.Wait(shots.at(1).duration);
    }
    if (mNight.mCut.Update(dt, *camera, mNight.mView))
    {
        if (mNight.mView)
        {
            camera->CancelTemporaryView(mNight.mView);
        }
        mNight.mView = 0;
        GetPostEffect().SetPostEffectOverride(std::nullopt);
        EmitSignal("OniTaiji.ShrineLit");
    }
}

void VillageScene::UpdateCrestView(float dt)
{
    auto* camera = GetApp()->GetCameraManager();
    if (!mCrest.mCut.Started())
    {
        const auto* shrine = PlacedActor("PeachShrine").Resolve();
        if (!shrine)
        {
            return;
        }
        // 封印解除と同じ紋を正面から捉え、金色の花まで寄る。
        const auto crest = shrine->GetPosition() + kCrestOffset;
        const auto& shot = mDirection.cuts.at("Crest").shots.at(0);
        mCrest.mCut.Shot(crest + Vector3(0, .35f, 4.2f), crest, 0.f).Do([this]()
        {
            sound::kGlow.Play(GetApp());
            BlockCommandInput();
            mPlayer->SetVisible(!mCrest.mView);
        });
        toy::kit::cutscene::StageShot(mCrest.mCut, shot, crest);
        mCrest.mCut.Wait(shot.duration).ReturnView(.5f);
    }
    if (mCrest.mCut.Update(dt, *camera, mCrest.mView))
    {
        mCrest.mView = 0;
        mPlayer->SetVisible(true);
    }
}

void VillageScene::UpdateUnseal(float dt)
{
    auto* camera = GetApp()->GetCameraManager();
    auto* shrine = PlacedActor("PeachShrine").Resolve();
    auto* stele = PlacedActor("OathStele").Resolve();
    auto* beam = shrine ? shrine->GetComponent<toy::PrimitiveComponent>() : nullptr;
    auto* light = shrine ? shrine->GetComponent<toy::PointLightComponent>() : nullptr;
    if (!stele || !beam || !light)
    {
        toy::LogError("Village: missing shrine effects");
        RequestChange("Title");
        return;
    }
    const auto crest = shrine->GetPosition() + kCrestOffset;
    if (!mUnseal.mCut.Started())
    {
        // どの方向から調べても、紋と石碑が手前の桃太郎に隠れないようにする。
        const auto& cut = mDirection.cuts.at("Unseal");
        const float release = cut.shots.at(0).duration;
        const float risen = cut.cues.at("Risen");
        toy::kit::cutscene::StageShot(mUnseal.mCut, cut.shots.at(0), crest);
        sound::kResonance.Play(GetApp());
        mUnseal.mCut.Do([this]()
        {
            mPlayer->SetVisible(!mUnseal.mView);
        });
        toy::PostEffectDesc glow{};
        glow.stage0 = {.type = toy::PostEffectType::Bloom, .intensity = .65f};
        GetPostEffect().SetPostEffectOverride(glow);
        mUnseal.mCut.Tween(release, [this, crest, beam, light, release](float progress)
        {
            const float t = progress * release;
            // 三色の桃が紋を囲み、光の柱と一緒に紋の中心へ吸い込まれる。
            const float gather = std::clamp((release - t) / 1.1f, 0.f, 1.f);
            beam->SetAxisScale(Vector3(1, gather, 1));
            beam->SetLocalPositon(Vector3(0, 8.f * gather, 0));
            beam->SetVisible(t < release);
            for (std::size_t i = 0; i < kPeaches.size(); ++i)
            {
                auto* peach = PlacedActor(kPeaches[i]).Resolve();
                auto* halo = peach ? peach->GetComponent<toy::PointLightComponent>() : nullptr;
                if (!halo)
                {
                    toy::LogError("Village: missing peach light %s", kPeaches[i]);
                    RequestChange("Title");
                    return;
                }
                const float lift = std::clamp((t - .25f * i) / 1.2f, 0.f, 1.f);
                const float angle = 2.094395f * i + .8f * t;
                const float scale = lift * gather;
                const Vector3 orbit(1.48f * std::sin(angle), 1.18f * std::cos(angle) - .32f, .65f);
                peach->SetPosition(crest + orbit * scale + Vector3(0, -1.65f, 1.6f) * (1.f - lift));
                peach->SetScale(.76f * scale);
                peach->GetComponent<toy::MeshComponent>()->SetVisible(scale > 0.f);
                halo->SetEnabled(scale > 0.f);
                halo->SetIntensity(4.f * scale);
            }
            light->SetIntensity(4.f + 12.f * (1.f - gather));
        }).Do([this, stele, light]()
        {
            sound::kSealBreak.Play(GetApp());
            sound::kStoneRise.Play(GetApp());
            stele->GetComponent<toy::MeshComponent>()->SetVisible(true);
            light->SetLocalOffset(Vector3(0, 3, 4));
        });
        toy::kit::cutscene::StageShot(mUnseal.mCut, cut.shots.at(1), mUnseal.mStelePosition + Vector3(0, 1.68f, 0));
        mUnseal.mCut.Tween(risen - release, [this, stele, light](float u)
        {
            const float rise = u * u * (3.f - 2.f * u);
            stele->SetPosition(mUnseal.mStelePosition - Vector3(0, 3.8f * (1.f - rise), 0));
            light->SetIntensity(3.f + 13.f * std::max(0.f, 1.f - u * 6.f));
        }).Wait(cut.Duration() - risen).Do([this]()
        {
            GetPostEffect().SetPostEffectOverride(std::nullopt);
            mPlayer->SetVisible(true);
        }).ReturnView(.75f);
    }
    if (mUnseal.mCut.Update(dt, *camera, mUnseal.mView))
    {
        EmitSignal("OniTaiji.SteleRevealed");
    }
}

void VillageScene::ShowOath(bool past)
{
    mPlayer->SetVisible(!past);
    PlacedPrefab("OathStele").Resolve()->SetVisible(!past);
    auto* shrine = PlacedActor("PeachShrine").Resolve();
    if (auto* light = shrine->GetComponent<toy::PointLightComponent>())
    {
        light->SetEnabled(!past);
    }
    if (mProgress->GrandmotherHealed())
    {
        for (const auto* id : {"FallenGrandmother", "VillageGuard"})
        {
            if (auto* actor = PlacedPrefab(id).Resolve())
            {
                actor->SetVisible(!past);
            }
        }
        ShowPillar(past ? 0.f : 1.f);
        if (past)
        {
            auto* lamp = CreateActor<toy::Actor>();
            mOath.mMemoryLight = lamp->GetHandle();
            lamp->SetPosition(shrine->GetPosition() + Vector3(0, 3.f, 9.f));
            auto* light = lamp->CreateComponent<toy::PointLightComponent>();
            light->SetColor(Vector3(1.f, .81f, .58f));
            light->SetRadius(11.f);
            light->SetIntensity(3.5f);
        }
        else if (auto* lamp = mOath.mMemoryLight.Resolve())
        {
            lamp->DestroyActor();
        }
    }
    if (past)
    {
        toy::PostEffectDesc memory{};
        memory.stage0 = {.type = toy::PostEffectType::Sepia, .intensity = .8f};
        GetPostEffect().SetPostEffectOverride(memory);
    }
    else
    {
        GetPostEffect().SetPostEffectOverride(std::nullopt);
    }
}

void VillageScene::HoldOath()
{
    const auto* eye = FindMarker("OathMaster");
    auto* master = PlacedPrefab("YoungMaster").Resolve();
    if (!eye || !master)
    {
        RequestChange("Title");
        return;
    }
    const auto focus = master->GetPosition() + Vector3(0, 2.4f, 0);
    mOath.mCut.Reset();
    mOath.mCut.Shot(eye->position, focus, 0.f).WaitUntil([this]()
    {
        return Phases().Current() == "AfterOath" || Phases().Current() == "AfterSealMemory";
    }).Do([this]()
    {
        GetApp()->GetCameraManager()->CancelTemporaryView(mOath.mView);
        mOath.mView = 0;
        sound::kMemoryExit.Play(GetApp());
        ShowOath(false);
    });
    mOath.mCut.Update(0.f, *GetApp()->GetCameraManager(), mOath.mView);
    if (!mOath.mView)
    {
        RequestChange("Title");
    }
}

void VillageScene::PlayOath(const std::string& scenario)
{
    if (scenario == "SealMemory" && mTablet.mView)
    {
        GetApp()->GetCameraManager()->CancelTemporaryView(mTablet.mView);
        mTablet.mView = 0;
        if (auto* tag = mTablet.mActor.Resolve())
        {
            tag->DestroyActor();
        }
    }
    const auto master = PlacedPrefab("YoungMaster");
    const auto oni = PlacedPrefab("Rasetsumaru");
    const auto* eye = FindMarker("OathMaster");
    auto* shrine = PlacedActor("PeachShrine").Resolve();
    if (!mPlayer || !Dialogue() || !eye || !master.Resolve() || !oni.Resolve() ||
        !PlacedPrefab("YoungGrandfather").Resolve() || !PlacedPrefab("YoungGrandmother").Resolve() ||
        !PlacedPrefab("OathStele").Resolve() || !shrine ||
        (scenario == "VillageOath" && !shrine->GetComponent<toy::PointLightComponent>()))
    {
        toy::LogError("Village: missing oath cast or shrine");
        RequestChange("Title");
        return;
    }
    auto hold = [this] { HoldOath(); };
    if (!Dialogue()->Play(scenario, {"YoungMaster", master}, {"Rasetsumaru", oni}, hold, {.duration = 0.f}))
    {
        toy::LogError("Village: cannot play %s", scenario.c_str());
        RequestChange("Title");
        return;
    }
    sound::kMemoryEnter.Play(GetApp());
    ShowOath(true);
}

} // namespace onitaiji
