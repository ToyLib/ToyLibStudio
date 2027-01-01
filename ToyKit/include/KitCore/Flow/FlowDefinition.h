#pragma once
#include "KitEvent/EventFilter.h"
#include <map>
#include <string>
#include <vector>

namespace toy::kit {
// 実行用のシーン遷移図。scenes のキーがシーン ID になる。
struct FlowDefinition
{
    // イベントごとに routes を定義順に評価し、最初に条件を満たした経路の target へ遷移を要求する。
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
}
