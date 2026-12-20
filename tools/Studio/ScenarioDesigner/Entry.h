#pragma once

#include "Engine/Core/Application.h"
#include <memory>

namespace scenario_designer {
// シナリオの進行に沿って会話やイベントの並びを編集する。
class ScenarioDesigner final : public toy::Application
{
public:
    ScenarioDesigner();
    ~ScenarioDesigner() override;

private:
    const char* GetGameWindowTitle() const override { return "ToyKit Scenario Designer"; }
    void InitGame() override;
    void UpdateGame(float) override;
    void ShutdownGame() override;
    struct Workspace;
    std::unique_ptr<Workspace> mWorkspace;
};
}

namespace game_entry::ScenarioDesigner {
using Application = scenario_designer::ScenarioDesigner;
inline constexpr int ListPriority = 40;
inline constexpr bool SeparatorBefore = true;
inline constexpr char DisplayName[] = "Scenario Designer";
}
