# シーン内のフェーズ遷移

シーンの `Layout.json` と同じディレクトリに `Phases.json` を置くと、入場時に
`initial` で指定したフェーズが始まります。ファイルのないシーンにはフェーズがありません。

[鬼退治の草原](../../Game/OniTaiji/KitGear/Scenes/Field/Phases.json) では、桃色に光る敵が落とした桃を1個拾うと中ボスが登場します。中ボスを倒すと師匠に話しかけられます。会話本文と選択肢は [MasterTalk](../../Game/OniTaiji/KitGear/Scenarios/MasterTalk.json) で編集します。

## フェーズの種類

Phase Designer の「フェーズの種類」で、各フェーズの主な役割を選びます。新規作成時は `Gameplay` です。`Phases.json` では各フェーズに `type` が必須で、省略した場合や次の3種類以外を指定した場合は読み込みに失敗します。

| type | 用途 | 鬼退治での例 |
| --- | --- | --- |
| `Gameplay` | 通常の探索や戦闘 | 草原の探索、村の防衛戦 |
| `Story` | 移動や選択などの操作で物語を進める場面 | 清流で桃の印に触れる |
| `Cutscene` | 演出や自動進行する場面 | 清流で桃が流れてくる演出 |

C++ では `PhaseDefinition::type` に `PhaseType` を指定し、実行中は `Phases().CurrentType()` で取得します。フェーズ開始前やフェーズのないシーンでは `PhaseType::Gameplay` を返します。種類に応じた入力や HUD の制御は作品側で決めます。鬼退治では `Gameplay` の間だけ桃太郎のステータスと同行中の三獣の HP を表示します。名札は `Cutscene` の間だけ隠します。

## 実行時に遷移条件を確認する

開発者モードで Phase Designer の「このフェーズから再生」を押すと、ゲームと一緒に **Phase Designer Live** が開きます。通常起動した KitGear 対応ゲームでも **Shift + F10** で開閉できます。ゲームは停止しません。別窓が使えない場合はゲーム画面内に表示します。

- 左の「イベント履歴」はフェーズ判定に届いた直近 200 件を新しい順に表示します。イベント名、シーン名、フェーズ名、台本 ID、ノード ID で検索できます。「遷移候補・値の変化のみ」で関係の薄い通知を隠せます。
- 中央は選んだイベントの受信内容、記録開始からの経過秒、進行キーの変化、目標、遷移先を示します。行を選ぶと判定時の状態を固定し、「最新を追跡」で追従に戻ります。
- 右は現在のシーン・フェーズの状態です。過去のイベントを固定しても更新を続けます。未設定のキー、未達の目標、イベントの必要回数、各条件の期待値と実際の値を比較できます。OR は一つでも OK なら成立します。

例えば鬼退治の第二幕では `OniTaiji.RegionPurified` で検索します。2 地域目では `PurifiedRegions` が 1 から 2 に変わり、「3 以上」は NG です。3 地域目で 3 になると、`PeachResonance` への遷移が記録されます。イベントが届いているのに進まない場合は、フィルターの受信値、回数、全目標の達成、先に成立した遷移も確認してください。

履歴の行を選ぶと、判定の詳細から次の場所を開けます。Studio の開発者モードでは Release ビルドでも利用できます。

- **発火元 C++** は再生を続けたまま、Studio の「設定 → Application → 開発機能 → ソースを開く IDE」で選択したエディタにファイルと行番号を渡します。ビルド時のソースが同じ場所に必要です。ボタンにカーソルを合わせるとパスと関数名を確認できます。
- **シナリオのノード** は `Scenario.Started` なら開始行、`Scenario.LineShown` なら表示行、`Scenario.Finished` と終了時に発行したイベントなら最後の行を選択し、グラフ中央に表示します。
- **選択肢の設定** は決定した選択肢を強調表示します。例えば `MasterTalk` で「雪原へ行く」を選んだら `OniTaiji.GoSnow`、「まだ行かない」を選んだら次の行 `later` の `Scenario.LineShown` から、どちらも `offer` の該当する選択肢へ戻れます。選択肢がない終了行では **終了時の設定** を使います。選択肢の順序・文言・遷移先が履歴と一致しない場合は移動しません。
- **遷移設定** は判定時のシーン・フェーズ・遷移候補に移動します。未成立の候補も選べます。候補の位置や内容が変わっている場合は移動せず、メッセージを表示します。
- **イベント定義** はプロジェクトまたは標準のイベント、**進行キー定義** は「進行キー」タブの対象行を開きます。

