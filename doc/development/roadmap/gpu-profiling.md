# GPU プロファイリング導入計画

起点は main の `9329a980`、ブランチは `codex/gpu-profiling`。[Render Graph](render-graph.md) の実行区間を使い、F3 で GPU がどの処理に時間を使ったかを確認できるようにする。計画書を先にコミットし、Phase 0〜4 を個別に検証・コミットする。

## 計測の契約

- 両バックエンドで共通の結果を公開する。Vulkan から着手し、OpenGL は実行時にタイマーの利用可否を確認する。非対応や計測失敗でも描画を続ける。計測は初期 OFF。F3 内の明示的な切替で有効化し、モニターを閉じたら記録を止める。
- GPU Frame は対象コマンド列の先頭と末尾のタイムスタンプ差。CPU の Update、Render、取得や提示の待ち、ディスプレイの表示時間とは区別する。GPU 内の重なりや隙間があり、各行の合計で全体を算出しない。空パスでも計測命令のコストが含まれる。
- 計測用に CPU・GPU を待たせない。完了した描画番号、計測セッション、区間名、添字と時間をまとめて公開する。未完了、欠測、非対応を 0 ms と区別する。遅着した古い結果で新しい表示を上書きしない。
- 記録先と区間情報はフレームごとに保持し、再利用されるグラフへの参照を残さない。上限付きで事前確保し、全体の終了位置を必ず予約する。超過時は詳細のみ省略して件数を示す。描画を省略しない。

| 表示区間 | 記録位置 |
|---|---|
| GPU Frame | VK は Upload または Compute 記録直前、GL は最初の描画区間の直前から、最終色区間を閉じた直後まで。EndFrame の送信・Swap は外す |
| Upload | Vulkan の一括転送とバリア。保留中の要求がある通常フレームのみ。[転送管理](gpu-resource-uploads.md)を参照 |
| Compute | VK の RecordAll と後続バリア。処理がある場合のみ。グラフ外の GL 更新は含めない |
| Capture[n] / Shadow | 採用済み要求ごと、影はカスケードをまとめて 1 区間 |
| Background / Sky / World / OverlayScreen | 実行されたノードごと。色区間を開く処理は先頭、閉じる処理は末尾に含める |
| Post[n] | 有効な段の元の番号を維持。stage1 単独は Post[1] |
| UI / Fade / Overlay | 外部 Overlay の記録まで含め、計測結果は後続フレームで表示 |

Queue と Restore は独立した GPU 行にしない。計測のために描画区間を分割したりバリアを追加したりしない。時間は区間の目安であり、シェーダー単独の実行時間や GPU 使用率を示すものではない。

## Phase 0　能力調査と比較基準

- [Draw](../../../ToyLib/src/Render/IRenderer_DrawPass.cpp)、[VK のフレーム処理](../../../ToyLib/src/Render/VK/VKRenderer_Frame.cpp)、GL の Swap、[F3](../../../ToyKitGear/src/GearDebug/DebugMonitor.cpp) の順序を記録。描画をスキップした更新と送信済みフレームを区別する。
- VK は使用キューファミリーの timestampValidBits、timestampPeriod、GL は QueryCounter、64 bit 取得、カウンター有効ビット数と実測値を確認。M4 Pro の MoltenVK と GL 4.1 で、短い区間が同値になる頻度、結果の遅延、並列に保持できるフレーム数を調べる。
- Release の Field と First Light で解像度、VSync、シードと計測区間を固定。ウォームアップ後の CPU フレーム時間、Render、待ちの中央値と p95、描画回数、基準画像を保存する。

完了条件はバックエンドごとに詳細計測、全体のみ、非対応の判断基準と比較手順が決まること。短い区間の精度が不足する環境で詳細表示を強制しない。

## Phase 1　共通の区間定義と結果管理

- ToyLib に GPU 計測専用の結果型と有効化・参照 API を追加する。毎フレーム初期化する RenderStats と分け、ToyKit から内部 RenderGraph や GPU ハンドルを参照させない。
- Draw のノード実行前後に共通の記録位置を設ける。Present の前に全体を閉じ、開始失敗時は未完の結果を破棄。OFF 時にクエリ発行、ラベル文字列生成、フレームごとの追加確保をしない。
- RenderTests の模擬記録で影 OFF、Capture 複数、空シーン、ポスト 0・1・2 段、Overlay、上限超過、失敗・再開、遅着と ON/OFF を検査する。

完了条件は計測有無で描画イベント列が不変で、すべての開始と終了が対応し、異なるフレームの結果が混ざらないこと。

## Phase 2　Vulkan のタイムスタンプ

