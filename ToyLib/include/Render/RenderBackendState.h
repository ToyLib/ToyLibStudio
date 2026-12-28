// RenderBackendState.h
#pragma once
#include <cstdint>
#include <memory>
#include <string_view>

namespace toy {

class VKDeviceRetirement;
class VKUploadQueue;


enum class RenderBackendType : uint8_t
{
    Unknown = 0,
    OpenGL,
    Vulkan
};

inline constexpr bool OpenGLEnabled = TOY_ENABLE_OPENGL != 0;

inline constexpr RenderBackendType AvailableBackend(RenderBackendType requested)
{
    return !OpenGLEnabled && requested == RenderBackendType::OpenGL
        ? RenderBackendType::Vulkan : requested;
}

inline RenderBackendType ParseRenderBackend(std::string_view name)
{
    return !OpenGLEnabled || name == "VK" || name == "Vulkan" || name == "VULKAN"
        ? RenderBackendType::Vulkan : RenderBackendType::OpenGL;
}

// 選択された描画 API を共有する。描画リソースの生成時に対応する実装を選ぶために参照する。
class RenderBackendState
{
public:
    static RenderBackendState& Get()
    {
        static RenderBackendState s;
        return s;
    }

    //==============================================================
    // Query
    //==============================================================

    RenderBackendType Type() const { return mType; }

    bool IsGL() const { return mType == RenderBackendType::OpenGL; }
    bool IsVK() const { return mType == RenderBackendType::Vulkan; }

    //==============================================================
    // Backend selection (Application only)
    //==============================================================

    void Set(RenderBackendType t) { mType = AvailableBackend(t); }

    //==============================================================
    // Vulkan Context (set by VKRenderer::Initialize)
    //==============================================================

    // --- Physical Device ---
    void SetVKPhysicalDevice(void* phys) { mVKPhysicalDevice = phys; }
    void* GetVKPhysicalDevice() const { return mVKPhysicalDevice; }

    // --- Logical Device ---
    void SetVKDevice(void* device) { mVKDevice = device; }
    void* GetVKDevice() const { return mVKDevice; }

    // --- Graphics Queue ---
    void SetVKGraphicsQueue(void* queue) { mVKGraphicsQueue = queue; }
    void* GetVKGraphicsQueue() const { return mVKGraphicsQueue; }

    // --- Command Pool ---
    void SetVKCommandPool(void* pool) { mVKCommandPool = pool; }
    void* GetVKCommandPool() const { return mVKCommandPool; }

    //==============================================================
    // A resource retains a weak reference to the device generation that created it.
    void SetVKUploads(std::weak_ptr<VKUploadQueue> queue) { mUploads = queue; }
    std::weak_ptr<VKUploadQueue> GetVKUploads() const { return mUploads; }
    void SetVKRetirement(std::weak_ptr<VKDeviceRetirement> owner) { mRetirement = owner; }
    std::weak_ptr<VKDeviceRetirement> GetVKRetirement() const { return mRetirement; }

private:
    RenderBackendType mType{RenderBackendType::Unknown};

    // Vulkan handles (opaque to avoid including vulkan.h here)
    void* mVKPhysicalDevice{}; // VkPhysicalDevice
    void* mVKDevice{}; // VkDevice
    void* mVKGraphicsQueue{}; // VkQueue
    void* mVKCommandPool{}; // VkCommandPool

    std::weak_ptr<VKUploadQueue> mUploads;
    std::weak_ptr<VKDeviceRetirement> mRetirement;
};

} // namespace toy
