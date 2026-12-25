# 第4章 KitEvent

[ToyKit API リファレンス目次](README.md)

## イベントの定義と検証

`GameFlow` ごとに [EventRegistry](../../../ToyKit/include/KitEvent/EventRegistry.h) があり、[標準イベント](../../../ToyKit/include/KitEvent/StandardEvents.h) は初期登録されています。ゲーム固有のイベントは `ゲーム名.イベント名` の形式で、両方を PascalCase にします。

```cpp
void RegisterEvents(toy::kit::GameFlow& flow)
{
    using namespace toy::kit;
    auto& registry = flow.GetEventRegistry();
    registry.Register({"StarRelay.StarsDelivered", "星を渡した", EventScope::Scene,
                       {{"count", EventFieldType::Integer}}});
    auto event = registry.Make("StarRelay.StarsDelivered", {{"count", 5}});
    registry.Validate(event);
}
```

`Register` は重複や標準カテゴリへの追加を拒否します。`Make` は必須項目、型、選択肢、未知の項目を検証し、既定の配送範囲でイベントを生成します。生成だけでは配送されません。`Self` は発信元の `source.instanceId`、`Target` は宛先の `targetId` を設定してから `Validate` を呼びます。条件の一部だけを照合する場合は `EventDesc::ValidateConditions` で条件の型と項目名を検証できます。

## Signal による通知

Behavior からシーンへ通知する場合は [OnBehaviorEvent の使用例](../../toykit/designers/character.md) を参照してください。[EventRouter](../../../ToyKit/include/KitEvent/EventRouter.h) がキャラクターの更新後に名前別の Signal を呼びます。

Signal は Prefab などで起きた変化を通知します。コールバック側で音の再生、カメラの切り替えなど、ゲーム固有の処理を決めます。

| API | 挙動 |
|---|---|
| `Signal<TEvent>::Connect(handler)` | `const TEvent&` を受け取るハンドラーを登録します。 |
| `Subscribe(handler)` | 購読を保持する `std::shared_ptr<void>` を返します。最後の所有者が手放すと購読が解除されます。 |
| `Emit(event)` | 登録順にハンドラーを同期呼び出しします。 |
| `Prefab::OnCollision()` / `CollisionEvent::other` | 追跡しているコライダーの接触相手を通知します。接触開始・終了を区別するイベントではないため、当たり続ける場合も考慮します。 |
| `Prefab::OnGrounded()` / `GroundedEvent::grounded` | 接地・離地で状態が変わったときに、新しい状態を通知します。 |
| `Character::OnPlayModeChanged()` / `PlayModeEvent::locked` | 自由操作とロックオンのモード切り替えを通知します。 |

`Connect()` で登録したハンドラーは Signal が保持します。参照先が先に消える場合は `Subscribe()` の戻り値を購読側のメンバーに保存します。戻り値を破棄すると購読もすぐに終了します。`Emit()` 中はハンドラー一覧を走査するため、その途中で同じ Signal にハンドラーを追加しないようにします。

[Signal.h](../../../ToyKit/include/KitEvent/Signal.h) · [Events.h](../../../ToyKit/include/KitEvent/Events.h) · [Prefab.h](../../../ToyKit/include/KitPrefab/Prefab.h) · [Character.h](../../../ToyKit/include/KitCharacter/Character.h)

## 使用例

接地状態が変わったときの通知を登録します。

```cpp
#include "ToyKit.h"
#include <cstdio>

void LogGrounding(toy::kit::Prefab& body)
{
    body.OnGrounded().Connect([](const toy::kit::GroundedEvent& event)
    {
        std::puts(event.grounded ? "Landed" : "Left ground");
    });
}
```
