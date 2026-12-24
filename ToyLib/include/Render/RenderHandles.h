// Render/RenderHandles.h
#pragma once
#include <cstdint>

namespace toy {


// 描画キューのハンドルはリソースを所有しない。パイプラインは backend に対応する参照を使う。
enum class PipelineBackend : uint8_t
{
    None = 0,
    GL,
    VK
};

struct GeometryHandle
{
    class VertexArray* ptr { nullptr };
    bool IsValid() const { return ptr != nullptr; }
};

struct TextureHandle
{
    class Texture* ptr { nullptr };
    bool IsValid() const { return ptr != nullptr; }
};

struct PipelineHandle
{
    PipelineBackend backend { PipelineBackend::None };

    // GL
    class GLShader* ptrGLShader { nullptr };

    // VK（VKPipelineのラッパーを指す）
    void* ptrVKPipeline { nullptr };
    const char* vkResolvedName {}; // 描画状態から解決した場合のみ設定。名前は静的領域を参照する。

    bool IsValidGL() const { return (backend == PipelineBackend::GL) && (ptrGLShader != nullptr); }
    bool IsValidVK() const { return (backend == PipelineBackend::VK) && (ptrVKPipeline != nullptr); }
    bool IsValid()   const { return IsValidGL() || IsValidVK(); }
};

struct MaterialHandle
{
    class Material* ptr { nullptr };
    bool IsValid() const { return ptr != nullptr; }
};

} // namespace toy
