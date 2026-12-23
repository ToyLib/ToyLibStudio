#pragma once
#include "Engine/Core/Application.h"

namespace studio {
// 飛翔体の設定と弾幕の軌道を編集する。
class ProjectileDesigner final : public toy::Application
{
public:
    ProjectileDesigner();
    ~ProjectileDesigner() override;
private:
    const char* GetGameWindowTitle() const override { return "ToyKit Projectile Designer"; }
    void InitGame() override;
    void UpdateGame(float) override;
    void ShutdownGame() override;
    struct Workspace;
    std::unique_ptr<Workspace> workspace;
};
}

namespace game_entry::ProjectileDesigner {
using Application = studio::ProjectileDesigner;
inline constexpr int ListPriority = 31;
inline constexpr char DisplayName[] = "Projectile Designer";
}
