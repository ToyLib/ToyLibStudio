# 鬼退治　山岳と猿吉の実装計画

[全体計画](onitaiji.md) · [鬼ヶ島と羅刹丸](onitaiji-rasetsumaru.md)

雪原で翡翠を救った桃太郎が峠を登り、山頂で猿吉の棒術に挑む。勝利後は師匠を通じて鬼ヶ島へ渡る。シーン ID は `Mountain`。中ボスは敵定義の [猿吉](../../../Game/OniTaiji/KitGear/Characters/Sarukichi.json) を使う。以下の地形、開戦条件、技構成は初版の提案とする。

## プレイヤーの進行

| 場所 | 目印と行動 | 進行条件 |
|---|---|---|
| 雪原 | 翡翠を倒し、師匠に「山岳へ向かう」と伝える | 草原へ戻る、雪原に残る選択肢も維持 |
| 登山口 | 正面の尾根にかがり火が見える。山道に沿って登る | 入場時に猿吉は出さない |
| 中腹 | 折り返しの道で通常敵と戦うか、かわして進む | 撃破数は問わない。山頂へ向かう道を見失わない |
| 峠の入口 | 師匠から棒術の注意を聞き「猿吉に挑む」を選ぶ | 見送り中は探索を続けられる |
| 山頂 | 平らな広場で猿吉の三連突きを横にかわし、攻撃後に反撃する | 猿吉を倒すと師匠との会話が解放される |
| 山頂の師匠 | 呪いが解けたことを聞き、鬼ヶ島へ渡るか、山岳に残るか、雪原へ戻る | 残った場合も再度話せる。猿吉は再出現しない |

雪原は通常敵10体の撃破、山岳は山頂への到達と開戦の選択で進む。初版の山岳では猿吉を敵としてのみ配置する。鬼ヶ島では既存の SarukichiCompanion が参加する。恒久的な加入管理、帰還先の進行保存、師匠の戦闘参加は別途扱う。雪原に戻ると現行のシーン再生成に従い探索から再開するため、選択時に案内する。

## Phase 1　山道と山頂を歩けるようにする

- Game/OniTaiji/KitGear/Scenes/Mountain に Layout、Environment、Audio、HUD、Phases を作る。[FieldScene](../../../Game/OniTaiji/src/FieldScene.h) の生成、カメラ、道具、魔法と共有所持品を使う。開発用にシーンを単独起動し、接続が完成するまで雪原から鬼ヶ島への現行経路を保つ。
- 山岳専用の完成地形は未配置。[地形定義例](../../../Game/OniTaiji/KitGear/Terrain/Field.terrain.json) を参考に独立した高さマップを試作し、実行時の接地・描画を確認する。既存の草原と雪原の地形ファイルは変更しない。
- 登山口、折り返し、峠、広場を一続きにする。Tree、Brick、Campfire を目印と境界に使い、登り坂の先から次の火が見えるようにする。広場は直径30を仮値とし、外周からのカメラ距離とノックバック分を確保する。落下死は導入しない。

**完了条件**　通常移動で山頂まで往復できる。斜面での接地、曲がり角での視界、カメラの地面へのめり込み、外周からの復帰を実機で確認する。

## Phase 2　猿吉との決闘を成立させる

[雪原のフェーズ](../../../Game/OniTaiji/KitGear/Scenes/Snow/Phases.json) と [鬼ヶ島の開戦](../../../Game/OniTaiji/KitGear/Scenes/Onigashima/Phases.json) を参考に、まず既存の Sarukichi と [行動グラフ](../../../Game/OniTaiji/KitGear/StateGraphs/Sarukichi.json) をそのまま使う。

| フェーズ | 有効な配置と操作 | 次のフェーズ |
|---|---|---|
| Exploration | 中腹に既存の通常敵を少数配置。峠の Master に MountainGate を割り当てる | 開戦選択で OniTaiji.StartMountainDuel を発行 |
| MidBoss | 通常敵は ExitStage、師匠の会話を停止。SarukichiBoss を Once、出現地点1か所、上限1体で生成 | 今回の猿吉の撃破で MasterEvent |
| MasterEvent | 通常敵と中ボスの生成を停止。Master に MountainMasterTalk を割り当てる | 進路を選ぶまで維持 |

- 通常敵の退場や同時撃破で勝利しないようにする。発行元の絞り込みが定義だけで足りない場合は、[鬼ヶ島](../../../Game/OniTaiji/src/OnigashimaScene.h) と同じく OnEnemySpawned で個体 ID を控え、定義 ID と両方が一致したときだけ専用イベントを発行する。
- 敗北とプレイヤー生成失敗は雪原と同じくタイトルへ戻す。相打ちは敗北優先。猿吉が生成できない場合はタイトルへ戻れる案内を出す。中ボス専用の再挑戦や大型ボス用の複数部位判定は初版の対象外。

