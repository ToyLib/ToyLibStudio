# C++ でシーンと進行を組む

ここでの「C++ だけ」は、ゲームのルールと配置を C++ で定義し、Designer や Lua を使わない構成です。モデルや画像などの素材は別に用意します。

## どこに何を書くか

シーン内で定義を参照するときは `IScene::Paths()` を使います。単独シーンは `Init` から `Unload` まで、`GameApplication` は `InitGame` から `ShutdownGame` までマウントを固定します。シーン遷移中も同じ作品の定義と素材を参照します。配置を変える場合は利用を終了してから再マウントしてください。

| 実装場所 | 主な API | 用途 |
|---|---|---|
| `GameApplication::ConfigureGame` | `flow.RegisterScene<T>()` | シーンを登録し、開始シーン ID を返す |
| `IScene::DefineEnvironment` | `SetEnvironment`, `SetAudio` | 環境と音声設定 |
| `IScene::DefineWorld` | `RegisterPlayer`, `RegisterNPC`, `RegisterEnemy`, `SetLayout`, `SetSpawnDifficulty`, `SetPhases`, `RegisterScenario` | 生成方法、配置、進行、台本を登録 |
| `IScene::OnLayoutLoaded` | `FindMarker`, `GetSceneLayoutDesc` | 確定した配置を参照 |
| `IScene::SpawnCharacters` | `SpawnLayoutPlayer`, `SetPlayer`, `RegisterNPCInteraction` | プレイヤー生成と NPC 操作の登録。この後に NPC と敵が配置される |
| `IScene::DefineUI` | `SetHudLayout`, `Hud`, `StandardHud::Slots` | HUD と操作案内 |
| `IScene::ProcessInput` / `Update` | `ProcessPlayerInput`, `RequestChange`, `EmitSignal` | 入力、ゲームルール、進行 |
| `IScene::UnloadScene` | 自前の状態を解除 | シーン所有のキャラクターは解放済み |

[IScene.h](../../ToyKit/include/KitScene/IScene.h) と [StarRelay の RunScene.cpp](../../Game/StarRelay/Scenes/RunScene.cpp) が実装の参照先です。StarRelay の配置や行動はすべて C++ で定義しています。

## C++ と Gear で定義を共有する

ゲームの設定値と検証規則は ToyKit の型と API で共有します。C++ は直接設定値を渡せます。Gear は編集中の値を保存 API に渡し、JSON への変換と保存前の検証を ToyKit が行います。読み込んだ設定は C++ と同じ実行処理に渡します。

| 対象 | 実行時に使う型 | C++ 側の入口 | Gear の保存先となる API |
|---|---|---|---|
| 配置 | `SceneLayoutDesc` | `SetLayout` | `SaveSceneLayout` |
| 敵の難易度 | `SpawnDifficultyDesc` | `SetSpawnDifficulty` | `SaveSpawnDifficulty` |
| HUD | `HudLayoutDesc` | `SetHudLayout` | `SaveHudLayout` |
| ゲーム進行 | `FlowDefinition` | `StartFlow` | `SaveFlow` |

編集だけに必要な情報は文書側で管理します。例えば `FlowDocument` のノード座標は `Build()` で実行用の定義に渡しません。`SpawnDifficultyDocument` は複数のプリセットと保存競合の検出に使う原文を保持し、`Selected()` で選択中の倍率を取り出します。C++ で倍率を指定したシーンではプロジェクトの倍率を重ねて適用しません。

## シーン間の移動

`GameApplication` では `ConfigureGame` でシーンを登録し、開始 ID を返します。シーンから直接移動するときは `RequestChange("Snow")` を呼びます。管理プロジェクトに GameFlow.json がある場合はその定義が使われます。

自分で `GameFlow` の起動を管理する場合は、登録後に `FlowDefinition` を作り `StartFlow` に渡せます。下の関数はそれぞれ独立した使用例です。

```cpp
#include "KitCore/Flow/FlowDefinition.h"
#include "KitScene/IScene.h"
#include "KitScenario/Phase/PhaseController.h"
#include "KitScenario/ScenarioPlayer.h"

namespace example {
using namespace toy::kit;

FlowDefinition MakeFlow()
{
    FlowDefinition flow;
    flow.initial = "Field";
    flow.scenes["Field"].routes.push_back({{"OniTaiji.GoSnow"}, "Snow"});
    flow.scenes["Snow"].routes.push_back({{"OniTaiji.GoField"}, "Field"});
    flow.Validate();
    return flow;
}

PhaseDesc MakeFieldPhases()
{
    PhaseDesc doc;
    doc.initial = "Exploration";
    auto& field = doc.phases["Exploration"];
    field.spawners["Camp"] = SpawnerState::Active;
    field.transitions.push_back({.next = "MasterEvent", .when = {"Character.Died", {{"role","Enemy"}}, 10}});

    auto& talk = doc.phases["MasterEvent"];
    talk.spawners["Camp"] = SpawnerState::Paused;
    talk.npcs["Master"] = NPCState::Present;
    talk.interactions["Master"] = true;
    talk.events.push_back({.target = "Master", .scenario = "MasterTalk",
                           .playerRole = "Momotaro"});
    return doc;
}

ScenarioDesc MakeTalk()
{
    ScenarioDesc talk;
    talk.eventID = "MasterTalk";
    talk.start = "ask";
    auto& line = talk.lines["ask"];
    line.speaker = "師匠";
    line.text = "雪原へ行くか？";
    line.choices = {"行く", "まだ行かない"};
    line.routes = {{.emission = EventEmissionDesc{.event = "OniTaiji.GoSnow"}}, {}};
    return talk;
}
// キャラクターの生成関数と配置はゲーム側で用意する。
class FieldScene : public IScene
{
protected:
    void DefineWorld() override
    {
        RegisterScenario(MakeTalk());
        SetPhases(MakeFieldPhases());
    }
};
} // namespace example
```

