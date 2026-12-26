# macOS でビルドする

[取得手順](README.md)を済ませ、リポジトリ直下から進めます。

## ツールとライブラリをインストールする

Xcode Command Line Tools が未導入の場合は、ターミナルで `xcode-select --install` を実行します。Homebrew を用意し、次のコマンドで依存ライブラリをインストールします。[Homebrew](https://brew.sh/) · [Mesa](https://formulae.brew.sh/formula/mesa)

```sh
brew install cmake ninja sdl3 sdl3_image sdl3_ttf openal-soft shaderc vulkan-loader vulkan-headers mesa
```

Apple Silicon の arm64 ビルドで Vulkan を使う場合は、macOS 26 以降と Mesa の KosmicKrisp が必要です。起動時にドライバー ID で選択するため、MoltenVK はインストールしたままで構いません。ログの `[VKRenderer] Driver: KosmicKrisp` で確認できます。KosmicKrisp が利用できない場合は Vulkan の初期化に失敗します。以前に `VK_DRIVER_FILES` や `VK_ICD_FILENAMES` で他のドライバーに限定していた場合は、その設定を解除してください。

## ビルドして起動する

```sh
cmake --preset debug
cmake --build --preset debug-run
./build/ninja-debug/GameApp
```

ランチャーが開いたら [最初の作品を選択](launcher.md)。エラーが出たら [対処法](troubleshooting.md)。
