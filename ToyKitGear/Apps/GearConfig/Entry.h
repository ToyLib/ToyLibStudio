#pragma once
#include "Engine/Core/Application.h"

namespace studio {
// Studio で利用するプロジェクトの設定を読み込み、編集結果を保存する。
class GearConfig final : public toy::Application
{
public:
    GearConfig();
    ~GearConfig() override;
private:
    const char* GetGameWindowTitle() const override { return "ToyKit Gear Config"; }
    void InitGame() override;
    void UpdateGame(float) override {}
    void ShutdownGame() override;
    struct Workspace;
    std::unique_ptr<Workspace> workspace;
};
}

namespace game_entry::GearConfig {
using Application = studio::GearConfig;
inline constexpr int ListPriority = 60;
inline constexpr char DisplayName[] = "Gear Config";
}
