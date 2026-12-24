#include "Graphics/Effect/PulseComponent.h"

#include "Asset/AssetManager.h"
#include "Asset/Geometry/VertexArray.h"
#include "Asset/Material/Texture.h"
#include "Engine/Core/Actor.h"
#include "Engine/Core/Application.h"
#include "Render/IRenderer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace toy {
namespace {

// リングの光のにじみを表すテクスチャを、画像ファイルを使わずに生成する。
std::shared_ptr<Texture> MakeHaloTexture()
{
    constexpr int size = 64;
    std::array<std::uint8_t, size * size * 4> pixels{};
    for (int y = 0; y < size; ++y)
    {
        for (int x = 0; x < size; ++x)
        {
            const float u = (2.0f * x + 1.0f) / size - 1.0f;
            const float v = (2.0f * y + 1.0f) / size - 1.0f;
            const float falloff = std::max(0.0f, 1.0f - u * u - v * v);
            const auto offset = (y * size + x) * 4;
            const auto intensity = static_cast<std::uint8_t>(std::lround(255.0f * falloff * falloff * falloff));
            // 加算合成（ONE + ONE）はRGBを直接足すため、光の縁ではRGBを黒に近づける。
            pixels[offset] = intensity;
            pixels[offset + 1] = intensity;
            pixels[offset + 2] = intensity;
            pixels[offset + 3] = intensity;
        }
    }

    auto texture = std::make_shared<Texture>();
    return texture->CreateFromPixels(pixels.data(), size, size, true) ? texture : nullptr;
}

std::shared_ptr<VertexArray> MakePulseRing()
{
    constexpr unsigned segments = 40;
    std::vector<float> vertices;
    std::vector<unsigned int> indices;
    vertices.reserve(segments * 2 * 8);
    indices.reserve(segments * 6);
    for (unsigned i = 0; i < segments; ++i)
    {
        const float angle = 2.0f * std::numbers::pi_v<float> * i / segments;
        const float x = std::cos(angle);
        const float z = std::sin(angle);
        vertices.insert(vertices.end(), {x, 0.0f, z, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f,
                                        x * 0.84f, 0.0f, z * 0.84f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f});
        const unsigned outer = i * 2;
        const unsigned next = ((i + 1) % segments) * 2;
        indices.insert(indices.end(), {outer, next, outer + 1, next, next + 1, outer + 1});
    }
    return std::make_shared<VertexArray>(vertices.data(), segments * 2, indices.data(),
                                              static_cast<unsigned int>(indices.size()));
}

} // namespace

PulseComponent::PulseComponent(Actor* owner, int drawOrder, VisualLayer layer, std::size_t capacity)
    : VisualComponent(owner, drawOrder, layer)
    , mCapacity(capacity)
{
    mVertexArray = MakePulseRing();
    SetTexture(owner->GetApp()->GetAssetManager()->GetWhite1x1Texture());
    mPulses.reserve(mCapacity);
}

PulseComponent::~PulseComponent()
{
    // 描画キューはリングと光のリソースを参照するので、破棄前にGPUの完了を待つ。
    GetOwner()->GetApp()->GetRenderer()->WaitIdle();
}

bool PulseComponent::Emit(const Vector3& position)
{
    return Emit(position, Desc{});
}

bool PulseComponent::Emit(const Vector3& position, const Desc& desc)
{
    if (mCapacity == 0 || !std::isfinite(desc.duration) || desc.duration <= 0.0f ||
        !std::isfinite(desc.startRadius) || desc.startRadius < 0.0f ||
        !std::isfinite(desc.endRadius) || desc.endRadius <= 0.0f || desc.endRadius < desc.startRadius)
    {
        return false;
    }

    if (mPulses.size() == mCapacity)
    {
        // min_element は同じ優先度なら先頭の要素を選ぶ。発生順で保持しているので最も古い。
        const auto oldestLowest = std::min_element(mPulses.begin(), mPulses.end(),
            [](const Pulse& a, const Pulse& b) { return a.desc.priority < b.desc.priority; });
        if (desc.priority < oldestLowest->desc.priority)
        {
            return false;
        }
        mPulses.erase(oldestLowest);
    }

    if (!mHaloTexture && std::isfinite(desc.haloSize) && desc.haloSize > 0.0f)
    {
        mHaloTexture = MakeHaloTexture();
    }

    const auto transform = Matrix4::CreateFromQuaternion(desc.rotation) * Matrix4::CreateTranslation(position);
    mPulses.push_back({position, desc, transform});
    return true;
}

