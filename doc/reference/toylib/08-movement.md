# 第8章 Movement

[機能目次](README.md) · [宣言索引](headers.md) · [RAW 教材](../../toylib/README.md)

Actor の位置と向きをフレームごとに更新します。速度を直接設定する基本クラスに加え、入力、追従、慣性、周回に対応する派生クラスがあります。

## 速度と移動制御

| API | 挙動 |
|---|---|
| `SetForwardSpeed(speed)` / `SetRightSpeed(speed)` / `SetVerticalSpeed(speed)` | 前後、左右、上下の移動速度を設定します。 |
| `SetAngularSpeed(speed)` | Y 軸周りの回転速度を度/秒で設定します。 |
| `SetIsMovable(enabled)` / `SetIsTurnable(enabled)` | 移動と回転の許可フラグを設定します。移動を無効にすると速度もリセットされます。 |
| `Reset()` | 移動・回転速度をリセットします。 |

`MoveComponent` は設定した速度を毎フレームの経過秒数に応じて適用します。移動方向は Actor のローカル軸に従います。基底の `OnUpdate()` は設定済みの速度を適用し、許可フラグを参照する処理は派生クラスにあります。

[MoveComponent.h](../../../ToyLib/include/Movement/MoveComponent.h)

## 移動方式

| API | 挙動 |
|---|---|
| [`AgentMoveComponent`](../../../ToyLib/include/Movement/AgentMoveComponent.h) | ワールド座標の移動と旋回を個別に指示します。 |
| `DirMoveComponent` / `FPSMoveComponent` | 入力に応じた方向移動や FPS 向けの操作を扱います。 |
| `FollowMoveComponent::SetTarget(target)` / `SetFollowDistance(distance)` | 追従対象と目安の距離を設定します。 |
| `InertiaMoveComponent::SetTargetVerticalSpeed(speed)` / `SetAngularAcceleration(acc)` | 上下の目標速度や回転の加速度を設定します。 |
| `OrbitMoveComponent::SetCenterResolver(resolve)` / `SetRadiusRange(min, max)` | 周回の中心と半径の範囲を設定します。 |

Agent の `Move(velocity, dt)` と `MoveBy(displacement)` は呼び出すたびに一度移動します。`TurnTo(rotation, degreesPerSecond)` は最短方向に旋回し、目標に到達するまで毎フレーム続きます。角速度を省略するか 0 にすると即時に向きを変更します。`StopTurning()` で現在の向きのまま旋回を終えます。

Follow は SetTarget に渡した Actor をハンドルで保持します。nullptr で解除できます。Orbit は更新時に関数から中心を取得し、対象がなければ処理を戻します。対象を先に破棄できる場合は、ハンドルを値で捕捉します。

```cpp
#include "Engine/Core/Actor.h"
#include "Movement/OrbitMoveComponent.h"

void OrbitAround(toy::OrbitMoveComponent& orbit, toy::Actor& target)
{
    orbit.SetCenterResolver([handle = target.GetHandle()] { return handle.Resolve(); });
}
```

[DirMoveComponent.h](../../../ToyLib/include/Movement/DirMoveComponent.h) · [FPSMoveComponent.h](../../../ToyLib/include/Movement/FPSMoveComponent.h) · [FollowMoveComponent.h](../../../ToyLib/include/Movement/FollowMoveComponent.h) · [InertiaMoveComponent.h](../../../ToyLib/include/Movement/InertiaMoveComponent.h) · [OrbitMoveComponent.h](../../../ToyLib/include/Movement/OrbitMoveComponent.h)

## 使用例

Actor に基本の移動 Component を取り付け、前方へ進めます。

```cpp
#include "ToyLib.h"

void StartMovingForward(toy::Actor& actor)
{
    auto* move = actor.CreateComponent<toy::MoveComponent>();
    move->SetForwardSpeed(2.0f);
}
```
