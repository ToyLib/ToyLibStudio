# Phase 9.0　キャラクター制作手順の検証

## 再実行

画面を開ける環境で、リポジトリのルートから実行する。BUILD_TESTING を有効にした Debug ビルドを使用した。

```sh
cmake --build build --target GameplaySmoke
python3 tests/Smoke/character_workflow.py build/GameplaySmoke GL
python3 tests/Smoke/character_workflow.py build/GameplaySmoke VK
```

[実行スクリプト](../../tests/Smoke/character_workflow.py) がビルド先のリソースを一時ディレクトリに複製する。[検証コード](../../tests/Smoke/CharacterWorkflow.cpp) は書き込み用と再読込用の別プロセスで動く。終了時に元のキャラクター JSON がバイト単位で変わっていないことを確認し、一時ディレクトリを削除する。

## 確認した手順と結果

以下は GL、Vulkan ともに成功した。既存の GameplaySmoke も両方で成功した。

1. OniTaiji の Toby を TrialHero として保存。Battle を Combat に改名し、breakDistance を 17 に変更。PlayerTest で Combat に強制遷移できた。
2. Noriko を TrialGuide としてステートマシンに変換。Roam に Wander、Watch に Watch.lua の複製を割り当てた。距離 6 以内で Watch に入り、8 を超えると Roam に戻る。BehaviorTest で距離 5 のとき、Lua の noticeDistance に指定した 4 が既定値 8 より優先され、self.state が Waiting になった。距離 9 で Roam に戻った。
3. StarRelay に切り替え、同名の Toby にステートがなく、Player の登録一覧に OniTaiji.Field がないことを確認。OniTaiji に戻り TrialHero を再読込した。
4. 保存プロセスを終了し、一時コピーの Field/Layout.json で Toby と最初の Noriko をそれぞれ差し替えた。新しいプロセスで両キャラクターを一覧から読み込み、編集時のデータを再シリアライズした内容と一致した。プレビューとゲーム切り替えも再実行した。
5. 本編の FieldScene を初期化し、TrialGuide の生成と Player に Combat があり Battle がないことを確認。120 回更新後、Combat に強制遷移して次の更新でも維持された。

## Phase 9.2 で追加した比較

TrialHero の Combat に、入力ごとに呼び出し回数を記録して heal を返す検証専用 Lua を割り当てる。プレビューを止めて Force state を予約し、Step で Combat に入る。次の Step で同じ入力を 2 回渡し、Lua の呼び出しが 1 回、MP 消費が 25 であることを検査する。停止中は経過時間、MP、待ち時間が変化しないことを確認する。本編の FieldScene では同じ入力を 1 回渡し、更新後の状態、MP、待ち時間をプレビューと比較する。

## Phase 9.3 で追加した共有モジュールの復旧確認

一時コピーで Near と Far に個別の Lua を割り当て、両方から TrialShared.lua を読み込む。両状態に一度ずつ入った後、停止中に共有モジュールから存在しない TrialMissing.lua を要求する。

- 実行中の Near は直前の版と self を維持する。エディタが参照するソースは旧版、保存済みファイルは失敗した版のままになる。
- TrialMissing.lua を作成すると自動で再読み込みし、経過時間と遷移履歴を維持したまま Near の計算結果が 4 から 5 に変わる。
- Far は次の入場で自身の数値設定を使って結果が 8 から 9 に変わる。Far の数値だけを変えると 12 になり、Near の再読み込みは予約されない。

## Phase 10 で追加したゲーム切り替えの確認

[StarRelay の師匠](../../Game/StarRelay/README.md) を使って、ゲーム固有の C++ 行動、遷移条件、Lua 通知を検証した。ToyKit と Character Designer の変更は不要だった。

- [StarRelayTests](../../tests/Game/StarRelayTests.cpp) で、行動と条件を順に登録し忘れた場合に未登録の ID が分かること、Lua 関数を渡さなかった場合に関数名が分かること、スクリプトがない場合にファイル名が分かることを確認した。
- GL と Vulkan で OniTaiji から StarRelay に切り替え、シーンを作る前にプレビュー単独で境界距離、追跡時間、対象消失、再入場、範囲外への移動を確認した。続いて RunScene を初期化し、配置と HUD の検査、1 回の更新と終了を実行した。
- OniTaiji に戻った後、StarRelay の行動と条件は NPC の候補に含まれず、各ゲームの API 一覧には他方の固有関数が含まれなかった。画面上での手動確認は下記の残確認に含む。

## Phase 11 で追加した Enemy と Companion の確認

OpenGL と Vulkan で以下を確認した。

- GameplaySmoke で Cactoro の巡回・戦闘・帰還と Ninja の追従・戦闘・合流を確認。標的の消失と再発見、追従時の移動量、被弾中の経過時間、死亡時の一度だけの遷移、再出現時の履歴初期化を検査する。
- Character workflow で Field に v10 の Cactoro と Ninja、v9 の Bunny と TrialFollower を同時に生成し、更新を確認する。TrialFollower はテスト用の一時プロジェクトだけに追加する。

## 初回の計測値

macOS、Apple M4 Pro、Debug。再読込プロセスで各 1 回の参考値。プレビュー欄は両テストの生成・動作確認とゲームの往復を含む。Tick は固定刻み 1/60 秒で 120 回の平均。描画やアプリ全体のフレーム時間は含まない。

| バックエンド | プレビューと切り替え | Field 初期化 | Field.Tick 平均 |
| --- | ---: | ---: | ---: |
| GL | 120.2 ms | 337.5 ms | 12.6 µs |
| Vulkan | 129.1 ms | 349.8 ms | 15.8 µs |

## 画面での残確認

Vulkan で [Character Designer](designers/character.md) の起動とモデル表示を確認した。操作ツールのクリックに ImGui が応答しなかったため、以下は未確認。自動テストでは保存とプレビューの実装を直接呼び、配置には JSON を使った。

- 検証用コピーで上記 2 体を画面から別名保存し、再起動後に一覧、初期状態、遷移先、Lua のパスと値の表示を確認する。
- Game で StarRelay に切り替え、OniTaiji の候補や編集内容が画面に残らないことを確認する。
- シーン編集画面で 2 体を配置して保存し、本編を通常起動する。敵への接近で Combat に入り、離れると Field に戻ることと、NPC の反応を確認する。
