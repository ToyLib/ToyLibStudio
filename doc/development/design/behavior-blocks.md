# 敵の行動を部品に分ける（第1段階）

**状態: 実装済み。** 分割の前後で、12通りの構成の遷移一覧（`CompositeBehavior::Describe`）が一致することを確認した。

もとは Character Designer で行動を追加・削除できるようにするための下準備として行った。**この段階では挙動も JSON も Character Designer の画面も変えない。** `ToyKit/KitCharacter` の状態機械の組み立て方だけを整理する。

対象は敵のみ。非戦闘 NPC は別の実装（`FleeBehavior`）を使っているので触らない。

## 部品

| 枠 | 部品 | 持つ状態 | 今の設定との対応 |
|---|---|---|---|
| 普段の行動（必ず一つ） | 待機 | Idle | `Routine::Idle` |
| | 徘徊 | Idle, Wander, Return | `Routine::Wander` |
| | 逃走 | Idle, Wander, Return, Alert, Flee, Observe | `Routine::Flee` |
| 戦闘に入るきっかけ | 発見 | なし | `CombatTrigger::OnSight` |
| | 被弾 | なし | `CombatTrigger::OnDamage` |
| 戦闘の土台（きっかけがあれば必ず） | 追跡と攻撃 | Chase, Attack | |
| 攻撃後の動き | 離脱 | Retreat, CombatObserve | 常に有り |
| | 横移動 | Strafe | 常に有り |

様子見（CombatObserve）は離脱の後にしか入らないので、離脱の一部にする。被弾と死亡の演出は行動ではないので `MakeCombatAgent` に残す。

## ファイル

| ファイル | 中身 |
|---|---|
| `CharacterFactory.cpp` | 本体の生成と初期姿勢・被弾・死亡処理の設定 |
| `Routines.cpp` | 待機・徘徊・逃走の選択と `BuildCombatBehavior` による組み立て |
| `CombatBehavior.cpp` | 発見と被弾、追跡と攻撃、離脱、横移動 |

第1段階の部品はクラスにせず、状態と遷移を登録する関数にする。

```cpp
// 普段の行動。発見の遷移を先に登録できるよう、状態の一覧と配線を分けて返す。
struct RoutineBlock
{
    std::vector<CombatState> states; // 発見で戦闘に入れる状態
    CombatState home;                // 戦闘が終わったら戻る状態
    std::function<void(CombatBehavior&)> add;
};

struct AfterAttack
{
    bool retreat = true;
    bool strafe = true;
};
```

組み立てはこの順になる。

```cpp
const auto routine = SelectRoutine(desc);
auto ai = std::make_unique<CombatBehavior>(desc, routine.home);
if (desc.trigger == CombatTrigger::OnSight) AddSightTrigger(*ai, routine.states, range);
routine.add(*ai);
```

## 守ること

1. **遷移の登録順**: 同じ状態からの遷移は、先に登録したものが勝つ。順序は「戦闘終了（`lost`）→ 発見 → 各行動の遷移」を保つ。
2. **乱数を呼ぶ回数**: 時間の抽選、徘徊先、横移動の左右、二択の抽選の順と回数を変えない。確率が0か1の場合は乱数を呼ばない。
3. **被弾通知の接続順**: 行動側（`OnStart`）が先、演出側（`MakeCombatAgent`）が後。
4. **固定値**: 即逃走 0.70、負傷時 0.95、安全距離 15、帰還速度 3、各状態の時間は定数のまま移す。調整項目にするのは第2段階以降。
5. **徘徊半径**: 逃走型で半径が0以下なら 3 を使う。

## 今の遷移（移した後も同じになること）

上から順に判定する。

### 普段の行動

| 部品 | 元 | 先 | 条件 |
|---|---|---|---|
| 発見 | 待機は Idle。徘徊は Idle, Wander, Return。逃走は全6状態 | Chase | 視界にあり、戦闘終了距離より近い |
| 徘徊 | Idle | Wander | 時間経過 |
| 徘徊 | Wander | Idle | 時間経過 |
| 徘徊 | Return | Idle | 出現地点に到着 |
| 逃走 | Idle, Wander | Flee または Alert（抽選） | 発見、かつ近すぎない |
| 逃走 | Alert | Return / Idle / Flee / Observe | 見失う / 近すぎる / 再逃走距離内か時間経過で視認 / 時間経過 |
| 逃走 | Idle | Wander | 時間経過、かつ近すぎない |
| 逃走 | Wander | Idle | 時間経過、または近すぎる |
| 逃走 | Flee | Return / Idle / Observe | 見失う / 近すぎる / 時間経過 |
| 逃走 | Observe | Return / Flee / Return | 見失う / 時間経過で再逃走距離内 / 時間経過で安全距離より遠い |
| 逃走 | Return | Observe / Idle | 安全距離以内 / 出現地点に到着 |

待機の部品は遷移を持たない。

### 戦闘

| 部品 | 元 | 先 | 条件 |
|---|---|---|---|
| 土台 | 全戦闘状態 | home | 対象がいない、撃破、戦闘終了距離以上 |
| 土台 | Chase | Attack | クールダウン経過、かつ攻撃距離内 |
| 土台 | Attack | Chase | 攻撃を始められなかった |
| 土台 | Attack | Chase | 硬直が解け、攻撃距離の2倍より遠い |
| 攻撃後 | Attack | Retreat または Strafe（抽選） | 硬直が解けた |
| 離脱 | Retreat | CombatObserve | 時間経過 |
| 離脱 | CombatObserve | Strafe または Chase（抽選） | 時間経過 |
| 横移動 | Strafe | Chase | 時間経過 |

## 部品が無い場合の行き先

第1段階では両方とも常に有効だが、配線はこの形で書いておく。

| 離脱 | 横移動 | 硬直が解けた後 | 様子見の後 |
|---|---|---|---|
| あり | あり | 抽選で Retreat / Strafe | 抽選で Strafe / Chase |
| あり | なし | 抽選で Retreat / Chase | Chase |
| なし | あり | Strafe | — |
| なし | なし | Chase | — |

登録していない状態へ遷移を張ると `OnStart` の `assert` に当たるので、遷移は部品の有無を見てから登録する。

## 確認方法

1. 遷移に名前（`lost`、`sight` など）を付け、`CompositeBehavior::Describe` で状態ごと・判定順に出力する。
2. 普段の行動（待機・徘徊・逃走・半径0の逃走）ときっかけ（なし・発見・被弾）の12通りを、分割の前後で比べる。
3. 条件の中身と Action の引数は出力では比べられないので、Ninja（徘徊・発見）、Bunny（逃走・被弾）、Dino（待機・発見）を **Test AI** で動かして確認する。

遷移の名前は、後で **Test AI** に「なぜ切り替わったか」を出すのにも使える。

## この後の方針

Character Designer で行動を追加・削除する案（第2段階）は取り下げた。Character Designer は ToyKit の標準キャラクターの見た目と数値を決めるところまでとし、行動の選択と組み立てはプログラムで書く。

- キャラクターJSON（version 5）は `type`、`routine`、`trigger` を持たない。
- シーン登録時に行動を解決し、`CharacterTemplate` を `MakeEnemyFactory` や `MakeNPCFactory` に渡す。
- この分割でできた部品は、プログラムから行動を組み合わせるときの土台にする。
