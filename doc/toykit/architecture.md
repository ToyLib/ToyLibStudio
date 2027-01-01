# ToyKitでゲームを作るときの基本形（全体アーキテクチャ）

ToyKitでの「ゲームを作る」流れの全体像をまとめる。個々のクラスの使い方は
[prefab.md](prefab.md)、各クラスの役割は
[prefab-signal.md](../reference/toykit/prefab-signal.md) を参照。

---

## シーンを使うゲームの起動

`toy::kit::GameApplication` に Game 配下のプロジェクト名と任意のウィンドウタイトルを渡す。
既定では `ProjectPaths::Mount` が Assets、ToyKit 標準素材、Shaders を登録する。エンジン初期化後に `ConfigureGame` を一度呼ぶ。
KitGear の JSON を使う作品は [Entry.h の ProjectMount](../setup/launcher.md#作品ごとの開発機能) を宣言し、`GameApplication("Example", "Example Game", ProjectMount)` と指定する。Gear の有無とマウントの指定は独立している。

```cpp
#include "KitCore/Application/GameApplication.h"

class RunScene : public toy::kit::IScene
{
public:
    static constexpr auto SceneID = "Run";
    RunScene() : IScene(SceneID) {}
};

class ExampleApp : public toy::kit::GameApplication
{
public:
    ExampleApp() : GameApplication("Example", "Example Game") {}

private:
    std::string ConfigureGame(toy::kit::GameFlow& flow) override
    {
        flow.RegisterScene<RunScene>();
        return RunScene::SceneID;
    }
};
```

戻り値は初期シーンの登録 ID。登録に失敗した ID や生成できないシーンを指定すると起動時に例外になる。
入力と更新は GameFlow に転送され、終了時にシーンを解放して BGM を止める。
独自の更新ループが必要な場合は従来どおり `toy::Application` を使える。

再挑戦はシーン内から `RequestRestart()`、ポーズメニューから `flow.RequestRestart()` を呼ぶ。
現在の登録 ID に対応する生成関数を再実行し、通常のフェード遷移で切り替える。
未登録、遷移中、予約済みの場合は false を返す。登録時に ID を省略すると Scene::SceneID を使う。登録 ID は Studio、イベント、定義ファイルの参照で共通。
実例は [Star Relay](../../Game/StarRelay/GameApp.cpp) と [OniTaiji](../../Game/OniTaiji/src/GameApp.cpp) を参照。

## 1. 全体の流れ

[Character Designer](character-workflow.md) でキャラクターの定義を作り、Layout に NPC・仲間・敵のスポナーを配置します。プレイヤーはゲーム側で生成します。

## 2. Scene の初期化と更新

[IScene::InitScene](../../ToyKit/src/KitScene/IScene.cpp) には、ゲーム側で必要に応じて実装する主な処理が4つあります。

1. `DefineEnvironment()` で時刻や天候などを設定します。
2. `DefineWorld()` で地形や静止物を配置します。続いて ToyKit が Layout を適用し、`SceneDefinitionResolver::Characters` が解決したテンプレートを使って `SceneCharacters::Install` が生成関数を登録します。Layout があれば、その検査後に `OnLayoutLoaded()` が呼ばれます。
3. `SpawnCharacters()` でプレイヤーを生成し、`SetPlayer(std::move(player))` で Agent を渡します。続いて ToyKit が Layout の NPC、仲間、敵のスポナーを順に配置します。
4. `DefineUI()` で UI を生成します。

[SceneStage](../../ToyKit/include/KitScene/Stage/SceneStage.h) は `Layout.json` の地形・海・移動範囲・背景画像を管理します。`GetStage()` で取得できます。地形は配置物の接地処理より先に登録し、退出時には `UnloadScene()` の後で解除します。Actor の破棄は `IScene` がまとめて行います。画面効果は同じファイルから `ScenePostEffect` に読み込みます。

[SceneCharacters](../../ToyKit/src/KitScene/SceneCharacters.cpp) が所有する Agent は、プレイヤー、ゲーム側の `Update()`、NPC、仲間、敵の順で更新します。退出時は NPC・仲間・敵を先に破棄し、プレイヤーを破棄してから `UnloadScene()` を呼びます。ゲームが所有を続ける場合は `SetCharacterPlayer(player->GetBody())` で参照だけを渡します。

Scene Editor は起動時と **Refresh Assets** で `IScene::ReloadDefinitions(SceneReloadScope::SpawnAssets)` を呼びます。粒子定義を一度読み込み、同じカタログから配置物、キャラクターの飛翔体、環境プリセットと編集中の環境の粒子を更新します。手動登録した生成関数と配置済みの個体は維持されます。

## 3. 身体と行動の組み合わせ

`CharacterDesc` は C++ と JSON で共有する作品定義、`CharacterCreateInfo` は身体の生成設定、`Character` は実行時の身体です。人間も動物も同じ `Character` を使います。

`TypedAgent<Character>` を実装するクラス（単一の行動なら `Agent<Character>`、StateGraph を使う場合は `CharacterRuntime`）が身体と行動を所有します。身体の型にかかわらず、行動は `Prefab&` を介して操作できます。追跡などに必要なセンサーは身体側で有効にします。異なる身体を持つ Agent を共通に扱うときは [IAgent](../reference/toykit/03-kit-behavior.md) を使います。

StateGraph を使う場合、C++ や [Lua の Behavior](lua-behavior.md) が状況を判断し、登録済みの Action を要求します。例えば OniTaiji の Momotaro は `ToyKit.FireProjectile` を要求し、発射後の火球は群全体の周回から個別の追尾へ切り替わります。[ToyKit 設計方針](../development/design/toykit.md) で判断、発射、飛行の分担を追えます。

## 4. Scene 間の遷移

遷移する条件は、各 Scene の `ProcessInput()`/`Update()` や UI のコールバックに C++ で書きます。行き先の指定には二つの方法があります。

| 呼び出し | 行き先を決める場所 |
|---|---|
| `RequestChange("登録 ID")`、`RequestChange(std::make_unique<NextScene>())` | C++ のコード |
| `EmitSignal("イベント名")` | 遷移表。現在の Scene の登録 ID と イベント名から行き先を選びます |

[Game Flow Designer](designers/flow.md) では [FlowDocument](../../ToyKit/include/KitCore/Flow/FlowDefinition.h) を編集し、ノード座標も含めて `KitGear/GameFlow.json` に保存します。実行用の `FlowDefinition` には開始シーンと遷移表だけを渡します。`game_entry::ProjectData::Mount` を使う作品にこのファイルがあると起動時に読み込み、`ConfigureGame` の戻り値より、ファイルに指定した開始 Scene を優先します。コードだけで組み立てる場合は `flow.StartFlow()` に渡せます。`EmitSignal()` はイベントをキューに追加します。遷移条件は配送時に評価されます。実例は [OniTaiji のフロー定義](../../Game/OniTaiji/KitGear/GameFlow.json) を参照してください。

---

## 5. まとめ: 「ゲームを作る」とは

上記の基本形（Scene 4フェーズ + IAgent/IBehavior + Scene 遷移）が土台としてできあがっている。
ここから先、具体的なゲームを作る作業は主に:

1. 新しいキャラが要れば、既存Behaviorの使い回し or 新規Behaviorを書く（[prefab.md](prefab.md) のチェックリスト参照）
2. 新しいSceneが要れば、4フェーズを埋める
3. Scene遷移・スポーン条件をゲームの仕様に合わせて書き足す

の3つを積み重ねていくことになる。土台側（Prefab/IAgent/IBehavior/ISceneの4フェーズ）に新しい
概念を足すのは、既存の型で表現できない・2件目以降の本当の利用者が出てきたときだけでよい。
