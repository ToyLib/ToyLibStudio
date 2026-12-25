#pragma once

#include "Engine/Core/Application.h"
#include <memory>

namespace flow_designer {
// シーン遷移、フェーズ、会話を共通のプロジェクトで編集する。
class FlowDesigner final : public toy::Application
{
public:
    FlowDesigner();
    ~FlowDesigner() override;

private:
    const char* GetGameWindowTitle() const override { return "ToyKit Game Flow Designer"; }
    void InitGame() override;
    void UpdateGame(float) override;
    void ShutdownGame() override;
    struct Session;
    std::unique_ptr<Session> mSession;
};
}

namespace game_entry::FlowDesigner {
using Application = flow_designer::FlowDesigner;
inline constexpr int ListPriority = 40;
inline constexpr bool SeparatorBefore = true;
inline constexpr char DisplayName[] = "Game Flow Designer";
}
