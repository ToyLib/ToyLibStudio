#include "Graphics/Mesh/MeshComponent.h"

#include "Asset/Geometry/Mesh.h"
#include "Asset/Geometry/VertexArray.h"
#include "Asset/Material/Material.h"
#include "Engine/Core/Actor.h"
#include "Engine/Core/Application.h"
#include "Render/IRenderer.h"
#include "Render/RenderItem.h"
#include "Render/RenderQueue.h"

namespace toy {

MeshComponent::MeshComponent(Actor* a, int drawOrder, VisualLayer layer, bool isSkeletal)
    : VisualComponent(a, drawOrder, layer)
    , mIsSkeletal(isSkeletal)
{
    mIsVisible    = true;
    mLayer        = layer;
    mEnableShadow = true;
}

MeshComponent::~MeshComponent()
{
}

void MeshComponent::SetMesh(std::shared_ptr<Mesh> mesh)
{
    mGeometry.reset();
    mGeometryMaterial.reset();
    mMesh = std::move(mesh);
}

bool MeshComponent::SetGeometry(std::shared_ptr<VertexArray> geometry, std::shared_ptr<Material> material)
{
    // 現在のメッシュを解除する前に、静的な三角形として描画できる入力かを確認する。
    if (mIsSkeletal || !geometry || !material || geometry->GetNumVerts() < 3 ||
        geometry->GetNumIndices() < 3 || geometry->GetNumIndices() % 3 != 0)
    {
        return false;
    }

    mMesh.reset();
    mGeometry = std::move(geometry);
    mGeometryMaterial = std::move(material);
    return true;
}

std::shared_ptr<VertexArray> MeshComponent::GetVertexArray(int id) const
{
    if (!mMesh)
    {
        return id == 0 ? mGeometry : nullptr;
    }
    auto& list = mMesh->GetVertexArray();
    if (id < 0 || id >= (int)list.size())
    {
        return nullptr;
    }
    return list[(size_t)id];
}

// メッシュとマテリアルから描画単位を組み立て、対象パスのキューへ登録する。
void MeshComponent::GatherRenderItems(RenderQueue& queue)
{
    if (!mIsVisible || (!mMesh && !mGeometry))
    {
        return;
    }

    auto* owner = GetOwner();
    if (!owner)
    {
        return;
    }

    auto* renderer = owner->GetApp()->GetRenderer();
    if (!renderer)
    {
        return;
    }

    // 描画に使うワールド行列
    const Matrix4 worldMatrix =
        Matrix4::CreateFromQuaternion(mLocalRot) *
        Matrix4::CreateTranslation(mLocalPos) *
        LocalScaleMatrix() *
        owner->GetRenderWorldTransform();

    // 共有：ビュー・プロジェクション
    const Matrix4 view     = renderer->GetViewMatrix();
    const Matrix4 proj     = renderer->GetProjectionMatrix();
    const Matrix4 viewProj = view * proj;

    const auto queueGeometry = [&](VertexArray& geometry, const std::shared_ptr<Material>& material)
    {
        //=====================================================
        // 通常描画
        //=====================================================
        {
            // Payload（toon / override）
            MeshPayload mp {};
            mp.toon = mIsToon;
            mp.overrideColor = false;
            mp.overrideColorValue = Vector3(0.0f, 0.0f, 0.0f);

            const uint32_t payloadIndex = queue.PushMeshPayload(mp);

            RenderItem it {};
            it.pass      = RenderPass::World;
            it.layer     = mLayer;
            it.drawOrder = mDrawOrder;

            it.type     = RenderItemType::Mesh;

            it.payloadIndex = payloadIndex;

            it.topology     = PrimitiveTopology::Triangles;
            it.geometry.ptr = &geometry;
            it.indexCount   = static_cast<int>(geometry.GetNumIndices());

            it.world    = worldMatrix;
            it.viewProj = viewProj;

            it.blend      = (mIsBlendAdd ? BlendMode::Additive : BlendMode::Opaque);
            it.depthTest  = true;
            it.depthWrite = true;
            it.cull       = CullMode::Back;
            it.frontFace  = FrontFace::CCW;

            it.material = renderer->ToHandle(material);
            it.texture.ptr = material->GetDiffuseMap().get();

            it.pipeline = renderer->GetMeshPipeline(it);
            queue.Push(it);
        }

        //=====================================================
        // アウトライン
        //=====================================================
        if (mContourFactor > 1.0f)
        {
            MeshPayload mp {};
            mp.toon = mIsToon;
            mp.overrideColor = true;
            mp.overrideColorValue = mContourColor;

            const uint32_t payloadIndex = queue.PushMeshPayload(mp);

            RenderItem o {};
            o.pass      = RenderPass::World;
            o.layer     = mLayer;
            o.drawOrder = mDrawOrder - 1; // 先に描きたい場合

            o.type     = RenderItemType::Mesh;

            o.payloadIndex = payloadIndex;

            o.topology     = PrimitiveTopology::Triangles;
            o.geometry.ptr = &geometry;
            o.indexCount   = static_cast<int>(geometry.GetNumIndices());

            const Matrix4 scaleOutline = Matrix4::CreateScale(mContourFactor);
            o.world = scaleOutline * worldMatrix;

            o.viewProj = viewProj;

            // outline は裏面描画（膨張した裏側を見せる）
            o.blend      = BlendMode::Opaque;
            o.depthTest  = true;
            o.depthWrite = false;

            o.cull       = CullMode::Back;
            o.frontFace  = FrontFace::CW;

            o.material = renderer->ToHandle(material);
            o.texture.ptr = material->GetDiffuseMap().get();

            o.pipeline = renderer->GetMeshPipeline(o);
            queue.Push(o);
        }
    };

    if (mGeometry)
    {
        queueGeometry(*mGeometry, mGeometryMaterial);
        return;
    }

    for (const auto& geometry : mMesh->GetVertexArray())
    {
        if (geometry)
        {
            queueGeometry(*geometry, mMesh->GetMaterial(geometry->GetMaterialIndex()));
        }
    }
}

void MeshComponent::GatherShadowItems(RenderQueue& queue)
{
    if (!mIsVisible || !mEnableShadow || (!mMesh && !mGeometry))
    {
        return;
    }

    auto* owner = GetOwner();
    if (!owner)
    {
        return;
    }

    auto* renderer = owner->GetApp()->GetRenderer();
    if (!renderer)
    {
        return;
    }

    const Matrix4 world =
        Matrix4::CreateFromQuaternion(mLocalRot) *
        Matrix4::CreateTranslation(mLocalPos) *
        LocalScaleMatrix() *
        owner->GetRenderWorldTransform();

    const auto queueShadow = [&](VertexArray& geometry)
    {
        RenderItem it {};
        it.pass      = RenderPass::Shadow;
        it.layer     = GetLayer();
        it.drawOrder = GetDrawOrder();

        it.type     = RenderItemType::Mesh;

        it.topology     = PrimitiveTopology::Triangles;
        it.geometry.ptr = &geometry;
        it.indexCount   = static_cast<int>(geometry.GetNumIndices());

        it.world = world;

        it.depthTest  = true;
        it.depthWrite = true;
        it.blend      = BlendMode::Opaque;
        it.cull       = CullMode::Back;
        it.frontFace  = FrontFace::CCW;

        it.pipeline = renderer->GetMeshPipeline(it);
        queue.Push(it);
    };

    if (mGeometry)
    {
        queueShadow(*mGeometry);
        return;
    }

    for (const auto& geometry : mMesh->GetVertexArray())
    {
        if (geometry)
        {
            queueShadow(*geometry);
        }
    }
}

} // namespace toy
