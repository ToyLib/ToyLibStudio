# 魔法の定義とメニューからの使用

鬼退治では草原・雪原で **X**（キーボードの C）を押し、**魔法** を選んで **A**（Z）で開きます。上下で詳細を読み、回復を選んで **A**、現在 HP を見ながら桃太郎か仲間を選び、確認画面で「はい」を選びます。**B**（X）でキャンセルまたは一階層戻ります。

| 魔法 | 消費 MP | 再使用時間 | メニュー | 戦闘 |
|---|---:|---:|---|---|
| 回復 | 25 | 4 秒 | 味方1人の HP を最大30回復 | L2＋X で自分に詠唱 |
| 火球 | 10 | 2 秒 | 説明を表示 | L2＋Y で標的に発射 |

仲間を回復するときも MP は桃太郎が消費します。満タンの相手には使えません。

両方の魔法が同じ MP と再使用時間を共有します。メニュー使用時は即座に回復して一覧に戻ります。ゲームの停止中は MP の自然回復も待ち時間も進みません。回復直後はメニューを閉じ、ゲーム内で4秒待つと次の魔法を使えます。

## Character Designer

[桃太郎の定義](../../Game/OniTaiji/KitGear/Characters/Momotaro.json) を開き、**能力 → プレイヤーのアクション** を編集します。現在は Magic 分類の全スキルを習得済みとみなします。習得の保存や別の魔法マスターはありません。

- [SkillDesc](../../ToyKit/include/KitCharacter/Definition/CharacterDesc.h) の type が戦闘時の実行方法を決めます。category は Physical または Magic です。表示順は sortOrder の昇順で、同じ値は ID 順です。
- 各アクションに category、name、description、icon、sortOrder、usableFromMenu を指定します。魔法には表示名が必要です。アイコンは作品のテクスチャから選択できます。
- メニュー使用を許可できるのは Magic の Heal です。回復技には effects 配列が必要です。スキル直下の amount は受け付けません。戦闘のモーション、発動タイミングや演出の設定は [桃太郎の操作例](../examples/onitaiji-player.md) を参照してください。

[GameplayEffectDesc](../../ToyKit/include/KitGameplay/GameplayEffect.h) を[アイテム](inventory.md)と共有しています。現在は HealHP と正の整数の amount を設定できます。複数の回復効果は最大 HP まで合算します。ToyKit の effect::CanApply が適用可否を判定し、effect::Apply は結果と実回復量を返します。消費量と発動タイミングは呼び出し側が管理します。

## Menu Designer

[Magic](../../Game/OniTaiji/KitGear/Menus/Magic.json) は [MainMenu](../../Game/OniTaiji/KitGear/Menus/MainMenu.json) から開く動的な詳細一覧です。供給元は PlayerMagic です。ステータスと使用不可理由の表示を有効にし、対象選択は持ち物と共通の PartyTarget で行います。確認文の {label} は選んだ相手の名前です。決定後の再取得で残り MP と使用可否が更新されます。プレビューで「使用不可」をオンにするとサンプル行の決定を拒否し、理由の表示を確認できます。

## 実行時の API

[FieldScene](../../Game/OniTaiji/src/FieldScene.cpp) は CharacterRuntime::Skills() の定義から魔法を抽出し、[MenuContent](../../ToyKit/include/KitUI/Menu.h) を組み立てます。HUD は Resource("MP") の読み取り専用の弱参照を使います。

- [skill_use::CanUseFromMenu](../../ToyKit/include/KitCharacter/Skills/SkillUse.h) は術者の CharacterRuntime、スキル ID、対象の Character を受け取ります。未習得、メニュー対象外、動作中、対象不正、満タン、再使用待ち、MP 不足を区別します。
- skill_use::UseFromMenu は同じ3引数を受け取り、決定時に再検証し、戦闘と同じ AbilityResource::TryUse で発動成功時だけ MP と待ち時間を確定します。SkillUseReport に result と healed を返します。
- Game は成功時に HUD を更新し、[Skill.Used](../reference/toykit/04-kit-event.md) を送ります。戦闘時は HealAction がモーションに合わせて共通効果を適用します。
