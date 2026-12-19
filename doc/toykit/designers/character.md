# ToyKit Character Designer でキャラクターを作る

[Designer 一覧](README.md)

ランチャーの **ToyLib Studio → Character Designer** を開く。`Game/<ゲーム名>/Studio/` または `Sandbox/<ゲーム名>/Studio/` があるゲームが対象になる。1件なら自動的に開き、複数なら **Select game** で選ぶ。候補がなければフォルダを作って **Refresh** を押す。空のフォルダでも始められる。選択時に不足している [Studio の標準フォルダ](../../../doc/toykit/character-workflow.md) を作成する。

開いた後は、パネル上部の **Game** でゲームを切り替える。ゲーム直下の `Assets/` と `Studio/` を別々にマウントする。モデルや画像には `Studio/Models/oni.glb` のようなパスを、フォントには `Assets/` からの相対パスを使う。`Game/` は作業ディレクトリから探すので、開発中はリポジトリのルートから起動する。

## v12 の Character Designer と Behavior Designer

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


[StarRelay のビルドと起動](../../../Game/StarRelay/README.md)はこの形式を使う。キャラクターと行動定義は別々に保存する。以下の例は Master を選んで始める。後半の単一行動や v10 への変換手順は従来形式に限る。

1. **Character Designer → Parameters** で `State Graph` を選ぶ。**Actions** には保存済みグラフから自動装備する動作と使用元の State が並ぶ。**Try** はその動作だけを実行する。動作の不足はキャラクター、定義、状態、動作 ID とともに表示する。星やラウンドが必要な磁石の Try は無効。プレビューで Behavior から要求すると Rejected になり、実際の効果は Run で確認する。
2. **Behavior Designer** でキャラクターの State を編集する。**Save As** で新規キャラクターを作ると、専用グラフとゲーム側の Lua も複製する。Kit のプリセットと C++ 実装は参照を維持する。別名のグラフを作りたい場合は **More → Duplicate graph... → Duplicate & save** で自動採番し、割り当てとキャラクター設定も保存する。
3. **States** で編集する状態を選ぶ。右クリックで **Set initial**（初期状態は * 印）、**Rename**、**Delete** を選べる。初期状態と遷移で参照中の状態は削除できない。改名すると初期状態と遷移先も更新される。Greeting の `watchScale` は注視時間に掛ける倍率。**Transitions** では条件と遷移操作を編集する。Change は切替、Push は割り込み、Pop は復帰、Reset は復帰先の破棄を伴う切替。Reset が優先され、同じ優先度では上の行から判定する。
4. **Play** は親で選択中のキャラクターを下書きで動かす。**Save** は選択したグラフと使用中のスクリプトをまとめて保存する。画面を往復しても未保存の設定は残る。**Test Character** は保存済みの行動定義を使う。
5. **Greeting → Lua** で `Welcome.lua` の `self.duration = 1.5 * ctx:param("watchScale")` の秒数を変更し **Play** で試す。**API Reference** で選択した State が使用する Action を確認し、Copy で呼び出しをコピーできる。保存時に旧共有 Lua から独立したファイルが作られる。注視の開始は水平距離 3.5 以内、終了後に再び出迎えるには一度 4 より遠くに離れる。
6. **Runtime Preview** では上面図をクリックするか Target XZ を調整する。Target present で標的を外せる。Pause 中は Step で 1 フレーム進む。Manual Transition は次の更新に遷移を要求する。Reason、Resume、履歴と Recent actions を確認する。
7. 定義から起動したテストでは **Edit Lua / selected state** と **Reload Lua** も使える。構文や依存モジュールの読み込みに失敗したときは修正して再読込する。割り込み中は Pop で復帰してから再読込する。再読込は状態の時計を保ち、Lua の内部変数を作り直す。

### Action の自動装備

キャラクター生成時に、初期状態以外も含むすべての State の Behavior から
`requiredActions` を集め、各 Action を一度だけ登録する。各 State が要求できるのは
その Behavior の宣言に含まれるものだけ。C++ は登録時の宣言、Lua は自動抽出した宣言を使う。
親の一覧は保存済みのグラフを参照し、**Play** は下書きを使う。
再生中に依存が変わったら **Stop → Play** で装備を作り直す。

StarRelay の Master は Receptionist では Idle と FaceTarget を使う。
ReceptionistPatrol に替えると Patrol から WalkToOffset が加わる。
v12 の古い Character JSON に残った `actions` は読み飛ばし、再保存時に取り除く。
Behavior の依存だけが変わった場合、キャラクターの再保存は不要。

### C++ だけで組み立てる

新規キャラクターを保存すると、専用グラフの初期状態は **ToyKit.Idle [C++]** になる。**Preset** で **[C++]** 表示の Idle、Patrol、Inactive を選べる。ゲームが登録した実装は **C++** から選ぶ。全 State を C++ にすれば、このグラフ用の Lua ファイルも Lua 実行環境も不要。Studio 本体には Lua が同梱されている。

例として Waiting に ToyKit.Idle、Route に ToyKit.Patrol を設定する。Waiting の delay を 3 秒にし、ToyKit.AfterDelay で Route へ Change する。Play では仮の2地点を往復する。実際の巡回には NPC の配置でグループを指定する。

### プリセットを試す

左の **States** で状態を選び、右の **Preset** から候補を選択する。幅が狭い場合は上下に並ぶ。種類のボタンだけでは割り当ては変わらない。候補の確定で元の State の設定差分が消える。**Reset** で項目ごとに標準値に戻せる。**Preset options → View source (read only)** では [標準 Lua](../../../ToyKit/Assets/Behaviors) の実装を読める。

| 作品 / キャラクター / State | 選ぶプリセット | Play で確認すること |
|---|---|---|
| StarRelay / Master / Waiting | ToyKit.Preset.Idle | 標的が遠い間は待機。遷移条件はそのまま |
| OniTaiji / Cactoro / Patrol | ToyKit.Preset.Wander | 標的を外して移動半径と待機・歩行時間の変化を確認 |
| OniTaiji / Master / Roam | ToyKit.Preset.Patrol | 仮の2地点を往復。本編では Layout の巡回グループを使用し、未指定なら待機 |
| OniTaiji / Ninja / Follow | ToyKit.Preset.FollowLeader | 開始 3 m、停止 1 m に設定し、Leader XZ を変更。合流・離脱距離はキャラクター側で設定 |

