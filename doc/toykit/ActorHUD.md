# Actor HUD の設計と移行計画

OniTaiji の頭上名札、HP、ボス戦とプレイヤーの固定表示を、他作品でも同じ状態から構成できるようにする。Actor は名前・現在値・最大値・追従点を提供し、Scene が対象、条件、表示形式と中断期間を決める。ToyKit の HUD が複数表示の登録、配置、演出、解除を管理し、描画と投影は ToyLib の共通機能を使う。

## 移行と検証

1. P1 で既存の表示条件、寸法、色、時間変化、参照寿命を調べ API を決める。
2. P2 で追従と固定を扱う共通基盤を追加し、同一対象の複数表示、解除、対象消滅を検証する。
3. P3 で頭上表示の選択を Scene に移す。敵、NPC、画面外、死亡時を比較する。
4. P4 でボスとプレイヤーの共通部分を移す。被弾、回復、戦闘開始・終了、中断と再開を比較する。
5. P5 で旧 API と重複処理を削除し参照を検索する。
6. P6 で通常戦闘、ボス戦、破棄、シーン遷移を回帰確認し利用例を整える。

各段階で関連ターゲットをビルドし、実行可能なテストを行う。OpenGL と Vulkan の描画経路を保ち、実機で未確認の項目を区別する。

## P1 調査結果と設計判断

**IScene が小さな ActorHud を所有し、画面固定の部品とレイアウトは HudBindings に任せる。** 名前は HudGauge などに合わせる。同じ個体に複数の表示を登録できるよう、表示の識別子と個体の識別子を分ける。

### 2 案の比較

| 観点 | HudBindings を拡張 | ActorHud を独立させる（採用） |
| --- | --- | --- |
| 登録 | 既存の Bind 系 API と更新入口を集約できる。可変数の敵にはスロット ID と別の管理が必要 | 個体ごとの追従表示と固定スロットへの関連付けを管理。固定部品の生成は委譲 |
| 寿命 | レイアウト差し替えで再生成する部品と、再出現で入れ替わる個体を同じクラスで管理 | レイアウト再読込で追従表示を作り直さず、個体の失効だけを処理できる |
| 依存・テスト | メニューや時計にも使う汎用バインドに Prefab、ライフサイクル、ワールド描画の依存が増える | 状態取得と表示判断を部品なしで検証できる。Scene に更新順と終了処理を追加する必要がある |
| 主なリスク | スロットの親子可視性や Designer プレビューに個体管理が混入 | 更新の二重実行と解除漏れ。値の反映先を一本化し、終了順を明示する |

固定ゲージだけなら拡張案が小さい。実際には敵の再出現と HUD の再読込が独立し、頭上表示には矩形もスロットもない。これが分離の理由。独自のレイアウト、投影、ゲージ描画、タイマーは追加しない。

### 移行前の動作と比較基準

- **頭上** — ToyKit の KitCharacter/CharacterFactory.cpp はフォント未指定時に表示名を空にする。CharacterPresentation.cpp は非空時だけ別 Actor に TextBillboardComponent を生成する。本体の倍率を受けず、描画順 101、倍率 0.01、位置は本体座標の Y に nameHeight を加算。フォント、サイズ、色、黒縁は appearance に従う。PassOni は高さ 4.2、サイズ 26。状態があり HP 併記が有効なら名前に `  HP 12/20` を追加する。Grandfather と Momotaro は高さ 3.5、サイズ 26、名前のみ。グラフィカルな頭上バーは今回追加しない。
- **距離と中断** — SceneStage が Application に距離設定を貸し出し、終了時に自身の参照を解除する。ToyLib の TextBillboardComponent は描画時にシーン設定または個別設定を読み、最大距離が正なら境界以遠を除外し、手前のフェード幅で線形に透明化する。VillageMorning、OnigashimaMercy などの最大距離 1 への変更は近距離で見えるため、一律非表示に置換しない。World パスの UnlitQuad を維持する。
- **個体の寿命** — Character::RefreshStatus が文字を更新し、UpdatePresentation が位置を更新する。SetVisible は指定値と IsActive の論理積を名札に反映する。Prefab は出現フェード中に隠し、FinishSpawn で表示。BeginDying 自体は表示を変えず、Downed、退場開始、Despawn で隠す。Character のデストラクタが別 Actor を破棄する。FinishDespawn 後も Prefab が残り得るため、TargetHandle の失効だけでは判定できない。
- **固定表示** — KitUI/HUD/HudWidgets.cpp の UpdateValues は明示バインドを優先し、未登録なら source を読む。HudGauge は最大値が非正なら比率 0、それ以外は比率を 0〜1 に制限。SetValue は `12/20` を表示。被弾・回復時は即時反映し、比率が閾値以下で代替色に切り替える。この経路に遅延バーや補間はない。戦闘側の被弾処理は移さない。

