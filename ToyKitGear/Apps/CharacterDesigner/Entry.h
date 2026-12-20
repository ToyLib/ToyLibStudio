#pragma once

#include "Engine/Core/Application.h"
#include <filesystem>
#include <memory>
#include <vector>

namespace character_designer {

// キャラクターの外見、行動、状態遷移を編集し、プロジェクトに保存する。
class CharacterDesigner final : public toy::Application
{
public:
    CharacterDesigner();
    ~CharacterDesigner() override;

private:
    const char* GetGameWindowTitle() const override { return "ToyKit Character Designer"; }
    void InitGame() override;
    void ProcessInput(const toy::InputState& input) override;
    toy::SimulationMode GetSimulationMode() const override;
    void UpdateGame(float deltaTime) override;
    void ShutdownGame() override;

    void Open(const std::filesystem::path& game);
    void ShowGameList();

    struct Workspace;
    std::unique_ptr<Workspace> mWorkspace;
    // ゲームを選ぶ画面。開くゲームが1つに決まらないときに使う。
    struct GameList;
    std::unique_ptr<GameList> mGameList;
};

} // namespace character_designer

namespace game_entry::CharacterDesigner {
using Application = character_designer::CharacterDesigner;
inline constexpr int ListPriority = 10;
inline constexpr char DisplayName[] = "Character Designer";
}
