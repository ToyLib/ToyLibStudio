# 村の進行と動作確認

村の物語順は `Game/OniTaiji/KitGear/Scenes/Village/Phases.json` の遷移から
`PhaseDesc::ProgressionOrder()` で求めます。F9 と再挑戦では開始フェーズを確定した後、
`VillageScene::RestoreVillage()` がその位置までの桃、回想、戦闘の進行を復元します。

`StoryProgress` はお婆さんの発見から大鬼撃破までの最新の節目を一つ保持します。
通常進行では各イベントの完了時に節目を更新します。直接開始では
`RestoreVillagePhase()` に通過したフェーズを順に渡します。
`VillageEntry()` は同じ対応表から村への再入場先を返します。
独立して調べられる手がかりと三地域の浄化は個別に記録します。

## 第二幕の桃の共鳴

「イベント定義」→「進行キー」→「浄化済み地域数 (PurifiedRegions)」で、`OniTaiji.RegionPurified` に「加算」1 を設定しています。守護獣との会話後、`StoryProgress::Purify` が新しい地域を記録したときだけ Game が通知します。浄化済みの地域を再訪しても増えません。

草原（Field）・雪原（Snow）・山岳（Mountain）の Phase Designer で `Revisit` の遷移を開くと、同じイベントで更新後の値が 3 以上なら `PeachResonance` に進む設定を確認できます。1、2 地域目はそのまま探索を続けます。

セーブには従来どおり場面開始時点の地域別フラグ `Purified.<地域名>` を記録します。ロードやシーン移動の後はこの集合の件数を初期値とし、イベントを再発行しません。件数は別に保存しません。

共鳴フェーズは PhaseStart で台本を再生し、終了すると `Revisit` に戻ります。桃の演出、犬丸の配置、帰村案内の有効化はゲームが担当します。F9 で共鳴から直接開始すると、3 地域を浄化済みにして再生します。

## 村の進行を復元する際の注意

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

## 清流から最終幕まで

[清流の Direction.json](../../Game/OniTaiji/KitGear/Scenes/River/Direction.json) の MorningDrift は
川上を映す 1.2 秒、桃を追う 7 秒、浅瀬での寄り 1.7 秒の順です。最初は川上、追従中は実の中心を原点にします。
0.75 秒かけて視点を戻すと散策を再開できます。桃の近くで決定ボタンを押すと、浅瀬を基準とする MorningCradle が始まります。
桃を持ち帰った記録は 8.5 秒の演出が終わった時点で更新します。

帰村後は [村の Direction.json](../../Game/OniTaiji/KitGear/Scenes/Village/Direction.json) の Peach から
FinalName まで村のワールド座標を使用します。FinalChoice では 1.5 秒後から A で抱きしめられます。
入力があるまでフェーズは進みません。回想のセピアと音は MemoryIn、MemoryOut に合わせて切り替えます。

FinalCredits は各 6 秒の 7 カットです。各ショットの開始位置からの移動と、背景・配役の切り替えは VillageCredits.cpp が担当します。
FinalSpring は子ども、庭、犬丸、空、縁側、お婆さん、村全景の順に計 36 秒です。
子ども、縁側、お婆さんのカットはそれぞれの位置を原点にし、犬丸のカットでは庭から犬丸を追います。
最後の語りと第三幕の終了画面は Phases.json で進めます。

`./OniTaijiEventSmoke GL --finale` で両シーンの保存・再読み込み、漂流中と回想中の直接再開始、
入力待ちとスタッフロール終了を確認できます。`--mercy` では通常の進行でタイトル復帰まで確認できます。

## 第三幕の出発

夜明けはお婆さんに話しかけるまで自由に動ける。DawnDumplings が完了して VillageCoastRoad に移ると、きびだんごを一度だけ受け取る。受け取り後も村を自由に歩ける。村道（CoastRoad）を通り過ぎ、海岸への出口（CoastExit）の半径3.5以内に入ると、決定操作なしで出発する。出口に入った瞬間の操作カメラの位置と向きを固定し、一行が歩く間に VillageDeparture で暗転して海岸へ移る。

黒潮の浜では Coast の Direction.json の BlackTide が桟橋から沖への視点と影の出現を制御する。中央の影は第2ショットの開始時、左右の影は Flanks の時刻に走り始める。戦闘後に舟を調べると Sailing が始まり、第1ショットの終了で離岸する。座標は停泊位置を基準とし、最後の注視点だけ Horizon を基準とする。

## 第二幕の祠と回想

Village の Direction.json では Crest が紋への寄り、NightShrine が夜の桃と祠、Unseal が封印解除と石碑、Tablet が木札の寄りを指定する。四人の誓いと木札の記憶では、暗転後のフェーズに入るまで回想の視点とセピアを保つ。River の BlackDrift は翌朝の桃と同じ追従処理を使い、Mark で黒い印の音を鳴らす。

## 村防衛の演出

Mist の Wave と Reach の間に灯籠を三列消し、Tremor の Switch で戦闘用の犬丸を退場させる。Hisui、Sarukichi、ShadowOni の開始位置と動きはゲーム側で計算し、ショットの注視点は演者を基準にする。Vision と VisionFade は師匠との対話の前後に分け、幻影が消えてから ActEnd の暗転へ進む。各波の開始、会話の開始時刻、BGM は Phases.json で管理する。
