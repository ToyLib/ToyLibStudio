#pragma once

#include "KitScenario/ScenarioDesc.h"

namespace toy::kit {

// ファイルの並びと配置を保持し、再生時に ID で引ける定義に変換する。
struct ScenarioNode : ScenarioLine
{
    std::string id;
    std::optional<std::array<float, 2>> editorPos;
    bool operator==(const ScenarioNode&) const = default;
};

struct ScenarioDocument
{
    std::string eventID, start;
    std::vector<ScenarioNode> nodes;
    std::optional<ScenarioStaging> staging;
    bool operator==(const ScenarioDocument&) const = default;
    ScenarioDesc Build() const;
    int Find(const std::string& id) const;
    int Add();
    void Rename(int index, const std::string& id);
    void Remove(int index);
    void AddChoice(int index);
    void MoveChoiceUp(int index, int choice);
    void RemoveChoice(int index, int choice);
};

} // namespace toy::kit
