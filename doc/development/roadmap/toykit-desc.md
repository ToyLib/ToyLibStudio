# ToyKit の Desc 再整理計画

[StarRelay の C++ 移行](star-relay-cpp-desc.md)を終えた時点（178dc470）を基準にする。C++ API と JSON を、同じゲーム定義（Desc）を書く二つの手段にする。Gear で制作できる内容は、Kit 単体でも同じ Desc を書いて実現できるようにする。

## 設計の順序

**Desc を先に設計し、確定した Desc から JSON の仕様を導く。** まずファイルのない Kit アプリで何を最小限書けば動くかを決める。次に明示指定、未指定、制約、実行時に解決する値を決める。最後に保存対象の表現と Gear の操作を決める。現行 JSON の必須キーや階層は移行時の調査資料であり、Desc の必須条件にはしない。

[Phase 1 の対応表と検証結果](toykit-desc-inventory.md)に現状と次の設計判断をまとめた。

## 責務とデータの流れ

```text
C++ API ────────────────────┐
                            ▼
                         ToyKit Desc → 既定値の解決・検証 → 実行
                            ↕
                         Kit の JSON 変換
                            ↕
                         JSON ファイル
```

- Kit が型、必須項目、省略時の意味、値の制約、JSON の読み書きを定義する。C++ は型付きの値を直接渡し、JSON への変換を経由しない。
- Gear は上図の ToyKit Desc を GUI で編集し、Kit の変換処理で JSON を生成する。プレビューも同じ解決・検証処理を使う。編集中の一時状態、選択、履歴は Gear が管理する。
- ファイルパス、保存前の原文、外部変更の検出は文書管理に分離する。実行時の Desc から切り離しても、競合時の上書き防止は維持する。
- 比較対象は配置、表示、音声、行動などの実行結果。デバッグ表示、編集操作や C++ のコールバック自体は JSON 化しない。行動は登録済みの識別子と引数で参照する。
- [Kit と Gear の分離](toykit-gear.md)を維持する。Studio の暗黙探索、Gear の後付け、作品名による CMake 分岐は導入しない。Lua からの Desc 構築、標準素材の配布先変更は今回の範囲外とする。

## Phase 2 の型構成と実施順

DefineWorld、DefineEnvironment、DefineUI から各定義を独立に渡す。全体を包む SceneDesc は設けない。Desc は制作者が記述する定義、CreateInfo は生成時の引数、Document は保存と競合検出に使う文書、Draft は Gear の編集途中の内容とする。表示用の Style と実行中の State は用途に応じて維持する。

| 段階 | 変更内容 | 確認事項 |
|---|---|---|
| 2.1 | SceneDesc を SceneLayoutDesc に改名し、保存先、比較用 JSON、新規状態を Kit の SceneLayoutDocument に分離 | C++ 定義は文書不要。未作成時の背景、初回保存、外部変更の検出、プレビューと再開を維持 |
| 2.2 | 配置を PlacementDesc、マーカーを MarkerDesc に統一 | GroundDesc、SpawnerDesc、Background2DDesc は維持。配置とマーカーの参照を確認 |
| 2.3 | 音声を SceneAudioDesc、HUD を HudLayoutDesc と HudSlotDesc に統一 | HudWidgetStyle は維持。枠のみと標準部品生成を区別 |
| 2.4 | EnvironmentDesc の時刻、天候、照明、霧を TimeDesc、WeatherDesc、LightingDesc、FogDesc に整理 | 自動と手動の切替、時刻の復元、保存結果を確認 |
| 2.5 | 作品定義を toy::kit::CharacterDesc、生成設定を CharacterCreateInfo に分離 | CharacterFactory を変換の境界にしてプレイヤーと NPC の生成を確認 |
| 2.6 | 外見、視界、戦闘、モーション、操作を AppearanceDesc、VisionDesc、CombatDesc、MotionDesc、PlayerControlDesc に整理 | 戦闘・操作の省略可否と意味は Phase 3 の判断に残す |
| 2.7 | 全利用箇所、公開ヘッダ、ビルド設定、資料、テストを点検 | 旧型名・互換エイリアスを残さず、Kit 単体と Gear の双方を検証 |

各段階で呼び出し側も同時に移行する。Phase 2 は現在の動作、既定値、JSON 形式を維持する。新しい公開 API が必要な場合は追加前に判断する。

### Phase 2.6　CharacterDesc の構成

作品が直接使う定義型は toy::kit 直下に置き、生成関数は toy::kit::character に残す。id、name、role、model、scale、yaw、markers、body、enableGroundPose、足音、stateGraph は CharacterDesc の直下に維持する。各段階でゲーム、Kit、Designer、資料とテストを同時に移行する。

