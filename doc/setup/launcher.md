# ランチャーとビルド対象

[環境構築](README.md) · [起動できないとき](troubleshooting.md)

1. ソースのルートから起動します。「ゲーム」一覧の左端に次回ビルド用のチェック欄が表示されます。
2. `StarRelayRaw`（Star Relay (ToyLib)）にチェックを入れます。制作中は自分の作品の ID を選びます。
3. ランチャーを終了し、次の表のコマンドを順に実行します。Xcode は共有 Scheme で再実行します。
4. 一覧でタイトルを選びます。灰色の「次回追加」のままなら、ビルドした出力先と起動した実行ファイルが同じか確認します。

| 環境 | 再ビルド | 起動 |
|---|---|---|
| Windows | `.\tools\Scripts\build-windows.cmd` | `.\build\ninja\Debug\GameApp.exe` |
| macOS・Linux | `cmake --build --preset debug-run` | `./build/ninja-debug/GameApp` |

制作アプリは左ペインの **ToyKit Gear** から選びます。**Gear Config** を直接起動するには、上の起動コマンドに `--game GearConfig` を付けます。

## 起動するゲーム

自作ゲームを起動画面に登録するには、`Game/<ID>/Entry.h` を作り、`game_entry::<ID>` 名前空間に起動クラスを指す `Application` と表示名の `DisplayName` を定義し、「ゲーム」一覧で選択してビルドします。フォルダ名の `<ID>` には C++ の識別子を使います。`GameApp --game <ID>` で登録したゲームを直接起動できます。ゲームごとの[仮想解像度](../reference/toylib/01-engine-core.md#ゲームごとの仮想解像度)も `Entry.h` で指定できます。

登録後は [環境構築](README.md) と同じ手順で `PrepareRun` を再ビルドし、実行ファイルのあるディレクトリで起動します。制作ガイドの例では、`--game StarRelayRaw` または `--game SphereDemo` を指定します。

### 作品ごとの開発機能

一覧と `--game` は同じ構成で起動します。次回ビルドのチェック欄は作品の選択に使います。

[ランチャー](../../Studio/Launcher/Launcher.cpp) が全作品に GearDebug を登録します。開発者モードでは F3 でパフォーマンス表示、F4 で詳細モニターを切り替えられます。ゲーム側で Gear や ImGui を参照する必要はありません。

- StarRelay は Kit 単体で動作し、シーン編集は無効です。
- [StarRelayGear](../../Game/StarRelayGear/README.md) と OniTaiji は GearDebug と GearEditor を使います。開発者モードで F3〜F8 とシーン編集の F9・F10 を使えます。
- CoolClock、StarRelayRaw など GameFlow のない ToyLib 作品はデバッグ表示のみ使えます。

[登録コードの生成](../../cmake/GenerateGameFactories.cmake)で `Entry.h` ごとに初期化処理を決めます。Kit 単体の作品は `Entry.h` の先頭付近に `// @project ToyKit` を1行で記載します。ToyGen 専用作品は `// @project ToyGen` を使います。指定のない作品のシーン編集は [Studio 側](../../Studio/Launcher/SceneSetup.h) で登録します。

KitGear のデータを使う作品は [OniTaiji の Entry.h](../../Game/OniTaiji/Entry.h) のように、作品の名前空間で `inline constexpr auto& ProjectMount = game_entry::ProjectData::Mount;` を宣言します。同じ `ProjectMount` を `GameApplication` の第3引数に渡します。省略時は `ProjectPaths::Mount` が使われます。

一覧の **Gear** はこの登録を示します。ToyKit 単体の作品には **ToyKit**、ToyGen の作品には **ToyGen** が表示されます。古い KitGear フォルダが残っていても表示は変わりません。Sandbox の作品にも同じ登録が適用されます。

AssetBrowser からシーンの Layout.json を開くと、編集機能のある作品では開発者モードでフェードイン後に Stage を一度だけ開きます。ファイルがない場合、未登録のシーン、GameFlow.json の対象外、編集不可のときは通常の開始シーンに戻ります。

### 描画 API を選ぶ

ゲーム名の右の **GL**（OpenGL）または **VK**（Vulkan）で、今回だけ描画 API を指定して起動できます。タイトルをクリックするか Enter を押すと、設定の `renderer_backend` を使います。`--game <ID>` で直接起動するときも同じです。ボタンによる選択は設定ファイルに保存されません。

Vulkan 専用作品は **VK** だけを表示し、通常起動・直接起動ともに Vulkan を使います。[Entry.h の指定方法](../reference/toylib/01-engine-core.md#ゲームごとの描画-api)を参照してください。

### 次回のビルド対象を選ぶ

ゲーム一覧のチェック欄は作業ディレクトリから見て `Game/*/Entry.h` または `Sandbox/*/Entry.h` が1件以上ある場合だけ表示されます。リポジトリ直下で `./build/ninja-debug/GameApp` を起動すると表示され、`build/ninja-debug/` 内で `./GameApp` を起動すると非表示になります。チェックを変更すると、ソース側の `Game/ActiveGames.txt` にフォルダ名が1行ずつ自動保存されます。ランチャーを終了し、IDE または `cmake --build --preset debug-run` でビルドしてください。起動中のゲーム一覧は変わりません。左ペインの **ToyKit Gear** にあるツールは常に使えます。

- 初回は全作品が未選択です。灰色の未ビルド作品にもチェックを入れられます。新作も初期状態は未選択です。「全選択」と「全解除」は「ビルド済みのみ表示」で隠れた作品にも適用されます。
- 「次回追加」は再ビルド後に起動できます。「次回除外」は再ビルドまで起動できます。上下キーで起動可能な作品を選び、Enter またはタイトルのクリックで起動します。
- 「全解除」は空ファイルを保存し、ツールだけを残します。ファイルを削除しても全作品が未選択になります。設定は Git 管理外で、同じソースを使うビルド間で共有されます。
- CMake は選択したゲームだけをコンパイル・リンクし、各作品の `Assets` と `KitGear` をコピーします。以前コピーしたファイルは削除しません。ソースのルートを作業ディレクトリにしてください。
- 付属の `ToyLibStudio.xcodeproj` では共有 Scheme の `ToyLibStudio` を選んで ⌘R でビルドします。Build の Pre-action が毎回 `Game/ActiveGames.txt` から `cmake/ActiveGames.xcconfig` を生成し、未選択作品の C++ ソースをコンパイル・リンク対象から外します。生成ファイルは Git 管理外です。コマンドラインでも `xcodebuild -project ToyLibStudio.xcodeproj -scheme ToyLibStudio -configuration Debug build` のように Scheme を指定してください。

### Sandbox で試作する

`Sandbox/` はローカルの試作用です。Git で共有するのは `Sandbox/.gitignore` だけです。試作は Git にバックアップされません。

1. ToyGen なら `Sandbox/MyTrial/Entry.h` を作ります。ToyKit の雛形を使う場合は、リポジトリ直下で `cmake -DID=MyTrial -DSANDBOX=ON -P cmake/NewGame.cmake` を実行します。
2. ランチャーの「ゲーム」一覧でオレンジ色の Sandbox 表示がある作品を選び、再ビルドします。選択は `Game/ActiveGames.txt` に共通の ID で保存されます。
3. Git で共有したくなったら、作品フォルダごと `Game/MyTrial/` に移動して再ビルドします。選択状態は維持されます。`Game/`、`Sandbox/`、`ToyKitGear/Apps/` を通して ID は一意にしてください。

ランチャーは `Entry.h` の場所を基に、ゲーム初期化前に作品の `Assets/` と `KitGear/` をマウントします。例えば `Sandbox/MyTrial/Assets/pin.wav` は `GetAssetManager()->GetSoundEffect(toy::Mount::Assets, "pin.wav")` で読み込みます。作品内のコードで `Sandbox/MyTrial/` や `Game/MyTrial/` を直接指定すると、移動したときに参照が切れます。Gear Config と各 Designer からも試作を開けます。

### 作品専用の Compute Shader をビルドする

`Game/<ID>/Shaders/VK/` または `Sandbox/<ID>/Shaders/VK/` に `.comp` を置きます。CMake と Xcode は「ゲーム」一覧で選択した作品について、サブフォルダも含めて `glslc` でコンパイルします。作品内の `Shaders/VK/` をインクルードの検索先に使えます。

例えば `Sandbox/MyTrial/Shaders/VK/sim/Move.comp` は実行ファイルの隣の `ProjectShaders/MyTrial/sim/Move.comp.spv` に出力されます。配布時には `ProjectShaders/` も同梱してください。ここは生成物専用で、選択を外した作品、削除したソース、コンパイルに失敗したソースの古いバイナリはビルド時に削除されます。

ToyGen からは [ComputeShaderPath](../reference/toygen/README.md#作品専用の-compute-shader) で参照できます。

## 起動後の設定

**設定 → アプリケーション → 開発機能 → ツールのテーマ** で「ダーク」（既定）か「ライト」を選んで保存します。ランチャーと ToyLua には保存後すぐに、シーンエディタや各デザイナーには次回起動時に反映されます。ゲームの画面や HUD の配色は変わりません。設定ファイルでは `developerMode.theme` に `"dark"` または `"light"` を指定します。

ゲーム内の開発機能はランチャーの **設定 → Application → 開発機能 → 開発者モード (Developer Mode)** で切り替えます。詳しくは [Developer Mode](../reference/toylib/12-engine-developer.md) を参照してください。

既定値は [ToyLib/Settings](../../ToyLib/Settings) にあります。環境ごとの設定は起動画面の「設定」またはリポジトリの `Game/Settings/System/Application_Settings.json` で変更できます。`renderer_backend` に `GL`（OpenGL）または `VK`（Vulkan）を指定します。

実際のウィンドウサイズは **Application → 画面** で設定します。ゲーム UI の[仮想解像度](../reference/toylib/01-engine-core.md#ゲームごとの仮想解像度)は `Game/<ID>/Entry.h` で指定し、変更後に再ビルドしてください。以前の `Renderer_Settings.json` に `screen.virtual_with` と `screen.virtual_height` が残っていても読みません。独自の値を使っていたゲームでは `VirtualWidth` と `VirtualHeight` に移してください。

### 入力の割り当て

「決定・キャンセル」でキーボードとパッドを個別に設定します。既定の決定は **East（右）** と Z、キャンセルは **South（下）** と X または Esc です。左でキャンセルしたい場合は、キャンセルのパッド欄を West に変更します。

「ボタン表記」はゲームとプレビューに表示する記号だけを変更します。自動では接続したパッドの印字を使います。既定の決定位置は、Nintendo 表記なら A、Xbox 表記なら B、Sony 表記なら ○ と表示されます。表記を変えても操作位置は変わりません。

設定ファイルの `buttonLayout` は `Auto`、`Nintendo`、`Xbox`、`Sony` から選びます。`buttons` の `Confirm` と `Cancel` にそれぞれ `keyboard` と `gamepad` を指定します。以前の個人設定を移す場合は、`buttons` のキーと `gamepad` 配列内の A、B、X、Y を順に South、East、West、North へ変更してください。キーボードの文字はそのままです。

**設定 → 入力** で、変更したいキーやボタンをクリックし、新しいキーやパッドのボタンを押します。一覧からも選べます。Esc は入力待ちを取り消すため、Escape 自体の登録には一覧を使います。

- **＋** で別の割り当てを追加し、**×** でその割り当てだけを解除します。最後のキーを外すと未割り当てになります。
- **!** は複数の操作が同じ入力を使う印です。カーソルを合わせると重複先が分かります。そのまま保存することもできます。
- 左右スティックとトリガーのアナログ入力は固定です。ボタンやキーを追加できます。実機のスティックを倒している間は、そのスティックのキー入力より実機が優先されます。
- 上部の図で未保存の設定を試せます。既定では矢印キーで左スティック、WASD で右スティック、IJKL で十字キーが反応します。左 Ctrl は L3、右 Ctrl は R3 に対応します。**元に戻す** で保存時の状態に戻せます。

### ランチャーを起動せずに設定を変更する

Python 3.8 以降と Tkinter があれば、ゲームをビルドできない状態でも [Settings Editor](../../tools/Scripts/settings_editor.py) を使えます。リポジトリのルートで実行します。

```sh
python3 tools/Scripts/settings_editor.py
```

**Application** で描画 API、画面、音量、開発者モードなどを、**Renderer** で描画の詳細を、**InputConfig** でキーやゲームパッドの割り当てを変更します。各タブで **保存** を押すと、画面に表示された `Game/Settings/System` 配下のファイルに書き込みます。**デフォルトを表示** だけでは保存されません。

ビルド先の設定を直接変更する場合は、次のように `ToyLib` と `Game` がある実行ディレクトリを指定します。リソースを再コピーするとビルド先の変更が上書きされる場合があります。

```sh
python3 tools/Scripts/settings_editor.py --root build
```