固定表示の比較値は Game/OniTaiji/KitGear/HUDs/Field.json の例。各シーンの HUD 定義を正とし、数値をコードに複製しない。

| ID | 配置、サイズ、文字 | 通常色 → 代替色（RGB） | 条件 |
| --- | --- | --- | --- |
| PlayerHP | 親内 (12, 9)、316×26、18 | (0.25, 0.85, 0.35) → (0.95, 0.25, 0.20) | 30% 以下 |
| BossHP | Top (0, 42)、560×28、18 | (0.80, 0.20, 0.13) → (1, 0.43, 0.10) | 50% 以下 |

- **プレイヤーと同行者** — KitScene/IScene_HUD.cpp の ReadPlayerGauge は操作主体が存在し Active かつ状態取得可能なときだけ HP を返す。リソースの整数化とクールダウンは既存処理を維持。FieldMenu.cpp は現在の PartyMembers から定義ごとに同行者を引き直し、状態がなければ隠す。
- **ボス** — FieldMenu.cpp は指定フェーズ中、未撃破かつ mBossEncounter が解決できる間だけ表示。状態取得時に `名前  12 / 20` を設定し、状態がない場合は値を更新しない。VillageHUD も同経路。OnigashimaScene.cpp は形態ごとに同じ BossHP を再登録する。羅刹丸は Scene の mHp と mMaxHp を使い、最大値が正で勝利前かつ未終了の間だけ表示。跳び込み対象がいる間は警告文で数値を置き換える。RiverScene の明示的な非表示も維持する。

### P1 時点の API 案と所有関係

1. SceneCharacters のプレイヤー設定、NPC・同行者配置、敵の生成成功時（再出現を含む）に Scene が登録を決める。既存の作品用 OnEnemySpawned 等を上書きしない。手動生成は Scene から明示登録する。Character は名前、追従点、状態、本体の可視性を提供する。appearance は Scene が読む既定スタイルとし、Designer の型付き定義と保存形式を維持する。
2. `ActorHud::Track(target, style)` は追従表示ごとに登録 ID を返す。`SetVisible(id, visible)`、`SetAllVisible(visible)`、`Remove(id)` を用意する。全体の再開時も個別の非表示と Scene 条件を保持する。個体は TargetHandle、表示用 Actor は ActorHandle で毎回解決する。死亡開始時の表示を保持できるよう、Active だけで一律に判定しない。退場済み・失効時には表示用 Actor を破棄して登録を除く。
3. `BindHealth(slot, reader, format)` は固定表示をスロット単位で置換する。reader はハンドルを都度解決し、共通の現在値・最大値を返す。Scene 集計値も受け取れるようにする。名前・警告文と表示条件は Scene が指定する。PlayerHP の source と追従表示も同じ状態取得関数を使う。固定側は既存の BindGauge、ShowGaugeWhen、ReadPlayerGauge に接続し、HudGauge のポインタを保持しない。解除時は古いコールバックを外し、空いた専用スロットを隠す。再登録前の ID で新しい表示を消せないようにする。
4. IScene の初回配置後と通常 Tick のイベント配信・SyncPhase 後、mHud.UpdateValues の直前に追従表示を同期する。固定値は既存の UpdateValues 内で適用し、UpdateHud の可視性処理を維持する。再読込で複数回評価される reader は副作用を持たせない。ポーズ時の距離変更は描画時に反映する。Scene 終了時は mHud のリセット前に登録と表示用 Actor を解放する。HUD 単独破棄時も解放し、失効済み参照と二重解除を許容する。
5. P3 で Character の名札生成・更新・破棄と Prefab の SetNameBoardVisible フックを置き換える。P4 で固定 HP を移行し、P5 で旧参照を全体検索する。ToyLib の描画経路と Designer のプレビューにゲーム用の登録処理を持ち込まない。

