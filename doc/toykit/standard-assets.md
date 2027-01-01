# ToyKit 標準アセット

[GameApplication](architecture.md) はゲームと同じ配布先の `ToyKit/Assets` を `ToyKit` という名前でマウントする。
独自の Application では [ProjectPaths](../../ToyKit/include/KitCore/Project/ProjectPaths.h) の `ProjectPaths::Mount(*GetAssetManager(), "Game/Example")` で Assets、ToyKit 標準素材、Shaders を登録する。`ProjectPaths::Base(assets)` は Assets の親を返す。作品の Lua はこのルートの Scripts から読み込む。
KitGear の設定も使う場合は `game_entry::ProjectData::Mount(*GetAssetManager(), "Game/Example")` を呼ぶ。標準の登録もこの中で行う。
ゲーム固有の `Definitions/...` と `Assets` からの相対パスは引き続き使用できる。同名ファイルを置いても参照先は自動で切り替わらない。

| 論理パス | 用途 |
|---|---|
| `ToyKit/Font/rounded-mplus-1c-bold.ttf` | HUD、メニュー、名前表示 |
| `ToyKit/Models/Hero/hero_f.gltf`、`ToyKit/Models/Hero/hero_m.gltf` | 主人公（女性は白、男性は基本色） |
| `ToyKit/Models/RPGCharacters/` | Cleric、Monk、Ranger、Rogue、Warrior、Wizard（NPC） |
| `ToyKit/Models/Monsters/` | モンスター（Big、Blob、Flying） |
| `ToyKit/Models/Animals/cat.glb`、`ToyKit/Models/Animals/wolf.glb` | 猫（走り）、狼（待機） |
| `ToyKit/Models/Animals/noriko.glb`、`ToyKit/Models/Animals/NorikoNew.glb` | Noriko（4モーション版、7モーション版） |
| `ToyKit/Terrain/Field.glb` | 地形 |
| `ToyKit/Terrain/Textures/` | Terrain Designer 用の草原（Grass）、雪（Snow）、土（Soil）、石畳（Cobblestone）、コンクリート（Concrete）、砂浜（Sand）、木の床（WoodFloor）、砂利（Gravel）、岩肌（Rock）の PNG |
| `ToyKit/SE/Walk.wav`、`Cast.wav`、`FireCast.wav`、`Hit.wav` | 足音、魔法、被弾。いずれも ToyKit/SE 配下 |
| `ToyKit/SE/MenuDecide.wav`、`ToyKit/SE/MenuCancel.wav` | 標準メニュー用に正弦波を合成した決定音とキャンセル音 |

## RPG キャラクターの出典

