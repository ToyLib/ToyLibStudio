# ToyLib の視界判定と ToyKit のロックオンの整理計画

作業ブランチは `codex/sensor-lockon-refactor`。起点は Companion 統合後の main（`f9e6da9d`）。Phase 4 までの改修内容と検証結果を記録する。

## 目的

ToyLib は視界に入った対象と距離を返す。ToyKit は観測者ごとに候補と選択中の相手を管理し、表示に反映する。OniTaiji と Character Designer を主な動作確認先とする。TestRPG 固有の挙動を維持するための互換分岐は増やさない。

改修前は SensorComponent と Humanoid が共有の Collider に表示状態を書き込んでいた。Phase 3b で [LockOnController](../../../ToyKit/src/KitCharacter/Combat/LockOnController.cpp) が対象の [Prefab](../../../ToyKit/src/KitWorld/Prefab/Prefab.cpp) にマークを反映する構成に移行した。

## TestRPG の削除条件（全工程共通）

TestRPG はビルドが通る間は残す。ToyLib / ToyKit の改修で TestRPG がビルドできなくなった時点で、互換対応を加えずに `Game/TestRPG` を削除する。環境や他のゲームに起因するビルドエラーは削除の理由にしない。

削除は独立したコミットで扱う。[ランチャー一覧](../../../cmake/GenerateGameFactories.cmake) は Entry.h、[CMake](../../../CMakeLists.txt) は Game 以下の cpp と各 Assets を別々に検出する。Entry.h だけを外してもビルドと配布は続く。Xcode の同期対象、資料の参照先、クリーンビルド後の配布物も確認する。

## 変更の分け方

各段階で GameApp をビルドし、先に追加した回帰テストを実行する。下表の単位でコミットし、途中でも動作確認できる状態を保つ。

| 順序 | 主な変更先 | 完了判定 |
|---|---|---|
| 1. 現状の確認 | tests、CMake、検証手順 | 現在の挙動を再現でき、期待する変更点と既存の仕様を区別できる |
| 2a. フィルター | ToyLib の PhysWorld、SensorComponent | 組み合わせ条件を単体テストし、既存の検索結果を維持できる |
| 2b. 検知条件の移行 | ToyKit の Prefab、HumanoidDesc、CreatureDesc、Player、Companion、CharacterFactory | 本体だけが候補になり、一般 NPC の逃走条件が変わらない |
| 3a. 選択処理の抽出 | ToyKit の KitGameplay/Agent/LockOnController、Humanoid | 既存の表示経路のまま選択と解除のテストが通る |
| 3b. 表示の移行 | ToyKit の Prefab、Humanoid、LockOnController | Collider の表示状態を読まずに候補とロックを描画できる |
| 4. 旧処理の撤去 | ToyLib の SensorComponent、ColliderComponent と ToyKit の SetupSensor | 旧 API の参照がなく、クリーンビルドと統合確認が通る |

## 実施順と完了条件

### 1. 検証項目を移す

- Hero の左右切り替え、Wolf / Shiro の候補・ロック表示、Stan の追従を棚卸しする。OniTaiji の Momotaro、Cactoro、Ninja で再現できる項目と、単独の確認が必要な項目に分ける。特に候補画像のみの相手、対象消滅、シーン終了時の参照を確認する。
- 一時テストで確認してきた視界・対象選択・寿命のケースをリポジトリに残し、再実行手順を記載する。

最初に `tests/` に描画不要の判定テストを置き、CMake のテスト用ターゲットから実行できるようにする。通常の GameApp へテスト用 main を混入させない。実機での確認が必要な描画・カメラ・入力は、下記の統合確認に手順と結果を追記する。

- **基準として維持する挙動** — 攻撃中の切り替え制限、見失い猶予、撃破時のみの自動再選択、強制退場時の解除、FireBall の発射時の個体識別。
- **意図して変える挙動** — 本体と同じチームの攻撃 Collider が候補に混ざる場合や、同じ個体が複数候補になる場合を排除する。修正の段階で該当ケースをテストに追加する。

#### Phase 1 の実行記録

リポジトリ直下から実行する。通常構成では BUILD_TESTING は OFF。ON では GameApp と [SensorTests](../../../tests/ToyKit/SensorTests.cpp) が main を除く C++ オブジェクトを共有する。ビルドにはゲームと同じ依存ライブラリが必要。テストはウィンドウを開かず、アセットも読み込まない。

