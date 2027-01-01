#include "KitWorld/Light/LocalLightRuntime.h"
#include "KitWorld/Particle/ParticleRuntime.h"
#include "Graphics/Mesh/PrimitiveComponent.h"
#include "Graphics/Billboard/BillboardComponent.h"
#include "KitWorld/Object/ObjectRuntime.h"
#include "Asset/AssetManager.h"
#include "Asset/Geometry/Mesh.h"
#include "Audio/SoundComponent.h"
#include "Engine/Core/Actor.h"
#include "Engine/Core/Application.h"
#include "Graphics/Mesh/MeshComponent.h"
#include "Physics/ColliderComponent.h"
#include "Physics/BoundingVolumeComponent.h"
#include "Physics/ColliderFlags.h"
#include "Physics/GravityComponent.h"
#include "Physics/PhysWorld.h"
#include "Render/IRenderer.h"
#include "Render/LightingManager.h"
#include "Graphics/Sprite/GroundConformSpriteComponent.h"
#include <algorithm>
#include <cfloat>
#include <cmath>

namespace toy::kit {
namespace {
// 板の向きとは独立した接地影。配置倍率の編集も描画時に反映する。
class ObjectShadow final : public GroundConformSpriteComponent
{
public:
    explicit ObjectShadow(Actor* owner) : GroundConformSpriteComponent(owner)
    {
        SetGridDiv(6);
        SetGroundLift(.025f);
    }

    void Configure(const ObjectDesc& data, const Cube& bounds, bool preview)
    {
        mPreview = preview;
        mBottom = (bounds.min + bounds.max) * .5f;
        mBottom.y = bounds.min.y;
        mBottom += data.offset;
        const auto size = bounds.max - bounds.min;
        mDiameter = std::max(size.x, size.z) * data.shadowScale;
        mDirectional = data.shadowMode == SimpleShadowMode::Directional;
        mMaxStretch = data.maxStretch;
        mOpacity = data.shadowAlpha;
    }

private:
    bool GetCullingBounds(Cube& bounds) const override
    {
        // 地面の高さがまだ不明な場合や、配置変更後は一度グリッドを生成する。
        if (!mGridVAO)
        {
            return false;
        }
        auto* actor = GetOwner();
        const auto bottom = Vector3::Transform(mBottom, actor->GetWorldTransform());
        if ((bottom - mLastBottom).LengthSq() > .000001f)
        {
            return false;
        }
        const float width = mDiameter * std::abs(actor->GetScale());
        const float radius = width * .75f * (mDirectional ? mMaxStretch : 1.f);
        const Vector3 center(bottom.x, GridBaseY() + GetGroundLift(), bottom.z);
        const Vector3 extent(radius, radius, radius);
        bounds = {center - extent, center + extent};
        return true;
    }

    void UpdateProjection()
    {
        mYaw = 0.f;
        mForwardStretch = 1.f;
        SetAlpha(mOpacity);
        if (!mDirectional)
        {
            return;
        }

        const auto lights = GetOwner()->GetApp()->GetRenderer()->GetLightingManager();
        if (!lights)
        {
            return;
        }
        const auto& light = lights->GetDirectionalLight();
        const auto ray = light.Target - light.Position;
        const float sun = std::clamp(lights->GetSunIntensity(), 0.f, 1.f);
        // 夜間は月の方向に伸ばさず、薄い接地影だけ残す。
        if (ray.y >= 0.f || sun == 0.f)
        {
            SetAlpha(mOpacity * .3f);
            return;
        }

        const float horizontal = std::hypot(ray.x, ray.z);
        const float elevation = -ray.y / ray.Length();
        // 日の出・日没で突然伸び縮みしないよう、地平線付近で接地影に戻す。
        const float daylight = sun * std::min(1.f, elevation / .08f);
        const auto& color = light.DiffuseColor;
        const float brightness = std::clamp(std::max({color.x, color.y, color.z}), 0.f, 1.f);
        SetAlpha(mOpacity * (.3f + .7f * daylight * brightness * (.5f + .5f * elevation)));
        // 高度の余接で光線の進行方向に伸ばす。水平付近でも最大倍率を超えない。
        mForwardStretch += daylight * std::min(mMaxStretch - 1.f, horizontal / -ray.y);
        if (mForwardStretch > 1.f)
        {
            mYaw = std::atan2(ray.x, ray.z);
        }
    }

    void PreDraw() override
    {
        const auto& world = GetOwner()->GetWorldTransform();
        const auto bottom = Vector3::Transform(mBottom, world);
        if (std::abs(bottom.y - mLastBottom.y) > .001f)
        {
            mGridVAO.reset();
        }
        mLastBottom = bottom;
        SetOffsetPosition(bottom - GetOwner()->GetPosition());
        const float width = mDiameter * GetOwner()->GetScale();
        SetSize(width, width);
        UpdateProjection();
        SetGridDiv(mForwardStretch > 1.f ? 10 : 6);
        SetMaxDeltaFromCenter(width * .75f * mForwardStretch);
        GroundConformSpriteComponent::PreDraw();
    }

