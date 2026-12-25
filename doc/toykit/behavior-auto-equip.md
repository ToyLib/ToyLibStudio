# Phase 14.9　Behavior から Action を自動装備する

キャラクターの作者は State ごとの Behavior を選ぶ。Character JSON には stateGraph を保存し、Action の一覧を二重に管理しない。対象は StarRelay と OniTaiji の v12。旧 v9 / v10 の動作には手を加えない。

## 14.9.1　実行時の集約

CharacterRegistry が全 State の BehaviorSpec.requiredActions から、Action ID と使用する State 名の対応を作る。プリセット、C++、Lua は同じ経路を使う。Lua は Phase 14.8 の保存済み宣言または下書きを使い、実行時にコードを解析しない。

- 初期状態以外も含め、ActionController に各 ID を一度ずつ登録する。各 State の要求権限は個々の Behavior の宣言に限定する。
- 未登録、Player 専用、未リンク、常駐サービスの検査を維持する。シーンが供給する任意サービスの欠落時は従来の要求結果を維持する。
- 実行中に依存集合が変わる場合は既存の実行を保持し、Reload Lua で Stop → Play を案内する。新しい実行でサービスを含め再構成する。

## 14.9.2　Designer と保存形式

- Character Designer の Parameters は使用 Action と参照元 State の読み取り専用一覧、Try、Action Lab を提供する。下書きの依存は Behavior Designer と Play に反映する。Try と Lab は専用の一時 Behavior から自動装備する。
- 手動装備と未装備警告を廃止する。未登録や役割違反は修正箇所を表示する。
- CharacterDesc.actions と C++ 出力、JSON 出力を廃止する。v12 の旧 actions は読み飛ばし、新規保存時に取り除く。Flee の調整値はグラフを変更しても失わないよう、標準値から変更した場合に保存する。

## 14.9.3　移行と検証

両ゲームのキャラクターを移行する。配布用の依存一覧も同じ規則で集約し、登録カタログの actions は維持する。重複、遅れて入る State、役割制限、未登録、未リンク、Lua 下書き、再保存を検証する。CMake、Xcode Debug、CTest、GL / Vulkan の実行と保存・再起動で確認する。

### 検証結果

StarRelay 2 体・OniTaiji 8 体の JSON から actions のみを削除した。
移行前後の依存一覧の差分は StarRelay の Master が通常の受付で使わない
ToyKit.WalkToOffset の 1 件。ReceptionistPatrol に切り替えると Patrol の依存から加わることをテストした。

macOS arm64 で CMake と Xcode Debug のビルド、CTest 36 件が成功した。
CopyRuntimeResources 実行後に behavior_inventory.py --runtime-dir で照合し、
GL / Vulkan 双方で StarRelaySmoke、GameplaySmoke、OverlaySmoke、character_workflow.py が成功した。
