# 新しいゲームで最初のシーンを作る

[Player を作る二つの方法](create-character.md) で、Action の登録から Behavior、ステートマシン、実機確認までを順に試せます。

[制作ガイド](README.md) · [Character Designer の操作](designers/character.md) · [フィールドの作り方](field.md)

草原を歩くゲーム **Meadow** を例に、案内役の Guide を 1 人、敵の Scout を 1 体配置します。Character Designer で登場人物を作り、ゲーム内の **F10 → Scene Editor** で朝の光、音楽、ネームボード、出現位置を調整します。ゲームを起動し直して、同じ草原から遊び始められたら完成です。

| 作業するタイミング | 作るもの | 担当する内容 |
|---|---|---|
| ゲームを立ち上げるとき | `Entry.h` | プレイヤーの選択、入力、更新 |
| 種類を増やすとき | Character Designer で `KitGear/Characters/<ID>.json` | モデル、モーション、能力、Role、標準行動 |
| 景色を決めるとき | Environment で `KitGear/Scenes/Meadow/Environment.json` | 時刻、天候、照明、霧 |
| 曲を決めるとき | Audio で `KitGear/Scenes/Meadow/Audio.json` | BGM、音量、フェードイン |
| ステージを作るとき | Stage と Layout で `KitGear/Scenes/Meadow/Layout.json` | 地形、出現位置、向き、数、再出現の間隔 |

