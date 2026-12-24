//======================================================================
// VKSceneRenderTarget.h
//  カラー画像と深度画像を備えたオフスクリーン描画先。
//  描画後のカラー画像は後続のシェーダーから読み取れるレイアウトにする。
//======================================================================
#pragma once

#include "Render/IRenderTarget.h"

#include <vulkan/vulkan.h>
#include <cstdint>

namespace toy {

//==============================================================
// VKSceneRenderTarget
//==============================================================
class VKSceneRenderTarget : public IRenderTarget
{
public:
    explicit VKSceneRenderTarget(VkFormat color = VK_FORMAT_B8G8R8A8_UNORM) : mColorFormat(color) {}
    ~VKSceneRenderTarget() override;

    bool Create(int w, int h) override;
    void Unload() override;

    void Bind() override;   // VKでは no-op（Rendererがcmdを握ってBegin/Endする）
    void Unbind() override; // VKでは no-op

    bool Resize(int w, int h) override;

    //--------------------------------------------------------------------------
    // VK native getters (Renderer側が使う)
    //--------------------------------------------------------------------------
    VkExtent2D GetExtent() const;

    VkFormat   GetColorFormat() const { return mColorFormat; }
    VkFormat   GetDepthFormat() const { return mDepthFormat; }

    VkImageView GetColorView() const { return mColorView; }
    VkImageView GetDepthView() const { return mDepthView; }
    VkImage     GetColorImage() const { return mColorImage; }

    VkImage GetDepthImage() const { return mDepthImage; }

private:
    bool CreateImages();

    bool CreateColorSampler();
    bool CreateWrappedColorTexture();

    bool CreateImage2D(
        int w,
        int h,
        VkFormat format,
        VkImageUsageFlags usage,
        VkImageAspectFlags aspect,
        VkImage& outImage,
        VkDeviceMemory& outMem,
        VkImageView& outView);

    uint32_t FindMemoryType(uint32_t typeBits, VkMemoryPropertyFlags props) const;


private:
    // cached backend handles (from RenderBackendState)
    VkPhysicalDevice mPhysicalDevice { VK_NULL_HANDLE };
    std::weak_ptr<class VKDeviceRetirement> mRetirement;
    VkDevice         mDevice         { VK_NULL_HANDLE };

    // formats
    VkFormat mColorFormat { VK_FORMAT_B8G8R8A8_UNORM };
    VkFormat mDepthFormat { VK_FORMAT_UNDEFINED };

    // Color
    VkImage        mColorImage   { VK_NULL_HANDLE };
    VkDeviceMemory mColorMem     { VK_NULL_HANDLE };
    VkImageView    mColorView    { VK_NULL_HANDLE };
    VkSampler      mColorSampler { VK_NULL_HANDLE };

    // Depth
    VkImage        mDepthImage { VK_NULL_HANDLE };
    VkDeviceMemory mDepthMem   { VK_NULL_HANDLE };
    VkImageView    mDepthView  { VK_NULL_HANDLE };

    // Pass/FB
};

} // namespace toy
