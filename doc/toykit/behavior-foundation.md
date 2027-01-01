# Behavior の Action 割り当て

StateGraph の State ID を設定単位とする。behavior は再利用可能な定義 ID、implementation は実装選択、parameters は数値設定、actionBindings はスロット名から装備 Action ID への上書きとする。同じ定義を複数 State から利用できる。独立した設定 ID は導入しない。

## 定義と解決

- CharacterRegistry の BehaviorSpec に actionSlots を集約する。標準35種の JSON が役割、表示名、許可する Action プリセット、既定 ID、必須性を定める。標準の固定 requiredActions 宣言を廃止する。直接 ID を呼ぶ独自 Lua・C++ は直接依存を宣言する。
- State ごとに上書きと既定を合成し、直接依存と合わせて必要 ID を重複なく求める。存在、プリセット一致、Player 制限は各利用キャラクターの装備に対して検証する。未知スロット、必須の空指定はエラー。未指定なら既定を使用する。
- C++ と Lua の RequestSlot は同じ解決済み ID を通常の実行許可検査へ渡す。引数、ハンドル、完了判定、結果通知、抽選順序を保つ。直接 Request は作品固有処理で使用できる。
- CharacterAPI、Designer、Lua 解析、自動装備、プレビューが同じ定義を参照する。編集用コピーもスロットを保持する。保存と復元は ToyKit が担当する。

## 移行と検証

1. 全作品の State 別の必要 Action、実装、使用キャラクターを記録する。
2. 型、登録、解決、保存、実行 API を整備する。
3. 標準定義と両実装を移行し、作品データを監査する。割り当てを変更しない State は上書きを省略する。直接登録の挙動差を確認し、同等のものだけ統合する。
4. Designer、検証ツール、生成物、文書を更新する。旧形式の読み替えを設けない。
5. 全作品の移行前後を比較し、差し替え、型不一致、保存再読込、C++ と Lua の実行をテストする。新しい AI は別フェーズとする。

## 設定例

[回り込み攻撃](../../ToyKit/Assets/Behaviors/StrafeAndAttack.json) の `attack` スロットは `Melee` の技を受け付ける。既定は `ToyKit.Melee`。猿吉の技を使う場合、State は次のように設定できる。

```json
{
  "id": "Battle",
  "behavior": "ToyKit.Preset.StrafeAndAttack",
  "implementation": "Lua",
  "actionBindings": {
    "attack": "OniTaiji.SpinSweep"
  }
}
```

`ctx:requestSlot("attack")` と `ctx.RequestSlot("attack")` はどちらもこの State で `OniTaiji.SpinSweep` を実行する。追跡や回り込みには既定の割り当てを使う。他の State で同じプリセットを選んでも、この上書きは適用されない。グラフを共有している場合は、すべての利用者がその技を持つ必要がある。

### C++ からの登録

`CharacterModule` の `RegisterBehaviors` では `Behavior<MyBehavior>().Slot("attack", {"攻撃", "Melee", "ToyKit.Melee"})` のように宣言する。グラフでは `graph.State("Battle").Behavior<MyBehavior>().BindAction("attack", "OniTaiji.SpinSweep")` で上書きする。直接呼び出す ID だけを `RequiredActions()` に列挙する。実装を切り替える場合は同じスロット名を使う。

### 任意スロット

`required` は省略時に true になる。必須で `default` がない場合（Caster の cast1 など）は State の actionBindings に指定する。候補表示の DefaultActionIds() は既定の依存だけを返し、ResolveActions() は必須割り当てを検証する。`false` の場合は State で空文字を指定すれば既定の割り当ても解除できる。Lua は `ctx:hasSlot("extra")`、C++ は `ctx.HasSlot("extra")` で割り当てを確認する。Lua の `requestSlot` には名前を文字列リテラルで渡す。スロットを変更したときはプレビューを停止して再生し直す。

### 移行後の登録

- 巡回は `ToyKit.Preset.Patrol` に統一した。標準素材をマウントしない環境でも同じ ID で C++ の巡回を使用できる。巡回 Action の ID は `ToyKit.Patrol`。
- `ToyKit.Idle` は入場・復帰時に待機を要求し、遷移条件用の delay を持つ。`ToyKit.Preset.Idle` は毎回の更新で待機を要求する。両者の実行タイミングは維持している。
- 既存の State は定義側の既定値を使う。キャラクターの `actionDefinitions` にスロット情報を複製しない。標準プリセット JSON の固定 `requiredActions` は読み込みエラーとなる。