    bool SampleGroundAtXZ(const Vector3& point, GroundHit& hit) const override
    {
        if (mPreview)
        {
            // Designer には地形がないので、表示物の底面を仮の床にする。
            hit = {};
            hit.hit = true;
            hit.y = mLastBottom.y;
            return true;
        }
        auto* actor = GetOwner();
        auto* physics = actor->GetApp()->GetPhysWorld();
        const auto delta = point - actor->GetPosition() - mOffsetPosition;
        // 中心では足元の面を優先し、周囲では斜面を上る分だけ探索開始点を上げる。
        const float radius = std::hypot(delta.x, delta.z);
        float y = mLastBottom.y;
        if (auto* gravity = actor->GetComponent<GravityComponent>(); gravity && gravity->HasGroundPose())
        {
            y = gravity->GetGroundPose().y;
        }
        return physics && physics->Ground().SweepDown(y + radius + .2f, -FLT_MAX,
            point.x, point.z, {.anyOf = C_GROUND}, hit, actor->GetComponent<ColliderComponent>());
    }

    bool mDirectional{};
    float mOpacity{};
    float mMaxStretch{1.f};
    bool mPreview{};
    Vector3 mBottom{};
    float mDiameter{};
    Vector3 mLastBottom{};
};

// Designer とシーンの両方で、Actor の時間に合わせて輪郭色を更新する。
class OutlineCycle final : public Component
{
public:
    OutlineCycle(Actor* owner, MeshComponent* mesh) : Component(owner), mMesh(mesh) {}

    void Configure(const ObjectOutline& style, MeshComponent& mesh)
    {
        mMesh = &mesh;
        mStyle = style;
        mesh.SetContourColor(style.start);
        OnUpdate(0);
    }

