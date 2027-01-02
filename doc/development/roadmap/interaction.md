# Interaction と Signal / Slot の共通化、マスター会話の移行

手順1〜8の実装とマスターのデータ移行を完了。操作条件は CharacterDesc の InteractionSpec、フェーズごとの有効状態は PhaseDefinition::interactions、会話を始める Slot は PhaseScenario で管理する。[現行の設定方法](../../toykit/phases.md) を参照。草原の桃収集を Designer の設定例とする。

## どこに何を設定するか

| 設定先 | 持つもの | 例 |
|---|---|---|
| Character / StaticObject の型定義 | 基本の操作、距離、案内文、実行条件、成功時の処理 | Master の Interaction.Activated、Peach の Collect |
| Scene Layout | 型、位置、個体を参照するための targetId | Peach1、Peach2、Peach3 |
| 配置された個体 | 取得済みなどの実行時状態 | Peach01 だけ取得済み |
| Phase | 必要な個体の有効化・無効化、会話先の差し替え、進行条件 | MasterEvent で会話を有効化、桃を3個取得して遷移 |
| Scenario / GameFlow | 会話の分岐、選択結果の通知、遷移先 | 「雪原へ行く」で OniTaiji.GoSnow |

桃は型に操作を一度設定する。100個配置しても Phase に書く収集条件は1件。操作設定のない背景物は候補に登録しない。初版は 決定ボタンによる Talk と Collect に絞り、接触、破壊、複数操作の選択、所持品、セーブをまたぐ取得状態は後続で扱う。

## 実装手順

### 1. 現行動作をテストで固定する

- [InteractionList](../../../ToyKit/include/KitGameplay/Interaction/Interaction.h)、[会話の登録](../../../ToyKit/src/KitScene/IScene.cpp)、[会話の実行](../../../ToyKit/src/KitScene/IScene_Interaction.cpp) を起点に、候補選択から Scenario 終了までを追う。
- [GameplaySmoke](../../../tests/Smoke/GameplaySmoke.cpp) と関連テストに、距離外、同距離の登録順、操作不能、空中、会話中の再入力、対象退場のケースを追加する。
- 下記のマスター移行表を基準に、両シーンの選択結果と再会話を記録する。StarRelay の師匠への配達は独自の C++ 操作なので、会話移行の対象外とし、回帰確認に含める。

完了条件は、移行前の入力可否とシグナルの発行回数を比較できること。

### 2. ToyKit に保存可能な共通定義を追加する

- 既存のコールバック型 InteractionDesc は実行用に使う。保存用の InteractionSpec は StaticObject と共有できる型として設計し、まず CharacterDesc に任意で持たせる。初版は1定義につき操作1件とし、操作成立時の Signal を扱う。
- 基本設定に現在の Phase の targetId 別指定を適用する。型別の一括指定は手順6で追加する。未指定は基本値を継承し、Phase を離れると差し替えを解除する。共有定義は書き換えない。無効時は案内も入力も止める。
- ToyKit の読み込み、検証、保存、削除、外部変更検出、保存失敗時の復元を整備する。距離の負値・非有限値、存在しない対象、重複する参照先、操作種別と矛盾する指定を拒否する。シナリオと役名はシーンごとに有効な組み合わせを検証する。

完了条件は、Character 定義と Phase 指定が保存・再読み込みで一致し、未設定の既存データも動くこと。

### 3. Prefab の操作を共通の経路で実行する

- Character の生成時に、設定から実行用の操作を作り RegisterInteraction に渡す。退場・再生成・シーン終了時に古い登録を残さない。
- InteractionList の最寄り選択を使う。案内と入力で同じ対象を参照し、入力時に対象が無効なら別の個体へ操作を転送しない。1回の押下につき1件だけ実行する。
- Talk は既存の会話再生と終了処理を使い、移動可能・接地条件、会話中の操作抑止、終了時の復帰を維持する。選択結果の発行は ScenarioPlayer に任せる。

完了条件は、複数の NPC が近くにいても案内した相手とだけ会話が始まり、連打で二重に開始しないこと。

### 4. ToyKitGear の編集と OniTaiji の移行を一緒に切り替える

- Character Designer に再利用可能な操作設定パネルを追加する。Scene で配置ごとの有効な設定を確認できるようにする。Flow Designer の Phase 編集では対象を選び、継承値と変更箇所を区別して表示する。差し替えを解除すると基本値へ戻る。
- Designer は型付きの下書きと ToyKit の API を使う。保存形式、参照検証、失敗時の復元を UI に重複実装しない。
- 下表のデータ移行と同時に、旧 Talk の読み書き、PhaseTalk の操作用登録、編集 UI、検証、テストデータを置き換える。旧形式の互換読み込みや二重登録は残さない。PhaseStart は独立した自動再生として維持する。

