#pragma once

#include "Graphics/Effect/PointCloudComponent.h"
#include <filesystem>
#include <type_traits>

namespace toy {

// Binding numbers are the positions in the list supplied to Reset.
struct ComputeStorage
{
    std::span<const std::byte> data;
    uint32_t pointCount{};

    template<class T>
    static ComputeStorage Input(std::span<const T> values)
    {
        static_assert(std::is_trivially_copyable_v<T>);
        return {std::as_bytes(values), 0};
    }
    static ComputeStorage Points(uint32_t count) { return {{}, count}; }
};

// Actor に結び付いた計算シェーダーのバッファと実行要求を管理する。
class ComputeProgramComponent final : public Component
{
public:
    ComputeProgramComponent(Actor* owner, const std::filesystem::path& shader,
                            uint32_t bindingCount, uint32_t constantBytes);
    ~ComputeProgramComponent() override;
    void Reset(std::span<const ComputeStorage> bindings);
    std::weak_ptr<const PointStream> Output(unsigned binding) const;
    void Dispatch(uint32_t groups, std::span<const std::byte> constants);
    void Update(unsigned binding, std::span<const std::byte> bytes);
    void CopyRGBA8(unsigned binding, const std::shared_ptr<class Texture>& target);
    void SampleCounter(unsigned binding, size_t offset, std::weak_ptr<uint32_t> result);
    // Explicit, synchronous mode switch or test snapshot only.
    void Download(std::span<const std::span<std::byte>> destinations);

private:
    struct Impl;
    std::unique_ptr<Impl> m;
};

} // namespace toy
