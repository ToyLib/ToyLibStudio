# ToyKit Character Designer でキャラクターを作る

[Player を作る二つの方法](../create-character.md) で、Action の登録から Behavior、ステートマシン、実機確認までを順に試せます。

[Designer 一覧](README.md)

ランチャーの **ToyKit Gear → Asset Designer → キャラクター** を開く。`Game/<ゲーム名>/KitGear/` または `Sandbox/<ゲーム名>/KitGear/` があるゲームが対象になる。左上の一覧でゲームを選ぶ。候補がなければフォルダを作って **Refresh** を押す。空のフォルダでも始められる。選択時に不足している [KitGear の標準フォルダ](../../../doc/toykit/character-workflow.md) を作成する。

開いた後は、左上の一覧 でゲームを切り替える。ゲーム直下の `Assets/` と `KitGear/` を別々にマウントする。モデルや画像には `Definitions/Models/oni.glb` のようなパスを、フォントには `Assets/` からの相対パスを使う。`Game/` は作業ディレクトリから探すので、開発中はリポジトリのルートから起動する。

## NPC に話しかける操作を設定する

Role を NPC にすると **インタラクション** タブが表示されます。**操作を設定** をオンにし、操作案内、操作半径、接地条件を指定します。種類は「会話」、発行シグナルは `Interaction.Activated` です。操作の設定自体を外すと、その NPC の操作定義を削除します。

鬼退治の Master は操作を設定したまま **初期状態で有効** をオフにし、[フェーズ側](../phases.md) で有効化して草原と雪原の台本を切り替えます。案内文にボタン名は不要です。保存後はゲームフローでフェーズを再読み込みしてください。

## State Machine Preset からグラフを作る

- **新規キャラクター**では Role を選び、**Attributes → State Machine → New from preset** の **State Machine Preset** で構成を選ぶ。星印が初期状態。キャラクターを保存すると専用グラフが作られる。
- **Designer 管理の既存キャラクター**では **Behavior Designer → More → New from preset…** を開く。未保存の編集がある場合は先に保存するか、Reload で破棄する。状態一覧と遷移数を確認して **Create draft** を押す。下書きのまま編集や Play ができる。
- **Save & assign** で新しいグラフを別の JSON として保存し、キャラクターの割り当ても保存する。元のグラフは残る。保存前に **Reload** を選ぶと元の割り当てに戻る。

| Role | 選べる構成 |
|---|---|
| 共通 | Empty は何もしない Main だけ。Idle は待機、会話、死亡 |
| NPC | Patrol は経路を巡回し、会話終了後に巡回を再開 |
| Player | Player は探索と戦闘をロックの有無で切り替え、会話終了後に元の状態へ復帰 |
| Enemy | Enemy は待機から追跡、Patrol は巡回から警戒に移る。どちらも近接戦闘後に帰還 |
| Companion | Companion は追従しながら索敵し、リーダーから離れすぎると戦闘を離脱して合流 |

巡回にはシーンの経路が必要。仲間の合流・離脱距離は Follow のパラメーターで調整する。各状態の Behavior だけを変更する場合は Inspector で差し替える。

## C++ 管理のステートマシンを調整する

**Attributes → Integer parameters** で Key に名前を入力し、Add parameter で追加します。値は符号付き整数で、Remove で項目を削除できます。戦闘の有無に関係なく使えます。Lua の `ctx:getInt(key)` と `ctx:setInt(key, value)` は個体の値を読み書きします。ステートごとの設定は `ctx:param(key)` で読みます。

OniTaiji では **Integer parameters** の `maxHp` から生成時に `hp` を満タンにします。外見プレビューも満タンで表示します。`despawnOnDeath` は撃破後に残す場合は 0、退場させる場合は 1 です。

**Attributes → Hit parameters** では近接攻撃で相手に渡す整数を同じ手順で編集します。空なら JSON では省略されます。OniTaiji の攻撃力はここに `damage` という名前で登録します。

**Attributes → State Machine** で定義元を確認する。C++ の AssignTo で指定されたキャラクターは割り当てが固定される。指定がなければ C++ 定義または Designer 定義を選択できる。操作できない項目にカーソルを合わせると、理由と変更方法が表示される。

1. **Open Behavior Designer** を押す。タイトルの **[C++]** は原本をゲーム側で管理する印。Graph のノードは選択できる。状態の追加・削除・改名、初期状態、遷移、Agent は C++ の RegisterStates または Configure で変更する。
2. Inspector で状態を選び、Behavior とパラメーターを調整する。**Play** で下書きを確認し、**Save overrides** で `KitGear/BehaviorOverrides/<キャラクターID>.json` に差分を保存する。Lua のコードを編集した場合はスクリプトも保存される。
3. 未保存の変更は **Reload** で破棄できる。保存済みの変更をすべて戻すには **More → Reset overrides** を選び、原本を確認してから **Save overrides** を押す。差分がなくなると差分ファイルを取り除く。

同じ C++ 原本を使う別のキャラクターには反映されない。**Save As** で別 ID にした場合も差分は元の ID に残る。未リンクの Designer は生成済み API 一覧から原本と割り当てを取得する。ゲーム固有の処理を再生するにはリンク済みの Studio が必要。

## 自分の攻撃が2回当たったら状態を変える

1. Character Designer の **Attributes → Scene slots → Add scene slot** で `Attack.Hit` を選ぶ。**Signal source** は **This instance**、回数は 2 にする。定義 ID を選ぶと、その定義から生成した全個体の命中を合算する。取得通知を購読する場合は `Item.Collected` を選び、全ての桃なら **定義 ID / Object/Peach**、1個だけなら **配置 ID / Peach1** を選ぶ。
2. Behavior Designer の遷移元で **Behavior event** に同じ `Attack.Hit` を選び、遷移先を指定する。購読条件はキャラクターごとに設定する。グラフを共有する別のキャラクターにも反応させる場合は、その側にも購読を追加する。
3. Runtime Preview で標的の HP が実際に2回減った後、次の Agent 判定で遷移することを確認する。保存後は **Signal / Slot** でイベント名を検索すると、購読元の定義と発行元条件を確認できる。

## Behavior からイベントで遷移する

例えば巡回中の Lua が経路を一周したときに、待機へ移る設定を作る。Designer 管理のグラフに Patrol と Idle を用意し、Patrol に編集可能な Lua を割り当てる。

1. **Inspector → Patrol → Transitions → Add transition** で追加した行を開く。[イベント定義](../../reference/toykit/04-kit-event.md) で `Patrol.RouteCompleted` を Self として保存する。**Behavior event** をオンにし、Patrol からそのイベントを選ぶ。
2. **Operation** を Change、**To** を Idle にする。Graph から作る場合は Patrol を選んで **Connect from selected** を押し、Idle を選んで同じイベント名で **Connect** を押す。どちらか一方でよい。
3. **Copy Lua emitSignal** で `ctx:emitSignal("Patrol.RouteCompleted")` をコピーし、Lua の一周が完了した分岐に貼る。動作確認だけなら onTick 内に一時的に `if ctx:elapsed() >= 3 then ctx:emitSignal("Patrol.RouteCompleted") end` と書く。C++ の場合は `ctx.EmitSignal("Patrol.RouteCompleted");` を使う。Action の登録は不要。
4. **Play** で動かし、次の Agent 判定で Idle に移り、Reason に `Patrol.RouteCompleted` が出ることを確認する。**Stop** して **Save**。遷移しないときは発行元の状態、イベント名、上位の条件を確認する。

