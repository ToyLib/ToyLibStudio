#pragma once
#include "KitEvent/EventFilter.h"
#include <string_view>

namespace toy::kit {

struct ProgressUpdate
{
    enum class Operation { Add, Set };
    EventFilter when;
    Operation operation{Operation::Add};
    int value{1};
    bool operator==(const ProgressUpdate&) const = default;
};

using ProgressUpdateRules = std::map<std::string, std::vector<ProgressUpdate>>;

class EventRegistry
{
public:
    EventRegistry();
    void Register(EventDesc definition);
    void RegisterProgressKey(const std::string& key, const std::string& label,
                             const std::vector<ProgressUpdate>& updates = {});
    const auto& ProgressUpdates() const { return mProgressUpdates; }
    const auto& ProgressKeys() const { return mProgressKeys; }
    const EventDesc* Find(std::string_view name) const;
    const EventDesc& Get(std::string_view name) const;
    const auto& Definitions() const { return definitions; }

    // 定義の既定スコープで生成し、発信元・宛先を設定してから Validate する。
    Event Make(std::string_view name, EventPayload payload = {}) const;
    // 発行元・宛先を含めて検証し、そのまま配送できるイベントを返す。
    Event Make(EventEmissionDesc emission, EventSource source = {}, std::uint64_t targetId = 0) const;
    void Validate(const Event& event) const;
    static void ValidateAddress(const Event& event);

private:
    ProgressUpdateRules mProgressUpdates;
    std::map<std::string, std::string> mProgressKeys;
    std::map<std::string, EventDesc, std::less<>> definitions;
};

} // namespace toy::kit
