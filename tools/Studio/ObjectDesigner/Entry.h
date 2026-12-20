#pragma once

#include "Engine/Core/Application.h"
#include <memory>

namespace object_designer {
// シーンに配置するオブジェクトの定義を編集し、外観を確認する。
class ObjectDesigner final : public toy::Application
{
public:
    ObjectDesigner();
    ~ObjectDesigner() override;

private:
    const char* GetGameWindowTitle() const override { return "ToyKit Object Designer"; }
    void InitGame() override;
    void UpdateGame(float) override;
    void ShutdownGame() override;
    struct Workspace;
    std::unique_ptr<Workspace> mWorkspace;
};
}

namespace game_entry::ObjectDesigner {
using Application = object_designer::ObjectDesigner;
inline constexpr int ListPriority = 20;
inline constexpr char DisplayName[] = "Object Designer";
}
