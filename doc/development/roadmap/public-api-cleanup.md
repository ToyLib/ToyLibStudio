# ToyLib 公開 API 整理

ゲーム、Studio、ToyGen が使う公開面を整理する。旧名の別名は残さず、呼び出し側も同じ変更で移行する。Environment、Movement、Application の大規模な再設計は別途扱う。

| Phase | 作業 | 確認 |
|---|---|---|
| 0 | ヘッダー、実装、テスト、利用側の参照を棚卸し | 互換目的の機能と稼働中の機能を区別 |
| 1 | Mesh、Wireframe、GL の未使用設定を削除 | glTF 読み込みと描画テスト |
| 2 | 時刻、デバッグ表示、材質番号の命名を修正し、FootSprite のテクスチャを一本化 | 基底クラス経由の読み書きと利用側を検証 |
| 3 | GL 固有の取得処理を内部に移し、空の描画データを整理 | GL・VK の行列とリソース取得経路を確認 |
| 4 | 利用側、生成用資料、リファレンスを同期 | CMake、Xcode、CTest、GL・VK、GL 無効構成を検証 |

降雪の統合は専用の強度・速度設定の扱いを含め、Environment の整理で検討する。

## Phase 0 調査

- Mesh の固定値 GetSpecPower と Wireframe の SetEnableLight に呼び出しはない。GetShaderName は glTF で設定し RenderTests だけが参照する。GL の Legacy 定数も参照なし。
- Application の時刻は RenderSurface、デバッグワイヤーは DebugMonitor と DebugWireframe が使う。VertexArray の ID は glTF が書き込み、通常・スキンメッシュが材質参照に使う。
- FootSprite は基底クラスとは別のテクスチャを保持し、基底の getter から見えない。
- Texture の GL 名は描画内部のほか FirstLight と Smoke が必要とする。GL 専用ヘッダーで明示的に取得する。空の MVP は RenderItem の world と viewProj から GL 側で作れる。VK は Sky UBO で world を使う。

## 移行先

| 旧 API | 移行先 |
|---|---|
| Application の GetTimeSconds | GetTimeSeconds |
| GetVisibleDebugWire / SetVisibleDebuWire | AreCollidersVisible / SetCollidersVisible |
| VertexArray の GetTextureID / SetTextureID | GetMaterialIndex / SetMaterialIndex |
| Mesh の GetSpecPower | GetMaterial(index) で取得した材質の GetSpecPower |
| Mesh の GetShaderName | 描画名は保持しない。スキンの有無は SkinParts で判断する |
| WireframeComponent の SetEnableLight | 削除。線は常に UnlitWire で描画する |
| FootSprite の SetDiffuseColor、Get/SetUseSmoothGroundPose | 色は SetTint で指定する。平滑化は未実装だったため削除 |
| VisualComponent と SkyDome の SetLightingManager | レンダラーから自動取得する |
| WeatherOverlayComponent の SetSnowAmout | SetSnowAmount |
| Application の GetGLContext | 利用なし。共通 API から削除 |
| Texture の GetTextureID | GL 連携時だけ Render/GL/GLTextureGPU.h の GLTextureGPU::NativeID(texture) を使う |
| ToyLib.h 経由の GLShader | GL 使用時に Render/GL/GLShader.h を明示的に include する |
| SkyDomePayload の world、mvp、useMVP | RenderItem の world と viewProj を使う |

FootSprite のテクスチャと SkyDome の照明参照を VisualComponent に集約した。
ToyGen と Studio のソースに廃止した API の直接利用はなかった。ゲーム側では FirstLight の GL 描画を移行した。

## Phase 4 検証

macOS で CMake の両対応版と TOY_ENABLE_OPENGL=OFF 版をビルドし、各構成で CTest 26 件が成功した。Xcode Debug も成功した。
FirstLightSmoke、GameplaySmoke、PointComputeSmoke、OverlaySmoke を両対応版の GL・VK と GL 無効版の VK で実行し、全 12 通りで成功した。
空の行列と降雪量は描画キューの値を検査した。画像比較は FirstLight が対象。