#### マスター移行表

[Master の定義](../../../Game/OniTaiji/KitGear/Characters/Master.json) に Interaction.Activated、案内「師匠に話しかける」、半径 3.5、接地必須を集約する。プレイヤー役 Momotaro は Slot が持つ。NPC 役は配置の Master を使う。基本は無効とし、会話先を指定した対象フェーズでのみ有効にする。繰り返し会話できるようにする。

| 対象 | 新しい設定 | 動作確認 |
|---|---|---|
| [Field](../../../Game/OniTaiji/KitGear/Scenes/Field/Phases.json) | MasterEvent で Master を有効化し [MasterTalk](../../../Game/OniTaiji/KitGear/Scenarios/MasterTalk.json) を指定 | 「雪原へ行く」で OniTaiji.GoSnow が1回。「まだ行かない」は遷移せず再会話可能 |
| [Snow](../../../Game/OniTaiji/KitGear/Scenes/Snow/Phases.json) | MasterEvent で Master を有効化し [SnowMasterTalk](../../../Game/OniTaiji/KitGear/Scenarios/SnowMasterTalk.json) を指定 | 「草原に戻る」で OniTaiji.GoField が1回。「雪原に残る」は遷移せず再会話可能 |
| [Prologue](../../../Game/OniTaiji/KitGear/Scenes/Prologue/Phases.json) | PhaseStart の自動再生を維持 | 師匠への操作案内が出ず、自動会話が1回始まる |
| FieldGround（当時の検証用シーン） | 操作を有効化しない | 配置済みの師匠に新しい会話が発生しない |

完了条件は、旧 Talk 設定が全件なくなり、Designer で保存して再起動した後も表の動作が成立すること。決定ボタン押下や Scenario.Finished だけで移動イベントを出さない。

#### 手順1〜4の検証記録

- macOS の Ninja Debug で全体をビルド。CTest は51件成功、対象のモジュールがない API 索引6件はスキップ。Master の保存・再読み込み、Phase の保存、旧 Talk 形式の拒否を含む。
- Vulkan で OniTaijiEventSmoke を通常と `--pause-return` の2通りで実行。序章、師匠登場、操作案内、移動を断った後の再会話、往復の移動イベント、ポーズメニューからの帰還を確認。StarRelaySmoke と GameplaySmoke も成功。
- 入力はテストからの仮想入力。物理ゲームパッドでの操作、Designer 画面の手動操作、FieldGround 単体での目視確認は未実施。

### 5. Signal / Slot を共通化する

手順5.1〜5.5を完了。攻撃命中を含む Scene イベントを複数の個体が購読できる。StaticObject も同じ購読 API を使う。物理判定、HP 更新、ヒットストップの決定は同期処理に残す。

#### 5.1 現行の棚卸しと回帰テスト

基点は `2c1fcc71`。[KitEvent の設計](kit-event.md) と [現行 API](../../reference/toykit/04-kit-event.md) を参照。以下は棚卸し後の変更を反映した配送経路。

| 経路 | 現在の発行元と受信先 | 共通化で守ること |
|---|---|---|
| [Signal<T>](../../../ToyKit/include/KitEvent/Signal.h) | Prefab の登場・退場・衝突・接地・攻撃受付、Character の攻撃判定・命中・被弾・操作モード変更、GameFlow のシーン状態を同期通知 | 発行中だけ有効な Actor ポインターを遅延配送に持ち込まない。接触の継続を毎回ゲームイベントに変換しない |
| [SceneCharacters](../../../ToyKit/src/KitScene/SceneCharacters.cpp) | OnDamaged から Character.Damaged、Status.HPChanged、撃破時に Character.Died。退場時は Character.Exited | 発行元は被弾・退場した個体。既存の発行順と回数、退場と死亡の区別を維持 |
| [Interaction](../../../ToyKit/src/KitScene/IScene_Interaction.cpp) / [ScenarioPlayer](../../../ToyKit/src/KitScenario/ScenarioPlayer.cpp) | 操作成立をキューに送り、Scene Slot で台本を開始。Scenario.Started / Finished と選択結果を通知 | 師匠の移動イベントは選択結果から一度だけ発行。操作ボタンと会話終了で重複発行しない |
| [IScene](../../../ToyKit/src/KitScene/IScene.cpp) / [GameFlow](../../../ToyKit/src/KitCore/Flow/GameFlow.cpp) | Phase.Entered / Exited は Scene 宛て、Scene.Entered / Exited は Game 宛て。通常更新とポーズ中に Dispatch | 同じ Phase の遷移判定、GameFlow の遷移判定、未処理通知の順と退出時の処理を保持 |
| [CharacterRuntime](../../../ToyKit/src/KitCharacter/CharacterRuntime.cpp) / Lua | Behavior の emitSignal と ConnectActor。Character.Greeted は Self、Character.ExitRequested は Target。受信名を context.events に格納 | 同名の複数回受信、発行元、payload は名前だけでは表現できない。既存の StateGraph の成立条件を保つ |
| [EventTriggerComponent](../../../ToyKit/include/KitEvent/EventTriggerComponent.h) / [StarRelay](../../../Game/StarRelay/Scenes/RelayScene.h) | 前者は明示的な Fire と once・cooldown を提供。後者は星の取得成功時に Item.Collected を発行 | 発行済みの結果を Slot が再発行しない。既存の取得回数による進行を維持 |

