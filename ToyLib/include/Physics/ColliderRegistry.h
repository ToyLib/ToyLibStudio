#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <unordered_map>
#include <vector>

class Vector3;

namespace toy {
class ColliderComponent;
class ColliderRegistry;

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
    struct Cells
    {
        int left = 0, right = -1, nearZ = 0, farZ = -1;
        bool global = false;
        bool operator==(const Cells&) const = default;
    };
    struct Slot
    {
        ColliderComponent* collider;
        uint64_t id;
        ColliderRegistry& registry;
        Cells cells{};
    };
    void RefreshGround() const;
    explicit ColliderHandle(const std::shared_ptr<Slot>& slot) : mSlot(slot) {}
    std::weak_ptr<Slot> mSlot;
};

// 衝突判定と空間検索で参照するコライダーの登録と解除を一元管理する。
class ColliderRegistry
{
public:
    ColliderRegistry() = default;
    ColliderRegistry(const ColliderRegistry&) = delete;
    ColliderRegistry& operator=(const ColliderRegistry&) = delete;

    void Add(ColliderComponent* collider);
    bool Remove(ColliderComponent* collider);
    bool Contains(const ColliderComponent* c) const { return mSlots.contains(c); }
    const auto& Items() const { return mItems; }

private:
    friend class ColliderHandle;
    friend class GroundQueries;
    using Slot = ColliderHandle::Slot;
    using Cells = ColliderHandle::Cells;
    void RefreshGround(Slot& slot);
    void SetCells(Slot& slot, Cells cells);
    using Bucket = std::vector<Slot*>;
    std::span<Slot* const> GroundCandidates(std::span<const Vector3> points, Bucket& scratch) const;
    std::unordered_map<uint64_t, Bucket> mFloorCells;
    Bucket mLargeFloors;
    std::vector<ColliderComponent*> mItems;
    std::unordered_map<const ColliderComponent*, std::shared_ptr<ColliderHandle::Slot>> mSlots;
    uint64_t mNextId = 1;
};
} // namespace toy
