# KitScenario でセリフとナレーションを再生する

会話の例は [MasterTalk.json](../../../Game/OniTaiji/KitGear/Scenarios/MasterTalk.json)、ナレーションの例は [Prologue.json](../../../Game/OniTaiji/KitGear/Scenarios/Prologue.json) を参照してください。

```json
{
  "eventID": "MasterTalk",
  "start": "arrival",
  "nodes": [
    { "id": "arrival", "text": "雪が降り始めた。", "next": "offer" },
    {
      "id": "offer",
      "speaker": "師匠",
      "text": "支度はよいか？",
      "defaultChoice": 1,
      "choices": [
        { "text": "行く", "event": "OniTaiji.GoSnow" },
        { "text": "あとで" }
      ]
    }
  ]
}
```

- `eventID` はゲーム内で一意の空でない文字列です。ファイル名を変更してもトリガーとの対応は維持されます。
- `start` は最初のノードの ID です。各ノードに一意の `id` と本文 `text` を指定します。
- `speaker` は表示する名前です。省略すると本文だけを表示します。本文中の改行は `\n` で指定できます。
- `next` は次のノードの ID です。既に読んだノードにも戻れます。
- `payload` には [イベント定義](04-kit-event.md) に合う項目と値を指定します。発行する `event` がある行または選択肢で使えます。
- `event` は会話完了時に `Scenario.Finished` に続いて発行する登録済みイベント名です。`next` とは同時に指定できません。省略すると終了時には `Scenario.Finished` だけを発行します。
- `choices` がある場合は最後のページで選択肢が表示されます。各選択肢に `text` を付け、分岐先や終了通知は選択肢ごとに指定します。
- `defaultChoice` は初期選択の番号です。先頭が `0` で、省略すると先頭が選ばれます。上の例では `1` を指定して「あとで」を選択しています。Game Flow Designer では対象の選択肢の **Default** をオンにします。

## 配置したNPCに話しかける

