// Render/VK/VKUtil.h
#pragma once

#include <vulkan/vulkan.h>

#include <vector>
#include <string>
#include <cstdint>
#include <optional>

namespace toy::vkutil
{
    // ----------------------------------------------------------
    // シェーダーモジュール作成用のバイナリ読み込み
    // ----------------------------------------------------------
    bool ReadFileBinary(const std::string& path, std::vector<uint8_t>& out);

    // ----------------------------------------------------------
    // Dynamic rendering and queue submission
    // ----------------------------------------------------------
    struct ColorTarget
    {
        VkImage image;
        VkImageView view;
        VkExtent2D extent;
        VkImage depth = VK_NULL_HANDLE;
        VkImageView depthView = VK_NULL_HANDLE;
        VkFormat depthFormat = VK_FORMAT_UNDEFINED;
    };

    void CmdMemoryBarrier(VkCommandBuffer cmd,
                          VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess,
                          VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess);
    void BeginColorRendering(VkCommandBuffer cmd, const ColorTarget& target, VkClearColorValue clear);
    void EndColorRendering(VkCommandBuffer cmd, VkImage image, bool present);
    VkResult SubmitCommands(VkQueue queue, VkCommandBuffer cmd, VkFence fence,
                            VkSemaphore wait = VK_NULL_HANDLE, VkSemaphore signal = VK_NULL_HANDLE);
    VkCommandBuffer BeginOneTime(VkDevice device, VkCommandPool pool);
    VkResult FinishOneTime(VkDevice device, VkCommandPool pool, VkQueue queue, VkCommandBuffer cmd);
    bool PrepareSampledImage(VkDevice device, VkCommandPool pool, VkQueue queue, VkImage image);
    VkShaderModule CreateShaderModule(VkDevice device, const std::vector<uint8_t>& code);

    // ----------------------------------------------------------
    // Instance / Device capability helpers
    // ----------------------------------------------------------
    std::vector<VkLayerProperties>     GetInstanceLayers();
    std::vector<VkExtensionProperties> GetInstanceExts();
    std::vector<VkExtensionProperties> GetDeviceExts(VkPhysicalDevice gpu);

    bool HasLayer(const char* name, const std::vector<VkLayerProperties>& layers);
    bool HasInstanceExt(const char* name, const std::vector<VkExtensionProperties>& exts);
    bool HasDeviceExt(const char* name, const std::vector<VkExtensionProperties>& exts);

    // ----------------------------------------------------------
    // Queue families
    // ----------------------------------------------------------
    struct QueueFamilyIndices
    {
        std::optional<uint32_t> graphics;
        std::optional<uint32_t> present;

        bool IsComplete() const
        {
            return graphics.has_value() && present.has_value();
        }
    };

    QueueFamilyIndices FindQueueFamilies(VkPhysicalDevice gpu, VkSurfaceKHR surface);

    // ----------------------------------------------------------
    // Swapchain support
    // ----------------------------------------------------------
    struct SwapchainSupport
    {
        VkSurfaceCapabilitiesKHR        caps{};
        std::vector<VkSurfaceFormatKHR> formats;
        std::vector<VkPresentModeKHR>   presentModes;
    };

    SwapchainSupport   QuerySwapchainSupport(VkPhysicalDevice gpu, VkSurfaceKHR surface);
    VkSurfaceFormatKHR ChooseSurfaceFormat(const std::vector<VkSurfaceFormatKHR>& formats);
    VkPresentModeKHR   ChoosePresentMode(const std::vector<VkPresentModeKHR>& modes, bool vsync);
    VkExtent2D         ChooseExtent(const VkSurfaceCapabilitiesKHR& caps, int pixelW, int pixelH);

    // ----------------------------------------------------------
    // Memory
    // ----------------------------------------------------------
    uint32_t FindMemoryType(VkPhysicalDevice phys,
                            uint32_t typeBits,
                            VkMemoryPropertyFlags required);

