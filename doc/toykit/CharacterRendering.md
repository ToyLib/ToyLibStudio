# キャラクターと配置物のトゥーン・輪郭線を Scene / Environment で管理する

## 利用方法

シーンの `EnvironmentDesc::meshRendering.defaults` で共通の `toon`、`outlineFactor`、`outlineColor` を設定する。既定値はオフ、倍率 1、RGB 各 0.2。[StarRelay](../../Game/StarRelay/Scenes/RunScene.cpp) では Toby にだけトゥーンと 1% の輪郭を指定する。

```cpp
auto env = Defaults().environment;
auto& toby = env.meshRendering.characterOverrides["Toby"];
toby.toon = true;
toby.outlineFactor = 1.01f;
SetEnvironment(std::move(env));
```

`Resolve(id)` はキャラクター定義 ID ごとに未指定項目を共通値で補う。シーンの管理下では生成時と環境適用時に自動で反映する。単体プレビューなど管理外で生成した場合は `env.meshRendering.Apply(body)` を使う。[Designer の操作](designers/character.md) も参照。

演出値が直前の基本値と同じ場合、値の比較だけでは区別できない。演出中に環境を変更する場合は、作品側で必要な演出値を再設定し、終了時に最新の基本値を適用する。

## OniTaiji のメッシュ配置物

[Object Designer](designers/object.md) のシーン連動を使い、55 件のメッシュ定義を共通の画風に統一した。既存の 17 環境では全件が Toon オンとなり、従来オフだった 16 件も対象になる。ビルボードの Tree、地形、影、HUD はこの切り替えに含まない。

`IScene` はプレビューと独立に連動対象の ActorHandle を保持し、収集物を含む配置時に共通値を適用する。環境変更時には有効な対象だけにキャラクターと同じ差分適用を行う。定義 ID 別の例外はキャラクター専用。ゲーム中に個別に変えた輪郭色や倍率には上記の演出値の制約が適用される。

### 直接生成する小道具

`IScene` の派生クラスで、主メッシュを生成した後に一度だけ登録する。キャラクターと異なり定義 ID は不要。複数のメッシュを持つ Actor では最初の MeshComponent が対象になる。

```cpp
auto* prop = CreateActor<toy::Actor>();
prop->CreateComponent<toy::MeshComponent>()->SetMesh(mesh);
UseSceneRendering(*prop);
```

[村のエンドロール](../../Game/OniTaiji/src/Village/VillageCredits.cpp) と [春の後日談](../../Game/OniTaiji/src/Village/VillageSpring.cpp) は同じ生成関数で Objects 配下の小道具だけを登録する。回想用の Terrain と SkyDome はそれぞれの描画方式を維持する。

### メッシュ共通化の移行記録

- P1 で環境の画風を `meshRendering`、キャラクター別の例外を `characterOverrides` に統一。環境 JSON 21 件の値を照合した。旧キーは読み込み時に拒否する。
- P2 で連動する配置物の管理をプレビューから分離。Scene は Actor の寿命を延ばさないハンドルを持つ。環境変更時は破棄済みの対象を飛ばし、配列拡張前に失効分を回収し、シーン終了時に一覧をクリアする。
- P3 で直接生成するメッシュを移行。FinalCredits のカット切り替えで前の背景が破棄されること、雪の地形は通常描画、杉と春の小道具は Toon になることを検査する。
- P4 で Object Designer の編集中は連動を解除すると個別設定が復元されるようにした。連動中の保存では個別設定を除いたコピーを渡し、成功時だけ編集値を更新する。新規オブジェクトの連動は既定でオフ。
- P5 で周期色、シーン連動、個別設定への復帰、固定色への変更と保存・再読み込み、破棄後の環境復元を回帰テストに追加した。

メッシュ共通化後の Ninja Debug では CTest 51 件成功、APIIndex 6 件スキップ。OpenGL・Vulkan 各 15 件のスモークが成功した。対象は Gameplay、DesignerPreview、KitPrimitive、OniTaijiEvent（通常、boss、dawn、mercy、finale）、StarRelay（通常、timeout、Gear、App、Raw）、Starter、ActionRPG。確認範囲は設定値、実行中のメッシュ、保存データ、ゲーム進行。Designer の手動操作と画面のピクセル比較は含まない。

