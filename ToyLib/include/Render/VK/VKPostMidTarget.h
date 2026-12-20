//======================================================================
// VKPostMidTarget.h
//  2 段のポスト処理で、最初の出力を次の入力として渡すためのカラー専用描画先。
//  深度画像は持たず、描画後はシェーダーから読み取れるレイアウトにする。
//  リサイズ時はサンプラーを再利用し、画像とビューを作り直す。
//======================================================================
#pragma once

#include "Render/IRenderTarget.h"

#include <vulkan/vulkan.h>
#include <cstdint>

namespace toy {

// 連続するポストエフェクトの間で、前段の出力を次段の入力にする中間描画先。
class VKPostMidTarget : public IRenderTarget
{
public:
    ~VKPostMidTarget() override;

    bool Create(int w, int h) override;
    void Unload() override;

    void Bind() override;   // VKでは no-op(RendererがcmdでBegin/Endする)
    void Unbind() override; // VKでは no-op

    bool Resize(int w, int h) override;

    VkExtent2D    GetExtent() const;
    VkImage GetColorImage() const { return mColorImage; }
    VkImageView GetColorView() const { return mColorView; }
    VkFormat GetColorFormat() const { return mColorFormat; }

private:
    bool CreateImage();
    bool CreateColorSampler();
    bool CreateWrappedColorTexture();

    void DestroySizedResources();

    uint32_t FindMemoryType(uint32_t typeBits, VkMemoryPropertyFlags props) const;

private:
    VkPhysicalDevice mPhysicalDevice { VK_NULL_HANDLE };
    std::weak_ptr<class VKDeviceRetirement> mRetirement;
    VkDevice         mDevice         { VK_NULL_HANDLE };

    VkFormat mColorFormat { VK_FORMAT_B8G8R8A8_UNORM };

    // Color (サイズ依存、リサイズ毎に作り直す)
    VkImage        mColorImage   { VK_NULL_HANDLE };
    VkDeviceMemory mColorMem     { VK_NULL_HANDLE };
    VkImageView    mColorView    { VK_NULL_HANDLE };

    // サイズに依存しないので使い回す
    VkSampler      mColorSampler { VK_NULL_HANDLE };
};

} // namespace toy