    // ----------------------------------------------------------
    // Buffer (最短：HostVisible)
    // ----------------------------------------------------------
    bool CreateBuffer_HostVisible(VkPhysicalDevice phys,
                                  VkDevice device,
                                  VkDeviceSize sizeBytes,
                                  VkBufferUsageFlags usage,
                                  VkBuffer& outBuf,
                                  VkDeviceMemory& outMem);

    // ----------------------------------------------------------
    // Image
    // ----------------------------------------------------------
    bool CreateImage2D(VkPhysicalDevice phys,
                       VkDevice device,
                       uint32_t w,
                       uint32_t h,
                       VkFormat format,
                       VkImageTiling tiling,
                       VkImageUsageFlags usage,
                       VkMemoryPropertyFlags memProps,
                       VkImage& outImg,
                       VkDeviceMemory& outMem,
                       VkImageLayout initialLayout);

    VkImageView CreateImageView2D(VkDevice device,
                                  VkImage img,
                                  VkFormat format,
                                  VkImageAspectFlags aspect);

    // ----------------------------------------------------------
    // Barrier
    // ----------------------------------------------------------
    void CmdTransitionImageLayout(VkCommandBuffer cmd,
                                  VkImage img,
                                  VkImageAspectFlags aspect,
                                  VkImageLayout oldLayout,
                                  VkImageLayout newLayout,
                                  VkPipelineStageFlags2 srcStage,
                                  VkPipelineStageFlags2 dstStage,
                                  VkAccessFlags2 srcAccess,
                                  VkAccessFlags2 dstAccess);

    // ----------------------------------------------------------
    // Debug messenger
    // ----------------------------------------------------------
    VKAPI_ATTR VkBool32 VKAPI_CALL DebugCallback(
        VkDebugUtilsMessageSeverityFlagBitsEXT severity,
        VkDebugUtilsMessageTypeFlagsEXT type,
        const VkDebugUtilsMessengerCallbackDataEXT* cb,
        void* userData);

    VkResult CreateDebugUtilsMessengerEXT(
        VkInstance instance,
        const VkDebugUtilsMessengerCreateInfoEXT* createInfo,
        VkDebugUtilsMessengerEXT* out);

    void DestroyDebugUtilsMessengerEXT(
        VkInstance instance,
        VkDebugUtilsMessengerEXT messenger);

    // ----------------------------------------------------------
    // Buffer: device-local (staging expected)
    // ----------------------------------------------------------
    bool CreateBuffer_DeviceLocal(VkPhysicalDevice phys,
                                  VkDevice device,
                                  VkDeviceSize sizeBytes,
                                  VkBufferUsageFlags usage,
                                  VkBuffer& outBuf,
                                  VkDeviceMemory& outMem);

    void CmdCopyBuffer(VkCommandBuffer cmd,
                       VkBuffer src,
                       VkBuffer dst,
                       VkDeviceSize sizeBytes);

    // PostEffect (set 0) と BaseMap (set 1) はどちらも binding 0 に画像を 1 枚指定する。
    inline void CmdPushSampledImage(VkCommandBuffer cmd, VkPipelineLayout layout, uint32_t setIndex,
                                    const VkDescriptorImageInfo& image)
    {
        VkWriteDescriptorSet write{};
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstBinding = 0;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.pImageInfo = &image;
        vkCmdPushDescriptorSet(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, setIndex, 1, &write);
    }

    // 指定した binding にユニフォームバッファの参照範囲を設定する。
    void WriteDesc_UBO(
        VkDevice device,
        VkDescriptorSet set,
        uint32_t binding,
        VkBuffer buffer,
        VkDeviceSize range,
        VkDeviceSize offset = 0);

    // Depth format selection
    VkFormat ChooseDepthFormat(VkPhysicalDevice phys);
    bool HasStencilComponent(VkFormat format);

} // namespace toy::vkutil
