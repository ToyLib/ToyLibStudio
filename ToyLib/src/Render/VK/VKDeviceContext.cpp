#if defined(__APPLE__) && defined(__arm64__)
#define TOY_KOSMICKRISP_ONLY 1
#else
#define TOY_KOSMICKRISP_ONLY 0
#endif
#include "Utils/Log.h"
#include "Render/VK/VKDeviceContext.h"

#include "Render/VK/VKComputeQueue.h"
#include "Render/RenderBackendState.h"
#include "Render/VK/VKUtil.h"

#include <SDL3/SDL_vulkan.h>
#include <vulkan/vulkan.h>

#include <algorithm>
#include <set>
#include <vector>

namespace toy
{

static const char* kValidationLayers[] = {"VK_LAYER_KHRONOS_validation"};

//--------------------------------------------------------------
// Instance
//--------------------------------------------------------------
bool VKDeviceContext::CreateInstance()
{
    uint32_t loaderVersion = 0;
    if (vkEnumerateInstanceVersion(&loaderVersion) != VK_SUCCESS || loaderVersion < ApiVersion)
    {
        toy::LogError("[VKRenderer] Vulkan 1.4 or newer loader required");
        return false;
    }

    Uint32 sdlExtCount = 0;
    const char* const* sdlExts = SDL_Vulkan_GetInstanceExtensions(&sdlExtCount);
    if (!sdlExts || sdlExtCount == 0)
    {
        toy::LogError("[VKRenderer] SDL_Vulkan_GetInstanceExtensions failed: %s", SDL_GetError());
        return false;
    }

    std::vector<const char*> exts;
    exts.reserve((size_t)sdlExtCount + 8);
    for (Uint32 i = 0; i < sdlExtCount; ++i)
    {
        exts.push_back(sdlExts[i]);
    }

#if !defined(NDEBUG)
    const auto availExts = toy::vkutil::GetInstanceExts();
    const auto availLayers = toy::vkutil::GetInstanceLayers();

    mEnableValidation = mEnableValidation && toy::vkutil::HasLayer(kValidationLayers[0], availLayers);

    // 診断用: GPU-Assisted Validationが使えれば、シェーダ内のSSBO/バッファ
    //   範囲外アクセスをクラッシュ前に検知できる（AMD device lost原因の切り分け用）。
    //   robustBufferAccessだけでは検知できないケースがあるため追加する。
    if (mEnableValidation)
    {
        if (toy::vkutil::HasInstanceExt(VK_EXT_DEBUG_UTILS_EXTENSION_NAME, availExts))
        {
            exts.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        }

        // VK_EXT_validation_featuresはローダー本体ではなく
        //   VK_LAYER_KHRONOS_validationレイヤーが提供する拡張なので、
        //   vkEnumerateInstanceExtensionProperties(nullptr, ...)（=availExts）には
        //   出てこない。レイヤー名を指定して問い合わせる必要がある。
        uint32_t layerExtCount = 0;
        vkEnumerateInstanceExtensionProperties(kValidationLayers[0], &layerExtCount, nullptr);
        std::vector<VkExtensionProperties> layerExts(layerExtCount);
        if (layerExtCount)
        {
            vkEnumerateInstanceExtensionProperties(kValidationLayers[0], &layerExtCount, layerExts.data());
        }

        // mEnableGpuAssistedValidationはRenderer_Settings.jsonの
        //   "validation.gpu_assisted"で指定されたユーザーの希望値（既定false）。
        //   実際に対応していない環境なら&&でfalseに落とす。
        mEnableGpuAssistedValidation = mEnableGpuAssistedValidation &&
            toy::vkutil::HasInstanceExt(VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME, layerExts);
        if (mEnableGpuAssistedValidation)
        {
            exts.push_back(VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME);
        }
    }
    else
    {
        mEnableGpuAssistedValidation = false;
    }
#else
    mEnableValidation = false;
    mEnableGpuAssistedValidation = false;
#endif

    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = SDL_GetWindowTitle(mWindow);
    appInfo.applicationVersion = VK_MAKE_VERSION(0, 1, 0);
    appInfo.pEngineName = "ToyLib";
    appInfo.engineVersion = VK_MAKE_VERSION(0, 1, 0);
    appInfo.apiVersion = ApiVersion;

    VkInstanceCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ici.pApplicationInfo = &appInfo;
    ici.enabledExtensionCount = (uint32_t)exts.size();
    ici.ppEnabledExtensionNames = exts.data();

    std::vector<const char*> layers;
    VkDebugUtilsMessengerCreateInfoEXT dbgCI{};
    VkValidationFeatureEnableEXT gpuAvFeatures[] = {VK_VALIDATION_FEATURE_ENABLE_GPU_ASSISTED_EXT};
    VkValidationFeaturesEXT validationFeatures{};
#if !defined(NDEBUG)
    if (mEnableValidation)
    {
        layers.push_back(kValidationLayers[0]);
        ici.enabledLayerCount = (uint32_t)layers.size();
        ici.ppEnabledLayerNames = layers.data();

        dbgCI.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
        dbgCI.messageSeverity =
            VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        dbgCI.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                            VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                            VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
        dbgCI.pfnUserCallback = toy::vkutil::DebugCallback;

        if (mEnableGpuAssistedValidation)
        {
            validationFeatures.sType = VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT;
            validationFeatures.enabledValidationFeatureCount = 1;
            validationFeatures.pEnabledValidationFeatures = gpuAvFeatures;
            validationFeatures.pNext = &dbgCI;

            ici.pNext = &validationFeatures;
        }
        else
        {
            ici.pNext = &dbgCI;
        }
    }
#endif

    VkResult vr = vkCreateInstance(&ici, nullptr, &mInstance);
    if (vr != VK_SUCCESS || mInstance == VK_NULL_HANDLE)
    {
        mInstance = VK_NULL_HANDLE;
        toy::LogError("[VKRenderer] vkCreateInstance failed: %d", static_cast<int>(vr));
        return false;
    }

#if !defined(NDEBUG)
    if (mEnableValidation)
    {
        toy::vkutil::CreateDebugUtilsMessengerEXT(mInstance, &dbgCI, &mDebugMessenger);
    }
#endif

    return true;
}

bool VKDeviceContext::CreateSurface()
{
    if (!SDL_Vulkan_CreateSurface(mWindow, mInstance, nullptr, &mSurface))
    {
        mSurface = VK_NULL_HANDLE;
        toy::LogError("[VKRenderer] SDL_Vulkan_CreateSurface failed: %s", SDL_GetError());
        return false;
    }
    return true;
}

// 必要な機能とキューを持ち、現在のサーフェスに表示できる物理デバイスを選ぶ。
bool VKDeviceContext::PickPhysicalDevice()
{
    uint32_t count = 0;
    VkResult vr = vkEnumeratePhysicalDevices(mInstance, &count, nullptr);
    if (vr != VK_SUCCESS || count == 0)
    {
        toy::LogError("[VKRenderer] No Vulkan physical devices. vr=%d", static_cast<int>(vr));
        return false;
    }

    std::vector<VkPhysicalDevice> devs(count);
    vr = vkEnumeratePhysicalDevices(mInstance, &count, devs.data());
    if (vr != VK_SUCCESS)
    {
        toy::LogError("[VKRenderer] vkEnumeratePhysicalDevices(list) failed. vr=%d", static_cast<int>(vr));
        return false;
    }

    for (auto dev : devs)
    {
#if TOY_KOSMICKRISP_ONLY
        // KosmicKrisp と MoltenVK は同じ GPU 名で列挙されるため、ドライバー ID で選ぶ。
        VkPhysicalDeviceDriverProperties driver{};
        driver.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES;
        VkPhysicalDeviceProperties2 properties{};
        properties.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
        properties.pNext = &driver;
        vkGetPhysicalDeviceProperties2(dev, &properties);
        if (driver.driverID != VK_DRIVER_ID_MESA_KOSMICKRISP)
        {
            continue;
        }
#endif
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(dev, &props);
        if (props.apiVersion < ApiVersion)
        {
            toy::LogError("[VKRenderer] %s requires a Vulkan 1.4 driver", props.deviceName);
            continue;
        }

        VkPhysicalDeviceVulkan14Properties limits14{};
        limits14.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_4_PROPERTIES;
        VkPhysicalDeviceProperties2 limits{};
        limits.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
        limits.pNext = &limits14;
        vkGetPhysicalDeviceProperties2(dev, &limits);

        VkPhysicalDeviceVulkan14Features available14{};
        available14.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_4_FEATURES;
        VkPhysicalDeviceVulkan13Features available{};
        available.pNext = &available14;
        available.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
        VkPhysicalDeviceFeatures2 features{};
        features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
        features.pNext = &available;
        vkGetPhysicalDeviceFeatures2(dev, &features);
        if (!available14.pushDescriptor || limits14.maxPushDescriptors < MaxComputeBindings)
        {
            toy::LogError("[VKRenderer] %s has insufficient push descriptor support", props.deviceName);
            continue;
        }
        if (!available.dynamicRendering || !available.synchronization2 ||
            !available.shaderDemoteToHelperInvocation || !available.maintenance4)
        {
            toy::LogError("[VKRenderer] %s requires dynamicRendering, synchronization2, shaderDemoteToHelperInvocation and maintenance4", props.deviceName);
            continue;
        }

        const auto q = toy::vkutil::FindQueueFamilies(dev, mSurface);
        if (!q.IsComplete())
        {
            continue;
        }

        const auto de = toy::vkutil::GetDeviceExts(dev);
        if (!toy::vkutil::HasDeviceExt(VK_KHR_SWAPCHAIN_EXTENSION_NAME, de))
        {
            continue;
        }

        const auto sc = toy::vkutil::QuerySwapchainSupport(dev, mSurface);
        if (sc.formats.empty() || sc.presentModes.empty())
        {
            continue;
        }

        mPhysicalDevice = dev;
        mQueueFamilyGraphics = q.graphics.value();
        mQueueFamilyPresent = q.present.value();


        toy::Log("[VKRenderer] GPU: %s (Vulkan 1.4, dynamicRendering + synchronization2)", props.deviceName);
#if TOY_KOSMICKRISP_ONLY
        toy::Log("[VKRenderer] Driver: %s (%s)", driver.driverName, driver.driverInfo);
#endif
        mDeviceName = props.deviceName;

        return true;
    }

#if TOY_KOSMICKRISP_ONLY
    toy::LogError("[VKRenderer] No suitable KosmicKrisp device. Check Mesa and VK_DRIVER_FILES.");
#else
    toy::LogError("[VKRenderer] No suitable GPU found.");
#endif
    return false;
}

// 選択済みのキューファミリーを使って論理デバイスを作り、描画と表示に使うキューを取得する。
bool VKDeviceContext::CreateDeviceAndQueues()
{
    if (mPhysicalDevice == VK_NULL_HANDLE)
    {
        toy::LogError("[VKRenderer] CreateDeviceAndQueues failed: physical device is null");
        return false;
    }

    if (mQueueFamilyGraphics == UINT32_MAX || mQueueFamilyPresent == UINT32_MAX)
    {
        toy::LogError("[VKRenderer] CreateDeviceAndQueues failed: invalid queue family (graphics=%u, present=%u)",
                      mQueueFamilyGraphics, mQueueFamilyPresent);
        return false;
    }

    std::set<uint32_t> uniqueFamilies = {mQueueFamilyGraphics, mQueueFamilyPresent};

    const float prio = 1.0f;
    std::vector<VkDeviceQueueCreateInfo> qcis;
    qcis.reserve(uniqueFamilies.size());

    for (uint32_t fam : uniqueFamilies)
    {
        VkDeviceQueueCreateInfo qci{};
        qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        qci.queueFamilyIndex = fam;
        qci.queueCount = 1;
        qci.pQueuePriorities = &prio;
        qcis.push_back(qci);
    }

    // Skinned palette(set=2)はボーンindexの範囲外アクセスがあると本来UB。
    // robustBufferAccessを有効化しておくと、そのUBがGPUハング(特にAMD)ではなく
    // 単なるゼロ読みに丸められるため、ボーンパレットが大きいモデルでの
    // まれなフリーズに対する保険になる。
    VkPhysicalDeviceFeatures supported{};
    vkGetPhysicalDeviceFeatures(mPhysicalDevice, &supported);

    VkPhysicalDeviceFeatures features{};
    features.robustBufferAccess = supported.robustBufferAccess;

    // GPU-Assisted Validationがバッファ範囲外アクセスを検出するには
    // ストア/アトミック系のシェーダfeatureが要る。診断目的なので対応していれば有効化する。
    if (mEnableGpuAssistedValidation)
    {
        features.vertexPipelineStoresAndAtomics = supported.vertexPipelineStoresAndAtomics;
        features.fragmentStoresAndAtomics = supported.fragmentStoresAndAtomics;
    }

    VkPhysicalDeviceVulkan14Features core14{};
    core14.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_4_FEATURES;
    core14.pushDescriptor = VK_TRUE;
    VkPhysicalDeviceVulkan13Features core13{};
    core13.pNext = &core14;
    core13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
    core13.dynamicRendering = VK_TRUE;
    core13.synchronization2 = VK_TRUE;
    // SPIR-V 1.6 compilers can lower discard to OpDemoteToHelperInvocation
    // and express compute workgroup sizes with LocalSizeId.
    core13.shaderDemoteToHelperInvocation = VK_TRUE;
    core13.maintenance4 = VK_TRUE;

    constexpr const char* swapchainExtension = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
    VkDeviceCreateInfo dci{};
    dci.pNext = &core13;
    dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    dci.queueCreateInfoCount = static_cast<uint32_t>(qcis.size());
    dci.pQueueCreateInfos = qcis.data();
    dci.enabledExtensionCount = 1;
    dci.ppEnabledExtensionNames = &swapchainExtension;
    dci.pEnabledFeatures = &features;

    // VkDeviceCreateInfo::enabledLayerCountはVulkan 1.0時代の名残で、
    //   現在は必ず0でなければならない（インスタンスレイヤーが自動的に
    //   デバイスにも適用されるため）。以前ここでkValidationLayersを
    //   デバイス側にも設定していたが、Validation Layer自体から
    //   「Device Layers have never worked since Vulkan 1.0」と
    //   VUID違反として指摘された。

    VkResult vr = vkCreateDevice(mPhysicalDevice, &dci, nullptr, &mDevice);
    if (vr != VK_SUCCESS || mDevice == VK_NULL_HANDLE)
    {
        toy::LogError("[VKRenderer] vkCreateDevice failed: %d", static_cast<int>(vr));
        mDevice = VK_NULL_HANDLE;
        return false;
    }

    vkGetDeviceQueue(mDevice, mQueueFamilyGraphics, 0, &mQueueGraphics);
    vkGetDeviceQueue(mDevice, mQueueFamilyPresent, 0, &mQueuePresent);

    if (mQueueGraphics == VK_NULL_HANDLE || mQueuePresent == VK_NULL_HANDLE)
    {
        toy::LogError("[VKRenderer] CreateDeviceAndQueues failed: device queues are null");

        vkDestroyDevice(mDevice, nullptr);
        mDevice = VK_NULL_HANDLE;
        mQueueGraphics = VK_NULL_HANDLE;
        mQueuePresent = VK_NULL_HANDLE;
        return false;
    }

    return true;
}

bool VKDeviceContext::Initialize(SDL_Window* window, bool validation, bool gpuAssisted)
{
    if (!window || mInstance)
    {
        return false;
    }
    mWindow = window;
    mEnableValidation = validation;
    mEnableGpuAssistedValidation = gpuAssisted;
    if (!CreateInstance() || !CreateSurface() || !PickPhysicalDevice() || !CreateDeviceAndQueues())
    {
        Shutdown();
        return false;
    }
    mRetirement = std::make_shared<VKDeviceRetirement>(mDevice);
    auto& backend = RenderBackendState::Get();
    mUploads = std::make_shared<VKUploadQueue>(mPhysicalDevice, mDevice);
    backend.SetVKUploads(mUploads);
    backend.SetVKRetirement(mRetirement);
    backend.SetVKPhysicalDevice(mPhysicalDevice);
    backend.SetVKDevice(mDevice);
    backend.SetVKGraphicsQueue(mQueueGraphics);
    return true;
}

void VKDeviceContext::PublishCommandPool(VkCommandPool pool) const
{
    if (mDevice)
    {
        RenderBackendState::Get().SetVKCommandPool(pool);
    }
}

bool VKDeviceContext::WaitIdle() const
{
    if (!mDevice)
    {
        return true;
    }
    if (vkDeviceWaitIdle(mDevice) != VK_SUCCESS)
    {
        return false;
    }
    mRetirement->DeviceIdle();
    return true;
}

// Called after the renderer has waited and released all device children.
void VKDeviceContext::Shutdown()
{
    if (mDevice)
    {
        if (mRetirement)
        {
            RenderBackendState::Get().SetVKUploads({});
            mUploads->Shutdown();
            mUploads.reset();
            mRetirement->Shutdown();
#ifndef NDEBUG
            const auto& stats = mRetirement->Stats();
            toy::Log("[VK] retirement registered=%llu released=%llu peak=%zu pending=%zu",
                     static_cast<unsigned long long>(stats.Registered()),
                     static_cast<unsigned long long>(stats.Released()), stats.Peak(), stats.Pending());
#endif
            auto& backend = RenderBackendState::Get();
            backend.SetVKRetirement({});
            backend.SetVKCommandPool(nullptr);
            backend.SetVKGraphicsQueue(nullptr);
            backend.SetVKDevice(nullptr);
            backend.SetVKPhysicalDevice(nullptr);
            mRetirement.reset();
        }
        vkDestroyDevice(mDevice, nullptr);
        mDevice = VK_NULL_HANDLE;
    }

    if (mInstance && mSurface)
    {
        vkDestroySurfaceKHR(mInstance, mSurface, nullptr);
        mSurface = VK_NULL_HANDLE;
    }

    if (mEnableValidation && mDebugMessenger && mInstance)
    {
        toy::vkutil::DestroyDebugUtilsMessengerEXT(mInstance, mDebugMessenger);
        mDebugMessenger = VK_NULL_HANDLE;
    }

    if (mInstance)
    {
        vkDestroyInstance(mInstance, nullptr);
        mInstance = VK_NULL_HANDLE;
    }

    mPhysicalDevice = VK_NULL_HANDLE;
    mQueueGraphics = VK_NULL_HANDLE;
    mQueuePresent = VK_NULL_HANDLE;
    mQueueFamilyGraphics = UINT32_MAX;
    mQueueFamilyPresent = UINT32_MAX;

    mWindow = nullptr;
    mDeviceName.clear();
}
} // namespace toy
