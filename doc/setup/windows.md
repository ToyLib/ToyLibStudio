# Windows でビルドする

[取得手順](README.md)を済ませ、リポジトリ直下から進めます。

## ツールとライブラリをインストールする

Visual Studio Installer の「C++ によるデスクトップ開発」で、MSVC x64、Windows SDK、「Windows 用 C++ CMake ツール」を選択します。付属の CMake と Ninja をビルドスクリプトが検出するため、別途インストールしたり PATH を編集したりする必要はありません。

PowerShell で vcpkg を用意し、x64 用の依存ライブラリをインストールします。下の例はユーザーディレクトリに vcpkg を配置します。既に vcpkg がある場合は、そのディレクトリを `TOYLIBGAME_VCPKG_ROOT` に設定します。 [vcpkg のセットアップ手順](https://learn.microsoft.com/en-us/vcpkg/get_started/get-started-packaging)

```powershell
git clone https://github.com/microsoft/vcpkg.git "$env:USERPROFILE/vcpkg"
$env:TOYLIBGAME_VCPKG_ROOT = "$env:USERPROFILE/vcpkg"
& "$env:TOYLIBGAME_VCPKG_ROOT/bootstrap-vcpkg.bat"
& "$env:TOYLIBGAME_VCPKG_ROOT/vcpkg.exe" install sdl3 sdl3-image sdl3-ttf openal-soft shaderc vulkan --triplet x64-windows
```

スクリプトは `TOYLIBGAME_VCPKG_ROOT`、`VCPKG_ROOT`、`%USERPROFILE%\vcpkg` の順で場所を決めます。標準の場所を使う場合は環境変数の永続化は不要です。独自の場所を使う場合はユーザー環境変数に設定して VS Code を再起動してください。

## ビルドして起動する

リポジトリのルートで通常の PowerShell から実行します。

```powershell
.\tools\Scripts\build-windows.cmd
.\build\ninja\Debug\GameApp.exe
```

[ビルドスクリプト](../../tools/Scripts/build-windows.cmd) が x64 の開発環境を読み込み、初回に `cmake --preset windows` を実行してから `windows-debug-run` をビルドします。Release 版は `.\tools\Scripts\build-windows.cmd release-run` でビルドし、`.\build\ninja\Release\GameApp.exe` で起動します。

ランチャーが開いたら [最初の作品を選択](launcher.md)。エラーが出たら [対処法](troubleshooting.md)。
