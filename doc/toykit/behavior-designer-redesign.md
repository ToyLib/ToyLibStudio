# Phase 14.5　Behavior Designer 再設計案

14.5.0〜14.5.6 を実装済み。[プリセットの操作例](designers/character.md#プリセットを試す)を参照。OniTaiji はキャラクター単位の定義へ移行済み。[ロードマップ](behavior-roadmap.md) の Phase 15 までに残りの移行を進める。Player の Lua 移行とは独立に進められる。

## 目標と編集の流れ

初めて使う人が Ninja を開き、Follow を選び、追従距離を調整して結果を試せるようにする。条件を自分で書きたくなった時点で、動いているプリセットからゲーム用 Lua を作れるようにする。NPC・Enemy・Companion・Player で同じ画面を使う。

従来の [Behavior Designer](../../tools/Studio/CharacterDesigner/BehaviorDesigner.h) では States、Transitions、Lua のタブを往復していた。新しい画面では選択した State を編集の起点にする。

~~~text
Ninja  /  Ninja.json                      [差分] [保存] [▶ 下書きを試す]
┌ States ──────────────┬ Follow                              ┐
│ ★ Follow    Preset   │ [● プリセット] [ C++定義 ] [ Lua ]  │
│   Battle    Lua      │ 追従  Follow Leader             ▾   │
│   Dead      C++      │ 使用先  Ninja / Follow              │
│                      │ 追従開始   [4.0] m   ↺              │
│ ＋ State             │ 停止       [2.0] m   ↺              │
│                      │ 移動速度   8 m/s  キャラ設定を開く  │
│ 共通遷移 (*)         │ [ソースを見る] [Luaとして複製]      │
│                      ├ このStateからの遷移 ────────────────┤
│ [全体図]             │ 被弾   → Change Battle              │
│                      │ 敵発見 → Change Battle   [＋遷移]    │
│                      │ 共通  戦闘不能 → Reset Dead          │
└──────────────────────┴──────────────────────────────────────┘
~~~

- 左で追加、複製、改名、初期指定、削除を行う。★ は初期 State。実行中の State は別の印で示す。改名時は遷移参照を更新し、削除時は参照解消先を選ぶ。全体図からも同じ State を選べる。
- 右上の種類を切り替えると候補と説明を表示する。候補を確定するまで元の割り当てを保持する。切替時に失う値と不足 Action を表示する。無関係な同名パラメーターを自動転用しない。
- 下段は折りたたみ可能。Agent の条件、操作、遷移先を編集する。Change は切替、Push は中断、Pop は復帰、Reset は履歴を破棄する。Pop に遷移先は不要。共通遷移は全 State に表示し、編集元は一か所。既存の規則順を保持し、共通行を含む評価順を確認・変更できるようにする。
- プレビューには現在の State、遷移理由、実行 Action、拒否理由を表示。自動遷移と手動イベントを区別する。エラーから該当 State、項目、Lua 行へ戻れるようにする。

## 右ペインの3種類

| 選択 | 一覧と編集内容 | 試せる範囲 |
|---|---|---|
| プリセット | Kit の説明・必要条件・設定フォーム。実装言語を併記。Lua 製は標準ソースを閲覧・複製できる | Kit の Action と必要なプレビュー環境が揃う場合 |
| C++定義 | 登録 ID、提供元、説明、必要 Action、公開パラメーター。実装の編集は開発環境で行う | リンク済み実装のみ。ゲームのカタログしかない場合は設定と検証まで |
| Lua | 既存選択、新規、複製、コード、公開パラメーター、API 参照、構文検査。コード領域を広げられる | ゲーム固有の C++ Action が必要なら Run で確認 |

利用できない候補にも理由を表示する。許可 Action の不足、配置サービスの不足、ゲーム実装が未リンクの3つを区別する。許可リストを無断で広げない。ゲームの実行や動的ロードを Designer 起動の前提にしない。

## 設定の所有者

| 設定場所 | 保存するもの | 例 |
|---|---|---|
| Character Designer | 身体、能力、モーション、センサー、使用可能 Action、グラフ参照 | HP、移動能力、走行クリップ、視野 |
| Behavior Designer の State | 選択した Behavior とその設定の差分 | Follow の開始・停止距離、Wander の半径 |
| Agent の設定 | 複数 State にまたがる判断条件、索敵ポリシー | Ninja の離脱距離と索敵再開距離 |
| StateGraph | 初期 State、各 State、順序付き遷移 | Follow から Battle、全状態から Dead |
| Scene / Layout | 個体の配置と外部参照 | リーダー、巡回経路、出現地点 |

Ninja の例では停止 2 m、開始 4 m、索敵再開 4 m、離脱 20 m。停止 < 開始 ≤ 再開 < 離脱を横断検証する。Follow の調整欄に再開・離脱も参照表示し、設定元へ移動できるようにする。初期実装では Agent 設定の保存先は既存の Character 定義を維持する。同じ値を二か所に保存しない。

## 標準プリセット候補

採用基準はゲーム固有の概念を含まず、用途が名前から想像でき、必要な Action とデータを列挙できること。既存の Action 名と Behavior ID は別の名前空間にする。設定欄は候補であり、実装が値を使える段階でのみ公開する。

| 導入順 | 表示名 / ID末尾 | 調整項目・前提 | 検証例 |
|---|---|---|---|
| 初回 | 待機 Idle | 設定不要。Idle Action を使い、モーションはキャラから取得 | Dino・Orc の Guard |
| 初回 | 自由移動 Wander | 半径、待機・歩行の最短／最長秒数。出現地点基準 | Cactoro。Bunny の間接利用も検証 |
| 初回 | 追従 FollowLeader | 開始・停止距離。リーダーが不在なら待機 | Ninja |
| 初回 | 巡回 Patrol | 配置済み経路を使用。経路がない時は警告と待機。停止時間等は経路サービス対応後 | Master の経路ありのケース |
| 次点 | 注視 WatchTarget | 見えている間だけ向く。対象を失ったら待機 | 会話相手を見続ける NPC |
| 次点 | 帰還 ReturnHome | 出現地点へ移動。到着後の遷移は Agent。速度公開は Action 対応後 | 敵4種の Return |
| 次点 | 逃走 Flee | 安全距離、逃走時間、再逃走距離。対象が必要 | Noriko の汎用部分 |
| 拡張 | 距離維持 KeepDistance | 最短・最長距離。接近と後退の Action が必要 | 遠距離型の敵 |
| 拡張 | 見回し LookAround | 角度、間隔、回転速度。向き指定 Action を追加して検討 | 門番 |
| 拡張 | 地点移動 MoveToPoint | 配置マーカー、到達半径。参照型の設定と到達条件が必要 | イベント NPC |

待機時間後の遷移は Idle と AfterDelay の組み合わせで扱う。死亡時の Inactive は C++ のまま残す。Master の巡回と注視の組み合わせ、Bunny の警戒、MeleeBattle の攻撃判断はゲーム Lua の例として残す。単一のプリセットに合わせるために既存の判断を削らない。

## 14.5.4 での実装判断

- Preset は ToyKit が提供する既製の振る舞いを表す。C++ 版は Idle・Patrol・Inactive、Lua 版は Idle・Patrol・Wander・FollowLeader を提供し、14.5.5 で ReturnHome を追加した。新規グラフは C++ の Idle を使う。C++ のみのグラフは Lua VM を作らずに遷移・実行できる。ビルドから Lua ライブラリを除外する機能は含まない。
- Lua 版の展開・編集は下書きで行い、使用中のものだけを保存する。プリセットから複製した後も parameterSchema で距離や時間の大小関係を検証する。新規ファイル作成に失敗した場合は今回作成したものを撤去し、書き換えた Lua を復元する。
- 既存の Bunny のように先頭行に単純なローカルモジュール読み込みがある場合は、複製時にその本体を埋め込む。任意の動的 require や多段の依存を展開する仕組みは含まない。

## データと実行

- [現行の StateGraph](../../ToyKit/src/KitCharacter/StateGraph.cpp) の implementation は Lua / C++ を維持する。Preset はカタログの提供元から判別する UI 分類。例として State の behavior を ToyKit.Preset.FollowLeader、implementation を Lua、parameters を数値の差分とする。既存の C++ ToyKit.Idle も識別できる。
- Kit の候補配置先は ToyKit/Assets/Behaviors。登録定義と Lua を一組にし、ゲーム側も Studio/Scripts/Behaviors で同名の JSON と Lua を一組にする。両方を同じレジストリに登録し、予約 ID の上書きと重複を拒否する。Kit とゲームを別ルートで検証し、現行のパス制限を緩めない。初回の Kit Lua は単独で複製可能にし、ゲーム固有モジュールに依存させない。
- 登録定義は ID、表示名、説明、必要 Action、必要な対象・サービス、defaults、項目メタデータを持つ。既存の数値型 BehaviorArgs を利用し、項目にラベル、単位、範囲、刻み、説明を付ける。C++ 登録からも同じ情報を生成できるようにする。情報のない既存定義には数値入力を使う。文字列・列挙・参照型は初回対象外。
- 値は State の上書き、定義の defaults の順で解決し、Lua は ctx:param で取得する。リセットは上書きを削除する。キャラクター特性・観測値は ctx:trait で読む。Ninja の現行 FollowLeader.lua は距離を trait から読むため移行時に既存値を転記し、実行側と保存側を同時に切り替える。既存の個別 Lua の trait 参照は監査する。
- 保存・プレビュー・Run が同じ検証を使う。欠落 ID、未知キー、非有限値、範囲違反、大小関係、必要 Action を検査。移行中の旧共有定義は全参照元を検証する。経路の有無など配置時しか確定しない項目は別途診断する。

## 所有と保存

- 1キャラクター定義につき1グラフ。1つの独自 Behavior は1つの Lua ファイルで完結し、別の Behavior を require しない。同じキャラクターの複数個体は同じ定義を使う。再利用する処理は C++ Action / API に切り出す。
- Kit 標準 Lua だけは閲覧専用の原本を参照する。設定の変更先はキャラクターの State。独自化は登録定義・スクリプト・設定をゲーム側にコピーする。複製後は Kit の更新を自動反映しない。C++ 登録の実装も共有可能。
- 14.5.3 までは既存の共有データを読める状態を保ち、共有中の警告を残す。14.5.4 でキャラ複製・新規作成・割り当て時に専用の定義を生成し、別キャラ所有の Lua はコピーで導入する。14.5.5 で Guard を Dino / Orc に、MeleeBattle と Talk を各キャラに分け、Skittish から Wander への依存を解消した。共有管理画面は作らない。
- 切替時に未保存の内容を失わない。保存前に外部変更を確認し、途中失敗時は元の参照を復元する。Kit 原本と他キャラは変更しない。

## 実装フェーズと完了条件

各段階を独立したコミットとテストで区切る。14.5.0〜3 でプリセットを選び試すところまで、14.5.4〜6 で専用化と既存ゲームへの適用まで進める。

| Phase | 実装範囲 | 完了条件 |
|---|---|---|
| 14.5.0 現状固定 | 既存2作品の読み書き、参照関係、遷移順、Ninja の距離境界をテスト化 | 無編集の再保存で意味が変わらず、移行前と比較できる |
| 14.5.1 登録と解決 | 共通項目情報、Kit ルート、生成 API、最小の Idle。CMake・Xcode のリソース配置も対応 | Designer と Run が同じ ID を解決し、重複とルート外参照を拒否。既存 Lua・C++ も動く |
| 14.5.2 画面の骨格 | 左の State 一覧、右の3種類と設定、共通遷移、全体図。既存 Lua 編集と API 参照を移設 | Ninja の3状態を選択して編集でき、切替で未保存コードや規則順を失わない |
| 14.5.3 初回プリセット | Wander、FollowLeader、Patrol、数値フォーム、配置依存の診断。試験用定義で動作確認 | コードを書かず4種を試せる。経路なし、リーダー消失、復帰、範囲違反を検証 |
| 14.5.4 独立した編集 | キャラごとのグラフ・Lua 複製、プリセット展開、一括保存・破棄、下書きプレビュー | Orc だけの編集が Dino に波及せず、失敗時に元の参照を復元。Kit 原本が不変 |
| 14.5.5 ゲーム適用 | Guard の Idle、Ninja の Follow、Cactoro の Wander を順に比較移行。次点候補を評価 | Bunny の require を壊さず、Ninja の合流・再戦、Master の会話後の巡回を再現。不要な旧ファイルのみ整理 |
| 14.5.6 統合検証 | 両作品の保存・再起動・切替、CMake・Xcode、CTest、GL・Vulkan、操作手引き | クリーンな起動で Kit Lua が解決し、ゲーム固有 C++ は未リンク時に理由を表示。Phase 15 に依存一覧を渡せる |

## 14.5.5 適用結果

[OniTaiji の対応表](../examples/onitaiji-npc.md) の7キャラクターと Toby はそれぞれ専用の StateGraph を持つ。ゲーム側の Lua は各 State 専用の10本。旧形式のテストで使う Watch.lua と ShyNPC.lua は残した。

- Dino と Orc は旧 Guard と同じく毎フレーム待機を要求する Lua 版 Idle。Cactoro の Wander は半径 4 m、待機 1〜2 秒、移動 2〜3 秒。Ninja は Follow 側で追従開始 4 m と停止 2 m、Character 側で合流 4 m と離脱 20 m を設定する。
- 次点候補から ReturnHome を採用した。敵4種の帰還処理は同じ Action だけを要求するため。到着後の遷移先は各グラフで指定する。
- WatchTarget は Master の経路優先と注視の切替、Flee は Noriko の振り返りや Bunny の警戒・帰還を単独では表現できないため保留。各キャラクターの Roam を独立した Lua として維持する。

## 14.5.6 統合検証

macOS の Debug 構成で、独立した CMake ビルド先と Xcode の DerivedData を使って確認した。CTest は 36 件。OpenGL・Vulkan とも GameplaySmoke、StarRelaySmoke、キャラクターの保存と再起動を確認した。OpenGL テストは垂直同期を無効にする。通常の Studio 設定には影響しない。

[保存テスト](../../tests/Smoke/CharacterWorkflow.cpp) は一時コピー上で両作品の Master から同名の TrialPreset を作成する。Kit の Idle と、Wander を複製した専用 Lua を使う。半径は OniTaiji が 5 m、StarRelay が 9 m。別プロセスで開き直し、OniTaiji → StarRelay → OniTaiji の順で実行中の Lua の作品名と半径を検査する。元の両作品のキャラクター、グラフ、登録定義、Lua は変更しない。

### 再実行

リポジトリ直下から両作品を含む通常構成で実行する。描画テストにはウィンドウを作成できる環境が必要。以下は単一構成のビルド例。複数構成の場合は実行ファイルのある Debug 等のフォルダを指定する。

~~~sh
cmake -S . -B build/phase1456 -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON -DTOY_ENABLE_OPENGL=ON
cmake --build build/phase1456 --parallel 8
cmake --build build/phase1456 --target GameplaySmoke StarRelaySmoke --parallel 8
ctest --test-dir build/phase1456 --output-on-failure
for backend in GL VK; do
    (cd build/phase1456 && ./GameplaySmoke "$backend" && ./StarRelaySmoke "$backend")
    python3 tests/Smoke/character_workflow.py build/phase1456/GameplaySmoke "$backend"
done
~~~

### Phase 15 に渡す一覧

[behavior_inventory.py](../../tools/Scripts/behavior_inventory.py) は Lua を実行せず、v12 の直接参照を JSON に書き出す。Python が利用可能なら CTest の BehaviorInventory でもビルド直下に behavior-dependencies.json を生成する。

~~~sh
python3 tools/Scripts/behavior_inventory.py --package build/phase1456 --output build/phase1456/behavior-dependencies.json
python3 tools/Scripts/behavior_inventory.py --game OniTaiji
~~~

- graphs は State ごとの実装、必要 Action、Lua 宣言・スクリプト、グラフの使用者、遷移条件を記録する。OniTaiji は8キャラ・8グラフ、StarRelay は2キャラ・3グラフ。未割り当ての ReceptionistPatrol も含む。
- registeredOutsideAssignedGraphs は割り当て済みグラフから直接使われない登録済み Lua。現状のレジストリは登録時に各スクリプトの存在を検査する。scriptsWithoutDeclaration は登録定義を持たない Lua で、旧形式のテスト用ファイルも含む。
- --package は指定した出力先とソースのキャラクター、グラフ、登録定義、Lua、生成 API を比較する。追加・欠落・内容の不一致があれば失敗する。古いビルド先で差分が出たら、新しいビルド先で再確認する。
- ゲーム別の絞り込みには下記の配布対象一覧を使う。

### Phase 15.0 Lua 依存診断

Python 3 と BUILD_TESTING=ON の CMake ビルドで利用する。下記は単一構成の例。

~~~sh
cmake --build build/phase1456 --target LuaActionScan
ctest --test-dir build/phase1456 -R 'BehaviorInventory|BehaviorAuditFailures' --output-on-failure
python3 tools/Scripts/behavior_inventory.py --game StarRelay --scanner build/phase1456/LuaActionScan --output build/phase1456/starrelay-audit.json
~~~

`--scanner` を指定すると、Designer と同じ ScanActions が登録済みのゲーム Lua と Kit プリセットを読み取る。対象には未割り当ての宣言も含む。C++ と同名の Lua は CharacterAPI.json の Behavior から必要 Action を引き継ぐ。カタログは事前にゲームのビルドで更新しておく。スクリプトは実行せず、宣言や原本も修正しない。省略時は従来の一覧生成だけを行う。

各ゲームの `diagnostics` と標準エラー出力に、Lua と宣言のパス、Behavior、グラフと State の ID が出る。参照元がない場合はグラフと State が null になる。役割はグラフを使用するキャラクターごとに検査する。

- `error` があれば終了コード 1。宣言にない呼び出し、使われなくなった宣言、未登録 Action、Player 専用 Action の誤用を確認する。JSON の装備一覧は宣言に基づくため、診断を解消してから配布に使う。
- `review` だけなら終了コード 0。動的な呼び出しは行番号と `-- @action` 注釈の有無を表示する。動的指定があるファイルでは未使用に見える宣言も要確認とする。計算結果や require 先のコードは解析しない。

### Phase 15.1 配布対象一覧

[behavior_distribution.py](../../tools/Scripts/behavior_distribution.py) は選択したゲームの Behavior 関連ファイルを読み取り専用で調べる。CMake の BUILD_TESTING=ON と Python 3 が必要。ゲームをビルドしてカタログを更新しておく。

~~~sh
cmake --build build/phase1456 --target LuaActionScan
ctest --test-dir build/phase1456 -R BehaviorDistribution --output-on-failure
python3 -B tools/Scripts/behavior_distribution.py --game StarRelay --scanner build/phase1456/LuaActionScan --package /path/to/StarRelay
~~~

CTest はビルド直下に StarRelay-behavior-manifest.json と OniTaiji-behavior-manifest.json を生成する。手動実行は --package を省くと原本だけを検査し、--output で JSON の保存先を指定できる。終了コード 0 かつ complete が true の一覧を使う。

- files は配布ルートからの相対パスと SHA-256。標準フォルダ内の Character（サブフォルダを含む）、全 StateGraph、Lua 宣言、原本、Kit プリセット、必要なモジュールを含む。登録時に読む未割り当ての宣言や C++ と切り替え可能な Lua も残す。Phase 16.6 以降、CharacterAPI.json は配布前の依存監査だけで使う。補完用 BehaviorAPI.lua とともに配布対象から外し、Generated 内の混入を検出する。
- modules は直接・間接の require の参照元、行、解決先を記録する。LuaEngine と同じく同じディレクトリの英数字と下線からなる 1〜128 文字の名前に .lua を付ける。excludedScripts は宣言と require のどちらからも参照されないゲーム側 Lua。
- diagnostics には Phase 15.0 の診断も含む。直接の require 呼び出しを静的に調べるため、条件分岐の到達性は区別しない。計算式やエスケープ付きの名前、別名への代入は未解決として扱う。未解決、無効な名前、欠落、循環はエラーになる。環境テーブル経由の間接呼び出しには対応しない。
- --package は Game/*/Studio/Scripts/Behaviors、Game/*/Studio の Characters・StateGraphs・Generated、ToyKit/Assets/Behaviors 内の欠落、内容差、余分なファイル、リンクを検査する。別ゲームの混入も検出する。複数ゲームを含む通常の開発ビルドは従来の behavior_inventory.py --package で確認する。

この一覧の範囲は Behavior 関連の素材。実行ファイル、モデル、シーン、音声などを含めた出力と単体起動は Phase 15.2 で確認する。

### Phase 15.2 単体配布

CMake と Python 3.9 以上を使う。以下は単一構成の Release ビルド例。通常のゲームビルドでは配布先を更新しない。

~~~sh
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release
cmake --build build/release --target PackageStarRelay PackageOniTaiji -j 8
build/release/standalone/StarRelay/StarRelay
build/release/standalone/OniTaiji/OniTaiji
~~~

各ターゲットは選択したゲームの Entry.h から直接起動する。ビルド先の standalone/<ゲーム名> フォルダを丸ごと移動できる。実行時の基準は実行ファイルの場所。OpenGL が有効なら GL、Vulkan 専用構成なら VK で起動する。developerMode と editorWindow は配布先の設定だけで無効にする。

[配布スクリプト](../../tools/Scripts/package_game.py) は Phase 15.1 の一覧を検査し、選択ゲームの Assets と Studio、Kit 共通素材、設定、シェーダーを作業用フォルダに集める。Behavior 関連のファイルは一覧のパスとハッシュを照合する。シーン用の Captures はゲームと Kit の両方が必要。キャラクターの作成用ひな形、補完用 Lua、バックアップは含めない。

再出力時は同じゲームの .toy-distribution がある出力先をフォルダごと置き換える。手動で追加したファイルも消えるため、保存データや編集原本は置かない。別のゲームや識別ファイルがない空でないフォルダは上書きしない。

macOS では Homebrew からリンクした動的ライブラリを lib に集め、参照を相対化してアドホック署名する。確認範囲は Apple Silicon のローカル実行。公開配布向けの署名、公証、ライセンス表記の確認は別途必要。Windows と Linux の外部ライブラリの同梱は未対応。Vulkan 実行には対応ドライバーが必要。

#### 配布検証

~~~sh
cmake -S . -B build/release -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/release --target StandaloneSmoke -j 8
ctest --test-dir build/release -R StandaloneResources --output-on-failure
~~~

StandaloneResources は画面なしで素材の選定、再出力、既存フォルダの保護を検証する。StandaloneSmoke は実ウィンドウを使用し、両ゲームを再出力して一時ディレクトリに複製する。専用実行ファイルを --smoke で起動して終了を確認し、同じ素材で StarRelaySmoke と GameplaySmoke を実行する。macOS では sandbox-exec でリポジトリの読み取りを禁止し、専用実行ファイルでは /opt/homebrew の読み取りも禁止する。

## Phase 16.3　Inspector・Graph・Code の切り替え

Behavior Designer のウィンドウは一つのまま、作業内容に応じて中央の表示を切り替える。起動時は Inspector。保存対象はすべてのモードで同じ StateGraph と使用中の Lua 下書き。表示モードやスクロール位置をゲームデータに保存しない。

| 段階 | 表示と操作 | 確認すること |
|---|---|---|
| 16.3.1 | 共通のモード切替と Save、Reload、Play。Inspector は左に States、右に State parameters、Behavior、Transitions。Graph はノードと選択状態の遷移編集に領域を使う | 状態選択と下書きを共有し、Graph から離れたら接続途中の操作だけを取り消す。狭い幅では上下に並べる |
| 16.3.2 | 編集可能な Lua で Code を選ぶか、Inspector の拡大ボタンで集中編集。状態・ファイル名と構文診断、行と列を表示。API Reference とステートの値は必要なときだけ右に表示 | 同一スクリプトの拡大・復帰で入力位置、スクロールと Undo を保持。Back / Esc で Inspector へ戻る。ポップアップ操作を優先し、Esc で本文を巻き戻さない |
| 16.3.3 | 操作説明と回帰テストを更新 | 状態選択、接続、Lua 下書きと履歴、エラー表示、保存・再読込、プレビューを検証する |

C++ と配布プリセットは Code の対象外。標準 Lua は Inspector の読み取り専用表示か Convert to Lua を使う。Code からも同じ Play を開始でき、Stop 後は元の編集画面を使う。別スクリプトを開く場合と明示的な Reload では編集履歴を初期化する。

## Phase 16.4　能力・判断・行動の編集場所を分ける

同じ値を二つの画面で編集させない。Character は個体の性能、Agent はステートをまたぐ対象選択、State はその場面での行動方針を所有する。

|段階|変更と完了条件|
|---|---|
|16.4.1|Character Designer の Parameters を Attributes に改名。JSON・C++ タブ、コピー、生成器と専用テストを削除。通常の JSON 保存・読込、C++ Behavior 登録は維持する。|
|16.4.2|Character に HP、Damage、攻撃判定、Knockback、死亡処理、Player 操作を残す。StateGraph の agent に対象選択方針、切替間隔、検知距離を置く。Battle に追跡・攻撃開始・踏み込み・離脱・横移動・戦闘終了、Flee に逃走の速度・距離・時間を置く。Follow の移動速度も戦闘から独立させる。|
|16.4.3|Inspector の States の上に Agent の編集入口を置く。Battle と Flee は Behavior から独立した標準の State parameters として選択し、C++ と Lua は解決済みの同じ値を使う。Action とセンサーも遷移時に設定を切り替える。|
|16.4.4|既存のゲームデータと Lua を一括移行。旧設定を読む代替経路は残さず、旧形式の誤読を防ぐ。保存と再読込、範囲エラー、プレビューとゲームの移動・戦闘を確認し、操作説明を更新する。|

検知距離と戦闘終了距離は独立させ、移行時は従来の終了距離をそれぞれの初期値にする。実行時に変化する HP 比率、実際の間合いなどは観測値として扱う。Graph と Code は Inspector と同じ下書きを参照し、Agent と State の変更を Behavior Designer の Save でまとめて保存する。
