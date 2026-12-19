#pragma once

#include "KitSignal/Events.h"
#include <string>

namespace toy { struct InputState; }

namespace toy::kit {

class Prefab;
class AgentContext;

//=============================================================================
// IBehavior
//  Agent が本体（Prefab）に組み合わせる振る舞い。
//  同じ本体に対して、プレイヤー操作や NPC の行動を生成時に選べる。
//  本体の操作には Prefab の公開関数を使い、被弾などの通知は Signal で受け取る。
//=============================================================================
class IBehavior
{
public:
    virtual ~IBehavior() = default;

    // 遷移前に、現在の行動を止めずに準備する。空でないエラーなら遷移を見送る。
    virtual std::string PrepareEnter() { return {}; }

    // 初回の入場直前に一度だけ呼ぶ。単一行動では従来どおり配置直後。
    virtual void OnStart(Prefab& body) {}

    // 入退場のたびに呼ぶ。状態に限定した通知は OnEnter で context.Listen を使う。
    virtual void OnEnter(AgentContext&) {}
    virtual void OnExit(AgentContext&) {}

    // Agent の更新時に本体がアクティブなら呼ばれる。
    virtual void OnUpdate(Prefab& body, float deltaTime) {}

    // 入力処理が必要な振る舞い（プレイヤー操作等）だけ override する
    virtual void OnInput(Prefab& body, const toy::InputState& state) {}

    // 本体の衝突通知から同期的に呼ばれる。相手のコライダーはこの呼び出し中だけ参照する。
    virtual void OnCollision(Prefab& body, const CollisionEvent& event) {}

protected:
    // ビルダーで構成した状態だけが共有する。単一 Behavior は従来の対象設定を使う。
    AgentContext* StateContext() const { return mStateContext; }

private:
    friend class AgentStates;
    AgentContext* mStateContext = nullptr;
};

} // namespace toy::kit