- [VKFrameContext](../../../ToyLib/src/Render/VK/VKFrameContext.cpp) のフレームスロット単位で timestamp query pool と記録情報を管理する。取得画像番号を使用しない。コマンド記録開始後、描画区間外で使用範囲をリセットし、vkCmdWriteTimestamp2 で境界を記録する。計測点のステージとその意味を文書化する。
- 既存の inFlight フェンス完了後、次の再利用前に送信済みの範囲だけを 64 bit で取得する。WAIT フラグは使わない。利用不可なら欠測とする。有効ビット幅で折り返しを処理し、差分 × timestampPeriod ÷ 1,000,000 で ms に変換する。
- 送信成功時に結果を確定対象にする。送信失敗と送信後の Present 再作成を区別する。計測 OFF、再作成、終了でも使用中のプールを破棄しない。[GPU 寿命管理](gpu-resource-lifetime.md) に従う。

完了条件は有効ビットの境界値テスト、Compute 併用、リサイズ・VSync 切替・再初期化で同期検証エラーがなく、追加の待機がないこと。

## Phase 3　OpenGL と F3 表示

- GL は GL_TIMESTAMP の開始・終了ペアを複数フレーム分循環利用する。GL_QUERY_RESULT_AVAILABLE を確認してから 64 bit の差分を ms に変換。未回収の枠しかない場合は計測をスキップし、コンテキスト破棄前に解放する。
- F3 の Performance に GPU 計測スイッチと折り畳み可能な一覧を追加。全体、パス別 ms、結果の描画番号と遅延、欠測・非対応を表示する。CPU Render の意味を維持し、同じ結果を履歴へ何度も登録しない。
- OverlaySmoke で表示切替、非対応の代替表示、再度開いたときの履歴リセットを検証。F3 の描画自体が Overlay の計測に入ることを明記する。

完了条件は GL・VK 共通の表示で計測範囲の違いが分かり、未対応環境でも F3 と通常描画が動くこと。

## Phase 4　回帰検証と負荷比較

- CMake Debug・Xcode Debug で両対応版と VK 専用版をビルド。CTest は両構成、MaterialSmoke・PointComputeSmoke・OverlaySmoke・FirstLightSmoke は両対応 GL・VK と専用 VK で実行。計測切替、同一描画先への複数 Capture、終了時の回収保留ゼロを確認する。
- Release VK の GraphicsBaseline.py と PushBaseline.py で F3 を描画せずに計測を切り替え、基準画像 10 枚、Field の描画回数 441・443・279、RTT 各 14 を確認する。
- Phase 0 と同条件で未導入、OFF、全体のみ、詳細の負荷を比較。表示負荷は別に測る。欠測率、計測粒度と変動幅を記録し、有意な退行時は原因を切り分ける。VSync や表示側の上限で FPS が揃う場合も CPU 時間を比較する。
- 開発ドキュメントと F3 リファレンスに計測範囲、読み方、実機別の制約、未検証環境を記録する。

完了条件は描画結果が維持され、計測 OFF 時の負荷と ON 時の観測コストを説明できること。

## 今回の範囲外

転送の非同期化、フレーム待ちの改善、描画順やブレンドの変更、個別 Draw Call の計測、複数キュー間の時刻同期、外部プロファイラー連携は別途扱う。

## 実施記録

### Phase 0

- macOS M4 Pro の Vulkan ドライバーは KosmicKrisp (Mesa 26.3.2)。MaterialSmoke の検証用コピーで graphics family は 64 bit、1 tick 約 41.67 ns。2 スロット後のフェンス完了時に 25/25 件取得。隣接命令の差は 25/25 件ゼロだがフレーム全体は全件正。実描画で区間差を再検査し、同値の区間は分解能未満として表示する。
- GL 4.1 は GL_TIMESTAMP が 0 bit、GL_TIME_ELAPSED が 32 bit。後者は次フレームに 26/26 件取得できたため、全体のみの代替経路を採用する。両方が無効なら非対応。
- Release VK、1280×720、VSync ON。既存の GraphicsBaseline と PushBaseline の固定入力で画像 10 枚と Field の回数が一致。ビルド先の Application に計測を追加し、20〜89 回目の Draw 終了間隔、Render、待ちの中央値/p95 を ms で記録。Field は 16.560/18.483、1.112/2.519、14.681/15.422。First Light は 16.646/17.677、0.196/0.532、13.121/16.522。Draw 呼び出し番号と GPU に送信した番号は区別する。

### Phase 1

GpuProfiler は 32 区間と全体用の 2 点を確保する。描画番号とセッションで結果を選別し、RenderStats とは独立して保持。RenderTests で記録順、失敗、上限超過、OFF、遅着、有効ビットの折り返しを検査。GL・VK MaterialSmoke とも成功。

### Phase 2

- VK は各スロットのフェンス完了後、次の記録の冒頭で送信済みのクエリだけを取得する。ALL_COMMANDS で先行コマンドの完了側を観測。送信成功を Present の成否から分離し、OFF 時は既存の送信の結果を破棄する。
- KosmicKrisp の MaterialSmoke では World が 0、Fade が 0.428 ms と同一描画区間の最後に時間が集中。誤った帰属を避け、このドライバーでは色描画区間ごとにまとめる。再測定例は全体 1.681、Capture 0.166、Shadow 1.341、Scene + UI 0.173 ms。追加の描画区間や待機は設けない。
- RenderTests、MaterialSmoke、PointComputeSmoke で送信、Compute 計測、再作成と回収を確認。同期検証エラーなし。