設定に移動するときは、確認後に再生を終了します。「前回の実行履歴」からも同じ操作ができます。

Designer からの再生では、モニターを閉じても記録は続きます。ゲーム終了後、同じ作品の「前回の実行履歴」で再確認できます。履歴はメモリ内だけに保持されます。通常起動では Shift + F10 でモニターを開いている間だけ記録します。対象は Game、Scene、Phase スコープのフェーズ判定に渡ったイベントです。個体向け通知や、配送前に破棄されたイベントは含みません。

`ScenarioPlayer` は発行時の台本 ID と行 ID を `Event::scenario`（`ScenarioTrace`）に保持します。決定した分岐は `selection`（`ScenarioSelection`）から取得できます。通常の C++ 発行では空です。台本がファイルに存在しない場合も発火元 C++ は確認できます。

`PhaseRecord::location` は `EmitSignal` の呼び出し位置です。独自のラッパーでも引数に `std::source_location location = std::source_location::current()` を追加し、`EmitSignal` の末尾に渡すと元の位置を保持できます。データから発行した場合は、データを処理した C++ の呼び出し位置になります。`BehaviorContext::emitSignal` コールバックには発行内容と位置が渡ります。

C++ からは `KitScenario/Phase/PhaseHistory.h` を読み込み、`GameFlow::WatchPhases()` の戻り値を保持して `Records()` を参照します。履歴はシーンをまたいで保持され、最後の購読者が解放されると記録を終了します。`PhaseController::Inspect()` は現在の状態を値で返します。単体テストでは `HandleEvent` の第 3 引数に `PhaseDecision*` を渡すと遷移直前の判定を取得できます。

## 敵が落とす回収物

StageDesigner で敵の地点を選び、各群の採用数を入力します。0 は自動で、通常の難易度補正を使います。正の値は全候補から重複なしで選ぶ固定数です。各地点の Max alive を 1 にします。「ドロップ設定と抽選プレビュー」で定義 ID、回収物、対象群、所持者数を設定します。シードはプレビュー専用です。

Game Flow Designer で対象群を同じフェーズだけで Once にし、そのフェーズで回収物の操作を有効にします。取得条件で `Item.Collected` を選び、「ドロップ条件」から定義を選ぶと、`itemId`、`dropId` と必要数が入ります。固定配置の取得イベントにはこの値が付きません。所持者数を超える取得目標は保存できません。

- `SpawnerDesc::sampleCount` と `SceneLayoutDesc::dropPools` を `PlanSpawns` に渡すと、同じ入力とシードで同じ出現地点と所持者が得られます。各群は一つの定義にだけ参加できます。
- `IScene::CarriesDrop(instanceId)` で生成時に所持者を識別できます。`Drops(id)` の `remaining` は出現予定数から撃破数を引いた値、`available` は地面にある未回収数です。`DropPlacements()` の配置 ID から `PlacedPrefab` で実体を参照できます。
- 生成や床の探索に繰り返し失敗したときは `DropFailed()` が真になります。ゲーム側で再挑戦への導線を表示してください。取得失敗時は回収物と目標進捗を維持します。

## 進行条件で遷移を分ける

Phase Designer でフェーズを選び、Transitions の「進行条件」から条件を追加します。「判定対象」のプルダウンから進行キーまたは現在のフェーズの Objective を選びます。進行キーを選ぶと、ゲームが公開する項目を比較できます。表示名とキーが併記されます。比較は「等しい」「等しくない」「以上」「以下」「オン」「オフ」から選べます。オンは 0 以外、オフは 0 です。未設定のキーはオフを含め、どの比較にも一致しません。