### 検証記録と次の比較項目

P1 は Ninja Debug の ToyKitTests、GameTests をビルド確認し、CTest の CharacterRuntimeTests、SceneTests、CharacterTests、HudTests、OniTaijiTests が通過した。現行実装の基準確認であり、新 API の検証は P2 以降に行う。

P2〜P6 では同一個体の複数登録、片方だけの解除、同種の再出現、スロット再利用、HUD 再読込、対象と HUD の双方の破棄順をテストする。出現中の SetVisible、死亡アニメーション中の非表示、カットシーン復帰、初回描画と Tick 末尾への同期変更による一フレーム差に注意する。OpenGL / Vulkan の実画面、通常戦闘、ボス形態遷移、警告文、シーン遷移は P1 では未確認。

## 実装と使い方（P20）

[ActorHud.h](../../ToyKit/include/KitUI/HUD/ActorHud.h) は ToyKit.h からも利用できる。IScene は HudBindings の後に ActorHud を構築し、Unload で先に ActorHud::Clear を呼ぶ。単独利用でも HudBindings を先に作り、ActorHud より長く保持する。

### 頭上表示

SceneCharacters はプレイヤー設定時と NPC・同行者・敵のイベント登録時に ConfigureActorHud を呼ぶ。標準実装は表示名があるときに Track を呼ぶ。手動で Character を生成した場合は生成側で登録する。CharacterDesigner の再生プレビューも自身の ActorHud に登録する。

CharacterFactory は名前とワールド Y 方向の高さだけを `NameBoardDesc` に渡す。演者は標準登録から除外する。HUD Designer で既定スタイルを選び、必要に応じてキャラクター定義 ID にスタイルを割り当てる。未設定の HUD、既定も割り当てもない対象、明示的な空スタイルは表示しない。HUD 読み込み前の登録は保持し、初回適用時と再読込時に生存中の対象を更新する。

例えば HUD に定義した名前だけのスタイル `Name` を Scene から明示指定する場合は次のようにする。標準の自動選択を使う場合はオーバーライド不要。

```cpp
toy::kit::ActorHud::Id ConfigureActorHud(toy::kit::Character& body,
                                        const toy::kit::NameBoardDesc& anchor) override
{
    return GetActorHud().Track(body, anchor, {}, "Name");
}
```

単独利用では `SetNameBoards(layout.nameBoards, sceneID)` を呼ぶ。距離はシーン別設定を優先し、指定がなければ HUD 既定値を使う。最大距離 30、フェード幅 5 のときは 25 から薄くなり 30 で消える。最大距離 0 は無制限。

Track は Prefab 全般に使える。例えば防衛対象の tower に `GetActorHud().Track(tower, anchor, readHealth, "Health")` を登録すると、追従時に BindHealth と同じ形式の読み取り関数を呼ぶ。対象失効後は呼ばない。関数を省略した場合、Character は状態通知を使い、その他の Prefab は名前だけを表示する。Character 以外の個別の非表示は Scene が登録 ID に対して SetVisible で指定する。

