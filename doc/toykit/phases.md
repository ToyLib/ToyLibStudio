# シーン内のフェーズ遷移

シーンの `Layout.json` と同じディレクトリに `Phases.json` を置くと、入場時に
`initial` で指定したフェーズが始まります。ファイルのないシーンにはフェーズがありません。

[鬼退治の草原](../../Game/OniTaiji/KitGear/Scenes/Field/Phases.json)では、
`Exploration` の `count` を 10 から 3 に変えてシーンに入り直すと、
3 体目の撃破で師匠が登場します。会話本文と選択肢は
[MasterTalk](../../Game/OniTaiji/KitGear/Scenarios/MasterTalk.json) で編集します。

## C++ と JSON の対応

[PhaseDesc.h](../../ToyKit/include/KitPhase/PhaseDesc.h) に定義と状態名、[PhaseController.h](../../ToyKit/include/KitPhase/PhaseController.h) に実行時の API があります。通常は [IScene::SetPhases](cpp-scene-api.md) で定義を渡します。

| Phases.json | C++ |
|---|---|
| `initial` | `PhaseDocument::initial` |
| `phases` の各項目 | `PhaseDefinition` |
| `spawners` / `npcs` | 配置 ID ごとの `SpawnerState` / `NPCState` |
| `transitions` の `event`、`filter`、`count` と `next` | `PhaseTransition{.next = next, .when = {event, filter, count}}` |
| `events` の Talk | `PhaseTalk` |

単独で使う場合、`PhaseController::Start()` は定義を検証します。例外時は直前の実行状態が残ります。配置 ID と会話イベントの照合には `PhaseDocument::ValidateReferences(spawnerIds, npcIds, hasScenario)` を使います。`IScene` はこの照合も自動で行います。

## 遷移条件

各フェーズの `transitions` に次の形式で条件を追加します。

- `{"event":"Character.Died","filter":{"role":"Enemy"},"count":10,"next":"MasterEvent"}` は敵の死亡だけを10回数えます。
- `{"event":"Scenario.Finished","filter":{"eventID":"Intro"},"next":"Battle"}` は Intro の会話が完了すると遷移します。

`filter` は指定したすべての項目が型と値の両方で一致する条件です。省略すると名前だけで判定します。`count` は正の整数で、既定値は 1 です。回数は遷移ごとに保持し、フェーズに入るたびにリセットします。

配送時には通常の Slot に通知してから、遷移条件を記載順に調べます。フェーズが遷移した場合は同じイベントで GameFlow を遷移させません。同じフレームで複数の敵が倒れても、次のフェーズには持ち越しません。

`next` は同じファイルの `phases` に定義した ID です。

## 出現状態

フェーズを使うシーンでは、Layout Designer で全スポナーの `id` と全 NPC の `targetId` に固有の名前を付けます。敵の種類や NPC の型が同じでも配置ごとに状態を指定できます。フェーズを使わないシーンでは通常のレイアウト配置が有効です。

```json
{
  "spawners": { "Forest": "Paused", "Arena": "Once" },
  "npcs": { "Master": "Present" }
}
```

| 対象 | 状態 | 動作 |
|---|---|---|
| 敵 | Active | 空き枠と再出現タイマーに従って生成する |
| 敵 | Paused | 現在の敵を残し、生成とタイマーを止める |
| 敵 | Inactive（既定） | 残っている敵を退場させ、生成枠を初期化する |
| 敵 | Once | 各生成枠に一度だけ生成する。再度使うには Inactive を経由する |
| NPC | Present | 未配置なら登場し、登場中なら位置や状態を引き継ぐ |
| NPC | Absent（既定） | 登場中なら退場する |

ボスを一体だけ出すにはスポナーの出現地点を一つにして `maxAlive` を 1 にします。シーン退出時に出現状態と撃破数はリセットされます。

## 会話

`events` の `trigger: "Talk"` はそのフェーズ中だけ有効です。`target` に Present の NPC の配置 ID、`scenario` にイベント ID、`playerRole` にプレイヤーの役名、`prompt` に案内文を指定します。配置 ID は NPC の会話中の役名にも使われます。操作ボタンは自動で付きます。`radius` の既定値は 2、`requireGrounded` は false です。シーン側で会話枠と操作可能な CharacterRuntime を用意します。