```sh
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build --target GameApp ToyLibTests ToyKitTests StudioTests GameTests -j 8
(cd build && ctest --output-on-failure -R '^SensorTests$')
```

macOS Debug で TestRPG を含む GameApp のビルド成功、CTest 1/1 成功。次の 5 ケースを実行した。

- Visibility — センサー未設定、自身の除外、近距離の視野角免除、正面の距離上限、複数 Collider の個別無効化、退場後の検知結果。
- EnemySelection — 最近傍、現在の相手の維持、距離制限、味方・攻撃判定・無効化・撃破・退場の除外。
- PlayerTeamSelection — プレイヤーと味方の選択、飛び道具と本体に付随する攻撃判定の除外。
- IndependentObservers — プレイヤーの候補表示と、AI が見失い再検知した際の Locked 維持。現段階では Locked を直接設定する。Phase 3 で選択処理を経由する検証に置き換える。
- TargetLifetime — 破棄直後の古い検知結果と同一アドレスでの再生成。FireBall 自体の命中判定は統合確認で扱う。

### 2. ToyLib の視界フィルターを明確にする

- [PhysWorld::QueryView](../../../ToyLib/src/Physics/PhysWorld_Utility.cpp) に anyOf、allOf、noneOf の条件を用意する。指定した条件はすべて満たすものとし、各ゼロ値は制限なし。従来の flagMask は anyOf 相当として呼び出し元を移す。
- 敵の本体は ENEMY_TEAM と HURTBOX、味方の本体は PLAYER_TEAM と BODY を同一 Collider に要求する。攻撃判定と FireBall を候補から除く。複数 Collider の個体は表示・選択時に一個体として扱う。
- 視野角、近距離の全方向検知、遮蔽物、自己除外、無効 Collider、ゼロマスクの回帰を確認する。衝突応答や RayCast の仕様変更は含めない。

フィルターは Collider ごとに評価し、別々の Collider のフラグを合算しない。視界の設定から QueryView まで同じ条件を渡す。遮蔽物の losBlockMask は独立して扱う。

| 利用箇所 | 必要なフラグ（allOf） | 除外（noneOf） |
|---|---|---|
| Player のロックオン・Companion の索敵 | C_ENEMY_TEAM と C_HURTBOX | C_HITBOX |
| 動的索敵の Enemy | C_PLAYER_TEAM と C_BODY | C_HITBOX |
| 一般 NPC・固定対象 AI | 既存マスクを anyOf に引き継ぐ | 追加なし |

[CharacterFactory](../../../ToyKit/src/KitCharacter/CharacterFactory.cpp) の ConfigureAIBody は敵と一般 NPC が共有している。動的索敵向けの条件は生成側で明示し、Noriko が Ninja から逃げないことを確認する。活動状態、撃破判定、Nearest / LowestHp は ToyKit に残す。

#### Phase 2b の実行記録

- ToyKit の visionFilter に ViewFilter を渡す。Player と Companion は EnemyBodyFilter、動的索敵の敵は EnemyVisionFilter(PlayerTeam) を使用。一般 NPC と固定対象 AI は従来の C_BODY 条件を維持する。左右選択の候補は Actor ごとにまとめる。
- Hero、Shiro、Wolf が削除済みの visionTargetMask を参照してビルドに失敗したため、TestRPG を 343c64ef で削除。Xcode は Game フォルダ同期で個別登録なし。新規ビルドの GameFactories.h と配布先 Game に TestRPG が含まれないことを確認した。
- macOS Debug の既存・新規ビルドで GameApp と SensorTests が成功。CTest 1/1、内部 9 ケース。攻撃 Collider と飛び道具の除外、固定対象の逃走判定を含む。
- 一時検証アプリで通常フィールド・雪原に同じ配置を作り、Cactoro の Ninja 検知、撃破後のプレイヤーへの切り替え、同士討ちなし、Ninja だけが見えるときの Noriko の待機を確認した。左右切り替えの重複排除と表示の目視確認は未実施。

### 3. ToyKit にロックオンを集約する

