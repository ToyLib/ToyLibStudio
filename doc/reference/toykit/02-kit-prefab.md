# 第2章 KitWorld/Prefab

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
| `Projectile(app, info)` / `IsExpired()` | パーティクルやライトを使う一時エフェクトと、その寿命を扱います。移動の更新と寿命切れの回収は呼び出し側が行います。 |
| `MakeStaticObject(app, placement)` / `MakeStaticObjects(app, placements)` | `StaticObjectPlacement` の構成、位置、回転を使い、静的オブジェクトを単体または一括で作ります。 |

Prefab の実体は呼び出し側で所有します。Prefab の破棄時には内部 Actor の破棄が予約されるため、Prefab は内部 Actor を管理する `Application` が Actor を解放する前に破棄します。

ゲーム側は `Character::PlayAttack`、`CancelAttack`、`StartHitStop`、`StartKnockback` を呼びます。内部の [CharacterCombat](../../../ToyKit/src/KitCharacter/Combat/CharacterCombat.cpp) が攻撃判定の有効期間、踏み込みと復帰、停止時間、押し出し量を管理します。HP の増減、被弾通知、ロックオンは引き続き `Character` が取りまとめます。

[Prefab.h](../../../ToyKit/include/KitWorld/Prefab/Prefab.h) · [Character.h](../../../ToyKit/include/KitCharacter/Character.h) · [StaticObject.h](../../../ToyKit/include/KitWorld/Object/StaticObject.h) · [Projectile.h](../../../ToyKit/include/KitGameplay/Projectile/Projectile.h) · [StaticObjectPlacement.h](../../../ToyKit/include/KitWorld/Object/StaticObjectPlacement.h)

構成の詳細は [CharacterCreateInfo.h](../../../ToyKit/include/KitCharacter/CharacterCreateInfo.h)、[StaticObjectDesc.h](../../../ToyKit/include/KitWorld/Object/StaticObjectDesc.h)、[ProjectileDesc.h](../../../ToyKit/include/KitGameplay/Projectile/ProjectileDesc.h) を参照してください。

## 飛翔体の定義と生成

[ProjectileDesc](../../../ToyKit/include/KitGameplay/Projectile/ProjectileDesc.h) は Projectile Designer で編集する設定です。`ReadProjectile` と `SaveProjectile` で`ToyKit.Projectile.1` 形式を読み書きします。`KitGameplay/Projectile/ProjectileResolver.h` の `runtime::ResolveProjectile` は外部 Lua も読み込み、設定とソースを含む `ProjectileAsset` を返します。

Lua と定義をまとめて編集する場合は [ProjectileDocument](../../../ToyKit/include/KitGameplay/Projectile/ProjectileDocument.h) を使います。`Open` で得た値を編集し、`ResolvePreview` で参照先を確認してから `Save` に渡します。別名保存時に同じ Lua を共有するには第 4 引数を `true` にします。

| 設定 | 用途 |
|---|---|
| `particle` | Particle Designer で作成した粒子の ID（必須） |
| `motion` | `ProjectileMotionDesc` に速度、溜め、追尾率を指定 |
| `flightSec` | 溜めを除く飛行時間。周回や停止中も経過 |
| `orbit` | 単発では省略。弾幕では `OrbitDesc` に弾数、配置、離脱条件を指定 |
| `impact` | 攻撃弾の判定サイズ、ダメージ、ノックバック継承、残留時間、着弾粒子と表示時間、命中音と音量 |
| `individualScript` / `groupScript` | `ProjectileScripts` 配下の Lua ファイル名（既定は `KitGear/Scripts/Projectiles`）。単発では `groupScript` を省略 |

`MakeProjectileCreateInfo(app, desc)` は粒子を解決し、溜めと飛行時間の合計を [ProjectileCreateInfo](../../../ToyKit/include/KitGameplay/Projectile/ProjectileCreateInfo.h) の寿命に設定します。`ProjectileShot::MakeCreateInfo` が射手の陣営、判定とダメージを追加します。射手の本体にはプレイヤー・敵のどちらか一方の陣営が必要です。弾幕では一回の発射でこの生成情報を共有し、個別の Behavior は弾ごとに生成します。

同じスレッドで同じ Lua ソースから続けて生成した弾は、先の弾が生きている間、コンパイル済みの関数と VM を共有します。各弾のスクリプトは個別に初期化され、`self`、ローカル変数、グローバル変数、乱数の状態は独立します。弾ごとに `MakeProjectileBehavior(asset)` を呼んでください。生成済みの `ProjectileBehavior` をコピーすると同じ個体の状態を参照します。