void PulseComponent::Clear()
{
    mPulses.clear();
}

void PulseComponent::OnUpdate(float deltaTime)
{
    if (!std::isfinite(deltaTime) || deltaTime <= 0.0f)
    {
        return;
    }
    for (auto& pulse : mPulses)
    {
        pulse.age += deltaTime;
    }
    std::erase_if(mPulses, [](const Pulse& pulse) { return pulse.age >= pulse.desc.duration; });
}

void PulseComponent::GatherRenderItems(RenderQueue& queue)
{
    const float opacityScale = GetAlphaMultiplier();
    if (!IsVisible() || mPulses.empty() || opacityScale <= 0.0f)
    {
        return;
    }

    auto* renderer = GetOwner()->GetApp()->GetRenderer();
    RenderItem draw{};
    draw.type = RenderItemType::UnlitQuad;
    draw.texture = renderer->ToHandle(GetTexture());
    draw.layer = GetLayer();
    draw.drawOrder = GetDrawOrder();
    draw.viewProj = renderer->GetViewProjMatrix();
    draw.blend = BlendMode::Alpha;
    draw.cull = CullMode::None;
    draw.depthWrite = false;
    draw.geometry.ptr = mVertexArray.get();
    draw.indexCount = static_cast<int>(mVertexArray->GetNumIndices());

    draw.pipeline = renderer->GetDrawPipeline(draw, "UnlitQuad");
    auto halo = draw;
    halo.geometry = renderer->GetSurfaceQuadHandle();
    halo.texture = renderer->ToHandle(mHaloTexture);
    halo.indexCount = 6;
    halo.blend = BlendMode::Additive;
    halo.pipeline = renderer->GetDrawPipeline(halo, "UnlitQuad");
    const auto& invView = renderer->GetInvViewMatrix();
    const auto forward = invView.GetZAxis();
    // 光はカメラを向く板に描き、波紋のリングは発生時に指定された向きのまま広げる。
    const auto facing = Matrix4::CreateFromAxes(invView.GetXAxis(), invView.GetYAxis(), forward);

    for (const auto& pulse : mPulses)
    {
        const auto& desc = pulse.desc;
        const float remaining = 1.0f - pulse.age / desc.duration;
        const float radiusSpan = desc.endRadius - desc.startRadius;
        const float radius = desc.startRadius + radiusSpan * (1.0f - remaining * remaining);

        if (mHaloTexture && std::isfinite(desc.haloSize) && desc.haloSize > 0.0f)
        {
            const float extent = desc.haloSize * (1.0f + 0.55f * (1.0f - remaining));
            const float opacity = std::clamp(desc.haloOpacity, 0.0f, 1.0f) * remaining * opacityScale;
            const auto center = pulse.position - forward * 0.12f;
            halo.world = Matrix4::CreateScale(extent) * facing * Matrix4::CreateTranslation(center);
            halo.payloadIndex = queue.PushUnlitQuad({true, desc.color * opacity, opacity, desc.useFog});
            queue.Push(halo);
        }

        const float fade = remaining * remaining * opacityScale;
        // 少し前の半径でもう1本描き、メインのリングに遅れて広がる波紋を作る。
        if (desc.trailDelay > 0.0f && pulse.age > desc.trailDelay)
        {
            const float past = remaining + desc.trailDelay / desc.duration;
            const float trailRadius = desc.startRadius + radiusSpan * (1.0f - past * past);
            draw.world = Matrix4::CreateScale(trailRadius) * pulse.transform;
            draw.payloadIndex = queue.PushUnlitQuad(
                {true, desc.color, std::clamp(desc.trailOpacity, 0.0f, 1.0f) * fade, desc.useFog});
            queue.Push(draw);
        }

        draw.world = Matrix4::CreateScale(radius) * pulse.transform;
        draw.payloadIndex = queue.PushUnlitQuad(
            {true, desc.color, std::clamp(desc.ringOpacity, 0.0f, 1.0f) * fade, desc.useFog});
        queue.Push(draw);
    }
}

} // namespace toy
