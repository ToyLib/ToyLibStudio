#include "KitScenario/Cutscene/ShotSequence.h"
#include "OnigashimaScene.h"
#include "../Audio/CombatSound.h"
#include "../Audio/EventSound.h"
#include "Camera/CameraManager.h"
#include "Graphics/Mesh/SkeletalMeshComponent.h"
#include "KitGameplay/MovementUtil.h"
#include "Physics/GravityComponent.h"
#include <algorithm>
#include <cmath>

namespace onitaiji
{
void OnigashimaScene::DressShadow(toy::SkeletalMeshComponent& skin)
{
    skin.SetEnableShadow(false);
    skin.SetOverrideColor(Vector3(.025f, .008f, .045f));
    skin.SetContourColor(Vector3(.72f, .025f, .12f));
    skin.SetContourFactor(1.035f);
}

void OnigashimaScene::UpdateFinalBattle(float dt)
{
    UpdateSpirit(dt);
    UpdateHandMark(dt);
    if (Phases().Current() == "IslandAltarFinalClones" && mLastPack == "IslandAltarFinalBattle")
    {
        ReviveGuardians();
    }
    if (mLastPack.starts_with("IslandAltarFinal"))
    {
        return;
    }

    // 直接開始時も会話終了時と同じ陣形にし、見守る二人を剣の届かない位置へ移す。
    RallyGuardians();
    PlaceSpectators();
}

void OnigashimaScene::PlaceSpectators()
{
    for (const char* id : {"AltarMaster", "RasetsumaruSpirit"})
    {
        if (auto* guest = PlacedPrefab(id).Resolve())
        {
            Vector3 point(std::string_view(id) == "AltarMaster" ? 10.f : 0.f, 0, -6);
            SnapToTop(point);
            guest->SetPosition(point);
            toy::kit::FaceTowardPointXZ(*guest, mPlayer->GetPosition());
        }
    }
}

void OnigashimaScene::UpdateShadowRise(float dt)
{
    const bool rising = Phases().Current() == "IslandAltarCoreShadowRise";
    if (!rising && mShadowPlaced)
    {
        return;
    }
    auto* shadow = dynamic_cast<toy::kit::Character*>(PlacedPrefab("Magakage").Resolve());
    auto* actor = shadow ? shadow->GetActorHandle().Resolve() : nullptr;
    auto* skin = actor ? actor->GetComponent<toy::SkeletalMeshComponent>() : nullptr;
    if (!skin)
    {
        RequestChange("Title");
        return;
    }

    const auto hero = mPlayer->GetPosition();
    auto* camera = GetApp()->GetCameraManager();
    if (!mShadowPlaced)
    {
        mShadowPlaced = true;
        mShadowTarget = shadow->GetPosition();
        shadow->SetCollisionEnabled(false);
        if (auto* gravity = shadow->Gravity())
        {
            gravity->SetTickEnabled(false);
        }
        DressShadow(*skin);
        toy::kit::FaceTowardPointXZ(*mPlayer, mShadowTarget);
        if (rising)
        {
            sound::kDarkMist.Play(GetApp());
            PlayParticle("ShadowBurst", hero, .28f);
            const auto face = mShadowTarget + Vector3(0, 2.3f, 0);
            const auto& shots = mDirection.cuts.at("ShadowRise").shots;
            toy::kit::cutscene::StageShot(mShadowRise, shots[0], hero);
            mShadowRise.Wait(shots[0].duration)
                .Do([this, hero]()
                {
                    sound::kBlackMark.Play(GetApp());
                    PlayParticle("ShadowWave", hero, .65f);
                });
            mShadowRise.Shot(hero + toy::kit::cutscene::ShotOffset(shots[1].eye),
                Vector3::Lerp(hero, mShadowTarget, .5f) + toy::kit::cutscene::ShotOffset(shots[1].target), shots[1].blend)
                .Wait(shots[1].duration)
                .Do([this]()
                {
                    sound::kShadowSpawn.Play(GetApp());
                    PlayParticle("ShadowBurst", mShadowTarget, .55f);
                });
            toy::kit::cutscene::StageShot(mShadowRise, shots[2], face);
            mShadowRise.Wait(shots[2].duration);
            toy::kit::cutscene::StageShot(mShadowRise, shots[3], hero);
            mShadowRise.Wait(shots[3].duration);
        }
    }
    const bool finished = rising && mShadowRise.Update(dt, *camera, mIslandView);
    const auto progress = [this, rising](float start, float duration)
    {
        // F9 で後続フェーズに入った場合は最終姿勢を直接適用する。
        if (!rising)
        {
            return 1.f;
        }
        const float t = std::clamp((mShadowRise.Elapsed() - start) / duration, 0.f, 1.f);
        return t * t * (3.f - 2.f * t);
    };

    // 足を支点に地面に沿った姿勢から起こし、同時に厚みを戻す。
    const auto& cues = mDirection.cuts.at("ShadowRise").cues;
    const float stretch = progress(cues.at("Stretch"), cues.at("StretchEnd") - cues.at("Stretch"));
    const auto& shots = mDirection.cuts.at("ShadowRise").shots;
    const float slide = progress(shots[0].duration, shots[1].duration);
    const float rise = progress(cues.at("Rise"), cues.at("RiseEnd") - cues.at("Rise"));
    const auto feet = Vector3::Lerp(hero, mShadowTarget, slide);
    shadow->SetPosition(feet + Vector3::UnitY * (.065f * (1.f - rise)));
    shadow->SetRotation(Quaternion(Vector3::UnitX, -.5f * Math::Pi * (1.f - rise)));
    skin->SetAxisScale(Vector3(1, .05f + .95f * stretch, .025f + .975f * rise));
    skin->SetOpacity(stretch * (.72f + .28f * rise));
    if (finished)
    {
        // 対峙した構図を会話開始まで維持する。
        EmitSignal("OniTaiji.ShadowRisen");
    }
}
} // namespace onitaiji
