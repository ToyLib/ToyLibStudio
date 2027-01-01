# Action プリセットと呼び出し ID の分離

実装前の設計と移行記録。調査基準は main の 5b64d8cb、Character v16。[現行の Action 一覧](action-presets.md) と併せて参照する。以下の型・形式は実装前の提案。

## 1. 一つのプリセットから複数の技を作る

**Behavior は何を要求するかを ID で指定し、ToyKit はその ID に設定されたプリセットから実行処理を作る。** 一つのキャラクターが同じプリセットを複数回使える。

| 呼び出し ID | プリセット | モーションキー | 用途 |
|---|---|---|---|
| ToyKit.Melee | Melee | attack | 標準の近接攻撃 |
| OniTaiji.TripleThrust | Melee | tripleThrust | 猿吉の三段突き |
| OniTaiji.SpinSweep | Melee | spinSweep | 猿吉の回転攻撃 |
| ToyKit.FireProjectile | FireProjectile | shoot | 桃太郎の火球 |
| OniTaiji.Momotaro.Heal | Heal | cast | 桃太郎の回復 |

上表は移行後の例。猿吉の 2 キーはモデルのクリップを確認して追加する。攻撃する順番・距離の判断は Behavior、判定や割り込みは Action、クリップ番号はキャラクターの MotionTable が持つ。プリセット名を変えても ID と要求引数の契約が同じなら Lua は変更不要。

```lua
local result, handle = ctx:request("OniTaiji.TripleThrust")
```

## 2. 現在の登録経路と変更点

| 現在 | 課題 | 提案 |
|---|---|---|
| [RegisterActions.cpp](../../ToyKit/src/KitCharacter/Actions/RegisterActions.cpp) でロール別に Make 関数を呼ぶ | 実装内に ID が埋め込まれている | ロールごとの標準割り当てを生成し、明示設定と同じ解決処理へ渡す |
| CharacterDesc::actions と RegisterSkills、[PlayerSkills](../../ToyKit/include/KitCharacter/Skills/PlayerSkills.h) | Player に限定。Melee は標準登録を後から差し替える | 技設定を型付きの割り当てへ移す。設定の合成後に一度だけ登録 |
| rush、projectileAttack、flight | 単独技と複数 Action の共有設定が混在 | Rush と ProjectileAttack は割り当てへ移す。飛行能力や照準の共有状態はグループで保持 |
| [CharacterModule::Action](../../ToyKit/include/KitCharacter/Module/CharacterModule.h)、作品の binders | 宣言と実行時の組み立て方が異なる | モジュールもプリセットを提供し、個体への関連付けは共通手順で行う |
| [BossActions.h](../../Game/OniTaiji/src/BossActions.h) | キャラクター名・モデル内のクリップ名で使える技を判定 | 通常の打撃から順に Melee とモーションキーへ移す。特殊な対象管理は作品側に残す |

現行の SkillDesc::type と id はすでに別項目。この仕組みを全ロールに広げ、登録後の ID 判定と二重登録を解消することが主な変更になる。

## 3. 型とデータの境界

| 型の案 | 寿命と責務 |
|---|---|
| ActionPresetSpec | 作品のカタログ単位。安定したプリセット名、説明、対応ロール・必要能力、引数種別、実行方式、既定の ActionPolicy、検証と生成処理 |
| ActionBindingDesc | CharacterDesc の編集データ。呼び出し ID、型付きの設定、任意のメニュー用情報。実行中の状態は含めない |
| ResolvedAction | キャラクター定義単位。ID、プリセット、解決済みモーション、依存 ID、実行ポリシー、登録元と診断。Designer とランタイムで共用 |
| ActionSpec / ActionInstance | 既存の実行層。個体ごとに handler・create・service を結び付け、継続 Action は開始ごとにインスタンスを生成 |

標準の設定は MeleeSettings、HealSettings、PlayMotionSettings などを std::variant で保持する。引数なしもプリセットごとに識別できる型を持たせる。保存する preset は型から導き、型と文字列の二重管理を避ける。作品固有の C++ 実装は名前付きのネイティブ参照を持ち、登録モジュールが解決する。独自の編集項目が必要になったら型付き設定と検証・保存 API を追加する。