- Humanoid から候補の画面順、最寄り選択、左右切り替え、解除距離、見失い猶予、撃破後の再選択を LockOnController に移す。Humanoid の入力用 API は委譲に切り替える。AI の TargetSelector は画面座標を使わず独立させる。
- 継続参照は TargetHandle で保持する。命中位置や追尾位置が必要なときだけ有効な本体 Collider を解決し、OniTaiji の魔法が別個体へ乗り移らないことを確認する。
- 候補・ロック表示は操作中の観測者の選択結果から描画する。AI の出入り、観測者の破棄、対象の死亡・退場で他者の表示を変更しない。複数視点の描画そのものは今回の対象外。

#### 3a. 選択状態の所有者

`Humanoid` がロックオンを有効にした個体ごとに Controller を持つ。Controller は候補一覧、選択中の TargetHandle、Free / Locked / Retargeting、猶予タイマーを管理する。入力、カメラ、移動、攻撃モーション、状態変更の Signal は Humanoid に残す。更新と入力時の候補再取得が同じ選択処理を通るようにする。

- 左右切り替えには投影済みの画面 X、最寄り判定にはワールド距離を使う。対象の一時的な視界外と、破棄済み Handle を区別する。
- [Momotaro](../../../Game/OniTaiji/src/Momotaro.cpp) の GetLockedTarget 利用箇所と、OrbitMove の中心 Actor を点検する。対象が消滅したら古い Collider を読まず、カメラ・移動側の参照も解除する。
- 破棄と同じフレームに入力があった場合、同一座標への再生成、見失い猶予中の再検知をテストする。

#### Phase 3a の実行記録

- [LockOnController](../../../ToyKit/src/KitCharacter/Combat/LockOnController.cpp) は対象を TargetHandle で保持し、Prefab が TrackCollider で登録した本体だけを選ぶ。画面 X の投影は Humanoid から渡す。表示は Phase 3b まで Collider の TargetState を使う。
- OrbitMoveComponent は移動時に中心を解決する。対象の破棄時は次の移動更新で中心を参照せず、Humanoid の更新で解除を通知する。撃破時の再選択待ちに限りカメラの Free 通知を保留する。
- GameApp ビルド成功。SensorTests は 12 ケース。LockSelection、LockGraceAndDistance、LockLifetime を追加し、IndependentObservers も実際の選択処理を経由するようにした。
- 一時検証アプリで Toby が Cactoro をロックし、FireBall 発射後に対象を破棄。同フレームの左右入力、同じ位置への再生成、手動再選択、解除を確認した。固定フレームでの再選択には成功・失敗の両方があった。投影ログでは画面上端付近から画面外への移動を確認。失敗した瞬間の座標は未記録。センサー内でも投影できない間は新規選択せず、既存ロックには猶予を適用するケースを自動テストに追加。再検知を確認してから入力し、弾の更新時間を固定した検証では通常フィールド 2 回、雪原 1 回で成功。各回でモード通知は Free → Locked → Free → Locked → Free、追尾処理は発射時の個体 ID のみ。画像とカメラの目視確認は未実施。

#### 3b. 表示状態の受け渡し

操作中の Controller だけが前回と今回の候補の差分を対象 Prefab の表示に反映する。離脱・解除・観測者の破棄時には前の表示を消す。候補画像のみ、ロック画像のみ、画像なしでも選択結果は変えない。移行した時点でセンサーの表示更新を全経路で止め、旧処理と二重に書き込まない。

#### Phase 3b の実行記録

- 見失い猶予中はロック対象のハンドルを維持し、候補から外れた間はマークを消す。再検知でロック表示に戻す。手動解除時は候補に残る相手のみ候補表示に戻す。観測終了時はその観測者の表示だけを消す。
- ToyKit の SetupSensor から表示用引数を削除した。ToyLib の updateTargetState は既定値を false に変更し、リポジトリ内で有効にする呼び出しはない。旧 API と分岐の削除は Phase 4 で行う。
- macOS Debug で GameApp と SensorTests がビルド成功。CTest 1/1、内部 13 ケース。MarkerLifetime で観測者の交代・破棄・退場を確認した。
- 通常フィールドと雪原で一時検証アプリを実行。候補画像のみ、ロック画像のみ、両方、画像なしの各構成で、選択結果と実際のスプライトの IsVisible を確認した。Toby が Cactoro を選択・解除・再選択し、Toby の破棄でマークが消えることも確認した。描画結果の目視確認は未実施。

