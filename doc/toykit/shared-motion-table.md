# キャラクター共通モーションテーブル設計

Character v16 で実装。移行元は 41f6d5e8 の Character v15。現在の設定方法は[共通モーションテーブル](../reference/toykit/05-kit-character.md#共通モーションテーブル)を参照。

## 共通化の範囲

Player、NPC、Companion、Enemy はそれぞれの CharacterDesc に一つの MotionTable を持つ。共通化するのはキーの意味と解決規則。モデルごとの番号は各キャラクターが持つ。ロール変更で割り当てを消さない。ロール、戦闘設定、使用する Action は必須項目と Designer の絞り込みに使う。

- ToyKit に標準キーの列挙型 MotionKey と定義表を置く。保存名、表示名、カテゴリ、プレビュー時のループ、代替キーを定義する。標準キーの割り当ては省略可能な非負整数、独自キーは名前と非負整数の組で保持する。0 は有効。未指定と区別する。
- CharacterDesc::motions を唯一の編集元とする。PlayerControlDesc はカメラとロックオン設定を保持する。PlayerMotionDesc と二重の編集欄を廃止する。
- CharacterDesc::ResolveMotions() で標準キーを解決し、名前で参照する ResolveMotionClips() ではこれに独自キーを加える。標準 Action は型付きキー、Lua の PlayMotion と作品固有の技は名前で同じ表を参照する。フレームごとの文字列検索は増やさない。
- 未設定の任意キーは保存しない。明示指定を最優先し、代替先がない必須キー、範囲外の番号、重複名、循環はエラーとする。誤った明示指定を代替で隠さない。モデル変更時は未使用の割り当てにも診断を出す。
- 再生速度、ブレンド時間、攻撃判定の時刻、入力条件は今回の移行対象外。ToyLib の再生 API とモデル素材は維持する。

## 標準キーと代替

| 分類 | 初期キー | 未設定時の扱い |
|---|---|---|
| 待機 | idle、battleIdle | idle は通常待機に必須。battleIdle は idle |
| 操作 | walk、run、jump、lockOnMove | lockOnMove は strafe、次に run。ジャンプ未指定時は現行どおり idle |
| AI 移動 | wander、returnHome、flee、chase、retreat、strafe | 歩行系は walk、走行系は run。別の動作を指定可能 |
| 警戒 | alert、observe、combatObserve | alert、observe は idle。combatObserve は battleIdle 経由で idle |
| 戦闘 | attack、hitReact、death、cast、shoot、projectileAttack | 技や被弾処理が必要とするキーは明示。攻撃と死亡を無条件に idle へ代替しない |
| 飛行 | takeOff、glide、hover、land | 飛行 Action が必要とするものを必須にする |
| 演出 | talk、bow、guard、作品固有の技など | 当面は独自キー。共通 Action の採用時に標準化を検討する |

移動の代替方向は一方向に固定する。旧 Player の run は戦闘設定により chase または flee を使うため、移行時に実効値を run に明示する。walk と run は相互参照させない。lockOnMove と strafe を同じ番号に固定しない。地上と飛行で同じ Action が異なる姿勢を使う場合は登録時に使用キーを選ぶ。

## 桃太郎の移行例

Character v16 の抜粋。既存の AI キーと各技のほかの設定は省略した。技の motion はキー名に統一する。近接技は既定で attack を使う。

```json
{
  "motions": {
    "idle": 16, "battleIdle": 17, "run": 11, "jump": 4,
    "lockOnMove": 19, "attack": 13, "hitReact": 2, "death": 0,
    "shoot": 15, "cast": 14
  },
  "actionDefinitions": [
    {"id": "ToyKit.FireProjectile", "motion": "shoot"},
    {"id": "OniTaiji.Momotaro.Heal", "motion": "cast"}
  ]
}
```

同じ種別の技で別のクリップが必要なら motions.custom に固有名を追加し、技からその名前を参照する。既存の PlayMotion の名前を維持する。飛行と projectileAttack を custom から標準欄に移し、custom.at や contains に依存する検証・登録・作品コードを同時に更新する。

## 影響調査

C++ の検索候補は ToyKit 35、ToyKitGear 4、Game 15、tests 9 ファイル。識別子検索による調査対象数で、変更数の見積もりではない。検索は次の通り。

```sh
rg -l 'PlayerMotion|ResolveMotionClips|MotionDesc|\.motions\b|skill\.motion\b|MotionBindings|Cast clip|->motions\b' Game ToyKit ToyKitGear tests -g '*.cpp' -g '*.h' | grep -v KitGameplay/Projectile
```

| 領域 | 主な確認先 |
|---|---|
| ToyKit | MotionDesc、PlayerControlDesc、CharacterDesc、CharacterFile、CharacterValidation、生成・登録、Move、Melee、Cast、飛行、追従、SceneCharacters |
| ToyKitGear | CharacterDesigner の一覧・自動割当、Project の診断、RuntimePreview、SkillPanel の番号入力をキー選択へ変更。読み書きと検証は ToyKit API 経由 |
| Game | 桃太郎の技、足音、イベント、村、Calamity の固有技。StarRelayGear の Toby と生成コードも再検証 |
| データ | OniTaiji 31、StarRelayGear 2、テンプレート 5、Designer fixture 2。別途 Defaults.json と API 文書の出力を確認 |
| テスト | 保存・再読込、ロール変更、Action 登録、Designer、Lua、ゲーム別テスト、生成コードのビルド |

40 定義の内訳は Player 5、NPC 10、Companion 5、Enemy 20。Player の共通欄と操作欄で明示値の衝突は 0 件。番号指定の技は桃太郎の 2 件。独自キー 26 種には会話・演出もあるので一括で予約名にしない。

## 移行手順と確認項目

1. 変更前に全定義の解決結果を取得する。PlayMotion に公開するキーに加え、直接参照する AI、飛行、足音、技の番号も記録する。非戦闘 Player の Toby は run が flee の 11 になることを確認する。
2. 共通定義表と解決器を実装し、Action、Designer、作品コードを更新する。Designer は設定値と代替元を区別して表示し、未指定へ戻せるようにする。プレビューも同じ解決器を使う。
3. ToyKit の一括変換で全定義を v16 に更新する。旧仕様の暗黙値は必要な分を明示し、既存の独自名と番号を保つ。旧形式の読込・二重保存は製品に残さない。公開 API、テンプレート、文書、テストを同時に更新する。
4. 保存・再読込後に従来の参照先が一致することを検証する。番号 0、未指定、範囲外、独自名衝突、必須キー不足、ロール切替も試す。桃太郎の待機 16↔17 と 0.45／0.65 秒のブレンド、攻撃復帰、飛行追従、NPC 会話、敵の遠距離攻撃を実機で確認する。

## v16 への移行結果

- 40 定義を ToyKit で読み込み、CharacterJson と ParseCharacter で再読み込みした。既存のキーと技の参照先 478 件はすべて同じ番号を保持した。全ロール共通の解決により参照可能なキーは延べ 151 件増えた。
- 明示的な標準キー、独自キー、技の番号を移行前と照合した。バージョンとモーション指定を除いた JSON の値も全件一致した。
- 自動テストでクリップ 0、代替、ロール変更、独自キーを使う技、地上と飛行の追従、鬼退治のイベント進行を確認した。各モデルの姿勢の目視比較は行っていない。
