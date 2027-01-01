#pragma once

#include "KitGameplay/Agent/Agent.h"
#include "KitCharacter/Character.h"

#include <memory>
#include <utility>

namespace toy::kit {

//=============================================================================
// MakeAgent
//  Character と行動を組み合わせ、初期位置と向きを設定してから OnStart を呼ぶ。
//=============================================================================
// behavior の所有権は生成した Agent に移る。生成後は戻り値の GetBehavior() から参照できる。
inline std::unique_ptr<Agent<Character>> MakeAgent(
    toy::Application* app, const CharacterCreateInfo& bodyDesc,
    std::unique_ptr<IBehavior> behavior, const Vector3& position,
    const Quaternion& rotation = Quaternion::Identity)
{
    return std::make_unique<Agent<Character>>(
        app, AgentPlacement{position, rotation}, std::move(behavior), bodyDesc);
}

} // namespace toy::kit
