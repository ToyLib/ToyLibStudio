#include "Graphics/Mesh/SkeletalMeshComponent.h"

#include "Animation/AnimationPlayer.h"
#include "Asset/Geometry/Mesh.h"
#include "Asset/Geometry/VertexArray.h"
#include "Asset/Material/Material.h"
#include "Engine/Core/Actor.h"
#include "Engine/Core/Application.h"
#include "Render/IRenderer.h"
#include "Render/RenderItem.h"
#include "Render/RenderQueue.h"

namespace toy {

SkeletalMeshComponent::SkeletalMeshComponent(Actor* a, int drawOrder, VisualLayer layer)
    : MeshComponent(a, drawOrder, layer, true)
{
    
}

void SkeletalMeshComponent::OnUpdate(float deltaTime)
{
    if (mAnimPlayer)
    {
        mAnimPlayer->Update(deltaTime);
        mTrail.Update(deltaTime, mTrailStyle, *mAnimPlayer, *this);
    }
}

Matrix4 SkeletalMeshComponent::ComputeMeshWorld() const
{
    return Matrix4::CreateFromQuaternion(mLocalRot) *
           Matrix4::CreateTranslation(mLocalPos) *
           LocalScaleMatrix() *
           GetOwner()->GetRenderWorldTransform();
}

bool SkeletalMeshComponent::BoneWorld(const std::string& name, Matrix4& out) const
{
    if (!mAnimPlayer || !GetMesh() || !GetMesh()->BoneTransform(name, mAnimPlayer->Palette(), out))
    {
        return false;
    }
    out *= ComputeMeshWorld();
    return true;
}

void SkeletalMeshComponent::TrailHistory::Update(float deltaTime, const TrailStyle& style,
                                                     const AnimationPlayer& player, const SkeletalMeshComponent& mesh)
{
    // アニメーションの停止中は残像の時間も止め、同じ姿勢を繰り返し記録しない。
    if (player.IsPaused())
    {
        return;
    }

    const float lifetime = style.interval * static_cast<float>(style.count);

    for (auto& sample : samples)
    {
        sample.age += deltaTime;
    }
    while (!samples.empty() && samples.front().age >= lifetime)
    {
        samples.pop_front();
    }

    // フラグが消えたら記録だけをやめ、残りは順に消えるに任せる
    const auto& mats = player.Palette();
    const bool recording = mesh.IsTrailRecording();
    remaining = std::max(0.f, remaining - deltaTime);
    if (!mesh.mIsVisible || !mesh.GetOwner() || mats.empty() || !recording)
    {
        timer = 0.0f;
        return;
    }

    timer += deltaTime;
    if (timer < style.interval)
    {
        return;
    }
    timer = 0.0f;

    samples.push_back({ mats, mesh.ComputeMeshWorld(), 0.0f });
}

void SkeletalMeshComponent::SetMesh(std::shared_ptr<Mesh> mesh)
{
    MeshComponent::SetMesh(mesh);

    if (mesh)
    {
        mAnimPlayer = std::make_unique<AnimationPlayer>(mesh);
    }
    else
    {
        mAnimPlayer.reset();
    }

    mTrail = {};
}

// 現在の骨格姿勢と各メッシュのマテリアルを組み合わせ、描画に必要な情報をキューへ渡す。
void SkeletalMeshComponent::GatherRenderItems(RenderQueue& queue)
{
    if (!mIsVisible || mOpacity <= 0.0f || !mMesh || !mAnimPlayer)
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

    const auto& mats = mAnimPlayer->Palette();
    if (mats.empty())
    {
        return;
    }

    const Matrix4 view     = renderer->GetViewMatrix();
    const Matrix4 proj     = renderer->GetProjectionMatrix();
    const Matrix4 viewProj = view * proj;

    const Matrix4 world = ComputeMeshWorld();

    //=========================================================
    // World pass
    //=========================================================
    for (const auto& part : mMesh->SkinParts())
    {
        const auto& va = mMesh->GetVertexArray()[part.meshIndex];
        if (!va)
        {
            continue;
        }

        // ---- payload (world) ----
        SkinnedMeshPayload sp {};
        sp.toon = mIsToon;
        sp.opacity = mOpacity;
        sp.overrideColor = mOverrideColor.has_value();
        sp.overrideColorValue = mOverrideColor.value_or(Vector3::Zero);

        const uint32_t payloadIndexWorld = queue.PushSkinnedMeshPayload(sp);

        RenderItem it {};
        it.type      = RenderItemType::SkinnedMesh;

        it.pass      = RenderPass::World;
        it.layer     = GetLayer();
        it.drawOrder = GetDrawOrder();

        it.topology     = PrimitiveTopology::Triangles;
        it.geometry.ptr = va.get();
        it.indexCount   = static_cast<int>(va->GetNumIndices());

        // states
        it.depthTest  = true;
        it.depthWrite = true;
        // 本体の深度を残し、反転した輪郭が体の内側まで透けるのを防ぐ。
        it.blend = mOpacity < 1.0f ? BlendMode::Alpha : BlendMode::Opaque;
        if (mIsBlendAdd)
        {
            it.blend = BlendMode::Additive;
        }
        it.cull       = CullMode::Back;
        it.frontFace  = FrontFace::CCW;

        // shader/material
        it.material = renderer->ToHandle(mMesh->GetMaterial(va->GetMaterialIndex()));

        // transforms
        it.world    = world;
        it.viewProj = viewProj;

        // skinned palette (RenderItem に残す)
        it.matrixPalette = mats.data() + part.paletteOffset;
        it.paletteCount  = part.paletteCount;

        // payload
        it.payloadIndex = payloadIndexWorld;

        it.pipeline = renderer->GetDrawPipeline(it);
        queue.Push(it);

        // 本体と同じ姿勢に発光色を加算する。影や深度には書き込まない。
        if (mGlowColor.LengthSq() > 0.f && mOpacity > 0.f)
        {
            SkinnedMeshPayload glow {};
            glow.overrideColor = true;
            glow.overrideColorValue = mGlowColor * mOpacity;
            RenderItem overlay = it;
            overlay.blend = BlendMode::Additive;
            overlay.depthWrite = false;
            overlay.payloadIndex = queue.PushSkinnedMeshPayload(glow);
            overlay.pipeline = renderer->GetDrawPipeline(overlay);
            queue.Push(overlay);
        }

        //=====================================================
        // Trail（残像）
        //  - 加算合成・深度は書かない。影は落とさない
        //=====================================================
        const float lifetime = mTrailStyle.interval * static_cast<float>(mTrailStyle.count);
        for (const auto& sample : mTrail.samples)
        {
            // 記録した直後は本体に重なるので出さない
            if (sample.age <= 0.0f)
            {
                continue;
            }

            SkinnedMeshPayload tp {};
            tp.overrideColor = true;
            tp.overrideColorValue = mTrailStyle.color * (1.0f - sample.age / lifetime);

            RenderItem ghost = it;
            ghost.blend         = BlendMode::Additive;
            ghost.depthWrite    = false;
            ghost.world         = sample.world;
            ghost.matrixPalette = sample.palette.data() + part.paletteOffset;
            ghost.paletteCount  = part.paletteCount;
            ghost.payloadIndex  = queue.PushSkinnedMeshPayload(tp);

            ghost.pipeline = renderer->GetDrawPipeline(ghost);
            queue.Push(ghost);
        }

        //=====================================================
        // Outline
        //=====================================================
        if (mContourFactor > 1.0f)
        {
            // ---- payload (outline) ----
            SkinnedMeshPayload op {};
            op.toon = false; // 輪郭パスではトゥーンシェーディングを無効にする。
            op.opacity = mOpacity;
            op.overrideColor = true;
            op.overrideColorValue = mContourColor;

            const uint32_t payloadIndexOutline = queue.PushSkinnedMeshPayload(op);

            RenderItem ol = it;

            ol.depthTest  = true;
            ol.depthWrite = false;
            ol.blend      = mOpacity < 1.0f ? BlendMode::Alpha : BlendMode::Opaque;

            // glFrontFace(GL_CW) 相当
            ol.cull      = CullMode::Back;
            ol.frontFace = FrontFace::CW;

            const Matrix4 scaleOutline = Matrix4::CreateScale(mContourFactor);
            ol.world = scaleOutline * world;

            // payload 差し替え
            ol.payloadIndex = payloadIndexOutline;

            ol.pipeline = renderer->GetDrawPipeline(ol);
            queue.Push(ol);
        }
    }
}

void SkeletalMeshComponent::GatherShadowItems(RenderQueue& queue)
{
    if (!mIsVisible || mOpacity < 1.0f || !mEnableShadow || !mMesh || !mAnimPlayer)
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

    const auto& mats = mAnimPlayer->Palette();
    if (mats.empty())
    {
        return;
    }

    const Matrix4 world = ComputeMeshWorld();

    for (const auto& part : mMesh->SkinParts())
    {
        const auto& va = mMesh->GetVertexArray()[part.meshIndex];
        if (!va)
        {
            continue;
        }

        RenderItem it {};
        it.type      = RenderItemType::SkinnedMesh;

        it.pass      = RenderPass::Shadow;
        it.layer     = GetLayer();
        it.drawOrder = GetDrawOrder();

        it.topology     = PrimitiveTopology::Triangles;
        it.geometry.ptr = va.get();
        it.indexCount   = static_cast<int>(va->GetNumIndices());

        it.world = world;

        // palette（ShadowSkinned 用）
        it.matrixPalette = mats.data() + part.paletteOffset;
        it.paletteCount  = part.paletteCount;

        // state（深度のみ）
        it.depthTest  = true;
        it.depthWrite = true;
        it.blend      = BlendMode::Opaque;
        it.cull       = CullMode::Back;
        it.frontFace  = FrontFace::CCW;

        it.pipeline = renderer->GetDrawPipeline(it);
        queue.Push(it);
    }
}
} // namespace toy
