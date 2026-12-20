#include "KitCharacter/CharacterFactory.h"
#include "Camera/CameraManager.h"
#include "Camera/FollowCameraComponent.h"
#include "Camera/OrbitCameraComponent.h"

namespace toy::kit::character {

CharacterCreateInfo MakePlayerCreateInfo(const CharacterDesc& c)
{
    auto desc = MakeCharacterCreateInfo(c);
    desc.idleClip = c.player.motions.idle;
    desc.colliderFlags = toy::C_FOOT | toy::C_BODY | toy::C_PLAYER_TEAM;
    desc.enablePlayerControl = true;
    desc.enableLockOnCombat = c.player.lockOn;
    desc.preferNearestLockOnTarget = true;
    desc.autoRetargetOnDefeat = true;
    desc.visionFilter = EnemyBodyFilter();
    desc.lockBreakDist = c.player.breakDistance;
    desc.lockLostGraceSec = c.player.lostGraceSec;
    desc.freezeCameraYInAir = true;
    desc.orbitWallCollision = c.player.orbitWallCollision;
    desc.followWallCollision = c.player.followWallCollision;
    return desc;
}

void BindPlayerCamera(Application* app, Character& body)
{
    // 操作を差し替えた場合も、ロック状態に連動してカメラを切り替える。
    body.OnPlayModeChanged().Connect([app, &body](const PlayModeEvent& e)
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
                cameras->Activate(camera->Handle());
            }
        }
    });
}

} // namespace toy::kit::character