    void OnUpdate(float dt) override
    {
        if (mStyle.cycleSec <= 0)
        {
            return;
        }
        mElapsed += dt;
        if (mElapsed > mStyle.cycleSec)
        {
            mElapsed = 0;
        }
        const float t = mStyle.cycleSec > 0 ? mElapsed / mStyle.cycleSec : 0;
        mMesh->SetContourColor(mStyle.start * (1 - t) + mStyle.end * t);
    }

private:
    MeshComponent* mMesh;
    ObjectOutline mStyle;
    float mElapsed{};
};
}

bool ApplyPrimitive(PrimitiveComponent& visual, const PrimitiveDesc& desc)
{
    visual.SetDrawMode(desc.mode);
    visual.SetColor(desc.color);
    return std::visit([&](const auto& shape) {
        using T = std::decay_t<decltype(shape)>;
        if constexpr (std::is_same_v<T, primitive::Box>)
        {
            return visual.SetBox(shape.size);
        }
        if constexpr (std::is_same_v<T, primitive::Sphere>)
        {
            return visual.SetSphere(shape.radius);
        }
        if constexpr (std::is_same_v<T, primitive::Plane>)
        {
            return visual.SetPlane(shape.width, shape.depth);
        }
        if constexpr (std::is_same_v<T, primitive::Cylinder>)
        {
            return visual.SetCylinder(shape.radius, shape.height);
        }
        if constexpr (std::is_same_v<T, primitive::Cone>)
        {
            return visual.SetCone(shape.radius, shape.height);
        }
        if constexpr (std::is_same_v<T, primitive::Capsule>)
        {
            return visual.SetCapsule(shape.radius, shape.height);
        }
        if constexpr (std::is_same_v<T, primitive::Ring>)
        {
            return visual.SetRing(shape.innerRadius, shape.outerRadius);
        }
        if constexpr (std::is_same_v<T, primitive::Grid>)
        {
            return visual.SetGrid(shape.width, shape.depth, shape.xDivisions, shape.zDivisions);
        }
    }, desc.shape);
}

void ApplyObjectShadow(Actor& actor, const ObjectDesc& data, const Cube& bounds, bool preview)
{
    auto* shadow = actor.GetComponent<ObjectShadow>();
    if (!data.simpleShadow)
    {
        if (shadow)
        {
            shadow->SetVisible(false);
        }
        return;
    }
    if (!shadow)
    {
        auto texture = actor.GetApp()->GetAssetManager()->GetSoftShadowTexture();
        if (!texture)
        {
            return;
        }
        shadow = actor.CreateComponent<ObjectShadow>();
        shadow->SetTexture(texture);
    }
    shadow->Configure(data, bounds, preview);
    shadow->SetVisible(true);
}

void ApplyObjectBillboard(BillboardComponent& board, const ObjectDesc& data)
{
    board.SetFacing(data.facing);
    board.SetPivot(data.pivot);
    board.SetLocalOffset(data.offset);
    board.SetShading(data.shading);
    board.SetEnableFog(data.fog);
    board.SetAlphaMask(data.alphaMask);
}

void ApplyObjectMesh(MeshComponent& mesh, const ObjectDesc& data)
{
    mesh.SetLocalPositon(data.offset);
    // Designer が一時保持している個別設定は連動中のプレビューに反映しない。
    const auto outline = data.useSceneRendering ? ObjectOutline{} : data.outline;
    mesh.SetToonRender(!data.useSceneRendering && data.toon);
    mesh.SetEnableShadow(data.shadow);
    mesh.SetContourFactor(outline.factor);
    auto* owner = mesh.GetOwner();
    // プレビューで設定を繰り返し適用しても、輪郭色の更新用コンポーネントは共有する。
    auto* cycle = owner->GetComponent<OutlineCycle>();
    if (!cycle && outline.factor > 1 && outline.cycleSec > 0)
    {
        cycle = owner->CreateComponent<OutlineCycle>(&mesh);
    }
    if (cycle)
    {
        cycle->Configure(outline, mesh);
    }
    else
    {
        mesh.SetContourColor(outline.start);
    }
}

bool PlaceObject(Actor& actor, const ObjectAsset& asset, const PlacementDesc& item)
{
    const auto& data = asset.desc;
    auto* assets = actor.GetApp()->GetAssetManager();
    Cube bounds;
    const bool needsCollider = data.wall || data.ground || data.ceiling || data.gravity;
    if (data.IsBillboard())
    {
        const auto [textureMount, textureRelative] = assets->SplitPath(data.texture);
        auto texture = assets->GetTexture(textureMount, textureRelative);
        if (!texture)
        {
            return false;
        }
        auto* board = actor.CreateComponent<BillboardComponent>();
        board->SetTexture(texture);
        ApplyObjectBillboard(*board, data);
        bounds = data.BillboardBounds(texture->GetWidth(), texture->GetHeight());
    }
    else if (data.primitive)
    {
        auto* visual = actor.CreateComponent<PrimitiveComponent>();
        if (!ApplyPrimitive(*visual, *data.primitive))
        {
            return false;
        }
        ApplyObjectMesh(*visual, data);
        bounds = data.PrimitiveBounds();
    }
    else
    {
        const auto [meshMount, meshRelative] = assets->SplitPath(data.model);
        auto asset = assets->GetMesh(meshMount, meshRelative);
        if (!asset)
        {
            return false;
        }
        auto* mesh = actor.CreateComponent<MeshComponent>();
        mesh->SetMesh(asset);
        ApplyObjectMesh(*mesh, data);
        if (data.simpleShadow || needsCollider)
        {
            bounds = BoundingVolumeComponent::MeshBounds(asset->GetVertexArray());
        }
    }
    actor.SetActorID(item.type);
    actor.SetPosition(item.position);
    // スケールは配置側の指定を優先し、回転はモデルの初期姿勢に配置時の回転を合成する。
    actor.SetScale(item.scale.value_or(data.scale));
    actor.SetRotation(Quaternion::Concatenate(Quaternion::FromEulerDegrees(data.rotation), item.rotation));
    if (needsCollider)
    {
        auto* collider = actor.CreateComponent<ColliderComponent>();
        const auto box = data.Bounds(bounds);
        collider->GetBoundingVolume()->ComputeBoundingVolume(box.min, box.max);
        collider->SetFlags((data.wall ? C_WALL : 0) | (data.ground ? C_GROUND : 0) |
                           (data.ceiling ? C_CEILING : 0) | (data.gravity ? C_FOOT : 0));
        collider->SetEnabled(true);
        if (data.gravity)
        {
            actor.CreateComponent<GravityComponent>();
        }
    }
    if (data.simpleShadow)
    {
        ApplyObjectShadow(actor, data, bounds, false);
    }
    if (!data.sound.empty())
    {
        auto* audio = actor.CreateComponent<SoundComponent>();
        const auto [mount, path] = assets->SplitPath(data.sound);
        audio->SetSound(mount, path);
        audio->Enable3DSound(true);
        audio->SetLoop(data.loop);
        audio->SetVolume(data.volume);
        if (item.playSoundOnSpawn)
        {
            audio->Play();
        }
    }
    for (const auto& light : data.lights)
    {
        ApplyLocalLight(actor, light);
    }
    for (const auto& ref : data.particles)
    {
        AttachParticle(actor, asset.particles.at(ref.type), ref);
    }
    return true;
}
} // namespace toy::kit
