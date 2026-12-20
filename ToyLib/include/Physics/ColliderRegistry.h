#pragma once

#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

namespace toy {
class ColliderComponent;

// 登録単位の弱参照。同一アドレスで再登録しても以前の参照は復活しない。
class ColliderHandle
{
public:
    ColliderHandle() = default;
    ColliderComponent* Resolve() const;
    uint64_t Id() const;

private:
    friend class ColliderRegistry;
    friend class ColliderComponent;
    // Only the registry owns slots. Removing a collider expires its notification link.
    struct Slot { ColliderComponent* collider; uint64_t id; bool& groundDirty; };
    void InvalidateGround() const
    {
        if (auto slot = mSlot.lock()) slot->groundDirty = true;
    }
    explicit ColliderHandle(const std::shared_ptr<Slot>& slot) : mSlot(slot) {}
    std::weak_ptr<Slot> mSlot;
};

class ColliderRegistry
{
public:
    ColliderRegistry() = default;
    ColliderRegistry(const ColliderRegistry&) = delete;
    ColliderRegistry& operator=(const ColliderRegistry&) = delete;

    void Add(ColliderComponent* collider);
    bool Remove(ColliderComponent* collider);
    bool Contains(const ColliderComponent* c) const { return mSlots.contains(c); }
    const std::vector<ColliderComponent*>& GroundItems() const;
    const auto& Items() const { return mItems; }

private:
    mutable bool mGroundDirty = false;
    mutable std::vector<ColliderComponent*> mGroundItems;
    std::vector<ColliderComponent*> mItems;
    std::unordered_map<const ColliderComponent*, std::shared_ptr<ColliderHandle::Slot>> mSlots;
    uint64_t mNextId = 1;
};
} // namespace toy