イベントはその個体と状態だけに届く。発行した瞬間には状態が変わらず、コールバックは続行する。同名の通知も個別に保持し、遷移条件はその名前の有無を一度判定する。Reset を優先し、同順位なら条件とイベントを区別せず上の行から判定する。採用されなかった通知も判定後に消える。Exit と Suspend で通知は破棄される。[Cactoro のグラフ](../../../Game/OniTaiji/KitGear/StateGraphs/Cactoro.json) では帰還時のイベントで巡回に戻る。

### 別のキャラクターに知らせる場合

受信側は Self と同じ **Behavior event** を使う。宛先を選ぶ場所は発行側のコード。以下の例では、発行元と受信者を別々に作って試せる。

| 宛先 | Lua | C++（toy::kit 名前空間内） | 受信者 |
|---|---|---|---|
| Self（定義が Self の場合は省略可） | `ctx:emitSignal("Patrol.Arrived")` | `ctx.EmitSignal("Patrol.Arrived");` | 自分の Agent |
| Target | `ctx:emitSignal("Patrol.Provoked", "Target")` | `ctx.EmitSignal({.event="Patrol.Provoked", .scope=EventScope::Target});` | 発行時に選んでいた標的の Agent |
| Broadcast | `ctx:emitSignal("Patrol.Alarm", "Broadcast")` | `ctx.EmitSignal({.event="Patrol.Alarm", .scope=EventScope::Broadcast});` | 発行時から同じシーンにいる活動中の全 Agent。発行者も含む |
| Scene | `ctx:emitSignal("Patrol.Ready", "Scene")` | `ctx.EmitSignal({.event="Patrol.Ready", .scope=EventScope::Scene});` | シーンの名前別 Slot と条件に一致した個体の Scene slots |

1. 受信者の **Inspector → Transitions** で、待機から警戒へ移る条件として **Behavior event** を選び、Patrol から登録済みの `Patrol.Alarm` を選ぶ。発行者自身を警戒に移したくない場合は、発行元の状態にはその規則を置かない。
2. 発行側の Behavior で、敵を初めて見つけたときなどに Broadcast を一度発行する。毎回の Tick に書くと更新ごとに通知される。特定の相手だけに送りたい場合は Target を使い、受信側のイベント名も合わせる。
3. 保存後、同じシーンに配置して本編で確認する。全キャラクターの更新後に名前が届き、受信者の次の Agent 判定で現在の状態の規則を評価する。受信だけでは遷移は確定しない。同名の通知が複数あっても判定は一回。Scene の Slot には転送されない。

Target はロック中ならロック対象、それ以外は BehaviorContext の標的を使う。発行後に対象を変更しても宛先は変わらない。標的なし、別シーン、配送前に消滅した場合は届かない。再出現した同じ種類の個体にも届かない。

Target と Broadcast の対象はシーンに接続された CharacterRuntime。停止中、非アクティブ、死亡済みの個体は除く。チームによる絞り込みは行わない。Designer の単体プレビューでは専用の EventBus を使い、本編の個体には配送しない。

### Scene に知らせる場合

ボスを倒したらカットシーンを開始する例。`KitGear/Events.json` に `{"name":"Patrol.BossDefeated"}` を追加しておく。発行先を省略すると定義の送信範囲（この例では Scene）が使われる。`Self` を指定すると自分の Agent が判定する。`Scene` を指定すると所属シーンとそのイベントを購読した個体が受け取る。Scene 宛てには Inspector の Transitions を追加する必要はない。

1. ボスの Dead に専用 Behavior を割り当て、Enter で一度だけ通知する。標準の Inactive は通知しない。死亡後は通常の Tick が止まるため、死亡演出の終了を待つ場合はシーン側でその時間を管理する。
2. シーンの DefineWorld など、初期化ごとに一度呼ばれる場所で受信処理を登録する。
3. GameFlow の該当シーンに、イベントが Patrol.BossDefeated、遷移先が登録済みのカットシーンになるルートを用意する。実際の遷移は本編で確認する。Designer の単体プレビューからゲームには通知されない。

Lua の Dead 用スクリプト。C++ の場合は Lifecycle の Enter で `ctx.EmitSignal({.event="Patrol.BossDefeated", .scope=toy::kit::EventScope::Scene});` を呼ぶ。

```lua
local Dead = {}
function Dead:onEnter(ctx)
    ctx:emitSignal("Patrol.BossDefeated", "Scene")
end
return Dead
```

シーン側で同じイベントを購読する例。GameFlow は独立して遷移を判定する。

```cpp
ConnectSlot("Patrol.BossDefeated", [this](const toy::kit::Event& event) {
    if (event.source.definitionId == "Boss" && event.source.state == "Dead")
        ShowBossResult();
});
```

[EventBus](../../../ToyKit/include/KitEvent/EventBus.h) は発行時の名前、定義 ID、個体 ID、ステート名をコピーする。シーンが所有する Player、NPC、Companion、Enemy の CharacterRuntime が対象。初回 Enter から受け取り、ポーズしていない更新で全キャラクターの処理後に発行順で届ける。同名の通知も個別に配送する。

シーンの ConnectSlot はアンロード時に解除される。途中で解除する場合は GetEventBus().ConnectSlot の戻り値を保持し、Disconnect() を呼ぶ。

## Action の登録

Actions で ID ごとのプリセット、提供元、使用するステートを確認できます。新しい ID は作品名を付けて入力します。標準の動作や作品提供の動作はプリセットを選んで追加します。技ごとに値を変える場合は既存の設定を複製し、対応する編集欄で調整します。使用中の ID は先に Behavior から外します。照準を共有する ProjectileAttack はキャラクターに 1 件です。

v17 の `actionDefinitions` は `id`（Behavior が要求する名前）、`preset`（実行する処理）、`settings`（型別の設定）を保存します。設定のない動作には空オブジェクトを指定します。Rush と ProjectileAttack もこの配列に含みます。自動で登録される標準 ID の保存は不要です。

## v17 の Character Designer と Behavior Designer

**Behavior Designer** を押すと、選択中のキャラクター専用の別ウィンドウが開く。
**Show Behavior Designer** で前面に戻せる。3D 表示は元の画面を使い、
**Play** の再生操作と履歴は子ウィンドウに表示する。

- **Stop** で編集に戻る。ウィンドウの × はテストも停止する。
- ×（親パネル内での表示時は **Close**）で閉じても下書きは残る。再び開いて保存するか、
  **Reload** で破棄する。アプリ終了時には下書きは消える。
- 対象の変更、キャラクター保存、Action Lab は子を閉じてから行う。
  下書きが残っている間はキャラクター保存とグラフの変更もできない。
- 下部の * は未保存を表す。エラーの全文や実行できない理由は **Details** で確認する。
- 別ウィンドウを作成できない環境では親の操作パネルで編集する。

同じウィンドウで次の 3 モードを切り替える。選択中のステートと下書きは共通で、どのモードからも **Save**、**Reload**、**Play** を使える。

- **Inspector** で左の States からステートを選び、右で State parameters、Behavior、Transitions を編集する。
- **Graph** で全体のつながりを見ながらノードを選び、遷移を編集する。接続先を選ぶ途中でモードを変えると、接続操作を取り消す。
- **Code** または **Expand code** で選択中の Lua を広く表示する。**API Reference** で API とステートの値を右側に表示する。幅が狭いときは下に表示する。**Back** または本文編集中の **Esc** で、変更を残して Inspector に戻る。C++ とプリセットは直接編集できない。標準 Lua を編集するときは **Convert to Lua** で複製する。