[フェーズの Scene Slot](../../toykit/phases.md#npc-の操作をフェーズで切り替える) で `Interaction.Activated` の配置 ID と開始する台本、プレイヤー役を指定します。HUD Designer の **標準HUDを追加** から「操作案内」と「会話枠」を配置します。会話枠がない間は Scene Slot からの会話が始まりません。

C++ でフェーズを使わない場合は、配置 ID のある NPC に操作を設定し、`DefineUI()` で `RegisterScenarioSlot({"Master", "MasterTalk", "Momotaro"})` を呼びます。フェーズの Slot は自動登録されます。会話中とカメラ復帰中は操作を抑止します。

## 二人の会話をシーンから再生する

[DialogueController](../../../ToyKit/include/KitScenario/Dialogue/DialogueController.h) は、メッセージ、選択肢、会話カメラ、環境の切り替えと復帰後の通知をまとめて扱います。[標準HUD](08-kit-hud.md#標準hudと予約id) の `DialogueBox` を配置すると、HUD 適用後にシーンから取得できます。

会話前に復帰先をそろえるには、`Play` の前に `dialogue->PrepareReturnView(*orbit, "GrandmotherApproach", "GrandmotherFocus")` を呼びます。第2引数は視点、第3引数は注視点のシーンマーカー ID です。追従カメラと現在のビューをその場で変更するため、会話の直前に入る演出にも同じ構図を使えます。会話中、一時視点の使用中、マーカーが見つからない場合、視線の水平方向を決められない場合は変更せずに `false` を返します。

```cpp
// mHero と mMaster は配置済みの二人の TargetHandle。
auto* dialogue = Dialogue();
const bool started = dialogue && dialogue->Play("MasterTalk", {"Momotaro", mHero}, {"Master", mMaster});
```

- 演者 ID はシナリオの `lookAt.actor` と合わせます。台本に `staging` があればその基本構図を使います。指定がない台本では第5引数の [DialogueShotDesc](09-kit-cutscene.md) を使います。
- `Supports(id)` は台本が登録されていて必要な選択肢を表示できるかを確認します。演者やカメラの状態は再生開始時に照合します。
- `Play` は再生中、対象やシナリオの欠落、選択肢リストの不足、カメラを取得できない場合に false を返します。開始に失敗した場合の遷移先はゲーム側で決めます。
- カメラ復帰中も `IsPlaying()` は true です。復帰後に一度だけ終了イベントが届きます。会話中はゲームが一時停止し、B での終了は無効です。
- `Cancel()` とシーン退出では終了イベントを送らず、選択肢とメッセージを閉じてカメラを戻します。シーンが所有するため、退出後はポインターを使えません。

自動開始は [PrologueScene](../../../Game/OniTaiji/src/StoryScene.cpp)、話しかけでの開始は [FieldScene](../../../Game/OniTaiji/src/Field/FieldScene.cpp) を参照してください。

## ScenarioPlayer を直接使う場合

シーンのメンバーに `toy::kit::ScenarioPlayer` を持たせます。再生前に `MessageBoxActor` に `ChoiceListActor` を接続します。会話中にゲームを止める場合は両方の `pauseGame` を有効にしてください。

```cpp
// シーン初期化時に解決した台本を GetScenario で参照する。
// ConfigureGame で flow.GetEventRegistry().Register({"OniTaiji.TalkRequested"}); を実行しておく。
auto& bus = GetEventBus();
auto* trigger = master.CreateEventTrigger(bus, {.event = bus.Registry().Make("OniTaiji.TalkRequested")});
ConnectSlot("OniTaiji.TalkRequested", [this](const auto&)
{
    mScenario.Play(GetEventBus(), *mDialogue, GetScenario("MasterTalk"), {});
});
```

`ScenarioCatalog` は `Register(ScenarioDesc)` で台本を登録し、`Contains(id)` と `Get(id)` で検索します。同じ ID の再登録は例外になり、元の台本はそのまま残ります。

編集や一括検証では `ReadScenarios(paths)` を使います。戻り値の `files` にファイルごとの ID とエラー、`definitions` に有効な台本が入ります。走査後の外部変更を取り込むには再走査します。`PhaseFile::Save(paths, events)` は保存直前に台本ディレクトリを走査します。

`IScene` は定義のマウントがある場合、`DefineWorld()` の前に `SceneDefinitionResolver::Scenarios()` で `DefinitionPaths::Scenarios` 以下の JSON を再帰的に読み込みます。フェーズ検証と会話再生は `GetScenario(eventID)` で同じ台本を参照します。`RegisterScenario` で登録した台本が同じ ID のファイルより優先されます。形式が不正なファイルはログに記録して除外し、重複した ID は無効にします。`Get` は未登録または無効な ID に対して例外を投げます。Field ではシーンを読み直すと変更が反映されます。

`LoadScenario` は読み込み失敗時や未定義の分岐先がある場合に例外を投げます。鬼退治では [StoryScene.cpp](../../../Game/OniTaiji/src/StoryScene.cpp) から演出付き会話をセットアップします。再生中はプレイヤーとボックスを保持し、同じプレイヤーで別の会話を開始しないでください。中断時は先に `ScenarioPlayer::Cancel()` で進行を止めてからボックスを閉じます。

## セリフに合わせて環境を切り替える

```json
{
  "id": "dusk",
  "text": "日が暮れてきた。",
  "environment": { "id": "Night" },
  "next": "evening"
}
```

標準の `DialogueBox` では自動で接続されます。直接再生する場合は `ScenarioPlayer::Play` の第5引数にシーンの `EnvironmentHandler()` を渡します。カメラ指定が不要な場合は第4引数を `{}` にします。各ノードのカメラ指示と本文表示の前に、再生中のシーンの [環境プリセット](../../toykit/field.md#シーンごとの環境プリセット) を即時に適用します。未指定なら維持、`Default` なら標準環境に切り替わります。読み込みに失敗した場合はログを出し、会話を継続します。

## セリフに合わせてカメラを切り替える

[Prologue.json](../../../Game/OniTaiji/KitGear/Scenarios/Prologue.json) の会話ノードには、任意で `camera` を追加できます。

```json
{
  "id": "dumplings",
  "speaker": "桃太郎",
  "text": "ばあさまのきびだんごです。",
  "camera": {
    "position": "HeroCloseUp",
    "lookAt": { "actor": "Momotaro", "marker": "Camera" },
    "duration": 0.65
  },
  "next": "share"
}
```

- `position` はシーンの `Layout.json` にある Marker の ID です。向きは注視先から決まります。
- `lookAt.actor` は演者の ID です。表示する話者名とは独立しており、別の人物の反応も映せます。
- `lookAt.marker` はその演者のキャラクター定義にある地点の ID です。指定した ID が見つからない場合は直前の構図を維持します。
- `lookAt.offset` は注視点に加えるワールド座標の差分です。省略時はゼロです。Marker 未指定時は演者の原点を使います。
- `duration` は移動秒数です。省略または 0 なら即座に切り替えます。移動中に次の指定が来ると、その時点の構図から新しい移動を始めます。
- `camera` のないノードは直前の演出を継続します。Marker や演者が見つからない場合はログを出し、会話は続きます。

標準の `DialogueBox` では二人の演者が自動で登録されます。直接再生する場合は `DialogueShot::Begin` の後、`ScenarioPlayer::Play` の第4引数に次のコールバックを渡します。シーンとショットは会話終了まで保持してください。

```cpp
mShot->CameraHandler(*this, {{"Momotaro", mHero}, {"Master", mMaster}})
```

演者は `TargetHandle` で登録します。移動の開始時に注視点を決め、カメラ到着後は演者の位置に追従します。終了時に `DialogueShot::Return` を呼ぶと会話開始前の視点に戻ります。

### キャラクターの固定 Marker

[桃太郎の定義](../../../Game/OniTaiji/KitGear/Characters/Momotaro.json) では、次のように顔の中心を指定しています。

```json
{
  "markers": [
    { "id": "Camera", "position": [0, 2.3, 0] }
  ]
}
```

OniTaiji では会話用の注視点に `Camera` という名前を推奨します。予約名ではないため、シナリオの `lookAt.marker` で明示的に指定します。

ID はキャラクターごとに一意にします。座標は Actor の原点を基準にし、メッシュの縮尺を適用した後の単位で指定します。たとえばモデル倍率 0.1 の桃太郎にも高さ 2.3 を直接設定できます。配置時の Actor の倍率・回転・移動は反映されます。ボーンの動きには追従しません。

`FindMarkerWorldPosition("Camera")` はワールド座標を返します。該当する地点がない場合は `std::nullopt` を返します。

## 二人の会話演出

`ScenarioDocument::staging` は台本単位の任意の `ScenarioStaging` です。`Build()` が検証し、`ScenarioDesc::staging` に渡します。編集と保存には `ScenarioFile` を使います。

- `staging` がある台本では `shot` が必須です。`DialogueController::Play` が自動で適用します。セリフの `camera` があればその行で切り替えます。`PlaySolo` は先頭行のカメラを使います。
- `firstXZ`、`secondXZ`、`secondScale`、`light`、`sound`、`particles`、`message`、`returnView`、`motion`、`glow` は個別に省略できます。指定したグループ内の項目はすべて必須です。シーン側が必要なグループを確認し、配置、動作、音、表示と復元を担当します。
- 基本構図の例は [HisuiArrives](../../../Game/OniTaiji/KitGear/Scenarios/HisuiArrives.json)、配置と照明は [SnowGuardian](../../../Game/OniTaiji/KitGear/Scenarios/SnowGuardian.json)、発光は [PeachResonance](../../../Game/OniTaiji/KitGear/Scenarios/PeachResonance.json)、動作と復帰視点は [GrandmotherAwakens](../../../Game/OniTaiji/KitGear/Scenarios/GrandmotherAwakens.json) を参照してください。