既存の ActionDefinition は C++ 実装の基底クラスとして使用中。編集データには別の型名を使う。メニュー表示、使用可否、消費資源、効果は該当する技にだけ持たせる。移動やライトをメニューの技一覧に公開しない。

### Character v17 の保存例（抜粋）

```json
{
  "actionDefinitions": [
    {
      "id": "OniTaiji.TripleThrust",
      "preset": "Melee",
      "settings": {
        "motion": "tripleThrust",
        "timingSource": "HitWindows"
      }
    },
    {
      "id": "OniTaiji.SpinSweep",
      "preset": "Melee",
      "settings": {
        "motion": "spinSweep",
        "timingSource": "HitWindows"
      }
    }
  ]
}
```

- 保存するのは明示した割り当てのみ。自動登録される Move や Idle を全 JSON に複製しない。標準 ID の明示設定はその 1 件の完全な設定として扱い、部分的な暗黙マージをしない。
- Melee の motion は省略時に attack。判定は区間指定と既存の combat.windows 参照を区別する。後者は解決済みクリップに対応する全区間を保持し、開始条件、踏み込み、復帰、ヒット回数を移行前と比較する。
- キーは標準名または独自名。モーション番号を技に重複保存しない。判定側がクリップ番号を持つ現行仕様を初回は維持し、割り当て変更で対応が切れたらエラーを示す。
- v16 の type を preset に移し、技別設定、表示・使用情報を分ける。飛行の高度・速度はキャラクター能力として残す。v17 導入時に全定義・テンプレート・fixture・Defaults・検査ツールを一括更新し、製品に v16 の読込経路を残さない。

## 4. 登録・実行の流れ

1. **カタログ構築**　ToyKit と作品モジュールがプリセットを登録する。標準名は ToyKit が予約し、作品の実装名は作品名前空間付きにする。名前の重複を拒否する。
2. **割り当ての合成**　ロールと能力から標準 ID を生成し、明示設定を合成する。ID の一意性はキャラクター単位。明示設定同士の重複は常にエラー。標準の ToyKit.* は登録表で許可された組だけを設定できる。例として ToyKit.Melee → Melee は可、ToyKit.Melee → Heal は不可。FireProjectile は明示設定があるときだけ追加する。
3. **静的解決**　ロール・能力、必要なモーション、判定、資源、投射物、サービス宣言、依存 ID と要求引数の契約を検証する。別名を付けても入力必須や Player 専用の制約は変わらない。存在しない依存や循環は経路付きで報告する。
4. **Behavior との照合**　requiredActions、Lua の要求、C++ の既定 Behavior は ID を参照し続ける。現行の BasicMelee は ToyKit.Melee を選ぶ。別の技が必要なら Behavior で選択 ID を明示する。同型の先頭を自動選択しない。
5. **個体の生成**　必要な依存を含めて関連付け、各 ID を一度だけ登録する。全 State の使用 ID を CollectActionUsers で収集し、直接要求できる ID だけを従来どおり公開。メニュー専用技の参照も維持する。未リンクの作品実装はカタログ閲覧のみ可とし、実行開始前に診断する。
6. **実行**　ActionController は ID で検索する。同じ ID の二重起動は拒否。異なる ID もチャンネル、優先度、割り込み規則に従う。ハンドル・キャンセル・トレース・所有者の管理は ID を基準に維持する。

### ID 依存を外す場所

| 箇所 | 必要な対処 |
|---|---|
| [LuaStateBehavior](../../ToyKit/src/KitCharacter/Behavior/LuaStateBehavior.cpp)、LuaAssist、RuntimePreview | PlayMotion、SetLight の文字列比較を廃止。引数種別 None / Input / Offset / Motion / Light を解決結果から取得。未定義 ID の拒否と型エラーを区別する |
| [ActionController](../../ToyKit/src/KitCharacter/Actions/ActionController.cpp) | Jump や FaceTarget の失敗理由はプリセット側から返す。実行中 ID の一致判定は維持 |
| [AimActions](../../ToyKit/src/KitCharacter/Actions/Targeting/AimActions.cpp)、[CharacterRuntime](../../ToyKit/src/KitCharacter/CharacterRuntime.cpp) | 照準・空中射撃・追従が参照する相手を依存 ID として解決。標準の組を既定値にし、明示した別名を優先 |
| [CharacterRegistry](../../ToyKit/src/KitCharacter/Module/CharacterRegistry.cpp)、CharacterAPIExporter | ToyKit. 接頭辞から実行可否を推定せず、提供元・実行方式・リンク状態を公開。プリセット一覧と個体が要求できる ID を分ける |

