# ToyKit 設計方針

[全体構成](../architecture/toylib-toykit.md) · [ゲームの組み立て方](../../toykit/architecture.md) · [API リファレンス](../../reference/toykit/README.md)

ToyKit では、シーンに何を置き、各キャラクターがどう行動し、どの出来事でゲームが進むかを分けて記述する。例えば OniTaiji の魔法なら、発射を判断するのは Momotaro の Behavior、弾の並びと軌道は飛翔体の定義、命中した相手への効果は作品側が決める。この分け方なら、弾を増やすために入力処理やダメージ計算を変更せずに済む。

## 変更をどこに置くか

| 層 | 責務 | 変更例 |
|---|---|---|
| ToyLib | フレーム進行、Actor と Component、物理、描画、音声、入力 | 移動を物理世界に反映する |
| ToyKit | シーンの進行、Prefab の構築、行動の実行、イベント通知 | 複数の作品で使える移動や発射の手順を提供する |
| Game | 作品のルール、シーンの登録、固有の行動とデータ | 魔法の消費 MP、回復量、勝敗条件を決める |
| ToyKitGear | 定義の編集、プレビュー、実行中の調査 | 弾幕を試し、作品の JSON と Lua に保存する |

ゲームからは [ToyKit.h](../../../ToyKit/include/ToyKit.h) を入口にし、必要に応じて ToyLib も直接使う。開発用 UI は Gear 側に置き、Gear をリンクしない作品でも ToyKit の実行機能を使えるようにする。作品のデータ置き場である `KitGear/` のマウントと、開発用 UI の組み込みは別々に選べる。

## シーンを組み立てる

[GameApplication](../../../ToyKit/include/KitCore/Application/GameApplication.h) の `ConfigureGame` でシーンを登録し、[GameFlow](../../../ToyKit/include/KitCore/Flow/GameFlow.h) が開始、遷移、再挑戦、終了を管理する。[IScene](../../../ToyKit/src/KitScene/IScene.cpp) の主な構築手順は次のとおり。

1. `DefineEnvironment()` で時刻や天候を設定する。
2. `DefineWorld()` で地形や配置物を用意する。続いて Layout を適用し、キャラクターの生成関数を登録する。
3. `SpawnCharacters()` でプレイヤーを生成する。続いて Layout のスポナーから NPC、仲間、敵を配置する。
4. `DefineUI()` で HUD や操作画面を作る。

遷移条件は作品側が判定する。行き先をコードで決める場合は `RequestChange()`、接続を [Game Flow Designer](../../toykit/designers/flow.md) で編集する場合は `EmitSignal()` を使う。後者は登録済みのイベントをキューに追加する。配送時にフェーズ、シーンの順で遷移条件を評価する。

## 定義と実行中の個体を分ける

| 段階 | キャラクター | 飛翔体 |
|---|---|---|
| 作品で共有する設定 | `CharacterDesc` | `ProjectileDesc` |
| 生成時に渡す情報 | `CharacterCreateInfo` | `ProjectileCreateInfo` |
| 実行中の身体 | `Character` | `Projectile` |

Desc には C++ や JSON から指定する値を置く。作品の既定値と個別指定の適用順は [ProjectDefaults](../../reference/toykit/10-kit-defaults.md) に従う。実行中の対象、経過時間、残り寿命は個体ごとに持つ。設定を追加するときは読み書き、検証、生成への反映、Designer で保存し直した結果まで確認する。

Prefab は Actor と Component を組み合わせ、移動やモーション再生などの操作を公開する。プレイヤー、NPC、仲間、敵で同じ身体を使える場合は `Character` を共有し、操作方法や判断を差し替える。衝突形状や移動方式の違いも、まず生成設定で表現できるかを検討する。

## 行動の判断と実行を分ける

単一の振る舞いは [Agent](../../../ToyKit/include/KitGameplay/Agent/Agent.h) に身体と `IBehavior` を組み合わせる。状態ごとに判断を切り替えるキャラクターには [CharacterRuntime](../../../ToyKit/include/KitCharacter/CharacterRuntime.h) を使う。どちらもシーンからは `IAgent` として扱える。

