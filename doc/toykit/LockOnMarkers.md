# ロックオンの足元マーカーを ActorHud に統合する

## 利用方法

[HUD Designer](ui.md) で画像と対象を指定する。SceneCharacters がプレイヤー設定時に観測者を登録し、HUD 適用時に画像と表示条件を同期する。演出の開始・終了では次のように切り替える。

```cpp
GetActorHud().SetLockOnMarkersVisible(false);
// 演出終了後、現在の選択状態で再表示する。
GetActorHud().SetLockOnMarkersVisible(true);
```

単独のプレビューでは `hud.SetLockOnMarkers(layout.lockOnMarkers, assets)` と `hud.SetLockOnObserver(&player)` を呼ぶ。観測終了時は `hud.SetLockOnObserver(nullptr)` で解除する。候補の列挙には `LockOnController::VisitCandidates`、変更通知には `SubscribeSelectionChanged` を使う。戻り値を手放すと購読が解除される。`Character::GetLockOnController()` は読み取り専用で、ロック操作は Character の API、状態確認は `IsTargetLocked()` に統一する。ActorHud が通知を購読し、候補ごとの部品を対象の Actor に取り付ける。候補から外れたとき、撃破通知、退場時の `OnDeactivated`、観測者の Reset、HUD の Clear で不要な部品を外す。

## P0 調査時点の仕様

基準は main の `427e06044`。移行対象は足元の候補画像と確定画像。索敵、入力、カメラ、照準、攻撃、ロック解除の仕様を維持する。

### 移行前の経路と維持する挙動

| 箇所 | 調査結果 |
| --- | --- |
| [Player.cpp](../../ToyKit/src/KitCharacter/Control/Player.cpp)、[Character.cpp](../../ToyKit/src/KitCharacter/Character.cpp) | プレイヤーの設定からロックオンを有効化する。センサーと画面投影を使い、ヒットストップ中にも対象を検証する。撃破時などの Reset を維持する。 |
| [LockOnController.cpp](../../ToyKit/src/KitCharacter/Combat/LockOnController.cpp) | 活動中で未撃破の対象の本体コライダーを採用。候補を画面 X で安定ソートし、初期選択は設定に応じて最近または中央。左右選択、攻撃中の制限、距離超過による即時解除、見失い猶予、撃破時の再選択を担当する。 |
| [Prefab.cpp](../../ToyKit/src/KitWorld/Prefab/Prefab.cpp) | 対象ごとに画像がある側の部品を生成。候補と確定は排他。別の観測者に表示が移った後、古い側の解除が新しい表示を消さない。死亡開始、退場、撃破で消す。 |
| [CharacterFactory.cpp](../../ToyKit/src/KitCharacter/CharacterFactory.cpp)、[CharacterPresentation.cpp](../../ToyKit/src/KitCharacter/CharacterPresentation.cpp) | appearance の画像と地面追従設定を CharacterCreateInfo に転記し、本体初期化時に SetupTargetSprites を呼ぶ。 |
| [AppearancePanel.h](../../ToyKitGear/Apps/CharacterDesigner/AppearancePanel.h) | Character Designer が画像と地面追従を編集し、候補・確定・オフを試写する。再生側は実際の Character 生成に依存している。 |

**ロック状態と表示状態は一致しない場合がある。** 通常更新は距離制限なしで候補を更新し、初回選択・切り替え時は解除距離で絞る。見失い猶予中はロックが残っても候補集合から外れた対象のマーカーは消える。Release は有効な候補に戻し、Reset は候補も消す。Retargeting 中は攻撃完了まで再選択しない。HUD で再投影・再選別したり、LockedCollider だけから表示を復元したりしない。

描画は [GroundConformSpriteComponent](../../ToyLib/src/Graphics/Sprite/GroundConformSpriteComponent.cpp) を使用する。幅・奥行き各 5、加算合成なし、アルファ 1、地面からの高さ 0.2、分割数 4、中心との最大高低差 0.6、初期非表示。地形、斜面、段差、Plane / Ocean、空中での中心位置と接地判定を維持する。

### データの移行元

OniTaiji の [Characters](../../Game/OniTaiji/KitGear/Characters) 全 31 件は地面追従が有効。候補画像は `Definitions/Textures/UI/candidate.png`、確定画像は `Definitions/Textures/UI/lockon.png`。画像自体は変更しない。

| 画像 | 定義 ID |
| --- | --- |
| 両方あり（23） | Bunny、Cactoro、Calamity、CalamityAwakened、Dino、FrostOni、GroveSpirit、Hisui、HisuiCompanion、Inumaru、InumaruCompanion、MagakageBoss、MagakageClone、MasterBoss、Ninja、Orc、PassOni、Rasetsumaru、Sarukichi、SarukichiCompanion、ShadowBeast、ShadowOni、SnowApe |
| 両方空（8） | Grandfather、Grandmother、Master、Momotaro、Noriko、YoungGrandfather、YoungGrandmother、YoungMaster |