[StarRelayGear](../../../Game/StarRelayGear/README.md) を選び、Master の [Receptionist](../../../Game/StarRelayGear/KitGear/StateGraphs/Receptionist.json) を開く。Character JSON は v17 のみ読み込める。

1. **Character Designer → Attributes** で `State Machine` を選ぶ。**Actions** には保存済みグラフから自動装備する動作と使用元の State が並ぶ。**Try** はその動作だけを実行する。複数のステートで使用する場合、一覧の先頭のステートの設定を使う。動作の不足はキャラクター、定義、状態、動作 ID とともに表示する。星やラウンドが必要な磁石の Try は無効。プレビューで Behavior から要求すると Rejected になり、実際の効果は Run で確認する。
2. **Behavior Designer** でキャラクターの State を編集する。Designer 管理の場合、**Save As** で新規キャラクターを作ると、専用グラフとゲーム側の Lua も複製する。Kit のプリセットと C++ 実装は参照を維持する。別名のグラフを作りたい場合は **More → Duplicate graph... → Duplicate & save** で自動採番し、割り当てとキャラクター設定も保存する。
3. **States** で編集する状態を選ぶ。右クリックで **Set initial**（初期状態は * 印）、**Rename**、**Delete** を選べる。初期状態と遷移で参照中の状態は削除できない。改名すると初期状態と遷移先も更新される。Greeting の `duration` は注視時間（秒）。**Transitions** では条件と遷移操作を編集する。Change は切替、Push は割り込み、Pop は復帰、Reset は復帰先の破棄を伴う切替。Reset が優先され、同じ優先度では上の行から判定する。
4. **Play** は親で選択中のキャラクターを下書きで動かす。**Save** は選択したグラフと使用中のスクリプトをまとめて保存する。画面を往復しても未保存の設定は残る。**Test Character** は保存済みの行動定義を使う。
5. **Greeting → Lua** で [Welcome.lua](../../../Game/StarRelayGear/KitGear/Scripts/Behaviors/Welcome.lua) を確認する。`duration` を 3 に変えて **Play** で試す。**API Reference** で選択した State が使用する Action を確認し、Copy で呼び出しをコピーできる。注視の開始は水平距離 3.5 以内、終了後に再び出迎えるには一度 4 より遠くに離れる。
6. **Runtime Preview** では上面図をクリックするか Target XZ を調整する。Target present で標的を外せる。Pause 中は Step で 1 フレーム進む。Manual Transition は次の更新に遷移を要求する。Reason、Resume、履歴と Recent actions を確認する。
7. 定義から起動したテストでは **Edit Lua / selected state** と **Reload Lua** も使える。構文や依存モジュールの読み込みに失敗したときは修正して再読込する。割り込み中は Pop で復帰してから再読込する。再読込は状態の時計を保ち、Lua の内部変数を作り直す。

### HP・リソース・技の編集

名札の「Show HP」は、編集時には最大 HP で表示幅を確認し、再生時には現在の HP を表示します。ゲーム中の標準表示とシーンごとの変更方法は [ActorHud](../ActorHUD.md) を参照してください。

鬼退治では **能力** タブで「HPを使う」を選ぶと、最大 HP と死亡時の消滅を設定できます。HP は個体の生成時に最大値から始まります。プレイヤーにはリソースとアクションも追加できます。[桃太郎の設定例](../../examples/onitaiji-player.md) で、回復技を追加する手順を紹介しています。

- **リソース** に ID、最大値、毎秒の回復量を入力します。同じリソースを使う技は残量と再使用までの待ち時間を共有します。個体が違えば別々に管理されます。
- [魔法メニュー](../magic.md)に載せる技には **魔法に分類** を設定し、名前・説明・アイコン・表示順を指定します。回復技は **メニューから使用可能** を選択できます。回復量は Asset Designer と共通の効果編集欄で指定します。
- **プレイヤーのアクション** で種類を選び、`Game.HighHeal` のように名前を区切った ID を指定します。近接攻撃には戦闘設定が、回復と飛翔体発射にはリソースが必要です。
- 近接攻撃はキャラクターの攻撃モーションと命中パラメーターを使います。技ごとに判定期間、射程、踏み込み、命中時の停止やライトを設定できます。回復と飛翔体発射では「飛翔体ID」を開き、現在の作品の `KitGear/Projectiles` 直下にある定義から選択します。選択した ID は `actionDefinitions` の `settings.projectile` に保存されます。開始音と命中音には `Definitions/SE/Battle/SwordSwing.wav` のようなパスを指定します。

定義はキャラクター JSON の `resources` と `actionDefinitions` に保存されます。Lua では `ctx:request` に技の ID を渡します。技の種類を実行する C++ は作品の CharacterModule で `PlayerSkills<Shot>::Install(Registry())` を使って登録します。鬼退治は標準の `PlayerSkills<>` を使います。飛翔体のダメージと命中音は [Projectile Designer](../../../ToyKitGear/Apps/ProjectileDesigner/README.md) で設定し、技ごとに変えたい場合だけ上書きします。

### State ごとの技の割り当て

**Behavior Designer → Preset → Action bindings** で使用する技を選ぶ。候補は役割に合う Action プリセットとキャラクターの Role で絞られる。例えば猿吉の `StrafeAndAttack` では `attack` に `OniTaiji.SpinSweep` を選べる。**Reset** で個別に、**Reset All** で State 内の全スロットを既定に戻す。別の Behavior に変更すると上書きは解除される。標準プリセットの複製にはスロット定義と割り当てが引き継がれる。

### Action の自動装備

キャラクター生成時に、初期状態以外も含むすべての State の Behavior から
直接呼び出す `requiredActions` と、`actionSlots` に対して `actionBindings` を適用した ID を集め、各 Action を一度だけ登録する。各 State が要求できるのは
その Behavior の宣言に含まれるものだけ。C++ は登録時の宣言、Lua は自動抽出した宣言を使う。
親の一覧は保存済みのグラフを参照し、**Play** は下書きを使う。
再生中に依存が変わったら **Stop → Play** で装備を作り直す。

StarRelayGear の Master は Receptionist では Idle と FaceTarget を使う。
ReceptionistPatrol に替えると Patrol から WalkToOffset が加わる。

Behavior の依存だけが変わった場合、キャラクターの再保存は不要。

### C++ だけで組み立てる

新規キャラクターで **Idle** のステートマシンプリセットを選んで保存すると、専用グラフの初期状態は **ToyKit.Idle [C++]** を使う。**Preset** で **[C++]** 表示の Idle、Patrol、Inactive を選べる。ゲームが登録した実装は **C++** から選ぶ。全 State を C++ にすれば、このグラフ用の Lua ファイルも Lua 実行環境も不要。Studio 本体には Lua が同梱されている。

例として Waiting に ToyKit.Idle、Route に ToyKit.Preset.Patrol を設定する。Waiting の delay を 3 秒にし、ToyKit.AfterDelay で Route へ Change する。Play では仮の2地点を往復する。実際の巡回には NPC の配置でグループを指定する。

### ステートのパラメーター

左の **States** で状態を選ぶ。右の **State parameters** で値を設定し、その下の **Behavior** で実装を選ぶ。定義と上書き値は StateGraph の各状態に保存する。