**標準の NPC と Enemy は、初期実装の後は JSON の保存と配置だけで追加できます。** すでに対応済みのゲームで作業する場合は [環境の調整](#environment) または [配置の手順](#place) へ進んでください。

## 1. KitGear を用意する

まず `Game/Meadow/` を作り、第 3・4 節の完成コードを順に `Entry.h` へ保存します。まだ起動せず、この節で素材の保存先を作ります。

Designer はゲーム直下の `KitGear/` を検出します。ゲーム中にもその定義を使う場合は、[Entry.h の ProjectMount](../setup/launcher.md#作品ごとの開発機能) を `GameApplication` の第3引数に指定します。導入前は各 Designer のゲーム一覧に表示されず、開発者モードでも F9・F10 のシーンツールは開きません。**Gear Config** のみ、未導入ゲームを選んで管理を開始できます。ゲームを選ぶだけではフォルダーは作成されません。

[環境構築](../setup/README.md) を済ませ、**ToyLib Game Launcher → ToyKit Gear → Gear Config** で未導入の **Meadow** を選びます。**KitGear 管理を開始…** で作成先を確認して **作成** を押すと、`Game/Meadow/KitGear/` に標準フォルダーと `Settings.json` ができます。ビルド先から起動するとコピー側に作成されるため、開発中はリポジトリ直下で起動してください。ランチャーで **ToyKit Gear → Asset Designer → キャラクター** を開き、**Meadow** を選びます。候補が 1 件なら自動で開きます。空の KitGear でも選択でき、初回に以下を含む標準フォルダーが作成されます。

| KitGear 以下 | 置くもの | 使う場所 |
|---|---|---|
| `Scripts/Behaviors/` | Designer で作る Lua と宣言 JSON | Behavior Designer |
| `Scripts/GameBehaviors/` | C++ で登録する Lua | `GameBehaviorScripts/Guard.lua` |
| `Characters/` | キャラクター定義 JSON | Designer の「編集中」、Layout の NPC、仲間、敵 |
| `Models/` | アニメーション付きモデルと関連ファイル | Designer → New |
| `Textures/` | PNG、JPEG、BMP | マーカー画像、パーティクル画像 |
| `Particles/` | [Particle Designer](designers/particle.md) の定義 JSON | Object Designer、Layout、Environment |
| `SE/` | WAV | Designer → Footstep WAV |
| `Terrain/` | 地形メッシュ | F10 → Stage → Ground |
| `Objects/` | 背景や小物のメッシュ、[Object Designer](designers/object.md) の定義 JSON | F10 → Layout → + Static |
| `BGM/` | Ogg Vorbis | F10 → Audio → BGM |
| `Scenes/<シーンID>/` | Layout.json と Environment.json |
| `HUDs/` | HUD の定義 | HUD Designer |
| `Scenarios/` | イベントと会話 | Game Flow Designer | F10 の保存先 |

この例では地面を `KitGear/Terrain/ground.glb`、キャラクターのモデルを `KitGear/Models/` に置きます。音楽を使う場合は `KitGear/BGM/Meadow.ogg` を用意します。モデルが参照する画像や BIN はモデルとの相対位置を保ちます。素材はサブフォルダに分けられます。候補を開き直すか、Layout の **Refresh Assets** を押すと追加した素材を選べます。

**ゲーム直下の `Assets/` と `KitGear/` を別々にマウントします。** JSON やコードでは `Definitions/` から始まる論理パスを使います。フォント、ゲーム専用の UI や Settings は従来どおり Assets 直下に置けます。定義ルート未設定のゲームは C++ でシーンを定義します。`Assets/Scenes` 内のファイルは自動で読み込みません。既存ゲームに Studio を追加する場合は、定義とシーン設定もまとめて移し、参照パスを更新してください。

### ゲームごとに保存先を変える場合

**ToyLib Game Launcher → ToyKit Gear → Gear Config** でゲームを選択します。各行に保存先を入力し、**保存** を押します。既存ファイルを更新する場合は同じ場所にバックアップを残します。**標準に戻す** はその行だけ、**すべて標準に戻す** は全項目の変更を取り消す操作です。標準構成への変更も保存するまで反映されません。

設定を読み込めない作品はゲームを起動できず、Designer の一覧にも表示されません。Gear Config で保存先を修正してください。JSON の形式が壊れている場合は、**すべて既定値に戻す** を選んで確認すると、元のファイルを `.bak01` などの名前で保存してから設定を初期化します。素材は移動しないため、必要に応じて保存先を設定し直してください。

`Game/Meadow/KitGear/Settings.json` は任意です。変更するフォルダーだけを `KitGear/` からの相対パスで指定します。

```json
{
  "directories": {
    "characters": "Actors",
    "models": "Art/Models",
    "textures": "Art/Images"
  }
}
```

キーは `characters`、`models`、`textures`、`particles`、`se`、`terrain`、`objects`、`bgm`、`scenes`、`huds`、`scenarios`、`captures`、`stategraphs`、`behavioroverrides`、`behaviorscripts`、`gamebehaviorscripts`、`projectiles`、`projectilescripts` です。[定義と Lua の配置例](../development/architecture/desc-json-api.md#パスと-api-の対応) も参照してください。未指定の項目には標準名を使います。区切りは `/` を使い、絶対パスや `..` は指定できません。設定の読み込みや検証に失敗するとログを出し、標準構成で開きます。

上の例では実ファイルを `KitGear/Art/Models/Guide.glb` に置き、コードや JSON は `Definitions/Models/Guide.glb` を参照します。既存ファイルは自動で移動しません。ゲームと Designer を閉じてから設定とファイル配置を揃え、起動し直してください。

ここではゲーム名とシーン ID がどちらも `Meadow` です。前者は `Game/` 直下のフォルダー、後者は `KitGear/Scenes/` 内の保存先を決めます。

この例では Hero の開始地点を読むため、最初の `KitGear/Scenes/Meadow/Layout.json` に以下を保存します。`Environment.json` は後でエディタから作成します。地面が原点を含む想定です。地形に合わせて player の座標を変更してください。

```json
{
  "ground": [{ "model": "Definitions/Terrain/ground.glb" }],
  "player": { "type": "Hero", "position": [0, 2, 0] },
  "npcs": [],
  "spawners": []
}
```

**Designer とゲームは同じ作業ディレクトリから起動します。** 開発中はリポジトリ直下を使うと、双方が同じ `Game/Meadow/KitGear/` を参照できます。ビルド先で起動するとコピー側を編集することがあります。再ビルド前に保存先を確認してください。

## 2. まず 3 種類を Designer で作る

ランチャーの **ToyKit Gear → Asset Designer → キャラクター** で **Meadow** を選びます。候補にない場合は `KitGear/` を作成して **Refresh** を押します。**New** でモデルを開き、**Animation** でクリップを割り当て、**Test Character** で動作を確認して **Save** します。同じモデルを使う場合は **Save As** で複製できます。

**Character → Role** を選び、Guide と Scout の行動は**Behavior Designer → Inspector** で設定します。

| ID | Role | 最初に試す設定 | 使われる場所 |
|---|---|---|---|
| Hero | Player | 移動、ジャンプ、攻撃のモーション | player.type で定義を選び、初期位置を player から取得 |
| Guide | NPC | Melee attack はオフに固定、State Machine Preset を Idle | **+ NPC** で 1 人ずつ配置 |
| Scout | Enemy | Melee attack はオンに固定、State Machine Preset を Enemy | **+ Spawn** で出現地点を配置 |

ID はファイル名の拡張子を除いた部分と一致させます。表示名は日本語でも構いません。たとえば ID が `Guide`、Name が「案内人」なら、配置に保存されるのは `Guide` です。Role が None の定義は候補に出ません。

## 3. ゲームに生成と更新を組み込む

第 1 節で保存する **2 つのコードを順番に同じ `Game/Meadow/Entry.h` に書きます**。ToyKit が各シーンでキャラクター定義を探し、Layout に配置された NPC、仲間、敵を生成・更新します。プレイヤーは `SpawnLayoutPlayer` で生成・登録します。

```cpp
#pragma once
#include "ToyKit.h"
#include "Asset/AssetManager.h"
#include <iostream>

namespace meadow {

struct MeadowScene final : public toy::kit::IScene
{
    static constexpr auto SceneID = "Meadow";
    MeadowScene() : IScene(SceneID) {}

    void SpawnCharacters() override
    {
        if (!SpawnLayoutPlayer("Hero"))
            std::cerr << "Check Layout.json player and Character Designer.\n";
    }
};
} // namespace meadow
```

**F10 → Layout → Player → Player character** で、Role が Player の定義を選択し、**Save and restart** で反映します。配置がない場合は **+ Player** で追加します。新しい定義が表示されないときは **Refresh Assets** を押します。サブフォルダーに置いた定義もファイル名と一致する ID で選べます。

`SpawnLayoutPlayer("Hero")` の引数は `player.type` を省略した場合の既定 ID です。明示した ID が未登録、別の Role、または読み込みに失敗した場合は nullptr が返ります。第 2 引数の `PlayerSpawnDesc` で生成条件を指定できます。

- `requiresCombat = true` にすると combat のない Player は Layout の選択候補で無効になり、Check と起動時にもエラーになります。既定値は false です。
- `fallbackPlacement` は Layout に player がない場合の配置です。配置があるときは Layout の位置・向き・倍率が Behavior の `OnStart` 前に反映されます。倍率の省略時はモデルの設定を使います。
- `behavior` に独自の操作を生成する関数を渡せます。[Onitaiji の例](../examples/onitaiji-player.md) を参照してください。

`SetPlayer` は Agent を受け取り、入力、毎フレームの更新、退出時の破棄を引き受けます。Layout の初期位置、向き、倍率と移動範囲を適用し、プレイヤーを仲間の追従先や NPC の参照先にします。プレイヤーのいないシーンでも NPC と敵は配置できます。仲間は追従先がない場合に生成をスキップします。

**F10 → Layout** で NPC は **+ NPC**、仲間は **+ Companion**、敵は **+ Spawn** を使います。保存先は順に `npcs`、`companions`、`spawners` です。**Place on top** で地形や床判定のある小物の上に配置できます。敵は再出現時にも判定します。敵の出現地点では `onTop` を必ず指定します。手動で高さを決める場合は `false` にします。

## 4. GameFlow で起動する

`Entry.h` に次を追記します。ランチャーとゲームの両方が同じ `ProjectMount` を使い、GearEditor が F9 と F10 を処理します。

```cpp
#include "KitCore/Application/GameApplication.h"
#include "../ProjectData.h"

namespace game_entry::Meadow {
inline constexpr char DisplayName[] = "Meadow";
inline constexpr auto& ProjectMount = game_entry::ProjectData::Mount;

class Application final : public toy::kit::GameApplication
{
public:
    Application() : GameApplication("Meadow", DisplayName, ProjectMount) {}

private:
    std::string ConfigureGame(toy::kit::GameFlow& flow) override
    {
        flow.RegisterScene<meadow::MeadowScene>();
        return meadow::MeadowScene::SceneID;
    }
};
}
```

`Game/Settings/System/Application_Settings.json` の `developerMode.enabled` を有効にし、[次回のビルド](../setup/launcher.md) で Meadow を選んでランチャーを終了し、 `PrepareRun` をビルドします。ランチャーで **Meadow** を選ぶか、実行ファイルに `--game Meadow` を渡します。最初は Hero だけが登場します。フェードが終わったら、移動できることと F10 で Scene Editor が開くことを確認します。

### 他のゲームに組み込むときの確認点

- `GameApplication` が入力を GameFlow に渡します。**F9** で [Scene Selector](../reference/toykit/01-kit-core.md) が開きます。**Reload Current** で現在のシーンを再読み込みできます。
- 登録 ID は英字で始め、半角英数字と単独のアンダースコアを使います。`SetEnvironment()` を省略すると `DefineEnvironment()` の直後に `Environment.json` が読み込まれます。ファイルがない場合の初期値は `DefineWorld()` に置き、[地面と空の例](field.md) のように `if (GetEnvironment()) return;` を入れると保存値を優先できます。
- タイトルを含む全シーンで F10 を押すと Layout が開きます。地形は Stage、配置は Layout、天候や音楽は Environment で編集します。配置する種類が未登録の場合は対応する追加ボタンが無効になります。ボタンにカーソルを合わせると理由が分かります。

### F10 で地形を選ぶ

**F10 → Stage → Ground** を開き、**Mesh** に `Definitions/Terrain/ground.glb` が表示されることを確認します。別の地形を試すには、ファイルを `KitGear/Terrain/` に置き、Mesh の一覧を開き直して選択します。最初の JSON に `ground` がない場合もこの操作で追加できます。

まず **Walkable** をオン、**Play Area** を **Auto** にします。変更したら **Save and restart** で反映し、Hero が地面に立つことを確認します。変更前の地形で **Ground Snap** しないよう、NPC の配置は再起動後に行います。[複数の地形と移動範囲の設定](field.md#ground) も参照してください。

<a id="environment"></a>
## 5. 朝の草原を作って保存する

**F10 → Environment** を開きます。画面内表示では右上のパネルをドラッグして、地面や空が見える位置に移動できます。

天候の遷移中に照明や霧を編集しても、天候の補間は継続します。**Fog distance** の有効範囲は遷移中の描画値を示します。フェーズ固有の天候を一時的に変更しても、再生時には退避した遷移に戻ります。

1. **Time & weather** で **Running** をオフにし、**Start** を朝 8 時にします。保存される開始時刻は Start です。**Now** はプレイ中の時刻を示します。
2. **Dome** をオンにして晴天を選びます。霧の距離を **Fog distance** で変え、遠くの地面の見え方を確認します。光の色を手動で決めたい場合は Dome をオフにします。
3. **HUD Designer → Name board** でスタイルを作成して既定に指定し、 **Max Distance** を 30、**Fade Distance** を 5 にします。カメラから離れると最後の 5 の範囲で名前が薄くなり、30 で消えます。常時表示は Max Distance を 0 にします。
4. 音源を用意した場合は **Audio → BGM → Play** で `Definitions/BGM/Meadow.ogg` を選び、**Fade In (sec)** を 1 にします。**Preview** で聴きながら **Volume** を調整します。実際の音量は F2 の BGM 音量との掛け算です。試聴の **Stop** は元の曲に戻す操作です。
5. **Environment → Save** を押し、`Game/Meadow/KitGear/Scenes/Meadow/Environment.json` ができたことを確認します。BGM は **Audio → Save** で `Audio.json` に保存して適用します。名札は HUD Designer で HUD に保存します。

**Environment、Audio、HUD の変更は先に保存するか Revert で破棄します。** Stage と Layout は下書きを共有し、どちらから保存してもシーンが再起動します。

<a id="place"></a>
## 6. NPC と敵を配置する

1. **Layout** タブに切り替えます。閉じている場合は **F10** で開きます。起動後にキャラクターを追加した場合は **Refresh Assets** を押します。編集中の配置は残ります。
2. **+ NPC → Guide** を選び、Hero から少し離れた場所に移動します。**Ground Snap** で地面に合わせます。
3. **+ Spawn → Scout** を選び、別の位置に移動します。新しい行は選択中の座標を引き継ぐので、Guide と重ならないようにします。
4. **Save and restart** で保存します。再起動後、Guide がその場に立ち、Scout が徘徊することを確認します。
5. Designer で Scout を **Save As** して ID を `Guard` に変え、Behavior Designer で初期状態の Behavior を Idle にして保存します。ゲームで **F10 → Layout → Refresh Assets → + Spawn** を開き、Guard が追加されていれば、再ビルドなしで種類を増やせています。

保存後の `KitGear/Scenes/Meadow/Layout.json` は次のようになります。座標は一例です。

```json
{
  "ground": [{ "model": "Definitions/Terrain/ground.glb" }],
  "player": { "type": "Hero", "position": [0, 2, 0] },
  "npcs": [{ "type": "Guide", "position": [3, 0, 0] }],
  "spawners": [
    { "type": "Scout", "points": [{ "onTop": true, "position": [10, 0, 5] }], "respawnDelaySec": 10 }
  ]
}
```

同じ Scout をもう 1 体置くなら出現地点を追加します。すべての Scout の能力を調整するなら `KitGear/Characters/Scout.json` を Designer で編集します。1 体だけ別の能力にするなら Guard のように別 ID を作ります。

## 7. ゲームを終了して保存結果を確かめる

ランチャーから Meadow をもう一度起動します。朝 8 時の光と選んだ曲で始まり、Hero、Guide、Scout が保存した地点に現れるか確かめます。Guide に近づいたり離れたりして、名前が表示される距離も確認します。

| 症状 | 確認する場所 |
|---|---|
| F10 が開かない | `developerMode.enabled` と App から GameFlow への入力。シーン遷移の終了を待ってから試す |
| 配置を追加できない | 対応する生成関数の登録、Designer の Role、Refresh Assets の実行を確認する |
| Stage と Layout の保存・再起動ができない | シーン ID、起動ログの JSON 読み込みエラー、[再起動方法の登録](field.md#シーン-id-と保存先)を確認する |
| 曲が一覧にない | ゲームの `KitGear/BGM/` 以下に Ogg Vorbis の `.ogg` を置き、曲一覧を開き直す |
| 再ビルド後に設定が戻る | 実行先のコピーだけに保存していないか確認し、変更した JSON と素材をソース側にも反映する |

### 編集を続けるとき

Environment の **Revert** は最後に保存・読み込みした値（初回保存前なら初期値）に戻します。**Reload** はディスクの設定を読み直します。どちらも未保存の環境変更は破棄されます。以下は **Layout** タブの操作です。


| やりたいこと | 操作 |
|---|---|
| 新しい ID を候補に出す | **Refresh Assets**。生成済みの個体はそのまま残ります |
| 保存済みの能力やモーションを今いる個体に反映する | **Reload** でディスクから再起動します。未保存の配置があれば先に **Save and restart** を使います |
| 配置を確定する | **Save and restart**。F10 で閉じると未保存の配置は破棄されます |
| Role を NPC から Enemy に変える | 候補を更新し、元の NPC 配置を削除して **+ Spawn** で置き直します |

行に **!** が付いたら、配置の `type`、ファイル名、定義の `id` と Role を確認します。参照先が見つからない行は保存しても残ります。候補にあるのに生成されない場合は、Hero が動いているか、モデルのクリップ番号や JSON のエラーがログに出ていないかを確認します。定義を修正したら **Reload** します。

## 8. 同じ地形で夜のシーンを作る

1. Environment の **Save As...** に `MeadowNight` を入力します。Stage または Layout のどちらか一方でも同じ ID に **Save As...** します。これで環境と地形・配置の 2 ファイルができます。既存のファイルは上書きできません。
2. ゲーム側でシーンを用意し、`flow.RegisterScene<meadow::MeadowNightScene>("MeadowNight");` を追加します。ゲームを起動し、**F9 → MeadowNight** を選択します。複製直後はまだ Meadow を編集中です。夜の設定を保存する前に、保存先が `KitGear/Scenes/MeadowNight/` になっていることを確認します。
3. Start を夜に変更し、**Add point light** で Guide の近くに明かりを置いて保存します。固定光源は Layout の移動に追従しないので、Guide を移したら位置を調整します。

夜の草原でも同じ曲を流すなら **Play** で同じファイルを指定します。昼から移動したときは再生位置を保ち、夜から直接起動しても曲が流れます。会話シーンで直前の曲を引き継ぐなら **Continue**、タイトルで無音にするなら **Stop** を選びます。実例は OniTaiji の [Field](../../Game/OniTaiji/KitGear/Scenes/Field/Audio.json)、[Title](../../Game/OniTaiji/KitGear/Scenes/Title/Audio.json) です。

## 9. ゲーム固有のルールを足す

ボスだけに専用 AI が必要なら、`DefineWorld` で自動登録より先に `RegisterEnemy("Boss", ...)` を呼びます。コールバックは `const toy::kit::SpawnerDesc&` を受け取ります。手動登録した ID は **Refresh Assets** の後も優先されます。プレイヤーを選択式にする場合は、`SpawnCharacters` で読み込む Hero のパスを選択結果に合わせます。

複数ステージで同じルールを使う場合は、生成・更新処理を共通のシーン基底クラスに移し、各ステージに地形と配置ファイルの選択を残します。[生成 API](../reference/toykit/05-kit-character.md) と [既存作品での実装例](../examples/onitaiji-character-loading.md) も参照してください。

## キャラクターの判定箱

CharacterDesc の body は移動・押し戻し・索敵に使う。敵味方ともチームと C_BODY で本体を識別する。hurtboxes は被弾部位、combat.hitboxes は近接攻撃の判定で、それぞれ Character::Hurtboxes() と Hitboxes() から定義順に参照できる。ポインターの寿命は生成した個体に従う。部位はトリガーで、押し戻しには参加しない。

各部位にはキャラクター内で一意な id、基準の bone、形状の box を指定する。bone が空なら box.scale はメッシュ境界の倍率で、box.offset はモデル単位の移動量。ボーン指定時の box.offset はボーン空間の中心、box.scale は各軸の半径。モデルの倍率は一度だけ適用される。被弾部位の damageMultiplier は既定値 1 で、負の値は指定できない。

combat.windows はクリップ番号 clip、正規化時間 start 以上 end 未満、使用する hitboxes の ID 一覧を持つ。クリップごとに開始順で、区間は重ねない。区間の指定がないクリップでは AttackTiming の期間中に全攻撃判定を使う。近接攻撃を使わない技では判定を出さない。キャラクター定義の検証と入出力は ToyKit の ReadCharacter と SaveCharacter を使う。

### 同時命中と連撃

同一の攻撃区間で同じ相手に与える命中通知は 1 回。接触が途切れても区間中は再命中しない。別の区間に入ると同じ相手にも再び命中する。直接 SetAttackColliderActive を使う技では無効化してから再度有効化すると次の区間になる。

最初に命中した物理ステップで重なった部位から damageMultiplier が最大のものを選び、同率なら定義順を使う。単体弾は最初に接触した有効な対象の中で同じ選択を行う。正の damage だけを倍率で補正し、四捨五入してから作品側の被弾処理へ渡す。防御力はその後で適用する。ほかのパラメーターとノックバックは倍率の影響を受けない。

### Designer で部位を設定する

1. コライダーの編集欄で「被弾判定を追加」または「攻撃判定を追加」を選び、部位を開いて ID とボーンを指定する。攻撃判定の編集には近接攻撃の有効化が必要。
2. 中心と半径を調整する。ボーン指定時は骨格のローカル単位で小数第4位まで編集でき、半径の下限は 0.0001。ボーンなしの倍率の下限は 0.01。どちらも上限は 10、中心の各軸は ±20 以内。編集と保存時の範囲は ToyKit の `ColliderLimits` で定義する。桃太郎の剣では Y 軸が刀身方向で、半径 0.0085 はゲーム内の長さ約 1.7 m の判定になる。被弾判定にはダメージ倍率も指定する。ガイドの本体は水色、被弾判定は黄色、攻撃判定は赤。重なる場合は個別に表示を切り替える。
3. 「有効区間を追加」でクリップ、開始・終了と有効にする攻撃判定を選ぶ。連撃では区間を開始順に追加する。攻撃判定を削除して区間の選択が空になった場合は別の判定を選ぶか、区間も削除する。
4. クリップを再生してボーン追従と有効区間を確認する。無効な時間の赤いガイドは薄くなる。モデルを変更した場合は ColliderModelIssue が示す未定義ボーンと範囲外のクリップを再設定する。