Track は個体の TargetHandle と本体の ActorHandle、表示に必要なスタイルを保持する。名前が空、退場済み、または本体のハンドルが失効済みなら登録せず 0 を返す。名札は本体の表示状態と Active / Dying を確認する。Despawned または参照失効時に回収する。名札用 Actor の破棄予約でハンドルが失効した場合も次の Update で登録を除く。

**更新順と通知**　通常の Tick は Collect で失効済み登録を除き、位置は本体より後に生成した名札 Actor の OnUpdate で同期する。初回とポーズ中、単独利用で位置を即時反映するときには Update を使う。HP は Character::OnStatusChanged、可視性は OnVisibilityChanged と OnSpawned に購読を限定し、名札より後に弾が命中しても同じフレームに反映する。出現完了で表示し、死亡開始時は直前の状態を維持する。死亡中の SetVisible(true) では名札を再表示しない。借用プレイヤー切り替え時には ConfigureActorHud の戻り値を使って前の自動登録だけを解除する。

### 演出中の名札

HUD Designer の「名前表示 → 有効」は HUD ごとに保存する。演出中は Scene が名札だけを停止し、通常操作に戻るときに解除する。

```cpp
// 演出開始
GetActorHud().SetNameBoardsVisible(false);

// 演出終了
GetActorHud().SetNameBoardsVisible(true);
```

この指定は Scene ごとの真偽値で、呼び出し回数は数えない。停止中に登録した個体や HUD の再読込にも適用する。再開時も HUD の無効設定、個別の非表示、全体停止は残る。シーン終了時に Clear で一時指定を解除する。ボス・プレイヤー・同行者の固定ゲージはこの切り替えに影響されない。

`ShowNameBoardsWhen(condition)` で名札全体の表示条件を追加できる。登録時と通常更新、ポーズ中に条件を評価する。`SetNameBoardsVisible` や個別設定で隠した名札は条件が真になっても隠れたままになる。`ShowNameBoardsWhen({})` または `Clear()` で条件を解除する。鬼退治では `Cutscene` の間だけ全員の名札を隠す。

### 固定ゲージ

HUD 定義に Gauge 型の BossHP を用意する。例の mBoss は Scene が保持する TargetHandle で、個体の生ポインタを保存しない。

```cpp
void DefineUI() override
{
    GetActorHud().BindHealth("BossHP", [this]
    {
        const auto* boss = dynamic_cast<const toy::kit::Character*>(mBoss.Resolve());
        return boss ? boss->GetStatus() : std::nullopt;
    }, [this]
    {
        const auto* boss = mBoss.Resolve();
        return boss && !boss->IsDefeated();
    }, [](const toy::kit::CharacterStatus& hp)
    {
        return toy::kit::ActorHud::HealthText("守護者", hp);
    });
}
```

- 読み取り関数は表示条件に関係なく呼ばれるため毎回対象を確認する。読み取り結果が空ならゲージは非表示になり、値を取得できたときに他の表示条件を満たせば再表示される。最後の書式関数を省略すると「12/20」になる。作品固有の文言は [羅刹丸の例](../../Game/OniTaiji/src/Field/OnigashimaScene.cpp) を参照。
- Track と BindHealth の戻り値は表示単位の ID。同一スロットへの再登録で古い ID は失効する。Remove(id) は名札を破棄、または HudBindings::UnbindGauge で値と条件を解除しスロットを隠す。BindGauge の戻り値は HudBindings 内の登録番号。UnbindGauge(slot, registration) は最新の登録と一致するときだけ解除する。後から直接 BindGauge した値は古い ActorHud の Remove や Clear で消えない。再登録で解除時の非表示も解ける。
- SetVisible(id, false) で個別に停止し、SetAllVisible(false) で全体を停止する。true で再開しても個別の指定は保たれる。IsVisible は登録とこの二つの指定に加え、名札では HUD の有効設定と Scene の一括指定を確認する。距離、親パネル、Scene 条件を含む最終描画判定は各部品が行う。ShowGaugeWhen はスロット全体の条件で、BindHealth の条件と論理積で適用する。カットシーンの制限だけを解除するときは ShowGaugeWhen(slot, {}) を使う。
- PlayerHP は既存のデータソースから ApplyHealth を使う。個別 ID は発行せず、個別条件は Hud().ShowGaugeWhen で指定する。全体停止は次の値更新時に反映する。MP とクールダウンは対象外。固定ゲージは名札のスタイル指定に影響されない。

