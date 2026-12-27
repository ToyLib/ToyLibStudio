# Game Flow Designer

[Designer 一覧](README.md)

ランチャーの **ToyKit Gear → Game Flow Designer** を選びます。リポジトリ直下からは `./build/ninja-debug/GameApp --game FlowDesigner` で起動できます。

## ゲーム全体から会話まで移動する

上部で作品を選び、左のプロジェクトツリーで編集対象を選びます。矢印で枝を開閉し、名前をクリックして画面を切り替えます。右側のパンくずから上位の階層に戻れます。

| 階層 | 鬼退治の例 | 編集内容 |
|---|---|---|
| 1　ゲーム | OniTaiji | 開始シーンとシーン遷移 |
| 2　シーン | Field | フェーズ遷移グラフ、初期フェーズ、遷移条件、出現マトリクス |
| 3　フェーズ | MasterEvent | 天候・時刻・BGM、敵・NPC の出現状態、シナリオトリガー |
| 4　シナリオ | MasterTalk | セリフ、選択肢、演出、イベント発行 |

全体図のシーンをダブルクリックすると第2層に移動します。遷移グラフではカードをクリックすると右側に遷移条件を表示し、ダブルクリックすると第3層を開きます。シナリオトリガーの **シナリオを開く** でも第4層に移動できます。ツリーでは台本に丸印が付きます。独立した台本は左下の **シナリオライブラリ** から作成・編集できます。[フェーズと会話の操作ガイド](scenario.md)も参照してください。

