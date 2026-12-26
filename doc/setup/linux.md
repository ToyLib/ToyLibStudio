# Linux でビルドする

[取得手順](README.md)を済ませ、リポジトリ直下から進めます。

## ツールとライブラリをインストールする

C++20 対応の GCC または Clang、CMake 3.21 以上、Ninja、OpenGL と Vulkan の開発ファイル、OpenAL、`glslc` を用意します。
CMake の構成時に SDL3、SDL3_image、SDL3_ttf の各パッケージが必要です。

### Debian 系（APT）

以下は Debian 13 など、SDL3 系の開発パッケージを提供している APT 環境の例です。 [Debian の SDL3 パッケージ一覧](https://packages.debian.org/search?keywords=libsdl3&searchon=sourcenames) · [Debian の glslc パッケージ](https://packages.debian.org/trixie/glslc)

```sh
sudo apt update
sudo apt install build-essential cmake ninja-build libgl-dev libvulkan-dev glslc libopenal-dev
sudo apt install libsdl3-dev libsdl3-image-dev libsdl3-ttf-dev
```

### CachyOS・Arch Linux（pacman）

```sh
sudo pacman -Syu --needed base-devel cmake ninja libglvnd vulkan-headers vulkan-icd-loader shaderc \
  openal sdl3 sdl3_image sdl3_ttf
```

`glslc` は `shaderc` に含まれます。Vulkan で起動する場合は、GPU に対応する Vulkan ドライバーも必要です。 [shaderc のファイル一覧](https://archlinux.org/packages/extra/x86_64/shaderc/files/) · [Vulkan ドライバー一覧](https://archlinux.org/packages/extra/x86_64/vulkan-icd-loader/#pkgdeps)

## リンク時間を短縮する（任意）

Linux では CMake の構成時に `ld.lld` を探し、C++ のリンクテストに成功すると LLD を自動で使います。未導入の場合やテストに失敗した場合は、コンパイラ標準のリンカを使います。

| 環境 | インストール |
|---|---|
| [CachyOS・Arch Linux](https://archlinux.org/packages/extra/x86_64/lld/) | `sudo pacman -S --needed lld` |
| [Debian 系](https://packages.debian.org/trixie/lld) | `sudo apt install lld` |

ビルド環境を作った後に LLD を追加・削除した場合は、`cmake --preset debug`（Release なら `cmake --preset release`）を再実行します。構成ログの `Linux linker: LLD` または `Linux linker: compiler default` で選択結果を確認できます。ビルドディレクトリの削除は不要です。

## ビルドして起動する

```sh
cmake --preset debug
cmake --build --preset debug-run
./build/ninja-debug/GameApp
```

ランチャーが開いたら [最初の作品を選択](launcher.md)。エラーが出たら [対処法](troubleshooting.md)。