`ToyKit/Assets/Models/RPGCharacters/` の上記6体は Quaternius の [RPG Character Pack](https://quaternius.com/packs/rpgcharacters.html) に含まれる glTF モデル。配布元のライセンスは [CC0 1.0 Universal](https://creativecommons.org/publicdomain/zero/1.0/)。

## モンスターの出典

`ToyKit/Assets/Models/Monsters/` の Big、Blob、Flying に収録した glTF モデル50体とテクスチャ3枚は Quaternius の [Ultimate Monsters](https://quaternius.com/packs/ultimatemonsters.html) に含まれる素材。配布元のライセンスは [CC0 1.0 Universal](https://creativecommons.org/publicdomain/zero/1.0/)。

## 動物モデル

cat.glb と wolf.glb は CoolClock の FBX から変換したモデルで、テクスチャは各 GLB に埋め込んでいる。どちらもアニメーション番号 0 をループ再生する。CoolClock は [作品内のコピー](../../Game/CoolClock/Assets) を読み込む。狼の毛を半透明で描く例は [CoolClock の WolfMesh](../../Game/CoolClock/GameApp.cpp) を参照。

## 主人公の色を選ぶ

Character Designer で `ToyKit/Models/Hero/` からモデルを選ぶ。男女とも各色で同じ20本のアニメーションを使える。Scale は男女とも 1.0 が基準で、静止メッシュの高さは約 2.7。旧モデルの倍率（女性 0.1、男性 0.001）を設定したキャラクターは 1.0 に戻し、モデル単位の判定オフセットには旧倍率を掛ける。

| 配色 | 女性 | 男性 |
|---|---|---|
| 基本色 | `hero_f_original.gltf` | `hero_m.gltf` |
| 白 | `hero_f.gltf` | `hero_m_white.gltf` |
| 青 | `hero_f_blue.gltf` | `hero_m_blue.gltf` |
| 緑 | `hero_f_green.gltf` | `hero_m_green.gltf` |
| ダーク | `hero_f_dark.gltf` | `hero_m_dark.gltf` |
| 赤 | `hero_f_red.gltf` | `hero_m_red.gltf` |
| 黄 | `hero_f_yellow.gltf` | `hero_m_yellow.gltf` |

女性用は `hero_f.bin`、男性用は `hero_m.bin` を全色で共有する。個別に移す場合は対応する BIN と glTF が参照する PNG も同じフォルダーに置く。

## 新規ゲームで使う

1. Gear Config で対象ゲームを選ぶ。未導入の場合は KitGear を作成する。
2. **標準素材を複製** から必要なひな形を選ぶ。ゲームの Characters に v17 JSON が、StateGraphs に同名のグラフが作成される。Starter には Player と NPC が含まれている。
3. Character Designer の一覧を更新して編集する。**New** から直接モデルを選ぶ場合も、ToyKit と Studio の両方が候補になる。フォントと足音も同様に選択できる。
4. ゲームの F10 → Layout で地形を選び、保存して再読み込みする。Object Designer でも標準モデルと効果音を選べる。

| ひな形 | 標準モデル | 初期状態と行動 |
|---|---|---|
| Player | Hero（女性） | Idle。非戦闘用のプレイヤー |
| NPC | Wizard | Idle。待機する NPC |
| Enemy | Rogue | Idle。対象を発見すると追跡し、近距離で攻撃する。見失うと持ち場に戻る |
| Companion | Warrior | Follow。リーダーを追従し、交戦しても離れすぎると再合流する |

Enemy と Companion は標準のステートマシンを複製する。複製後は Behavior Designer で個別に変更できる。シーンへの配置は別途 Layout で設定する。

## ゲーム専用に加工する

共有素材をそのまま使う場合はコピー不要。編集する場合は Gear Config でフォルダー設定を保存し、**標準素材を複製** から対象を選ぶ。主人公はモデル・BIN・画像を一緒にコピーする。既存のファイルは上書きしない。
フォントはゲームの `Assets/Font`、他の素材は Studio の各フォルダーに保存する。各エディタで使いたい箇所だけ複製先を選び直す。例えば足音は `ToyKit/SE/Walk.wav` から `Definitions/SE/Walk.wav` に変更する。

## 配布と由来

CMake のリソースコピーは標準セット全体を含む。以前のビルド先では削除済みの素材が残ることがあるため、配布確認には新しい出力先を使う。
動物以外の標準素材は移行前の [OniTaiji](https://github.com/ToyLib/ToyLibStudio/tree/78c89883/Game/OniTaiji) の Studio と Assets/Font、Player と NPC のひな形は同時点の Star Relay の Characters に由来する。
フォントは ToyLib の System 用と同じ内容の独立したファイルで、ToyKit から ToyLib 側のフォントへの参照は不要。

## Asset Browser

ランチャーの **ToyKit Gear → Asset Browser** でゲームを選ぶと、そのゲームの `KitGear/` が開く。ゲームを追加するには Gear Config で KitGear を作成する。**Switch game** で別のゲームに切り替えられる。

- **Project → Assets** には選択したゲームの `Assets/` がある場合にその内容を読み取り専用で表示する。検索、プレビュー、`Assets/` から始まる論理パスのコピーができる。
- **Project → KitGear** は編集可能。フォルダを選んで **New folder** または **Import** を使う。ファイルを選ぶと右側から複製、名前変更、削除、論理パスのコピーができる。フォルダの削除は空のときだけ行える。
- **Kit** は `ToyKit/Assets/`、**Engine** は `ToyLib/Settings/` と `ToyLib/Shaders/` を表示する。どちらも読み取り専用。ファイルを選んで **Copy to Project** を押すと、直前の Project フォルダか指定したフォルダにコピーできる。
- 検索と種類の絞り込みは選択中のフォルダ以下が対象。外部で編集したファイルは **Refresh** で読み直す。**Copy asset path** は Gear Config のフォルダ設定に対応する。
- 画像、GLB / glTF、WAV / OGG はダブルクリックでプレビューする。モデルはドラッグで回転、ホイールで拡大縮小できる。
- キャラクター、シナリオ、テレイン、オブジェクト、パーティクル、GameFlow の定義を開くと各 Designer に切り替わる。ゲームに登録済みのシーンは `Scenes/<ID>/Layout.json` からシーンエディタの Stage タブを開ける。

ファイル操作は単一ファイル単位。上書き、参照パスや内部 ID の自動更新、関連ファイルの一括操作は行わない。外部ファイルを持つ glTF やテレインを取り込む際は、テクスチャ、バッファ、標高データなども元の相対位置に配置する。定義を別 ID で保存するときは各 Designer の保存機能を使う。
