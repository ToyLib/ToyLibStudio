#include "Graphics/Sprite/FootSpriteComponent.h"

#include "Engine/Core/Actor.h"
#include "Engine/Core/Application.h"
#include "Render/IRenderer.h"
#include "Render/RenderQueue.h"
#include "Render/RenderItem.h"
#include "Asset/Material/Texture.h"
#include "Asset/Geometry/VertexArray.h"

// Ground pose を取るため（ある場合だけ使う）
#include "Physics/GravityComponent.h"

#include "Environment/GroundPlaneComponent.h"
#include "Physics/ColliderComponent.h"
#include "Physics/BoundingVolumeComponent.h"
#include <cmath>

namespace toy {

// 静止中でも水位・範囲・表示状態の変更を検出する。
bool FootSpriteComponent::RefreshGroundPlanes() const
{
    std::vector<Plane> planes;
    if (mFitToGroundPlane)
    {
        auto* owner = GetOwner();
        float headY = owner->GetPosition().y;
        if (auto* collider = owner->GetComponent<ColliderComponent>())
        {
            if (auto* volume = collider->GetBoundingVolume(); volume && volume->GetOBB())
            {
                headY = volume->GetWorldAABB().max.y;
            }
        }
        for (auto* visual : owner->GetApp()->GetRenderer()->VisualComponents())
        {
            const auto* plane = dynamic_cast<const GroundPlaneComponent*>(visual);
            if (!plane || !plane->IsVisible())
            {
                continue;
            }
            const auto center = plane->RenderWorldMatrix().GetTranslation();
            if (center.y <= headY)
            {
                planes.push_back({center.x, center.y, center.z, plane->GetSize() * .5f});
            }
        }
    }
    if (planes == mPlanes)
    {
        return false;
    }
    mPlanes.swap(planes);
    return true;
}

float FootSpriteComponent::SurfaceY(const Vector3& point, float groundY) const
{
    for (const auto& plane : mPlanes)
    {
        if (plane.y > groundY && std::abs(point.x - plane.x) <= plane.halfSize &&
            std::abs(point.z - plane.z) <= plane.halfSize)
        {
            groundY = plane.y;
        }
    }
    return groundY;
}


//------------------------------------------------------------------------------
// 地面法線に合わせる回転（Yaw込み）
//------------------------------------------------------------------------------
static Matrix4 BuildAlignToGround(const Vector3& groundNormal, float yawRad)
{
    Vector3 up = groundNormal;
    if (up.LengthSq() <= Math::NearZeroEpsilon)
    {
        up = Vector3::UnitY;
    }
    up.Normalize();
    
    // yaw から “ワールド水平の前” を作る（+Z基準）
    Vector3 fwd(Math::Sin(yawRad), 0.0f, Math::Cos(yawRad));
    
    // 前ベクトルを地面平面に射影して直交化
    fwd = fwd - up * Vector3::Dot(fwd, up);
    if (fwd.LengthSq() <= Math::NearZeroEpsilon)
    {
        // up とほぼ平行になったら別軸で作る
        fwd = Vector3::Cross(Vector3::UnitX, up);
    }
    fwd.Normalize();
    
    Vector3 right = Vector3::Cross(up, fwd);
    if (right.LengthSq() <= Math::NearZeroEpsilon)
    {
        right = Vector3::UnitX;
    }
    right.Normalize();
    
    // row-vector: 行に軸を詰める
    Matrix4 m = Matrix4::Identity;
    m.SetXAxis(right);
    m.SetYAxis(up);
    m.SetZAxis(fwd);
    return m;
}

//------------------------------------------------------------------------------
// ctor
//------------------------------------------------------------------------------
FootSpriteComponent::FootSpriteComponent(Actor* owner, int drawOrder, VisualLayer layer)
: VisualComponent(owner, drawOrder, layer)
{
    mIsVisible = true;
    
    // Unlit（Phong互換uniform名がある前提）
    // ※新パスでは shader handle に積むだけなので、ここで取っておく

    mPipelineName = "UnlitQuad";
}

//------------------------------------------------------------------------------
// World行列（元の実装と同等）
//------------------------------------------------------------------------------
Matrix4 FootSpriteComponent::BuildWorldMatrix() const
{
    Vector3 pos = GetOwner()->GetPosition();
    
    const GravityComponent* grav = GetOwner()->GetComponent<GravityComponent>();
    
    //========================================
    // (1) 基準XZを “足OBB下面中心” に寄せる
    //========================================
    if (grav && grav->HasFootBottom())
    {
        const Vector3 b = grav->GetFootBottomPos();
        pos.x = b.x;
        pos.z = b.z;
    }
    
    //========================================
    // (2) Yは groundY にスナップ
    //========================================
    if (mSnapToGround && grav && grav->HasGroundPose())
    {
        pos.y = grav->GetGroundPose().y;
    }
    
    // offset + lift
    pos += mOffsetPosition;
    RefreshGroundPlanes();
    const float surface = SurfaceY(pos, pos.y);
    const bool raised = surface > pos.y;
    pos.y = surface + mGroundLift;
    
    // scale（XY quad）
    Matrix4 scale = Matrix4::CreateScale(
                                         mWidth * mOffsetScale,
                                         mDepth * mOffsetScale,
                                         1.0f);
    
    // XY quad を地面に寝かせる（XY → XZ）
    Matrix4 rotLay = Matrix4::CreateRotationX(Math::ToRadians(90.0f));
    
    // slope alignment（yaw込みで作るので rotY は不要）
    Matrix4 rot = Matrix4::Identity;
    
    if (!raised && mAlignToGround && grav && grav->HasGroundPose())
    {
        rot = BuildAlignToGround(grav->GetGroundPose().normal, mYaw);
    }
    else
    {
        // 従来どおり水平yawだけ
        rot = Matrix4::CreateRotationY(mYaw);
    }
    
    Matrix4 trans = Matrix4::CreateTranslation(pos);
    
    // row-vector: S * R * T
    //  - rotLay: 板を寝かせる
    //  - rot   : yaw or slope+ yaw
    return scale * rotLay * rot * trans;
}

//------------------------------------------------------------------------------
// 新パス：RenderQueue に積む
//------------------------------------------------------------------------------
void FootSpriteComponent::GatherRenderItems(RenderQueue& queue)
{
    if (!mIsVisible)
    {
        return;
    }

    auto* renderer = GetOwner()->GetApp()->GetRenderer();
    if (!renderer)
    {
        return;
    }
 
    if (!mTexture)
    {
        return;
    }

    // 共通Quad（VAO）チェック（ハンドルで描くなら厳密には不要だが安全弁）
    if (!renderer->GetSpriteQuad())
    {
        return;
    }

    // 必要なら内部パラメータ更新
    PreDraw();

    //==========================================================
    // Payload（Unlit の tint/alpha 用：後方互換）
    //==========================================================
    UnlitQuadPayload sp {};
    sp.tint = mTint;
    sp.alpha = mAlpha;

    const uint32_t payloadIndex = queue.PushUnlitQuad(sp);

    //==========================================================
    // RenderItem
    //==========================================================
    RenderItem it {};
    it.pass      = RenderPass::World;
    it.layer     = mLayer;       // Effect3D をそのまま通す
    it.drawOrder = mDrawOrder;

    // 足元の板はライティングの影響を受けない UnlitQuad として描画する。
    it.type     = RenderItemType::UnlitQuad;

    // geometry
    it.topology   = PrimitiveTopology::Triangles;
    it.geometry   = renderer->GetSurfaceQuadHandle();
    it.indexCount = 6;

    // shader（Unlit 前提）
    it.pipeline = renderer->GetPipelineHandle(mPipelineName);

    // 行ベクトルに対し、ビュー変換、射影変換の順に適用する。
    const Matrix4 view = renderer->GetViewMatrix();
    const Matrix4 proj = renderer->GetProjectionMatrix();
    it.viewProj = view * proj;
    it.world    = BuildWorldMatrix();

    // 足元の影やリングを半透明で重ねる。
    it.blend      = (mIsBlendAdd ? BlendMode::Additive : BlendMode::Alpha);
    it.depthTest  = true;
    it.depthWrite = false;              // 後続の描画を遮らないよう、深度を書き込まない。
    it.cull       = CullMode::None;     // 地面に沿う板を両面から描画する。
    it.frontFace  = FrontFace::CCW;

    // texture
    it.texture     = renderer->ToHandle(mTexture);
    it.textureUnit = 0;

    // payload index（0が有効問題を避けるなら “有効フラグ/INVALID値” が必要）
    // ここでは「0も有効」として扱うので、RenderItem 側は:
    //   payloadIndex = kInvalidPayloadIndex (例: 0xFFFFFFFF) を初期値にして、
    //   それ以外なら有効、が安全。
    it.payloadIndex = payloadIndex;

    queue.Push(it);

    PostDraw();
}

} // namespace toy
