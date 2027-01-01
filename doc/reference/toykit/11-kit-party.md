# KitGameplay/Party で仲間を管理する

仲間の加入記録、シーンへの参戦、現在操作できる対象を別々に扱います。たとえば加入済みの犬丸も、会話中は演者として登場し、戦闘開始時に仲間として配置されます。

## 作品の進行に加入記録を持つ

[PartyRoster](../../../ToyKit/include/KitGameplay/Party/PartyRoster.h) は、列挙型や文字列など比較可能な ID を保持します。`Recruit(id)` と `Dismiss(id)` は集合が変わった時に true を返します。`Has(id)` で加入済みかを判定し、`Members()` で ID 順に参照できます。`Clear()` は全員を外します。

OniTaiji では `Guardians` がこの記録を保持します。各地域で誰が同行するかはゲーム側の `Accompanies` が決めます。シーンをまたいで使うには進行データと同じ寿命で保持します。

## 仲間を途中から参戦させる

[PartyDeployment](../../../ToyKit/include/KitGameplay/Party/PartyDeployment.h) はシーンごとに保持します。

1. 配置時に `Reserve(placement, spawn)` で配置情報と生成関数を保存します。空の配置 ID、重複する配置 ID、空の生成関数は登録できません。
2. `Pending(id)` は登録済みでまだ参戦していない場合に true を返します。`Deploy(id, position)` は初回だけ生成関数を呼び出します。位置を省略すると元の配置を使います。戻り値は生成関数を呼んだかどうかを示します。
3. `RestoreDefeated(isDefeated, onRespawn)` は参戦済みの配置 ID に対して戦闘不能を判定し、該当者を元の位置で再生成します。生成後に同じ ID で `onRespawn` を呼ぶため、そこで個体を取り直し、移動制限や復帰演出を適用します。
4. `Clear()` は登録と参戦状態を破棄します。生成済みの個体の寿命はシーンが管理します。

配置 ID は `PlacementDesc::targetId` を使います。コールバックの実行中は登録を変更しないでください。追従や攻撃には登録元の仲間生成処理をそのまま使います。

## HUD と回復対象

[PartyTarget](../../../ToyKit/include/KitGameplay/Party/PartyTarget.h) の検索には、その時点の `IScene::PartyMembers()` を渡します。

- HUD は `party::FindByDefinition(members, definitionId)` で該当する最初のキャラクターを取得します。
- メニューは一覧作成時に `party::TargetKey(handle)` を行のキーとして保存します。確定時に `party::FindTarget(PartyMembers(), key)` で検索し直します。退場や再生成で元の個体がいなくなった場合は nullptr が返ります。

表示名や回復の可否はゲームのキャラクター定義と道具・スキルのルールに従います。

## KitUI/Menu の道具と魔法

[PartyMenu](../../../ToyKit/include/KitUI/Menu/PartyMenu.h) の `menu::CanUseItem` と `menu::CheckSkill` は現在の同行者を順に調べ、消費せずに使用可否を返します。`menu::PartyTargets` は名前と使用不可理由を返す関数を受け取り、個体 ID、HP、MP を含む MenuContent を生成します。理由が空なら選択可能です。決定時は個体と使用条件を再確認します。

[ActionBar](../../../ToyKit/include/KitUI/Menu/ActionBar.h) は左右各4枠の ActionSlot と修飾ボタン、表示名を受け取ります。Read で入力を更新し、Paint に各枠の有効状態と残り秒数、MP の再使用待ちを渡します。実際の技の発動はゲーム側が担当します。
