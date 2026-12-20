#pragma once
#include "Render/VK/VKDeviceRetirement.h"
#include <string>
#include "Render/VK/VKUploadQueue.h"

struct SDL_Window;

namespace toy
{
// Vulkan の物理デバイス、論理デバイス、キューを初期化し、描画側に提供する。
class VKDeviceContext
{
public:
    static constexpr uint32_t ApiVersion = VK_API_VERSION_1_4;
    VKDeviceContext() = default;
    VKDeviceContext(const VKDeviceContext&) = delete;
    VKDeviceContext& operator=(const VKDeviceContext&) = delete;

    bool Initialize(SDL_Window* window, bool validation, bool gpuAssisted);
    void PublishCommandPool(VkCommandPool pool) const;
    bool WaitIdle() const;
    void Shutdown();

    VkInstance Instance() const { return mInstance; }
    VkSurfaceKHR Surface() const { return mSurface; }
    VkDevice Device() const { return mDevice; }
    VkPhysicalDevice PhysicalDevice() const { return mPhysicalDevice; }
    VkQueue GraphicsQueue() const { return mQueueGraphics; }
    VkQueue PresentQueue() const { return mQueuePresent; }
    uint32_t GraphicsFamily() const { return mQueueFamilyGraphics; }
    uint32_t PresentFamily() const { return mQueueFamilyPresent; }
    const std::string& DeviceName() const { return mDeviceName; }
    VKUploadQueue& Uploads() const { return *mUploads; }
    VKDeviceRetirement* Retirement() const { return mRetirement.get(); }

private:
    bool CreateInstance();
    bool CreateSurface();
    bool PickPhysicalDevice();
    bool CreateDeviceAndQueues();

    SDL_Window* mWindow{};
    bool mEnableValidation{};
    bool mEnableGpuAssistedValidation{};
    std::string mDeviceName;
    std::shared_ptr<VKUploadQueue> mUploads;
    std::shared_ptr<VKDeviceRetirement> mRetirement;
    VkInstance mInstance                     { VK_NULL_HANDLE };
    VkSurfaceKHR mSurface                    { VK_NULL_HANDLE };
    VkDebugUtilsMessengerEXT mDebugMessenger { VK_NULL_HANDLE };
    VkPhysicalDevice mPhysicalDevice { VK_NULL_HANDLE };
    VkDevice mDevice                 { VK_NULL_HANDLE };

    VkQueue mQueueGraphics        { VK_NULL_HANDLE };
    VkQueue mQueuePresent         { VK_NULL_HANDLE };
    uint32_t mQueueFamilyGraphics { UINT32_MAX };
    uint32_t mQueueFamilyPresent  { UINT32_MAX };
};
} // namespace toy