**共有状態の単位**　個体間では共有しない。実行タイマーはハンドルごと。現行の MP プールと再使用待ちは個体内の資源単位を維持する。照準から着地までの状態は個体内の射撃グループ単位にする。複数の射撃技を許す段階では各補助 Action がどの発射 ID と組になるかを指定し、曖昧な結合を拒否する。

## 5. Designer の操作

Character Designer の Actions に「ID／プリセット／登録元／モーション／使用中の Behavior／診断」を表示する。標準割り当ては自動、明示設定、作品提供を区別する。追加時はプリセットを選び、ID を入力し、型に対応した欄だけを編集する。複製時は別 ID が必須。標準設定を解除すると自動割り当てに戻る。

Behavior Designer は選択中のキャラクターが要求できる ID を候補にし、補助情報としてプリセット名と引数を表示する。変更前に Lua、StateGraph、C++ の既知の利用箇所を表示する。動的に組み立てた ID は追跡できないため、自動置換の対象外とする。初回は使用中の ID の削除や改名を抑止し、参照を先に変更できるようにする。

ToyKitGear は型付きデータと ToyKit の解決結果だけを扱う。読込・検証・保存・外部変更検出・失敗時の復元は既存の Character 用 API を経由する。

## 6. 実装順と受け入れ条件

| 段階 | 変更 | 完了条件 |
|---|---|---|
| 1 | v16 のままカタログと解決処理を導入。登録済み ID、引数、ポリシーを先に記録 | 標準 34 種、作品固有 16 種と技定義由来の ID を照合。3 作品の API と全キャラクターの使用可能 ID が一致 |
| 2 | 登録、Lua 引数、プレビュー、サービス、作品モジュールを共通経路に移す | 別 ID の PlayMotion と SetLight が Lua とプレビューで動作。未リンク、未装備、チャンネル競合、中断を検証 |
| 3 | 形式を v17 に更新。Actions 編集 UI と全 40 定義を同時移行 | 保存と再読み込みで値が一致。桃太郎の剣・火球・回復、犬丸の突進、翡翠の照準と飛行、StarRelay の磁石を確認 |
| 4 | 猿吉の 2 技を Melee に移し、旧 C++ 登録を削除 | 既存 Lua を変更せず敵・仲間の両方で 2 技を使える。異なるモーション、判定区間、硬直、中断と再実行を比較 |

初回の対象は登録経路の統一と同一プリセットの複数利用。Dodge や Guard の追加、全ボス技の汎用化、戦闘バランス調整は別の変更として扱う。ToyLib のアニメーション・物理 API の変更は現時点では想定しない。


## 7. 実装結果

- Character v17 の `CharacterDesc::actions` は `ActionBindingDesc` の配列。型は `SkillDesc`、`RushDesc`、`ProjectileAttackDesc`、`WindowMeleeDesc`、追加設定のない `PresetActionDesc`。保存形式は上記の例を使用する。旧版の読み込みは行わない。
- カタログは `CharacterRegistry::presets` から提供元の ID を引き、`actions` の `ActionSpec` にプリセット名・引数・登録元・実行条件を集約する。参照先は登録元に限る。別名から別名への連鎖は許可しない。作品 API v2 はモジュール提供の情報、Lua 補完は個体の割り当ても収録する。
- ProjectileAttack は個体ごとに 1 件。Rush は複数設定できる。既定の Behavior が要求する ID は固定で、別の ID を使う場合は Behavior 側にその ID を宣言する。
- 敵・仲間の猿吉は `tripleThrust`（3）と `spinSweep`（4）を参照する。対象を固定して離脱時に中断する処理を ToyKit に移し、飛び込み予告と仲間の壁回避は作品に残した。作品固有の登録は 16 件から 14 件になった。
