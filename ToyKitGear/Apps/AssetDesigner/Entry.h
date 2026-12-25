#pragma once
#include "Common/ToolRequest.h"
#include "Engine/Core/Application.h"
#include <memory>
#include <filesystem>
#include <string_view>

namespace studio::assets {
class AssetDesigner final : public toy::Application
{
public:
    explicit AssetDesigner(studio::ToolRequest request = {});
    ~AssetDesigner() override;
    void Open(const std::filesystem::path& game, const std::filesystem::path& logical);
    void NewAsset(std::string_view folder);
    void Back();
    void Forward();
    enum class Changes { Protect, Discard };
    bool CloseActive(Changes policy = Changes::Protect);
    bool ReloadActive(Changes policy = Changes::Protect);
    bool HasUnsavedChanges() const;
    std::filesystem::path ActiveGame() const;
    std::filesystem::path ActiveFile() const;
private:
    studio::ToolRequest launch;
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
