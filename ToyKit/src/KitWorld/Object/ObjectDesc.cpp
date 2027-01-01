#include "KitWorld/Object/ObjectDesc.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "Physics/BoundingVolumeComponent.h"
#include "../../KitScene/Layout/SceneLayoutValidation.h"
#include <cmath>

namespace toy::kit {
namespace {
namespace fs = std::filesystem;

void Check(bool valid, const char* key)
{
    if (!valid)
    {
        throw std::invalid_argument(key);
    }
}

}
void ObjectDesc::Validate() const
{
    if (interaction)
    {
        interaction->Validate();
    }
    Check(DefinitionPaths::ValidId(id), "Invalid object ID");
    auto inFolder = [](const std::string& file, const char* folder) {
        return file.starts_with(DefinitionPaths::Prefix(folder)) ||
               file.starts_with(DefinitionPaths::StandardAsset(folder) + "/");
    };
    auto asset = [&](const std::string& file, const char* folder) {
        const fs::path path(file);
        Check(inFolder(file, folder) && path.has_filename() && path.lexically_normal() == path &&
              file.find_first_of("\\:") == std::string::npos && file.find('\0') == std::string::npos, folder);
    };
    auto finite = [](Vector3 v) {
        return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
    };
    const int sources = int(!model.empty()) + int(!texture.empty()) + int(primitive.has_value());
    Check(sources == 1, "Expected one object source");
    Check(!useSceneRendering || (!IsBillboard() && !toon && outline == ObjectOutline{}),
          "Scene rendering requires a mesh without local styling");
    if (IsBillboard())
    {
        asset(texture, DefinitionPaths::Textures);
        Check(facing == BillboardFacing::YAxis || facing == BillboardFacing::CameraFacing ||
              facing == BillboardFacing::ScreenAligned, "Invalid billboard facing");
        Check(pivot == BillboardPivot::Center || pivot == BillboardPivot::BottomCenter, "Invalid billboard pivot");
        Check(shading == BillboardShading::SimpleLit || shading == BillboardShading::Unlit, "Invalid billboard shading");
    }
    else
    {
        if (primitive)
        {
            detail::ValidatePrimitive(*primitive, Vector3::Zero, Quaternion::Identity, 1.f);
        }
        else
        {
            asset(model, inFolder(model, DefinitionPaths::Models) ? DefinitionPaths::Models : DefinitionPaths::Objects);
        }
        Check(finite(rotation) && finite(outline.start) && finite(outline.end) &&
              std::isfinite(outline.factor) && outline.factor >= 1 &&
              std::isfinite(outline.cycleSec) && outline.cycleSec >= 0, "Invalid outline or rotation");
    }
    Check(std::isfinite(scale) && scale > 0 && finite(offset), "Invalid scale or offset");
    Check(shadowMode == SimpleShadowMode::Contact || shadowMode == SimpleShadowMode::Directional,
          "Invalid simple shadow mode");
    Check(maxStretch >= 1 && maxStretch <= 8 && std::isfinite(shadowScale) && shadowScale > 0 &&
          shadowAlpha >= 0 && shadowAlpha <= 1, "Invalid simple shadow");
    Check(finite(boxOffset) && finite(boxScale) && boxScale.x > 0 && boxScale.y > 0 && boxScale.z > 0,
          "Invalid collider");
    if (!sound.empty())
    {
        asset(sound, DefinitionPaths::SE);
    }
    Check(volume >= 0 && volume <= 1, "Invalid volume");
    for (const auto& ref : particles)
    {
        Check(DefinitionPaths::ValidId(ref.type) && finite(ref.offset) &&
              std::isfinite(ref.scale) && ref.scale > 0, "Invalid particle reference");
    }
    for (const auto& light : lights)
    {
        Check(light.IsValid(), "Invalid local light");
    }
}

Cube ObjectDesc::PrimitiveBounds() const
{
    const Vector3 half = std::visit([](const auto& shape) -> Vector3 {
        using T = std::decay_t<decltype(shape)>;
        // 水平な面には上面を Y=0 に保ったまま判定用の厚みを持たせる。
        if constexpr (std::is_same_v<T, primitive::Box>)
        {
            return shape.size * .5f;
        }
        else if constexpr (requires { shape.width; })
        {
            return Vector3{shape.width*.5f, 0, shape.depth*.5f};
        }
        else if constexpr (std::is_same_v<T, primitive::Ring>)
        {
            return Vector3{shape.outerRadius, 0, shape.outerRadius};
        }
        else if constexpr (std::is_same_v<T, primitive::Sphere>)
        {
            return Vector3::One * shape.radius;
        }
        else
        {
            return Vector3{shape.radius, shape.height*.5f, shape.radius};
        }
    }, primitive.value().shape);
    return {Vector3{-half.x, half.y == 0 ? -.01f : -half.y, -half.z}, half};
}

Cube ObjectDesc::BillboardBounds(int width, int height) const
{
    // カメラに追従しない判定箱。奥行きは幅を基準に Box scale で調整する。
    const float half = width * .5f;
    const float bottom = pivot == BillboardPivot::Center ? -height * .5f : 0.f;
    return {Vector3(-half, bottom, -half), Vector3(half, bottom + height, half)};
}

Cube ObjectDesc::Bounds(Cube mesh) const
{
    // 寸法を変更しても箱の中心は移動させない。
    const auto center = (mesh.min + mesh.max) * .5f;
    mesh.min = mesh.min - center;
    mesh.max = mesh.max - center;
    return BoundingVolumeComponent::AdjustedBounds(mesh, center + offset + boxOffset, boxScale);
}

} // namespace toy::kit
