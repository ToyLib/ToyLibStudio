# 起動できないとき

[環境構築](README.md) · [作品の選択](launcher.md)

初回は全作品が灰色で表示されます。ゲーム一覧にチェック欄がなければ、作業ディレクトリに Game と Sandbox があるか確認します。

## ビルドや起動でエラーが出る場合

- Ninja が見つからない場合は [OS 別の導入方法](ninja.md) を確認します。Linux・macOS では `cmake --version` と `ninja --version`、Windows では Visual Studio Installer の「Windows 用 C++ CMake ツール」を確認してください。
- `glslc was not found` が出たら、shaderc（Windows・macOS・Arch 系）または `glslc`（Debian 系）がインストールされているか確認します。macOS・Linux では `glslc --version` で確認できます。
- Windows で `VCPKG_ROOT` が見つからない場合は、vcpkg のインストール先を `$env:TOYLIBGAME_VCPKG_ROOT` に設定します。 `Test-Path "$env:TOYLIBGAME_VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake"` が `True` になることを確認し、`.\tools\Scripts\build-windows.cmd configure` を実行します。
- 実行時にシェーダーや設定が見つからない場合は、OS 別の手順で `PrepareRun` を実行し、リポジトリのルートから起動します。シェーダーのコンパイルも必要なときは `PrepareRun` を使います。設定やアセットの再コピーだけなら `CopyRuntimeResources` ターゲットを使えます。