同じ役割でも差があるので、実際に表示され得る対象と画像設定は分けて検証する。画像なしでも選択可否は変えない。StarRelayGear の Master・Toby、標準テンプレート 4 件、ActionRPG の Player、Designer フィクスチャの Guide・Toby、[Defaults.json](../reference/toykit/Defaults.json) の例も両画像が空で地面追従は有効。計 41 件の設定から旧キーを撤去する。Starter と ActionRPG の生成物、C++ 定義、FieldSmoke の共有 HUD も確認する。

## 統合方針

- **ToyLib** は描画と接地計算を継続する。所有 Actor の GravityComponent から GroundPose を読むため、名札用の別 Actor には移さない。対象本体に取り付け、部品のメモリ所有は引き続き Actor とする。
- **LockOnController / Character** は候補と確定対象を読み取り専用で提供する。列挙時に有効な対象の参照と確定フラグを渡す。内部の並べ替え用データやコライダーの生ポインタを HUD に保存しない。Controller は HUD やスプライトを参照しない。
- **Scene** は操作中の観測者を ActorHud に指定し、交代・解除時に切り替える。単独プレビューも同じ経路を使う。既存の演出で名札だけを隠す指定には連動させない。ロック解除や入力制限がある場面は従来のゲーム側の処理を保つ。
- **ActorHud** は観測者 1 人と複数の表示対象を管理する。候補・確定の差分を反映し、対象ごとに自身が作成した部品だけを再利用・解除する。描画順と切り替えフレームを比較し、まず従来どおり候補・確定の部品を分ける。名札の有無や名前が空かどうかには依存させない。

### 同期と寿命

1. `SetLockOnObserver` で観測者を登録し、現在の状態を初回同期する。SceneCharacters の SetPlayer、プレイヤー再生成、借用切り替え、RuntimePreview を確認する。ロックオン無効・観測者なしなら表示しない。
2. 入力直後の切り替え、通常更新、ヒットストップ中の検証、解除・Reset の結果を同じ描画フレームで反映する。Scene の Tick は Actor 更新より前なので Tick だけのポーリングは避ける。既存の Signal と購読解除を優先し、観測状態が確定した時点で通知する。表示停止中もゲームの更新を続け、復帰時は最新状態から同期する。
3. 定義 ID は表示設定、InstanceId は個体の区別に使う。TargetHandle と ActorHandle を都度解決する。古い観測者の購読を外してから新しい観測者に切り替える。対象が先に死亡・退場した場合は候補更新を待たずに消す。即時破棄、同種再出現、観測者先行破棄も検証する。
4. HUD の Clear・破棄と Scene 終了時に購読を解除し、有効な本体から専用部品を RemoveComponent で外す。対象が既に破棄された場合は部品を参照しない。更新走査中の追加・削除は ComponentCollection の遅延反映に従う。同型の他エフェクトは消さない。再読込で部品や購読が増殖しないことを確認する。

### HUD 定義と編集

`HudLayoutDesc::lockOnMarkers` に有効設定、候補・確定画像、幅・奥行き、地面からの高さ、地面追従、対象定義 ID の指定をまとめる。画像未設定の側は非表示。セクション未指定は表示なし。対象指定を省略した場合は全候補、明示した場合は列挙した定義だけに適用する。OniTaiji は画像ありの 23 件を明示し、画像なしの 8 件と未登録対象への意図しない表示を防ぐ。共有 HUD は実際の割り当て先を調べて一度だけ移行する。

`SetLockOnMarkersVisible(false)` はマーカーだけを停止し、`SetAllVisible(false)` は全体を停止する。再開しても永続設定や各表示の個別停止を上書きしない。表示停止で Release や Reset を呼ばない。プリセット、継承、多人数用の表示レイヤー、汎用マーカー基底クラスは追加しない。

HUD Designer は型付きデータを HudDocument 経由で編集する。ToyKit が JSON、値域、画像の解決と読み込み可否、保存競合、失敗時の復元を扱う。適用前に画像を検証し、失敗時は最後の正常な HUD を保つ。Character Designer は画像・追従の編集欄を撤去し、確認用の候補・確定・オフは選択中の HUD を参照する。プレビュー選択は保存しない。

## 移行手順と完了条件

各フェーズで関連ターゲットをビルドし、検証結果と未確認事項を記録して独立コミットする。実行経路と既存データの切り替えは P4 にまとめ、途中で既存作品を開けなくしない。

