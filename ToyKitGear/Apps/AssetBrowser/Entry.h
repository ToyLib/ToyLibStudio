#pragma once
#include "Common/ToolRequest.h"
#include "Engine/Core/Application.h"
#include <memory>

namespace game_entry::AssetBrowser {
// プロジェクト内のアセットを一覧し、選択したファイルの確認や操作を行う。
class Application final : public toy::Application
{
public:
    explicit Application(studio::ToolRequest request = {});
    ~Application() override;
private:
    studio::ToolRequest launch;
    const char* GetGameWindowTitle() const override { return "ToyKit Asset Browser"; }
    void InitGame() override;
    void UpdateGame(float) override;
    void ShutdownGame() override;
    struct Workspace;
    std::unique_ptr<Workspace> browser;
};
inline constexpr int ListPriority = 55;
inline constexpr bool SeparatorBefore = true;
inline constexpr char DisplayName[] = "Asset Browser";
}
