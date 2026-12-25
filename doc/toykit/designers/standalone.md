# 制作アプリをゲームと並行して使う

リポジトリ直下で Debug 構成を作り、ゲームと制作アプリを個別にビルドする。

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --target GearTools --parallel 8
cmake --build build --target GameApp --parallel 8
```

macOS は build の GameFlowDesigner.app、AssetDesigner.app、AssetBrowser.app を Finder から起動できる。
Linux は build 直下、Visual Studio の Debug は build/Debug に同名の実行ファイルがある。
Launcher と Browser は同じビルド構成の隣接する実行ファイルを開く。別ディレクトリへ単独で移動しない。

```sh
build/GameFlowDesigner.app/Contents/MacOS/GameFlowDesigner --game OniTaiji --scene Field
build/AssetDesigner.app/Contents/MacOS/AssetDesigner --game OniTaiji --asset KitGear/Characters/Master.json
build/AssetBrowser.app/Contents/MacOS/AssetBrowser --game OniTaiji
```

ルートは構成時のソースツリーを使う。別のチェックアウトを使う場合は --root で指定する。
Browser の Layout は同じ作品を含む GameApp に渡す。ゲーム側で開くには開発モードを有効にする。

## Xcode

```sh
cmake -S . -B build/xcode -G Xcode
cmake --build build/xcode --config Debug --target GearTools
open build/xcode/ToyLibStudio.xcodeproj
```

生成したプロジェクトで GameApp Scheme を選び ⌘R でデバッグする。制作側は build/xcode/Debug の
各 .app から起動する。ツールをデバッグするときは対象の Scheme に切り替える。Release の場合は
ビルドと起動先の両方を Release に変える。リポジトリ直下の既存プロジェクトはゲーム用。

## VSCode

構成後に Build GearTools を実行し、Open Gear workspace で 3 アプリを同時起動する。
個別起動は Open とアプリ名のタスクを使う。通常は Launch GameApp を選んで F5 を使い、
制作アプリ側を追う場合は OS とアプリ名が付いたデバッグ構成を選ぶ。

## 設定と反映

表示言語は個人の Gear_Settings.json に保存する。macOS は
`~/Library/Application Support/ToyLibStudio/Gear_Settings.json` を使う。
以前の英語利用者は一度 English を選択する。ゲームの設定ファイルからは移行しない。
ゲーム登録変更後は GameApp または GenerateCharacterAPI をビルドして「ゲーム API を更新」を押す。
「発行のみ」はゲーム固有の効果を実行しない。実際の効果はゲームで確認する。
