# KitEvent 実装計画

基点は `main` の `e73ca0d7`。作業ブランチは `feature/kit-event`。この文書の API と JSON は実装予定の例である。

## 目的と用語

ゲーム進行を Scene（場面）、Phase（場面内の進行状態）、Event（発生した出来事）で記述する。発行元は次の場面や購読者を知らずに出来事を通知できる。

| 用語 | 責務 |
|---|---|
| Sender | 発信元のオブジェクト |
| Signal | 発信口。出来事を Event として通知する |
| Slot | 受信口。受け取った Event を処理する |
| Connection | Signal と Slot の接続。明示解除と所有者の寿命による解除を扱う |
| EventDesc / EventRegistry | 名前・説明・既定の配送範囲・付随情報の型を定義し、標準定義とゲーム固有定義を登録する |
| Event / EventFilter | 発生時のデータと、それを受け取る条件 |
| EventBus | GameFlow が所有し、宛先を解決してキューから Slot へ配送する |

局所的な通知では `Signal<T>::Connect` と同期的な `Emit` を使う。ゲーム進行やキャラクター間の通知では `EmitSignal` と `ConnectSlot` を使う。EventBus は配送を担当し、遷移条件と遷移先は PhaseController と GameFlow が管理する。

## 名前と定義

イベント名は PascalCase の `Category.EventName` とし、原則として発生済みの事実を表す。標準カテゴリは予約し、ゲーム固有イベントにはゲーム名を使う。カテゴリと配送範囲は独立させる。

| 定義候補 | 付随情報の例 | 発信元 |
|---|---|---|
| `Character.Died` | role、キャラクター定義 ID、個体 ID | CharacterRuntime |
| `Status.HPChanged` | 変更前後の HP、個体 ID | ステータス管理 |
| `Item.Collected` | itemId、取得者 ID | アイテム取得処理 |
| `Phase.Entered` / `Phase.Exited` | sceneId、phaseId | PhaseController |
| `Scene.Entered` / `Scene.Exited` | sceneId | GameFlow |
| `Scenario.LineShown` | eventID, lineId | ScenarioPlayer が各行の表示時に一度通知 |
| `Scenario.Started` / `Scenario.Finished` | eventID | ScenarioPlayer |
| `StarRelay.StarsDelivered` | 引き渡した個数 | StarRelay |

発信元を実装したものから公開する。Game、Combat、Interaction、Timer、UI も同じ規則で追加する。C++ の定数、Lua、JSON、Designer の候補と検証は同じ EventDesc を参照する。未定義名、重複登録、必須項目の欠落、型違い、未定義のフィルター項目を検出する。

## 配送と寿命

- 既定は Scene。Game はゲーム全体、Phase は現在のフェーズ、Self は発信個体、Target は指定個体、Broadcast はシーン内の全キャラクターに配送する。
- 発信時に必要な情報と所属先を記録する。破棄済みの Actor や、同じ ID で再生成された別個体には届けない。
- 発行順に配送し、配送中に追加された Event は次の配送回に回す。同一 Event を複数の Slot が購読できる。
- シーンやフェーズの終了時に、その寿命に属する接続と未配送イベントを破棄する。退出通知は存続する親の範囲に発行する。
- シーン進行イベントが Phase と GameFlow の両方に一致した場合は現行の Phase 優先を維持する。通常の購読者には通知し、同じ Event で二重遷移しない。
- 同一フレームの複数撃破は発生元のフェーズだけで数える。カウンターは遷移条件ごとに持ち、フェーズ再入場時にリセットする。

## 利用例

```cpp
ConnectSlot(Events::Character::Died, [this](const Event& event) {
    // 敵の死亡だけを集計する場合は role で絞り込む。
    RecordDeath(event);
});
EmitSignal("StarRelay.StarsDelivered");
```

JSON は発信側・受信側ともにキーを `event` に統一する。鬼退治の遷移例を示す。

```json
{
  "transitions": [
    {
      "event": "Character.Died",
      "filter": { "role": "Enemy" },
      "count": 10,
      "next": "MasterEvent"
    }
  ]
}
```

## 実装順と完了条件

1. **KitEvent 基盤**　`KitSignal` を再編し、EventDesc、標準イベント、EventRegistry、Event、EventScope を実装する。名前と型の検証、標準定義と固有定義の登録を単体テストする。
2. **EventBus**　GameFlow に所有させ、Signal／Slot、Connection、配送キュー、寿命管理を実装する。CharacterRuntime、Lua、EventTriggerComponent を移行し、EventRouter を撤去する。配送順・再入・解除・シーン切替・単独シーンのテストを行う。
3. **ゲーム進行**　EventFilter と回数条件を実装し、PhaseController、GameFlow、Scenario を移行する。専用の撃破数処理を廃止する。現在の同期的な遷移成否を使う呼び出し元を洗い出し、発行受付と遷移成立を区別する。
4. **データ駆動化**　イベント定義と参照の JSON 変換・検証を ToyKit に集約する。共通の変更検知と保存 API を使い、往復変換と不正データの拒否を確認する。
5. **Designer**　Scenario、Flow、Character の各画面でカテゴリ別選択、型に応じたフィルター編集、Signal と Slot の参照一覧、未定義イベントの診断を提供する。
6. **移行と実機確認**　鬼退治で敵10体撃破、スポーン停止、師匠登場、会話後のシーン遷移を確認する。StarRelay で星の全取得、師匠登場、引き渡し、クリアを確認する。全体ビルド、テスト、マニュアル更新を行う。

最初の実装単位は 1〜2。各段階で利用箇所とテストを同時に移行する。`EventRouter`、`BehaviorEvent`、`OnBehaviorEvent`、旧 JSON の `signal` と `enemyDefeats`、専用の `EnemyDefeated()` は残さない。`EmitSignal` は名称を維持し、配送経路を EventBus に置き換える。互換 API や旧形式の自動変換は追加しない。対象は ToyKit とそのゲーム、テンプレート、Designer。ToyLib 単独版のゲーム進行は対象外とする。
