// Graphics/Billboard/TextBillboardComponent.cpp
#include "Graphics/Billboard/TextBillboardComponent.h"
#include <algorithm>
#include "Graphics/Billboard/NameBoardDistance.h"

#include "Asset/Font/TextFont.h"
#include "Engine/Core/Actor.h"
#include "Engine/Core/Application.h"
#include "Render/IRenderer.h"
#include "Asset/Material/Texture.h"

namespace toy {

//==============================================================
// ctor / dtor
//==============================================================
TextBillboardComponent::TextBillboardComponent(Actor* owner,
                                               int drawOrder)
: BillboardComponent(owner, drawOrder)
{
    SetFacing(BillboardFacing::ScreenAligned);
}

TextBillboardComponent::~TextBillboardComponent()
{
}

//==============================================================
// Text / Color / Font
//==============================================================
void TextBillboardComponent::SetText(const std::string& text)
{
    if (mText == text)
    {
        return;
    }

    mText = text;
    mIsDirty = true;
}

void TextBillboardComponent::SetColor(const Vector3& color)
{
    mColor = color;
    mIsDirty = true;
}

void TextBillboardComponent::SetBlackOutline(bool enabled)
{
    if (mBlackOutline != enabled)
    {
        mBlackOutline = enabled;
        mIsDirty = true;
    }
}

void TextBillboardComponent::SetFont(std::shared_ptr<TextFont> font)
{
    if (mFont == font)
    {
        return;
    }

    mFont = std::move(font);
    mIsDirty = true;
}

void TextBillboardComponent::Refresh()
{
    mIsDirty = true;
}

//==============================================================
// RenderQueue 用 Gather
//==============================================================
void TextBillboardComponent::GatherRenderItems(RenderQueue& out)
{
    PrepareFrameResources();

    if (!mFont || mText.empty() || !mTexture)
    {
        return;
    }

    auto* app = GetOwner()->GetApp();
    if (!app)
    {
        return;
    }

    auto* renderer = app->GetRenderer();
    if (!renderer)
    {
        return;
    }

    const Vector3 pos = BillboardPosition();

    const Matrix4 invView = renderer->GetInvViewMatrix();
    const Vector3 camPos  = invView.GetTranslation();

    const Vector3 toCamera = pos - camPos;
    // 描画ごとに現在の設定を参照し、ポーズ中の編集や Reload も反映する。
    const auto* env = mUseSceneNameBoard ? app->GetNameBoardDistance() : nullptr;
    const float maxDistance = env ? env->maxDistance : (mUseSceneNameBoard ? 0.f : mMaxDistance);
    const float fadeDistance = env ? env->fadeDistance : mFadeDistance;
    float alpha = 1.0f;
    if (maxDistance > 0.0f)
    {
        const float distance = toCamera.Length();
        if (distance >= maxDistance)
        {
            return;
        }
        // フェード幅が最大表示距離を超えても、距離 0 で不透明になるように幅を収める。
        const float width = std::min(fadeDistance, maxDistance);
        if (width > 0.0f)
        {
            alpha = std::min(1.0f, (maxDistance - distance) / width);
        }
    }

    //==========================================================
    // Payload（UnlitQuad 用：tint / alpha）
    //  - 文字は基本 “白” でテクスチャ色をそのまま出す
    //==========================================================
    UnlitQuadPayload uqp {};
    uqp.tint = Vector3(1.0f, 1.0f, 1.0f);
    uqp.opacity = alpha;

    const uint32_t payloadIndex = out.PushUnlitQuad(uqp);

    //==========================================================
    // RenderItem
    //==========================================================
    RenderItem it {};
    it.type       = RenderItemType::UnlitQuad;
    it.payloadIndex = payloadIndex;

    it.pass      = RenderPass::World;
    it.layer     = GetLayer();
    it.drawOrder = GetDrawOrder();

    // geometry（共通板ポリ）
    it.geometry   = renderer->GetSpriteQuadHandle();
    it.indexCount = 6;

    // texture
    it.texture     = renderer->ToHandle(mTexture);
    it.textureUnit = 0;

    //----------------------------------------------------------
    it.world = BillboardWorld(pos, invView);

    const Matrix4 view = renderer->GetViewMatrix();
    const Matrix4 proj = renderer->GetProjectionMatrix();
    it.viewProj = view * proj;

    //----------------------------------------------------------
    // 文字ビルボードの描画状態
    //----------------------------------------------------------
    it.depthTest  = true;
    it.depthWrite = false;   // 透過
    it.blend      = BlendMode::Alpha;
    it.cull       = CullMode::None;
    it.frontFace  = FrontFace::CCW;

    it.pipeline = renderer->GetDrawPipeline(it, mPipelineName);
    out.Push(it);
}
//==============================================================
// Texture 更新
//==============================================================
void TextBillboardComponent::UpdateTexture()
{
    mIsDirty = false;

    if (mText.empty() || !mFont || !mFont->IsValid())
    {
        SetTexture(nullptr);
        return;
    }

    auto* app = GetOwner()->GetApp();
    if (!app)
    {
        SetTexture(nullptr);
        return;
    }

    auto* renderer = app->GetRenderer();
    if (!renderer)
    {
        SetTexture(nullptr);
        return;
    }

    auto tex = renderer->CreateTextTexture(mText, mColor, mFont, mBlackOutline);
    if (!tex)
    {
        SetTexture(nullptr);
        return;
    }

    SetTexture(tex);
}

} // namespace toy
