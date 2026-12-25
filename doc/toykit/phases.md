# シーン内のフェーズ遷移

シーンの `Layout.json` と同じディレクトリに `Phases.json` を置くと、入場時に
`initial` で指定したフェーズが始まります。ファイルのないシーンにはフェーズがありません。

[鬼退治の草原](../../Game/OniTaiji/KitGear/Scenes/Field/Phases.json)では、
`Exploration` の `enemyDefeats` を 10 から 3 に変えてシーンに入り直すと、
3 体目の撃破で師匠が登場します。会話本文と選択肢は
[MasterTalk](../../Game/OniTaiji/KitGear/Scenarios/MasterTalk.json) で編集します。

## 遷移条件

各フェーズの `transitions` に次の形式で条件を追加します。

- `{"enemyDefeats": 10, "next": "MasterEvent"}` はスポナーが生成した敵の致死ダメージを数えます。フェーズ開始時にカウントをリセットします。指定できる条件は各フェーズに一つで、値は正の整数です。
- `{"signal": "TalkEnd", "next": "Battle"}` は会話終了時の通知や `IScene::EmitSignal` を受けて遷移します。現在のフェーズに該当する遷移がなければ GameFlow に通知が届きます。

`next` は同じファイルの `phases` に定義した ID です。遷移時には元の `onExit`、移動先の `onEnter` の順で各配列を先頭から実行します。

## アクションと会話

- `{"type": "StopSpawner"}` は全敵スポナーの新規生成と再出現タイマーを停止します。出現済みの敵は行動を続けます。`StartSpawner` で再開します。
- `{"type": "SpawnNPC", "target": "Master"}` は Layout の同じ型の NPC をすべて配置します。指定した型は初回実行まで配置を保留し、再実行しても重複しません。フェーズを離れても NPC は残ります。
- `events` の `trigger: "Talk"` はそのフェーズ中だけ有効です。`target` に NPC の型、`scenario` にイベント ID、`playerRole` にプレイヤーの役名、`prompt` に案内文を指定します。操作ボタンは自動で付きます。`radius` の既定値は 2、`requireGrounded` は false です。シーン側で会話枠と操作可能な CharacterRuntime を用意します。
