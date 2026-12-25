# 制作アプリをゲームと並行して使う

## 初回の準備とツール更新

VSCode で OS に合う CMake Configure タスクを実行し、`Build GearTools` を実行する。
端末からはリポジトリ直下で次を実行する。

```sh
cmake -S . -B build -DTOY_DEVELOPMENT_MODE=ON -DCMAKE_BUILD_TYPE=Debug
cmake --build build --config Debug --target GearTools --parallel 8
cmake --build build --config Debug --target GameApp --parallel 8
```

3 アプリの配置先は `Tools/`。macOS は .app、Windows は .exe、Linux は拡張子なし。
単体更新は GearTools の代わりに GameFlowDesigner、AssetDesigner、AssetBrowser のいずれかを指定する。
Debug と Release は最後に正常に配置したものが使われる。`tools/Scripts` には追跡対象の
開発スクリプトがある。大文字小文字を区別しない環境では Tools 全体を削除しない。

## 日常の起動

- VSCode の `Open Gear workspace` で 3 アプリを開く。単体起動は Open と各アプリ名のタスクを使う。
  F5 では GameApp または対象アプリのデバッグ構成を選ぶ。
- Mac では既存の `ToyLibStudio.xcodeproj` を開き、ToyLibStudio Scheme を ⌘R で実行できる。
  制作アプリの更新は VSCode / CMake 側で行う。Finder からは Tools 内の .app を直接開ける。
- 開発用 Launcher のビルド時に Tools の更新分をゲームの隣にコピーする。
  Launcher からはこのコピーを開く。ツールを更新したらゲームをもう一度ビルドする。
  未配置や更新失敗の警告が出た場合は、対象を閉じて GearTools、GameApp の順にビルドする。
  ゲームだけの再起動ではツールを終了する必要はない。

```sh
Tools/GameFlowDesigner.app/Contents/MacOS/GameFlowDesigner --game OniTaiji --scene Field
Tools/AssetDesigner.app/Contents/MacOS/AssetDesigner --game OniTaiji --asset KitGear/Characters/Master.json
Tools/AssetBrowser.app/Contents/MacOS/AssetBrowser --game OniTaiji --game-app "$PWD/build/GameApp"
```

Tools からの起動時はその親、開発用ゲームと隣接するコピーは `ToyProjectRoot.txt` が指す場所を使う。
明示する場合は `--root` で対象ルートを指定する。ソース側の JSON、Lua、素材を直接読み書きする。
Browser から Layout を開くにはシーン編集対応のゲームと開発者モードが必要。
Launcher は自身の実行ファイルを Browser に渡す。直接起動時は `--game-app` で指定するか、
初回のファイル選択で GameApp または Xcode の ToyLibStudio 実行ファイルを選ぶ。

## 配布

開発用と別のビルドディレクトリを使う。Python 3.9 以上が必要。
StarRelay 単体の例を示す。

```sh
cmake -S . -B build/dist -DTOY_DEVELOPMENT_MODE=OFF -DTOY_KIT_GAME=StarRelay -DCMAKE_BUILD_TYPE=Release
cmake --build build/dist --config Release --target PackageGame --parallel 8
```

配布するのは `build/dist/Distribution/` 全体。複数構成のジェネレーターは
`build/dist/Release/Distribution/` に出力する。単体版は作品名の実行ファイルから起動する。
複数作品をまとめた場合は `GameApp --game ID` で選ぶ。配布版は開発用のルート指定を参照しない。
Vulkan ドライバーなどのシステム要件は配布先でも必要。macOS はローカル確認用のアドホック署名を行う。

## 設定と反映

表示言語は個人の Gear_Settings.json に保存する。macOS は
`~/Library/Application Support/ToyLibStudio/Gear_Settings.json` を使う。
以前の英語利用者は一度 English を選択する。ゲームの設定ファイルからは移行しない。
ゲーム登録変更後は GameApp または GenerateCharacterAPI をビルドして「ゲーム API を更新」を押す。
「発行のみ」はゲーム固有の効果を実行しない。実際の効果はゲームで確認する。

## 同じプロジェクトを複数のアプリで編集する

保存時に読み込み時点の内容とディスクを照合する。別のアプリが先に保存した場合や、
Browser でファイルを移動・削除した場合は、元のファイルへの保存を中止する。
下書きを残したい場合は再読み込みをキャンセルし、別名保存が使える画面では別ファイルに保存する。
ディスク側の内容を採用する場合は、下書きを破棄してよいことを確認してから再読み込みする。
Browser で改名・削除の確認中に更新日時が変わった場合はキャンセルし、一覧を更新して選び直す。

同じユーザーと一時ディレクトリを使う制作アプリとゲーム内エディタは、保存処理の間だけ
共通のロックを取得する。別のファイルを保存中でも競合することがあるため、その場合は保存を再試行する。
外部のテキストエディタはこのロックに参加しない。保存中の同時書き込みは避ける。
実行中のゲームで変更を確認するときは、対象の再読み込みかシーンの再起動を行う。
