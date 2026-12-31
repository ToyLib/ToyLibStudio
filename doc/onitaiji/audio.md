# 鬼退治の音源と再生設定

作品専用素材は `Game/OniTaiji/KitGear` 配下に置き、定義では `Definitions/` からのパスを指定する。共通素材は `ToyKit/Assets/SE` の原本を `ToyKit/SE/` から参照する。

## BGM

シーンの通常曲は `Scenes/<シーン>/Audio.json`、一時的な変更は同じシーンの `Phases.json` の `bgm` に設定する。どちらも ToyKit の SceneAudio が再生する。無音の演出には Stop を指定する。通常曲は1秒、戦闘曲は0.35秒でフェードインする。

| KitGear 内の曲 | 場面 | 原音の積分ラウドネス | volume |
|---|---|---:|---:|
| BGM/Field/MusMus-BGM-161.ogg | プロローグ、草原、エンディング、村の自由散策 | −8.8 LUFS | 0.12 |
| BGM/Field/MusMus-BGM-112.ogg | 雪原 | −23.3 LUFS | 0.65 |
| BGM/Field/MusMus-BGM-031.ogg | 山岳 | −12.7 LUFS | 0.19 |
| BGM/Battle/MusMus-BGM-196.ogg | 三獣の中ボス戦 | −6.0 LUFS | 0.13 |
| BGM/Battle/MusMus-BGM-168.ogg | 羅刹丸戦 | −8.1 LUFS | 0.16 |

FFmpeg の ebur128 で全曲を測定。音源の差し替え時は、通常曲を約 −27 LUFS、戦闘曲を約 −24 LUFS とし、線形倍率を `10 ^ ((目標値 − 測定値) / 20)` で見積もる。上限は 1。プレイヤーのマスター音量と音楽音量は別に反映される。

## 効果音

| 音源 | volume | 再生箇所 |
|---|---:|---|
| Definitions/SE/Battle/SwordSwing.wav | 0.65 | 桃太郎の剣攻撃の開始 |
| ToyKit/SE/Hit.wav | 1.0 | 剣と飛翔体の命中 |
| ToyKit/SE/Cast.wav、FireCast.wav | 0.4 | 桃太郎の回復と火球の発動 |
| ToyKit/SE/Walk.wav | 0.8 | 足音を設定したキャラクター |
| Definitions/SE/Environment/Fire.wav | 0.5 | 焚き火とかがり火の位置でループ |
| Definitions/SE/Event/IslandRumble.wav | 0.65 | 光の柱と影の大鬼の登場 |

技音と足音は Characters、飛翔体の命中音は Projectiles、配置音は Objects で管理する。地鳴りは VillageScene::PlayIslandRumble から ToyKit の PlaySE を一度呼ぶ。共通の決定音とキャンセル音は標準 UI の設定に従う。
