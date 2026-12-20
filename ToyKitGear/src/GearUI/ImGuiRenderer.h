#pragma once

#include <cstdint>

namespace toy { class IRenderer; }

namespace toy { class VKRenderer; }

namespace toy::kit::gear {

// 所有する ImGui コンテキストが選択されている間だけ呼ぶ。
class ImGuiRenderer
{
public:
    bool Initialize(IRenderer& renderer);
    void BeginFrame();
    void Submit();
    void Shutdown();

private:
    VKRenderer* mVulkan = nullptr;
    std::uint64_t mGeneration = 0;
};
} // namespace toy::kit::gear
