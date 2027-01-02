# 天候のクロスフェード実装計画

[環境と天候の責務分離](environment-system.md) を引き継ぎ、ToyLib で天候ごとの描画値を補間する。鬼ヶ島では封印が破れるまでの 5 秒間に雲が厚くなり、決戦後は 10 秒かけて晴れる。雨の Overlay は全編で無効のままとする。

## 実装と検証の状況

- 空の天候番号分岐を GL と Vulkan の両方から撤去した。空は 1 回描画し、雲の密度は 1 回計算する。夜空では SIMPLE と CLEAR の星の配置をそれぞれ固定し、遷移中は輝度を補間する。
- [ToyLib の API](../../reference/toylib/07-environment.md) と [フェーズの設定方法](../../toykit/phases.md) に遷移の指定方法を記載した。直接開始はゲームと Designer が同じ初期入場処理を使う。
- RuntimeTests で全 30 方向と割り込みを、PhaseControllerTests と OniTaijiTests でデータの往復を確認した。GL・Vulkan で GameplaySmoke と OniTaijiEventSmoke の --island-cuts を実行した。
- 改修前後の固定フレームの画像比較と GPU 時間の測定は未実施。自動テストでは数値、シェーダーの整合性、実行時の状態を検証している。

## 遷移の仕様

| 場面 | 遷移先 | 所要時間 |
|---|---|---|
| IslandAltarRupture に入る | STORM | 5 秒。Direction の Break と同時に完了し、Rise は 5.6 秒 |
| 災いの降下から IslandAltarFinalReturn まで | STORM | 同じ指定が続いても進行を維持 |
| IslandAltarMercyRaise に入る | シーン標準の CLEAR | 10 秒。次の選択や会話に進んでも継続 |
| 任意の Phase から直接開始、静止プレビュー | その Phase の指定またはシーン標準 | 即時 |

対象は SIMPLE、CLEAR、CLOUDY、RAIN、STORM、SNOW の相互遷移。空の種類の変更、空間粒子、効果音、雷の発生タイミングの演出制御は対象外とする。

## 実装順と完了条件

### 1. ToyLib で既存の見た目を記録する

- [EnvironmentTests](../../../tests/Studio/EnvironmentTests.cpp) を拡張し、6 天候の昼・夜・薄明で空色、雲色、自動照明、霧、Overlay の基準値を固定する。手動照明と天候による霧距離補正の有無も分ける。
- GL と Vulkan の WeatherDome.frag から天候ごとの分岐と演算順を一覧化する。時刻、カメラ、雲の経過秒を固定し、各バックエンドで改修前の比較画像と空の GPU 時間を記録する。

### 2. 天候ごとの定数を CPU に集約する

- [EnvironmentState](../../../ToyLib/include/Environment/EnvironmentState.h) に空の描画パラメータを追加する。EvaluateEnvironment で既存の時刻依存の色に天候補正を適用し、両バックエンドで同じ値を使用する。
- 雲の smoothstep の上下限、被覆率加算、不透明度、空と雲の色補正、雷の強さ、太陽・月・星の表示量、星の密度と明るさ、霞の高さを連続値にする。SIMPLE は雲の寄与をゼロにし、上下限は常に下限 < 上限とする。
- 空の勾配に対する乗算と固定色の加算を分ける。STORM の固定色、SNOW の雲色混合と被覆率の上限、地平線の霞と天体光の合成順を保つ。星の出入りは輝度で滑らかにし、星の配置が途中で飛ばないか確認する。
- WeatherDomeComponent → SkyDomePayload → GL の DrawDispatch と Vulkan の VKRenderer_Descriptors → 両 WeatherDome.frag を一緒に変更する。天候番号による描画分岐を撤去し、雲の fbm3 は 1 回、空の描画も 1 回に保つ。Vulkan は UBO の配置とサイズを検証し、SPIR-V を再生成する。
- この段階で即時切替の画像を手順 1 と比較する。差が出た場合は遷移実装に進む前に原因を特定する。

### 3. ToyLib の遷移処理を追加する

- [EnvironmentSystem](../../../ToyLib/src/Environment/EnvironmentSystem.cpp) に TransitionWeather(type, intensity, durationSec) を追加する。SetWeather は即時適用。Settings は目標値、State は現在の描画値を返す。Configure、Clear、即時適用で進行中の遷移を破棄する。
- 開始時の各天候の重みと目標を保持する。進捗を 0〜1 に制限し、smoothstep で各重みを目標へ補間する。割り込み時は現在の重みを新しい始点にする。重みの合計は常に 1 とし、完了時は目標だけを残す。
- 毎フレーム、重みが正の天候を同じ現在時刻で評価し、描画値を加重平均する。時刻と天体方向は共通とし、日付境界をまたいでも時計に追従させる。通常の遷移で評価する天候は最大 2 種類、連続割り込み時も最大 6 種類。定常時は 1 種類だけ評価する。
- Overlay は強度適用済みの雨・霧・雪・フレアの各量を始点から目標へ補間する。同一天候で強度だけが変わる場合にも対応する。無効時は描画用 Actor を作らない。手動照明と固定霧距離は維持する。
- Update の environmentDt で進める。会話中は進行、通常ポーズ中は停止。遷移時間 0 は即時、同一目標への重複要求は継続とする。強制的な即時確定には SetWeather を使う。
- 自動テストで全 30 方向の始点・中間・終点、時間超過、異なるフレーム刻み、途中反転、第三の天候への割り込み、強度変更、深夜の時刻遷移、Clear 後の再初期化を確認する。割り込みの前後を同じ時刻で評価し、描画値が連続することを検証する。

### 4. ToyKit と ToyKitGear に接続する

- PhaseDesc に float weatherFadeSec{} を追加する。PhaseJson で同名の秒数を読み書きし、省略時は 0、負数と非有限値は検証エラーとする。天候指定がない場合も標準天候への復帰時間として保存できるようにする。保存・再読込と不正値のテストを追加する。
- [IScene](../../../ToyKit/src/KitScene/IScene.cpp) で入場先の秒数を使う。明示指定から未指定に変わるときだけ標準天候へ戻す。未指定同士は進行中の遷移を維持する。同一目標の判定は秒数 0 の即時処理より先に行う。初期入場は SetWeather で確定する。
- FlowDesigner の PhaseEditor に秒数欄を追加する。標準天候に戻す場合も編集可能にする。SceneViewerSession の静止表示では遷移を確定し、連続再生ではゲームと同じ遷移を使う。編集・検証・保存は ToyKit の型と API を経由する。
- ToyLib の環境リファレンス、ToyKit の Phase 仕様、Designer の操作説明と関連テストを更新する。

### 5. 鬼ヶ島に適用して検証する

- Onigashima の Phases.json で上表の 2 箇所に秒数を設定する。既存の STORM 指定と Environment.json の overlay 無効を維持する。
- OniTaiji、FlowDesigner、関連テストをビルドする。EnvironmentTests、Phase の保存・復元テスト、OniTaijiTests を実行する。
- 通常進行と途中開始を確認する。封印崩壊、災いの出現、羅刹丸の登場、最終戦、決着後の会話で空と照明に段差がなく、雨が重ならないことを確認する。
- GL と Vulkan で定常時と遷移中の画像・GPU 時間を比較する。晴天と嵐に加え、夜間の星、降雨から降雪、雷の減衰も確認する。描画回数、実測値、未検証の環境を記録する。
