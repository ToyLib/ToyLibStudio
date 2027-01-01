#include "KitWorld/Capture/SceneCaptureRuntime.h"
#include "Graphics/Effect/RenderSurfaceComponent.h"
#include "Engine/Core/Actor.h"
#include "Graphics/Mesh/SkeletalMeshComponent.h"

namespace toy::kit {

MountedCapture::MountedCapture(Actor* actor)
    : SceneCaptureComponent(actor), mPosition(actor->GetPosition()),
      mRotation(actor->GetRotation()), mScale(actor->GetScale()) {}

void MountedCapture::Bind(ActorHandle target)
{
    mTarget = target;
    ApplyPose();
}

bool MountedCapture::ApplyPose()
{
    const auto& a = attachment;
    if (a.mode == CaptureMount::World)
    {
        return true;
    }
    auto* target = mTarget.Resolve();
    auto* camera = GetOwner();
    if (!target || target == camera)
    {
        return false;
    }
    auto point = target->GetPosition();
    auto rotation = target->GetRotation();
    if (a.mode == CaptureMount::FollowBone)
    {
        auto* mesh = target->GetComponent<SkeletalMeshComponent>();
        Matrix4 joint;
        if (!mesh || !mesh->BoneWorld(a.bone, joint))
        {
            return false;
        }
        point = joint.GetTranslation();
        rotation = Quaternion::CreateFromMatrix(joint);
    }
    auto offset = a.position * (a.followScale ? target->GetScale() : 1.f);
    auto angles = Quaternion::FromEulerDegrees(a.rotation);
    if (a.mode == CaptureMount::LookAt)
    {
        // 配置時の位置を保ち、カメラの前方（ローカルの −Z）を注視点に向ける。
        auto z = mPosition - (point + offset);
        if (z.LengthSq() < 1e-8f)
        {
            return false;
        }
        z.Normalize();
        // 真上や真下を向くと Y 軸との外積がほぼゼロになるため、代わりに Z 軸を使う。
        auto up = std::abs(z.y) > .999f ? Vector3::UnitZ : Vector3::UnitY;
        auto x = Vector3::Normalize(Vector3::Cross(up, z));
        rotation = Quaternion::CreateFromMatrix(Matrix4::CreateFromAxes(x, Vector3::Cross(z, x), z));
        camera->SetPosition(mPosition);
    }
    else
    {
        if (!a.followRotation)
        {
            rotation = mRotation;
        }
        camera->SetPosition((a.followPosition ? point : mPosition) + Vector3::Transform(offset, rotation));
    }
    camera->SetRotation(Quaternion::Concatenate(angles, rotation));
    camera->SetScale(mScale * (a.followScale ? target->GetScale() : 1.f));
    return true;
}

void MountedCapture::OnUpdate(float dt)
{
    SetHiddenActor(attachment.mode != CaptureMount::World && attachment.hideTarget ? mTarget : ActorHandle{});
    ApplyPose(); // 追従先を失っても、最後に有効だった姿勢で撮影を続ける。
    SceneCaptureComponent::OnUpdate(dt);
}

static void ApplySurface(RenderSurfaceComponent& plane, const SceneCaptureDesc& d)
{
    plane.SetScale(d.width, d.height);
    plane.SetFlip(d.flipX, d.flipY);
    plane.SetSurfaceMode(d.material);
    plane.SetOpacity(d.opacity);
    plane.SetTint(d.tint);
    plane.SetScanlineStrength(d.scanlineStrength);
}

MountedCapture* AttachCapture(Actor& actor, const SceneCaptureDesc& d)
{
    d.Validate();
    if (d.mode == CaptureMode::Water)
    {
        const Quaternion horizontal(Vector3::UnitX, Math::ToRadians(90.f));
        actor.SetRotation(Quaternion::Concatenate(horizontal, actor.GetRotation()));
    }
    auto* capture = actor.CreateComponent<MountedCapture>();
    capture->attachment = d.attachment;
    capture->Init({.width = d.camera.width, .height = d.camera.height,
                   .fov = d.camera.fov, .updateHz = d.camera.updateHz});
    capture->SetCaptureMode(d.mode);
    capture->SetSurfaceInfo(d.area);
    if (d.surface)
    {
        auto* plane = actor.CreateComponent<RenderSurfaceComponent>();
        plane->SetTexture(capture->GetColorTexture());
        ApplySurface(*plane, d);
    }
    return capture;
}
} // namespace toy::kit
