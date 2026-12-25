#pragma once
#include "KitEvent/EventFilter.h"
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace toy::kit {
// GameFlow.json に保存するシーン遷移図。scenes のキーがシーン ID になる。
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
        // Flow Designer 上のノード位置。ゲーム内の座標とは独立している。
        float x = 0, y = 0;
        std::vector<Route> routes;
        bool operator==(const Node&) const = default;
    };

    std::string initial;
    std::map<std::string, Node> scenes;

    bool operator==(const FlowDefinition&) const = default;
    bool CanAddScene(const std::string& id) const;
    void AddScene(const std::string& id, float x, float y);
    // 流入する遷移も削除する。開始シーンの削除後は保存前に再選択する。
    void RemoveScene(std::string id);

    // 開始シーンと各遷移先が存在し、同じシーン内で条件が重複しないことを確認する。
    // 不正な定義は例外で通知する。ReadFlow と SaveFlow でもこの検査を行う。
    void Validate() const;
};

FlowDefinition ParseFlow(const std::string& json);
std::string FlowJson(const FlowDefinition& flow);
FlowDefinition ReadFlow(const std::filesystem::path& file);
// 新規作成時は original に nullptr を渡す。更新時は外部変更を検出する。
void SaveFlow(const std::filesystem::path& file, const FlowDefinition& flow, const FlowDefinition* original);
}