敵4種の Return は **ToyKit.Preset.ReturnHome** で出現地点に戻る。到着後の遷移先は各キャラクターの **ToyKit.AtHome** で決める。

試すだけなら **Save** を押さず、テスト終了後に **Reload** で戻す。旧プロジェクトには複数のキャラクターが使うグラフがある。この場合は保存時の注意が表示される。**Transitions** は選択状態と全状態共通の規則を表示する。条件と行き先の行を展開して編集する。**Up** で表示中の一つ前の規則の直前に移動する。

### プリセットから独自 Lua を作る

1. Preset で **[Lua]** の候補を選び、必要な値を設定する。**Preset options → Lua name** を確認し **Convert to Lua** を押す。標準ソース、必要な Action、設定の初期値と範囲、State ごとの上書きを引き継ぐ。C++ 版に変換ボタンはない。
2. コードを編集し **Check syntax**、**Play** で確認する。複数 State の下書きは画面を切り替えても保持される。プレビュー中の **Reload Lua** も下書きを読む。
3. **Save** で使用中の定義を保存する。旧共有グラフの場合は **Save** で現在のキャラクター設定と専用グラフを保存する。他のキャラクターと Kit の原本は変更しない。**Reload** は未保存の Lua とグラフの変更を破棄する。

### Lua で使用する Action

`ctx:request("ToyKit.Idle")` のように書くと **Actions** に使用中の ID が表示される。
同じ ID を何度書いても一覧は一つ。未登録なら ID やゲーム側の登録を確認する。Player 専用の Action は他の役割では使用できない。API Reference の Copy や
エディタの入力補完も利用できる。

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

States で対象を選び、右ペインの **C++** または **Lua** から実装を選ぶ。Toby の Field は C++、Master の Greeting は Lua が初期値。選択後 **Play** で試し、**Save** で保存する。言語を切り替えても Action の実装と Agent の遷移ルールは変わらない。

新しい振る舞いは **Lua → New Lua Behavior** で Name を入力し **Create and assign to selected state** を押す。この段階ではメモリ上の下書きになる。必要な Action はコードから自動抽出される。右ペインで編集し、**Save** で保存する。再ビルドは不要。

[生成ファイルと更新手順](../../../Game/StarRelay/README.md)も参照。ゲーム固有のサービスを使う Action は本編で確認する。

### 保存結果とプレビューの確認

1. 元のキャラクターを残したい場合は先に **Save As** で複製する。Behavior Designer で編集し **Play** で試す。テスト終了後にグラフと Lua を保存する。Character Designer 側で Action や能力値も変更した場合は 子を閉じてから親の **Save** で保存する。
2. **Test Character** は保存済みのグラフを使う。別作品に切り替えてから戻り、同じキャラクターを開く。再起動後も State、設定値、Lua が一致することを確認する。例として両作品の Master は同じキャラクター ID だが、OniTaiji の初期状態は Roam、StarRelay は Waiting。
3. ゲーム未リンクの表示があっても、Kit の実装だけで動くグラフは試せる。**プレビュー不可** の横に Behavior、Condition、Action のいずれかと ID が出たら、その実装をリンクしたビルドで確認する。使っていない State の遷移や装備中の Action も生成時に検査する。未リンク時は Action Lab と単体試行を利用できない。

