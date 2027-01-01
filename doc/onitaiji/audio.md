# 鬼退治の音源と再生設定

作品専用素材は `Game/OniTaiji/KitGear` 配下に置き、定義では `Definitions/` からのパスを指定する。共通素材は `ToyKit/Assets/SE` の原本を `ToyKit/SE/` から参照する。

## BGM

シーンの通常曲は `Scenes/<シーン>/Audio.json`、一時的な変更は同じシーンの `Phases.json` の `bgm` に設定する。どちらも ToyKit の SceneAudio が再生する。無音の演出には Stop を指定する。通常曲は1秒、戦闘曲は0.35秒でフェードインする。

| KitGear 内の曲 | MusMus 原ファイル | 場面 | 原音の積分ラウドネス | volume |
|---|---|---|---:|---:|
| BGM/Theme/MainTheme.ogg | MusMus-BGM-161.ogg | 共通テーマ（タイトル、プロローグ、エンディング） | −8.8 LUFS | 0.12 |
| BGM/Field/Grassland.ogg | MusMus-BGM-065.ogg | 草原 | −8.8 LUFS | 0.12 |
| BGM/Field/Onigashima.ogg | MusMus-BGM-038.ogg | 鬼ヶ島上陸から門前の第三陣撃破まで、黒潮の浜 | −9.0 LUFS | 鬼ヶ島 0.13、浜 0.10 |
| BGM/Field/Village.ogg | MusMus-BGM-081.ogg | 村への帰還から夕暮れの異変まで、第三幕の夜明けの村 | −9.4 LUFS | 0.13 |
| BGM/Field/Snowfield.ogg | MusMus-BGM-112.ogg | 雪原 | −23.3 LUFS | 0.65 |
| BGM/Field/Mountain.ogg | MusMus-BGM-031.ogg | 山岳 | −12.7 LUFS | 0.19 |
| BGM/Event/Flashback.ogg | MusMus-BGM-157.ogg | 清流の桃、四人の誓い、黒い木札の回想（フェードイン0.8秒） | −12.9 LUFS | 0.20 |
| BGM/Battle/MidBoss.ogg | MusMus-BGM-196.ogg | 中ボス戦（第一幕の三獣、村の防衛戦の第一波〜第三波） | −6.0 LUFS | 0.13 |
| BGM/Battle/ActBoss.ogg | MusMus-BGM-168.ogg | 幕ボス戦（第一幕の羅刹丸、第二幕の影の大鬼） | −8.1 LUFS | 0.16 |

FFmpeg の ebur128 で全曲を測定。音源の差し替え時は、通常曲を約 −27 LUFS、戦闘曲を約 −24 LUFS とし、線形倍率を `10 ^ ((目標値 − 測定値) / 20)` で見積もる。上限は 1。プレイヤーのマスター音量と音楽音量は別に反映される。

## 効果音