## P0 調査と基本設計（移行前の記録）

基準は main の `85579fa92`。この文書は実装前の計画で、追加する型名と JSON は案。キャラクターの基本的な画風をシーンの環境から決定し、同じキャラクターを別の画風のシーンで使えるようにする。既存作品は移行前と同じ描画と進行を維持する。未使用の常時テキストは撤去する。

### 移行前の経路

- [CharacterDesc](../../ToyKit/include/KitCharacter/Definition/CharacterDesc.h) の appearance.toon と appearance.contour を [CharacterFactory](../../ToyKit/src/KitCharacter/CharacterFactory.cpp) が CharacterCreateInfo に転記する。[Character::SetupMesh](../../ToyKit/src/KitCharacter/Character.cpp) で toonRender、contourFactor、contourColor を適用する。色は生成情報にのみあり、既定値は RGB 各 0.2。
- [Character Designer](../../ToyKitGear/Apps/CharacterDesigner/AppearancePanel.h) が Toon と幅を編集し、[単体表示](../../ToyKitGear/Apps/CharacterDesigner/CharacterDesigner.cpp) でもモデルに直接設定する。幅の百分率は (倍率 − 1) × 100。
- [SkeletalMeshComponent](../../ToyLib/src/Graphics/Mesh/SkeletalMeshComponent.cpp) はトゥーンの指定を描画データに渡し、独立に倍率が 1 を超える場合だけ輪郭を描く。トゥーンのオン・オフと輪郭を連動させない。GL と Vulkan の既存の描画経路を使う。
- [IScene](../../ToyKit/src/KitScene/IScene.cpp) はキャラクター生成前に環境を初期化する。C++ の DefineEnvironment / SetEnvironment と、環境ファイル・プリセットの両経路がある。[SceneEnvironment](../../ToyKit/src/KitScene/Environment/SceneEnvironment.cpp) の切り替えに加え、編集、取消、再読込が [EnvironmentRuntime::SetSettings](../../ToyKit/src/KitScene/Environment/EnvironmentRuntime.cpp) に到達する経路を確認する。
- [CharacterPresentation](../../ToyKit/src/KitCharacter/CharacterPresentation.cpp) は speechText が空でないと本体に TextBillboardComponent を作る。リポジトリ内で設定する呼び出し元はなく、Character の JSON 項目でもない。共通のテキスト描画部品、会話、名札は利用中なので残す。

### 移行データと比較基準

| 対象 | 移行前の実効値と移行先 |
| --- | --- |
| [OniTaiji](../../Game/OniTaiji/KitGear/Scenes) | 全 31 定義でオン、倍率 1。基本環境 10 件と名前付きプリセット 7 件で同じ値を維持する。Title を含め配置や演出は変えない。 |
| [StarRelay](../../Game/StarRelay/Scenes/RunScene.cpp) | C++ の Run 環境に Toby だけオン、倍率 1.01 を指定。Master はオフ、倍率 1。定義ファイルのマウントを追加しない。 |
| [StarRelayGear](../../Game/StarRelayGear/KitGear/Scenes/Run/Environment.json) | Run 環境で同じ差を表現。Toby、Master の 2 定義から旧項目を除く。 |
| [標準テンプレート](../../ToyKit/Assets/Templates/Characters) と [ActionRPG](../../ToyKit/Templates/ActionRPG/Player.json) | Player はオン、倍率 1.01。NPC、Enemy、Companion はオフ、倍率 1。[生成スクリプト](../../cmake/NewGame.cmake) で両作品が共有する Starter の Run 環境に Player の例外を置く。 |
| テストと文書 | [Designer の Toby・Guide](../../tests/fixtures/Designer/Characters)、[FieldSmoke](../../tests/Smoke/FieldSmoke/Environment.json)、[Defaults.json](../reference/toykit/Defaults.json) と生成データを点検。Toby の例外と FieldSmoke で使う OniTaiji の画風は実際の読み込み先で再現する。 |