| 段階 | 作業 | 検証 |
| --- | --- | --- |
| P0 調査・計画 | 本書と ActorHUD からの導線のみ | 基準ブランチ、既存テスト、文書リンクを確認 |
| P1 比較基準 | 観測者・対象・シーン別の実効設定、操作から描画までの順序を記録。通常、傾斜、水面、撃破時の代表画面を採取 | LockOnTests と GameplaySmoke。猶予、左右選択、攻撃中、ヒットストップ、観測者交代を固定 |
| P2 HUD 定義 | 型、検証、読み書き、診断、HUD Designer の編集・プレビューを追加 | HudTests、HudEditorTests。保存再読込、片側画像、破損画像、取消、保存競合、共有先を確認 |
| P3 ActorHud 統合準備 | 読み取りと状態通知、観測者登録、表示切り替え、部品回収を実装。既存ゲームに二重登録しない | テスト用の独立した対象で複数候補、解除、再選択、死亡、破棄順、全体停止・復帰を確認 |
| P4 一括移行・撤去 | Scene、両 Designer、実データ、テンプレート、テスト、文書例を切り替える。Prefab の TargetMarker、所有者、スプライト、専用 API、Controller の表示命令と表示専用の前回候補、Character の旧 3 キー・メンバー・生成・検証・診断を削除 | 41 件を照合。旧キーの拒否と残存検索。LockOnTests の選定テストと HUD 表示テストを分離し、既存の寿命・猶予の検証を維持。保存後の再読込と生成物を確認 |
| P5 最終回帰 | 制作ガイド、利用例、索引、検証記録を更新。互換処理、移行専用コード、重複部品の残存を確認 | 全 CTest。GL・Vulkan で GameplaySmoke、DesignerPreviewSmoke、OniTaijiEventSmoke の通常・ボス・イベント経路を実行。P1 と表示位置、寸法、色、接地、切り替えフレーム、操作・進行を比較 |

旧キーは Character の `appearance.candidateTexture`、`appearance.lockedTexture`、`appearance.fitToGroundPlane`。旧読み替えや二重保存は残さない。位置指定用の FindMarkerWorldPosition、地形描画部品、視界センサー、戦闘用ロックオン設定は撤去対象に含めない。

### P0 の検証記録

Ninja Debug で ToyKitTests、GearTests、GameTests をビルド。LockOnTests、CharacterTests、HudTests、HudEditorTests、OniTaijiTests、SceneTests と ManualLinks、ManualIndex の計 8 件が成功した。P0 は調査と計画のみ。GL・Vulkan の実画面比較と新方式の動作検証は未実施。

### P1 比較基準

GameplaySmoke のプレイヤー再生で、候補画像と確定画像を持つ対象を投影し、同じフレームで確定 → 解除 → 再ロックする。確定・解除直後に該当画像が表示され、傾斜 y = 0.1x で 25 頂点、幅・奥行き 5、接地面から 0.2 となることを GL・Vulkan で確認した。床なしではメッシュを生成しないため、比較時だけ地形を置く。既存の地面追従テストは水面と傾斜を扱う。LockOnTests も成功。比較には画像素材と実際の描画キューを使い、画面全体のピクセル比較は行っていない。

### P2〜P4 の検証記録

- P2 で HudTests、HudEditorTests、翻訳監査が成功。片側だけの画像、対象一覧の省略と空集合、HUD の保存・再読込、不正な画像の検証を追加した。
- P3 で LockOnTests、CharacterTests、HudTests と GL・Vulkan の GameplaySmoke が成功。移行前と新経路を別々に動かして P1 の描画条件を確認した。
- P4 で関連 9 テストと両バックエンドの GameplaySmoke が成功。移行前の JSON 41 件から旧 3 項目だけを除いた内容が移行後と一致した。Field、Village、Snow、Mountain、Onigashima、Prologue の各 HUD で全 31 定義の画像ペア、寸法、高さ、地面追従を照合した。Title は対象外。旧キーを含む Character は読み込みを拒否する。
- コライダー無効中は候補の列挙から外れる。別の観測者がセンサーを更新しただけではプレイヤーのロック状態は変わらない。LockOnTests はロックの継続と列挙結果を分けて検証する。

### P5 最終回帰

Ninja Debug をビルドし、公開ヘッダー索引を更新。全 CTest は 51 件成功、6 件スキップ、失敗なし。スキップは CoolClock、Fermat、FirstLight、Ouroboros、SpiralGalaxy、StarRelayRaw の APIIndex。GameplaySmoke では撃破直後の回収、全体・個別停止、観測者解除と再登録、対象一覧が空の場合、確定画像のみの場合、再適用時の部品数も確認した。

