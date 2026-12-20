# 第2章 KitPrefab

[ToyKit API リファレンス目次](README.md)

Prefab は Actor と Component の組み合わせをカプセル化します。構築時は型ごとの `Desc` を渡し、実行時は Prefab のインターフェースで操作します。

| API | 挙動 |
|---|---|
| `Prefab::SetPosition(pos)` / `SetRotation(rot)` / `SetScale(scale)` | ワールド座標の位置、回転、一様スケールを変更します。 |
| `SetVisible(visible)` / `SetCollisionEnabled(enabled)` | 派生型が対応する表示や当たり判定を切り替えます。 |
| `PlayAnimation(clipIndex)` / `CrossFadeAnimation(clipIndex, duration)` | 対応する型でクリップを再生、または現在のクリップからブレンドします。 |
| `HasSensor()` | センサーが設定されているかを返します。 |
| `CanSee(target)` | 最新の検知結果に指定した Prefab の有効なコライダーが含まれるかを返します。 |
| `HasSensorHit()` | 設定された視界条件に一致する対象がいるかを返します。 |
| `Character(app, desc)` | 人間・動物・モンスターに共通の身体です。ジャンプ、アニメーション、ロックオン、設定に応じたHPと攻撃コライダーを扱えます。 |
| `StaticObject(app, desc)` | 建物や小物などの静的オブジェクトを作ります。 |
| `Projectile(app, desc)` / `IsExpired()` | パーティクルやライトを使う一時エフェクトと、その寿命を扱います。移動の更新と寿命切れの回収は呼び出し側が行います。 |
| `MakeStaticObject(app, placement)` / `MakeStaticObjects(app, placements)` | `StaticObjectPlacement` の構成、位置、回転を使い、静的オブジェクトを単体または一括で作ります。 |

Prefab の実体は呼び出し側で所有します。Prefab の破棄時には内部 Actor の破棄が予約されるため、Prefab は内部 Actor を管理する `Application` が Actor を解放する前に破棄します。

ゲーム側は `Character::PlayAttack`、`CancelAttack`、`StartHitStop`、`StartKnockback` を呼びます。内部の [CharacterCombat](../../../ToyKit/src/KitCharacter/CharacterCombat.cpp) が攻撃判定の有効期間、踏み込みと復帰、停止時間、押し出し量を管理します。HP の増減、被弾通知、ロックオンは引き続き `Character` が取りまとめます。

[Prefab.h](../../../ToyKit/include/KitPrefab/Prefab.h) · [Character.h](../../../ToyKit/include/KitCharacter/Character.h) · [StaticObject.h](../../../ToyKit/include/KitObject/StaticObject.h) · [Projectile.h](../../../ToyKit/include/KitProjectile/Projectile.h) · [StaticObjectPlacement.h](../../../ToyKit/include/KitObject/StaticObjectPlacement.h)

構成の詳細は [CharacterCreateInfo.h](../../../ToyKit/include/KitCharacter/CharacterCreateInfo.h)、[StaticObjectDesc.h](../../../ToyKit/include/KitObject/StaticObjectDesc.h)、[ProjectileDesc.h](../../../ToyKit/include/KitProjectile/ProjectileDesc.h) を参照してください。

## 飛翔体の直進と追尾

[ProjectileMotion](../../../ToyKit/include/KitProjectile/ProjectileMotion.h) を使う場合は、発射時に一度だけ軌道を設定します。既存の `SetPosition()` で独自の軌道を与える使い方も維持しています。

```cpp
// 生成時。direction は飛ぶ向き、target は最初の ColliderComponent*。
ball.SetPosition(position);
ball.StartMotion(direction, {.speed = 25.f, .chargeSec = .3f, .homingRate = 3.f}, target);

// 所有者の更新時。現在の対象がない場合は nullptr を渡す。
ball.UpdateMotion(dt, shooter.GetLockedTarget());
```

- 直進だけなら `ball.StartMotion(direction, {.speed = 25.f});` と `ball.UpdateMotion(dt);` で使えます。
- `chargeSec` は発射待ちの秒数で、寿命に含まれます。発射待ちの間は当たり判定を止め、待ち時間が終わった次の更新から移動します。
- `homingRate` が正なら、発射待ちの間は対象を向き、移動中は徐々に旋回します。初期対象の個体 ID だけを保持し、ロック解除中や別の対象を選んでいる間は直進します。
- 命中後と寿命切れには移動と当たり判定が止まります。回収と命中時の演出は [FireBall.cpp](../../../Game/OniTaiji/src/FireBall.cpp) のようにゲーム側で行います。

## 使用例

静的オブジェクトの構成を受け取り、指定位置へ配置します。返されたポインタはシーンなどで保持します。

```cpp
#include "ToyKit.h"

std::unique_ptr<toy::kit::StaticObject> PlaceProp(
    toy::Application& app, const toy::kit::StaticObjectDesc& desc)
{
    toy::kit::StaticObjectPlacement placement;
    placement.desc = desc;
    placement.position = Vector3(5.0f, 0.0f, 2.0f);
    return toy::kit::MakeStaticObject(&app, placement);
}
```