[EventBus](../../../ToyKit/src/KitEvent/EventBus.cpp) は既にキューを持つ。GameFlow とシーンが共有する既存のバスを使い、シーン専用の二重キューは作らない。配送中の発行は次回の Dispatch に回る。次の描画フレームまで待つ保証はない。

| Scope | 現行の配送規則 |
|---|---|
| Game / Scene / Phase | ConnectSlot は名前と Scope が一致した購読者へ配送。進行判定は別経路で、Phase 遷移は3種、シーン遷移は Game / Scene が対象。Phase 終了で Phase 宛てを破棄し、シーン終了後に残るのは Game 宛てのみ |
| Self / Target / Broadcast | ConnectActor は発行時に接続されていた自分、指定個体、全接続個体へ配送。退場後に同じ ID で生成された別個体には転送しない |

[EventRegistryTests](../../../tests/Smoke/EventRegistryTests.cpp) と [GameplaySmoke](../../../tests/Smoke/GameplaySmoke.cpp) で再入、配送中の解除、ポーズ、Phase・Scene 退出、再生成を固定する。初版は6種類を維持し、Scene 購読を全個体への Broadcast に変換しない。

#### 5.2 攻撃の確定点と標準 Signal を決める

[Character の判定](../../../ToyKit/src/KitCharacter/Character.cpp) と [Projectile の発射者](../../../ToyKit/include/KitGameplay/Projectile/Projectile.h) を基準にする。OnAttackReceived は HP 減少前に届く。OnAttackHit は HP が減り、攻撃者自身の攻撃コライダーと一致した場合に限り届く。[近接攻撃](../../../ToyKit/src/KitCharacter/Actions/Combat/MeleeAction.cpp) と [犬丸の突進](../../../ToyKit/src/KitCharacter/Actions/Movement/RushAction.cpp) はこの同期通知を使う。弾の着弾や壁との接触はダメージ確定を意味しない。

| ケース | Character.Damaged | 新規の Attack.Hit |
|---|---|---|
| 近接で HP が減る | 被弾者から1件 | 攻撃者から1件 |
| 飛び道具で HP が減る | 被弾者から1件 | 発射者を特定できれば発射者から1件 |
| 攻撃元のない直接の ReceiveHit で HP が減る | 被弾者から1件 | なし |
| 無敵、HP 減少なし、壁への着弾 | なし | なし |
| 致死打 | 通常の被弾通知に加えて Character.Died が1件 | 攻撃元が特定できれば1件。撃破数は Character.Died だけで数える |

- [標準定義](../../../ToyKit/src/KitEvent/StandardEvents.cpp) に Scene 宛ての Attack.Hit を追加。OnDamaged の橋渡しを唯一の発行箇所とし、DamageEvent の attacker から攻撃者を解決する。OnAttackHit や弾の衝突から重ねて発行しない。発行時点で攻撃元が失効していれば被弾通知だけを残す。
- EventSource は攻撃者の定義 ID、配置 ID（配置がある場合）、実行時個体 ID。payload は被弾者の定義 ID・個体 ID、実減少量 amount、remainingHp。配置 ID、定義 ID、個体 ID の区別と、整数型・文字列型の変換規則を EventDesc とテストで固定する。Scope の配送先と被弾者を混同しない。
- 同一フレームに2回 HP が減れば2件、1回の範囲攻撃で3体に与えれば3件。既存の被弾系列の後に Attack.Hit を追加し、致死打で Phase が変わる場合も含めて検証する。同じ打撃で次の Phase の条件まで進めない。

完了条件は [CharacterWorkflow](../../../tests/Smoke/CharacterWorkflow.cpp) と GameplaySmoke で上表、同時命中、発射後の退場、ヒットストップと突進の回数を確認できること。

