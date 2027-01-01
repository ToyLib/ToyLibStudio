# Phase 4　段階変化と威嚇逃走

ToyKit に Lua と C++ の標準プリセットを2つ追加する。作品の技 ID は StateGraph の actionBindings にだけ置く。既存の Action、モデル、判定、遷移、パラメーター形式は維持する。移行時に各作品専用 Lua と定義を削除する。

## PhasedMelee（Combat）

羅刹丸の Battle は ToyKit.Battle を使用する。attack と任意の alternateAttack を交互に使い、HP 比率が lowHpRatio 以下なら技終了と待機後に一度だけ強化する。任意の phaseChange（PlayMotion）を射程より優先し、開始に失敗したら retrySec 後に再試行する。強化後の初手は大技。attackRange 以内で specialAttack（Melee）、それより遠く leapRange 以内なら leapAttack（LeapAttack）を選ぶ。未設定の技は飛ばし、通常技に戻れるようにする。大技間の通常技数は specialInterval、待機は attackCooldownSec に phaseCooldownScale を掛け、大技後だけ specialExtraCooldownSec を足す。技順は開始成功時だけ進め、Running と Suspended 中は待つ。

## ThreatenAndFlee（Reaction）

海苔子の Roam は ToyKit.Flee と会話の Push / Pop を維持する。待機時は巡回経路を優先し、それ以外は IdleVariation の抽選と再生を共有する。対象の喪失・停止範囲を先に判定し、threatenRange 以内で待機動作を中止して相手を向き、単発 PlayMotion の threaten を要求する。開始後は振り抜いてから逃げ、拒否なら即座に逃げる。rearmRange 以上または対象喪失で再使用可能にする。逃走と観察の抽選順、観察終了後の再逃走条件を保つ。

## 検証

距離・HP 境界、拒否、待機、再入場、会話復帰を重点に比較する。両言語の解決、保存と再読込、全グラフの監査、GL スモークテストを行う。Designer の Lua 編集テストを作品専用 Behavior から独立させる。
