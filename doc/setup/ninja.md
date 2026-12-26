# Ninja でビルドする

[Windows](windows.md)・[macOS](macos.md)・[Linux](linux.md) のセットアップ手順には Ninja の導入も含まれます。既にビルドできている環境から移行する場合は、次の表で追加ツールを確認してください。標準のプリセットと VS Code タスクには CMake 3.21 以上と Ninja が必要です。Ninja が見つからない場合、他のビルドツールには自動で切り替わりません。

| OS | Ninja の導入方法 | Debug の出力先 |
|---|---|---|
| Windows x64 | Visual Studio Installer の「Windows 用 C++ CMake ツール」 | `build/ninja/Debug` |
| CachyOS / Arch Linux | `sudo pacman -S --needed ninja` | `build/ninja-debug` |
| Debian 系 | `sudo apt install ninja-build` | `build/ninja-debug` |
| macOS | `brew install ninja` | `build/ninja-debug` |

従来の Makefiles や Visual Studio のビルド結果はそのまま残せます。新しい出力先には初回だけフルビルドが必要です。Linux では [LLD を導入](linux.md#リンク時間を短縮する任意)すると、利用可能な場合に自動で使われます。

## VS Code

Microsoft の C/C++ 拡張機能をインストールします。Linux では GDB、macOS では LLDB も必要です。リポジトリのルートを開き、F5 で OS に合う Launch GameApp を選びます。初回は自動で構成し、以降は Ninja が必要に応じて CMake を再実行します。ビルド先の変更などで構成をやり直すときは「タスクの実行」から Configure (Debug) または Configure (Release) を選びます。

## コマンドライン

リポジトリのルートで実行します。起動前に使う `-run` 付きのビルドプリセットは、実行用リソースを用意する `PrepareRun` まで処理します。アプリは別途起動してください。

| OS | Debug | Release |
|---|---|---|
| Windows | `.\tools\Scripts\build-windows.cmd` | `.\tools\Scripts\build-windows.cmd release-run` |
| Linux・macOS の初回構成 | `cmake --preset debug` | `cmake --preset release` |
| Linux・macOS のビルド | `cmake --build --preset debug-run` | `cmake --build --preset release-run` |

Windows は [Ninja Multi-Config](https://cmake.org/cmake/help/latest/generator/Ninja%20Multi-Config.html) で Debug と Release を一度に構成します。Release の出力先は Windows では `build/ninja/Release`、Linux・macOS では `build/ninja-release` です。
