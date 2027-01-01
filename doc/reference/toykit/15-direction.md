# Scene Editor の演出・戦闘タブ

対象のシーンで Scene Editor を開き「演出・戦闘」を選びます。編集中はゲームを停止し、保存した値はシーンに再入場したときに読み込みます。

## カットシーン

「カット ID」で演出を選びます。タイムラインの数字はショット番号、水色の下線は補間時間、黄色い線は効果の開始時刻、紫の帯は並列区間、白い線は再生位置です。黄色い線にポインターを重ねると効果名と時刻が表示されます。

「カメラプレビュー」をオンにして帯をドラッグするか、再生位置を秒単位で指定します。「再生」でカメラを進め、「一時停止」で画角を保ちます。各ショットの「ここへ移動」は補間が終わる時刻に移動します。プレビューをオフにするか別のタブに移ると元の視点に戻ります。

カメラと注視点は基準位置からのローカル座標です。配置 ID がある場合は Layout の下書きから座標を取得します。未指定の場合は「プレビューの原点」で一時的に合わせます。この原点は保存しません。補間にはゲームと同じ CameraTransition と SmoothStep を使います。プレビュー中はゲームを停止しているため、役者の移動、揺れなど作品側で加えるカメラ補正、音声、台詞、エフェクトは進みません。

### 食卓での確認

1. Village の VillageReturnSupper から開始し、演出・戦闘で Supper を選びます。基準位置は SupperTable です。
2. 第2ショットのカメラ、注視点、補間時間を編集します。3.6 秒から補間が始まり、7.5 秒で第3ショットに切り替わります。
3. Petal は Fall から Land までの並列区間です。初期値は 16〜20 秒で、カメラの切り替えをまたぎます。時刻の調整には同名のスライダーを使います。
4. 保存後に「再読み込み」で値を確認し、シーンに再入場して実際の花びらや湯気と合わせます。自動テスト `OniTaijiEventSmoke GL --supper-edit` は一時コピーのショットと字幕を変更し、再読み込みしたプレビューとゲームの視点、字幕の表示を確認します。帰村から夕食までの字幕変更は `--mercy-edit`、初期の文言は `--supper` で確認します。

鬼ヶ島の Unfold は災いの中心を基準にした変身演出です。Rumble は地鳴り、Roar は咆哮と波のエフェクトです。各ショットの長さには補間時間を含みます。追加・削除・並べ替えで全長を変えた場合は、効果の時刻も全長以内に収めます。

## ボス戦

Calamity と MagakageBoss の形態変更 HP を 1〜99% で調整します。確認用の最大 HP を変えると、切り替え時の HP をゲージと数値で確認できます。最大 HP 自体はキャラクター定義にあります。OniTaiji では次の形態が引き継ぐ HP にも同じ割合を使います。

## プロジェクトへの組み込み

[DirectionDocument](../../../ToyKit/include/KitScenario/Direction/DirectionDocument.h) に DefinitionPaths とシーン ID を渡し、Baseline から DirectionDesc を取得します。保存先は Scenes 配下の各シーンの Direction.json です。Save は座標、長さ、補間、効果の時刻、HP の範囲を検証し、外部変更があれば書き込みを拒否します。再読み込みで未保存の編集は失われます。

新規 ID はゲーム側で使用先を登録します。[AppendShots](../../../ToyKit/include/KitScenario/Cutscene/ShotSequence.h) に CutDesc、ローカル座標をワールド座標へ変換する関数、効果名から呼び出す関数への対応表を渡します。効果名は作品の定義に用意し、エディタで時刻を調整します。BattleDesc::TransitionHP で実際の最大 HP に対する下限を計算し、StopAtHealth に渡します。

## 並列区間と配置の検証

`CutDesc::origin` は基準位置の配置 ID、`CutDesc::parallel` は区間 ID から `ParallelDesc` への対応表です。どちらも任意です。各区間の `begin` と `end` は同じカットのキュー名、`target` は対象の配置 ID です。開始時刻は終了時刻より前に設定します。同じ対象を同時に動かす区間は登録できません。終了と次の開始が同時刻になる区間は登録できます。

`DirectionDocument::Validate(data, &layout)` は基準位置と対象が Layout の静的オブジェクトに一つずつ存在することも確認します。Scene Editor のチェックは下書き同士を照合します。保存時は演出と配置のどちらを編集する場合も、相手側の保存済みファイルと照合します。新しい配置を参照する場合は先に配置を保存してください。

## 台本の制約

CutRules は固定ショット数（shotCount、0 は可変）、必須キュー（required）、厳密な時刻順（order）、キューから終了までの最小秒数（minTail）を定義します。order 内の @0 は開始、@1 は第1ショット終了、@end は全体の終了です。固定数のカットではショットの追加と削除を表示しません。読込、編集中のチェック、保存で同じ制約を検証します。

