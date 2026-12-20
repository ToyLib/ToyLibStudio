# ランチャーとビルド対象

[環境構築](README.md) · [起動できないとき](troubleshooting.md)

1. ソースのルートから起動します。「ゲーム」一覧の左端に次回ビルド用のチェック欄が表示されます。
2. `StarRelayRaw`（Star Relay (ToyLib)）にチェックを入れます。制作中は自分の作品の ID を選びます。
3. ランチャーを終了し、次の表のコマンドを順に実行します。Xcode は共有 Scheme で再実行します。
4. 一覧でタイトルを選びます。灰色の「次回追加」のままなら、ビルドした出力先と起動した実行ファイルが同じか確認します。

| 環境 | 再ビルド | 起動 |
|---|---|---|
| Windows | `cmake --build --preset windows-debug-run` | `.\build\Debug\GameApp.exe` |
| macOS・Linux | `cmake --build build --target PrepareRun` | `./build/GameApp` |

## 起動するゲーム

自作ゲームを起動画面に登録するには、`Game/<ID>/Entry.h` を作り、`game_entry::<ID>` 名前空間に起動クラスを指す `Application` と表示名の `DisplayName` を定義し、「ゲーム」一覧で選択してビルドします。フォルダ名の `<ID>` には C++ の識別子を使います。`GameApp --game <ID>` で登録したゲームを直接起動できます。ゲームごとの[仮想解像度](../reference/toylib/01-engine-core.md#ゲームごとの仮想解像度)も `Entry.h` で指定できます。

登録後は [環境構築](README.md) と同じ手順で `PrepareRun` を再ビルドし、実行ファイルのあるディレクトリで起動します。制作ガイドの例では、`--game StarRelayRaw` または `--game SphereDemo` を指定します。

### 今回使う Gear を選ぶ

ゲーム一覧の「今回の起動」で Gear を選びます。タイトル、Enter、GL・VK ボタンのどれで起動しても同じ指定が使われます。一覧に戻ると「作品の既定」に戻ります。次回ビルドのチェック欄や `ActiveGames.txt` には影響しません。

| 選択 | コマンドライン | 動作 |
|---|---|---|
| 作品の既定 | 指定なし | StarRelay は「なし」、OniTaiji と他の作品は Full |
| なし | `--gear none` | 開発用 UI を登録しない。ゲーム内 HUD やポーズメニューは利用可能 |
| Debug | `--gear debug` | F1・F2 と、開発者モードで F3〜F8 を利用可能 |
| Full | `--gear full` | Debug に加え、開発者モードの Studio 管理下の GameApplication で F9・F10 を利用可能 |

StarRelayRaw など GameFlow を持たない ToyLib アプリでは、Full を選んでもシーン編集は登録されず、Debug と同じ機能が使えます。

```sh
./build/GameApp --game StarRelay
./build/GameApp --game StarRelay --gear debug
./build/GameApp --game StarRelay --gear full
./build/GameApp --game OniTaiji --gear none
```

`--gear` は `--game` と組み合わせて使います。`--gear=full` の形式でも指定できます。Designer はゲーム用の指定にかかわらず必要な UI を登録します。AssetBrowser からシーンの Layout.json を編集する場合は、その起動だけ Full になります。開発者モードで編集可能なシーンに限り、フェードイン後に Stage を一度だけ開きます。ファイルがない場合、未登録のシーン、GameFlow.json の対象外、編集不可のときは通常の開始シーンに戻ります。

### 描画 API を選ぶ

ゲーム名の右の **GL**（OpenGL）または **VK**（Vulkan）で、今回だけ描画 API を指定して起動できます。タイトルをクリックするか Enter を押すと、設定の `renderer_backend` を使います。`--game <ID>` で直接起動するときも同じです。ボタンによる選択は設定ファイルに保存されません。

Vulkan 専用作品は **VK** だけを表示し、通常起動・直接起動ともに Vulkan を使います。[Entry.h の指定方法](../reference/toylib/01-engine-core.md#ゲームごとの描画-api)を参照してください。

### 次回のビルド対象を選ぶ

ゲーム一覧のチェック欄は作業ディレクトリから見て `Game/*/Entry.h` または `Sandbox/*/Entry.h` が1件以上ある場合だけ表示されます。リポジトリ直下で `./build/GameApp` を起動すると表示され、`build/` 内で `./GameApp` を起動すると非表示になります。チェックを変更すると、ソース側の `Game/ActiveGames.txt` にフォルダ名が1行ずつ自動保存されます。ランチャーを終了し、IDE または `cmake --build build --target PrepareRun` でビルドしてください。起動中のゲーム一覧は変わりません。ToyLib Studio のツールは常に使えます。

- 初回は全作品が未選択です。灰色の未ビルド作品にもチェックを入れられます。新作も初期状態は未選択です。「全選択」と「全解除」は「ビルド済みのみ表示」で隠れた作品にも適用されます。
- 「次回追加」は再ビルド後に起動できます。「次回除外」は再ビルドまで起動できます。上下キーで起動可能な作品を選び、Enter またはタイトルのクリックで起動します。
- 「全解除」は空ファイルを保存し、ツールだけを残します。ファイルを削除しても全作品が未選択になります。設定は Git 管理外で、同じソースを使うビルド間で共有されます。
- CMake は選択したゲームだけをコンパイル・リンクし、各作品の `Assets` と `Studio` をコピーします。以前コピーしたファイルは削除しません。ソースのルートを作業ディレクトリにしてください。
- 付属の `ToyLibStudio.xcodeproj` では共有 Scheme の `ToyLibStudio` を選んで ⌘R でビルドします。Build の Pre-action が毎回 `Game/ActiveGames.txt` から `cmake/ActiveGames.xcconfig` を生成し、未選択作品の C++ ソースをコンパイル・リンク対象から外します。生成ファイルは Git 管理外です。コマンドラインでも `xcodebuild -project ToyLibStudio.xcodeproj -scheme ToyLibStudio -configuration Debug build` のように Scheme を指定してください。

### Sandbox で試作する

`Sandbox/` はローカルの試作用です。Git で共有するのは `Sandbox/.gitignore` だけです。試作は Git にバックアップされません。

1. ToyGen なら `Sandbox/MyTrial/Entry.h` を作ります。ToyKit の雛形を使う場合は、リポジトリ直下で `cmake -DID=MyTrial -DSANDBOX=ON -P cmake/NewGame.cmake` を実行します。
2. ランチャーの「ゲーム」一覧でオレンジ色の Sandbox 表示がある作品を選び、再ビルドします。選択は `Game/ActiveGames.txt` に共通の ID で保存されます。
3. Git で共有したくなったら、作品フォルダごと `Game/MyTrial/` に移動して再ビルドします。選択状態は維持されます。`Game/`、`Sandbox/`、`tools/Studio/` を通して ID は一意にしてください。

ランチャーは `Entry.h` の場所を基に、ゲーム初期化前に作品の `Assets/` と `Studio/` をマウントします。例えば `Sandbox/MyTrial/Assets/pin.wav` は `GetAssetManager()->GetSoundEffect(toy::Mount::Assets, "pin.wav")` で読み込みます。作品内のコードで `Sandbox/MyTrial/` や `Game/MyTrial/` を直接指定すると、移動したときに参照が切れます。Studio Config と各 Designer からも試作を開けます。

### 作品専用の Compute Shader をビルドする

`Game/<ID>/Shaders/VK/` または `Sandbox/<ID>/Shaders/VK/` に `.comp` を置きます。CMake と Xcode は「ゲーム」一覧で選択した作品について、サブフォルダも含めて `glslc` でコンパイルします。作品内の `Shaders/VK/` をインクルードの検索先に使えます。

例えば `Sandbox/MyTrial/Shaders/VK/sim/Move.comp` は実行ファイルの隣の `ProjectShaders/MyTrial/sim/Move.comp.spv` に出力されます。配布時には `ProjectShaders/` も同梱してください。ここは生成物専用で、選択を外した作品、削除したソース、コンパイルに失敗したソースの古いバイナリはビルド時に削除されます。

ToyGen からは [ComputeShaderPath](../reference/toygen/README.md#作品専用の-compute-shader) で参照できます。

## 起動後の設定

ゲーム内の開発機能はランチャーの **設定 → Application → 開発機能 → 開発者モード (Developer Mode)** で切り替えます。詳しくは [Developer Mode](../reference/toylib/12-engine-developer.md) を参照してください。

既定値は [ToyLib/Settings](../../ToyLib/Settings) にあります。環境ごとの設定は起動画面の「設定」またはリポジトリの `Game/Settings/System/Application_Settings.json` で変更できます。`renderer_backend` に `GL`（OpenGL）または `VK`（Vulkan）を指定します。

実際のウィンドウサイズは **Application → 画面** で設定します。ゲーム UI の[仮想解像度](../reference/toylib/01-engine-core.md#ゲームごとの仮想解像度)は `Game/<ID>/Entry.h` で指定し、変更後に再ビルドしてください。以前の `Renderer_Settings.json` に `screen.virtual_with` と `screen.virtual_height` が残っていても読みません。独自の値を使っていたゲームでは `VirtualWidth` と `VirtualHeight` に移してください。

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
