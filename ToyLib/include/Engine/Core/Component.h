#pragma once

#include "Utils/MathUtil.h"
#include <cstdint>

namespace toy {
namespace detail { class ComponentCollection; }

//-------------------------------------------------------------
// Component
// ・Actor に付与される機能ブロックの基底クラス
// ・毎フレームの更新、入力、座標変換の変更に応じた処理を派生クラスで実装する。
// ・SpriteComponent / MeshComponent / MoveComponent などが派生
//-------------------------------------------------------------
class Component
{
public:
    // コンストラクタ（update order が小さいほど先に更新される）
    Component(class Actor* a, int order = 100);

    virtual ~Component();
    
    //---------------------------------------------------------
    // 更新系（Actor から毎フレーム呼ばれる）
    //---------------------------------------------------------
    
protected:
    friend class Actor;
    bool IsAttached() const { return mAttached; }
    // 通常の毎フレーム更新（必要なら override）
    virtual void OnUpdate(float deltaTime);
    
    // 入力処理フック（必要なコンポーネントで override）
    virtual void OnInput(const struct InputState& state) {}
    
    // Actor のワールド行列更新後に呼ばれるフック
    // 座標系の依存がある Component（Mesh 等）が override
    virtual void OnTransformChanged() {}
    
    //---------------------------------------------------------
    // 情報取得
    //---------------------------------------------------------
    
public:
    // 無効にすると Actor からの OnInput と OnUpdate が止まる。
    // 座標変換の通知や描画・衝突の登録は維持される。
    void SetTickEnabled(bool enabled) { mTickEnabled = enabled; }
    bool IsTickEnabled() const { return mTickEnabled; }

    int GetUpdateOrder() const { return mUpdateOrder; }
    
    // コンポーネントのワールド位置（必要に応じて override）
    virtual Vector3 GetPosition() const;
    
    // 所属する Actor
    class Actor* GetOwner() const { return mOwnerActor; }
    
private:
    friend class detail::ComponentCollection;
    bool mAttached = true;
    bool mTickEnabled { true };
    // この Component を所有している Actor
    class Actor* mOwnerActor { nullptr };

protected:
    // 更新優先度（UpdateOrder）
    int mUpdateOrder {};
};

} // namespace toy
