#pragma once

#include "KitEvent/StandardEvents.h"
#include <string>

namespace toy::kit {

enum class InteractionKind { Talk, Collect };

// 保存する操作条件。実行用のコールバックや配置個体の状態は持たない。
struct InteractionSpec
{
    bool enabled = false;
    float radius = 2.f;
    std::string prompt;
    bool requireGrounded = false;
    std::string signal = Events::Interaction::Activated;
    std::string itemId;
    static InteractionSpec Create(InteractionKind kind, std::string prompt, std::string itemId = {});
    bool IsCollect() const { return signal == Events::Item::Collected; }
    bool operator==(const InteractionSpec&) const = default;
    void Validate() const;
    void ValidateCollect() const;
};

} // namespace toy::kit
