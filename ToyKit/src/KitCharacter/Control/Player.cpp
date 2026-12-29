#include "KitCharacter/CharacterFactory.h"
#include "Camera/CameraManager.h"
#include "Camera/FollowCameraComponent.h"
#include "Camera/OrbitCameraComponent.h"

namespace toy::kit::character {

CharacterCreateInfo MakePlayerCreateInfo(const CharacterDesc& c)
{
    auto desc = MakeCharacterCreateInfo(c);
    const auto control = c.ResolvePlayer();
    desc.idleClip = c.ResolvePlayerMotions().idle;
    desc.colliderFlags = toy::C_FOOT | toy::C_BODY | toy::C_PLAYER_TEAM;
    desc.control = CharacterCreateInfo::Control::Player;
    desc.enableLockOnCombat = c.ResolveLockOn();
    desc.preferNearestLockOnTarget = true;
    desc.autoRetargetOnDefeat = true;
    desc.visionFilter = EnemyBodyFilter();
    desc.lockBreakDist = control.breakDistance;
    desc.lockLostGraceSec = control.lostGraceSec;
    desc.freezeCameraYInAir = true;
    desc.orbitWallCollision = control.orbitWallCollision;
    desc.followWallCollision = control.followWallCollision;
    return desc;
}

void BindPlayerCamera(Application* app, Character& body, const PlayerControlDesc& control)
{
    if (auto* orbit = body.GetOrbitCamera())
    {
        orbit->SetDistanceScale(control.orbitDistanceScale);
    }
    if (auto* follow = body.GetFollowCamera())
    {
        follow->SetDistance(control.followDistance, control.followHeight);
        follow->SetTargetDistance(control.followTargetDistance);
    }
    // 操作を差し替えた場合も、ロック状態に連動してカメラを切り替える。
    body.OnPlayModeChanged().Connect([app, &body, keepView = control.inheritFollowView](const PlayModeEvent& e)
    {
        if (!body.AutoCameraEnabled())
        {
            return;
        }
        auto* cameras = app->GetCameraManager();
        if (e.locked)
        {
            if (auto* camera = body.GetFollowCamera())
            {
                cameras->Activate(camera->Handle());
            }
        }
        else
        {
            if (auto* camera = body.GetOrbitCamera())
            {
                const auto* follow = body.GetFollowCamera();
                const bool inherit = keepView && follow && cameras->GetActiveCamera() == follow;
                if (cameras->Activate(camera->Handle()) && inherit)
                {
                    camera->InheritView(follow->GetCameraPosition(), follow->GetCameraTarget());
                }
            }
        }
    });
}

} // namespace toy::kit::character