## シーン内の進行

`DefineWorld()` で `SetInitialPhase(id)` を呼ぶと、定義をそのまま使って開始地点だけを選べます。GameFlow で指定した再開地点が優先されます。

`DefineWorld()` で `SetPhases(PhaseDesc)` を呼ぶと、そのシーンの Phases.json を読みません。省略した場合は [Phases.json](phases.md) を使います。配置は別に選べるので、`SetLayout()` と Layout.json のどちらとも組み合わせられます。

上の例は進行部分の抜粋です。実行には次の準備が必要です。

1. 敵スポナーの `id` を `Camp`、NPC の `targetId` を `Master` に設定します。すべての敵スポナーと NPC に固有の配置 ID が必要です。
2. プレイヤーを `SpawnLayoutPlayer()` で生成し、HUD に `DialogueBox` と `InteractionHint` を配置します。
3. C++ だけで作る場合は `ConfigureGame` で `flow.GetEventRegistry().Register({"OniTaiji.GoSnow"});` と同様に GoField も登録します。[鬼退治](../../Game/OniTaiji/KitGear/Events.json) では JSON から登録するので C++ 側の登録は不要です。`OniTaiji.GoSnow` を受け取る `FlowDefinition` を使います。フェーズ内の イベント遷移があれば先に処理されます。

配置確定後にフェーズ定義と配置 ID が検証されます。エラー時は `LayoutBlocked()` が true になり、敵と NPC の配置が抑止されます。10 体撃破の集計、出現状態の変更、会話の紐付けはシーンが行います。

## 会話

`Dialogue()->SetCaption(text)` は標準 HUD の `DialogueBox` に入力を占有せずに1ページの字幕を表示します。空文字で消去し、`Caption()` で表示中の字幕を取得します。通常会話が始まると字幕は解除されます。会話中と閉じる演出中は更新を受け付けないため、表示したい間は毎フレーム呼び出します。

`RegisterScenario(ScenarioDesc)` はシーンごとに台本を登録します。フェーズの Scene Slot、`RegisterScenarioSlot()`、`DialogueController::Play()` はまず登録済みのイベント ID を探し、未登録の ID だけファイルから探します。全台本を登録すれば Scenarios ディレクトリは不要です。シーンを退出すると登録が解除されます。

演出の途中で会話を開始する場合は、`DefineUI()` で `PrepareStagedDialogue()` を呼びます。Layout の配役と固定カメラを準備できると、シナリオ ID を受け取って開始の成否を返す関数が得られます。準備失敗時は空の関数です。関数はシーンを参照するため、アンロード時に破棄してください。[序章と終幕](../../Game/OniTaiji/src/StoryScene.cpp) は PhaseStart の通知まで待ち、夜は照明と配役を切り替えてから同じフレームで会話を開始します。

`SetupStagedDialogue()` はフェーズ開始時の配役を参照し、指定した二人のうち一人だけが Present なら、開始待ちが0秒でも単独会話を選びます。Designer からそのフェーズを直接開始した場合も同じです。直接一人の演者を映す場合は `Dialogue()->PlaySolo(eventID, {actorID, handle})` を使います。台本の先頭行に演者を指定したカメラと有効な視点マーカーが必要です。演者の向きは維持され、後続行のカメラ指定で寄り引きできます。再生できない場合は `false` が返ります。[鬼退治の終幕](../../Game/OniTaiji/KitGear/Scenes/Ending/Phases.json) では帰郷の会話終了後に BGM を止め、暗転中に師匠だけを残して [夜の独白](../../Game/OniTaiji/KitGear/Scenarios/MasterNight.json) を再生します。

通常の行は `routes` を 1 件、選択肢がある行は選択肢と同じ件数だけ指定します。終了する行は `.routes = {{}}` と書けます。不正な台本や同一シーンでの C++ 登録の重複は登録時に例外になります。

会話表示を独自に管理する場合は `ScenarioPlayer::Play()` に `ScenarioDesc` を直接渡すこともできます。

## 配置完了時の処理

`OnCharactersPlaced()` は SpawnCharacters とレイアウト配置の後、DefineUI の前に呼ばれます。配置なしでも呼ばれます。生成演出中の仲間は PlacedPrefab で取得し、再開位置を調整できます。

## 配置 ID で個体を操作する

`IScene::PlacedActor(id)` と `PlacedPrefab(id)` は Layout の targetId に対応するハンドルを返します。使用時に Resolve() を確認してください。Actor のみの配置では Prefab は空です。`SetPlacementActive(id, active)` はメッシュの表示とコライダーを一緒に切り替えます。どちらかが見つからない場合は変更せず false を返します。配置座標をキーにした FindPreviewTarget は編集時のプレビュー用です。

### プレイヤーカメラの設定

`BindPlayerCamera(app, body, control)` は解決済みの `PlayerControlDesc` から Orbit の距離倍率
`orbitDistanceScale`、Follow の距離・高さ・注視点距離（`followDistance`、`followHeight`、
`followTargetDistance`）を適用する。`inheritFollowView` が有効なら、Follow が使用中のときに
Orbit へ切り替える際、位置と注視点を引き継ぐ。作品ごとの値は Character Designer で設定する。
