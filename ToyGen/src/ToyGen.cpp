#include "ToyGen/ToyGen.h"

#include "Asset/AssetManager.h"
#include "Asset/Geometry/Mesh.h"
#include "Asset/Geometry/PrimitiveMesh.h"
#include "Asset/Geometry/VertexArray.h"
#include "Asset/Material/Material.h"
#include "Engine/Core/Actor.h"
#include "Engine/Core/Application.h"
#include "Graphics/Mesh/MeshComponent.h"
#include "Graphics/Mesh/UnlitMeshComponent.h"
#include "Physics/SphereQueries.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>

namespace toygen {
namespace {

constexpr unsigned Segments = 64;
constexpr unsigned Hemisphere = 16;

} // namespace

void Clock::Advance(double seconds)
{
    if (!mPaused && seconds > 0.0 && std::isfinite(seconds))
    {
        const double next = mTime + seconds * mRate;
        if (std::isfinite(next))
        {
            mTime = next;
        }
    }
}

void Clock::SetRate(double rate)
{
    if (rate > 0.0 && std::isfinite(rate))
    {
        mRate = rate;
    }
}

Substeps PlanSubsteps(float seconds, float maxStepSeconds, unsigned maxSteps)
{
    if (!std::isfinite(seconds) || seconds <= 0 || !std::isfinite(maxStepSeconds) ||
        maxStepSeconds <= 0 || maxSteps == 0)
    {
        return {};
    }

    const double stepLimit = maxStepSeconds;
    const double simulated = std::min<double>(seconds, stepLimit * maxSteps);
    const auto count = static_cast<unsigned>(
        std::min<double>(maxSteps, std::ceil(simulated / stepLimit)));
    return {count, static_cast<float>(simulated / count)};
}

unsigned FixedStepper::Advance(double seconds)
{
    if (!std::isfinite(seconds) || seconds <= 0.0 || !std::isfinite(mStepSeconds) ||
        mStepSeconds <= 0.0 || mMaxSteps == 0)
    {
        return 0;
    }

    double wholeSteps;
    mFraction = std::modf(mFraction + seconds / mStepSeconds, &wholeSteps);
    // Frame-time division can land a few ULPs below an exact step boundary.
    constexpr double BoundaryTolerance = 8.0 * std::numeric_limits<double>::epsilon();
    if (mFraction >= 1.0 - BoundaryTolerance)
    {
        ++wholeSteps;
        mFraction = 0.0;
    }
    return static_cast<unsigned>(std::min<double>(wholeSteps, mMaxSteps));
}

bool PlatformTop::ContainsXZ(const Vector3& point) const
{
    return std::abs(point.x - center.x) <= halfWidth &&
           std::abs(point.z - center.z) <= halfDepth;
}

std::optional<Landing> FindLanding(const Vector3& from, const Vector3& to,
                                   std::span<const PlatformTop> platforms)
{
    if (!(from.y > to.y) || !std::isfinite(from.x) || !std::isfinite(from.y) ||
        !std::isfinite(from.z) || !std::isfinite(to.x) || !std::isfinite(to.y) ||
        !std::isfinite(to.z))
    {
        return std::nullopt;
    }

    std::optional<Landing> first;
    for (std::size_t i = 0; i < platforms.size(); ++i)
    {
        const auto& platform = platforms[i];
        const float height = platform.center.y;
        if (!(to.y <= height && height <= from.y) || (first && height <= first->position.y))
        {
            continue;
        }
        const double startHeight = from.y;
        const float fraction = static_cast<float>((startHeight - height) / (startHeight - to.y));
        const Vector3 hit{std::lerp(from.x, to.x, fraction), height,
                          std::lerp(from.z, to.z, fraction)};
        if (platform.ContainsXZ(hit))
        {
            first = Landing{i, hit};
        }
    }
    return first;
}

bool SpheresOverlap(const Vector3& a, float radiusA, const Vector3& b, float radiusB)
{
    return toy::physics::SpheresOverlap(a, radiusA, b, radiusB);
}

std::optional<double> SweepSpheres(const Vector3& aStart, const Vector3& aEnd, float radiusA,
                                   const Vector3& bStart, const Vector3& bEnd, float radiusB)
{
    return toy::physics::SweepSpheres(aStart, aEnd, radiusA, bStart, bEnd, radiusB);
}

toy::Actor& App::AddSphere(const Vector3& position, float radius, const Appearance& appearance)
{
    auto& actor = AddObject(position, radius);
    auto& cache = GetAssetManager()->GetPrimitiveCache();
    const toy::geometry::PrimitiveSpec unitSphere{toy::geometry::Shape::Sphere, 1, 0, 0, Segments, Hemisphere};
    AttachVisual(actor, cache.Get(unitSphere, false), appearance);
    return actor;
}

std::shared_ptr<toy::VertexArray> MakeSphere()
{
    return toy::geometry::UploadPrimitive(toy::geometry::MakeSphere(1, Segments, Hemisphere));
}

std::shared_ptr<toy::VertexArray> MakeRing(float innerRadius, float outerRadius)
{
    return toy::geometry::UploadPrimitive(
        toy::geometry::MakeRing(innerRadius, outerRadius, Segments, toy::geometry::RingUV::Polar));
}

std::shared_ptr<toy::VertexArray> MakeFlatMesh(std::span<const Vector3> triangles)
{
    return toy::geometry::UploadPrimitive(toy::geometry::MakeFlatMesh(triangles));
}

std::shared_ptr<toy::VertexArray> MakeBox(const Vector3& size)
{
    return toy::geometry::UploadPrimitive(toy::geometry::MakeBoxMesh(size));
}

void ObjectVisual::SetPosition(const Vector3& position) const
{
    if (mVisual)
    {
        mVisual->GetOwner()->SetPosition(position);
    }
}

void ObjectVisual::SetRotation(const Quaternion& rotation) const
{
    if (mVisual)
    {
        mVisual->GetOwner()->SetRotation(rotation);
    }
}

void ObjectVisual::SetVisible(bool visible) const
{
    if (mVisual)
    {
        mVisual->SetVisible(visible);
    }
}

void ObjectVisual::SetScale(float scale) const
{
    if (mVisual && std::isfinite(scale))
    {
        mVisual->GetOwner()->SetScale(scale);
    }
}

void ObjectVisual::SetColor(const Vector3& color) const
{
    if (mSource != VisualSource::Procedural)
    {
        return;
    }
    mColor = color;
    if (mMaterial)
    {
        mMaterial->SetDiffuseColor(color);
    }
    else if (mUnlit)
    {
        mUnlit->SetStyle({.color = mColor, .opacity = mStyle.opacity,
                          .depthWrite = mStyle.depthWrite, .cullBackFaces = mStyle.cullBackFaces});
    }
}

void ObjectVisual::SetOpacity(float opacity) const
{
    if (mSource != VisualSource::Procedural || !mUnlit || !std::isfinite(opacity))
    {
        return;
    }
    mStyle.opacity = std::clamp(opacity, 0.0f, 1.0f);
    mUnlit->SetStyle({.color = mColor, .opacity = mStyle.opacity,
                      .depthWrite = mStyle.depthWrite, .cullBackFaces = mStyle.cullBackFaces});
}

ObjectVisual AttachObjectVisual(toy::Actor& actor, std::shared_ptr<toy::VertexArray> geometry,
                                const Appearance& appearance)
{
    auto* assets = actor.GetApp()->GetAssetManager();
    if (!appearance.modelPath.empty())
    {
        const auto [meshMount, meshRelative] = assets->SplitPath(appearance.modelPath);
        auto model = assets->GetMesh(meshMount, meshRelative);
        if (model && !model->GetVertexArray().empty())
        {
            auto* visual = actor.CreateComponent<toy::MeshComponent>();
            visual->SetMesh(std::move(model));
            return ObjectVisual(*visual, VisualSource::Model);
        }
        std::cerr << "[ToyGen] Cannot load model '" << appearance.modelPath
                  << "'; using procedural geometry.\n";
    }
    if (!geometry)
    {
        return {};
    }

    std::shared_ptr<toy::Texture> texture;
    if (!appearance.texturePath.empty())
    {
        const auto [textureMount, textureRelative] = assets->SplitPath(appearance.texturePath);
        texture = assets->GetTexture(textureMount, textureRelative);
        if (!texture)
        {
            std::cerr << "[ToyGen] Cannot load texture '" << appearance.texturePath
                      << "'; using procedural color.\n";
        }
    }
    const auto source = texture ? VisualSource::Texture : VisualSource::Procedural;
    const auto color = texture ? Vector3{1.0f, 1.0f, 1.0f} : appearance.color;
    if (appearance.lit)
    {
        auto material = std::make_shared<toy::Material>();
        material->SetDiffuseColor(color);
        material->SetDiffuseMap(std::move(texture));
        material->SetSpecPower(24.0f);
        auto shared = material;
        auto* visual = actor.CreateComponent<toy::MeshComponent>();
        if (!visual->SetGeometry(std::move(geometry), std::move(material)))
        {
            actor.RemoveComponent(visual);
            return {};
        }
        visual->SetEnableShadow(false);
        ObjectVisual handle(*visual, source);
        handle.mMaterial = std::move(shared);
        handle.mColor = color;
        return handle;
    }

    auto* visual = actor.CreateComponent<toy::UnlitMeshComponent>();
    visual->SetVertexArray(std::move(geometry));
    visual->SetTexture(std::move(texture));
    visual->SetStyle({.color = color, .opacity = appearance.unlitStyle.opacity,
                      .depthWrite = appearance.unlitStyle.depthWrite,
                      .cullBackFaces = appearance.unlitStyle.cullBackFaces});
    ObjectVisual handle(*visual, source);
    handle.mUnlit = visual;
    handle.mStyle = appearance.unlitStyle;
    handle.mColor = color;
    return handle;
}

VisualSource AttachVisual(toy::Actor& actor, std::shared_ptr<toy::VertexArray> geometry,
                          const Appearance& appearance)
{
    return AttachObjectVisual(actor, std::move(geometry), appearance).Source();
}

} // namespace toygen
