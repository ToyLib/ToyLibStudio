# StarRelay を C++ の Desc と Lua で制作する

[StarRelay](../../../Game/StarRelay/README.md) を ToyKit 単体の制作例にする。ゲーム固有の実行データは Assets と Scripts に置き、最終的に Game/StarRelay/Studio を撤去する。ToyKit 標準素材は共用する。StarRelayRaw と OniTaiji の制作方法は維持する。

## 設計と移行の原則

- C++ は型付きの定義を直接渡す。JSON の生成、再パース、ファイルの自動生成を経由しない。JSON を使う作品も同じ検証・適用処理を通す。
- 入力元は定義ごとに明示する。ファイルの有無で C++ と JSON を切り替えない。移行した JSON と旧参照を同じ段階で撤去し、ビルド先に古いコピーがあっても使わない。
- Gear は任意の表示・編集手段とする。C++ 定義を上書きできるように見せたり、実行時に無視される JSON を保存したりしない。ゲームの挙動と検証規則は Kit と作品が所有する。
- 各段階で既存 API を確認し、Kit に新たな入力 API が必要なら用途・寿命・既存経路への影響を提示して追加前に判断する。先回りして一括登録 API を作らない。

## 手順と完了条件

1. **Layout**　Run の地形、範囲、プレイヤー、師匠、星 8 個、トゲ 3 経路、画面効果を SceneDesc で定義する。地形への接地、診断、再開を共通処理で検証し、Run の Layout.json を撤去する。JSON 作品の新規作成と編集も回帰確認する。
2. **Environment と Audio**　環境と音声を型付き設定で初期化する。描画、BGM、音量、再開後の復元を確認する。
3. **HUD**　HudLayout で表示を定義する。スロットの検証、得点、残り時間、クリアと時間切れの表示を確認する。
4. **Character と StateGraph と Behavior**　Toby と Master の定義、状態遷移、行動と必要な Action をコードに移す。C++ と Lua の行動、入力、配達、異常な定義の検出を確認する。
5. **Lua と配布データ**　ゲーム固有の Lua を Scripts に移し、読み込みと素材コピーを更新する。生成 API、設定、Studio の残りを撤去し、起動や検査で再生成されないことを確認する。
6. **独立性と制作手順**　Kit 単体の検証と Designer 連携を分離する。実際の Application で Gear、Studio、ToyGen への不要な依存がないことを確認する。README とサンプルを C++ と Lua から始める手順に更新する。

各段階で該当する回帰テストと StarRelaySmoke の GL・Vulkan、クリア・時間切れ・リスタートを確認する。最終確認はクリーンな配布データで行い、ランチャー、--game、GearDebug の後付け、OniTaiji の JSON 編集も確認する。単体配布用の main は追加しない。