### Phase 3

- GL は 4 枠を上限に空きスロットを再利用し、最後の結果が利用可能になってから読む。GL_TIMESTAMP が使えない M4 Pro は GL_TIME_ELAPSED で全体のみ。MaterialSmoke の取得例は 0.534 ms、欠測 0。
- F3 の Performance に GPU profiling と Details を追加。最初の結果の後は約 0.25 秒ごとに更新し、同じ時刻は unresolved と表示。GL・VK の OverlaySmoke で有効化、F3 を閉じた際の停止と再表示時のリセットを確認。

### Phase 4

- First Light の GPU → CPU 切替で、単発の読み戻し中に通常フレーム用タイムスタンプを記録してクラッシュする問題を検出。FinishComputeForReadback を計測対象から外し、FirstLightSmoke で計測中の読み戻しが描画番号を進めないことを検査する。修正後は Release の同じ切替を通過し、詳細計測中も基準画像 10 枚が一致した。
- MaterialSmoke では同一 RT への 2 件の Capture を別の添字で検査。RenderTests は非対応、全体のみへの切替、欠測カウンターのリセットを検査する。
- [F3 の操作と読み方](../../reference/toylib/12-engine-developer.md#gpu-時間の読み方)。GPU クエリを使わない CPU の目安として、Debug の OverlaySmoke に計測を挿入。結果取得後に GPU 欄の ImGui コマンドを構築する時間の中央値は GL 4.90 µs（16 回）、VK 11.13 µs（15 回）。パネル全体や GPU の描画時間は含まない。

#### 再計測手順

1. Release の GraphicsBaseline.py と PushBaseline.py が作る検証用 Application の RunLoop 開始時に SetGpuProfileMode で Off、Frame、Passes をそれぞれ指定する。F3 は閉じておく。Field は固定ステップ、First Light は seed 42 とスクリプトの固定カメラを使う。
2. Draw 終了時点を SDL_GetPerformanceCounter で記録し、前回終了からの間隔、RenderTimeMs、GetFrameWaitTimeMs を出す。20〜89 回目の 70 件について中央値と昇順 67 番目を取る。画像取得のための同期を含むため通常プレイの FPS とは区別する。
3. 描画結果と GPU 時間のリグレッションを別々に確認する。GPU 計測の有効化で描画結果が変わらないか、画像と Field の描画回数を照合する。結果が返るまでの遅れと欠測は GetGpuProfile() から読む。

#### 最終結果

- CMake Debug、Xcode Debug は GL・VK 両対応版と VK 専用版で成功。CTest は各 20/20。MaterialSmoke、PointComputeSmoke、OverlaySmoke、FirstLightSmoke は 3 構成で 12/12。Vulkan の同期検証エラーなし。全終了ログで回収保留は 0。
- Release VK の 3 モードを順方向と逆方向に実行。各回とも画像 10 枚の SHA-256 が一致し、Field の描画回数は 441、443、279、RTT 各 14。結果の取得遅延は通常 2 フレーム、ログの最終観測時点で欠測 0。M4 Pro 以外、Windows・Linux、GL のパス別タイマーは実機未検証。

以下は 2 回分を合わせた 140 件の中央値/p95（ms）。GPU 列は 20、40、60、80 回目に取得済みの 2 回分計 8 件の中央値で、全フレームの統計ではない。

| シーン | モード | 終了間隔 | CPU Render | 待ち | GPU |
|---|---|---|---|---|---|
| Field | OFF | 16.770/19.888 | 1.559/4.016 | 13.655/15.242 | — |
| Field | 全体 | 16.712/19.943 | 1.407/4.203 | 13.858/15.255 | 2.169 |
| Field | 詳細 | 16.692/20.069 | 1.446/4.321 | 13.714/15.142 | 2.832 |
| First Light | OFF | 16.696/17.347 | 0.464/0.586 | 12.749/15.656 | — |
| First Light | 全体 | 16.663/17.301 | 0.514/0.660 | 12.543/15.893 | 0.250 |
| First Light | 詳細 | 16.643/17.386 | 0.532/0.632 | 12.031/15.866 | 0.434 |

VSync ON の終了間隔は約 16.7 ms に集中した。詳細モードでは GPU 観測値が全体のみより Field で約 0.66 ms、First Light で約 0.18 ms 大きかった。区間の記録自体が実行に影響し得るため、全体の負荷を見るときは Details を外す。異なる試行間の差には負荷の変動も含む。

Phase 0 に対して OFF 時も CPU Render が大きかったため、同じ最終版ライブラリで Draw と VKRenderer_Frame の実行部分だけを導入前のコードに差し替え、End の引数を合わせた対照ビルドを追加した。対照 → OFF の再測定で CPU Render 中央値は Field 1.572 → 0.998 ms、First Light 0.427 → 0.460 ms。導入前の実行部分でも Phase 0 との差が出た。今回の試行だけで OFF 時の差を計測処理に帰属することはできない。
