# Solar System の操作と外観設定

[作品一覧](README.md) · [ToyGen で生成する](../toygen/README.md)

## 応用例として Solar System を試す

リポジトリの [環境構築ガイド](../setup/README.md) に従って依存関係を準備し、ルートから CMake で `PrepareRun` をビルドします。macOS の例です。

```sh
cmake --preset debug
cmake --build --preset debug-run
./build/ninja-debug/GameApp
```

`GameApp` を起動し、一覧から **Solar System** を選びます。OpenGL または Vulkan は実行ディレクトリの `Game/Settings/System/Application_Settings.json` の `renderer_backend` に `GL` または `VK` を指定します。

| 操作 | 入力 |
|---|---|
| カメラ回転・ズーム | 左ドラッグ・ホイール |
| 惑星選択・フォーカス | 1〜8 または右クリック・F |
| 一時停止／再開・速度変更 | Space・-／= |
| 軌道・名前の表示切替 | O・L |
| 初期状態へ戻す | R |

外観を差し替える場合は、実行ディレクトリの `Game/Settings/System/SolarSystem_Appearance.json` を作ります。パスは実行ディレクトリからの相対パス、または絶対パスです。

```json
{
  "Earth": {"texture": "Assets/Textures/earth.png"},
  "Saturn": {"model": "Assets/Models/saturn.gltf"},
  "Sun": {"texture": "Assets/Textures/sun.png"}
}
```

モデルは表示半径が 1 の球体に合わせた原点・縮尺を想定します。土星をモデルに差し替えた場合は、モデルに含まれるリングを使います。
