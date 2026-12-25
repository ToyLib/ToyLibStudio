#pragma once
#include "KitEvent/EventDesc.h"
#include <string_view>

namespace toy::kit {

class EventRegistry
{
public:
    EventRegistry();
    void Register(EventDesc definition);
    const EventDesc* Find(std::string_view name) const;
    const EventDesc& Get(std::string_view name) const;
    const auto& Definitions() const { return definitions; }

    // 定義の既定スコープで生成し、発信元・宛先を設定してから Validate する。
    Event Make(std::string_view name, EventPayload payload = {}) const;
    void Validate(const Event& event) const;
    static void ValidateAddress(const Event& event);

private:
    std::map<std::string, EventDesc, std::less<>> definitions;
};

} // namespace toy::kit