### 回帰検証（P6）

- macOS、Ninja Debug。CTest は 51 件成功、失敗なし。CoolClock、Fermat、FirstLight、Ouroboros、SpiralGalaxy、StarRelayRaw の APIIndex 6 件はスキップ。
- GameplaySmoke を GL と VK で実行。名札の複数登録と個別解除、座標・可視性、被弾と Lua による値変更、対象破棄後の回収、固定ゲージの再配置・中断・解除を確認した。HudTests では登録の置換と HUD 先行破棄によるコールバックの解放も確認した。
- OniTaijiEventSmoke の GL 通常経路で序章、フィールド、中ボス、雪原、同行者、回復と再入場を確認した。ボス経路（--boss）は GL と VK で再挑戦、勝利後のゲージ非表示、タイトル復帰と次の序章を確認した。
- 変更前後のピクセル比較、全カットシーンと全形態の目視確認、Release ビルドは未実施。

### レビュー後の回帰検証（P7〜P10）

P7 で状態通知とプレイヤー切り替え、P8 で固定ゲージの所有権と表示条件、P9 で NameBoardDesc と Prefab への追従を確認した。P10 の最終ビルドは macOS の Ninja Debug。CTest は P6 と同じ 51 件成功、APIIndex 6 件スキップ、失敗なし。

| テスト | 確認内容 | 結果 |
| --- | --- | --- |
| GameplaySmoke | 名札より後に更新される Actor からの被弾、出現フェード、死亡中の表示指定、借用プレイヤー A→B→A、HUD と対象それぞれの先行破棄、Prefab の HP、スロット再利用と条件の合成 | GL・VK 成功 |
| OniTaijiEventSmoke | 通常進行、中ボス、同行者、回復、雪原への再入場 | GL・VK 成功 |
| OniTaijiEventSmoke --boss | ボス再挑戦、勝利後のゲージ非表示、エンディング、タイトル復帰と再開 | GL・VK 成功 |

被弾の順序テストは後発 Actor が ReceiveHit を呼ぶ構成で、弾道や衝突判定から独立している。P6 と同じくピクセル比較、全演出の目視確認、Release ビルドは未実施。

## P11 以降の計画 — 名札の見た目を HUD Designer に集約する

P1 の調査と各段階の検証記録は当時の仕様を示す。ゲーム中の名札は現在と同じ文字列表示を維持する。グラフィカルな頭上バーの追加や固定ゲージの再設計は含めない。

### 編集責務とデータの所有者

| 担当 | 移行後の責務 |
| --- | --- |
| Character Designer | 名札について編集・保存するのは既存の名前と頭上アンカーの高さだけ。高さは現在のワールド Y オフセットを維持する。HP 能力値、モデル、ロックオン等の編集は維持する。スタイル ID は保存しない。 |
| HUD Designer | 名前付きスタイルの作成・編集、名前のみ／HP 併記、フォント、サイズ、色、黒縁、最大距離とフェード幅、適用先の設定とプレビュー。共有先を確認できるようにする。 |
| Scene | 自動登録の対象と使用するスタイルを決める。演者の名札抑止、戦闘やカットシーンの一時的な条件変更、復帰を管理する。名前を空にして非表示を表現する箇所は登録方針に移す。 |
| ToyKit | 型付きの定義・検証・保存・解決を提供する。ActorHud は名前、アンカー、解決済みスタイルと現在の状態から表示を組み立てる。既存の登録 ID、状態通知、寿命管理を再利用する。 |

