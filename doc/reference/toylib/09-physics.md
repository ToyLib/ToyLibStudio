# 第9章 Physics

[機能目次](README.md) · [宣言索引](headers.md) · [RAW 教材](../../toylib/README.md)

コライダーで当たり判定を定義し、`PhysWorld` でシーンを問い合わせます。重力・接地とターゲット検出には、それぞれ専用の Component を使えます。

## コライダーと形状

| API | 挙動 |
|---|---|
| `ColliderComponent::SetFlags(flags)` / `AddFlag(flag)` / `RemoveFlag(flag)` | 壁、地面、当たり判定の役割などをビットマスクで指定します。 |
| `HasAnyFlag(mask)` / `HasAllFlags(mask)` | マスクのいずれか、またはすべてのフラグを持つか調べます。 |
| `BoundingVolumeComponent::ComputeBoundingVolume(min, max)` / `ComputeFromMeshComponent(mesh)` | 座標の範囲やメッシュから境界形状を作ります。 |
| `LaserColliderComponent::SetRayLength(length)` / `GetRay()` | レーザー用コライダーのレイの長さと形状を扱います。 |

コライダーの形状には `GetBoundingVolume()` からアクセスできます。形状とフラグを設定してから、衝突判定やレイの問い合わせに使います。

[ColliderComponent.h](../../../ToyLib/include/Physics/ColliderComponent.h) · [ColliderFlags.h](../../../ToyLib/include/Physics/ColliderFlags.h) · [BoundingVolumeComponent.h](../../../ToyLib/include/Physics/BoundingVolumeComponent.h) · [LaserColliderComponent.h](../../../ToyLib/include/Physics/LaserColliderComponent.h)

## 衝突ルールと寿命

`Contacts()` は直近の物理更新で接触した相手のハンドルを登録順に保持します。複数ルールに一致した相手は最初の一度だけ記録します。使用時に `Resolve()` し、無効化、登録解除、破棄予約で `nullptr` が返った場合はスキップします。境界は Collider が所有し、同時に破棄されます。

```cpp
toy::CollisionRules rules;
rules.Add(toy::C_PLAYER_TEAM, toy::C_WALL, toy::Response::PushXZ, true);
rules.Add(toy::C_PLAYER_TEAM | toy::C_HITBOX,
          toy::C_ENEMY_TEAM | toy::C_HURTBOX, toy::Response::Overlap);
app.GetPhysWorld()->SetCollisionRules(rules);
```

指定した一覧で既定ルールを置き換えます。既定に追加するときは `CollisionRules::Defaults()` から始めます。整数のマスクは全ビット一致です。`ColliderFilter` で `anyOf`、`allOf`、`noneOf` を組み合わせることもできます。PushXZ と PushXYZ は第 1 引数側を押し戻し、Trigger は接触だけを記録します。最後の true は MoveComponent の移動後にも適用する指定です。

## 問い合わせ・重力・センサー

| API | 挙動 |
|---|---|
| `Application::GetPhysWorld()` | シーンの物理ワールドを取得します。 |
| `world.Queries().Raycast(origin, dir, maxDist, filter, outHit)` | フラグが一致する有効なコライダーの OBB を調べ、最も近いヒットを返します。 |
| `world.Queries().View(desc, outHits)` | 視野条件に合う対象を問い合わせます。 |
| `world.Queries().OverlapSphere(center, radius, filter)` | 球と接する OBB のハンドルを登録順に返します。 |
| `world.Terrain().SetPolygons(polygons)` / `HighestAt(pos, hit)` | 三角形地形を登録し、指定 XZ の最高面を調べます。 |
| `world.Ground().HighestAt(pos, hit, ignore)` | 地形と床 Collider を含めた最高面を調べます。 |
| `world.Ground().RayDown(origin, distance, filter, hit)` | 指定位置以下の地面を探します。フィルターは床 Collider に適用されます。 |
| `world.Terrain().CastSegment(start, end, point)` | 線分と地形三角形の最初の交点を両面から検索します。長さがほぼゼロの場合は false を返します。 |
| `world.Ground().IsWalkable(hit)` | 地面の法線から傾斜が45度以内か判定します。 |
| `GravityComponent::LimitTerrainMove(actor, goal)` | 重力と足コライダーが有効な場合、移動経路を最大0.15間隔で調べ、登れない斜面の手前に移動先を制限します。下りや足より低い地形の飛び越しは許可します。 |
| `GravityComponent::Jump()` / `IsGrounded()` / `GetVelocityY()` | ジャンプ、接地状態、鉛直速度を扱います。 |
| `SensorComponent::GetHits()` | センサーが検知した候補を取得します。 |

`Raycast()` が成功した場合、`RaycastHit` から衝突点、法線、距離を参照できます。対象は `hit.collider.Resolve()` で確認します。

移動コンポーネントは通常移動、ロックオン中の旋回、エージェント移動で地形を確認します。接触による水平押し戻しにも同じ移動制限を適用します。足裏5点中3点の支持がない場合、中央で地形への貫通を防いでも接地やジャンプは許可しません。45度を超える急斜面に落下した場合は接地状態にせず、重力処理で地表に沿って下ります。直接の `SetPosition` はワープにも使うため経路を検査しません。

[PhysWorld.h](../../../ToyLib/include/Physics/PhysWorld.h) · [GravityComponent.h](../../../ToyLib/include/Physics/GravityComponent.h) · [SensorComponent.h](../../../ToyLib/include/Physics/SensorComponent.h)

## 球同士の問い合わせ

`toy::physics` の関数は中心座標と半径を直接受け取ります。半径には有限の非負値を指定し、0 は点として扱います。接する場合も当たりとして扱います。

| API | 挙動 |
|---|---|
| `SpheresOverlap(a, radiusA, b, radiusB)` | 現在の位置で球同士が重なっているかを返します。 |
| `SweepSpheres(aStart, aEnd, radiusA, bStart, bEnd, radiusB)` | 直線移動する球同士の最初の接触時刻を 0〜1 で返します。開始時に接触していれば 0、区間内で接触しなければ空を返します。 |

[SphereQueries.h](../../../ToyLib/include/Physics/SphereQueries.h)

## 使用例

指定した位置から Z 軸の正方向へレイを飛ばし、壁のフラグを持つコライダーとの衝突を調べます。

```cpp
#include "ToyLib.h"
#include "Physics/ColliderFlags.h"

bool FindWall(toy::Application& app, const Vector3& origin,
              toy::RaycastHit& hit)
{
    return app.GetPhysWorld()->Queries().Raycast(
        origin, Vector3::UnitZ, 10.0f, {.anyOf = toy::C_WALL}, hit);
}
```

## 地表からの高度制御

接地中に `GravityComponent::BeginAltitudeControl(height, riseSpeed, fallSpeed)` を呼ぶ。
正の高度と速度を指定し、開始できた場合のみ true が返る。Tick は有効のままにする。
`AtAltitude()` で到達を確認し、`BeginLanding()` で降下、`IsGrounded()` で着地を確認する。
天井に接触すると降下する。支持面を失った場合や `StopAltitudeControl()` では通常落下へ戻る。
`GroundQueries::SampleFoot` の任意の offset は足の OBB を仮移動して支持を調べるためのワールド変位。
第5引数の `maxSurfaceY` は候補にする上面のワールド Y 座標の上限（省略時は制限なし）。重力処理では上面が高すぎる場合や地形の急斜面で支持点が不足した場合に、段差補正が届く高さまでに絞って下層を再検索する。
