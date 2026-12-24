// Render/GL/DrawDispatch.cpp
#include "Render/GL/GLRenderer.h"
#include "GLMaterial.h"
#include "Utils/Log.h"
#include "Render/RenderItem.h"

#include "Asset/Geometry/VertexArray.h"
#include "Asset/Material/Material.h"
#include "Asset/Material/Texture.h"
#include "Render/IRenderer.h"
#include "Render/GL/GLShader.h"
#include "Render/GL/UniformNamesGL.h"

#include "glad/glad.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <vector>

namespace toy {

//============================================================
// ボーンパレット UBO
//   binding = 0 固定（GLShader::Load() で glUniformBlockBinding(prog,"BonePalette",0) 済み）
//   シェーダ宣言: layout(std140) uniform BonePalette { mat4 matrixPalette[256]; };
//
//   256 = GL_MAX_UNIFORM_BLOCK_SIZE の仕様保証最小値(16384byte)に収まる上限
//     (256 * 64byte = 16384byte)。保証を超えるサイズだと環境依存でリンク失敗する
//     （AMD環境で実際に発生：320本にしたら起動不能になった）。
//     Vulkan 側のボーン行列はストレージバッファを使うため、ここでの上限は GL のみ。
//============================================================
static constexpr int    kBonePaletteMax     = 256;
static constexpr GLuint kBonePaletteBinding = 0;

// GL コンテキストに属するので、GLRenderer::Shutdown で必ず解放する
// （起動画面に戻って起動し直すと、別のコンテキストになる）
struct BoneSlot
{
    GLuint ubo = 0;
    std::vector<Matrix4> matrices;
};

// 本体と装備のパレットが交互に来るため、直近の数種類を保持する。
static std::array<BoneSlot, 8> s_boneSlots;
static size_t s_nextBoneSlot = 0;

void ReleaseBonePaletteUBO()
{
    for (auto& slot : s_boneSlots)
    {
        if (slot.ubo)
        {
            glDeleteBuffers(1, &slot.ubo);
        }
        slot = {};
    }
    s_nextBoneSlot = 0;
}

static void UploadBonePalette(const Matrix4* palette, size_t count)
{
    if (count > static_cast<size_t>(kBonePaletteMax))
    {
        // ボーン数がGLの上限を超えると、上限を超えた分は切り捨てられ、
        // シェーダ側のボーンIDがそれを参照すると見た目が壊れる。
        // 1回だけ警告し、スパムしない（毎フレーム呼ばれるため）。
        static bool s_warned = false;
        if (!s_warned)
        {
            toy::LogWarn("[GLRenderer] WARNING: skinned mesh bone count (%zu) exceeds GL palette limit (%d). "
                         "Extra bones are dropped. Use the VK backend for rigs this large.",
                         count, kBonePaletteMax);
            s_warned = true;
        }
    }

    const size_t uploadCount = std::min(count, static_cast<size_t>(kBonePaletteMax));
    static_assert(sizeof(Matrix4) == 16 * sizeof(float));
    // 同じアドレスでもフレームや残像ごとに中身が変わる。
    for (const auto& slot : s_boneSlots)
    {
        if (slot.ubo && slot.matrices.size() == uploadCount &&
            std::memcmp(slot.matrices.data(), palette, uploadCount * sizeof(Matrix4)) == 0)
        {
            glBindBufferBase(GL_UNIFORM_BUFFER, kBonePaletteBinding, slot.ubo);
            return;
        }
    }

    auto& slot = s_boneSlots[s_nextBoneSlot];
    s_nextBoneSlot = (s_nextBoneSlot + 1) % s_boneSlots.size();
    slot.matrices.assign(palette, palette + uploadCount);
    if (!slot.ubo)
    {
        glGenBuffers(1, &slot.ubo);
    }
    const GLuint ubo = slot.ubo;
    glBindBuffer(GL_UNIFORM_BUFFER, ubo);

    // オーファニング: 同一バッファをスキンメッシュ数×カスケード数ぶん
    // 毎フレーム連続で書き換えるため、事前に glBufferData(nullptr) で
    // 古いストレージを捨てておかないと、GPU が前回の描画で読み終わるまで
    // glBufferSubData がブロックする（特に macOS の GL ドライバで顕著）。
    glBufferData(GL_UNIFORM_BUFFER,
                 kBonePaletteMax * 16 * static_cast<GLsizeiptr>(sizeof(float)),
                 nullptr,
                 GL_DYNAMIC_DRAW);

    glBufferSubData(GL_UNIFORM_BUFFER,
                    0,
                    static_cast<GLsizeiptr>(uploadCount * 16 * sizeof(float)),
                    palette[0].GetAsFloatPtr());
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
    glBindBufferBase(GL_UNIFORM_BUFFER, kBonePaletteBinding, ubo);
}

static void BindShadowMaps(IRenderer& renderer, GLShader& shader)
{
    using namespace toy::glsl;
    constexpr const char* names[] = {Scene::ShadowMap0, Scene::ShadowMap1, "uSpotShadow0", "uSpotShadow1"};
    static_assert(std::size(names) == kShadowMapCount);
    for (int i = 0; i < kShadowMapCount; ++i)
    {
        if (auto map = renderer.GetShadowMapTexture(i)) map->SetActive(6 + i);
        shader.SetTextureUniform(names[i], 6 + i);
    }
}

static bool ValidateGeometryForDraw(const RenderItem& it)
{
    const bool isParticle = (it.type == RenderItemType::Particle);

    if (!isParticle)
    {
        if (!it.geometry.ptr)
        {
            return false;
        }

        const bool hasElements = (it.indexCount  > 0);
        const bool hasArrays   = (it.vertexCount > 0);
        if (!hasElements && !hasArrays)
        {
            return false;
        }
    }
    else
    {
        if (it.gpuVAO == 0 || it.instanceCount <= 0 || it.indexCount <= 0)
        {
            return false;
        }
    }

    return true;
}

static void DrawGeometry(IRenderer& r, const RenderItem& it)
{
    it.geometry.ptr->SetActive();

    GLenum mode = GL_TRIANGLES;
    switch (it.topology)
    {
        case PrimitiveTopology::Triangles: mode = GL_TRIANGLES; break;
        case PrimitiveTopology::Lines:     mode = GL_LINES;     break;
        default:                           mode = GL_TRIANGLES; break;
    }

    if (it.indexCount > 0)
    {
        glDrawElements(mode, it.indexCount, GL_UNSIGNED_INT, nullptr);
    }
    else
    {
        glDrawArrays(mode, 0, it.vertexCount);
    }

    r.AddDrawCall();
}

void GLRenderer::DrawItem(const RenderItem& it, RenderPass pass, int)
{
    if (!ValidateGeometryForDraw(it))
    {
        return;
    }

    ApplyState(it);
    auto* sh = it.pipeline.ptrGLShader;
    if (!sh)
    {
        return;
    }
    sh->SetActive();
    if (pass != RenderPass::Debug || it.type == RenderItemType::UnlitQuad || it.type == RenderItemType::UnlitMesh)
    {
        sh->SetMatrixUniform(glsl::Object::World, it.world);
    }

    if (pass == RenderPass::Shadow)
    {
        DrawItem_Shadow(it);
        return;
    }

    // UI と Debug ではメッシュの材質を設定せず、ワールド専用の描画を省く。
    if (pass != RenderPass::World)
    {
        if (it.type == RenderItemType::Mesh || it.type == RenderItemType::SkinnedMesh)
        {
            DrawGeometry(*this, it);
            return;
        }
        if (it.type == RenderItemType::Surface || it.type == RenderItemType::PointCloud)
        {
            return;
        }
    }

    switch (it.type)
    {
        case RenderItemType::Sprite:
            DrawItem_Sprite(it);
            break;
        case RenderItemType::Mesh:
            DrawItem_Mesh(it);
            break;
        case RenderItemType::SkinnedMesh:
            DrawItem_SkinnedMesh(it);
            break;
        case RenderItemType::UnlitMesh:
        case RenderItemType::UnlitQuad:
            DrawItem_UnlitQuad(it);
            break;
        case RenderItemType::Ocean:
            DrawItem_Ocean(it);
            break;
        case RenderItemType::SkyDome:
            DrawItem_SkyDome(it);
            break;
        case RenderItemType::Overlay:
            DrawItem_Overlay(it);
            break;
        case RenderItemType::Debug:
            DrawItem_Debug(it);
            break;
        case RenderItemType::Surface:
            DrawItem_Surface(it);
            break;
        case RenderItemType::PointCloud:
            DrawItem_PointCloud(it);
            break;
        case RenderItemType::Particle:
            DrawItem_Particle(it);
            break;
    }
}

//==============================================================
// DrawItem_Shadow
//==============================================================
void GLRenderer::DrawItem_Shadow(const RenderItem& it)
{
    if (it.type == RenderItemType::SkinnedMesh)
    {
        if (it.matrixPalette && it.paletteCount > 0)
        {
            UploadBonePalette(it.matrixPalette, it.paletteCount);
        }
    }
    else if (it.type != RenderItemType::Mesh)
    {
        return;
    }
    DrawGeometry(*this, it);
}

//==============================================================
// DrawItem_Sprite
//==============================================================
void GLRenderer::DrawItem_Sprite(const RenderItem& it)
{
    auto* sh = it.pipeline.ptrGLShader;

    // SpritePayload がない場合は以下の初期値を使用する。
    Vector3 color = Vector3::Zero;
    float   alpha = 1.0f;
    Vector2 uvOffset(0.0f, 0.0f);
    Vector2 uvScale (1.0f, 1.0f);

    if (it.payloadIndex != RenderItem::kInvalidPayload)
    {
        const SpritePayload& sp = GetSpritePayload(it.payloadIndex);
        color    = sp.color;
        alpha    = sp.alpha;
        uvOffset = sp.uvOffset;
        uvScale  = sp.uvScale;
    }

    // 2D/UI 用 VP 行列（SceneUBO は 3D 透視行列なので per-draw で上書き）
    // 同一パス内では同じ値のことが多いので変化時のみ送信する
    sh->SetViewProjUniformIfChanged(it.viewProj);

    // NOTE:
    // Sprite系は contract(v1) に含めてない想定なので、従来名を維持（動作維持）
    sh->SetVectorUniform("uSpriteColor", color);
    sh->SetFloatUniform ("uSpriteAlpha", alpha);
    // GL の uniform は program に残るので、毎回必ず設定する
    sh->SetVector4Uniform("uUVRect", uvOffset.x, uvOffset.y, uvScale.x, uvScale.y);

    if (it.texture.ptr)
    {
        it.texture.ptr->SetActive(it.textureUnit);
        sh->SetTextureUniform(toy::glsl::Material::BaseMap, it.textureUnit);

        // SceneCapture(Fixed等)のRTテクスチャはGLでは上下逆に格納されるため、
        // Texture 側のフラグ（IsCaptureFlippedY）を見て自動的に補正する。
        // VK側のテクスチャは常に false（正立済み）なので補正されない。
        sh->SetIntUniform("uFlipY", it.texture.ptr->IsCaptureFlippedY() ? 1 : 0);
    }
    else
    {
        sh->SetIntUniform("uFlipY", 0);
    }

    DrawGeometry(*this, it);
}

//==============================================================
// DrawItem_Mesh
//==============================================================
void GLRenderer::DrawItem_Mesh(const RenderItem& it)
{
    auto* sh = it.pipeline.ptrGLShader;

    //========================================================
    // Payload（toon / overrideColor）
    //  - Object::World は DrawItem() で設定済み
    //  - viewProj は SceneUBO（binding=1）で供給される
    //========================================================
    const auto material = ResolveMeshMaterial(it.material.ptr,
        it.payloadIndex == RenderItem::kInvalidPayload ? nullptr : &GetMeshPayload(it.payloadIndex));

    // ライティング・シャドウパラメータは SceneUBO（binding=1）で供給される。
    // シャドウマップテクスチャのみ個別にバインドする（opaque 型は UBO に入れられない）。
    BindShadowMaps(*this, *sh);

    sh->SetFloatUniform("uGroundTile", material.groundParam);
    sh->SetFloatUniform("uMeshOpacity", material.opacity);
    sh->SetBooleanUniform(toy::glsl::Material::Toon, material.toon);
    BindGLMaterial(*sh, material, 0, mMeshFallback.get());
    DrawGeometry(*this, it);
}

//==============================================================
// DrawItem_SkinnedMesh
//==============================================================
void GLRenderer::DrawItem_SkinnedMesh(const RenderItem& it)
{
    auto* sh = it.pipeline.ptrGLShader;

    // Object::World は DrawItem() で設定済み。
    // ライティング・シャドウパラメータは SceneUBO（binding=1）で供給される。
    BindShadowMaps(*this, *sh);

    const auto material = ResolveMeshMaterial(it.material.ptr,
        it.payloadIndex == RenderItem::kInvalidPayload ? nullptr : &GetSkinnedMeshPayload(it.payloadIndex));
    sh->SetFloatUniform("uMeshOpacity", material.opacity);
    sh->SetBooleanUniform(toy::glsl::Material::Toon, material.toon);
    BindGLMaterial(*sh, material, 0, mMeshFallback.get());

    if (it.matrixPalette && it.paletteCount > 0)
    {
        UploadBonePalette(it.matrixPalette, it.paletteCount);
    }

    DrawGeometry(*this, it);
}

//==============================================================
// DrawItem_UnlitQuad
//==============================================================
void GLRenderer::DrawItem_UnlitQuad(const RenderItem& it)
{
    auto* sh = it.pipeline.ptrGLShader;

    sh->SetViewProjUniformIfChanged(it.viewProj);

    // Payload
    Vector3 tint  = Vector3(1.0f, 1.0f, 1.0f);
    float   alpha = 1.0f;
    int fogMode = 0;
    bool mask = false;

    if (it.payloadIndex != RenderItem::kInvalidPayload)
    {
        const UnlitQuadPayload& up = GetUnlitQuadPayload(it.payloadIndex);
        tint  = up.tint;
        alpha = up.alpha;
        mask = up.alphaMask;
        fogMode = up.useFog ? (it.blend == BlendMode::Additive ? 2 : 1) : 0;
    }

    // Unlit material
    sh->SetVectorUniform(toy::glsl::Material::BaseColor, Vector3(1.0f, 1.0f, 1.0f));

    if (it.texture.ptr)
    {
        it.texture.ptr->SetActive(it.textureUnit);

        sh->SetTextureUniform(toy::glsl::Material::BaseMap, it.textureUnit);
        sh->SetBooleanUniform(toy::glsl::Material::UseTexture, true);
    }
    else
    {
        sh->SetBooleanUniform(toy::glsl::Material::UseTexture, false);
    }

    sh->SetIntUniform   ("uUseTint", 1);
    sh->SetVectorUniform("uTint",    tint);
    sh->SetFloatUniform ("uAlpha",   alpha);
    sh->SetIntUniform("uFogMode", fogMode);
    sh->SetBooleanUniform("uAlphaMask", mask);

    DrawGeometry(*this, it);
}

//==============================================================
// DrawItem_Ocean
//==============================================================
void GLRenderer::DrawItem_Ocean(const RenderItem& it)
{
    auto* sh = it.pipeline.ptrGLShader;
    const auto& p = GetOceanPayload(it.payloadIndex);
    sh->SetVector4Uniform("deepTime", p.deepColor.x, p.deepColor.y, p.deepColor.z, p.time);
    sh->SetVector4Uniform("shallowScale", p.shallowColor.x, p.shallowColor.y, p.shallowColor.z, p.waveScale);
    sh->SetVector4Uniform("windSurface", p.wind.x, p.wind.y, p.waveStrength, p.reflection);
    sh->SetVector4Uniform("glitterFog", p.glitter, p.fog, p.foamTime, p.depthRange);
    sh->SetVector4Uniform("mapBounds", p.mapOrigin.x, p.mapOrigin.y, p.mapExtent.x, p.mapExtent.y);
    sh->SetVector4Uniform("heightFoam", p.minHeight, p.heightRange, p.foamWidth, p.foamStrength);
    sh->SetVector4Uniform("foamColor", p.foamColor.x, p.foamColor.y, p.foamColor.z, 0);
    if (it.texture.ptr)
    {
        it.texture.ptr->SetActive(0);
    }
    sh->SetTextureUniform("terrainMap", 0);
    DrawGeometry(*this, it);
}

//==============================================================
// DrawItem_SkyDome
//==============================================================
void GLRenderer::DrawItem_SkyDome(const RenderItem& it)
{
    auto* sh = it.pipeline.ptrGLShader;
    if (it.indexCount == 0)
    {
        return;
    }

    SkyDomePayload sky{};
    if (it.payloadIndex != RenderItem::kInvalidPayload)
    {
        sky = GetSkyDomePayload(it.payloadIndex);
    }

    sh->SetMatrixUniform("uMVP", it.world * it.viewProj);

    sh->SetIntUniform("uSpace", sky.space);
    sh->SetFloatUniform("uSpaceAngle", sky.spaceAngle);
    sh->SetVectorUniform("uSpaceParams", sky.spaceParams);
    sh->SetFloatUniform("uTime",        sky.skyTime);
    sh->SetIntUniform  ("uWeatherType", sky.skyWeatherType);
    sh->SetFloatUniform("uTimeOfDay",   sky.skyTimeOfDay);

    sh->SetVectorUniform("uSunDir",        sky.skySunDir);
    sh->SetVectorUniform("uMoonDir",       sky.skyMoonDir);
    sh->SetVectorUniform("uRawSkyColor",   sky.skyRawSkyColor);
    sh->SetVectorUniform("uRawCloudColor", sky.skyRawCloudColor);

    it.geometry.ptr->SetActive();
    glDrawElements(GL_TRIANGLES, it.indexCount, GL_UNSIGNED_INT, nullptr);

    AddDrawCall();
}

//==============================================================
// DrawItem_Overlay
//==============================================================
void GLRenderer::DrawItem_Overlay(const RenderItem& it)
{
    auto* sh = it.pipeline.ptrGLShader;
    if (it.indexCount == 0)
    {
        return;
    }

    OverlayPayload op{};
    if (it.payloadIndex != RenderItem::kInvalidPayload)
    {
        op = GetOverlayPayload(it.payloadIndex);
    }

    sh->SetFloatUniform("uTime", op.time);

    sh->SetFloatUniform("uRainAmount", op.rainAmount);
    sh->SetFloatUniform("uFogAmount",  op.fogAmount);
    sh->SetFloatUniform("uSnowAmount", op.snowAmount);

    sh->SetVector2Uniform("uResolution", op.resolution);

    sh->SetFloatUniform  ("uFlareIntensity", op.flareIntensity);
    sh->SetVector2Uniform("uSunPos",         op.sunPos);
    sh->SetVectorUniform ("uFlareColor",     op.flareColor);

    it.geometry.ptr->SetActive();
    glDrawElements(GL_TRIANGLES, it.indexCount, GL_UNSIGNED_INT, nullptr);

    AddDrawCall();
}

//==============================================================
// DrawItem_Debug
//==============================================================
void GLRenderer::DrawItem_Debug(const RenderItem& it)
{
    auto* sh = it.pipeline.ptrGLShader;

    Vector3 color = Vector3(1.0f, 1.0f, 1.0f);
    float   alpha = 1.0f;

    if (it.payloadIndex != RenderItem::kInvalidPayload)
    {
        const DebugPayload& dp = GetDebugPayload(it.payloadIndex);
        color = dp.color;
        alpha = dp.alpha;
    }

    // NOTE: Debugは contract(v1) 外なので従来名を維持
    sh->SetVectorUniform("uSolColor", color);
    sh->SetFloatUniform("uAlpha", alpha);

    DrawGeometry(*this, it);
}

//==============================================================
// DrawItem_Surface
//==============================================================
void GLRenderer::DrawItem_Surface(const RenderItem& it)
{
    auto* sh = it.pipeline.ptrGLShader;

    bool    flipX   = false;
    bool    flipY   = false;
    float   opacity = 1.0f;
    Vector3 tint    = Vector3(1.0f, 1.0f, 1.0f);
    int     mode    = 0;
    float   time    = 0.0f;
    float   scanlineStrength = 1.0f;

    if (it.payloadIndex != RenderItem::kInvalidPayload)
    {
        const SurfacePayload& sp = GetSurfacePayload(it.payloadIndex);
        flipX   = sp.flipX;
        flipY   = sp.flipY;
        opacity = sp.opacity;
        tint    = sp.tint;
        mode    = sp.mode;
        time    = sp.time;
        scanlineStrength = sp.scanlineStrength;
    }

    // uFlipX / uFlipY: bool uniform は GL 4.1 で SetBooleanUniform が誤動作する場合があるため
    // int で送る（RenderSurface.frag 側も uniform int に統一）。
    // Mirror(mode==2) は反射カメラの X 軸反転が RTT に含まれているため、
    // uFlipX=1 で UV を再反転して正しいミラー像を得る（flipX=true がデフォルト）。
    //
    // uFlipY について:
    //   VK は Capture 描画時に viewport.height を負値にして正立させて焼き込むため、
    //   テクスチャは常に正しい向き（Texture::IsCaptureFlippedY()==false）。
    //   GL はその補正を行わずに FBO へ描画するため、テクスチャ側で
    //   IsCaptureFlippedY()==true が立つ。ここでは「シーン側が要求する flipY」と
    //   「バックエンド起因の反転」を XOR することで、GL/VK 双方で同じ SetFlip() 呼び出しが
    //   同じ見え方になるようにする。
    const bool texFlippedY = (it.texture.ptr && it.texture.ptr->IsCaptureFlippedY());
    sh->SetIntUniform("uFlipX", flipX ? 1 : 0);
    sh->SetIntUniform("uFlipY", (flipY != texFlippedY) ? 1 : 0);
    sh->SetFloatUniform  ("uOpacity", opacity);
    sh->SetVectorUniform ("uTint",    tint);
    sh->SetIntUniform    ("uMode",    mode);
    sh->SetFloatUniform  ("uTime",    time);
    sh->SetFloatUniform  ("uScanlineStrength", scanlineStrength);

    if (it.texture.ptr)
    {
        it.texture.ptr->SetActive(it.textureUnit);
        sh->SetIntUniform("uSurfaceTex", it.textureUnit);
    }

    DrawGeometry(*this, it);
}

//==============================================================
// DrawItem_PointCloud
//==============================================================
void GLRenderer::DrawItem_PointCloud(const RenderItem& it)
{
    it.pipeline.ptrGLShader->SetVectorUniform("uPointParams",
        Vector3{1.f / GetScreenWidth(), 1.f / GetScreenHeight(), it.pointOpacity});
    it.geometry.ptr->SetActive();
    glDrawElementsInstanced(GL_TRIANGLES, it.indexCount, GL_UNSIGNED_INT, nullptr, it.instanceCount);
    glBindVertexArray(0);
    AddDrawCall();
}

//==============================================================
// DrawItem_Particle
//==============================================================
void GLRenderer::DrawItem_Particle(const RenderItem& it)
{
    auto* sh = it.pipeline.ptrGLShader;

    Vector3 camRight(1,0,0);
    Vector3 camUp   (0,1,0);
    float   lifeMax = 1.0f;
    float   size    = 1.0f;

    if (it.payloadIndex != RenderItem::kInvalidPayload)
    {
        const ParticlePayload& pp = GetParticlePayload(it.payloadIndex);
        camRight = pp.cameraRight;
        camUp    = pp.cameraUp;
        lifeMax  = pp.particleLifeMax;
        size     = pp.particleSize;
        sh->SetVectorUniform("uTint", pp.tint);
        sh->SetFloatUniform("uOpacity", pp.opacity);
    }

    // NOTE: Particle固有uniformは contract(v1) 外の想定なので従来名維持
    sh->SetVectorUniform("uCameraRight", camRight);
    sh->SetVectorUniform("uCameraUp",    camUp);
    sh->SetFloatUniform ("uLifeMax",     lifeMax);
    sh->SetFloatUniform ("uSize",        size);

    if (it.texture.ptr)
    {
        it.texture.ptr->SetActive(it.textureUnit);
        sh->SetTextureUniform(toy::glsl::Material::BaseMap, it.textureUnit);
    }

    glBindVertexArray(it.gpuVAO);
    glDrawElementsInstanced(GL_TRIANGLES, it.indexCount, GL_UNSIGNED_INT, nullptr, it.instanceCount);
    glBindVertexArray(0);
    AddDrawCall();
}

} // namespace toy
