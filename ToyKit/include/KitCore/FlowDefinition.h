#pragma once
#include "KitEvent/EventFilter.h"
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace toy::kit {
// 実行用のシーン遷移図。scenes のキーがシーン ID になる。
struct FlowDefinition
{
    // 遷移元のシーンで イベント条件を満たすと、target が指すシーンへ移る。
    struct Route
    {
        EventFilter when;
        std::string target;
        bool operator==(const Route&) const = default;
    };
    struct Node
    {
        std::vector<Route> routes;
        bool operator==(const Node&) const = default;
    };

    std::string initial;
    std::map<std::string, Node> scenes;
    bool operator==(const FlowDefinition&) const = default;
    void Validate(const EventRegistry* registry = nullptr) const;
};

// GameFlow.json の編集・保存用。座標は実行用定義に渡さない。
struct FlowDocument
{
    struct Node
    {
        float x = 0, y = 0;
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

FlowDocument ParseFlowDocument(const std::string& json);
FlowDocument ReadFlowDocument(const std::filesystem::path& file);
FlowDefinition ParseFlow(const std::string& json);
std::string FlowJson(const FlowDocument& flow);
FlowDefinition ReadFlow(const std::filesystem::path& file);
// 新規作成時は original に nullptr を渡す。更新時は外部変更を検出する。
void SaveFlow(const std::filesystem::path& file, const FlowDocument& flow, const FlowDocument* original);
}