複数の条件は標準ですべての一致を要求します。「いずれかを満たす」を選ぶと一つの一致で成立します。イベントを受け取った時点で条件を満たす場合だけ、その遷移のイベント回数を加算します。条件変更だけでは遷移しません。同じイベントの分岐は上から順に評価し、条件なしの遷移を最後に置くと既定の行き先を指定できます。遷移が成立しなければ現在のフェーズを続けます。全達成目標（`objective`）とカット後の遷移（`afterCut`）には進行条件を併用できません。

### Objective の達成状況を参照する

1. 同じフェーズの目標行に Objective ID を付けます。
2. 分岐用の通常遷移を追加し、その行の Objective ID は空にします。「進行条件」を追加し、「判定対象」の「Objective（現在のフェーズ）」から目標を選びます。
3. 「達成状況」を「達成」または「未達成」にして、イベントと遷移先を指定します。進行キーの登録は不要です。通常の進行キーと AND / OR で組み合わせることもできます。

例えば「会話 A は達成、会話 B は未達成」のときだけ別の会話へ進めます。イベントによる目標の集計後に `ObjectiveProgress::Complete()` を参照するため、当該イベントで達成した目標も判定できます。全達成時の通常の行き先よりも特別な分岐を優先する場合、分岐行を目標行より上に移動します。

目標の状態はフェーズごとに管理されます。別フェーズの目標や存在しない ID は指定できません。参照先の改名・削除後には再選択が必要です。ToyKit は `ProgressCondition::Source::Objective` を `{"objective":"One","complete":true}` の形で保存します。未達成は `false` です。同名の進行キーとは区別されます。

### ゲームから進行キーを公開する

Game Flow Designer 上部の「イベント定義」から「進行キー」タブを開きます。「進行キーを追加」を押し、ゲームで使う識別子と表示名を入力します。鬼退治では `PurifiedRegions` の表示名が「浄化済み地域数」です。「保存」を押すと Phase Designer の候補に反映されます。「破棄」を押すとイベント定義と進行キーの両方が最後に保存した状態に戻ります。

未使用の行では識別子と表示名を編集でき、「削除」で行を取り除けます。キーの重複、空白を含むキー、空の表示名は保存できません。使用中の行には参照先が表示され、表示名と自動更新の設定を変更できます。識別子を移行する場合は、新しいキーを追加して保存し、ゲーム側の値の更新と各フェーズの条件を切り替えた後、古いキーを削除してください。

ToyKit の `EventCatalog::ProgressKeys()` で編集し、`Preview()` で保存前の定義を検証します。`Save()` は保存済みフェーズとソースを再走査し、使用中のキーの削除や改名を拒否します。ソースで検出できるのは `SetPhaseProgress` に直接渡した文字列や同じファイル内で判別できる定数です。動的に組み立てた名前や未保存のフェーズは対象外です。

定義はゲームの [Events.json](../../Game/OniTaiji/KitGear/Events.json) の `progressKeys` に保存され、`EventRegistry::ProgressKeys()` が保存済みの候補を返します。外部編集で参照中のキーが消えた場合は、Phase Designer で選び直すか、条件を削除するまでフェーズを保存できません。

### イベントによる自動更新

1. 「イベント定義」の「進行キー」タブで対象のキーを探し、「イベントによる自動更新を追加」を押します。
2. 標準イベントまたは作品のイベントを選びます。特定の会話だけが対象なら `Scenario.Finished` を選び、`eventID` に対象の台本 ID を指定します。
3. 「加算」で増減量を指定するか、「代入」で設定したい値を指定します。たとえばフラグのオンは 1、オフは 0 の代入です。保存すると次回のゲーム起動時に反映されます。

