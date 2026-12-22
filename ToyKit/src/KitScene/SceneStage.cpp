#include "Camera/CameraFloorComponent.h"
#include "KitStudio/TerrainAsset.h"
#include "Utils/Log.h"
#include "KitScene/SceneStage.h"
#include "SceneLayoutValidation.h"
#include "KitScene/IScene.h"
#include "Environment/OceanHeightMap.h"
#include "Asset/AssetManager.h"
#include "Asset/Geometry/Mesh.h"
#include "Asset/Geometry/VertexArray.h"
#include "Graphics/Mesh/MeshComponent.h"
#include "Graphics/Sprite/SpriteComponent.h"
#include "Asset/Material/Texture.h"
#include "Render/IRenderer.h"
#include "Environment/OceanComponent.h"
#include "Environment/GroundPlaneComponent.h"
#include "Physics/PhysWorld.h"
#include <algorithm>

namespace toy::kit {

void SceneStage::ApplyLayout(const SceneLayoutDesc& layout)
{
    ApplyNameBoardDistance(layout.nameBoard);
    if (const auto* document = mScene.GetLayoutDocument(); !document || !document->isNew)
    {
        ApplyBackground(layout.background2D);
    }
    if (!layout.grounds.empty())
    {
        mTerrainArea = PlaceGrounds(layout.grounds, true);
        mPlayArea = mTerrainArea;
    }
    for (const auto& p : layout.primitives)
    {
        if (auto* actor = PlacePrimitive(p)) mScene.BindPreview(p.position, actor);
    }
    if (layout.playArea)
    {
        mPlayArea = layout.playArea;
    }
}

Actor* SceneStage::PlacePrimitive(const PrimitiveDesc& desc)
{
    if (!mScene.GetApp() || !mScene.GetApp()->GetRenderer()) return nullptr;
    try
    {
        detail::ValidatePrimitive(desc);
    }
    catch (const std::invalid_argument& error)
    {
        LogWarn("[Scene] Primitive: %s", error.what());
        return nullptr;
    }

    auto* actor = mScene.CreateActor<Actor>();
    actor->SetPosition(desc.position);
    actor->SetRotation(Quaternion::Normalize(desc.rotation));
    actor->SetScale(desc.scale);
    auto* visual = actor->CreateComponent<PrimitiveComponent>();
    visual->SetDrawMode(desc.mode);
    visual->SetColor(desc.color);
    visual->SetEnableShadow(desc.shadow);
    const bool ok = std::visit([&](const auto& shape) {
        using T = std::decay_t<decltype(shape)>;
        if constexpr (std::is_same_v<T, primitive::Box>) return visual->SetBox(shape.size);
        if constexpr (std::is_same_v<T, primitive::Sphere>) return visual->SetSphere(shape.radius);
        if constexpr (std::is_same_v<T, primitive::Plane>) return visual->SetPlane(shape.width, shape.depth);
        if constexpr (std::is_same_v<T, primitive::Cylinder>) return visual->SetCylinder(shape.radius, shape.height);
        if constexpr (std::is_same_v<T, primitive::Cone>) return visual->SetCone(shape.radius, shape.height);
        if constexpr (std::is_same_v<T, primitive::Capsule>) return visual->SetCapsule(shape.radius, shape.height);
        if constexpr (std::is_same_v<T, primitive::Ring>) return visual->SetRing(shape.innerRadius, shape.outerRadius);
        if constexpr (std::is_same_v<T, primitive::Grid>)
            return visual->SetGrid(shape.width, shape.depth, shape.xDivisions, shape.zDivisions);
    }, desc.shape);
    if (!ok)
    {
        actor->DestroyActor();
        return nullptr;
    }
    return actor;
}

void SceneStage::Release()
{
    auto* app = mScene.GetApp();
    if (app && app->GetNameBoardDistance() == &mNameBoard)
    {
        app->SetNameBoardDistance(nullptr);
    }
    if (app && mHasGround)
    {
        app->GetPhysWorld()->Terrain().SetPolygons({});
    }
    mHasGround = false;
    mStageBackground = nullptr;
    mTerrainArea.reset();
    mPlayArea.reset();
    mFollowPlayer = false;
    mPlayAreaBoundary.clear();
}

void SceneStage::ApplyNameBoardDistance(NameBoardDistance distance)
{
    mNameBoard = distance;
    mScene.GetApp()->SetNameBoardDistance(&mNameBoard);
}

// 仮想解像度の変更やポーズ中のプレビューにも描画時に追従する。
class StageBackgroundSprite final : public SpriteComponent
{
public:
    explicit StageBackgroundSprite(Actor* owner)
        : SpriteComponent(owner, 0, VisualLayer::Background2D) { SetIsTopLeft(false); }

    BackgroundFit fit = BackgroundFit::Cover;

