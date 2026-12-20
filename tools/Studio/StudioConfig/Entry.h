#pragma once
#include "Engine/Core/Application.h"

namespace studio {
// Studio で利用するプロジェクトの設定を読み込み、編集結果を保存する。
class StudioConfig final : public toy::Application
{
public:
    StudioConfig();
    ~StudioConfig() override;
private:
    const char* GetGameWindowTitle() const override { return "ToyLib Studio Config"; }
    void InitGame() override;
    void UpdateGame(float) override {}
    void ShutdownGame() override;
    struct Workspace;
    std::unique_ptr<Workspace> workspace;
};
}

namespace game_entry::StudioConfig {
using Application = studio::StudioConfig;
inline constexpr int ListPriority = 60;
inline constexpr char DisplayName[] = "Studio Config";
}
