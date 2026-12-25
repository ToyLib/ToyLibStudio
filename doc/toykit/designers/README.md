# 3　MyGame の演出を作る

[ToyKit Gear 目次](../README.md) · [前の章](../layout.md)

まずゲームを終了し、リポジトリ直下から起動したランチャーで ToyKit Gear を開きます。作品を選ぶときは MyGame を指定します。実行ファイルのフォルダから起動するとコピー側を編集する場合があります。

## 一度に一つ変更する

| やること | 開く場所 | ゲームに反映する条件 |
|---|---|---|
| 師匠の見た目を変える | [Character Designer](character.md) | Master を開き、表示設定を一つ変更して保存。Run の NPC の type は維持 |
| 道しるべを置く | [Object Designer](object.md) | 小物を保存し、F10 の Layout で配置も保存 |
| 目印に光を足す | [Particle Designer](particle.md) | テクスチャを指定して保存。Environment で発生位置を指定 |
| ヒントを会話にする | [Game Flow Designer](scenario.md) | シナリオを保存してプレビュー。実行する場面は [Scenario API](../../reference/toykit/07-kit-scenario.md) で指定 |
| 結果画面へつなぐ | [Game Flow Designer](flow.md) | C++ でシーンを登録後、フローで遷移先と Signal を設定 |

## Run を仕上げる

1. ゲーム内で F10 を開き、Layout の **Refresh Assets** で追加した定義が候補に出るか確認します。配置したものは **Save JSON + restart** で確定します。
2. Environment で時間帯を変えます。師匠が背景に紛れたら、目印の位置や明るさを調整します。環境設定は Layout と別に保存します。
3. HUD で Goal の位置を変えます。文字列を更新するコードは ID を使うため、Goal という名前を残します。時間が 2 桁でもはみ出さないか確認します。
4. [BGM の指定](../../reference/toykit/01-kit-core.md) と [効果音](../../reference/toylib/10-audio.md) を区別し、再挑戦しても音が重ならないか確認します。

テンプレートは Run の 1 シーンです。会話や別のシーンは追加課題です。JSON を作っただけではイベントは起きません。まずクリアと時間切れが両方動く状態を保存してから進めます。

[次へ　ルール変更](../customize.md)
