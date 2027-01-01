#pragma once

#include <cstdint>
#include <memory>

namespace toy::kit {

class Prefab;

//=============================================================================
// TargetHandle
//  対象の寿命を延ばさずに、フレームをまたいで同じ個体を参照する。
//  使用時に Resolve() で本体を取得する。参照が失効すると nullptr を返す。
//=============================================================================
class TargetHandle
{
public:
    TargetHandle() = default;

    // 定義 ID と異なり、再生成された同じ種類の個体には引き継がれない。
    uint64_t InstanceId() const
    {
        auto slot = mSlot.lock();
        return slot ? slot->id : 0;
    }

    // 戻り値を保存せず、使う直前に引き直す。行動可能かどうかは取得後に IsActive() で確認する。
    Prefab* Resolve() const
    {
        auto slot = mSlot.lock();
        return slot ? slot->body : nullptr;
    }

private:
    friend class Prefab;
    struct Slot { Prefab* body; uint64_t id; };
    explicit TargetHandle(const std::shared_ptr<Slot>& slot) : mSlot(slot) {}
    std::weak_ptr<Slot> mSlot;
};

} // namespace toy::kit
