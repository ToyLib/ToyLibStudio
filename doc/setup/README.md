# 環境構築

[総合目次](../README.md) · [トラブルシューティング](troubleshooting.md)

## リポジトリの取得

Git を用意し、ターミナルまたは PowerShell で次を実行します。

```sh
git clone https://github.com/ToyLib/ToyLibStudio.git
cd ToyLibStudio
```

## OS を選ぶ

[Windows](windows.md) · [macOS](macos.md) · [Linux](linux.md)

[Ninja の導入とビルド手順](ninja.md)

各ページで依存ライブラリを導入し、`PrepareRun` をビルドします。初回はランチャーに制作ツールが表示され、未選択のゲームは灰色で表示されます。

## 最初の作品を遊ぶ

[ランチャーの手順](launcher.md)で `StarRelayRaw` を選択し、終了して再ビルドします。3版を比べる場合は、ここで `StarRelay` と `StarRelayGear` も選び、[Star Relay の比較実習](../examples/star-relay.md) に進みます。

矢印キーで移動できたら [RAW](../toylib/README.md) または [ToyKit Gear](../toykit/README.md) へ進んでください。

## ビルド要件

Vulkan バックエンドには Vulkan 1.4 以上のローダーとドライバーが必要です。初期化時に `dynamicRendering`、`synchronization2`、`shaderDemoteToHelperInvocation`、`maintenance4`、`pushDescriptor` を確認して有効化します。Vulkan 1.3 以前のドライバーでは、両対応ビルドで OpenGL を選択してください。

ビルドには Vulkan 1.4 以上のヘッダーが必要です。本体と作品の Vulkan シェーダーは GLSL 460 で記述し、SPIR-V 1.6 で出力します。CMake・Xcode ともに `--target-env=vulkan1.4 --target-spv=spv1.6` を扱える `glslc` が必要です。

ビルドには C++20 対応コンパイラが必要です。標準の CMake プリセットと VS Code タスクでは CMake 3.21 以上と Ninja が必須です。既定では CMake は OpenGL・Vulkan とその開発ファイルを参照し、Vulkan シェーダーのコンパイルに shaderc の `glslc` を使います。SDL3、SDL3_image、SDL3_ttf、OpenAL はOS 別の手順でインストールします。glad、stb_vorbis、nlohmann/json、Dear ImGui はリポジトリに含まれています。Dear ImGui は `ToyKitGear/External/imgui` にあり、ToyLib・ToyGen・ToyKit の各単体ビルドには含まれません。[Kit 単体と GearDebug の構成例](../development/architecture/toylib-toykit.md#cmake-のビルド単位)も参照してください。

## Vulkan 専用ビルド

全 OS で `TOY_ENABLE_OPENGL` の既定値は ON です。OFF にすると OpenGL の開発ファイル、GLAD、GL 描画実装、ImGui の OpenGL バックエンドが不要になります。CMake では過去にコピーした GL シェーダーが混ざらないよう、専用のビルド先を使います。

Linux・macOS では次のように構成します。

```sh
cmake --preset debug -B build/vk-only -DTOY_ENABLE_OPENGL=OFF
cmake --build build/vk-only --target PrepareRun
```

Windows では x64 の Developer PowerShell で `TOYLIBGAME_VCPKG_ROOT` を設定し、次を実行します。

```powershell
cmake --preset windows -B build/vk-only-win -DTOY_ENABLE_OPENGL=OFF
cmake --build build/vk-only-win --config Debug --target PrepareRun
```

Xcode ではプロジェクトの Build Settings で `TOY_ENABLE_OPENGL` を `NO` にするか、次のようにビルド時だけ上書きします。既定値は [RenderBackends.xcconfig](../../cmake/RenderBackends.xcconfig) で定義しています。

```sh
xcodebuild -project ToyLibStudio.xcodeproj -scheme ToyLibStudio -configuration Debug TOY_ENABLE_OPENGL=NO build
```

専用ビルドではランチャーの起動ボタンは VK のみになり、設定画面のバックエンドは VK 固定です。保存済みの `renderer_backend` が `GL` でも設定値を変更せず、直接起動を含め Vulkan を使います。Vulkan が利用できない環境では起動できません。両対応に戻すには CMake では `-DTOY_ENABLE_OPENGL=ON`、Xcode では `YES` を指定します。