旧項目のある JSON は上記のキャラクター定義・例を合わせて 41 件。P1 で実際の生成結果、定義 ID、読み込む環境を対応付ける。倍率 1.01 の比較には float の丸めを考慮する。新規の任意 ID に対して Player という役割から画風を暗黙に推測しない。StarRelayRaw は ToyLib を直接使うため移行対象外。

## 責務とデータ案

- ToyLib はメッシュの設定と描画を担当する。全体のシェーダー設定や Object、StaticObject、地形、背景には変更を加えない。
- ToyKit の [EnvironmentDesc](../../ToyKit/include/KitScene/Environment/EnvironmentDesc.h) に meshRendering を追加。環境の共通値と定義 ID ごとの例外を解決し、実行時とプレビューで同じ処理を使う。JSON の読み書き、検証、保存失敗時の復元は ToyKit の環境 API に集約する。
- Scene は環境を選び、生成・登録時と環境変更時に対象へ適用する。Character はメッシュと状態を保持する。画風の永続設定、適用対象の選別、シーン切り替えの判断は持たない。[ActorHud](ActorHUD.md) は名札やロックオン表示のままとし、モデルの描画設定を経由させない。
- ToyKitGear の [Environment Editor](../../ToyKitGear/src/GearEditor/Environment/EnvironmentEditor.cpp) で共通値と例外を編集する。Character Designer では確認用の環境とプリセットだけを選択し、モデル差し替え、単体表示、テスト再生と相手にも反映する。選択はキャラクターや環境に書き戻さない。Designer は型付きデータを扱い、JSON を直接操作しない。

StarRelayGear の環境に追加する部分の例。

```json
{
  "meshRendering": {
    "toon": false,
    "outline": { "factor": 1.0, "color": [0.2, 0.2, 0.2] },
    "characterOverrides": {
      "Toby": { "toon": true, "outline": { "factor": 1.01 } }
    }
  }
}
```

省略時はオフ、倍率 1、色は RGB 各 0.2。例外で省略した項目は環境の共通値を使う。明示した false や倍率 1 と未指定を区別する。倍率は現行の 0.9〜1.2 を保ち、色は有限の RGB 3 要素、定義 ID は既存規則で検証する。未知キー、不正型、不正な数値は拒否する。別のスタイル資産、継承階層、汎用管理クラスは導入しない。

### 適用順と寿命

1. [SceneCharacters](../../ToyKit/src/KitScene/SceneCharacters.cpp) の SetPlayer、AttachEvents と実際の生成箇所を照合する。借用プレイヤー、NPC、同行者、敵の追加・再出現、CastActor、手動生成を含める。名札を登録しない個体にも適用する。初回描画と作品固有の装飾より前に基本値を設定する。
2. 環境切り替え時は対象の有効な参照を既存の管理経路から取得する。破棄済みの個体、同じ ID の再生成、シーン終了後に古い参照を使わない。環境なしの場合は既定値を使い、前のシーンの値を持ち越さない。
3. 基本値の変更時のみ該当項目を更新する。トゥーンと輪郭は環境の切り替え時に離散的に変更し、既存の照明補間は維持する。毎フレームの上書きは避ける。プレビュー取消と読込失敗では最後の有効な設定に戻す。
4. [影の演出](../../Game/OniTaiji/src/Field/OnigashimaShadow.cpp)、[村のボス](../../Game/OniTaiji/src/Village/VillageBoss.cpp)、[幻影](../../Game/OniTaiji/src/Village/VillageInvitation.cpp) などの個体別演出を優先する。基本値が変わる最中の演出も調査し、終了時には現在の環境値を使う。発光、無敵演出、透明度、残像、ボーンライト、出現・退場処理には干渉しない。

## 移行フェーズと完了条件

各フェーズで関連ターゲットをビルドし、テストと未確認事項を記録して独立コミットする。設計変更は理由も本書に残す。