Character Designer では確認用に HUD の既存スタイルを選択できるようにする。選択はプレビュー内に限り、変更フラグやキャラクター保存内容に影響させない。編集時の満タン表示と再生時の実 HP 表示は同じ書式を使う。Layout Designer の名札距離の編集欄も HUD Designer に移し、永続設定の編集元を一つにする。

### 移行上の制約と判断

- OniTaiji のキャラクター定義 31 件はフォント rounded-mplus-1c-bold.ttf、サイズ 26、白、黒縁あり、シーン距離使用が共通。HP 併記あり 19 件、なし 12 件。敵の中にも名前だけの個体がいるため、ロールだけで一括変換しない。既定の割り当てと定義 ID ごとの差分を HUD 側で表現し、同じ見た目は共有する。HP のない個体には数値を足さない。
- Village、River、Coast は同じ Village HUD を使用する。Village の Layout は最大距離 30、フェード幅 5、River と Coast は距離指定がない。共有する見た目とシーン固有の距離を区別する。HUD の割り当て側に必要なシーン差分を保持する案を優先し、HUD 全体の複製を避ける。最大距離 0 の無制限、個別距離、演出中の最大距離 1 と復帰を比較する。
- IScene は SpawnCharacters と配置の後に DefineUI、ApplyHud を呼ぶ。初回は登録要求を保持し、HUD 確定後、初回描画までにスタイルを適用する。再読込では生存中の登録を再評価し、一時的な非表示を保持する。失敗時は直前の正常な表示を保つ。HUD 未割り当て、コード定義、意図的な表示なし、参照切れを区別する。
- ToyKit の HudLayoutDesc、HudDocument、HudAssignment と既存の Character・Layout 用 API を優先する。Designer で JSON を直接扱わない。スタイル改名・削除時は参照を検査し、未解決のまま保存しない。保存競合、書き込み失敗時の復元、外部変更検出も ToyKit で扱う。

### フェーズと完了条件

| 段階 | 作業と検証 |
| --- | --- |
| P11 計画 | 所有者、影響範囲、移行順、検証基準を記録する。変更は設計書だけとする。 |
| P12 現状の記録 | 対象の全作品、テンプレート、テスト用データ、既定値、コード生成・手動生成経路を棚卸しする。シーン、定義 ID、役割、演出別の実効値と非表示条件を一覧化し、代表画面を移行前に記録する。共有 HUD と個別距離の解決順を確定する。 |
| P13 ToyKit の型と API | 名札の内容とスタイルを分け、HUD でのスタイル定義、割り当て、距離差分を型付きで表す。読み書き、検証、参照整合性、保存・再読込、外部変更と保存失敗のテストを追加する。新しい型の検証に旧データの自動変換を組み込まない。 |
| P14 HUD Designer | スタイルと適用先、距離差分の編集・プレビューを実装する。共有先への影響、未保存変更、保存の取消、再読込、参照中の改名・削除、フォント不正を検証する。 |
| P15 実行経路とデータの一括移行 | Scene・ActorHud・両 Designer の利用経路を切り替え、Character と Layout の旧設定、編集欄、読書き、不要な API を同じコミットで撤去する。OniTaiji、StarRelayGear、C++ 定義の StarRelay、テンプレート、フィクスチャ、文書例を含む全対象を移行する。P12 の一覧と照合し、保存・再読込後も一致を確認する。 |
| P16 回帰検証と文書 | 旧キー・旧 API・生成物への残存参照を検索し、旧形式の混入が検証で検出されることを確認する。全 CTest、GL / VK の GameplaySmoke、OniTaiji 通常・ボス経路、Designer の編集・再生、画面比較を行う。公開 API、制作ガイド、利用例、索引を更新し、未検証項目を明記する。 |

各フェーズで関連ビルド・テストを行い、独立してコミットする。P15 のデータ変換は一度限りとし、旧キーとの二重保存、旧形式の読み替え、旧設定へのフォールバックや変換専用コードを製品に残さない。新しいスタイルの保存先を用意してから一括で切り替え、途中のコミットでも既存データを開ける状態を保つ。