同じフェーズで有効なイベントを受信すると、通常のスロット処理後、遷移条件を判定する直前に各キーを更新します。Game、Scene、Phase スコープが対象です。フェーズの進行が止まっている間や、発行元のフェーズをすでに離れている場合は更新しません。遷移先がなくても更新されます。キーごとに上から最初に一致した規則だけを使うため、絞り込みのある規則を先に置いてください。同一イベントと同一フィルターの重複は保存できません。未設定の値への加算は 0 から始まり、整数の範囲を超える場合は上限・下限で止まります。

`ProgressKeyDesc::updates` はイベント条件・操作・整数値を保持します。単体テストでは `PhaseController::Start` の第3引数に `EventRegistry::ProgressUpdates()` を渡し、`ProgressValue(key)` で結果を確認できます。

値はフェーズを越えて同一シーン内で保持されます。別のシーンやセーブから再開する場合は、ゲームが入場時に `IScene::SetPhaseProgress(key, value)` で初期値を渡します。更新規則はイベントの配送ごとに適用されます。一度限りの取得などは、ゲームで初回の成功時だけイベントを発行してください。自動更新と同じ加算をゲーム側で重ねないようにします。

ToyKit は `PhaseTransition::conditions` を `all`、`matchAny` が真なら `any` として保存します。進行キーを参照する要素は `key`、`op`（Equal / NotEqual / AtLeast / AtMost / Set / Unset）、整数の `value` を持ちます。条件がない場合はグループを省略します。

## 全達成と進捗

Flow Designer の遷移に一意な `objective` を付けると、同じフェーズの全目標が同じ `next` を共有します。配置ごとに `filter.placementId` を指定して別々の目標とすれば、同じ場所での再操作は加算されません。ID を省略した通常遷移は独立に判定します。複数成立時は定義順を優先します。

`PhaseController::Objectives()` は目標 ID ごとの `current`、`required`、`Complete()` を返します。通常の目標は入場ごとに初期化されます。`Character.Died` に `spawner` を指定する場合は Once、count は 1 とし、生成成功時に `RegisterSpawn` でグループ、個体 ID、全生成枠数を登録します。初回登録前は required が 0 で未達です。

配置物で取得をオフにすると、操作時に `Interaction.Activated` が発生して配置物が残ります。配置物の種類を `interactions` で有効にし、各目標のフィルターに `placementId` を指定します。達成済みの対象は操作候補から外れます。[山岳の設定例](../../Game/OniTaiji/KitGear/Scenes/Mountain/Phases.json) を参照してください。

生成グループの進捗には生成成功数 `spawned` と未撃破で消失した数 `lost` も含みます。死亡を伴わない退場時に `ReportDespawn` を呼ぶと、後から届いた死亡通知は加算されません。作品側で `IScene::AllowPhaseProgress()` が偽を返す間はイベントによるフェーズ更新を停止します。`ShowResult` の `ResultDesc::retryPhase` に再開先を指定すると、再挑戦時に同じシーンを指定フェーズから作り直します。空なら通常の開始位置です。

## C++ と JSON の対応

[PhaseDesc.h](../../ToyKit/include/KitScenario/Phase/PhaseDesc.h) に定義と状態名、[PhaseController.h](../../ToyKit/include/KitScenario/Phase/PhaseController.h) に実行時の API があります。通常は [IScene::SetPhases](cpp-scene-api.md) で定義を渡します。

| Phases.json | C++ |
|---|---|
| `initial` | `PhaseDesc::initial` |
| `phases` の各項目 | `PhaseDefinition` |
| `spawners` / `npcs` | 配置 ID ごとの `SpawnerState` / `NPCState` |
| `transitions` の `event`、`filter`、`count` と `next` | `PhaseTransition{.next = next, .when = {event, filter, count}}` |
| `bgm` | `PhaseDefinition::bgm`（省略可能な `SceneAudioDesc`） |
| `interactions` | 配置 ID ごとの操作可否 |
| `events` の SceneSlot / PhaseStart | `PhaseScenario` |

