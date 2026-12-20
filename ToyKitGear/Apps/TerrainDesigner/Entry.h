#pragma once

#include "Engine/Core/Application.h"
#include <memory>

namespace terrain_designer {
// 地形を作成し、形状やマテリアルを確認してプロジェクト用に出力する。
class TerrainDesigner final : public toy::Application
{
public:
    TerrainDesigner();
    ~TerrainDesigner() override;

private:
    const char* GetGameWindowTitle() const override { return "ToyKit Terrain Designer"; }
    void InitGame() override;
    void UpdateGame(float) override;
    void ShutdownGame() override;
    struct Workspace;
    std::unique_ptr<Workspace> mWorkspace;
};
}

namespace game_entry::TerrainDesigner {
using Application = terrain_designer::TerrainDesigner;
inline constexpr int ListPriority = 35;
inline constexpr char DisplayName[] = "Terrain Designer";
}
