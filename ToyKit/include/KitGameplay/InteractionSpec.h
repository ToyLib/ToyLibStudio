#pragma once

#include <optional>
#include <string>

namespace toy::kit {

// 保存する操作条件。実行用のコールバックや配置個体の状態は持たない。
struct TalkAction
{
    std::string playerRole;
    std::string scenario;
    bool operator==(const TalkAction&) const = default;
};

struct InteractionSpec
{
    bool enabled = false;
    float radius = 2.f;
    std::string prompt;
    bool requireGrounded = false;
    TalkAction talk;
    bool operator==(const InteractionSpec&) const = default;
    void Validate() const;
};

// Phase は基本設定のうち変更する項目だけを指定する。
struct InteractionOverride
{
    bool enabled = true;
    std::string scenario;
    bool operator==(const InteractionOverride&) const = default;
};

std::optional<InteractionSpec> ResolveInteraction(const InteractionSpec& base,
    const InteractionOverride* change, const std::string& targetId);

} // namespace toy::kit