OpenGL・Vulkan の双方で GameplaySmoke、DesignerPreviewSmoke、OniTaijiEventSmoke（通常、--boss、--dawn、--mercy）の計 12 実行が成功。表示比較は画像参照、可視性、描画キュー、傾斜上の頂点位置に基づく。全場面のピクセル一致、半透明物との重なり順、Designer の手動操作は未確認。

### P6〜P8 定義と API の整理

- P6 で省略時の値を Desc の初期値に統一した。対象一覧は重複 ID を含む場合に読み込みエラーとする。省略は全候補、空配列は対象なし。HudTests と HudEditorTests で部分指定、重複拒否、保存・再読込を確認した。
- P7 で観測者から変更可能な Controller と通知元を公開する経路を撤去した。LockOnTests で戻り値の型、購読中の通知、解除後の状態保持を確認した。CharacterTests、HudTests も成功した。
- P8 で実行時と Character Designer の画像取得を `ActorHud::LoadMarkerTexture`、描画設定を `ActorHud::ConfigureMarker`、対象判定を `HudLockOnMarkers::Includes` に揃えた。画像パスが空なら画像なし、指定した画像の取得失敗は例外として扱う。
- Scene はメニュー交換前に画像を確認する。HUD の適用時は AssetManager のキャッシュを参照し、設定と画像が両方一致したときだけ部品を維持する。Designer からの直接適用も画像取得に失敗した場合は前の部品を保持する。ファイル破損を検出するため、保存時にはキャッシュを使わず実ファイルを検査する。

### P9 回帰検証

[HUD の利用例](ui.md) に合わせて確定画像のみの JSON を保存・再読込し、対象一覧の省略、空、個別指定を HudTests で検証した。移行前の 41 定義と 6 HUD を再照合し、製品コードとデータに旧画像キー、Prefab のマーカー操作、変更可能な Controller の取得経路が残っていないことを確認した。

Ninja Debug の全 CTest は 51 件成功、失敗なし。スキップは P5 と同じ APIIndex 6 件。P8 と P9 で次の試験を OpenGL・Vulkan の双方で実行し、計 26 実行が成功した。

- GameplaySmoke と DesignerPreviewSmoke。設定を変えず再適用すると部品の状態が保たれ、高さを変えると候補・確定の双方が更新される。
- OniTaijiEventSmoke の通常、--boss、--dawn、--mercy。
- StarRelaySmoke の通常、--timeout、StarRelayAppSmoke、StarRelayGearSmoke、StarRelayRawSmoke。
- StarterSmoke と ActionRPGSmoke。

画面全体のピクセル比較、半透明物との重なり順、Designer の手動操作は未確認。表示の比較範囲は P1 と P5 に記載した自動検証に限る。

### P10 通知のタイミング

- `Prefab::OnDeactivated` は死亡開始、ステージ退出、直接退場のいずれか最初の時点で一度通知する。死亡演出後や倒れたままの個体を回収するときには再通知しない。出現途中の直接退場も通知する。`OnDespawnStarted` と `OnDespawned` のタイミングは維持する。
- `SubscribeSelectionChanged` の購読者には、一回のロック操作・更新につき最大一回、確定後の候補と選択状態を渡す。左右切り替えでは途中の解除を通知しない。撃破後の再選択を待つ場合は Retargeting、同じ更新で再選択できた場合はその結果を通知する。ヒットストップ中の単独の ValidateTarget でも待機への移行を通知する。
- 通常の候補更新は候補が同じでも一度同期する。候補の差分を保持するキャッシュは追加しない。すでに解除済みの Release や空の Reset は通知しない。

### P11 通知と破棄順の回帰検証

- LockOnTests で初回選択、左右切り替え、距離超過、撃破直後の再選択、攻撃中の待機と復帰、ヒットストップ用の単独検証について、通知回数と通知時点のモード・対象を確認した。Release と Reset の連続呼び出し、購読者より先に Controller を破棄した場合の最後の解除も検証した。
- CharacterTests で死亡後の自動回収、倒れたまま保持した後の回収、ステージ退出後の回収、直接退場の各経路で OnDeactivated が一度だけ発生することを確認した。
- GameplaySmoke で出現途中の直接退場と、ロック中に HUD を先に破棄してから再登録する経路を確認した。部品の回収後もロックは維持され、再登録直後に確定画像が一つだけ表示される。

Ninja Debug の全 CTest は 51 件成功、失敗なし。スキップは P5 と同じ APIIndex 6 件。P9 と同じ 13 経路を OpenGL・Vulkan の双方で実行し、計 26 実行が成功した。移行元の 41 定義と 6 HUD の照合も再実施した。画面全体のピクセル一致、半透明物との重なり順、Designer の手動操作は未確認。