### 4. ToyLib からターゲット状態を除く

- 表示の移行後、SensorComponent の updateTargetState、表示用の前回・今回リスト、ColliderComponent の TargetState とアクセサーを削除する。GetNearestActor / GetBestTarget は利用箇所と定義を再確認して整理する。
- 検知結果の有効期間を明示し、回収済み Collider を参照しない。ToyLib 内にロックオン表示の書き込みが残っていないことを確認する。

撤去時は `rg 'TargetState|updateTargetState|GetNearestActor|GetBestTarget' ToyLib ToyKit Game tools` で残存参照を確認する。OniTaiji の JSON v8、Character Designer の保存形式、既存のシーン配置は変更しない。

#### Phase 4 の実行記録

- [SensorComponent](../../../ToyLib/src/Physics/SensorComponent.cpp) は視界検索だけを行う。候補・ロックの状態と旧アクセサーを撤去し、上記の検索を tests まで広げて該当なしを確認した。Collider の衝突相手リストは衝突処理で使うため維持した。
- GetHits() が返す span は次の Update またはセンサーの破棄まで有効。距離と角度は検知時点の値。対象に触れる直前に、検索した物理ワールドの ResolveViewHit(hit) を呼ぶ。登録番号が一致しない場合や無効な場合は nullptr。継続的な個体の参照には ToyKit の TargetHandle を使う。
- macOS Debug の新規・既存ビルドで GameApp と SensorTests が成功。CTest 1/1、内部 14 ケース。ColliderLifetime で登録解除、同一アドレスへの再登録、入力前の Component 破棄を検証した。
- 新規ビルドのオブジェクトを使用した一時検証アプリで、通常フィールドと雪原の両方で 4 通りの画像設定、Toby 破棄時のマーク解除、同士討ち防止、Ninja と Cactoro の相互ダメージ、Ninja 撃破後の再選択、Noriko の待機を確認した。
- 通常フィールド → 雪原 → 通常フィールドの各終了時に Cactoro へのロックを確認。各開始時に前のプレイヤー・対象のハンドルが解決されず、新しいプレイヤーが未ロックであることを確認した。
- Character Designer の行動テストで追従・追跡・攻撃・帰還、Nearest と LowestHp の選択を確認。既存 JSON v6・v7・v8 の読み込み、v8 の保存・再読込、Scene Viewer の登録と配置確認は一時データで実施。ゲームの設定ファイルは変更していない。

## 統合確認

以下は手動確認の手順。上記の自動確認と一時検証アプリで確認した項目を除き、実際のコントローラー操作・画面表示・カメラの目視確認は未実施。

1. TestRPG の Hero に相当する操作は OniTaiji の Momotaro で確認する。敵を左右に置き、L1 / R1 で切り替え、攻撃中にも同じ操作を試す。L2 を離して Cancel で解除し、カメラが戻ることを確認する。
2. Shiro の候補画像とロック画像の切り替えは Cactoro で比較する。Wolf は候補画像 target_scope.png のみ。候補画像のみの設定をテスト用に用意し、選択・解除時の表示を確認する。
3. Stan の追従に相当する確認は Toby の移動・停止を繰り返して行う。Ninja の追従に加え、敵への接近から戦闘終了後の帰還までを見る。
4. 敵を複数残してロックし、短時間の視界外、撃破、強制退場を別々に試す。猶予内は維持、撃破時のみ再選択、強制退場では解除を確認する。続いてロック中に雪原へ移動し、戻った直後の表示とカメラを確認する。

| 確認先 | 合格条件 |
|---|---|
| 通常フィールド | Toby がロック中に Ninja が同じ敵を検知・見失っても表示が維持される。左右切り替え、解除、撃破後の再選択が動く。 |
| 戦闘と再出現 | 近接・FireBall の反撃先、同士討ち防止、Ninja 撃破後の再索敵、同じ出現地点での別個体の識別が維持される。 |
| 雪原・シーン切り替え | 追跡・ロック中にシーンを切り替えても参照や表示が残らない。 |
| Character Designer / Scene Viewer | Nearest と LowestHp、追従・帰還、JSON v8 の保存と再配置、旧形式の読み込みが動く。 |

ActorHandle の導入、物理衝突のカテゴリとマスク、陣営間の敵対関係は、それぞれ影響範囲が異なるため後続の設計課題とする。
