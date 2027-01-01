# Phase 3 複数技の戦闘判断

標準プリセットは C++ と Lua の双方で提供する。StateGraph の actionBindings で既存の Melee / Cast を割り当て、作品固有の技名は Game に閉じる。Battle の移動・離脱設定、Action、モーション、遷移は維持する。

| プリセット | 対象 | 選択と時間管理 |
| --- | --- | --- |
| MultiMelee | Sarukichi | 1.8 以内で closeAttack、それ以外は attack。開始した通常技の次は確率で finisher。猿吉は確定追撃、終了後 0.6 秒加算、拒否時 0.15 秒待機 |
| StrafeAndAttack | SarukichiCompanion | 標準は従来のランダム方向。交互モードは右から開始、攻撃終了と移動拒否で反転。4 以内で待機と並行して回り込み、至近技の連続要求を抑制 |
| Caster | MagakageBoss | Alternate は近接から開始。4 術を順に挟み、待機と回り込みを含む経過が 1.7 秒を超えると詠唱優先。射程 14 |
| Caster | CalamityAwakened | AfterCycle は初回 0.6 秒待ち、2 術一巡後に 0.8 秒加算。射程 12 内で近接が届かなければ先頭の術に戻る |

Caster は詠唱のみの CastOnly にも対応する。cast1 を必須とし、任意の cast2〜4 は未設定を飛ばす。近接未設定なら詠唱のみ。技順は開始成功時に進め、Running / Suspended 中は再要求しない。確定分岐では乱数を追加消費しない。

## 移行と検証

敵猿吉、仲間猿吉、術者の順に移行し、各専用 Lua と定義を削除する。Designer は型付きパラメータを編集する。全グラフの解決、保存・再読込、距離境界、攻撃順、待機、拒否と対象喪失時の挙動を検証する。
