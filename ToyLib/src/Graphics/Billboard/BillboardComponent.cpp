#include "Graphics/Billboard/BillboardComponent.h"

#include "Asset/Material/Texture.h"
#include "Asset/Geometry/Polygon.h"
#include "Engine/Core/Actor.h"
#include "Engine/Core/Application.h"
#include "Render/IRenderer.h"

#include "Render/LightingManager.h"
#include <algorithm>
#include <cmath>

namespace toy {

BillboardComponent::BillboardComponent(Actor* a, int drawOrder, VisualLayer layer)
    : VisualComponent(a, drawOrder, layer)
{
    // Shader / Geometry は Renderer 側で選ぶのでここでは持たない（新パス）
    mPipelineName = "UnlitQuad";
}

static Matrix4 FacingRotation(BillboardFacing facing, const Vector3& position, const Matrix4& invView)
{
    Vector3 forward = position - invView.GetTranslation();
    if (facing == BillboardFacing::YAxis)
    {
        forward.y = 0.f;
        if (forward.LengthSq() < 1.e-6f)
        {
            return Matrix4::Identity;
        }
        forward.Normalize();
        return Matrix4::CreateRotationY(std::atan2(forward.x, forward.z));
    }

    // 視点と同じ位置では正対方向が定まらないので、画面に合わせる。
    if (facing == BillboardFacing::ScreenAligned || forward.LengthSq() < 1.e-6f)
    {
        return Matrix4::CreateFromAxes(invView.GetXAxis(), invView.GetYAxis(), invView.GetZAxis());
    }

    forward.Normalize();
    Vector3 right = Vector3::Cross(Vector3::UnitY, forward);
    if (right.LengthSq() < 1.e-6f)
    {
        // 真上・真下から見た場合は、視線と平行でないカメラ軸を使う。
        right = Vector3::Cross(invView.GetYAxis(), forward);
        if (right.LengthSq() < 1.e-6f)
        {
            right = Vector3::Cross(invView.GetZAxis(), forward);
        }
    }
    right.Normalize();
    return Matrix4::CreateFromAxes(right, Vector3::Cross(forward, right), forward);
}

Vector3 BillboardComponent::BillboardPosition() const
{
    return Vector3::Transform(mLocalOffset, GetOwner()->GetWorldTransform());
}

bool BillboardComponent::GetCullingBounds(Cube& bounds) const
{
    if (!mTexture)
    {
        return false;
    }
    // Pivot から最も遠い角までの距離なら、どのカメラ向きでも画像全体が収まる。
    const float x = mTexture->GetWidth() * .5f;
    const float y = mTexture->GetHeight() * (mPivot == Pivot::Center ? .5f : 1.f);
    const float radius = std::sqrt(x*x + y*y) * std::abs(GetScale() * GetOwner()->GetScale());
    const auto pos = BillboardPosition();
    const Vector3 extent(radius, radius, radius);
    bounds = {pos - extent, pos + extent};
    return true;
}

Matrix4 BillboardComponent::BillboardWorld(const Vector3& position, const Matrix4& invView) const
{
    const float scale = GetScale() * GetOwner()->GetScale();
    const auto rotation = FacingRotation(mFacing, position, invView);
    const float height = mTexture->GetHeight() * scale;
    const auto center = mPivot == Pivot::BottomCenter
        ? position + rotation.GetYAxis() * (height * .5f) : position;
    return Matrix4::CreateScale(mTexture->GetWidth() * scale, height, 1.f)
         * rotation * Matrix4::CreateTranslation(center);
}

void BillboardComponent::GatherRenderItems(RenderQueue& out)
{
    if (!mIsVisible || !mTexture)
    {
        return;
    }

    auto* owner = GetOwner();
    auto* renderer = owner ? owner->GetApp()->GetRenderer() : nullptr;
    if (!renderer)
    {
        return;
    }

    const auto world = BillboardWorld(BillboardPosition(), renderer->GetInvViewMatrix());
    const auto view = renderer->GetViewMatrix();
    const auto proj = renderer->GetProjectionMatrix();

    UnlitQuadPayload bp{};
    bp.alphaMask = mAlphaMask;
    bp.useFog = mEnableFog;
    if (mShading == Shading::SimpleLit)
    {
        if (auto lights = renderer->GetLightingManager())
        {
            // 上向きの仮想法線を使い、カメラの回転で明るさが変わるのを防ぐ。
            const auto& sun = lights->GetDirectionalLight();
            const float diffuse = std::max(0.f, -sun.GetDirection().y);
            bp.tint = lights->GetAmbientColor() + sun.DiffuseColor * diffuse;
            bp.useTint = true;
        }
    }
    const uint32_t payloadIndex = out.PushUnlitQuad(bp);

    //--------------------------------------------------------------------------
    // RenderItem
    //--------------------------------------------------------------------------

    RenderItem it{};
    it.type      = RenderItemType::UnlitQuad;
    it.pass      = RenderPass::World;
    it.layer     = mLayer;
    it.drawOrder = mDrawOrder;

    it.viewProj = view * proj;
    it.world    = world;

    // Common quad
    it.geometry   = renderer->GetSurfaceQuadHandle();
    it.indexCount = 6;

    // Texture (no Material)
    it.texture     = renderer->ToHandle(mTexture);
    it.textureUnit = 0;

    // Payload link
    it.payloadIndex = payloadIndex;

    // Render state
    it.depthTest  = true;
    it.depthWrite = mAlphaMask;
    it.blend      = mAlphaMask ? BlendMode::Opaque
                               : (mIsBlendAdd ? BlendMode::Additive : BlendMode::Alpha);

    // Visibility priority for a single quad
    it.cull      = mAlphaMask ? CullMode::None : CullMode::Back;
    it.frontFace = FrontFace::CCW;

    it.pipeline = renderer->GetDrawPipeline(it, mPipelineName);
    out.Push(it);
}
} // namespace toy
