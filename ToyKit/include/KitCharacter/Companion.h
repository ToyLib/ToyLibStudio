#pragma once

#include "KitCharacter/CharacterFile.h"
#include "KitBehavior/Agent.h"
#include "KitCharacter/Character.h"

namespace toy::kit::runtime { class CharacterDefinitions; }

namespace toy::kit::character {

//=============================================================================
// CreateCompanion
//  リーダーを追従しながら戦闘に参加する仲間を生成する。
//  戦闘設定がない場合や追従距離の設定が無効な場合は nullptr を返す。
//=============================================================================
// 生成した仲間はプレイヤー陣営に属し、視界で敵を発見すると戦闘に入る。
std::unique_ptr<TypedAgent<Character>> CreateCompanion(const CharacterDesc& character, toy::Application* app,
                                           const Vector3& position, Prefab& leader,
                                           std::shared_ptr<runtime::CharacterDefinitions> definitions = {});

} // namespace toy::kit::character