画面比較では頭上位置、見かけの大きさ、色、縁取り、文字列と空白、距離境界、フェード、出現・死亡・退場、被弾フレーム、演者、カットシーン復帰を確認する。生存中のスタイル変更、同一対象の複数表示、再出現、シーン遷移、固定 HP ゲージへの影響も確認する。

P11 時点で Ninja Debug の ToyKitTests と GameTests はビルド済み。SceneTests、CharacterTests、HudTests、HudEditorTests、CharacterDesignerTests、OniTaijiTests の 6 件が成功した。これらは移行前の基準確認である。

### P12 移行前の比較基準

OniTaiji は同一 HUD 内で書体・色・縁取りと距離を統一し、HP 併記だけを定義 ID に応じて切り替える。名前のみの対象にはボスも含まれ、NPC の Noriko は HP 併記指定なのでロール推定を避ける。既存の名札は白、黒縁、26 pt、倍率 0.01、描画順 101。Master の名前の先頭空白も維持する。

| 定義 ID | 役割 | 高さ | HP 併記指定 |
| --- | --- | ---: | --- |
| Bunny | Enemy | 4 | あり |
| Cactoro | Enemy | 4 | あり |
| Calamity | Enemy | 7.8 | なし |
| CalamityAwakened | Enemy | 7.8 | なし |
| Dino | Enemy | 4.2 | あり |
| FrostOni | Enemy | 4.2 | あり |
| Grandfather | NPC | 3.5 | なし |
| Grandmother | NPC | 3.5 | なし |
| GroveSpirit | Enemy | 4 | あり |
| Hisui | Enemy | 5.7 | あり |
| HisuiCompanion | Companion | 2.85 | あり |
| Inumaru | Enemy | 5.5 | あり |
| InumaruCompanion | Companion | 2.75 | あり |
| MagakageBoss | Enemy | 3.5 | なし |
| MagakageClone | Enemy | 3.5 | あり |
| Master | NPC | 4 | なし |
| MasterBoss | Enemy | 4 | なし |
| Momotaro | Player | 3.5 | なし |
| Ninja | Companion | 4 | あり |
| Noriko | NPC | 3 | あり |
| Orc | Enemy | 4.2 | あり |
| PassOni | Enemy | 4.2 | あり |
| Rasetsumaru | Enemy | 10.3 | なし |
| Sarukichi | Enemy | 4.2 | あり |
| SarukichiCompanion | Companion | 2.1 | あり |
| ShadowBeast | Enemy | 3.6 | あり |
| ShadowOni | Enemy | 8.7 | あり |
| SnowApe | Enemy | 4.2 | あり |
| YoungGrandfather | NPC | 3.5 | なし |
| YoungGrandmother | NPC | 3.5 | なし |
| YoungMaster | NPC | 4 | なし |

- Field、Mountain、Onigashima、Snow、Village、Prologue、Ending は最大距離 30、末尾 5 でフェード。Ending は Prologue HUD を共有。Village HUD を共有する River と Coast は無制限。Title は距離未指定。HUD の既定距離とシーン別の距離差分を同一 HUD に保存し、演出中の表示可否は Scene が管理する。これにより割り当てファイルとの二重保存を避ける。
- StarRelay の C++ 定義と StarRelayGear は赤、40 pt、名前のみ、距離 30 / 5。Starter と ActionRPG の Run、FieldSmoke、Designer フィクスチャ、標準テンプレートと Defaults の例も移行対象。演者は表示しない。
- Debug ビルド、関連 5 テストと GameplaySmoke GL 成功。背景に依存しない代表画像として Orc の設定で「InitialStatus  HP 30/100」の描画用 RGBA を読み出した。322×41、FNV-1a 64 の値は 16202585653989990283。同一環境で移行後に比較する。

### P13〜P16 実装結果と検証

