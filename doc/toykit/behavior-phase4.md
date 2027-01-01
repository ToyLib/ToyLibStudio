# Phase 4　段階変化と威嚇逃走

ToyKit に Lua と C++ の標準プリセットを2つ追加する。作品の技 ID は StateGraph の actionBindings にだけ置く。既存の Action、モデル、判定、遷移、パラメーター形式は維持する。移行時に各作品専用 Lua と定義を削除する。

## PhasedMelee（Combat）

羅刹丸の Battle は ToyKit.Battle を使用する。attack と任意の alternateAttack を交互に使い、HP 比率が lowHpRatio 以下なら技終了と待機後に一度だけ強化する。任意の phaseChange（PlayMotion）を射程より優先し、開始に失敗したら retrySec 後に再試行する。強化後の初手は大技。attackRange 以内で specialAttack（Melee）、それより遠く leapRange 以内なら leapAttack（LeapAttack）を選ぶ。未設定の技は飛ばし、通常技に戻れるようにする。大技間の通常技数は specialInterval、待機は attackCooldownSec に phaseCooldownScale を掛け、大技後だけ specialExtraCooldownSec を足す。技順は開始成功時だけ進め、Running と Suspended 中は待つ。

## ThreatenAndFlee（Reaction）

海苔子の Roam は ToyKit.Flee と会話の Push / Pop を維持する。待機時は巡回経路を優先し、それ以外は IdleVariation の抽選と再生を共有する。対象の喪失・停止範囲を先に判定し、threatenRange 以内で待機動作を中止して相手を向き、単発 PlayMotion の threaten を要求する。開始後は振り抜いてから逃げ、拒否なら即座に逃げる。rearmRange 以上または対象喪失で再使用可能にする。逃走と観察の抽選順、観察終了後の再逃走条件を保つ。

## 検証

距離・HP 境界、拒否、待機、再入場、会話復帰を重点に比較する。両言語の解決、保存と再読込、全グラフの監査、GL スモークテストを行う。Designer の Lua 編集テストを作品専用 Behavior から独立させる。

## 移行後の設定と確認方法

- [羅刹丸](../../Game/OniTaiji/KitGear/StateGraphs/Rasetsumaru.json) は HP 60% 以下で咆哮する。強化後は 4 m 以内で三連撃、4 m を超えて 7 m 以内で跳び込みを選ぶ。通常技の交互順は大技を挟んでも変えない。再入場時は通常技を先頭に戻す。拒否後の待機と大技後の加算は秒数をマイクロ秒単位に丸め、単精度の端数がフレーム境界に影響するのを防ぐ。
- [海苔子](../../Game/OniTaiji/KitGear/StateGraphs/Noriko.json) は 2.3 m 以内で猫パンチを出す。再使用には 3.5 m 以上の距離または対象喪失が必要。variationA と variationB に座る動作と伸びを割り当て、最初だけ抽選して以後は交互に再生する。
- BehaviorProjectTests で両グラフの保存・再読込を確認する。GameplaySmoke GL では両言語の 20 Hz での咆哮再試行、強化後の技順、威嚇と再使用を検証する。character_workflow.py の GL テストでは実際の羅刹丸の攻撃と待機を確認する。