単独で使う場合、`PhaseController::Start()` は定義を検証します。例外時は直前の実行状態が残ります。配置 ID と会話イベントの照合には `PhaseDesc::ValidateReferences(spawnerIds, npcIds, hasScenario)` を使います。`IScene` はこの照合も自動で行います。

## フェーズ開始時の BGM

GameFlowDesigner の「環境」で BGM を「フェーズ固有」にすると、フェーズ開始時の動作を指定できます。
たとえばボス戦で次の設定を使うと、指定した曲が 1 秒かけて音量 80% までフェードインします。

```json
{
  "type": "Gameplay",
  "bgm": { "mode": "Play", "file": "Definitions/BGM/Boss.ogg", "volume": 0.8, "fadeInSec": 1 }
}
```

- `Play` は BGM フォルダの曲を再生します。音量は 0〜1、フェードインは 0 秒以上です。
- `Stop` は曲を停止します。
- `Continue` は直前の曲と音量を維持します。停止中なら無音のままです。

「シーンの基本設定」では `bgm` を省略します。固有設定から基本設定へ移ると、シーンの音声設定を再適用します。
シーン側が `Play` ならシーンの曲に戻り、`Continue` なら直前の状態を引き継ぎます。基本設定同士の遷移では再生に触れません。
`IScene` は初期フェーズと遷移先で `SceneAudio::ApplyPhase` を呼びます。`SceneAudio::Settings()` は常にシーンの基本設定を返します。

## フェーズ開始時の天候と時刻

GameFlowDesigner のフェーズ詳細で「環境」を開き、天候と時刻を個別に指定できます。
天候は SIMPLE、CLEAR、CLOUDY、RAIN、STORM、SNOW から選びます。天候と時刻はそれぞれ「シーンの基本設定」が既定です。
「フェーズ固有」を選んだ項目だけが `weather` と `time` として保存されます。
天候の強さは引き継ぎます。「天候の遷移秒数」(`weatherFadeSec`) は入場先に指定する 0 以上の有限な秒数です。省略または 0 で即時に変更します。固有の天候からシーンの基本設定に戻るときも指定できます。
直接開始したフェーズでは目標の天候を即時適用します。通常の進行中は同じ目標を再指定しても遷移が続き、別の目標に変わるとその時点の見た目から補間します。
たとえば次の設定では、フェーズへの移行時に 5 秒かけて雨に変わり、現在時刻から 3 秒かけて 18:30 に変わります。
Environment の空や照明は、シーンで設定した時刻ごとの演出に従います。

```json
{
  "type": "Gameplay",
  "weather": "RAIN",
  "weatherFadeSec": 5,
  "time": { "hour": 18, "minute": 30, "duration": 3 }
}
```

時は 0〜23、分は 0〜59 です。分と補間秒数は省略すると 0 になり、補間秒数が 0 なら即時に切り替わります。
日付を保ったまま短い方向に線形補間し、ちょうど 12 時間差なら時計を進めます。
時計の自動進行を止めていても補間は動き、ポーズ中は止まります。完了後はシーンの時計設定に従います。
補間中に次のフェーズへ入ると、その時点の時刻から新しい補間を始めます。
固有設定から基本設定に戻ると、天候は入場先で指定した秒数で戻ります。時刻は補間を終了してシーンの開始時刻に戻ります。
基本設定同士の遷移では時計を巻き戻さず、シナリオによる天候の変更も維持します。
たとえば基本設定が晴れのシーンで、ボス戦だけ天候を STORM にすると、次の基本設定のフェーズで晴れに戻り、時刻はそのまま進みます。

## 遷移条件

各フェーズの `transitions` に次の形式で条件を追加します。

- `{"event":"Item.Collected","filter":{"itemId":"Peach","dropId":"FieldPeaches"},"count":1,"next":"MidBoss"}` は指定した敵が落とした桃の取得1回で進みます。
- `{"event":"Character.Died","filter":{"role":"Enemy"},"count":10,"next":"MasterEvent"}` は敵の死亡だけを10回数えます。
- `{"event":"Scenario.Finished","filter":{"eventID":"Intro"},"next":"Battle"}` は Intro の会話が完了すると遷移します。

