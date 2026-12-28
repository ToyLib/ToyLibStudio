#pragma once
#include <cstdint>
#include <unordered_map>

namespace toy {
class CameraComponent;

struct CameraHandle
{
    std::uint64_t id{};
};

// 所有者は Actor。アドレスが再利用されても古い ID は解決しない。
class CameraRegistry
{
public:
    CameraHandle Add(CameraComponent& camera);
    void Remove(CameraHandle handle) { mEntries.erase(handle.id); }
    CameraComponent* Resolve(CameraHandle handle) const
    {
        const auto it = mEntries.find(handle.id);
        return it == mEntries.end() ? nullptr : it->second;
    }
    std::size_t Count() const { return mEntries.size(); }

private:
    std::unordered_map<std::uint64_t, CameraComponent*> mEntries;
};
} // namespace toy