| 段階 | 作業 | 主な検証 |
| --- | --- | --- |
| P0 計画 | 現状調査と本書のみ | 基準ブランチ、関連テスト、文書リンク |
| P1 比較基準 | 生成経路・演出・環境別に現行の実効値を記録。ゲームとプレビューに比較テストを追加 | GL・Vulkan でトゥーン値、輪郭パスの有無・色・倍率、特殊演出と再出現を確認 |
| P2 未使用機能撤去 | CharacterCreateInfo の speechText、speechFontPath、speechFontSize、speechColor と生成処理、不要な依存、文書記載を削除。代替 API は追加しない | 参照検索、ビルド、名札・会話・足音・環境音の回帰 |
| P3 環境定義 | Desc、解決処理、環境 JSON、既定値、検証、保存と再読込を実装。既存作品への適用はまだ切り替えない | EnvironmentTests で省略、部分上書き、明示的なオフ、異常値、保存競合、取消を確認 |
| P4 実行・編集経路 | 適用処理と Environment Editor の編集、Character Designer の環境プレビューを準備し、専用テストで検証 | 既存作品で二重適用しない。環境切り替え、編集復元、生成順、破棄順、個体演出を検証 |
| P5 一括移行 | ゲーム、両 Designer、テンプレート、テスト、データを新方式に切り替える。同じコミットで Character の旧 2 キー、生成情報 3 項目、転記・描画・検証・編集処理を撤去 | 41 件と C++ 定義の移行前後を比較。旧キーの拒否、生成物の再読込、プレイヤーと NPC の混在、特殊演出を確認 |
| P6 最終回帰 | main との差分レビュー、公開 API・利用例・索引更新、旧経路の残存検索 | 全 CTest、GL・Vulkan の GameplaySmoke、DesignerPreviewSmoke、OniTaijiEventSmoke の通常・ボス・夜明け・分岐、StarRelay 系、Starter・ActionRPG。P1 と表示・進行を比較 |

旧データの自動読み替え、旧 API の別名、キャラクター側の予備設定は残さない。撤去対象の検索では Object 用の同名項目と ToyLib の描画 API を区別する。未実施の目視確認や画面比較は成功扱いにしない。

### P0 検証記録

Ninja Debug で ToyKitTests、GearTests、StudioTests、GameTests をビルドした。CharacterTests、CharacterDesignerTests、EnvironmentTests、SceneTests、HudTests、OniTaijiTests、StarRelayTests、ManualLinks、ManualIndex が成功。旧 2 キーを含むキャラクター関連 JSON 41 件と本書のリンク先を確認した。実装変更、データ移行、GL・Vulkan の画面比較は P0 では実施していない。

### P1 比較基準

FieldSmoke の Momotaro、StarRelay と StarRelayGear の Toby・Master、Starter と ActionRPG の Player について初期化後のメッシュの Toon、輪郭倍率、色を検査する。Master は開始時に存在しないため配達フェーズで確認する。GL と Vulkan の 5 種のスモーク、関連 CTest 3 件が成功。比較は描画元の値で行い、画面のピクセル一致や特殊演出全体の目視確認は含まない。

### P2〜P3

P2 で未使用の常時テキスト 4 項目と生成処理を削除。製品コードの参照検索、関連 CTest 4 件、GameplaySmoke GL が成功した。P3 の C++ 定義は `EnvironmentDesc::meshRendering.defaults` と `characterOverrides`。例外の未設定項目は `Resolve(id)` で共通値に解決する。色は RGB 各 0〜1。既定のままなら環境 JSON にセクションを出力しない。

### P4〜P5 適用と移行

P3 では EnvironmentTests を含む 4 件で省略値、明示的なオフ、部分指定、不正値、実ファイルの保存・再読込と競合を検証した。P4 で Editor と適用処理を準備し、関連 CTest 3 件と GL・Vulkan の GameplaySmoke、DesignerPreviewSmoke が成功。P5 でシーン、単体プレビュー、テスト再生の本体・相手・追加の敵を切り替えた。

