// Render/VK/VKTextureGPU.h
#pragma once

#include "Asset/Material/ITextureGPU.h"
#include <vulkan/vulkan.h>
#include <memory>

namespace toy {

//============================================================
// VKTextureGPU
//  ピクセルデータから Vulkan のテクスチャを生成する。
//  CreateShadowMap() と CreateRenderColorRGBA8() では画像を確保しない。
//============================================================
class VKTextureGPU final : public ITextureGPU
{
public:
    VKTextureGPU();
    ~VKTextureGPU() override;

    bool CreateFromPixels(const void* pixels,
                          int width,
                          int height,
                          bool hasAlpha) override;

    void CreateShadowMap(int width, int height) override;
    void CreateRenderColorRGBA8(int w, int h) override;

    // GL の "SetActive" 相当は VK では基本 no-op（descriptor を Bind するので）
    void SetActive(int unit) override;

    void Unload() override;

    // VKRenderer 側から参照するための getter（Texture の public API は増やさない）
    VkImageView GetImageView() const { return mView; }
    VkSampler   GetSampler()  const { return mSampler; }
    VkImage     GetImage()    const { return mImage; }

    bool IsUploadTarget() const { return mOwnsImage && mImage; }
    int GetWidth()  const { return mWidth; }
    int GetHeight() const { return mHeight; }
    
    bool WrapExternalRenderTarget(VkDevice device,
                                  VkImage image,
                                  VkImageView view,
                                  VkSampler sampler,
                                  int width,
                                  int height);
private:
    // Context (non-owning)
    VkPhysicalDevice mPhysicalDevice{VK_NULL_HANDLE};
    std::weak_ptr<class VKUploadQueue> mUploads;
    uint64_t mTicket{};
    std::weak_ptr<class VKDeviceRetirement> mRetirement;
    VkDevice         mDevice{VK_NULL_HANDLE};
    VkQueue          mGraphicsQueue{VK_NULL_HANDLE};
    VkCommandPool    mCommandPool{VK_NULL_HANDLE};

    // Resource
    VkImage        mImage{VK_NULL_HANDLE};
    VkDeviceMemory mMemory{VK_NULL_HANDLE};
    VkImageView    mView{VK_NULL_HANDLE};
    VkSampler      mSampler{VK_NULL_HANDLE};

    int mWidth{};
    int mHeight{};
    
    bool mOwnsImage{true};


private:
    bool CreateImage(int width, int height, VkFormat format,
                     VkImageUsageFlags usage, VkMemoryPropertyFlags memFlags);

    bool CreateImageView(VkFormat format);
    bool CreateSampler();

    bool UploadRGBA8(const void* pixels, int width, int height);

    bool CreateBuffer(VkDeviceSize size, VkBufferUsageFlags usage,
                      VkMemoryPropertyFlags memFlags,
                      VkBuffer& outBuf, VkDeviceMemory& outMem);

    uint32_t FindMemoryType(uint32_t typeBits, VkMemoryPropertyFlags props) const;

};

} // namespace toy
