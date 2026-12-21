# 標準 Lua Behavior ライブラリ

[Character Designer](designers/character.md#プリセットを試す) で State を選び、**Behavior → Preset** の候補一覧を開く。各行の **[Lua]** が標準スクリプト。**[C++]** は登録済みの C++ 実装を示す。

- 名前や用途で探すときは、検索欄に日本語の表示名、ID、説明、利用条件、カテゴリ、タグ、必要な Action の一部を入力する。英字の大文字と小文字は区別しない。半角スペースで区切ると、すべての語を含む候補に絞り込める。
- **All categories** と **All tags** からそれぞれ1つ選べる。例えば **Personality** と **Animal** で絞り、さらに `後ずさり` と入力すると **Shy** が残る。**Clear** で検索条件をすべて解除する。
- 候補にマウスを置くと、説明、利用条件、必要な Action を確認できる。選択中のキャラクターで利用できない候補は灰色で表示され、マウスを置くと理由が分かる。対象や経路の有無は実行時の設定に依存する。
- 検索中は現在の割り当てが維持される。候補を選ぶと下書きに反映される。**State parameters** で値を調整し、**Play** で確認する。独自の判断を加えるときは **Preset options → Convert to Lua** で作品側に複製する。

## プリセット一覧

名前から Lua、設定から既定値と入力範囲を定義した JSON を開ける。各 ID には `ToyKit.Preset.`、表中の Action には `ToyKit.` が付く。例えば `ToyKit.Preset.Flee` が判断し、`ToyKit.Flee` が移動を実行する。

### Basic — 基本動作

| 名前 | 動作と利用条件 | 必要な Action | タグ |
|---|---|---|---|
| [Idle](../../ToyKit/Assets/Behaviors/Idle.lua) · [設定](../../ToyKit/Assets/Behaviors/Idle.json) | 待機する。対象・経路は不要。 | `Idle` | Idle, Animation |
| [Wander](../../ToyKit/Assets/Behaviors/Wander.lua) · [設定](../../ToyKit/Assets/Behaviors/Wander.json) | 出現地点を中心に徘徊する。対象・経路は不要。 | `Idle`, `WalkToOffset` | Movement, Random, Home |
| [Patrol](../../ToyKit/Assets/Behaviors/Patrol.lua) · [設定](../../ToyKit/Assets/Behaviors/Patrol.json) | Layout の巡回グループを順に歩く。経路がなければ待機する。 | `Idle`, `Patrol` | Movement, Route |
| [ReturnHome](../../ToyKit/Assets/Behaviors/ReturnHome.lua) · [設定](../../ToyKit/Assets/Behaviors/ReturnHome.json) | 初期位置に帰還する。標準では Enemy・Companion 用。帰還後の遷移には `ToyKit.AtHome` を使う。 | `ReturnHome` | Movement, Home |
| [FollowLeader](../../ToyKit/Assets/Behaviors/FollowLeader.lua) · [設定](../../ToyKit/Assets/Behaviors/FollowLeader.json) | リーダーに追従する。Companion 専用。追従先を設定する。 | `Idle`, `FollowLeader` | Movement, Companion, Leader |

### Reaction — 対象への反応

Reaction と Personality は指定した対象との水平距離で判断する。視界センサーは不要。対象が未設定・非アクティブ・撃破済みなら待機する。表の距離は既定値。

| 名前 | 動作と利用条件 | 必要な Action | タグ |
|---|---|---|---|
| [WatchTarget](../../ToyKit/Assets/Behaviors/WatchTarget.lua) · [設定](../../ToyKit/Assets/Behaviors/WatchTarget.json) | 8 m 以内で注視する。範囲を出たら最後の向きを保つ。 | `Idle`, `FaceTarget` | Target, Observation |
| [Flee](../../ToyKit/Assets/Behaviors/Flee.lua) · [設定](../../ToyKit/Assets/Behaviors/Flee.json) | 4 m 以内で背を向けて逃げ始め、10 m 以上離れると止まる。逃走開始距離を安全距離より小さくする。 | `Idle`, `Flee` | Target, Movement, Escape |
| [KeepDistance](../../ToyKit/Assets/Behaviors/KeepDistance.lua) · [設定](../../ToyKit/Assets/Behaviors/KeepDistance.json) | 3 m 未満で後退し、7 m を超えると前進する。最短距離から最長距離の範囲に入るとその場で注視する。 | `Idle`, `FaceTarget`, `AdjustDistance` | Target, Movement, Distance |

### Personality — 個性のある振る舞い

| 名前 | 動作と利用条件 | 必要な Action | タグ |
|---|---|---|---|
| [Shy](../../ToyKit/Assets/Behaviors/Shy.lua) · [設定](../../ToyKit/Assets/Behaviors/Shy.json) | 3 m 未満で後ずさりし、7 m を超えるとついていく。移動を始めると両距離の中間の 5 m まで動く。 | `Idle`, `FaceTarget`, `AdjustDistance` | Target, Movement, Distance, Animal |
| [Curious](../../ToyKit/Assets/Behaviors/Curious.lua) · [設定](../../ToyKit/Assets/Behaviors/Curious.json) | 10 m 以内で歩み寄り、2 m 以内で観察する。相手がさらに近づいても後退しない。 | `Idle`, `FaceTarget`, `AdjustDistance` | Target, Movement, Observation, Animal |

## 標準プリセットを追加する

[ToyKit/Assets/Behaviors](../../ToyKit/Assets/Behaviors) に同名の `.lua` と `.json` を置く。JSON の `id` は `ToyKit.Preset.<ファイル名の拡張子を除いた部分>` とする。`requiredActions` に Lua が要求する Action を列挙し、調整可能な項目は `defaults` と `fields` に定義する。

検索用の項目は `displayName`（表示名）、`category`（分類）、`tags`（文字列の配列）、`requirements`（利用条件）。どれも省略できる。カテゴリとタグの選択肢は各 JSON から自動的に集める。利用条件の文は説明用で、実際の利用可否はキャラクターの Role と登録済み Action に基づく。
