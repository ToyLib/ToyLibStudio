#pragma once

#include "KitCore/Flow/FlowDefinition.h"

namespace toy::kit {

// GameFlow.json の編集・保存用。座標は実行用定義に渡さない。
struct FlowDocument
{
    struct Node
    {
        float x{}, y{};
        std::vector<FlowDefinition::Route> routes;
        bool operator==(const Node&) const = default;
    };

    std::string initial;
    std::map<std::string, Node> scenes;
    bool operator==(const FlowDocument&) const = default;
    FlowDefinition Build() const;
    void Validate(const EventRegistry* registry = nullptr) const;
    bool CanAddScene(const std::string& id) const;
    void AddScene(const std::string& id, float x, float y);
    // 流入する遷移も削除する。開始シーンの削除後は保存前に再選択する。
    void RemoveScene(std::string id);
};
}
