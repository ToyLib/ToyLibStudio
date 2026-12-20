# Game Flow Designer

[Designer 一覧](README.md)

ランチャーの **ToyLib Studio → Game Flow Designer** を選びます。リポジトリ直下からは `./build/GameApp --game FlowDesigner` で起動できます。

## 登録したシーンをフローに追加する

1. Studio 管理中のゲームで `ConfigureGame` に `flow.RegisterScene<EndingScene>();` などを追加し、ビルドします。
2. 開発者モードを有効にし、ランチャーの「今回の起動」で **Full** を選んでゲームを起動します。コマンドラインでは `--gear full` を指定します。登録 ID が `Ending` なら、シーンに移動しなくても `Studio/Scenes/Ending/` が作られます。Studio Config で Scenes の保存先を変更した場合はその設定に従います。Kit 単体、Debug、開発者モードが無効な場合、または `Studio/` のないゲームでは自動作成しません。
3. Game Flow Designer で既存のフローを開き、左側の **AVAILABLE SCENES** から **+ Ending** を選びます。編集中なら **Refresh** で未保存の変更を残したまま候補を更新できます。
4. 必要な線をつないで **Save** を押します。候補に表示されただけではフローは変わりません。

候補はフォルダ名から取得します。C++ で登録を外してもフォルダは残るため、現在も登録している ID を選んでください。

## 最初の接続

1. ゲームを選びます。新規作成時は Studio の Scenes ディレクトリからノードを作ります。**Add scene** で追加する場合はゲームで登録したシーン ID を入力します。
2. 開始ノードを選んで **Start scene** を押します。
3. 遷移元で **+ Signal** を押してゲームが送る名前を入力します。Signal の右端の丸を遷移先へドラッグするか、**To** から選びます。接続は **Remove route** で削除できます。
4. **Save** で `Game/<ゲーム名>/Studio/GameFlow.json` に保存し、ゲームを再起動します。上書き時は元ファイルのバックアップを作成します。外部でフローが変更された場合は **Reload** で読み直してください。

ゲームは現在のシーン ID と Signal 名の組み合わせで遷移先を決めます。大文字と小文字は区別します。同じシーンでの Signal 名の重複、空欄、接続先の未指定は保存時にチェックします。

## ゲーム側

`GameApplication` は `ConfigureGame` でシーンを登録した後、定義があればその初期シーンを使います。ファイルがない場合は従来どおり戻り値の ID から開始します。戻り値を空にすると定義ファイルが必須になります。未登録のシーン ID はゲームの起動時に検出します。

## RequestChange と EmitSignal の使い分け

遷移先をどこで決めたいかに応じて、処理ごとに選べます。[OniTaiji のタイトル画面](../../../Game/OniTaiji/src/TitleScene.cpp) で「次へ進む」を選んだときの例です。

**C++ で行き先を固定する**場合は、登録済みのシーン ID を渡します。動作確認のために特定のステージへ直接移動するときや、エラー時にタイトルへ戻すときに使います。

```cpp
RequestChange("Field");
```

**ツールで行き先を変更できるようにする**場合は、ゲームで起きたことを Signal 名で伝えます。

```cpp
EmitSignal("Start");
```

[OniTaiji のフロー定義](../../../Game/OniTaiji/Studio/GameFlow.json) では `Title` の `Start` を `Prologue` に接続しています。会話の終了時には `EmitSignal(signal)` で Scenario Designer の Signal をそのまま渡せます。

どちらも遷移を予約できれば `true` を返します。`EmitSignal` に対応する接続がなければ `false` を返し、新しい遷移を予約しません。

試すには Title の Start の接続先を Story に変えて保存し、OniTaiji で「次へ進む」を選びます。元に戻すには Prologue につなぎ直して保存します。