`filter` は指定したすべての項目が型と値の両方で一致する条件です。省略すると名前だけで判定します。`count` は正の整数で、既定値は 1 です。回数は遷移ごとに保持し、フェーズに入るたびにリセットします。

配送時には通常の Slot に通知してから、遷移条件を記載順に調べます。フェーズが遷移した場合は同じイベントで GameFlow を遷移させません。同じフレームで複数の敵が倒れても、次のフェーズには持ち越しません。

`next` は同じファイルの `phases` に定義した ID です。

## 出現状態

フェーズを使うシーンでは、Layout Designer で全スポナーの `id` と全 NPC の `targetId` に固有の名前を付けます。Layout Designer で NPC を追加・複製すると、型名に 1 から始まる空き番号を付けて `targetId` を自動設定します（例：`Noriko3`）。仲間や静的オブジェクトと同じ ID は使いません。新しい NPC は、登場させたいフェーズで `Present` に設定してください。フェーズを使わないシーンでは通常のレイアウト配置が有効です。

```json
{
  "type": "Gameplay",
  "spawners": { "Forest": "Paused", "Arena": "Once" },
  "npcs": { "Master": "Present" }
}
```

| 対象 | 状態 | 動作 |
|---|---|---|
| 敵 | Active | 空き枠と再出現タイマーに従って生成する |
| 敵 | Paused | 現在の敵を残し、生成とタイマーを止める |
| 敵 | Inactive（既定） | 残っている敵を退場させ、生成枠を初期化する |
| 敵 | Once | 各生成枠に一度だけ生成する。再度使うには Inactive を経由する |
| NPC | Present | 未配置なら登場し、登場中なら位置や状態を引き継ぐ |
| NPC | Absent（既定） | 登場中なら退場する |
| 敵・NPC | ExitStage | 生成を止め、対象の生存個体に退場を要求する |

ボスを一体だけ出すにはスポナーの出現地点を一つにして `maxAlive` を 1 にします。シーン退出時に出現状態と撃破数はリセットされます。

## 歩いて退場

1. Character Designer で対象の StateGraph にステートを追加し、Behavior に `ToyKit.ExitStage` を選びます。
2. `*` からこのステートへ、イベント `Character.ExitRequested`、操作 `Reset` の遷移を追加します。撃破時の遷移を先に置きます。
3. Game Flow Designer の出現マトリクスで、退場させるキャンプか NPC の移行先フェーズを「歩いて退場」にします。各個体に Target シグナルが届きます。遷移を接続していない個体は歩き出しません。

`AwayFromCenter` はプレイ範囲の中心（未設定なら原点）から外向きに `wander` モーションで歩きます。中心上では +Z を使います。既定は距離 5、速度 2、フェード 1 秒です。境界などで進めなくても 5 秒でフェードを始めます。4 項目はステートのパラメーターで変更できます。退場中は攻撃と当たり判定が止まり、完了時に `Character.Exited`（Scene、role 付き）が届きます。撃破数は増えません。

## シナリオトリガー

[鬼退治の序章](../../Game/OniTaiji/KitGear/Scenes/Prologue/Phases.json) は次の設定で台本を開始します。

```json
{"trigger": "PhaseStart", "scenario": "Prologue", "delay": 0.8}
```

`PhaseStart` は各フェーズに1件まで設定できます。`delay` は0以上の秒数で、省略時は0です。ポーズ中は時間を進めません。フェーズを離れると待機を取り消し、再入場すると再び一度だけ再生します。シーン側では `DefineUI` で `SetupStagedDialogue` を呼ぶと、Layout の配役とカメラを使って指定の台本を再生できます。[StoryScene.cpp](../../Game/OniTaiji/src/StoryScene.cpp) のように演出と同期する場合は `PrepareStagedDialogue` で再生関数を取得し、`SetPhaseScenarioPlayer` で開始通知の受け取り方を登録します。

### NPC の操作をフェーズで切り替える