- **追従、徘徊、待機** などの定義を選ぶと、Preset・C++・Lua を差し替えても設定を保持する。定義自体を変更すると新しい定義にもある項目だけを引き継ぐ。
- **Auto (Behavior)** は割り当てた Behavior の項目を表示する。異なる定義の Behavior に変更すると上書き値をリセットする。固有のパラメーターを編集したいときに使う。
- 値はステートの上書き、選択した定義の既定値、Behavior 固有の既定値の順で決まる。**Reset** はその項目の上書きを外す。C++ の生成関数には解決済みの数値が渡る。Lua は **API Reference → State parameters** で値を確認し、`ctx:param("followDistance")` などの呼び出しをコピーできる。どの項目を使うかは実装が決める。

Ninja の Follow では **停止 < 追従開始 ≦ 合流 < 離脱** にする。離脱距離を超えると戦闘を中断し、合流距離以内に戻るまで索敵を休む。複数の追従ステートがあれば合流と離脱はそれぞれ同じ値にする。停止 8.9 m、追従開始 10.9 m の場合、合流 12 m、離脱 20 m などが使える。条件を満たさないと画面上部と該当項目に理由が表示される。修正後に **Save** で保存する。

### プリセットを試す

[はじめての Behavior 制作](../behavior-guide.md) では、WatchTarget を使って近づいた相手を見送る NPC を作ります。

[標準 Lua Behavior ライブラリ](../behavior-library.md) に全プリセットの動作、必要な Action、利用条件をまとめています。**Preset** の候補一覧では、検索欄と **All categories**、**All tags** を組み合わせて絞り込めます。**Clear** で検索条件を解除できます。

左の **States** で状態を選び、右の **Preset** から候補を選択する。幅が狭い場合は上下に並ぶ。種類のボタンだけでは割り当ては変わらない。**Reset** で項目ごとに標準値に戻せる。**Preset options → View source (read only)** では [標準 Lua](../../../ToyKit/Assets/Behaviors) の実装を読める。

| 作品 / キャラクター / State | 選ぶプリセット | Play で確認すること |
|---|---|---|
| StarRelayGear / Master / Waiting | ToyKit.Preset.Idle | 標的が遠い間は待機。遷移条件はそのまま |
| OniTaiji / Cactoro / Patrol | ToyKit.Preset.Wander | 標的を外して移動半径と待機・歩行時間の変化を確認 |
| OniTaiji / Master / Roam | ToyKit.Preset.Patrol | 仮の2地点を往復。本編では Layout の巡回グループを使用し、未指定なら待機 |
| OniTaiji / Ninja / Follow | ToyKit.Preset.FollowLeader | 開始 3 m、停止 1 m に設定し、Leader XZ を変更。合流・離脱距離も State parameters で設定 |

敵4種の Return は **ToyKit.Preset.ReturnHome** で出現地点に戻る。到着後の遷移先は各キャラクターの **ToyKit.AtHome** で決める。