| 音源 | volume | 再生箇所 |
|---|---:|---|
| Definitions/SE/Battle/SwordSwing.wav | 0.65 | 桃太郎の剣攻撃の開始 |
| ToyKit/SE/Hit.wav | 1.0 | 剣と飛翔体の命中 |
| ToyKit/SE/Cast.wav、FireCast.wav | 0.4 | 桃太郎の回復と火球の発動 |
| Definitions/SE/Steps/*.wav | 桃太郎 0.68、仲間 0.26 | 歩行・走行・横移動の接地時 |
| Definitions/SE/Environment/Fire.wav | 0.5 | 焚き火とかがり火の位置でループ |
| Definitions/SE/Event/IslandRumble.wav | 0.65 | 光の柱と影の大鬼の登場 |

技音と足音は Characters、飛翔体の命中音は Projectiles、配置音は Objects で管理する。地鳴りは VillageScene::PlayIslandRumble から ToyKit の PlaySE を一度呼ぶ。共通の決定音とキャンセル音は標準 UI の設定に従う。

### 戦闘と三獣

追加素材は 48 kHz、16 bit PCM、モノラルの WAV。Sound で生成した原音の先頭と末尾を整え、ゲーム用のピークを約 −5.4 dBFS に揃えた。表のパスは `KitGear/SE` からの相対パスで、拡張子は省略している。

| 素材 | 再生のタイミング |
|---|---|
| Battle/SwordSwingLight・SwordSwingHeavy | 桃太郎の二振り目と三振り目。通常音から順に循環 |
| Battle/SwordHitLight・SwordHitHeavy | 同じ一振りで命中したときだけ再生。通常攻撃の命中音量の75% |
| Battle/PlayerDamage | 桃太郎のHPが実際に減ったとき |
| Companion/InumaruBark・InumaruGrowl・InumaruRush | 犬丸の登場と村の夕暮れ、近接攻撃、突進開始 |
| Companion/HisuiCry・HisuiWing・HisuiFeather | 翡翠の登場、離陸と村での着地、羽根の発射。命中は共通の Hit.wav を音量0.35で使用 |
| Companion/SarukichiCry・SarukichiStaff | 猿吉の登場、棍棒の攻撃判定開始 |
| Enemy/OniRoar・OniSlam・OniStomp | 羅刹丸の咆哮と影の大鬼の出現、金棒の攻撃、接地移動 |
| Enemy/ShadowSpawn・ShadowVanish・ShadowRevive | 第一幕の鬼門前では各陣の最初の一体に合わせて ShadowSpawn を一度再生。影の獣の出現、消滅、復活。群れの出現音は0.5秒以内に重ねない |
| Enemy/EnemyDefeat・BossDefeat | 通常の敵の撃破、各幕ボスの撃破 |

三獣と鬼の動作音は `src/Audio/CombatSound.h` に音量をまとめ、位置の分かる戦闘音には PlaySE3D、演出の合図には PlaySE を使う。桃太郎の剣の音は `src/Momotaro.cpp` で個体ごとに選ぶ。技定義の標準音を別のファイルに変更した場合はその指定を優先する。鬼の足音はキャラクター定義、羽根の命中音は飛翔体定義で調整する。

### 三つの桃と記憶

`src/Audio/EventSound.h` に音量をまとめ、カメラの位置に左右されない固定音で鳴らす。素材は Sound で生成し、モノラル 48 kHz の WAV に調整した。

| SE 配下の素材 | 再生のタイミング |
| --- | --- |
| Peach/Appear・Get・Resonance | 桃の出現、取得、夜の共鳴、封印解除の開始、力の解放、三土地の浄化完了 |
| Peach/Life・Memory・Purify | 生命・記憶・破邪が成功したとき。複数人を回復しても一度だけ鳴らす。婆様の回復と木札の記憶にも使用 |
| Shrine/Glow・SealBreak・StoneRise | 祠の紋のアップと点灯、封印が解ける瞬間、石碑が上がる約3秒間 |
| Shrine/BlackMark・DarkMist・LanternOut | 清流の桃の印と木札の発見、祠の霧、石灯籠が一列ずつ消える瞬間 |
| Event/MemoryEnter・MemoryExit | 清流、四人の誓い、黒い木札の回想に入るときと現代に戻るとき |
| Event/TabletCrack・MasterVision | PeachResonance の crack 行の表示、師匠の幻影の出現と消失 |

固定音と位置音はそれぞれ ToyKit の `PlaySE(app, mount, path, params)` と `PlaySE3D(app, mount, path, position, params)` を使う。どちらもアプリまたは音声システムがなければ再生を省略する。

## 一歩ごとの足音

共通素材 `ToyKit/SE/Walk.wav` から二歩を切り出し、地面ごとに帯域と長さを調整して粒状の音などを重ねた。各組の 1 が左足、2 が右足。長さは約 0.15〜0.22 秒。

`src/Audio/Footsteps.h` でモデルの足の高さから決めた接地時刻を登録する。キャラクター定義に既定音 `footstepSound` を指定し、`parameters.surfaceFootsteps` を 1 にしたとき、次の規則で接地位置に応じて音源を選ぶ。鬼などの専用音は接地時刻だけを同期する。

| 場所 | 音源 |
|---|---|
| 草原・プロローグ | Grass |
| 村・エンディング | 主な道と広場は Soil、周囲は Grass |
| 清流 | 河原は Gravel、小道は Soil、周囲は Grass |
| 雪原 | Snow |
| 山岳・鬼ヶ島 | Stone |
| 黒潮の浜 | Sand |

村と清流の道は衝突判定を持たない景観に含まれる。景観の配置を逆変換し、道を長方形、広場と小道を楕円で近似する。清流では砂利の範囲を優先する。

道を変更するときは `doc/onitaiji/art/ground_paths.py` の座標を編集し、リポジトリ直下で `python3 doc/onitaiji/art/ground_paths.py` を実行して `GroundAreas.h` を再生成する。`--check` で同期を確認できる。対応する景観も `build_village.py` または `build_river.py` で再生成する。音源の差し替えは `Footsteps.h` の `kSteps` で行う。