[師匠のキャラクター定義](../../Game/OniTaiji/KitGear/Characters/Master.json) は案内文、距離、接地条件、基本の有効状態、発行する `Interaction.Activated` を持ちます。草原では MasterEvent の一部を次のように設定します。

```json
{
  "type": "Story",
  "npcs": {"Master": "Present"},
  "interactions": {"Master": true},
  "events": [{
    "trigger": "SceneSlot", "event": "Interaction.Activated", "placementId": "Master",
    "action": "StartScenario", "scenario": "MasterTalk", "playerRole": "Momotaro"
  }]
}
```

`SceneLayoutDesc::NextTargetId(type)` は NPC・仲間・静的オブジェクト間で重複しない配置 ID を返します。`PhaseDefinition::SetInteractionEnabled(target, spec, enabled, type)` は継承値に戻したときに上書きを削除します。`PhaseDefinition::InteractionEnabled` は登場中の配置について、上書きがあればその値、なければ基本設定を使います。購読を追加しただけでは無効な操作は有効になりません。`PhaseDesc::ValidateInteractions` で発行元と台本を照合します。操作成立から配送まで再入力を抑止します。

`placementId` は配置 ID と会話の NPC 役を兼ねます。雪原の Slot では `SnowMasterTalk` を指定します。移動イベントは台本で移動を選んだときだけ発行します。[草原の HUD](../../Game/OniTaiji/KitGear/HUDs/Field.json) に `DialogueBox` と `InteractionHint` を配置します。

### 取得物を型ごとに有効化する

[取得設定](designers/object.md) を持つ静的オブジェクトでは、`interactions` のキーに型名または配置 ID を使えます。例えば `{"Object/Peach":true,"Peach2":false}` は桃のうち Peach2 だけを無効にします。`PhaseDefinition::InteractionEnabled(targetId, spec, type)` の優先順位は配置 ID、型、定義の基本値です。NPC の登場状態は取得物には適用しません。フェーズが変わっても取得済みの配置 ID はシーン内で保持します。

## 本編でフェーズ遷移を確認する

- **鬼退治（JSON）**　草原では[桃を持つ敵](../../Game/OniTaiji/KitGear/Scenes/Field/Layout.json)が1体だけ桃色に光ります。倒して地面に立ち「桃を拾う」と表示されたら 決定ボタンを押します。桃を拾うと `MidBoss` に移り、通常の敵の出現が止まります。中ボスを倒すと `MasterEvent` です。師匠に話しかけて「雪原へ行く」を選ぶと雪原へ移ります。雪原では東西の2拠点を制圧し、現れた桃を拾うと翡翠が出現します。山岳では3基を点火し、現れた桃を拾うと峠の師匠と話せます。配置には草原のドロップと共通の `IScene::PlaceCollectible` を使います。取得済みの地域では制圧や点火だけで進みます。鬼ヶ島では桃を3個揃えて門前の三陣を撃破し、開門後に師匠との会話で羅刹丸に挑みます。三陣での敗北は上陸地点、羅刹丸戦での敗北は開門後から再開します。
- **StarRelay（C++）**　[RunScene](../../Game/StarRelay/Scenes/RunScene.cpp) は `Item.Collected` の `itemId` が `Star` のときだけ数えます。8個すべて集めると `Collect` から `Deliver` に移り、師匠が登場します。近づいて決定ボタンで星を渡し、クリア記録が秒単位で表示されることを確認します。

通常の Studio 構成では、ビルド先から次のテストを実行できます。画面を開ける環境が必要です。

```sh
cmake --build build --target OniTaijiEventSmoke StarRelaySmoke
(cd build && ./OniTaijiEventSmoke VK)
(cd build && ./OniTaijiEventSmoke VK --peach100)
(cd build && ./StarRelaySmoke VK --clear)
(cd build && ./StarRelaySmoke VK --timeout)
```

