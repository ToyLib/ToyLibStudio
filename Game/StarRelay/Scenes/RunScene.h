#pragma once

#include "RelayScene.h"

namespace game_entry::StarRelay {

// Desc は設定をまとめたデータです。例えば MakeToby はモデルや名前を決め、実際の生成は ToyKit が行います。
toy::kit::CharacterDesc MakeToby(toy::kit::CharacterDesc toby);
toy::kit::CharacterDesc MakeMaster(toy::kit::CharacterDesc master);
toy::kit::SceneLayoutDesc MakeRunLayout(toy::kit::SceneLayoutDesc layout);
toy::kit::PhaseDesc MakeRunPhases(int starCount);
toy::kit::HudLayoutDesc MakeRunHud(toy::kit::HudLayoutDesc hud);

// Delivery.cpp で、操作や師匠の反応を下の 4 種類に分けて登録します。
class Delivery final : public toy::kit::CharacterModule
{
    void RegisterActions() override;
    void RegisterBehaviors() override;
    void RegisterConditions() override;
    void RegisterStates() override;
};

// 共通の RelayScene を引き継ぎ、C++ 版では環境、配置、画面表示の設定をここから渡します。
class RunScene final : public RelayScene
{
    void DefineEnvironment() override;
    void DefineWorld() override;
    void DefineUI() override;
};

} // namespace game_entry::StarRelay