フェーズ詳細の左上にある **環境** で、天候・時刻・[BGM](../phases.md#フェーズ開始時の-bgm) をそれぞれ **シーンの基本設定** または **フェーズ固有** から選びます。固有の天候は開始時に即時切り替え、固有の時刻は時・分と補間秒数（0 秒で即時）を指定します。遷移グラフ右側でも同じ[環境設定](../phases.md#フェーズ開始時の天候と時刻)を編集できます。

ツリーの星印は未保存の変更です。シーン名の「＋」はフェーズ未作成、「！」は読み込みエラーです。第2層と第3層は同じ Phases.json の下書きを共有し、どちらから保存してもそのシーンの変更がまとめて反映されます。台本とゲーム全体のフローは個別に保存します。

**イベント定義 → Signal / Slot** では保存済みの参照を検索できます。**開く** で該当するシーン遷移、フェーズ遷移、会話の発行箇所へ移動します。イベント定義の編集中は保存か破棄が必要です。下書きと参照が一致しない場合は移動を中止します。C++、Lua、状態グラフの参照は所在の表示のみです。

Asset Browser で GameFlow.json、Phases.json、会話の JSON を開くと、それぞれの編集画面から開始します。

## 鬼退治にフィールドを追加する

草原と同じルールのステージを作る場合は、`KitGear/Scenes/Field` を新しい ID のフォルダに複製し、配置とフェーズを編集します。HUD も複製する場合はファイル名と内部の ID を新しいシーンに合わせます。**AVAILABLE SCENES** から新しい ID を追加し、行き先と戻り先、プレイヤー死亡時と生成失敗時の遷移をつないで保存します。

[GameApp.cpp](../../../Game/OniTaiji/src/GameApp.cpp) の `SetDefaultFlowScene<onitaiji::FieldScene>()` により、次回起動時に GameFlow.json の未登録ノードを FieldScene として登録します。フォルダだけのシーンは対象外です。Title と Prologue は明示登録した専用クラスが優先されます。共通クラスは受け取った ID を基底の `IScene(id)` に渡します。

## 専用クラスのシーンをフローに追加する

1. KitGear 管理中のゲームで `ConfigureGame` に `flow.RegisterScene<EndingScene>();` などを追加し、ビルドします。
2. 開発者モードを有効にし、シーン編集に対応したゲームを起動します。登録 ID が `Ending` なら、シーンに移動しなくても `KitGear/Scenes/Ending/` が作られます。Gear Config で Scenes の保存先を変更した場合はその設定に従います。Kit 単体、Debug、開発者モードが無効な場合、または `KitGear/` のないゲームでは自動作成しません。
3. Game Flow Designer で既存のフローを開き、左側の **AVAILABLE SCENES** から **+ Ending** を選びます。編集中なら **Refresh** で未保存の変更を残したまま候補を更新できます。
4. 必要な線をつないで **Save** を押します。候補に表示されただけではフローは変わりません。

候補はフォルダ名から取得します。C++ で登録を外してもフォルダは残るため、現在も登録している ID を選んでください。

## 最初の接続

1. ゲームを選びます。新規作成時は Studio の Scenes ディレクトリからノードを作ります。**Add scene** で追加する場合はゲームで登録したシーン ID を入力します。
2. 開始ノードを選んで **Start scene** を押します。
3. 遷移元で **+ Event** を押し、カテゴリからイベントを選びます。条件に使う項目にチェックを入れ、値と回数を指定します。ゲーム固有のイベントは先に [イベント定義](../../reference/toykit/04-kit-event.md) で保存します。イベントの右端の丸を遷移先へドラッグするか、**To** から選びます。接続は **Remove route** で削除できます。
4. **Save** で `Game/<ゲーム名>/KitGear/GameFlow.json` に保存し、ゲームを再起動します。上書き時は元ファイルのバックアップを作成します。外部でフローが変更された場合は **Reload** で読み直してください。

右側のシーン遷移グラフが収まらない場合は、縦横のスクロールバーやホイールで表示範囲を移動できます。背景のドラッグでも移動できます。表示範囲の変更は保存対象になりません。

ゲームは現在のシーン ID と イベント条件の組み合わせで遷移先を決めます。大文字と小文字は区別します。同じシーンでの イベント条件の重複、空欄、接続先の未指定は保存時にチェックします。

## ゲーム側

`GameApplication` は `ConfigureGame` でシーンを登録した後、定義があればその初期シーンを使います。ファイルがない場合は従来どおり戻り値の ID から開始します。戻り値を空にすると定義ファイルが必須になります。共通クラスを指定していないゲームでは、未登録のシーン ID を起動時に検出します。

## RequestChange と EmitSignal の使い分け

遷移先をどこで決めたいかに応じて、処理ごとに選べます。[OniTaiji のタイトル画面](../../../Game/OniTaiji/KitGear/Menus/TitleMenu.json) では、メニューデザイナで「次へ進む」にイベント `OniTaiji.Started` を設定しています。以下は C++ から遷移を指定する場合の例です。

**C++ で行き先を固定する**場合は、登録済みのシーン ID を渡します。動作確認のために特定のステージへ直接移動するときや、エラー時にタイトルへ戻すときに使います。

```cpp
RequestChange("Field");
```

**ツールで行き先を変更できるようにする**場合は、ゲームで起きたことを イベント条件で伝えます。

```cpp
EmitSignal("OniTaiji.Started");
```

[OniTaiji のフロー定義](../../../Game/OniTaiji/KitGear/GameFlow.json) では `Title` の `OniTaiji.Started` を `Prologue` に接続しています。会話終了時には `Scenario.Finished` が発行されます。必要に応じて `eventID` で台本を指定します。

`RequestChange` は遷移予約の成否を返します。`EmitSignal` は登録済みのイベントをキューに入れ、戻り値はありません。遷移先は配送時に決まります。

試すには Title の OniTaiji.Started の接続先を Field に変えて保存し、OniTaiji で「次へ進む」を選びます。元に戻すには Prologue につなぎ直して保存します。

## C++ からフローを編集する

編集には [FlowDocument](../../../ToyKit/include/KitCore/FlowDefinition.h) を使います。`CanAddScene(id)` で ID の形式と重複を確認し、`AddScene(id, x, y)` で追加します。開始シーンが未設定なら、追加したシーンが開始地点になります。

`RemoveScene(id)` はそのシーンに向かう遷移も削除します。開始シーンを削除した場合は、保存前に `initial` を指定し直してください。`ParseFlowDocument` と `FlowJson` で文字列と相互変換し、ファイルには `ReadFlowDocument` と `SaveFlow` を使います。`Build()` はノードの座標を除いた実行用の `FlowDefinition` を返します。実行時は `ParseFlow` または `ReadFlow` から直接この定義を取得できます。イベント定義は `EventDocument::Build(base)` で登録済みの定義と統合し、`FlowDocument::Validate(&registry)` と `FlowDefinition::Validate(&registry)` で同じ条件を照合します。

### プロジェクトの一括検証

ゲーム名を選び、**Validate saved project** で保存済みのフローを検証します。シーンフォルダ、フェーズの配置 ID、会話先の台本、イベント定義を照合します。フローで未使用のシーンのフェーズや未参照の台本も検査します。編集中の下書きは含みません。

**Signal / Slot** と一括検証の両方で、シナリオトリガーが参照している台本の送信範囲を確認できます。たとえば Field の MasterEvent で MasterTalk が `OniTaiji.GoSnow` を Phase 宛てに送ると、Field から Snow へのシーン遷移には届きません。イベント名とフィルターが一致する遷移について、発行する台本とノード、送信範囲、遷移先を警告に表示します。ほかの発行元から届く可能性があるため、保存は可能です。

C++ では `project.Validate(events)` で定義を検証し、`project.ScenarioTransitions()` の各要素に `Warning(events)` を呼びます。空文字列は送信範囲の不一致がないことを表します。C++ や Lua が動的に開始する台本や、実行中のイベント回数までは判定しません。

C++ では `FlowProject` に `flow`、`scenes`、`scenarios` を設定して `Validate(events)` を呼びます。ファイルを使う場合は `ReadFlowProject(game)` と `ProjectEvents(game)` で構築できます。コードでだけ登録するシーンや台本、イベントがあれば、検証前に C++ 側で追加してください。