[鬼退治のテスト](../../tests/Smoke/OniTaijiEventSmoke.cpp) は序章のセピアと会話への切り替えを確認して草原へ進み、敵を10体倒しても探索が続くことと、別種の取得が進行に影響しないことを確認します。仮想入力 Confirmで桃を1個拾い、中ボスを撃破してから、25秒分の更新中に新しい個体が出ないこと、会話から雪原への遷移を検査します。追加の `--peach100` ではテスト用コピーで桃の配置数と必要数を100に増やし、全個体の取得を確認します。[StarRelay のテスト](../../tests/Smoke/StarRelaySmoke.cpp) は星と師匠の位置へ主人公を移し、仮想ゲームパッドで引き渡します。

### Once グループの継続

同じ Spawner が連続して Once の間は出現、撃破、消失を保持し、後のフェーズで目標になった場合もその条件で撃破を集計する。Paused 中も記録を保持し、Inactive・ExitStage・Active への変更や Start による再開始で破棄する。HandleEvent の samePhase が偽の場合は、継続している個体の死亡記録だけを更新し、新フェーズの遷移条件を進めない。全グループを保持したまま Once 目標だけで循環する設定は入場通知による無限遷移を招くため、検証で拒否する。IScene は進行中に PhaseController::UpdateObjectives を呼ぶ。MissingGroup(秒) は未配置、出現数不足、撃破条件を満たさない消失が指定時間続いたグループの ID を返す。猶予時間と失敗時の表示はゲームが決める。

### インタラクション対象の識別

ScenePlacements::objectTypes は静的オブジェクトの配置 ID と定義 ID をそれぞれ定義 ID に対応付ける。ValidateInteractions にはこの対応表を渡す。CanConfigureInteraction、InteractionEnabled、SetInteractionEnabled には NPC なら空文字、静的オブジェクトなら定義 ID を渡す。NPC のみ Present を必須とし、静的オブジェクトの個別指定は定義単位の設定に優先する。

## 画面演出と章タイトル

Flow Designer のフェーズ環境で「画面演出」を上書きすると、開始時に `screen` の `fadeOut`（暗転まで）、`blackout`（黒画面）、`fadeIn`（再表示）、`hold`（表示維持）の順に進みます。単位は秒で、省略した時間は0です。会話中も環境の時計に従って進行します。タイトルなしでフェードインが0秒の場合は黒画面を維持するため、次のフェーズでフェードインを指定してください。

この暗転を `Phase.ScreenFinished` で同じシーンの次のフェーズにつなぐときは、遷移先に正の `fadeIn` または章タイトルが必要です。`PhaseDesc::Validate()` は復帰設定がない場合に遷移元と遷移先を報告します。別シーンへの移動は対象外です。

`title` に文字列を指定すると黒背景に中央揃えで表示します。`fontSize` は1〜256、`color` は0〜1のRGBです。演出が完了すると `Phase.ScreenFinished` が `sceneId` と `phaseId` を伴って一度だけ発行されます。[鬼退治の終幕](../../Game/OniTaiji/KitGear/Scenes/Ending/Phases.json) は同じイベントをフェーズ遷移とタイトルへの復帰に使い分けます。

### フェーズの直接開始と再挑戦

F9 のシーン一覧は登録順、各シーンのフェーズ一覧は `PhaseDesc::ProgressionOrder()` の順で表示する。
初期フェーズから遷移をたどり、分岐の合流先は各経路の後に置く。初期フェーズから到達できない入口は
ID 順にたどり、独立した循環も最後に含める。各フェーズは一度だけ表示し、実行時の遷移判定順は変えない。

F9 のシーン選択は `GameFlow::RequestPhaseStart(id, phase)` を使う。
切り替えが確定したシーンでは `DefineWorld()` の直前に一度だけ
`IScene::PreparePhaseStart(phase)` が呼ばれる。作品側で所持品や加入状態を準備し、
配置された演者や照明は `OnCharactersPlaced()` で現在のフェーズに合わせる。
通常遷移、`SetInitialPhase`、再挑戦用の第3引数
`GameFlow::PhaseStartMode::Retry` ではこの準備を行わず、進行を引き継ぐ。