**完了条件**　開戦を見送ってから再度選択できる。開始通知を重ねても猿吉は1体。通常敵の再出現、他の敵の死亡による進行、師匠の重複がない。勝利、敗北、相打ち、生成失敗を個別に確認する。

## Phase 3　雪原と鬼ヶ島を接続する

- [SnowMasterTalk](../../../Game/OniTaiji/KitGear/Scenarios/SnowMasterTalk.json) の3番目を「山岳へ向かう」に変更。雪原の師匠は峠で暴れる猿吉について話す。[Events](../../../Game/OniTaiji/KitGear/Events.json) と [GameFlow](../../../Game/OniTaiji/KitGear/GameFlow.json) に OniTaiji.GoMountain を追加する。
- Snow → Onigashima の暫定経路を削除し、Mountain → Onigashima に OniTaiji.GoOnigashima を移す。雪原への帰還は OniTaiji.GoSnow を再利用する。ポーズメニューに山頂戦を飛ばす経路を作らない。
- [ScenarioTests](../../../tests/Studio/ScenarioTests.cpp) と [OniTaijiEventSmoke](../../../tests/Smoke/OniTaijiEventSmoke.cpp) の分岐を同じコミットで更新する。

**完了条件**　タイトル → 草原の犬丸 → 雪原の翡翠 → 山岳の猿吉 → 鬼ヶ島の羅刹丸 → タイトルを通せる。所持品の維持、雪原から草原への帰還、山岳に残ってからの再会話、雪原への帰還も確認する。

## Phase 4　棒術の予兆と攻撃判定を合わせる

現状は HP100、基礎ダメージ15、前方の攻撃判定1個、Orc_Battle を使用している。[モデル](../../../Game/OniTaiji/Assets/Sarukichi/Sarukichi.gltf) の攻撃クリップを実際に再生し、棒先の軌道と到達距離を測ってから有効区間を決める。

| 技 | 初版の使い方 | 回避と反撃 |
|---|---|---|
| TripleThrust | 正面への三連突き。突きごとに有効区間を分ける | 初段の前に向きを固定し、横移動で後続を避けられるようにする |
| SpinSweep | 密着時の薙ぎ払い。回転前に棒を引く | 後退で射程外に出られるようにする |
| Overhead | 振りかぶりの長い縦の一撃 | 横へかわした後に通常攻撃が間に合う隙を置く |

猿吉専用の Lua と行動グラフで距離と直前の技から選択する。既存アクションで表現できない場合に限り OniTaiji 側に技を登録し、生成 API と参照検証を更新する。共通の Orc_Battle と仲間の猿吉は変更しない。PoleVault は斜面や外周での着地を確認できるまで保留する。

**完了条件**　[CharacterWorkflow](../../../tests/Smoke/CharacterWorkflow.cpp) で各区間の重複命中防止、三連突き途中の離脱、被弾中断、死亡後の判定解除を確認する。実機で正面・側面・壁際から予兆を判別でき、回避後に反撃できる。

## Phase 5　通しプレイと調整

- [PhaseControllerTests](../../../tests/Smoke/PhaseControllerTests.cpp) でフェーズごとの配置、遷移条件、退場通知の扱いを固定する。シーン・行動定義の保存と再読み込み、全体ビルド、CTest、OpenGL の通常経路と --boss を実行する。
- 山道の所要時間、迷った地点、三連突きの被弾数、回復消費、討伐時間を記録する。坂で仲間が止まる場合はまず道幅や勾配を直す。技の見づらさ、射程、硬直を調整してから HP を見直す。
- 各 Phase で実装・関連テスト・確認結果をまとめてコミットする。自動テストの直接ダメージによる撃破と、手操作での討伐結果は分けて記録する。

**完了条件**　デバッグ移動なしで山岳を攻略でき、既存の草原帰還、鬼ヶ島での連続再挑戦と勝利会話にも回帰がない。

### Phase 1 の記録

山岳専用の高さマップと登山道を追加。登山口から山頂までの高低差は16。OniTaijiEventSmoke GL --mountain で実際の衝突地形を97地点で照合した。

### Phase 2 の記録

山頂で師匠との会話から猿吉戦を開始。山道の Dino と Orc は開戦時に退場する。単独起動で開戦見送り、再操作、別個体の死亡、猿吉の単独出現と撃破後の師匠再登場を確認した。
