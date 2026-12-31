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
    if (!rising && mShadowTime > 0.f)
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

    constexpr float kEnd = 8.5f;
    const auto hero = mPlayer->GetPosition();
    auto* camera = GetApp()->GetCameraManager();
    if (mShadowTime == 0.f)
    {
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
            mIslandView = camera->BeginTemporaryView(hero + Vector3(-2, 6, 1),
                                                     hero - Vector3(0, 0, 1.6f), .3f);
        }
    }
    const float before = mShadowTime;
    mShadowTime = rising ? std::min(kEnd, before + dt) : kEnd;
    const auto progress = [this](float start, float duration)
    {
        const float t = std::clamp((mShadowTime - start) / duration, 0.f, 1.f);
        return t * t * (3.f - 2.f * t);
    };

    // 足を支点に地面に沿った姿勢から起こし、同時に厚みを戻す。
    const float stretch = progress(.25f, 1.4f);
    const float slide = progress(1.6f, 3.3f);
    const float rise = progress(2.7f, 2.6f);
    const auto feet = Vector3::Lerp(hero, mShadowTarget, slide);
    shadow->SetPosition(feet + Vector3::UnitY * (.065f * (1.f - rise)));
    shadow->SetRotation(Quaternion(Vector3::UnitX, -.5f * Math::Pi * (1.f - rise)));
    skin->SetAxisScale(Vector3(1, .05f + .95f * stretch, .025f + .975f * rise));
    skin->SetOpacity(stretch * (.72f + .28f * rise));
    if (!rising)
    {
        return;
    }
    if (before < 1.6f && mShadowTime >= 1.6f)
    {
        sound::kBlackMark.Play(GetApp());
        PlayParticle("ShadowWave", hero, .65f);
        camera->RetargetTemporaryView(mIslandView, hero + Vector3(-7, 4, -2),
                                      Vector3::Lerp(hero, mShadowTarget, .5f) + Vector3::UnitY, 1.1f);
    }
    if (before < 4.9f && mShadowTime >= 4.9f)
    {
        sound::kShadowSpawn.Play(GetApp());
        PlayParticle("ShadowBurst", mShadowTarget, .55f);
        const auto face = mShadowTarget + Vector3(0, 2.3f, 0);
        camera->RetargetTemporaryView(mIslandView, face + Vector3(-1, .35f, 3.7f), face, .4f);
    }
    if (before < 6.7f && mShadowTime >= 6.7f)
    {
        const auto center = Vector3::Lerp(hero, mShadowTarget, .5f);
        camera->RetargetTemporaryView(mIslandView, center + Vector3(-9, 3.4f, 1),
                                      center + Vector3(0, 1.45f, 0), .65f);
    }
    camera->UpdateTemporaryView(mIslandView, dt);
    if (mShadowTime >= kEnd)
    {
        camera->CancelTemporaryView(mIslandView);
        mIslandView = 0;
        EmitSignal("OniTaiji.ShadowRisen");
    }
}
} // namespace onitaiji
