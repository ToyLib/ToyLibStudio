#pragma once

#include "RelayScene.h"

namespace game_entry::StarRelay {

toy::kit::CharacterDesc MakeToby();
toy::kit::CharacterDesc MakeMaster();
toy::kit::SceneLayoutDesc MakeRunLayout();
toy::kit::PhaseDocument MakeRunPhases(int starCount);
toy::kit::HudLayoutDesc MakeRunHud();

// 配達で使うキャラクターの定義。磁石の実行時サービスは RunScene から受け取る。
class Delivery final : public toy::kit::CharacterModule
{
    void RegisterActions() override;
    void RegisterBehaviors() override;
    void RegisterConditions() override;
    void RegisterStates() override;
};

class RunScene final : public RelayScene
{
    void DefineEnvironment() override;
    void DefineWorld() override;
    void DefineUI() override;
};

} // namespace game_entry::StarRelay
