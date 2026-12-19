#pragma once

#include "KitBehavior/IBehavior.h"
#include "KitPrefab/Prefab.h"

namespace toy::kit {

class AgentStates;

//=============================================================================
// IAgent
//  本体の型が異なる Agent をシーンから一括で更新するための共通インターフェース。
//  GetBody() と GetBehavior() で取得した参照やポインタは Agent の生存中だけ使う。
//=============================================================================
class IAgent
{
public:
    virtual ~IAgent() = default;

    virtual void Update(float deltaTime) = 0;
    virtual void ProcessInput(const toy::InputState& state) = 0;

    virtual Prefab& GetBody() = 0;
    virtual const Prefab& GetBody() const = 0;

    virtual AgentStates* States() { return nullptr; }
    virtual const AgentStates* States() const { return nullptr; }
    virtual void Stop() {}

    // 遷移後は取得し直す。現在の状態が行動を持たない個体では nullptr を返す。固有の行動にアクセスする前に確認する。
    virtual IBehavior* GetBehavior() = 0;
    virtual const IBehavior* GetBehavior() const = 0;
};

} // namespace toy::kit