環境適用時に SceneCharacters が直前の設定と比較する。追加の個体リストを保持せず、プレイヤー、NPC、同行者と SpawnGroup の所有個体を列挙する。生成時は新しい環境の値を適用する。更新時は項目ごとに直前の環境値と異なるメッシュ値を演出として維持する。既存作品では演出中に基本の輪郭値を変更する経路はない。演出の開始と終了を追跡する管理器は追加していない。別の基本値へ切り替えた後に演出を解除する作品では、その時点の環境値を再適用する。

41 件の移行元から旧 2 項目を除いた JSON は移行後と一致した。OniTaiji の 17 環境と FieldSmoke、StarRelayGear、生成テンプレート、Designer フィクスチャの合計 567 通りで Toon と倍率を照合。P5 の関連 CTest 8 件と GL・Vulkan 各 6 種のスモークが成功した。

### P6 最終回帰

- Ninja Debug で関連ターゲットをビルド。CTest は 51 件成功、失敗なし。CoolClock、Fermat、FirstLight、Ouroboros、SpiralGalaxy、StarRelayRaw の APIIndex 6 件はスキップ。
- OpenGL と Vulkan で各 13 件成功。Gameplay、DesignerPreview、OniTaijiEvent（通常、boss、dawn、mercy）、StarRelay（通常、timeout、Gear、App、Raw）、Starter、ActionRPG を実行した。
- OniTaiji の同行者とボスの Toon、解放演出の輪郭倍率 1.035 と金色、StarRelay の環境変更と復元時の Master と Toby の設定、ActionRPG の敵の既定値を回帰テストに追加した。
- main との差分と製品コードを確認。旧 appearance キーは読込時に拒否し、常時テキストの設定と生成経路は撤去した。汎用メッシュと静的オブジェクトの描画設定は対象外。
- 比較対象は移行データ、実行時のメッシュ値、ゲーム進行。画面のピクセル比較と Designer の手動操作は未実施。

### P7 出現通知中の環境変更

敵の生成時は、基本の画風を適用してから `OnEnemySpawned` を呼び、その後で SpawnGroup に登録する。通知中に環境を変更すると、登録済みの個体だけが更新され、出現中の敵には変更前の設定が残っていた。NPC は通知前に登録されるため、この補正は不要。

敵の出現通知がある場合だけ、通知直前の設定を退避する。通知後に環境の画風が変わっていれば、その敵に既存の差分適用を行う。出現順、登録順、演出値の扱いは変更しない。通知途中の環境変更は通知終了時の設定で反映する。

GameplaySmoke で Bunny の出現通知中に輪郭色を赤にし、環境側で Toon をオフ、輪郭倍率を 1.03、色を緑に変更する。修正前の GL で Toon・倍率の検査失敗を再現した。修正後は Toon と倍率が更新され、赤が維持された。関連 CTest 2 件と GL・Vulkan の GameplaySmoke、OniTaijiEventSmoke のボス戦が成功した。

### P8 プレビュー環境の選択と再読み込み

Character Designer は初回のみ、読み込めた環境の先頭を選ぶ。Default は環境の指定を外した状態で、シーンの既定プリセットとは別。環境の読み込みエラーをシーン単位で扱い、再走査時に選択中の環境が消えた場合は警告を出して Default に戻す。選択はプロジェクトに保存しない。

DesignerPreviewSmoke の一時プロジェクトで、不正な環境ファイルが先にあっても Run を読み込めること、Run が消えて別の環境だけが残っても Default に戻ること、Run を復元しても再走査で選択が変わらないことを確認した。GL・Vulkan と関連 CTest 4 件が成功した。

### P9 最終確認

P7・P8 適用後に Ninja Debug の関連ターゲットを再ビルド。CTest は 51 件成功、失敗なし。P6 と同じ APIIndex 6 件はスキップ。P6 と同じ 13 ケースを OpenGL・Vulkan のそれぞれで再実行し、全 26 件が成功した。移行前と比較した 41 件の定義、567 通りの Toon と輪郭倍率は一致した。旧 Character 設定の製品コード参照は見つからなかった。

個体演出と環境値が一致した場合の制約は引き続き適用される。Designer の選択操作の手動確認、画面のピクセル比較は実施していない。