字幕キューは CutRules の `captions` の記載順に時刻を増やし、カット終了より前に設定する。`AppendShots` は字幕のアクションを登録せず、HUD が経過時間と比較する。

`CutDesc::Time` はキュー名、開始 `@0`、第 N ショット終了 `@N`、全体終了 `@end` を秒に変換する。`Interval` は並列区間名から開始・終了秒を返す。対象は静的配置、NPC、仲間の targetId またはプレイヤーを表す `Player`。区間境界を効果にも使う場合だけ `AppendShots` に対応するアクションを渡す。

CutRules の objectTracks、npcTracks、companionTracks、playerTracks は種別ごとの必須区間名を指定する。requireOrigin で原点を必須にし、sameTarget で同じ配置を使う区間を組にする。読み込みと保存時は保存済みレイアウトと照合する。

CutRules の leadInCue に指定したキューは最初のショットまでの待機秒数を指定する。CutDesc::LeadIn() は省略時に 0 を返す。Duration() とショット終端は待機を含み、字幕と効果はカット開始からの絶対秒で指定する。

DirectionDocument::LoadMode::Edit は構造を検証し、配置の照合を編集対象の Layout に委ねる。既定の Runtime と保存時には保存済み配置を照合する。

CutDesc::CaptionIndex(elapsed) は経過時刻までに通過した必須字幕キューの個数を返す。先頭は 0、キューの時刻ちょうどで次の字幕に進む。

ShotDesc::tracking があるショットは eye をワールド座標、target を subject の配置からの相対座標として解釈する。travelEye は直前の視点からの移動、destination は対象の終点マーカーを指定する。leadZ は注視点の初期補正、bobHeight と angularSpeed は上下動の振幅と角速度。SampleShot は経過時間と区間進捗から視点・注視点・対象位置を返す。

npcShots、objectShots は追従を必須にするショット番号（0 始まり）を種別別に指定する。movingShots は終点マーカーも必須にする。配置解決後の始点・中点・終点で視点と注視点の一致を検査する。

AppendShots は渡されたアクションのキーだけを効果として登録する。字幕と待機は専用フィールド、区間は parallel の参照、残りの時刻は移動・姿勢などの制御に使える。

trackOrder は前の区間の終了が次の開始を越えないことを検証する。gapCues は指定した二つの区間の間（両端を除く）にキューを制限する。

CaptionAt は captions の順に字幕を選び、境界時刻から次の行を返す。無字幕の区間には空文字を置く。字幕本文は各カットの captionLines に置き、Designer で編集できる。字幕を使う場合、行数が境界数 + 1 と異なるデータは読み込み・保存時に拒否する。

Phases.json の Scenario.Finished 遷移に afterCut を指定すると、登場演出の完了時に PhaseDefinition::ScenarioAfterCut で filter.eventID の会話を取得できる。同じフェーズ内でカット名は一意とし、終了は 1 回だけ待つ。

subjectTypes で追従対象の型、presentIn で NPC が必要なフェーズ、interactIn で操作と遷移が必要なフェーズをショット番号に対応付ける。ValidatePhases は演出の読み込み・保存とフェーズ保存で参照を検証する。

登場カットの rules.dialoguePhase は会話を開始するフェーズ ID。Flow Designer の Scenario.Finished 遷移で「会話の直前のカット ID」を指定する。保存時と実行時に afterCut と相互照合し、未指定・別フェーズ・存在しないカットを拒否する。

作品側で移動・揺れを加えるカットは基本構図だけをプレビューする旨を表示する。fixedBlends のショットはゲーム側が補間を制御するため、blend は 0 に限定する。

夕食の字幕は Seat から Quiet まで順に切り替える。冒頭・Silence・Quiet の区間は空文字にする。Steam は字幕と独立した効果で、花びらの区間は Petal が参照する。

字幕が必要なカットには rules.requireCaptions を指定する。境界と本文の両方を消したデータも拒否する。字幕を持たないカットの CaptionAt は空文字を返す。

afterCut と PhaseStart は同じフェーズに設定できない。会話 ID や遅延が異なる場合も、登場演出の完了を待つフェーズでは afterCut だけを使う。

interactIn の各フェーズには shot（対象のショット番号）、count（必要な操作回数）、next（遷移先）を指定する。対象の操作に一致する遷移は一つに限る。

「上へ移動」は補間が固定された位置と通常の位置の間では使えない。同じ種別の位置同士では補間値を含めて入れ替える。

DirectionDocument::ValidateReferences は演出と配置・フェーズ間の参照を検証する。配置やフェーズの下書きを渡すと、指定したデータだけを置き換えて検査する。Flow Designer の「演出参照を検証」とフェーズ保存は PhaseFile::ValidateDirection を使う。