標準ライブラリは必要になった時点で個体の環境に用意します。`pairs(_G)` や `rawget(_G, ...)` では未参照のライブラリを列挙・取得できません。共有する文字列のメタテーブルは保護しています。[計測条件と結果](../../development/roadmap/projectile-behavior.md#個別-lua-の生成負荷)

```cpp
// 単発。app は Application&、file は飛翔体 JSON のパス。
const toy::kit::DefinitionPaths paths(*app.GetAssetManager());
const auto asset = toy::kit::runtime::ResolveProjectile(paths, file);
const auto& desc = asset.desc;
const auto info = toy::kit::MakeProjectileCreateInfo(app, desc);
toy::kit::Projectile ball(&app, info);
ball.SetPosition(position);
ball.StartMotion(direction, desc.motion, target, toy::kit::MakeProjectileBehavior(asset));
ball.SetVisible(true);
```

弾幕では `MakeGroupBehavior(asset)` から `ProjectileGroup` を作り、各弾に固定の番号を割り当てます。[Momotaro の発射処理](../../../Game/OniTaiji/src/Momotaro.cpp) と [Projectile Designer](../../../ToyKitGear/Apps/ProjectileDesigner/README.md) も参照してください。

## 発動者に追従する演出

[ProjectileEffect](../../../ToyKit/include/KitGameplay/Projectile/ProjectileEffect.h) は衝突判定を持たない粒子をまとめて再生します。生成時に `ProjectileAsset` と中心座標を渡し、毎フレーム `Update(dt, center)` に発動者の位置を渡します。`IsExpired()` が true になったら所有者が回収します。

`orbit.startHeight` は初期の高さです。グループの C++ Behavior は `ctx.orbit` の `angularDegPerSec` と `verticalPerSec` に書き込めます。Lua では Action 名の後に同じ順で角速度と上下速度を返します。[Heal の例](../../../Game/OniTaiji/KitGear/Scripts/Projectiles/HealSpiral.lua) は離脱せず、寿命まで周回します。

[ProjectileShots](../../../ToyKit/include/KitGameplay/Projectile/ProjectileShots.h) は個体ごとに弾を所有します。`Spawn(onHit, ...)` で生成し、弾群の更新後に `Update(dt, target)` を一度呼びます。被弾部位への命中だけを通知し、着弾演出の終了後に回収します。射手の退場時に弾の表示と衝突を止める場合は `Deactivate()` を使います。

## 飛翔体の命中

`ClearAttackPath`（KitCharacter/Combat/AttackPath.h）は射手とキャラクター本体を壁から除き、地形も含めて射線を確認します。通常飛行中の判定付きの弾は毎フレーム中心の移動線分を地形と照合し、交点で壁と同様に停止します。弾群による配置中や直接の座標指定は対象外です。

攻撃判定を持つ `Projectile` は、接触リストで最初に見つかった有効な相手チームの被弾判定か壁で命中を確定します。キャラクターと壊せる箱が同時に重なっても、1 発が命中するのは接触順で最初の 1 体です。壁が先ならどちらにも当たりません。`HasHitHurtbox()` で壁と被弾判定を区別できます。従来の `HasHitCharacter()` も同じ結果を返します。

箱のような `Prefab` には、相手チームのフラグと `C_HURTBOX` を付けた Collider を用意します。命中時は `Prefab::OnAttackReceived()` で攻撃元の Actor、命中位置、攻撃パラメーターを通知します。既定の処理ではその後も有効な対象の `ReceiveHit(const IntParameters&)` にパラメーターを渡すので、派生クラスで耐久値の減算などを実装できます。`OnCollision()` は物理接触の通知です。ここで同じダメージを加算すると二重処理になるため、被弾処理は一か所にまとめます。`Character` の HP が減ったことは `OnDamaged()` で確認します。

## 飛翔体の直進と追尾

[ProjectileMotion](../../../ToyKit/include/KitGameplay/Projectile/ProjectileMotion.h) を使う場合は、発射時に一度だけ軌道を設定します。既存の `SetPosition()` で独自の軌道を与える使い方も維持しています。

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
- 命中後と寿命切れには移動と当たり判定が止まります。[ProjectileShot](../../../ToyKit/src/KitGameplay/Projectile/ProjectileShot.cpp) は命中演出と弾の残留時間がともに終わると回収可能になります。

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
