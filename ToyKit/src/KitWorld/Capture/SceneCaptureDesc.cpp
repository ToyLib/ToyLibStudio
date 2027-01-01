#include "KitWorld/Capture/SceneCaptureDesc.h"
#include "KitCore/Project/DefinitionPaths.h"
#include <cmath>
#include <stdexcept>

namespace toy::kit {

void SceneCaptureDesc::Validate() const
{
    if (!DefinitionPaths::ValidId(id))
    {
        throw std::invalid_argument("Invalid capture ID: " + id);
    }
    if (mode < CaptureMode::Fixed || mode > CaptureMode::Water ||
        material < SurfaceMode::Plain || material > SurfaceMode::Water ||
        attachment.mode < CaptureMount::World || attachment.mode > CaptureMount::LookAt)
    {
        throw std::invalid_argument("Invalid capture mode");
    }
    if (camera.width < 1 || camera.width > 4096 || camera.height < 1 || camera.height > 4096)
    {
        throw std::invalid_argument("Capture dimension must be from 1 to 4096");
    }
    if (!std::isfinite(attachment.position.LengthSq()) || !std::isfinite(attachment.rotation.LengthSq()))
    {
        throw std::invalid_argument("Invalid camera offset");
    }
    if ((attachment.mode != CaptureMount::World && mode != CaptureMode::Fixed) ||
        (attachment.mode == CaptureMount::FollowBone && attachment.bone.empty()))
    {
        throw std::invalid_argument("Attachment requires Fixed mode and a named bone for FollowBone");
    }
    auto valid = [](float x, float lo, float hi) { return x >= lo && x <= hi; };
    if (!valid(scanlineStrength, 0, 1) || !valid(tint.x, 0, 1) ||
        !valid(tint.y, 0, 1) || !valid(tint.z, 0, 1) ||
        !valid(camera.fov, 1, 179) || !valid(camera.updateHz, 0, 240) ||
        !valid(area.scWidth, .01f, 10000) || !valid(area.scHeight, .01f, 10000) ||
        !valid(width, .01f, 10000) || !valid(height, .01f, 10000) || !valid(opacity, 0, 1))
    {
        throw std::invalid_argument("Capture settings out of range");
    }
}

} // namespace toy::kit