- HUD Designer が編集する `HudLayoutDesc::nameBoards` に書式と距離を集約した。独立した HUD ファイルごとに設定を持つ。共用 HUD の差分は同じファイルの `scenes` に置き、割り当て側と別々に保存する必要をなくした。Village は 30 / 5、River と Coast は 0 / 0。演出の一時指定は保存しない。
- Character Designer はスタイルを持つ HUD のうち最初のものを初期選択し、定義 ID から自動で書式を引く。別の HUD や書式を選んでも変更はプレビューに限る。Starter の Companion は定義 ID で青を指定する。新しい ID で作成した仲間に青を使う場合も HUD Designer で割り当てる。
- Character の旧書式・距離キーと Layout の名札設定を削除し、旧形式の入力を拒否する。ToyLib の描画部品には解決した距離を直接渡す。HUD 再読込時には Scene がフォントを先に検査する。プレビュー終了時にディスクと保存済みの基準データをどちらも適用できない場合は警告を出し、最後に適用できた表示を残す。
- P12 の 31 定義と 9 シーンの組み合わせで名前、高さ、フォント、サイズ、色、縁取り、HP 併記、距離を照合した。GL の同一名札は 322×41、RGBA の FNV-1a 64 は 16202585653989990283 で一致した。
- Ninja Debug の CTest は 51 件成功、APIIndex 6 件スキップ。HUD・Layout の再シリアライズ、HUD の保存と再読込、競合、未解決スタイル、フォント欠落時の保存失敗と取消を確認した。
- GL・Vulkan で GameplaySmoke、OniTaijiEventSmoke の通常経路とボス経路、DesignerPreviewSmoke、StarRelay・StarRelayGear・StarRelayRaw、Starter・ActionRPG のスモークテストが成功。GameplaySmoke は個別非表示中の再読込、シーン別距離への復帰、非表示から HP 付き表示への復帰も確認する。
- 全シーンの画面比較、Vulkan のピクセル照合、Designer の全操作の手動確認、Release ビルドは未実施。

## P17〜P20 名札の一括制御と回帰検証

- P17 で HUD Designer に「有効」を追加した。既存 HUD は既定で有効。無効にして保存してもスタイルと距離は維持される。共有 HUD の変更は共有先すべてに反映される。
- P18 で OniTaiji の村・川・海岸・鬼ヶ島の演出開始 10 箇所を名札専用の一括制御へ移行した。従来は最大距離 1 で隠していたため、至近距離で名札が見える余地があった。演出中は距離にかかわらず非表示とし、鬼ヶ島では上陸完了時に再開する。シーンをまたぐ一時指定は引き継がない。
- P19 で固定 HP の読み取り結果を可視性判定にも使い、対象不在時に前の数値を表示しないようにした。再読込時はメニューを入れ替える前に名札のフォントを検査する。Designer から直接プレビューする場合も検査する。
- P20 の GameplaySmoke は非表示中の HUD 再読込、個別指定と全体指定の組み合わせ、固定ゲージへの影響、HP 取得失敗と復帰、読み込めないフォントの拒否を確認する。OniTaijiEventSmoke は桃太郎の名札が 1 件あることと、距離フェード前の表示状態を出航前・航行中・上陸中・上陸後・別れの演出で確認する。
- Ninja Debug の CTest は 51 件成功、APIIndex 6 件スキップ。GL・Vulkan とも GameplaySmoke、DesignerPreviewSmoke、OniTaijiEventSmoke の通常・ボス・夜明け・慈悲の選択経路が成功。GL の代表名札は P12 と同じ 322×41、チェックサム 16202585653989990283。全演出の目視、Vulkan のピクセル比較、Release ビルドは未実施。

## ロックオン表示

Scene は操作キャラクターを観測者に指定し、HUD の `lockOnMarkers` が設定された場合に足元画像を表示する。名札だけの停止とは独立している。

[ロックオンの足元マーカーを ActorHud に統合する](LockOnMarkers.md)
