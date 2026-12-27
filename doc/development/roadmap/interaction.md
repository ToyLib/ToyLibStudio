# Interaction の共通化とマスター会話の移行

手順1〜4の実装とマスターのデータ移行を完了。操作条件は CharacterDesc の InteractionSpec、フェーズごとの有効状態と台本は PhaseScenario で管理する。[現行の設定方法](../../toykit/phases.md) を参照。手順5〜6の StaticObject、型単位の一括指定、収集例は未実装。

## どこに何を設定するか

| 設定先 | 持つもの | 例 |
|---|---|---|
| Character / StaticObject の型定義 | 基本の操作、距離、案内文、実行条件、成功時の処理 | Master の Talk、Peach の Collect |
| Scene Layout | 型、位置、個体を参照するための targetId | Peach01、Peach02、Peach03 |
| 配置された個体 | 取得済みなどの実行時状態 | Peach01 だけ取得済み |
| Phase | 必要な個体の有効化・無効化、会話先の差し替え、進行条件 | MasterEvent で会話を有効化、桃を3個取得して遷移 |
| Scenario / GameFlow | 会話の分岐、選択結果の通知、遷移先 | 「雪原へ行く」で OniTaiji.GoSnow |

桃は型に操作を一度設定する。100個配置しても Phase に書く収集条件は1件。操作設定のない背景物は候補に登録しない。初版は A ボタンによる Talk と Collect に絞り、接触、破壊、複数操作の選択、所持品、セーブをまたぐ取得状態は後続で扱う。

## 実装手順

### 1. 現行動作をテストで固定する

- [InteractionList](../../../ToyKit/include/KitGameplay/Interaction.h)、[会話の登録](../../../ToyKit/src/KitScene/IScene.cpp)、[会話の実行](../../../ToyKit/src/KitScene/IScene_Interaction.cpp) を起点に、候補選択から Scenario 終了までを追う。
- [GameplaySmoke](../../../tests/Smoke/GameplaySmoke.cpp) と関連テストに、距離外、同距離の登録順、操作不能、空中、会話中の再入力、対象退場のケースを追加する。
- 下記のマスター移行表を基準に、両シーンの選択結果と再会話を記録する。StarRelay の師匠への配達は独自の C++ 操作なので、会話移行の対象外とし、回帰確認に含める。

完了条件は、移行前の入力可否とシグナルの発行回数を比較できること。

### 2. ToyKit に保存可能な共通定義を追加する

- 既存のコールバック型 InteractionDesc は実行用に使う。保存用の InteractionSpec は StaticObject と共有できる型として設計し、まず CharacterDesc に任意で持たせる。初版は1定義につき操作1件とし、Talk のシナリオとプレイヤー役を扱う。
- 基本設定に現在の Phase の targetId 別指定を適用する。型別の一括指定は手順5で追加する。未指定は基本値を継承し、Phase を離れると差し替えを解除する。共有定義は書き換えない。無効時は案内も入力も止める。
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

[Master の定義](../../../Game/OniTaiji/KitGear/Characters/Master.json) に Talk、案内「師匠に話しかける」、半径 3.5、接地必須、プレイヤー役 Momotaro を集約する。NPC 役は配置の Master を使う。基本は無効とし、会話先を指定した対象フェーズでのみ有効にする。繰り返し会話できるようにする。

| 対象 | 新しい設定 | 動作確認 |
|---|---|---|
| [Field](../../../Game/OniTaiji/KitGear/Scenes/Field/Phases.json) | MasterEvent で Master を有効化し [MasterTalk](../../../Game/OniTaiji/KitGear/Scenarios/MasterTalk.json) を指定 | 「雪原へ行く」で OniTaiji.GoSnow が1回。「まだ行かない」は遷移せず再会話可能 |
| [Snow](../../../Game/OniTaiji/KitGear/Scenes/Snow/Phases.json) | MasterEvent で Master を有効化し [SnowMasterTalk](../../../Game/OniTaiji/KitGear/Scenarios/SnowMasterTalk.json) を指定 | 「草原に戻る」で OniTaiji.GoField が1回。「雪原に残る」は遷移せず再会話可能 |
| [Prologue](../../../Game/OniTaiji/KitGear/Scenes/Prologue/Phases.json) | PhaseStart の自動再生を維持 | 師匠への操作案内が出ず、自動会話が1回始まる |
| [FieldGround](../../../Game/OniTaiji/KitGear/Scenes/FieldGround/Layout.json) | 操作を有効化しない | 配置済みの師匠に新しい会話が発生しない |

完了条件は、旧 Talk 設定が全件なくなり、Designer で保存して再起動した後も表の動作が成立すること。A ボタン押下や Scenario.Finished だけで移動イベントを出さない。

#### 手順1〜4の検証記録

- macOS の Ninja Debug で全体をビルド。CTest は51件成功、対象のモジュールがない API 索引6件はスキップ。Master の保存・再読み込み、Phase の保存、旧 Talk 形式の拒否を含む。
- Vulkan で OniTaijiEventSmoke を通常と `--pause-return` の2通りで実行。序章、師匠登場、操作案内、移動を断った後の再会話、往復の移動イベント、ポーズメニューからの帰還を確認。StarRelaySmoke と GameplaySmoke も成功。
- 入力はテストからの仮想入力。物理ゲームパッドでの操作、Designer 画面の手動操作、FieldGround 単体での目視確認は未実施。

### 5. StaticObject に展開する

- StaticObjectDesc に InteractionSpec を追加し、同じ編集パネルで Collect と itemId を設定する。空の itemId を拒否し、保存・再読み込みで設定が一致することを確認する。
- 配置 ID と TargetHandle を対応付け、Character と同じ経路で操作を登録する。
- Collect は取得成功時に個体を取得済みにして候補から外し、表示と衝突を無効化してから Scene に Item.Collected を1回送る。EventSource に配置 ID と実行時の個体 ID、payload に itemId と取得者の collectorId を入れる。失敗時は状態を変えず通知もしない。
- 取得済みの配置 ID はシーン内で保持し、Phase 変更や同一配置の再生成で復活させない。シーンを新規開始したら初期化する。

完了条件は、NPC と桃が重なる場所でも案内した対象だけが反応し、連打や再登録で二重取得しないこと。

### 6. 収集例で共通化を検証して公開する

- 検証用シーンで Peach を3個以上配置し、基本は無効とし、Collect フェーズで Peach 型を一括で有効にする。既存の EventFilter に Item.Collected、itemId = Peach、count = 3 を設定する。対象フェーズ外で先に拾えて進行不能にならないようにする。
- 2個目まで遷移せず、別種の取得を除外し、3個目で一度だけ遷移することを確認する。計数対象はフェーズ中の取得成功回数。所持数は参照しない。
- 100個に複製しても操作定義と遷移条件を追加せず、個体ごとに取得できることを確認する。
- ToyKit、関連 Designer、OniTaiji、StarRelay をビルドし、操作・Phase・Scenario・データ保存の関連 CTest と実機での A ボタン操作を確認する。公開 API、Designer 操作手順、移行後のサンプルを更新し、実施結果と未確認事項を残す。

完了条件は、作品固有の取得コードを追加せず、Designer だけで配置からフェーズ遷移まで再現できること。