- **StateGraph** が状態と遷移を定義する。割り込みから元の状態へ戻る場合は Push と Pop を使う。
- **Behavior** が入力や対象との距離などから次の行動を選ぶ。C++ の `ctx.Request("ToyKit.FireProjectile")` や Lua の `ctx:request("ToyKit.Idle")` で登録済みの Action を要求する。
- **Action** が移動、攻撃、発射などの手順を実行する。同じ操作を複数の Behavior から要求できるようにする。

[OniTaiji の Momotaro](../../../Game/OniTaiji/KitGear/Scripts/Behaviors/Momotaro_Field.lua) は Lua、[StarRelayGear の Welcome](../../../Game/StarRelayGear/KitGear/Scripts/Behaviors/Welcome.lua) は Lua の例。Lua には判断に必要な値と操作を公開し、Actor の所有や Component の構築は C++ 側に置く。利用できる操作は [Lua API](../../toykit/lua-api-reference.md) と作品の生成済み API 定義で確認する。

## 発射後の制御を射手から分ける

[OrbitVolley.json](../../../Game/OniTaiji/KitGear/Projectiles/OrbitVolley.json) は 8 発の火球を半径 2 の円に配置する。発射後の制御は次の順で移る。

1. [OrbitRelease.lua](../../../Game/OniTaiji/KitGear/Scripts/Projectiles/OrbitRelease.lua) が群全体の時間を見て、0.75 秒で離脱を指示する。各弾は設定した 0.1 秒間隔で外向きに離脱する。
2. [VolleyHome.lua](../../../Game/OniTaiji/KitGear/Scripts/Projectiles/VolleyHome.lua) が各弾の時間を見て、0.35 秒直進、0.2 秒停止、追尾の順に切り替える。周回と停止も飛行時間に含む。
3. [Momotaro.cpp](../../../Game/OniTaiji/src/Momotaro.cpp) が作品固有の命中処理を扱う。キャラクターと飛翔体の移動には ToyLib の `AgentMoveComponent` を共用できる。

同じ仕組みを演出にも使う。回復魔法は `ProjectileEffect` で衝突判定のない光を周回させ、HP の回復は発動時に一度だけ行う。光の数を増やしても回復量は変わらない。[飛翔体 API](../../reference/toykit/02-kit-prefab.md) · [Projectile Designer](../../../ToyKitGear/Apps/ProjectileDesigner/README.md)

## 通知のタイミングと寿命を決める

Prefab は衝突や接地などの事実を通知する。接触をダメージ、会話開始、クリアのどれとして扱うかは受け手が決める。

| 用途 | 仕組み | 処理のタイミング |
|---|---|---|
| 衝突・接地など | [Signal](../../../ToyKit/include/KitEvent/Signal.h) の `Emit()` | その場で登録順に呼ぶ |
| Behavior からシーンへの通知 | [EventBus](../../../ToyKit/include/KitEvent/EventBus.h) | キャラクター更新後に名前別に配信する |
| シーンの切り替え | `IScene::EmitSignal()` | 遷移表を参照し、GameFlow に切り替えを要求する |

発行元がハンドラーを保持し続けてよい場合は `Connect()`、購読側が先に消える場合は `Subscribe()` の戻り値を購読側で保持する。通知中は同じ Signal への登録や発行元の破棄を避ける。

Actor の所有者は ToyLib の ActorManager。シーン専用の Actor は `IScene::CreateActor<T>()` で生成し、途中で消え得る Actor をフレームをまたいで使うときは `ActorHandle` を解決する。[Actor の生成と寿命管理](../../toykit/actor-lifecycle.md)

## 今後も維持する方針

小さな作品では、配置を変える、行動を一つ差し替える、結果画面への接続を変える、といった操作を個別に試せるようにする。新しいルールはまず作品側で実装し、複数の利用例で共通する操作と寿命が明らかになった段階で ToyKit に移す。ゲーム全体を Lua だけで記述する構想と、現在提供する Behavior や飛翔体の Lua API は区別する。