    void GatherRenderItems(RenderQueue& queue) override
    {
        const auto texture = GetTexture();
        if (!texture || !IsVisible())
        {
            return;
        }
        const auto ui = GetOwner()->GetApp()->GetRenderer()->GetUIScaleInfo();
        if (ui.scale <= 0 || texture->GetWidth() <= 0 || texture->GetHeight() <= 0)
        {
            return;
        }
        const float x = ui.screenW / (ui.scale * texture->GetWidth());
        const float y = ui.screenH / (ui.scale * texture->GetHeight());
        const float uniform = fit == BackgroundFit::Cover ? std::max(x, y) : std::min(x, y);
        if (fit == BackgroundFit::Stretch)
        {
            SetScale(x, y);
        }
        else
        {
            SetScale(uniform, uniform);
        }
        SetOffset(Vector3((ui.screenW * .5f - ui.offsetX) / ui.scale,
                          (ui.screenH * .5f - ui.offsetY) / ui.scale, 0));
        SpriteComponent::GatherRenderItems(queue);
    }
};

bool SceneStage::ApplyBackground(const Background2DDesc& background)
{
    if (!background.enabled)
    {
        if (mStageBackground)
        {
            mStageBackground->SetVisible(false);
        }
        return true;
    }
    const auto [textureMount, textureRelative] = mScene.GetApp()->GetAssetManager()->SplitPath(background.texture);
    auto texture = background.texture.empty() ? nullptr : mScene.GetApp()->GetAssetManager()->GetTexture(textureMount, textureRelative);
    if (!texture)
    {
        if (mStageBackground)
        {
            mStageBackground->SetVisible(false);
        }
        return false;
    }
    if (!mStageBackground)
    {
        mStageBackground = mScene.CreateActor<Actor>()->CreateComponent<StageBackgroundSprite>();
    }
    mStageBackground->fit = background.fit;
    mStageBackground->SetTexture(texture);
    mStageBackground->SetVisible(true);
    return true;
}

bool SceneStage::SnapToTerrain(Vector3& position, float offset) const
{
    GroundHit hit;
    if (!mScene.GetApp()->GetPhysWorld()->Terrain().HighestAt(position, hit))
    {
        return false;
    }
    position.y = hit.y + offset;
    return true;
}

Vector3 SceneStage::TerrainPoint(float x, float z, float offset) const
{
    Vector3 point(x, offset, z);
    SnapToTerrain(point, offset);
    return point;
}

OceanComponent* SceneStage::FindOcean(const GroundDesc& ground) const
{
    if (!ground.ocean)
    {
        return nullptr;
    }
    const auto* target = mScene.FindPreviewTarget(ground.position);
    auto* actor = target ? target->actor.Resolve() : nullptr;
    return actor ? actor->GetComponent<OceanComponent>() : nullptr;
}

std::optional<PlayArea> SceneStage::PlaceGround(const GroundDesc& desc)
{
    return PlaceGrounds({&desc, 1}, false);
}

// 各地面の描画物と衝突面を組み立て、自動計算に参加する地面の範囲から移動可能領域を返す。
std::optional<PlayArea> SceneStage::PlaceGrounds(std::span<const GroundDesc> grounds, bool bindPreview)
{
    std::optional<PlayArea> bounds;
    std::vector<Polygon> polygons;
    const bool hasOcean = std::ranges::any_of(grounds, &GroundDesc::ocean);
    std::vector<OceanComponent*> oceans;
    std::vector<Polygon> seabed;
    auto collect = [&](const GroundDesc& desc, const std::vector<Polygon>& part) {
        if (desc.ResolveCollision())
        {
            polygons.insert(polygons.end(), part.begin(), part.end());
        }
        if (!desc.ResolveAutoPlayArea())
        {
            return;
        }
        for (const auto& polygon : part)
        {
            for (const auto& point : {polygon.a, polygon.b, polygon.c})
            {
                const Vector3 p{point.x, 0, point.z};
                if (!bounds)
                {
                    bounds = PlayArea{p, p};
                }
                bounds->min.x = std::min(bounds->min.x, p.x);
                bounds->min.z = std::min(bounds->min.z, p.z);
                bounds->max.x = std::max(bounds->max.x, p.x);
                bounds->max.z = std::max(bounds->max.z, p.z);
            }
        }
    };

    for (const auto& desc : grounds)
    {
        if (desc.planeSize)
        {
            auto* actor = mScene.CreateActor<toy::Actor>();
            actor->SetPosition(desc.position);
            GroundPlaneComponent* plane;
            if (desc.ocean)
            {
                auto* ocean = actor->CreateComponent<OceanComponent>();
                const auto& sea = desc.oceanSettings;
                oceans.push_back(ocean);
                ocean->SetShoreSettings(sea.shore);
                ocean->SetShallowColor(sea.shallowColor);
                ocean->SetWaveScale(sea.waveScale);
                ocean->SetWaveStrength(sea.waveStrength);
                ocean->SetWaveSpeed(sea.waveSpeed);
                ocean->SetWindDirection(sea.WindDirection());
                ocean->SetReflectionStrength(sea.reflectionStrength);
                ocean->SetSunGlitterStrength(sea.sunGlitterStrength);
                if (bindPreview)
                {
                    mScene.BindPreview(desc.position, actor);
                }
                plane = ocean;
            }
            else
            {
                plane = actor->CreateComponent<GroundPlaneComponent>();
            }
            plane->SetFollowCamera(false);
            if (desc.ResolveCameraFloor())
            {
                actor->CreateComponent<CameraFloorComponent>(*desc.planeSize);
            }
            plane->SetSize(*desc.planeSize);
            plane->SetColor(desc.ResolvePlaneColor());
            if (desc.ResolveCollision() || desc.ResolveAutoPlayArea())
            {
                collect(desc, plane->GetGroundPolygons());
            }
            continue;
        }

        auto& assets = *mScene.GetApp()->GetAssetManager();
        std::shared_ptr<Mesh> mesh;
        std::shared_ptr<VertexArray> geometry;
        std::shared_ptr<Material> material;
        if (!desc.terrain.empty())
        {
            try
            {
                const auto asset = TerrainAsset::Load(assets.ResolveLogicalPath(desc.terrain));
                geometry = asset.Geometry();
                if (mScene.GetApp()->GetRenderer())
                {
                    // Keep collision and use the terrain tint if the texture is missing.
                    try
                    {
                        material = asset.Surface(assets);
                    }
                    catch (const std::runtime_error& ex)
                    {
                        LogError("Terrain %s: %s",desc.terrain.c_str(),ex.what());
                        material = std::make_shared<Material>();
                        material->SetDiffuseColor(Vector3(asset.color[0],asset.color[1],asset.color[2]));
                    }
                }
            }
            catch (const std::exception& ex)
            {
                LogError("Terrain %s: %s",desc.terrain.c_str(),ex.what());
                continue;
            }
        }
        else
        {
            const auto [mount,relative] = assets.SplitPath(desc.model);
            mesh = assets.GetMesh(mount,relative);
            if (!mesh)
            {
                continue;
            }
        }
        auto* actor = mScene.CreateActor<toy::Actor>();
        actor->SetPosition(desc.position);
        actor->SetRotation(desc.rotation);
        actor->SetScale(desc.scale);

        if (mScene.GetApp()->GetRenderer())
        {
            auto* component = actor->CreateComponent<toy::MeshComponent>();
            if (geometry)
            {
                component->SetGeometry(geometry,material);
            }
            else
            {
                component->SetMesh(mesh);
            }
            component->SetAxisScale(desc.axisScale);
            component->SetToonRender(false);
            component->SetEnableShadow(false);
        }

        // 海があるときは衝突や移動範囲に使わない地形も海底の計算に必要になる。
        if (!desc.ResolveCollision() && !desc.ResolveAutoPlayArea() && !hasOcean)
        {
            continue;
        }
        const auto world = Matrix4::CreateScale(desc.axisScale) * actor->GetWorldTransform();
        auto append = [&](const auto& vertices) {
            const auto part = vertices->GetWorldPolygons(world);
            if (hasOcean)
            {
                seabed.insert(seabed.end(), part.begin(), part.end());
            }
            collect(desc, part);
        };
        if (geometry)
        {
            append(geometry);
        }
        else
        {
            for (const auto& vertices : mesh->GetVertexArray())
            {
                append(vertices);
            }
        }
    }
    if (!oceans.empty() && !seabed.empty())
    {
        auto map = OceanHeightMap::Create(seabed);
        for (auto* ocean : oceans)
        {
            ocean->SetHeightMap(map);
        }
    }
    // 物理ワールドの地形は一括登録。後のメッシュで先の地形を消さない。
    if (mHasGround || !polygons.empty())
    {
        mScene.GetApp()->GetPhysWorld()->Terrain().SetPolygons(polygons);
    }
    mHasGround = !polygons.empty();
    // Auto 対象をまとめた後、足元の判定点が端から外れないようにする。
    // 小さな地形でも移動範囲が残るよう、各辺の余白はその軸の長さの 10% まで。
    if (bounds && bounds->Valid())
    {
        const auto size = bounds->max - bounds->min;
        const Vector3 margin(std::min(1.f, size.x * .1f), 0.f, std::min(1.f, size.z * .1f));
        const PlayArea inset{bounds->min + margin, bounds->max - margin};
        if (inset.Valid())
        {
            return inset;
        }
    }
    return bounds;
}

} // namespace toy::kit
