# 村の進行と動作確認

村の物語順は `Game/OniTaiji/KitGear/Scenes/Village/Phases.json` の遷移から
`PhaseDesc::ProgressionOrder()` で求めます。F9 と再挑戦では開始フェーズを確定した後、
`VillageScene::RestoreVillage()` がその位置までの桃、回想、戦闘の進行を復元します。

`StoryProgress` はお婆さんの発見から大鬼撃破までの最新の節目を一つ保持します。
通常進行では各イベントの完了時に節目を更新します。直接開始では
`RestoreVillagePhase()` に通過したフェーズを順に渡します。
`VillageEntry()` は同じ対応表から村への再入場先を返します。
独立して調べられる手がかりと三地域の浄化は個別に記録します。

この復元方法は村の必須イベントが一本道であることを前提とします。
任意の分岐を加える場合は、一覧で先に並んだ分岐を自動的に達成扱いしないよう、
分岐の選択状態を個別に記録してください。

## OpenGL での確認

ビルド先で次のコマンドを実行します。

- `./OniTaijiEventSmoke GL --phase-start` で直接開始時の進行状態と村への再入場先を確認します。
- `./OniTaijiEventSmoke GL --village` で撃破を制御し、仲間の復帰と第二幕終了までの遷移を確認します。
- `./OniTaijiEventSmoke GL --village-combat` で通常の攻撃と回復による戦闘を確認します。勝敗は AI の行動にも左右されます。
- `--village-field-last` と `--village-snow-last` で別の巡回順と敗北後の再挑戦を確認します。

## 帰村後の食卓

[Direction.json](../../Game/OniTaiji/KitGear/Scenes/Village/Direction.json) の `Supper` は
食卓の中心 `SupperTable` を原点にした8ショットです。椀は現在、卓の中心から Z 方向に 2.04 離れています。
`Fall` から `Land` まで花びらを動かし、`Steam` で椀から湯気を出します。
台詞と効果の実装は VillageSupper.cpp にあります。32 秒で SupperOver を送り、縁側に切り替わるまで最後の構図を保ちます。

`./OniTaijiEventSmoke GL --supper` はテスト用コピーで演出データを保存・再読込し、
落下中の再開始、台詞、花びら、湯気、カメラの連続性と縁側への遷移を確認します。

## 縁側と翌朝

縁側のカメラは `PorchCenter`、三獣の見送りと余韻は `CoastRoad`、散策への復帰は桃太郎の位置を原点にします。
免許皆伝と別れの会話は引き続き Phases.json の FinalLesson と UntilNextTime が開始します。
MorningSendoff のカメラと三獣の動きは並行して進み、14 秒で退場、2.5 秒後に散策へ戻ります。
`./OniTaijiEventSmoke GL --sendoff` で退場中の再開始、三獣の動きと操作復帰を確認できます。
