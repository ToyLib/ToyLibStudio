#pragma once
#include "Engine/Core/Application.h"
#include <memory>
#include <filesystem>

namespace studio::assets {
class AssetDesigner final : public toy::Application
{
public:
    AssetDesigner();
    ~AssetDesigner() override;
    void Open(const std::filesystem::path& game, const std::filesystem::path& logical);
    void Back();
    std::filesystem::path ActiveFile() const;
private:
    const char* GetGameWindowTitle() const override { return "ToyKit Asset Designer"; }
    void InitGame() override;
    void ProcessInput(const toy::InputState&) override;
    toy::SimulationMode GetSimulationMode() const override;
    void UpdateGame(float) override;
    void ShutdownGame() override;
    bool CanClose() override;
    struct Workspace;
    std::unique_ptr<Workspace> workspace;
};
}

namespace game_entry::AssetDesigner {
using Application = studio::assets::AssetDesigner;
inline constexpr int ListPriority = 10;
inline constexpr char DisplayName[] = "Asset Designer";
}
