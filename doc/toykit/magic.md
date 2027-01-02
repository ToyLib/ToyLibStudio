# 魔法の定義とメニューからの使用

鬼退治では草原・雪原で **North**（キーボードの V）を押し、**魔法** を選んで **決定**（Z）で開きます。上下で詳細を読み、回復を選んで **決定**、現在 HP を見ながら桃太郎か仲間を選び、確認画面で「はい」を選びます。**キャンセル**（X、Esc）でキャンセルまたは一階層戻ります。

| 魔法 | 消費 MP | 再使用時間 | メニュー | 戦闘 |
|---|---:|---:|---|---|
| 回復 | 25 | 4 秒 | 味方1人の HP を最大30回復 | L2＋South で自分に詠唱 |
| 火球 | 10 | 2 秒 | 説明を表示 | L2＋North で標的に発射 |

仲間を回復するときも MP は桃太郎が消費します。満タンの相手には使えません。

両方の魔法が同じ MP と再使用時間を共有します。メニュー使用時は即座に回復して一覧に戻ります。ゲームの停止中は MP の自然回復も待ち時間も進みません。回復直後はメニューを閉じ、ゲーム内で4秒待つと次の魔法を使えます。

## Character Designer

[桃太郎の定義](../../Game/OniTaiji/KitGear/Characters/Momotaro.json) を開き、**能力 → プレイヤーのアクション** を編集します。現在は Magic 分類の全スキルを習得済みとみなします。習得の保存や別の魔法マスターはありません。

- [SkillDesc](../../ToyKit/include/KitCharacter/Definition/CharacterDesc.h) の type が戦闘時の実行方法を決めます。category は Physical または Magic です。表示順は sortOrder の昇順で、同じ値は ID 順です。
- 各アクションに category、name、description、icon、sortOrder、usableFromMenu を指定します。魔法には表示名が必要です。アイコンは作品のテクスチャから選択できます。
- ToyKit では分類や戦闘時の種類を問わず、usableFromMenu を有効にするとメニュー用の effects 配列が必須になります。メニューでは戦闘アクションを開始せず、対象に effects を直接適用します。Melee はリソースを消費せず、FireProjectile は戦闘と同じ消費量と待ち時間を使います。Heal は戦闘でも effects を使うため、メニュー使用の設定にかかわらず必須です。スキル直下の amount は受け付けません。戦闘のモーション、発動タイミングや演出の設定は [桃太郎の操作例](../examples/onitaiji-player.md) を参照してください。

[GameplayEffectDesc](../../ToyKit/include/KitGameplay/GameplayEffect.h) を[アイテム](inventory.md)と共有しています。Character Designer と Asset Designer は共通の編集欄で「効果の種類」と「効果量」を設定します。種類は HP回復（`HealHP`）と MP回復（`HealMP`）から選び、`amount` に正の整数を指定します。同じ種類の回復効果は合算し、対象の最大値まで回復します。ToyKit の effect::CanApply が適用可否を判定し、effect::Apply は適用結果と効果の種類ごとの実適用量を返します。消費量と発動タイミングは呼び出し側が管理します。

[GameplayEffect.cpp](../../ToyKit/src/KitGameplay/GameplayEffect.cpp) では、効果の種類ごとに定義の検証、対象の判定と適用量の計算、実際の適用を行います。`CanApply` と `Apply` は同じ事前判定を使います。未対応の種類や不正な量が含まれる場合は `InvalidEffects`、対象が不適切なら `InvalidTarget` を返し、どの効果も適用しません。変化のない効果はスキップし、全件が該当するときは `NoEffect` を返します。適用可能な効果は種類ごとにまとめ、最初に適用可能となった順に実行します。

### MP 回復

`HealMP` は対象の `Character::Resource("MP")` から技と共通の残量を確認し、`Character::RestoreResource` で回復します。後者は指定したリソースの実増加量を返し、未登録なら 0 を返します。再使用待ち時間には影響しません。戦闘不能または MP が未登録の対象には `HealMP` を適用できません。HP と MP を同時に回復する場合、一方が満タンでも他方は回復します。MP が未登録の場合は全体が対象不正となり、HP も変化しません。

自分の MP を消費して回復する技は、最初に消費前の状態で使用可否を判定します。MP が満タンなら MP 回復だけの技は使用できません。使用時はコストを先に差し引き、発動に失敗した場合は元の残量に戻します。実回復量は消費分を差し引く前の回復効果そのものの量です。たとえば残り 90 から 10 消費して 7 回復すると、残りは 87、報告値は 7 です。

### 効果の定義

`effect::Definitions()` は登録済みの種類と表示名、効果量の範囲、初期値を返します。`Definition::Create()` で初期値を持つ効果を作成できます。`effect::FindDefinition` は列挙値または保存用 ID から定義を検索し、未登録なら `nullptr` を返します。種類と整数の効果量を持つ効果を追加するときは、列挙値と GameplayEffect.cpp のハンドラー表に登録し、表示名の日本語訳を TextJa.inc に追加します。JSON の読み書きと編集欄はこの定義を共有します。

## Menu Designer

[Magic](../../Game/OniTaiji/KitGear/Menus/Magic.json) は [MainMenu](../../Game/OniTaiji/KitGear/Menus/MainMenu.json) から開く動的な詳細一覧です。供給元は PlayerMagic です。ステータスと使用不可理由の表示を有効にし、対象選択は持ち物と共通の PartyTarget で行います。確認文の {label} は選んだ相手の名前です。決定後の再取得で残り MP と使用可否が更新されます。プレビューで「使用不可」をオンにするとサンプル行の決定を拒否し、理由の表示を確認できます。

## 実行時の API

[FieldScene](../../Game/OniTaiji/src/Field/FieldMenu.cpp) は CharacterRuntime::Skills() の定義から魔法を抽出し、鬼退治では Magic 分類の Heal だけを使用可能とする条件で[MenuContent](../../ToyKit/include/KitUI/Menu/Menu.h) を組み立てます。HUD は Resource("MP") の読み取り専用の弱参照を使います。

- [skill_use::CanUseFromMenu](../../ToyKit/include/KitCharacter/Skills/SkillUse.h) は術者の CharacterRuntime、スキル ID、対象の Character を受け取ります。未習得、メニュー対象外、動作中、対象不正、満タン、再使用待ち、MP 不足を区別します。
- skill_use::UseFromMenu は同じ3引数を受け取り、決定時に再検証し、リソースを使う技は戦闘と同じ AbilityResource::TryUse で発動成功時だけ消費と待ち時間を確定します。返り値の `SkillUseReport` は使用結果 `result` と適用内容 `effects` を持ちます。鬼退治では `report.effects.Amount(type)` に `GameplayEffectType::HealHP` または `GameplayEffectType::HealMP` を渡して実回復量を取得します。
- Game は成功時に HUD を更新し、[Skill.Used](../reference/toykit/04-kit-event.md) を送ります。戦闘時は HealAction がモーションに合わせて共通効果を適用します。