[統合テストと依存ファイル一覧](../behavior-designer-redesign.md#1456-統合検証) も参照。

### Master で巡回を試す（Phase 13.6）

1. StarRelay の Master を選び、Parameters の **State Graph** を ReceptionistPatrol に変更する。既定の Receptionist に戻すには試行後に選び直す。キャラクターを保存しなければ本編の割り当ては変わらない。
2. **Behavior Designer → States** で Patrol を選ぶ。Patrol の distance は X 方向の移動距離、speed は毎秒の速さ、delay は滞在秒数。Graph view で全体図も表示できる。
3. **Play** で標的を遠くに置く。Waiting で 3 秒待ち、Patrol で 4 秒間往復する。標的が水平距離 3.5 以内に入れば Greeting に切り替わり、4 を超えると Waiting に戻る。Live State Graph で現在地と直前の経路を確認する。
4. **Auto Agent** を外すと自動判定だけが止まる。Manual Transition の **Queue transition** で一度だけ要求し、Pause と Step で追跡する。Push と Pop の復帰先は Stack に表示される。**Pin state** は現在と違う状態を選ぶと次の更新で Reset し、復帰先を破棄する。Off に戻すまで自動・手動遷移を止める。入力と Tick は続く。
5. **Lua Inspector** で現在の Lua の self の数値、文字列、真偽値と、このプレビューの print 履歴（最大 200 件）を確認する。Recent actions には拒否理由も表示される。

### グラフを自分で作る

Receptionist を複製する。**States → + Add state** で State ID に Patrol を入力して **Add**、Behavior に StarRelay.Patrol を選択する。**Graph view** で始点を選び **Connect from selected**、終点をクリックして Condition を選び **Connect** を押す。新しい接続は Change で追加される。Transitions で Push、Pop、Reset、全状態に適用する * や優先順を設定できる。

- Patrol → Greeting に StarRelay.InDeliveryRange を設定する。
- Waiting → Patrol と Patrol → Waiting に ToyKit.AfterDelay を設定する。delay が未指定なら 3 秒。どちらの状態でも接近条件を時間条件より上に置く。
- 新しく Lua を作る場合はコードで `ctx:request("ToyKit.WalkToOffset", {x=x, z=0, speed=2})` を呼び、Parameter defaults で delay、distance、speed をそれぞれ 4、2、2 に設定する。[巡回スクリプト](../../../Game/StarRelay/Assets/Scripts/Patrol.lua)を参考にする。歩行は Tick で要求し、配置位置からの相対座標 x と z、速さ speed を渡す。障害物で停止しても時間条件は進む。

Lua ペインで `ctx:request("` と入力すると候補が表示される。選択すると入力や歩行の引数も挿入する。Insert hook は末尾でテーブルを返す標準の雛形に未定義のコールバックを追加する。Unknown Action と Go to error で該当行へ移動する。動的に生成する ID は実行時に確認する。

### Action Lab と継続 Action の確認（Phase 13.7）

StarRelay の Master または Toby を開き、**Parameters → Actions → Action Lab** を選ぶ。試行用のキャラクターにだけタイマーを登録する。保存済みの Action、State Graph、ゲームの MP や演出には影響しない。

1. **Pause** して Cast と Stride を押す。次の **Step** で UpperBody と Movement が同時に動き出す。Ongoing Actions に所有状態、チャネル、優先度、経過時間を表示する。進捗バーは登録された目安の秒数がある場合だけ表示する。
2. Slash を押して Step。優先度の高い Slash が Cast を中断する。Stride の経過時間は維持される。Action history に Cast の Cancelled と理由 Preempted が残る。
3. Slash 中に Cast を要求して Step。Recent actions で channel busy を確認する。Lab の Cancel ボタンは次の更新で対象ハンドルを取り消す。再生を再開すると残ったタイマーは完了する。

通常のプレビューでも継続 Action を登録した場合は同じ履歴が表示される。StarRelay の通常の移動・ジャンプ・磁石は瞬間要求のまま。実際の詠唱・剣攻撃やシーン依存の効果は Lab の対象外。[登録と寿命の仕様](../behavior-13-6-7.md) も参照。

## 既存のキャラクターを編集する

1. パネル上部の **編集中** の一覧で ID と表示名を見てキャラクターを選ぶ。一覧には `Studio/Characters` 以下の `.json` が並ぶ。外部で追加したファイルは **Refresh** で一覧を更新して選ぶ。未保存の変更があれば切り替え前に確認が出る。
2. **Character** で名前や大きさ、**Collider** で体と攻撃の判定、**Sensor** で検知範囲を調整する。**JSON** で保存する内容を確認できる。
3. **Save** で保存先を確認し、**Save** または **Overwrite** を押す。保存先は選択中のゲームの `Studio/Characters/<ID>.json`。サブフォルダの定義を開いて **Save** すると同じ場所に保存する。ID はフォルダをまたいで重複させない。上書き前のファイルは `.json.bak01`、`.json.bak02` の順に残る。
4. 複製したい場合は **Save As** で未使用の ID を入力する。保存後は新しい ID の編集に切り替わる。元の JSON は残る。

**Character → Align to ground** をオンにすると斜面に合わせて体が傾く。オフでは直立を保つ。新規作成時はオフ。Role を変更しても設定は維持される。

## 顔などの注視点を調整する

**Markers** タブで `Camera` を選び、X / Y / Z をドラッグする。選択中の地点は黄色、他の地点は水色でプレビューに表示される。**この高さを見る** で視点の高さを合わせ、モデルを回して横からも位置を確認できる。ガイド欄の **Markers** で表示を切り替えられる。

**+ Marker** は現在のカメラ注視高さに地点を追加する。**Duplicate** は同じ位置に別 ID で複製し、**Delete** は選択中の地点を削除する。座標は Actor の足元を基準とし、ボーンには追従しない。名前の変更や削除はシナリオの `lookAt.marker` に自動反映されない。参照先を確認し、通常の **Save** で保存する。

## キャラクター定義を C++ で使う

1. **C++** タブで編集中の定義を確認する。タブが隠れているときはタブ列の右端の矢印で移動する。保存前の変更も反映される。
2. **Copy to clipboard** で `CharacterData c` の宣言と設定をコピーする。通常は ToyKit の既定値を省略する。既定値も明記したい場合は **Include defaults** をオンにする。
3. `KitCharacter/CharacterFactory.h` をインクルードした生成関数の中で、`LoadCharacter` から `const auto& c = *loaded;` までを置き換える。後続の `CreatePlayer(c, ...)`、`CreateEnemy(c, ...)`、`CreateNPC(c, ...)` はそのまま使う。

出力対象はキャラクター JSON に保存する設定。モデル・画像などは引き続き Studio から読み込む。コードに貼り付けた後の変更は自動同期されないため、再度コピーしてビルドする。手動設定例は [Cactoro と Bunny](../../../doc/examples/character-factories/FieldEnemies.cpp)、[Noriko](../../../doc/examples/character-factories/FieldNPCs.cpp)、[Dino と Orc](../../../doc/examples/character-factories/SnowEnemies.cpp)、[Toby](../../../Game/OniTaiji/Actors/OnitaijiPlayer.cpp) を参照。

## 新しいモデルから作成する

1. **New** で `Studio/Models/` または [ToyKit 標準アセット](../../../doc/toykit/standard-assets.md) のアニメーション付きモデル（glTF、GLB）を選ぶ。選んだモデルの論理パスを JSON に保存する。
2. **ID**、**Name**、**Role** を設定する。戦闘能力を持たない NPC は **Combat stats** をオフにする。**Animation** で各動作に使うクリップを確認し、**Save** で保存する。
3. 既存キャラクターのモデルだけを変更するには **Character → Open Model...** で **New** と同じ候補から選ぶ。現在のモデルが強調表示され、**Browse...** からファイルも選べる。名前や能力値を維持し、同名のクリップとルートボーンを引き継ぐ。同名のクリップがなければアクションのキー名で検索し、見つからない場合は 0 番を仮に割り当てる。ルートボーンが見つからないときは移動の補正を解除する。保存前に **Animation**、大きさ、当たり判定を確認する。

新しいゲームに導入する場合は [キャラクターの制作と配置](../../../doc/toykit/character-workflow.md) を参照。ゲーム側の初期実装を済ませると、[Scene Editor で NPC と敵を配置](../../../doc/toykit/character-workflow.md#place)できる。

保存した定義をゲームに反映する流れは [OniTaiji のキャラクター読み込みと配置](../../../doc/examples/onitaiji-character-loading.md) を参照。生成 API の使い方は [JSON から敵・NPC を組み立てて配置する](../../../doc/reference/toykit/05-kit-character.md#from-json) で、Cactoroと Noriko の生成関数を例に説明している。

## OniTaiji のプレイヤーを編集する

**Game** で `OniTaiji` を選び、一覧で [Toby](../../../Game/OniTaiji/Studio/Characters/Toby.json) を選択する。ゲームで使うファイル名と ID は `Toby` のままにする。

見た目、ネームボード、本体・攻撃判定、HP、攻撃力、ロックオンの視野角と距離を編集できる。**Role** は Player のままにする。**Animation** で Idle、Run、Jump、Lock-on move、Attack、Hit reaction、Death を割り当てる。基本モーションはゲームでも使用する。魔法、復活、HUD は OniTaiji 固有の処理。**Sensor** の黄色い円は Toby の近距離検知範囲を示す。ゲーム内では **F5** で確認できる。詳しくは [OnitaijiPlayer の組み立て](../../../doc/examples/onitaiji-player.md) を参照。

### Player の状態を編集して試す

Toby は [Player.json](../../../Game/OniTaiji/Studio/StateGraphs/Player.json) を参照する。Behavior Designer で Field と Battle の割り当てを確認する。両方とも C++ で、変更後は再ビルドが必要。

OniTaiji をリンクした環境では、対象を正面に入れて L2+B で剣、L2+Y で火球を試せる。技でロックした場合は技の終了後に Battle に移る。B 単独で解除し、Field に戻る。L2+X は回復。ゲームをリンクしない環境では生成済みの API 一覧を参照し、本編で動作を確認する。[操作と実装の対応](../../examples/onitaiji-player.md)も参照。

### テストを止めて状態を調べる

Player と NPC のステートマシンでは同じ操作を使える。現在・直前・予約中の状態、経過時間、Behavior、遷移理由と履歴を確認できる。Lua の状態では **Lua self** と **Lua log** を開き、ログのコピーや消去ができる。

- **Pause** でゲームの入力、状態遷移、常駐処理、通常の Actor と物理を止める。Player の MP 回復、魔法の待ち時間、相手の AI も止まる。画面操作と Lua の変更監視は続く。
- **Step** は次のフレームで入力を最大 1 回処理し、Agent と常駐処理、通常の Actor を 1/60 秒、物理判定を 1 回進めて停止する。停止中に押して離した入力は蓄積しない。入力は更新前の状態に届き、Force state の切り替えはその後の更新で行われる。
- **Resume** で通常の速度に戻る。**Reload all Lua** はステートの Lua を再読込する。**Auto reload** は約 0.5 秒ごとに変更を確認する。ゲーム側の常駐スクリプトを変更した場合は **Restart** で作り直す。

### 共有 Lua の編集と復旧

1. テスト中に **Lua files** を開く。ファイルごとに、直接割り当てた状態（Script）と、実際に読み込んだ状態（require）が並ぶ。入れ子のモジュールも対象になる。未入場の状態や未実行の分岐でのみ読み込むモジュールは、その読み込みを試みた時点で一覧に加わる。対象は現在テスト中のキャラクターに限られる。
2. **Edit Lua...** の **Script / require** でファイルを選ぶ。保存の影響先に複数の状態があれば全てに反映される。未保存の編集がある間はファイルを切り替えられない。**Save Lua** で保存するか、**Discard** で編集を破棄する。
3. モジュールを保存しても、状態に割り当てた Script と状態別の数値設定は変わらない。現在の状態はすぐに再読み込みする。待機中の状態は次の入場時に読み直す。数値だけを編集すると、その状態だけを再読み込みする。
4. 例えば **Lua v1** と **Failed v2** が表示された場合、現在動いているのは v1 で、ディスクには読み込みに失敗したコードが残る。番号はテスト中の状態ごとの読み込み回数を表し、Restart でリセットされる。ファイルごとの failed load は失敗した読み込みで参照したことを表す。エラー箇所はメッセージで確認する。
5. エディタで原因を修正して保存する。見つからなかったモジュールも選択して新規作成できる。保存内容が実行版と異なる場合は、**実行版をエディタに戻す** で指定した状態のソースを編集欄に取り込める。この操作だけではファイルを書き換えない。内容を確認してから保存する。

操作パネルの未保存表示はキャラクター JSON が対象。初期状態、状態名、Behavior、参照ファイル、遷移先や遷移順の編集は構造変更として表示する。パラメーターや遷移のしきい値だけを変えた場合は設定値の変更として表示する。Lua エディタの未保存表示は編集中のファイルだけが対象になる。

再読み込みに失敗したときは、直前に動作していた Lua の環境と self を保持する。初回の読み込みには戻せる版がない。すでに出力したログ、再生済みの演出、外部への処理は取り消せない。再読み込みに成功した場合は self を初期化し、Agent の経過時間と遷移履歴を維持する。

## 操作パネルとプレビュー

`Application_Settings.json` の `developerMode.enabled` と `developerMode.editorWindow` が両方とも `true` なら、操作パネルは Scene Editor と同じ別ウィンドウに開く。閉じたときはプレビューの **Controls** ボタンで再表示できる。どちらかが無効な場合やウィンドウを作成できない場合は、プレビューの右側に表示する。

- **Animation** でクリップの再生と速度を調整する。**Parameters** で標準の行動が使う数値を編集する。
- プレビューをドラッグすると回転し、ホイールでズームする。**Camera** で高さの調整と視点のリセットができる。
- **Grid** は1単位ごとの地面の目盛り、**Axes** は原点からの正方向を赤（X）、緑（Y）、青（Z）で示す。**Top view** では索敵範囲全体を真上から確認できる。

## Sensor で検知範囲を調整する

**FOV** は正面の視野角、**Distance** は最大距離。**Near distance** 以内では背後も検知する。0 にすると全方向検知が無効になり、Distance を超える値を指定しても最大距離の外は検知しない。**Require LOS** をオンにすると、近距離も含めて壁や地面に遮られた相手を検知しない。ガイドには遮蔽物を反映しない。

## Appearance で描画・足音・ネームボード・ロックオン画像を設定する

**Rendering** の **Toon** で陰影を段階的に描画する。**Outline width** は輪郭用モデルの拡大率で、Toon のオン・オフに関係なく 0〜20% で調整できる。0% で輪郭が消える。細い線は 0.1%、太めの線は 1% を目安に、プレビューを見ながら調整する。

**Sound → Footstep WAV** で `Studio/SE/` または `ToyKit/SE/` 以下の WAV を選ぶと、プレーヤーや NPC が地上を移動している間、キャラクターの位置から繰り返し再生される。歩くテンポに合わせた音源を使う。**Footstep Volume** でキャラクターごとに音量を 0〜100%（初期値 100%）で調整できる。**Preview** で距離減衰なしのループ試聴を開始し、再生中もスライダーで音量を調整できる。**Stop** で試聴を終了する。**None** で無音に戻せる。追加した WAV が見つからないときは **Refresh assets** を押す。

- **Name board** で **Font** を選び、名前・文字サイズ・表示の高さ・色を調整する。名前は **Character** タブと共通。戦闘能力がある場合は **Show HP** で名前の横に HP を表示できる。**Font** を **None** にするとネームボードを非表示にできる。
- **Use Scene Settings** は既定でオン。OniTaiji では各フィールドの **F10 → Environment → Name board** で距離を一括調整する。変更は即時反映され、**Save** で各フィールドの Environment.json に保存する。**Reset** で最後の保存状態に戻せる。シーン設定がない場合とデザイナーの単体プレビューでは距離制限なし。キャラクターごとに指定する場合はチェックを外す。
- **Max Distance** はカメラからネームボードの中心までの表示限界。0 なら常時表示。**Fade Distance** は限界の手前で透明になる幅（最大で表示限界まで）。0 なら即座に切り替わる。例えば 30 と 5 の場合は距離 25 まで通常表示、25〜30 でフェードし、30 以上で消える。
- **Lock-on** で候補の画像を **Candidate**、ロック中の画像を **Locked** に指定する。どちらも **None** で個別に非表示にできる。**Preview** で足元に表示する画像を切り替える。プレビューの選択は保存されない。
- 画像は `Studio/Textures/`、フォントは `Assets/` 以下から選ぶ。フォント（TTF・OTF・TTC）や画像（PNG・JPEG・BMP）を追加したら **Refresh assets** で一覧を更新する。JSON には素材の相対パスを保存する。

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

- Combat stats がオフの NPC には **Idle / Wander / Flee / Chase** の4行が表示される。敵は行動パターンで使用するアクションだけをゲーム内で再生する。
- **Once** は攻撃・被弾・死亡を1回再生し、プレビューでは最終姿勢を保持する。**Loop** はそれ以外の動きを繰り返す。プレビューの再生速度は保存されない。
- **Reset assignments** でモーションだけを読み込み時またはモデル選択時の値に戻せる。**Save** で保存する。

## Parameters で数値を調整する

**Character → Role** で役割を選び、隣の **Parameters** タブを開く。上部に現在の Role と役割ごとの設定が表示される。単一行動の NPC と Enemy は **Standard Behavior** で行動を選ぶ。状態機械を使う場合は v10 で保存する。行動を切り替えても非表示になった項目の値は維持される。

- **Companion** は追従と帰還の距離を設定する。**Combat stats** が必須で、選択時にオンになる。

- **Enemy** は Idle、Wander、Flee から選ぶ。戦闘能力があれば **Start combat** で None、OnSight、OnDamage を指定できる。戦闘能力をオフにすると戦闘開始条件は無効になる。
- **NPC** は Idle、Wander、Flee、Chase、Lua から選ぶ。どの行動でも戦闘には入らない。Chase または Lua のまま NPC 以外に変更すると Idle に戻る。
  - **Idle** はその場で待機する。
  - **Wander** は出現位置を中心に、1〜2秒の待機と2〜3秒の歩行を繰り返す。**Wander radius** で目的地までの半径を指定する。
  - **Flee** は視界に入った対象から逃げる。**Flee and observe** で振り返るまでの時間を調整できる。
  - **Chase** は視界に入った対象を **Chase speed** で追い、**Stop range** 以内で待機する。**Lose distance × Lose multiplier** を超えると追跡をやめる。開始距離は **Sensor** で決める。
- **Player** の壁判定は **Orbit wall collision**（自由移動、既定オン）と **Follow wall collision**（ロックオン、既定オフ）で個別に設定する。
- **Player** は **Lock on** で対象選択を有効にする。**Break distance** は解除距離、**Lost grace (s)** は見失ってから解除するまでの秒数。オフにすると距離と猶予の欄は隠れる。移動とカメラ操作は引き続き使える。
- **None** は外見とアニメーションの確認用。

### Lua で NPC を動かす

1. **Character → Role** を **NPC** にして、**Parameters → Standard Behavior → Routine** で **Lua** を選ぶ。
2. **Script** からゲームの `Assets/Scripts` 以下の Lua ファイルを選ぶ。OniTaiji では [ShyNPC.lua](../../../Game/OniTaiji/Assets/Scripts/ShyNPC.lua) を試せる。新規作成は **New Lua...** で名前を拡張子なしで入力し、**Create & select** を押す。**Template** では対象の手前 2 で止まる **Follow target**、向きだけを変える **Look at target**、空の関数から始める **Empty** を選べる。
3. **Animation** で **Idle** と **Wander** を選び、**Test Character** を押す。**Top view** で目標を動かす。ShyNPC は 3 より近いと後ずさりし、7 より遠いと近づく。
4. **Edit Lua... → Save Lua** で変更をファイルに書き込む。テスト中に同じファイルを保存すると、その場で読み直す。編集中に Ctrl+S（macOS では ⌘S）を押すと、既存ファイルは画面を閉じずに保存できる。

エディタには行番号と色分けしたコードが表示される。入力を止めると Lua の構文を検査し、エラーのある行を示す。**Syntax OK** は編集中のファイルの構文だけを確認した結果で、モジュールの読み込みや関数の実行はテスト時に行う。
5. **Stop test → Save** でキャラクターに選択したパスを保存する。複製するなら **Save As...** を使う。同じファイルを参照するキャラクターには編集内容が共通で反映される。個体ごとの変数は独立している。

スクリプトには `onStart(self)` または `onUpdate(self, dt)` が必要。プレイヤーがいない場面では距離を取得できないので、移動前に確認する。

```lua
function onUpdate(self, dt)
    local distance = self:distanceToTarget()
    if distance and distance > 2 then
        self:lookAtTarget()
        self:playAnimation(self.walkClip)
        self:moveForward(2)
    else
        self:stop()
        self:playAnimation(self.idleClip)
    end
end
```

`self.idleClip` と `self.walkClip` はそれぞれ Idle と Wander のクリップ番号。
本編の標準 NPC はシーンのプレイヤーを対象にする。C++ からは `CreateNPC` の対象引数で指定できる。
キャラクター JSON の `behavior.script` には `Scripts/ShyNPC.lua` のような Assets 相対パスを保存する。
従来のプリセットではこの項目を保存しない。[Lua Behavior の API](../lua-behavior.md) も参照。

### Lua 入門　NPC ごとに動きを変える

**New Lua... → Follow target** で作ったファイルを開くと、冒頭に次の行がある。

```lua
parameters = { speed = 2, stopDistance = 2 }
```

Lua では、名前と値をまとめたものを「テーブル」と呼ぶ。`parameters.speed` で移動速度を取り出せる。
**Lua parameters** で `speed` を 1、`stopDistance` を 4 にして **Test Character → Far** を試そう。
初期設定の半分の速さで近づき、距離 4 で止まる。テスト中に数値を変えると位置を保ったまま Lua が再起動する。

#### 近くに来たときだけ振り向く

**New Lua... → Empty** で作ったファイルの内容を次のコードに置き換える。

```lua
parameters = { noticeDistance = 8 }

function onStart(self)
    self.state = "Idle"
end

function onUpdate(self, dt)
    local distance = self:distanceToTarget()
    if distance and distance < parameters.noticeDistance then
        self:lookAtTarget()
        self.state = "Watching"
    else
        self.state = "Idle"
    end
    self:playAnimation(self.idleClip)
end
```

- `onStart` は開始時、`onUpdate` は更新のたびに呼ばれる。`dt` は前回の更新からの秒数。
- `local` で作った変数はこの関数内で使う。`self.state` は次の更新にも残り、**Lua self** で読める。
- `self:distanceToTarget()` は対象がいないと `nil` を返す。`and` の左側で確認してから距離を比較する。
- **Top view** で対象を左右に動かし、向きが変わる範囲を確認する。`noticeDistance` を 4 にするとどう変わるだろうか。

#### 設定を保存する

**Stop test → Save** で変更した数値がキャラクター JSON の `behavior.parameters` に入る。
同じ Lua を使う別の NPC には影響しない。**Reset Lua parameters** で上書きをすべて取り消せる。
Lua ファイルの初期値を変えると、上書きしていない項目に反映される。別のスクリプトを選ぶと上書きは消える。

編集欄を自動生成するには、ファイルの先頭に `parameters = { 名前 = 数値, ... }` を置く。
空行や `--` の行コメントを前に書いてもよい。名前は英数字とアンダースコアを使い、数字以外で始める。
式や文字列、入れ子の表には未対応。上書きはファイルの読み込み後、`onStart` の直前に適用されるため、
数値は関数の中で読む。削除したキーの上書きは **Undeclared** と表示され、実行時には無視される。

応用例の [ShyNPC.lua](../../../Game/OniTaiji/Assets/Scripts/ShyNPC.lua) では、後退する距離 `escapeDistance` を
追いかけ始める距離 `followDistance` より小さくする。両者の間が立ち止まって見守る範囲になる。
`escapeSpeed` と `followSpeed` でそれぞれの速さを調整できる。

### 状態に入るときと抜けるとき

[Watch.lua](../../../Game/OniTaiji/Assets/Scripts/Watch.lua) を選ぶと、初期化時の `onStart` で訪問回数を 0 にし、`onEnter` で 1 回増やす。
**Lua self** で `visits` を確認できる。状態を抜けると `onExit` が呼ばれる。
現在の Designer は単一行動のため、対象を近づけたり離したりするだけでは再入場しない。
[C++ と JSON で複数状態を組み立てる例](../agent-state-design.md) では、徘徊から見守りに戻るたびに回数が増える。

### NPC の状態を編集する

OniTaiji の NPC を例に、徘徊中に対象が近づいたら振り向く動作を作る。元の NPC を残す場合は **Save As...** を使う。

1. **Parameters** で Routine を Wander にし、**Convert to State Machine... → Convert to v10** を選ぶ。旧版の Studio では v10 を開けない。戦闘開始条件が残っている場合は、不要なことを確認して **Clear combat trigger** で解除する。
2. **Rename** で Default を Roam に変更する。**Initial** が開始状態、**Editing** が編集対象。改名時は開始状態と全遷移の参照も変わる。
3. **Add** で状態を追加し、Watch に改名する。Behavior に `ToyKit.Lua`、Script に [Watch.lua](../../../Game/OniTaiji/Assets/Scripts/Watch.lua) を選ぶ。**New Lua...** と **Edit Lua...** もここで使える。
4. **Add transition** で次の 3 行を作る。From の初期値は編集中の状態。始点と終点を入れ替える場合は一度 From を `*` にしてから To を選ぶ。

| From | To | Condition | 引数 |
|---|---|---|---|
| Roam | Watch | ToyKit.TargetWithin | distance = 6 |
| Watch | Roam | ToyKit.TargetBeyond | distance = 8 |
| Watch | Roam | ToyKit.NoTarget | なし |

5. **Test Character** で対象を近づけ、距離 6 以下で Watch、8 を越えると Roam に戻ることを確認する。保存して開き直すと状態と遷移の順序も復元される。

**Up / Down** で同じ優先度内の判定順を変える。必須条件、全状態共通の `*`、状態別の順に評価する。**Delete** で参照中の状態を削除する際は置換先を選ぶ。自己遷移になる場合は先にその遷移を編集する。

**Duplicate** は状態の設定を複製する。同じ Lua ファイルを参照する状態ではコードの変更を共有し、パラメータの上書きは状態ごとに保存する。Lua ファイルはキャラクターと別に保存される。C++ の登録引数も状態ごとに設定でき、**Shared settings** はキャラクター全体に適用される。

未登録の行動や条件は ID を保持し、テストと保存を止める。v10 では変換時の Role を維持する。遷移がなく、単一行動で表現できる 1 状態だけなら **Return to Single (v9)** で戻せる。状態名は v9 に保存されない。

### 状態遷移をテストする

**Test Character** では、ゲームと同じ Agent が動く。**Live behavior** で現在の状態、直前の状態、滞在秒数、予約先（Pending）、内部の行動、直近の遷移理由を確認できる。**Transition history** は新しい順に最大 64 件を表示する。括弧内は遷移元で過ごした秒数。

| 操作 | 結果 |
|---|---|
| Pause / Resume | C++ と Lua の両方で Agent の更新と遷移判定を停止・再開する。停止中も対象を移動できる。 |
| Step | 一時停止中に Agent を 1/60 秒進める。通常の条件は成立した更新で予約し、次の更新で再確認して切り替える。 |
| Force state | 次の更新で指定状態への切替を試みる。必須条件が優先される。状態は固定されない。 |
| Target present | チェックを外すと対象を隠し、Agent の参照を解除する。再度チェックすると同じ対象を戻す。 |
| Edit Lua / 状態名 | 実行中にコードと数値を編集する。ファイルの保存は共有先にも反映される。数値の変更はその状態だけに適用される。 |
| Reload all Lua | Lua を手動で再読み込みする。実行中の状態は self を作り直し、待機中の状態は次の入場時に読み直す。遷移履歴と滞在時間は維持される。 |
| Auto reload | 一時停止中も約 0.5 秒間隔で Lua と読み込み済みモジュールの外部変更を確認する。 |

上の例で Watch に入ったら **Pause** を押し、**Target present** を外す。**Step** 1 回で Pending に Roam が表示され、もう 1 回で Roam に戻る。履歴の理由は `ToyKit.NoTarget` になる。

実行中の Lua の構文エラーでは、直前に動いていたコードを維持する。初めて入る状態の読み込みに失敗した場合は遷移元にとどまる。エラーを修正してから再度切替を試す。状態の追加や削除、スクリプトの割り当て変更は **Stop test** で戻ってから行う。

### Lua の動作を調べる

**Test Character** で [ShyNPC.lua](../../../Game/OniTaiji/Assets/Scripts/ShyNPC.lua) を選び、**Close** と **Far** を交互に押す。
**Lua self** の `state` が `Backing away`、`Following`、`Watching` に切り替わる。
**Speed** は最後の更新で指定した前進速度で、後退時は負になる。

| 操作 | 結果 |
|---|---|
| Pause / Resume | Lua と通常の Actor、物理の更新を停止・再開する。停止中もターゲットの位置を変えられる。 |
| Step | 一時停止中に `onUpdate(self, 1/60)` を一度呼ぶ。物理判定と通常のアニメーションも同じフレームで進む。 |
| Auto reload | 初期状態はオン。テスト中は一時停止中も約 0.5 秒ごとに本体と読み込んだ `require` 先の変更を確認する。外部エディタで保存すると自動で読み直す。 |
| Reload Lua | NPC とターゲットの位置を保ち、モジュールも読み直す。`self` とローカル変数は初期化され、`onStart` を再実行する。 |
| Restart | NPC を初期位置から作り直す。ターゲットは指定位置のまま。 |
| Clear / Copy / Auto-scroll | ログを消去、クリップボードにコピー、末尾への自動スクロールを切り替える。 |

**Lua self** は `self` に直接設定した文字列・数値・真偽値を表示する。関数内のローカル変数を追いたいときは、
例えば `self.distance = self:distanceToTarget()` を `onUpdate` に追加する。
**Lua log** には `print()` やエラーなど直近 200 件が残る。毎フレーム出力すると履歴がすぐに流れるので、サンプルでは状態が変わったときだけ出力している。

実行中のスクリプトの再読み込みで構文エラーや初期化エラーが出た場合は、変更前の Lua が動き続ける。
保存したファイル自体は元に戻らない。`onUpdate` の実行中にエラーが起きた場合は、その NPC の Lua が停止する。
エラーの行番号と呼び出し履歴を確認し、**Edit Lua... → Save Lua** または **Reload Lua** で再開する。

### 行動別の設定

- **Wander radius** で出現位置の周囲を歩く半径を設定する。Wander のほか、警戒前に徘徊する Enemy の Flee でも表示される。
- **Flee and observe** で逃走速度、見失う距離、停止距離、再逃走距離、逃走・観察時間の幅を設定する。再逃走させる場合は Stop range、Resume distance、Lose distance の順に大きくする。
### 戦闘設定

**Character → Combat stats** がオンのとき、次の見出しをクリックして開閉できる。標準の NPC は戦闘に入らないため、戦闘関連の設定は初期状態で閉じている。

- **Combat stats** で HP、Damage、Knockback を設定する。
- **Targeting** は Enemy と Companion の対象選択と切り替え間隔を設定する。
- 敵と味方の **Despawn on death** は、死亡モーション後に退場するかを指定する。初期値はオン。オフでは倒れた姿のまま残り、衝突判定と行動を停止する。明示的に退場するまで同じ生成枠での再出現はない。
- **Combat stats** の **Damage** の下で **Knockback** をオンにすると、このキャラクターの攻撃が命中したときに相手を押し出す。**Knockback distance** で距離、**Knockback duration (s)** で移動時間を指定する。壁に当たると途中で止まる。オフにしても距離と時間は保存される。
- **Combat** で追跡速度、攻撃開始距離、クールダウン、戦闘終了距離、離脱や横移動の速度・時間・確率を調整する。確率と低HPの境界は0〜1で、0.25は25%を表す。**Attack range** は攻撃開始距離の上限。味方と敵は自分の攻撃判定が相手の本体に届くまで追跡する。**Approach on attack** をオンにすると、**Max approach** の範囲で足りない距離だけ攻撃中に踏み込み、攻撃後に戻る。
- **Reset AI parameters** で行動の数値を読み込み時またはモデル選択時の値に戻す。Routine、Start combat、HP、ダメージ、モーションは維持する。

### Enemy と Companion を状態機械に移行する

1. 元の定義を残す場合は **Save As...** で複製する。**Parameters** で **Combat stats** を有効にし、Enemy は Wander / OnSight、Companion は追従用の Idle / OnSight を使う。Flee や OnDamage など他の組み合わせは v9 のまま利用できる。
2. **Convert to State Machine... → Convert to v10** で下表の構成を作る。OniTaiji の Cactoro と Ninja は変換済み。Enemy と Companion で選べるのは登録された C++ の行動。戦闘中の追跡・攻撃・離脱は **Combat Style** で調整する。
3. テストで標的を出し入れし、Pause と Step で現在の状態と遷移履歴を確認する。変換時の標準構成を保っていれば **Return to Single (v9)** で戻せる。

| 例 | 通常時 | 標的を発見 | 標的を失ったとき |
|---|---|---|---|
| Cactoro | Patrol で巡回 | Battle で戦闘 | Return で出現位置に戻り、AtHome で Patrol を再開 |
| Ninja | Follow で追従 | Battle で戦闘 | Follow に戻る。リーダーから離れすぎた場合も戦闘を中断し、合流まで索敵を休む |

被弾で行動できない間は状態の経過時間も止まる。全状態共通の必須遷移として、From に `*`、Condition に `ToyKit.Defeated`、遷移先に `ToyKit.Inactive` を使う状態（標準名 Dead）を指定する。死亡時は被弾中でもこの遷移を実行する。

### Companion を作成する

1. **Character → Role** で **Companion** を選ぶ。既存の Ninja を **Save As** で複製してもよい。通常時はリーダーに追従し、敵を発見すると戦闘に入る。待機と走行には Idle と Chase のクリップを使う。
2. **Parameters → Companion** で距離を調整する。リーダーとの距離が Follow を超えたら走り、Stop で止まる。戦闘中に Max leader distance を超えたら追跡を中断し、Return distance 以内に戻るまで索敵と反撃を止める。設定範囲は `0 ≤ Stop < Follow ≤ Return < Max ≤ 100`。
3. **Targeting** で新しい敵の選び方を設定する。Nearest は最寄り、LowestHp は残り HP の絶対値が最少の相手を優先する。同じ HP なら近い方を、HP 未設定の相手は最後に選ぶ。現在の相手が有効な間は維持する。**Switch cooldown (s)** は反撃先の変更後に再変更を抑える時間（0〜10 秒）。この設定は動的索敵を使う Enemy にも適用される。
4. **Test Character** で選んだテスト相手がリーダーになる。Top view でリーダーを動かして追従を確認する。**Place enemy in front** で正面に攻撃練習用の敵を置き、戦闘中にリーダーを離して帰還を確認する。**Remove enemy** で敵を除く。
5. **Save** 後、OniTaiji の **F10 → Layout → Refresh Assets → + NPC** から配置し、**Save JSON + restart** で反映する。

### Combat Style

**Combat stats** を有効にした Enemy、Companion、NPC は、**Parameters → Combat → Combat Style** で戦闘中の行動を選べる。戦闘を始める条件は変更しない。OniTaiji の Ninja はゲーム内でこの設定を使う。通常の NPC プレビューは戦闘を行わない。

| スタイル | 攻撃までの待ち時間 | 後退率（通常 / 低 HP） | 低 HP の境界 | 後退 / 観察時間 | 観察後の横移動率 |
|---|---|---|---|---|---|
| Aggressive（攻撃重視） | 0.5 秒 | 15% / 45% | 20% | 0.6 / 0.3 秒 | 25% |
| Balanced（バランス） | 1.0 秒 | 55% / 90% | 40% | 1.5 / 1.0 秒 | 60% |
| Defensive（生存重視） | 1.8 秒 | 85% / 100% | 60% | 2.0 / 1.8 秒 | 80% |
| Custom（個別設定） | 現在値 | 現在値 | 現在値 | 現在値 | 現在値 |

表の値をスライダーで変更すると Custom に切り替わる。攻撃範囲、追跡・後退・横移動の速度、横移動時間はスタイルを変更しても維持する。JSON の `combat.style` がない既存データは Custom として読み込む。プリセット指定時は表の項目にプリセット値を優先するので、JSON でこれらの数値を直接編集するときは `"style": "Custom"` にする。

## Test Character で動作を確認する

### Player

**Player test** でモードを選び **Test Character** を押す。別ウィンドウ表示ではプレビュー側をクリックしてから操作する。保存前の編集内容でテストできる。

| モード | 確認内容 |
|---|---|
| Free | 相手なし。移動、カメラ、ジャンプを確認する |
| Dummy | テスト相手を2体置く。Current なら編集中のモデル。対象切り替え、HP、Hits、攻撃判定を確認する |
| Enemy | テスト相手に Cactoro など Role が Enemy の定義を選ぶ。標準 AI と戦う |

| 動作 | パッド | 既定のキーボード |
|---|---|---|
| 移動 / カメラ | 左 / 右スティック | 矢印 / WASD |
| ジャンプ / 通常攻撃 | A / X | Z / C |
| ロック / 解除 | L2 / B | 左Shift / X |
| 前 / 次の対象 | L1 / R1 | Q / E |

**Combat stats** をオフにすると通常攻撃は無効。**Restart** で初期位置と HP を戻し、**Stop test** で編集に戻る。OniTaiji 固有のボタン割り当てや魔法はゲームで確認する。

### NPC / Enemy

**Wander** は対象を動かさずに待機と歩行の切り替えを確認できる。**Chase** は **Top view** で対象を視界内の停止距離より遠い場所に置く。対象を追い越さず近くで止まるか、追跡終了距離の外へ動かすと待機に戻るかを確認する。

**テスト相手** で相手役のキャラクターを選ぶ。**Current** は編集中の定義を相手役にも使う。操作パネル上部の **Test Character** で、編集中の値をそのまま使って平地に1体を生成する。保存は不要。ピンクの十字がプレイヤー役のターゲット。開始時の位置は原点の前方8で、座標はX・Zともに−48〜48の範囲で変更できる。

単一行動の NPC と Enemy ではテスト中も **Standard Behavior** を変更できる。変更すると再生成し、編集に戻って **Save** すると変更後の行動が保存される。

1. **Top view** で地面をクリックまたはドラッグしてターゲットを動かす。ホイールでズームする。座標スライダーと **Close / In front / Behind / Far** でも動かせる。Top viewを外すとキャラクターを追うカメラになり、ドラッグで回転する。
2. **Live behavior** で現在の行動、センサーの検知、距離を確認する。**Sensor** の黄色い範囲内では、背後から近づいても検知される。
3. 敵の **Damage enemy** は指定した量のダメージを直接与える。OnDamage の反撃、低HPでの行動、死亡を試せる。**Hits** は敵がターゲットにダメージを与えた回数。
4. **Attack** をオンにすると、攻撃開始距離の上限を円、実際の攻撃範囲を箱で表示する。判定が有効な間は箱が明るくなる。攻撃を始めても届かない場合は、Parameters の Attack range と Collider の Attack を見比べる（Stop test で編集に戻る）。
5. **Restart** でターゲットの指定位置を維持したまま両者を再生成する。**Stop test** で編集に戻る。テスト用の位置、HPやヒット数はJSONには保存されない。

## 保存とゲームへの反映

リポジトリのルートから起動すると、Designer はソース側の JSON を直接編集する。リポジトリのルートから起動すれば、ゲームも同じ JSON を読む。実行ファイルのあるディレクトリから起動する場合は、[環境構築](../../../doc/setup/README.md) の `PrepareRun` で変更を反映する。保存確認画面でパスを確認できる。

OniTaiji の通常フィールドと雪原では、保存後に **F10 → Layout → Refresh Assets** で候補を更新する。NPC は **+ NPC**、Companion は **+ Companion**、Enemy は **+ Spawn** から選び、**Save JSON + restart** で[配置を保存](../../../doc/examples/onitaiji-npc.md)する。既存の種類は JSON を更新してシーンを読み直す。テストの相手、カメラ、ガイド、再生状態は保存されない。

## 既存の設定を引き継ぐ

同じモデルの設定を引き継ぐには一覧から元のキャラクターを開き、**Save As** で複製する。新規作成は ToyKit の標準値から始まる。ゲームと Designer が読み込むのは、現行の保存項目を含む JSON v8 のみ。旧形式の自動変換は行わない。