#### 5.3 個体が Scene イベントを購読する API を用意する

- ToyKit の KitEvent に型付きの購読定義を置く。既存の EventFilter の名前・payload 条件・回数を再利用し、発行元の条件を追加する。初版の用途は「自分が与えた攻撃」「特定の仲間が受けたダメージ」。条件と回数の進捗は分離し、進捗を個体・購読ごとに管理する。
- Scene が生成時に必要な名前の Slot だけを接続する。個体が Connection を所有し、停止・退場・再配置で解除する。名前付き Slot は現状 Dispatch 開始時の一覧を使うため、新規個体が生成前のイベントを受け取らない規則を個体購読に設ける。既存のシーン初期化中の通知は維持する。
- 同じイベントを HUD、NPC、Phase が独立に受け取れるようにする。Slot の中で直接 StateGraph を遷移させず、次の Behavior 更新で条件を評価する。受信順と必要な値を保持し、同名の2件を1件に潰さない。消費・破棄の時点とポーズ中の蓄積上限を決める。
- 配送中の再発行、自己購読の循環、無効な接続をテストする。高頻度の攻撃でキュー長、購読数、配送時間を計測してから索引化の要否を判断する。

完了条件は同じ型の NPC を2体配置し、片方だけが条件を満たす場合と両方が同時に反応する場合を再現できること。Phase の計数は購読者数に依存しない。

#### 5.4 Designer と既存ゲームで検証する

- Desc は購読条件と反応の参照を持つ。JSON のキー、型変換、検証、保存・再読み込み、外部変更と失敗復元は ToyKit の API が担当する。Connection、受信内容、回数の進捗は保存しない。形式変更時は既存データを移行し、旧形式を残さない。
- ToyKitGear は既存のイベント定義・条件編集 UI と Signal / Slot の参照検索を再利用する。Character Designer で購読を設定し、Behavior Designer で遷移条件に使う。未登録イベント、届かない Scope、存在しない発行元、重複購読を診断する。
- OniTaiji の師匠の再会話・往復、敵撃破と退場、StarRelay の星の計数を再確認する。公開 API と操作ガイドを更新し、対象ビルド、CTest、保存往復と実行テストの結果を記録する。

### 手順5の検証記録

- 5.1 は SceneTests と GameplaySmoke で配送順、会話中の停止、Phase 切替時の計数を確認。
- 5.2 は CharacterWorkflow と GameplaySmoke で近接・弾・致死打、既存の同期反応を確認。
- 5.3 は保存往復、同一定義の2体の購読と解除を確認。Debug の EventRegistryTests で、キュー1,000件、全64購読が一致する配送は一例で19,063 µs。全件一致では名前による絞り込みの効果を判断できないため、索引の追加は保留。
- 5.4 は [操作ガイド](../../toykit/designers/character.md) と [API](../../reference/toykit/04-kit-event.md) を更新。Character Designer の購読表示、保存往復、不正な発行元の保存拒否、参照検索、プレビューでの命中から遷移までを自動テストの対象にした。

Debug ビルド成功。CTest は51件成功、モジュールのない6件の API 索引をスキップ。Vulkan で CharacterWorkflow の保存・再読込、GameplaySmoke、OniTaijiEventSmoke（通常とポーズ帰還）、StarRelaySmoke が成功。Designer の手操作と実機コントローラーは未確認。

手順6では取得通知に対して別の StaticObject が反応し、Phase が同じ通知を1回だけ数える経路を検証する。

#### 5.5 Interaction の発行と会話開始を分ける

- Character は操作条件と標準 Signal `Interaction.Activated` を持つ。操作成立時に定義 ID、個体 ID、配置 ID を付けて Scene のキューへ1件送る。
- Phase は配置単位の操作可否と Scene Slot を別々に管理する。現在の Phase、配置、個体を照合して StartScenario を実行する。重複入力、退出済みの個体、前フェーズの通知から会話を開始しない。
- ToyKit に型、JSON 変換、照合・検証 API を置き、Designer は型を編集する。草原と雪原を同時に移行し、旧 Talk と Interaction の台本直指定を削除する。
- 検証では Character と Phase の保存往復、旧形式の拒否、配置 ID の絞り込み、発行元と購読先の参照検索を確認。GameplaySmoke では配送前の再入力を含めて1件だけ発行し、配送後に会話を開始。OniTaijiEventSmoke では再会話、移動選択、草原・雪原の往復、ポーズ帰還を確認。

### 6. StaticObject に展開する（完了）

