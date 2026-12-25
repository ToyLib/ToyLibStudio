#pragma once
#include "Engine/Core/Application.h"
#include <memory>

namespace game_entry::AssetBrowser {
// プロジェクト内のアセットを一覧し、選択したファイルの確認や操作を行う。
class Application final : public toy::Application
{
public:
    Application();
    ~Application() override;
private:
    const char* GetGameWindowTitle() const override { return "ToyKit Asset Browser"; }
    void InitGame() override;
    void UpdateGame(float) override;
    void ShutdownGame() override;
    struct Workspace;
    std::unique_ptr<Workspace> browser;
};
}
