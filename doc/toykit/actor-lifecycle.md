# Actor の生成と寿命管理（ToyKit / ToyLib）

## 生成元を選ぶ

| 用途 | 呼び出し | 破棄のタイミング |
|---|---|---|
| Scene の地形、UI、演出 | `IScene::CreateActor<T>(args...)` | 個別に破棄を要求するか、シーン終了時にまとめて要求 |
| アプリ全体で使う Actor | `app.GetActorManager()->Create<T>(args...)` | 呼び出し側が破棄を要求するか、アプリ終了時に回収 |

どちらも [ActorManager](../../ToyLib/include/Engine/Core/ActorManager.h) が `unique_ptr` で所有し、先頭の引数に `Application*` を渡して生成します。戻り値の `T*` は非所有です。自分で `delete` したり、所有するスマートポインタに入れたりしないでください。

## シーン終了前に消える Actor を参照する

生成直後の設定には生ポインタを使えます。フレームをまたいで参照する場合は `GetHandle()` で `ActorHandle` を取得し、使う直前に `Resolve()` で生存を確認します。

```cpp
#include "ToyKit.h"

class StageScene : public toy::kit::IScene
{
    toy::ActorHandle marker;

    void DefineWorld() override
    {
        auto* actor = CreateActor<toy::Actor>();
        actor->SetScale(2.0f);
        marker = actor->GetHandle();
    }

public:
    void MoveMarker(const Vector3& position)
    {
        if (auto* actor = marker.Resolve()) actor->SetPosition(position);
    }
};
```

`ActorHandle` は Actor の寿命を延ばしません。空のハンドル、破棄予約済み、回収済みの場合は `nullptr` を返します。`Paused` の間は参照できます。同じアドレスに別の Actor が作られても、古いハンドルは無効のままです。`Resolve()` の戻り値はその場で使います。

## 破棄と更新順序

- `actor->DestroyActor()` または `manager->Destroy(actor)` で `Dead` にすると、直ちにハンドルが無効になります。実体は Actor 更新後の `Finalize()` で回収します。
- Actor の入力処理中に生成した個体は、同じ入力を受けずにそのフレームの更新に参加します。Actor の更新中に生成した個体は、更新後に登録され、次のフレームから更新されます。
- [IScene](../../ToyKit/include/KitScene/IScene.h) は生成した Actor をハンドルで記録します。`UnloadScene()` の後、生存中の個体にだけ破棄を要求します。シーン内の独自メンバーに保存した生ポインタは自動的に無効化されません。
- Layout プレビューは Actor に `ActorHandle`、Prefab に `TargetHandle` を使います。Prefab の参照方法は [KitGameplay/Agent](../reference/toykit/03-kit-behavior.md) を参照してください。

シーンが所有して独自の時間で更新する背景や一時エフェクトには `StandaloneActor` を使い、所有側で `Tick(dt)` を呼びます。ActorManager への登録はできません。
