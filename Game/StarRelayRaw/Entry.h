#pragma once
#include "Utils/MathUtil.h"
#include "Engine/Core/Application.h"
#include "Round.h"
#include <array>
#include <vector>

namespace toy {
class Actor;
class ChoiceListActor;
class GravityComponent;
class SoundComponent;
class UnlitMeshComponent;
class DirMoveComponent;
class SkeletalMeshComponent;
class TextSpriteComponent;
class SpriteComponent;
}

namespace game_entry::StarRelayRaw {
inline constexpr char DisplayName[] = "Star Relay (ToyLib)";
inline constexpr int VirtualWidth = 1280;
inline constexpr int VirtualHeight = 720;
inline constexpr int ListPriority = 2;

// RAW 版では、ToyLib の Application にゲームの入口を用意します。
// GameApp.cpp の InitGame（準備）→ ProcessInput（操作）→ UpdateGame（進行）の順に読んでみましょう。
class Application final : public toy::Application
{
    const char* GetGameWindowTitle() const override { return DisplayName; }
    void InitGame() override;
    void ProcessInput(const toy::InputState&) override;
    void ProcessCapturedInput(const toy::InputState& input) override;
    void UpdateGame(float dt) override;
    friend struct GameplaySmoke;

    // 最初の起動と再挑戦で共通の処理です。地形やカメラは作り直さずに使います。
    void Reset();
    void TogglePause();
    void CreateHero();
    toy::Actor* CreateNameLabel(toy::Actor* owner, const char* label, float height);
    void SpawnMaster();
    void DespawnMaster();
    void CreateSpikes();
    void CreateBoundary();
    struct Section { toy::UnlitMeshComponent* mesh; Vector3 start, end; };
    std::vector<Section> boundary;
    void MoveSpikes();
    void CreateHUD();
    void RefreshHUD();
    void UpdateRound(float dt);
    void UpdateHero(const Vector3& pos, bool moving);
    void CheckSpikeHits(const Vector3& pos);
    void UpdateStars(const Vector3& pos, float dt);
    bool CanDeliver() const;
    Vector3 Ground(float x, float z, float height = 0) const;

    // ルールは Round にまとめます。画面表示と音は、その結果を見て Application が更新します。
    Round round;
    toy::ChoiceListActor *pauseMenu{}, *clearMenu{}, *timeoutMenu{};
    toy::GravityComponent* gravity = nullptr;
    toy::SoundComponent* footsteps = nullptr;
    Vector3 previousPosition = Vector3::Zero;
    toy::Actor *hero = nullptr, *heroLabel = nullptr;
    toy::Actor *master = nullptr, *masterLabel = nullptr;
    toy::DirMoveComponent* move = nullptr;
    toy::SkeletalMeshComponent* model = nullptr;
    int motion = -1;
    // Actor は ActorManager が所有します。星を拾ったら、その位置のポインタだけを空にします。
    std::array<toy::Actor*, Round::StarCount> stars{};
    std::array<toy::Actor*, 3> spikes{};
    toy::TextSpriteComponent *score{}, *goal{}, *charge{}, *hint{}, *controls{};
    toy::SpriteComponent *bar{};
};
}