| 段階 | 対象 | 確認事項 |
|---|---|---|
| 2.6.1 | appearance を AppearanceDesc に改名し、vision に VisionDesc を追加。fov、distance、nearDistance、requireLOS をまとめる | 視野角は度。生成時のセンサー設定と Designer のガイド、JSON の値を一致させる |
| 2.6.2 | combat に CombatDesc を置き、enabled、hp、damage、despawnOnDeath、attack、knockback を集約 | enabled は既定で true。非戦闘プレイヤーと NPC の HP の違いを維持する |
| 2.6.3 | motions を MotionDesc に整理し、player の PlayerControlDesc と操作専用のモーションを区別 | 共通クリップと操作用クリップの補完規則は Phase 3 で判断する |
| 2.6.4 | CharacterRole と各公開定義型の名前空間を統一し、旧参照を再点検 | 旧名の別名や互換ラッパーを残さない |
| 2.6.5 | C++、JSON、Designer の同等性を検証 | 同じキャラクターの生成結果、編集・保存・再読込、役割ごとの挙動を比較する |

Phase 2.6 では既定値、戦闘と操作の指定方法、JSON のキーと必須条件を変更しない。combat と player の optional 化は Phase 3 で省略時の意味を決めてから検討する。

## 既定値の扱い

1. 固定値は Desc のメンバ初期値に置く。例として等倍や無回転がある。JSON で省略された場合もその初期値を使う。
2. 他の項目に依存する値は、必要な項目に限って未指定を表現する。Kit が入力元に関係なく解決し、明示された false や 0 を優先する。
3. 作品固有の見た目や音は作品側の共通定義に置く。StarRelay の設定をそのまま Kit 全体の既定値にしない。
4. 必須項目の欠落や不正値は診断する。JSON の構文・型のエラーは読み込み時に、意味上の制約は共通処理で検査する。

条件付き既定値の候補として、海の衝突と歩行範囲への算入は省略時に無効、通常地形では有効とする。海でも明示した true は維持する。保存時に未指定を解決済みの値で固定すると、その後に地形を変えても既定値に追従できない。再編集時の意味まで検査する。既存作品に影響する変更は、先に従来の意図を明示したデータへ移行する。

## 実施順と完了条件

| Phase | 作業 | 完了条件 |
|---|---|---|
| 1 | Kit の公開定義を棚卸しし、配置・環境・音声・HUD・キャラクターから項目別の対応表を作る | C++ 型と登録先、JSON キー、Gear の編集可否、必須性、各経路の既定値、検証箇所、差分を記録。現行動作をテストで固定する |
| 2 | 定義、保存用の文書、実行状態を分け、型名と責務を整理する | C++ だけでファイル情報なしに構築でき、既存の競合検出も通る。改名時は利用側を同時に更新する |
| 3 | 地形から順に既定値の解決と意味の検証を共通化する | 同一入力の省略・明示・不正値について C++ と JSON の結果が一致する |
| 4 | JSON 読み書きを Kit に集約する | 既存 JSON を読める。保存・再読込で実行結果と未指定の意味が保たれる |
| 5 | Gear の編集、プレビュー、保存を共通処理に接続する | GUI 独自の既定値と重複した変換を撤去し、保存後の再起動でもプレビューを再現できる |
| 6 | StarRelay の C++ 定義を簡素化する | 省略前後の差を確認し、作品の意図と動作を維持したまま重複指定を減らす |
| 7 | 同等性と既存作品の回帰を確認する | 下記のテストを通し、対応表の未解決項目と旧経路の残存を点検する |

各段階で置き換えた旧 API、重複した既定値、不要な変換と参照を同時に撤去する。Kit 公開 API の追加や既存の省略値の意味を変える場合は、影響範囲と選択肢を示して実装前に判断する。

## 回帰確認

- 同じ小規模なシーンを C++ と JSON の両方で定義する。解決後の各項目と生成結果を比較する。異なる作品の起動確認だけで同等性を判定しない。
- 地形は通常と海のそれぞれで省略、明示的な有効・無効を試す。保存・再読込後に地形種別を変更し、明示指定だけが残ることも確認する。
- 不正なスケールや参照先の欠落は両経路で同じ項目を診断する。Gear では保存競合時に外部の変更を破壊しないことを確認する。
- StarRelay は Kit 単体で起動、クリア、時間切れ、再開を確認する。古い Studio があっても定義が混入せず、作品単体のリンクに Gear が入らないことを確認する。
- OniTaiji は既存 JSON で起動し、作業用コピーで編集、保存、再読込、再開を確認する。CoolClock と Starter の読み込みも確認する。描画を伴う検証は OpenGL と Vulkan で行う。