[Object Designer の取得設定](../../toykit/designers/object.md) と [KitWorld/Object API](../../reference/toykit/06-kit-object.md) を参照。Designer の ObjectDesc と C++ の StaticObjectDesc は同じ InteractionSpec を使う。Phase の有効状態は配置 ID、型、基本設定の順に解決する。

- StaticObjectDesc に InteractionSpec を追加し、同じ編集パネルで Collect と itemId を設定する。空の itemId を拒否し、保存・再読み込みで設定が一致することを確認する。
- 配置 ID と TargetHandle を対応付け、Character と同じ経路で操作を登録する。
- Collect は取得成功時に個体を取得済みにして候補から外し、表示と衝突を無効化してから Scene に Item.Collected を1回送る。EventSource に定義 ID、配置 ID と実行時の個体 ID、payload に itemId と取得者の collectorId を入れる。失敗時は状態を変えず通知もしない。
- 取得済みの配置 ID はシーン内で保持し、Phase 変更や同一配置の再生成で復活させない。シーンを新規開始したら初期化する。

完了条件は、NPC と桃が重なる場所でも案内した対象だけが反応し、連打や再登録で二重取得しないこと。

検証記録：SceneTests で Object の保存往復・空 ID の拒否・有効状態の優先順位、LayoutTests で配置の追加と複製を確認。GameplaySmoke で桃とマスターの操作候補、取得時の非表示・衝突停止、連打と再配置、シーン再開、別の配置物の購読とフェーズ切替を確認。Designer の手操作と実機ゲームパッドは手順7で確認する。

### 7. 草原で桃を3個拾って中ボス戦に進む（実装完了）

- [Object Designer](../../toykit/designers/object.md) で Peach に取得操作を定義し、草原に3個配置。基本は無効で、Exploration の間だけ Object/Peach を一括で有効にする。
- [フェーズの遷移条件](../../toykit/phases.md) は Item.Collected、itemId = Peach、count = 3。探索中の取得成功を数え、3個目で MidBoss に進む。草原の敵10体撃破条件は削除し、雪原は維持した。作品固有のコードや新規 API の追加はない。
- Vulkan の仮想 決定ボタン操作で、敵10体の撃破、別種の取得、桃2個では探索が続き、3個目で一度だけ遷移することを確認。中ボス撃破後の師匠との会話、雪原往復も確認した。
- テスト用コピーで配置を100個、条件の count を100に変更し、保存・再読み込み後に全個体を取得できた。操作定義と遷移条件の数は同じ。Designer の手操作と実機ゲームパッドは未確認。

## Phase 8　責務分離と移行後の整理（実装完了）

[標準 HUD](../../reference/toykit/08-kit-hud.md) と [Scene Slot の設定](../../reference/toykit/04-kit-event.md) を参照。発行元の条件は source に集約し、旧キー sourceId と selfOnly を拒否する。既存ゲームに旧キーを含む定義はなかった。

| 段階 | 実装と確認内容 |
|---|---|
| 8.1 | 会話枠の配置漏れを診断し、操作案内を外したときの誤警告を防ぐ。HUD の再適用を検証する。 |
| 8.2 | 標準 HUD の表示名と初期配置を ToyKit のカタログに集約し、Gear は一覧を翻訳して表示する。 |
| 8.3 | フェーズの上書きと配置 ID の採番を ToyKit に移す。継承と複製を検証する。 |
| 8.4 | Signal 発行元の定義 ID、配置 ID、個体 ID を分離し、発行・配送経路を検証する。 |
| 8.5 | Scene Slot の発行元選択を共通化し、保存往復、絞り込み、旧形式の拒否を検証する。 |
| 8.6 | 旧名称と未使用 API を整理し、文書、全体ビルド、CTest、ゲームの実行を確認する。 |

### Phase 8 の検証記録

- 8.1〜8.3 で会話枠と案内の診断、標準 HUD の追加・保存往復・翻訳、配置 ID の重複回避とフェーズの上書き解除を確認した。
- 8.4〜8.5 で初回 Enter の発行元、定義と配置の区別、取得物による別オブジェクトの反応、購読設定の保存往復と旧キーの拒否を確認した。
- 8.6 で全体ビルドと CTest を実施。51 件成功、モジュールのない API 索引 6 件はスキップ。Vulkan で GameplaySmoke、鬼退治の通常・ポーズ帰還・桃100個、StarRelaySmoke、AssetDesignerSmoke、DesignerPreviewSmoke が成功した。Designer の手操作と物理ゲームパッドは未確認。
- DialogueController::Supports は台本の登録とシーン退出後の解除を確認する SceneTests で利用しているため維持した。