**Personality** では挨拶や縄張りの警戒などを選べます。**Combat** は Enemy・Companion の近接戦闘向けです。既存の Battle ステートを差し替える場合は、[戦闘パラメーターの引き継ぎ](../behavior-library.md#combat--近接戦闘と詠唱)も確認してください。

独自 Lua で相手の方を向いたまま前後に移動するには、`onTick` で `ctx:request("ToyKit.AdjustDistance", {stopDistance = 3, speed = 2})` を呼ぶ。指定距離までの差を上限に、毎秒 2 m で移動する。移動は XZ 平面上で行い、障害物の迂回は行わない。

試すだけなら **Save** を押さず、テスト終了後に **Reload** で戻す。旧プロジェクトには複数のキャラクターが使うグラフがある。この場合は保存時の注意が表示される。**Transitions** は選択状態と全状態共通の規則を表示する。条件と行き先の行を展開して編集する。**Up** で表示中の一つ前の規則の直前に移動する。

### プリセットから独自 Lua を作る

1. Preset で **[Lua]** の候補を選び、必要な値を設定する。**Preset options → Lua name** を確認し **Convert to Lua** を押す。標準ソース、必要な Action、設定の初期値と範囲、State ごとの上書きを引き継ぐ。C++ 版に変換ボタンはない。
2. コードを編集し **Check syntax**、**Play** で確認する。複数 State の下書きは画面を切り替えても保持される。プレビュー中の **Reload Lua** も下書きを読む。
3. **Save** で使用中の定義を保存する。旧共有グラフの場合は **Save** で現在のキャラクター設定と専用グラフを保存する。他のキャラクターと Kit の原本は変更しない。**Reload** は未保存の Lua とグラフの変更を破棄する。

### Lua で使用する Action

[Lua API リファレンス](../lua-api-reference.md) で標準 Action の一覧、引数、戻り値、実行条件を確認できる。

`ctx:request("ToyKit.Idle")` のように書くと **Actions** に使用中の ID が表示される。
同じ ID を何度書いても一覧は一つ。未登録なら ID やゲーム側の登録を確認する。Player 専用の Action は他の役割では使用できない。API Reference の Copy や
エディタの入力補完も利用できる。

`ctx:` でメソッド、`ctx:request("` で Action ID と引数の候補が開く。
↑↓ で選び、Tab または Enter で確定する。Esc は候補を閉じ、本文を保持する。
候補が閉じているときは Tab と Shift+Tab で字下げを変えられる。
Cmd（Windows / Linux は Ctrl）と / でコメントを切り替え、F で文書内の検索・置換・行移動を開く。
同じ修飾キーと +、−、0 で本文の拡大・縮小・初期化ができる。

編集内容は下書きとして **Play** で確認できる。**Save** で保存し、**Reload** で未保存の変更を破棄する。
ToyLua の Workspace への自動保存は行わない。

変数や連結で ID を決める場合は、同じ Lua ファイルに候補ごとに一行ずつ補足する。

```lua
-- @action ToyKit.Idle
-- @action ToyKit.FaceTarget
local action = ctx:canSee() and "ToyKit.FaceTarget" or "ToyKit.Idle"
ctx:request(action)
```

動的指定には行番号が表示される。補足が一つもない場合は保存できない。
候補がすべて含まれるかは作者が確認する。別モジュールや間接呼び出しも必要な ID を補足する。
既存の Lua を編集する際は JSON にだけ残していた依存も補足する。
**Save** で編集中の Lua と宣言の `requiredActions` が同期される。実行時は保存済みの宣言を読む。

### C++ と Lua の切り替え

States で対象を選び、右ペインの **C++** または **Lua** から実装を選ぶ。選択後 **Play** で試し、**Save** で保存する。言語を切り替えても Action の実装と Agent の遷移ルールは変わらない。

StarRelayGear は [GameApp.cpp](../../../Game/StarRelayGear/GameApp.cpp) で磁石と遷移条件を登録し、各 Lua の隣の JSON で必要な Action とパラメーターを宣言する。Gear は同じ登録情報を使い、ゲーム未リンク時は生成 API から読み取る。コード登録済みの Lua を編集すると、保存時に編集用のコピーを作る。

Designer で作成した Lua Behavior は各ゲームの `KitGear/Scripts/Behaviors/` に保存する。例えば `Momotaro_Field.json` に登録 ID や設定を、`Momotaro_Field.lua` に処理を書く。JSON のファイル名から同名の Lua を読み込むため、名前を変えるときは必ず両方を変更する。State Graph は JSON 内の ID を参照する。

OniTaiji の Momotaro は Field と Battle に個別の Lua を割り当てている。**Inspector** で Field を選び、**Lua → OniTaiji.Momotaro.Field** を選ぶと [Momotaro_Field.lua](../../../Game/OniTaiji/KitGear/Scripts/Behaviors/Momotaro_Field.lua) のコピーを編集できる。Battle は **Lua → OniTaiji.Momotaro.Battle** で [Momotaro_Battle.lua](../../../Game/OniTaiji/KitGear/Scripts/Behaviors/Momotaro_Battle.lua) に切り替える。**Play** は下書きを使うので、保存せずに **Reload** すると元の割り当てに戻る。

Lua の `input:pressed` は押した瞬間、`input:down` は押している間に真になる。L2 を押しながら X・B・Y を同時に押すと、回復・剣攻撃・火球の順で一つだけ選ぶ。L2 を押さずに B を押すとロックを解除する。

### Lua テンプレートから作る

1. Behavior Designer で編集する State を選び、**Lua → New Lua Behavior** を開く。
2. **Name** に新しい名前（例 `GoblinAI`）を入力し、**Template** を選ぶ。説明と必要な Action が表示される。キャラクターが必要な Action を使えない場合は理由を確認し、別のテンプレートを選ぶ。
3. **Parameter defaults** で初期値を調整する。独自のパラメーターは **Add / update** で追加できる。テンプレートを切り替えると初期値と追加項目がリセットされる。
4. **Create and assign to selected state** で下書きを作り、選択中の State に割り当てる。作成前に **Cancel** を押すと、割り当てを変えずに入力を取り消せる。
5. 日本語コメントを参考にコードを編集し、**Play** で動作を確認する。必要な Action はコードから自動抽出される。**Save** でゲームの `KitGear/Scripts/Behaviors/` に `GoblinAI.lua` と `GoblinAI.json` が作成される。再ビルドは不要。

| テンプレート | 最初の動作 | 調整例 |
|---|---|---|
| [Empty](../../../ToyKit/Assets/Scripts/Templates/Empty.lua) | 初期化・入力・更新の空の関数 | `onTick` に判断を書く |
| [Timed](../../../ToyKit/Assets/Scripts/Templates/Timed.lua) | 定期的に対象を向く | `intervalSec` で判定間隔を変える |
| [DistanceBased](../../../ToyKit/Assets/Scripts/Templates/DistanceBased.lua) | 対象との距離で前進・待機・後退を切り替える | `desiredDistance` が 4、`tolerance` が 1 なら 3〜5 m で待機する |
| [RandomChoice](../../../ToyKit/Assets/Scripts/Templates/RandomChoice.lua) | 歩くか待つかを抽選する | `walkChance` を 0.7 にすると 70% の確率で歩く |
| [ActionSequence](../../../ToyKit/Assets/Scripts/Templates/ActionSequence.lua) | 近接攻撃が完了すると後退し、再び接近する | `retreatSec` で後退時間を変える |
| [Combat](../../../ToyKit/Assets/Scripts/Templates/Combat.lua) | 接近して攻撃し、次の攻撃まで対象を観察する | `cooldownSec` で攻撃後の待ち時間を変える |

ActionSequence と Combat は近接攻撃に対応したキャラクターで使う。例えば OniTaiji の Dino なら Battle を選び、対象を配置して試せる。

作成した Lua はゲーム側で独立して編集できる。テンプレート原本の変更は既存の Lua に反映されない。[Lua Utilities](../lua-utilities.md) は引き続き共通のファイルを参照する。ゲーム配布時は原本を除外し、作成した Behavior と必要な Utility を同梱する。

[生成ファイルと更新手順](../../../Game/StarRelay/README.md)も参照。ゲーム固有のサービスを使う Action は本編で確認する。

### 保存結果とプレビューの確認

1. 元のキャラクターを残したい場合は先に **Save As** で複製する。Behavior Designer で編集し **Play** で試す。テスト終了後にグラフと Lua を保存する。Character Designer 側で Action や能力値も変更した場合は 子を閉じてから親の **Save** で保存する。
2. **Test Character** は保存済みのグラフを使う。別作品に切り替えてから戻り、同じキャラクターを開く。再起動後も State、設定値、Lua が一致することを確認する。
3. ゲーム未リンクの表示があっても、Kit の実装だけで動くグラフは試せる。**プレビュー不可** の横に Behavior、Condition、Action のいずれかと ID が出たら、その実装をリンクしたビルドで確認する。使っていない State の遷移や装備中の Action も生成時に検査する。未リンク時は Action Lab と単体試行を利用できない。

[統合テストと依存ファイル一覧](../behavior-designer-redesign.md#1456-統合検証) も参照。

### Master で巡回を試す（Phase 13.6）

StarRelayGear の Master には巡回用のグラフも用意している。

1. State Machine に [ReceptionistPatrol](../../../Game/StarRelayGear/KitGear/StateGraphs/ReceptionistPatrol.json) を割り当てる。
2. **Behavior Designer → States** で Patrol を選ぶ。Patrol の distance は X 方向の移動距離、speed は毎秒の速さ、delay は滞在秒数。Graph で全体図も表示できる。
3. **Play** で標的を遠くに置く。Waiting で 3 秒待ち、Patrol で 4 秒間往復する。標的が水平距離 3.5 以内に入れば Greeting に切り替わり、4 を超えると Waiting に戻る。Live State Graph で現在地と直前の経路を確認する。
4. **Auto Agent** を外すと自動判定だけが止まる。Manual Transition の **Queue transition** で一度だけ要求し、Pause と Step で追跡する。Push と Pop の復帰先は Stack に表示される。**Pin state** は現在と違う状態を選ぶと次の更新で Reset し、復帰先を破棄する。Off に戻すまで自動・手動遷移を止める。入力と Tick は続く。
5. **Lua Inspector** で現在の Lua の self の数値、文字列、真偽値と、このプレビューの print 履歴（最大 200 件）を確認する。Recent actions には拒否理由も表示される。

### グラフを自分で作る

Designer 管理のキャラクターに Waiting と Greeting を用意し、Receptionist と同じ出迎えの遷移を設定する。**States → + Add state** で State ID に Patrol を入力して **Add**、Behavior に StarRelayGear.Patrol を選択する。**Graph** で始点を選び **Connect from selected**、終点をクリックして Condition を選び **Connect** を押す。新しい接続は Change で追加される。Transitions で Push、Pop、Reset、全状態に適用する * や優先順を設定できる。

- Patrol → Greeting に StarRelayGear.InDeliveryRange を設定する。
- Waiting → Patrol と Patrol → Waiting に ToyKit.AfterDelay を設定する。delay が未指定なら 3 秒。どちらの状態でも接近条件を時間条件より上に置く。
- 新しく Lua を作る場合はコードで `ctx:request("ToyKit.WalkToOffset", {x=x, z=0, speed=2})` を呼び、Parameter defaults で delay、distance、speed をそれぞれ 4、2、2 に設定する。[巡回スクリプト](../../../Game/StarRelayGear/KitGear/Scripts/Behaviors/Patrol.lua)を参考にする。歩行は Tick で要求し、配置位置からの相対座標 x と z、速さ speed を渡す。障害物で停止しても時間条件は進む。

Lua ペインで `ctx:request("` と入力すると候補が表示される。選択すると入力や歩行の引数も挿入する。Insert hook は末尾でテーブルを返す標準の雛形に未定義のコールバックを追加する。Unknown Action と Go to error で該当行へ移動する。動的に生成する ID は実行時に確認する。

### Dodge の編集と単体試行

**Attributes → Actions** で `ToyKit.Dodge` を開き「回避設定を編集」を押すと、キャラクター固有の距離・移動時間・硬直時間・再使用待ち・モーションを設定できます。「回避設定を標準に戻す」で標準値に戻ります。別の技を作る場合は新しい ID を入力し、プリセットから Dodge を選びます。同じ個体の回避は ID が違っても再使用待ちを共有します。

- モーション名が「自動」の場合、プレイヤーはロック中に lockOnMove、通常は run を使います。敵と仲間は後退に retreat、横に strafe、前進に chase、NPC は wander を使います。
- 「回避中の無敵」は初期状態でオフです。有効にした場合は移動開始からの秒数で区間を指定します。終了時刻と硬直中は被弾します。
- **Action Lab** で「回避 XZ（右・前）」を (1, 0) に設定し、ID のボタンを押します。黄色が予定軌道、水色が実移動で、無敵中は緑になります。硬直中もハンドルは Running です。単体試行は接地後に一度だけ要求します。
- 実際に使うには Behavior に ID を宣言し、[Dodge の呼び出し例](../dodge.md) に沿って要求します。設定だけでは回避入力や敵の行動は増えません。

### Action Lab と継続 Action の確認（Phase 13.7）

編集用の NPC を開き、**Attributes → Actions → Action Lab** を選ぶ。試行用のキャラクターにだけタイマーを登録する。保存済みの Action、State Graph、ゲームの MP や演出には影響しない。

1. **Pause** して Cast と Stride を押す。次の **Step** で UpperBody と Movement が同時に動き出す。Ongoing Actions に所有状態、チャネル、優先度、経過時間を表示する。進捗バーは登録された目安の秒数がある場合だけ表示する。
2. Slash を押して Step。優先度の高い Slash が Cast を中断する。Stride の経過時間は維持される。Action history に Cast の Cancelled と理由 Preempted が残る。
3. Slash 中に Cast を要求して Step。Recent actions で channel busy を確認する。Lab の Cancel ボタンは次の更新で対象ハンドルを取り消す。再生を再開すると残ったタイマーは完了する。

**MoveTo の試行**　Movement が空いたら「目的地 XZ」「速さ」「停止距離」「制限時間（秒）」を設定し、**ToyKit.MoveTo** または登録した別名を押す。初期値は原点から X 方向に 2、停止距離は 0.2。画面上の円が到着範囲で、残り距離は円の手前までを示す。実行中に入力欄を変更しても、反映されるのは次の要求から。Action history で `arrived`、`blocked`、`timeout` または中断理由を確認できる。使用中の ID は **Try** からも試せる。[Lua からの要求例](../move-to.md) を参照。

通常のプレビューでも継続 Action を登録した場合は同じ履歴が表示される。StarRelay の通常の移動・ジャンプ・磁石は瞬間要求のまま。実際の詠唱・剣攻撃やシーン依存の効果は Lab の対象外。[登録と寿命の仕様](../behavior-13-6-7.md) も参照。

## 既存のキャラクターを編集する

1. パネル上部の **編集中** の一覧で ID と表示名を見てキャラクターを選ぶ。一覧には `KitGear/Characters` 以下の `.json` が並ぶ。外部で追加したファイルは **Refresh** で一覧を更新して選ぶ。未保存の変更があれば切り替え前に確認が出る。
2. **Character** で名前や大きさ、**Collider** で体と攻撃の判定、**Sensor** で検知範囲を調整する。**JSON** で保存する内容を確認できる。
3. **Save** で保存先を確認し、**Save** または **Overwrite** を押す。保存先は選択中のゲームの `KitGear/Characters/<ID>.json`。サブフォルダの定義を開いて **Save** すると同じ場所に保存する。ID はフォルダをまたいで重複させない。上書き前のファイルは `.json.bak01`、`.json.bak02` の順に残る。
4. 複製したい場合は **Save As** で未使用の ID を入力する。保存後は新しい ID の編集に切り替わる。元の JSON は残る。

**Character → Movement** には Role に応じた移動方式が表示される。NPC、Enemy、Companion はすべて **Agent** を使う。Behavior が行動を選び、移動系 Action が AgentMoveComponent に向きや移動量を指示する。Player は **Player input** を使う。

**Turn speed** で旋回速度を度／秒で調整する。標準の 720 なら 0.25 秒で反転する。0 なら即座に向きが変わる。**Reset turn speed** は標準の速度に戻す。保存時には JSON の `turnSpeedDegPerSec` に数値を書き込む。歩く速さや逃走速度は各 Behavior の設定で調整する。

NPC、Enemy、Companion の間で Role を変更すると旋回速度は維持される。Player または None に切り替えると個別設定は解除される。

**Character → Align to ground** をオンにすると斜面に合わせて体が傾く。オフでは直立を保つ。新規作成時はオフ。Role を変更しても設定は維持される。

## 顔などの注視点を調整する

**Markers** タブで `Camera` を選び、X / Y / Z をドラッグする。選択中の地点は黄色、他の地点は水色でプレビューに表示される。**この高さを見る** で視点の高さを合わせ、モデルを回して横からも位置を確認できる。ガイド欄の **Markers** で表示を切り替えられる。

**+ Marker** は現在のカメラ注視高さに地点を追加する。**Duplicate** は同じ位置に別 ID で複製し、**Delete** は選択中の地点を削除する。座標は Actor の足元を基準とし、ボーンには追従しない。名前の変更や削除はシナリオの `lookAt.marker` に自動反映されない。参照先を確認し、通常の **Save** で保存する。

## キャラクター定義をゲームで使う

**Save** で Character JSON を保存する。C++ からは [CharacterCatalog.h](../../../ToyKit/include/KitCharacter/Definition/CharacterCatalog.h) の `ReadCharacterAsset` で同じ定義を読み込める。行動や対象選択は Behavior Designer の **Save** で StateGraph に保存する。JSON と C++ の出力タブは廃止した。

## 新しいモデルから作成する

1. **New** で `KitGear/Models/` または [ToyKit 標準アセット](../../../doc/toykit/standard-assets.md) のアニメーション付きモデル（glTF、GLB）を選ぶ。選んだモデルの論理パスを JSON に保存する。
2. **ID**、**Name**、**Role** を設定する。State Machine を割り当てる前なら **None** のまま下書きを保存できる。動作テストには実行用の Role を選ぶ。**Melee attack** は NPC と None ではオフ、Enemy と Companion ではオンに固定される。Player だけが切り替えられる。オフにすると攻撃判定、Hit parameters、Knockback の設定は削除され、再度オンにすると標準設定になる。Integer parameters は維持される。**Animation** で各動作に使うクリップを確認し、**Save** で保存する。
3. 既存キャラクターのモデルだけを変更するには **Character → Open Model...** で **New** と同じ候補から選ぶ。現在のモデルが強調表示され、**Browse...** からファイルも選べる。名前や能力値を維持し、同名のクリップとルートボーンを引き継ぐ。同名のクリップがなければアクションのキー名で検索し、候補が見つからない場合は一時的に 0 番を割り当てる。ルートボーンが見つからないときは移動の補正を解除する。保存前に **Animation**、大きさ、当たり判定を確認する。

新しいゲームに導入する場合は [キャラクターの制作と配置](../../../doc/toykit/character-workflow.md) を参照。ゲーム側の初期実装を済ませると、[Scene Editor で NPC と敵を配置](../../../doc/toykit/character-workflow.md#place)できる。

保存した定義をゲームに反映する流れは [OniTaiji のキャラクター読み込みと配置](../../../doc/examples/onitaiji-character-loading.md) を参照。生成 API の使い方は [JSON から敵・NPC を組み立てて配置する](../../../doc/reference/toykit/05-kit-character.md#from-json) で、Cactoroと Noriko の生成関数を例に説明している。

## 操作パネルとプレビュー

`Application_Settings.json` の `developerMode.enabled` と `developerMode.editorWindow` が両方とも `true` なら、操作パネルは Scene Editor と同じ別ウィンドウに開く。**F10** で操作パネルの表示を切り替えられる。別ウィンドウを × で閉じたときも、プレビューの **F10** キーまたは **Controls (F10)** ボタンで再表示できる。どちらかが無効な場合やウィンドウを作成できない場合は、プレビューの右側に表示する。

- **Animation** でクリップの再生と速度を調整する。**Attributes** で能力値を、**Behavior Designer** で行動を編集する。
- プレビューをドラッグすると回転し、ホイールでズームする。**Camera** で高さの調整と視点のリセットができる。
- **Grid** は1単位ごとの地面の目盛り、**Axes** は原点からの正方向を赤（X）、緑（Y）、青（Z）で示す。**Top view** では索敵範囲全体を真上から確認できる。

## Sensor で検知範囲を調整する

**FOV** は正面の視野角、**Distance** は最大距離。**Near distance** 以内では背後も検知する。0 にすると全方向検知が無効になり、Distance を超える値を指定しても最大距離の外は検知しない。**Require LOS** をオンにすると、近距離も含めて壁や地面に遮られた相手を検知しない。ガイドには遮蔽物を反映しない。

## Appearance で描画・足音・ネームボード・ロックオン画像を設定する

**名前表示 → 黒い縁取り（Black outline）** をオンにすると、名前と HP の両方に黒い縁取りが付きます。『鬼退治』では文字サイズを 26、色を白に設定しています。

**Lights** で **Add point light** または **Add spot light** を押し、**Attach to** で取り付け先を選ぶ。師匠の `MasterSpot` は **Cast shadow** をオンにして **Actor** を選び、位置を (0, 5, 0)、照射先を (0, 0, 0) にして真上から照らす。手の動きに合わせる場合はモデルの手のボーンを選び、**Light guides** でアニメーション中の位置と向きを確認する。

**Rendering** の **Toon** で陰影を段階的に描画する。**Outline width** は輪郭用モデルの拡大率で、Toon のオン・オフに関係なく −10〜20%（倍率 0.9〜1.2）で調整できる。0% 以下では輪郭を描画しない。細い線は 0.1%、太めの線は 1% を目安に、プレビューを見ながら調整する。

**Sound → Footstep WAV** で `Definitions/SE/` または `ToyKit/SE/` 以下の WAV を選ぶと、プレーヤーや NPC が地上を移動している間、キャラクターの位置から繰り返し再生される。歩くテンポに合わせた音源を使う。**Footstep Volume** でキャラクターごとに音量を 0〜100%（初期値 100%）で調整できる。**Preview** で距離減衰なしのループ試聴を開始し、再生中もスライダーで音量を調整できる。**Stop** で試聴を終了する。**None** で無音に戻せる。追加した WAV が見つからないときは **Refresh assets** を押す。

- **Name board** で **Font** を選び、名前・文字サイズ・表示の高さ・色を調整する。名前は **Character** タブと共通。作品が HP を定義している場合は **Show HP** で名前の横に HP を表示できる。編集中は満タンの表示幅を確認し、Play 中は個体の現在 HP と最大 HP を表示する。HP 未設定なら数値は表示しない。**Font** を **None** にするとネームボードを非表示にできる。
- **Use Scene Settings** は既定でオン。OniTaiji では各フィールドの **F10 → Stage → Name board** で距離を一括調整する。変更は即時反映され、**Save and restart** で各フィールドの Layout.json に保存する。**Discard changes** で最後の保存状態に戻せる。シーン設定がない場合とデザイナーの単体プレビューでは距離制限なし。キャラクターごとに指定する場合はチェックを外す。
- **Max Distance** はカメラからネームボードの中心までの表示限界。0 なら常時表示。**Fade Distance** は限界の手前で透明になる幅（最大で表示限界まで）。0 なら即座に切り替わる。例えば 30 と 5 の場合は距離 25 まで通常表示、25〜30 でフェードし、30 以上で消える。
- **Lock-on** で候補の画像を **Candidate**、ロック中の画像を **Locked** に指定する。どちらも **None** で個別に非表示にできる。**Preview** で足元に表示する画像を切り替える。プレビューの選択は保存されない。
- 画像は `KitGear/Textures/`、フォントは `Assets/` 以下から選ぶ。フォント（TTF・OTF・TTC）や画像（PNG・JPEG・BMP）を追加したら **Refresh assets** で一覧を更新する。JSON には素材の相対パスを保存する。

## モーションをアクションに割り当てる

**Animation** タブの **Browse clips** で、割り当てを変更せずにモデルのクリップを試せる。**Action assignments** の各行で番号と名前を見ながらクリップを選ぶと、割り当てと同時にプレビューを開始する。

| アクション | ゲーム内での用途 |
|---|---|
| Idle | 出現時・待機中・攻撃終了後 |
| Wander / Return | 徘徊・出現地点への帰還 |
| Alert / Flee / Observe | 逃走型の警戒・逃走・様子見 |
| Chase / Attack | 戦闘中の追跡・攻撃 |
| Retreat / Combat watch / Strafe | 戦闘中の離脱・様子見・横移動 |
| Hit reaction / Death | 被弾・死亡 |

- 全ロールで同じ割り当てを使う。**Required motions only** で必須の標準キーに絞り込める。**Role** や **Melee attack** を変更しても番号は保持される。必須項目の不足や範囲外の番号を修正してから保存する。
- **Default** を選ぶと明示指定を解除する。代替キーと実効値は矢印で表示する。0 は有効な番号。[補完規則](../../reference/toykit/05-kit-character.md#共通モーションテーブル) を参照。
- 回復や飛翔体の **Cast motion** では割り当て済みのキー名を選ぶ。
- **PlayMotion** に追加する場合、**Browse clips** でクリップを選び、**Motion key** に英字で始まるキーを入力して **Add key** を押す。標準キーと同じ名前は使えない。追加行のクリップを変更して **Save** すると、同じキーを使う C++ と Lua の両方に反映される。**Remove** で削除する前に Behavior の参照を確認する。
- 追加キーはキャラクター JSON の `motions.custom` に保存される。Noriko の `punch`、`sit`、`stretch` は個体ごとの割り当て。モデル変更時に同名クリップが見つからないと追加キーは一時的に 0 番になるため、警告に表示されたキーを割り当て直す。[PlayMotion の使い方](../lua-api-reference.md#割り当てたモーションを再生する) も参照。
- NPC の標準項目には **Idle / Wander / Flee / Chase** の4行が表示される。敵は行動パターンで使用するアクションだけをゲーム内で再生する。
- **Once** は攻撃・被弾・死亡を1回再生し、プレビューでは最終姿勢を保持する。**Loop** はそれ以外の動きを繰り返す。プレビューの再生速度は保存されない。
- **Revert assignments** でモーションだけを最後の読み込み・モデル選択・保存時の値に戻せる。**Save** で保存する。

**Test Character** と Behavior Designer の **Play** では、操作するキャラクターと **Test target** の両方でクリップ範囲を検査する。Player のテスト相手には被弾判定があり、ロックオンをオフにしても近接攻撃を試せる。相手は自分から攻撃しない。

## Attributes で数値を調整する

**Character → Role** で役割を選び、**Attributes** タブを開く。Role に応じて能力値や操作設定が表示される。状態ごとの行動と遷移は **Behavior Designer** で編集する。

- **Companion** の追従と帰還の距離は Behavior Designer の **State parameters** で設定する。**Melee attack** が必須で、選択時にオンになる。
- **Player** の壁判定は **Orbit wall collision**（自由移動、既定オン）と **Follow wall collision**（ロックオン、既定オフ）で個別に設定する。
- **Lock on** の **Default** は **Melee attack** に連動する。**On** と **Off** は近接攻撃の設定を変えても維持される。**Break distance** は解除距離、**Lost grace (s)** は見失ってから解除するまでの秒数。オフにすると距離と猶予の欄は隠れる。移動とカメラ操作は引き続き使える。
- **Reset player settings** はカメラとロックオンの設定を解除する。モーションの割り当ては保持する。

### 戦闘設定と対象選択

| 場所 | 編集する項目 | 保存先 |
|---|---|---|
| Character Designer → Attributes | Integer parameters と、Melee attack が有効なキャラクターの Hit parameters・Knockback | Character |
| Behavior Designer → Inspector → Agent | Enemy と Companion の対象選択、被弾後の切替間隔、新規に対象を選ぶ距離の上限。視野は Character の Sensor で確認する | StateGraph の agent |
| Inspector → State parameters → Battle | 追跡速度、攻撃開始距離、踏み込み、攻撃間隔、戦闘終了距離、後退や横移動の時間と確率 | 選択中の State |
| Inspector → State parameters → Flee | 逃走速度、対象を見失う距離、停止・再開距離、逃走と観察の時間 | 選択中の State |
| Inspector → State parameters → FollowLeader | 追従速度と追従開始・停止・合流・離脱距離 | 選択中の State |

例えば Ninja の接敵前の移動は Follow の追従速度、戦闘中の移動は Battle の Chase speed で変える。Agent で対象を選ぶ距離を短くしても、戦闘終了距離は変わらない。戦闘開始と終了が繰り返される場合は、戦闘終了距離を検知距離以上にする。

**Battle** と **Flee** には Behavior 固有の項目も並ぶ。Bunny の Roam では Flee に加えて徘徊半径 radius を調整できる。Lua では `ctx:param("moveSpeed")`、C++ では `ctx.Param("moveSpeed")` で現在のステートの値を読む。敵と仲間の HP 比率は `ctx:trait("healthRatio")` で取得する。HP 未設定なら `nil` なので、数値と比較する前に有無を確認する。

### Combat Style

**Battle → Combat Style** で次の数値をまとめて設定できる。保存するのは適用した数値で、個別の調整もできる。攻撃範囲、追跡・後退・横移動の速度、横移動時間、踏み込み設定は維持する。

| スタイル | 攻撃までの待ち時間 | 後退率（通常 / 低 HP） | 低 HP の境界 | 後退 / 観察時間 | 観察後の横移動率 |
|---|---|---|---|---|---|
| Aggressive（攻撃重視） | 0.5 秒 | 15% / 45% | 20% | 0.6 / 0.3 秒 | 25% |
| Balanced（バランス） | 1.0 秒 | 55% / 90% | 40% | 1.5 / 1.0 秒 | 60% |
| Defensive（生存重視） | 1.8 秒 | 85% / 100% | 60% | 2.0 / 1.8 秒 | 80% |

## 保存とゲームへの反映

リポジトリのルートから起動すると、Designer はソース側の JSON を直接編集する。リポジトリのルートから起動すれば、ゲームも同じ JSON を読む。実行ファイルのあるディレクトリから起動する場合は、[環境構築](../../../doc/setup/README.md) の `PrepareRun` で変更を反映する。保存確認画面でパスを確認できる。

OniTaiji の通常フィールドと雪原では、保存後に **F10 → Layout → Refresh Assets** で候補を更新する。NPC は **+ NPC**、Companion は **+ Companion**、Enemy は **+ Spawn** から選び、**Save and restart** で[配置を保存](../../../doc/examples/onitaiji-npc.md)する。既存の種類は JSON を更新してシーンを読み直す。テストの相手、カメラ、ガイド、再生状態は保存されない。

## 既存の設定を引き継ぐ

同じモデルの設定を引き継ぐには一覧から元のキャラクターを開き、**Save As** で複製する。新規作成は ToyKit の標準値から始まる。ゲームと Designer が読み込むのは、現行の保存項目を含む JSON v17 のみ。旧形式の自動変換は行わない。

## Lua の振る舞い定義

ゲームと Designer は、ゲーム固有の Lua に対応する JSON を [BehaviorDeclaration](../../../ToyKit/include/KitCharacter/Module/CharacterRegistry.h) で読み込む。`Load` はファイル、`Parse` は文字列を受け取る。`requiredActions` を省略すると登録済みの定義を継承し、空配列を指定すると直接要求する ID がないことを表す。

新しい定義は `ToJson()` で出力する。既存の定義のアクション一覧だけを変更する場合は `UpdateActions` を使う。読み込み時から ID やアクション一覧が変わっていれば更新を拒否し、それ以外の項目は最新のファイルの値を保持する。

### 正面防御を試す

Action の ToyKit.Guard で「防御設定を編集」を選ぶと、角度、軽減率、構え時間、モーションを変更できます。別の ID で追加する場合は Guard を選びます。警備 Behavior の ToyKit.Preset.Guard とは独立しています。

単体試行または Action Lab で開始すると、扇形が防御範囲を示します。「防御有効」になったら「正面から攻撃」「背面から攻撃」で有効な先頭の被弾部位に攻撃値 20 の接触を与えます。直近の防御には防御力を引く前の数値が表示されます。Cancel で解除できます。

### 詠唱と発射を設定する

Actions で作品名付きの ID を入力し、Cast を選んで追加します。標準の ToyKit.Projectile では弾の ID、詠唱と解放のモーション、詠唱時間、発射回数、硬直時間を設定します。複数回発射するときは間隔を正の値にします。対象のある Behavior でこの ID を要求してください。

「モーション進行率で発射」を選ぶと、初弾・間隔・攻撃判定の時刻には 0〜1 の進行率を使います。Action Lab か単体試行で照準線、発射回数、次の発射時刻を確認できます。対象を動かしても照準は開始時の位置に残ります。Cancel で止めると以後の波は発射されません。

### 近接攻撃に踏み込みを付ける

敵・仲間の Actions で Melee を選び、攻撃判定区間のあるモーションを指定します。「踏み込み」を有効にし、停止間合いの上限、最大踏み込み距離、位置復帰率を調整します。位置復帰率が 0 なら前進した位置に残り、1 なら元の位置まで戻ります。壁があると移動は途中で止まります。ステート側の攻撃開始距離を超えると技は開始されません。単体試行では対象までの距離を変えて確認してください。

### 跳び込み攻撃を試す

敵・仲間の Actions で LeapAttack を追加します。候補に表示するには、モーションキーと対応する攻撃判定区間が必要です。開始距離の上限は技ごとに設定します。停止間合いと最大踏み込み距離は移動量にだけ影響します。

単体試行または Action Lab では、対象を射程に入れてから開始します。開始位置から壁で短縮される前の予定位置までの線と、実際に進んだ距離を比較できます。対象を横へ動かしても方向は変わりません。Cancel で中断できます。
