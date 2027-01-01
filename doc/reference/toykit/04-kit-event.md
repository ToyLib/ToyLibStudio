# 第4章 KitEvent

[ToyKit API リファレンス目次](README.md)

## イベントの定義と検証

`GameFlow` ごとに [EventRegistry](../../../ToyKit/include/KitEvent/EventRegistry.h) があり、[標準イベント](../../../ToyKit/include/KitEvent/StandardEvents.h) は初期登録されています。ゲーム固有のイベントは `ゲーム名.イベント名` の形式で、両方を PascalCase にします。

```cpp
void RegisterEvents(toy::kit::GameFlow& flow)
{
    using namespace toy::kit;
    auto& registry = flow.GetEventRegistry();
    registry.Register({"StarRelay.StarsDelivered", "星を渡した", EventScope::Scene,
                       {{"count", EventFieldType::Integer}}});
    auto event = registry.Make("StarRelay.StarsDelivered", {{"count", 5}});
    registry.Validate(event);
}
```

`Register` は重複や標準カテゴリへの追加を拒否します。`Make` は必須項目、型、選択肢、未知の項目を検証し、既定の配送範囲でイベントを生成します。生成だけでは配送されません。`Self` は発信元の `source.instanceId`、`Target` は宛先の `targetId` を設定してから `Validate` を呼びます。条件の一部だけを照合する場合は `EventDesc::ValidateConditions` で条件の型と項目名を検証できます。

## ゲーム固有のイベントを JSON で定義する

本編と Designer で共有する定義は [鬼退治の例](../../../Game/OniTaiji/KitGear/Events.json) と同じ場所に `KitGear/Events.json` として保存します。`game_entry::ProjectData::Mount` を使う `GameApplication` は `ConfigureGame` の前に読み込みます。ファイルがなければ標準定義だけで開始できます。C++ で登録済みの名前を重ねて登録するとエラーになります。

```json
{
  "events": [
    {
      "name": "Village.RewardGiven",
      "description": "報酬を渡した",
      "scope": "Scene",
      "fields": [
        {"name":"amount","type":"Integer"},
        {"name":"kind","type":"String","choices":["Coin","Star"]},
        {"name":"bonus","type":"Boolean","required":false}
      ]
    }
  ]
}
```

`scope` は Game、Scene、Phase、Self、Target、Broadcast のいずれかで、既定値は Scene です。`fields` の項目名は lowerCamelCase、型は Boolean、Integer、Number、String です。Integer の `3` と Number の `3.0` は別の型です。`required` の既定値は true です。String の `choices` で候補を制限できます。

| 参照元 | JSON の例 |
|---|---|
| 会話の終了行 | `{"id":"end","text":"どうぞ","event":"Village.RewardGiven","payload":{"kind":"Star","amount":3}}` |
| フェーズ遷移 | `{"event":"Village.RewardGiven","filter":{"kind":"Star"},"count":2,"next":"Return"}` |
| シーン遷移 | `{"event":"Village.RewardGiven","filter":{"kind":"Coin"},"target":"Town"}` |
| キャラクターの状態遷移 | `{"from":"Return","event":"Cactoro.Arrived","to":"Patrol"}` |

`payload` は発行する値、`filter` は受け取る条件です。会話からの発行には必須項目をすべて指定し、条件には照合したい項目だけを指定します。キャラクターの状態遷移は Agent 宛てに配送されたイベントを使います。通常の判定には `condition`、イベントを使う判定には `event` を指定します。

[EventDocument.h](../../../ToyKit/include/KitEvent/EventDocument.h) の `ParseEvents` と `EventsJson` で変換できます。`EventFile::Open(path)` の後に `data.events` を編集し、`Dirty()` で変更を確認して `Save()` で保存します。外部変更があれば保存を拒否し、上書き時はバックアップを残します。`ProjectEvents(game)` はゲームのルートディレクトリから標準定義と固有定義をまとめて読み込みます。`ValidateEventReferences(registry, data)` でフロー、フェーズ、台本、状態グラフの参照を検証できます。

`CollectEventReferences(data)` は同じ4種類のデータから参照名・位置・用途・項目・回数と、台本で明示した送信範囲を取り出します。`EventReference::Issue(registry)` は有効な参照なら空文字列を返します。参照位置は `EventReference::location` の `ownerID`、`targetID`、`routeIndex`、`scenarioID` で表します。`MatchesReference(ref, data)` で現在のデータと照合できます。ファイルと行番号は Gear の `CatalogReference` が保持し、表示用の文字列は `DisplayLocation()` で生成します。

StateGraph の遷移は `TransitionRule::trigger` と `name` で条件とイベントを区別します。JSON では `condition` と `event` のどちらか一方を指定します。

`ParseEventScope` と `ParseEventFieldType` で名前を列挙値に変換できます。逆変換は `ToString` を使います。C++ の Behavior と Lua で発行先を省略すると、初回 Enter で発行した場合もイベント定義の既定値を使います。

### 発行内容を定義する

`EventEmissionDesc` にイベント名、ペイロード、任意の送信範囲を指定します。`EventRegistry::Make(emission, source, targetId)` は送信範囲を解決し、ペイロードと宛先を検証します。直接送信する場合は `bus.EmitSignal(emission)` を使います。`Self` は発行元の `instanceId`、`Target` は `targetId` が必要です。

```cpp
EventEmissionDesc emission{.event="Village.RewardGiven",
                           .payload={{"kind","Star"},{"amount",3}},
                           .scope=EventScope::Phase};
ScenarioRoute route{.emission=emission};
```

### フェーズから参照する台本を検証する

`PhaseDesc::ValidateDependencies(registry, spawnerIds, npcIds, resolve)` はフェーズ本体、配置、遷移、シナリオトリガーと台本内のイベント発行を検証します。`resolve` は ID から `ScenarioDesc` を返す関数です。同じ台本を複数のフェーズで使っても、一度の検証で解決するのは一度です。

C++ のみのゲームでは `[&](const std::string& id) { return scripts.at(id); }` のように定義を渡せます。本編はシーン登録済みの台本を優先し、Gear はフェーズ保存時に `ReadScenarios(paths)` で台本を再走査し、戻り値の `definitions.at(id)` で取得します。いずれも同じレジストリの規則で検証します。Lua が実行時に組み立てるイベントは発行時に検証されます。

## Designer でイベントを管理する

Game Flow Designer または Character Designer でゲームを選び、**イベント定義** を開きます。標準イベントは閲覧専用です。

1. **定義 → イベント定義を追加** で名前・説明・既定の送信範囲を設定します。項目ごとに型と必須かどうかを指定できます。String に候補を登録すると、編集時にその中から値を選べます。
2. **Signal / Slot** で発信元と受け口を確認します。イベント名またはファイル名で絞り込み、**問題のみ** で未定義名や項目の不一致を確認できます。対象は保存済みのデータです。C++ と Lua の呼び出しは、同じ行の文字列リテラルや一部の定数から名前を判別できるものに限ります。コード内の引数の型や実行時に組み立てる名前は検証できません。
3. **保存** で `KitGear/Events.json` に反映すると、各画面の選択候補に加わります。検出した有効な参照が壊れる変更は保存できません。名前を変える場合は新しい定義を追加して保存し、参照先を順に切り替えてから古い定義を削除します。

選択候補・プレビュー・保存時の検証はプロジェクトの保存済み定義を共有します。外部変更はファイルの内容で判定します。編集中に外部変更があった場合は、下書きを破棄してから更新内容を確認してください。参照元を読み取れないときは、既存定義の変更と削除を保留し、不足している定義の追加だけを許可します。

### 遷移条件と配送範囲

シーン遷移は Game と Scene、フェーズ遷移はさらに Phase を受け取ります。Self、Target、Broadcast は個体への配送です。ToyKit の `ReachesSceneTransitions` と `ReachesPhaseTransitions` は実際に送る範囲を判定します。Gear は同じ規則で既定の配送範囲を絞り込みます。

C++ の Behavior で `ctx.EmitSignal({.event="Trial.Ready", .scope=EventScope::Scene})`、Lua で `ctx:emitSignal("Trial.Ready", "Scene")` のように上書きする場合は、**配送範囲の上書きが必要な候補も表示** を使います。`ScopeMismatch` による警告は保存を妨げません。台本の通常行と選択肢では `event` とともに `scope` を指定できます。省略時は定義の既定値を使い、保存時も省略します。台本で使える送信範囲は Game、Scene、Phase、Broadcast です。Self と Target は発行元または対象の個体が必要なため、台本での有効な送信範囲にはできません。遷移条件そのものは配送範囲を変更しません。

## EventBus で配送する

[EventBus](../../../ToyKit/include/KitEvent/EventBus.h) は GameFlow が所有します。単独のシーンでは専用のバスが作られます。次の例では前節の定義を登録済みとします。

```cpp
// IScene の DefineWorld などで接続する。接続はシーンが保持する。
ConnectSlot("StarRelay.StarsDelivered", [this](const toy::kit::Event& event) {
    ShowDeliveredCount(std::get<std::int64_t>(event.payload.at("count")));
});

// 星を渡したときに発行する。
GetEventBus().EmitSignal("StarRelay.StarsDelivered", {{"count", 5}});
```

キャラクターの更新後に発行順で配送します。Slot の中で追加した通知は次の配送回に届きます。[Behavior からの発行例](../../toykit/designers/character.md) も参照してください。

バスに直接接続する場合は `auto connection = bus.ConnectSlot(name, handler, scope);` の戻り値を保持します。`Disconnect()` または破棄で解除されます。Phase の終了時には Phase 宛ての接続と未配送分、シーン終了時には Game 以外の接続と未配送分が破棄されます。ゲーム全体の購読は `flow.GetEventBus()` で接続し、ゲーム側で保持してください。

同じイベントでフェーズとシーンの遷移条件が成立した場合はフェーズを優先します。フェーズ切替前に発行した残りの通知は、新しいフェーズの条件には加算しません。ただし Scene・Game 宛ての別の通知は同じシーンの GameFlow で判定します。シーンを終了するときは、Scene 宛ての `Phase.Exited` を届けてから接続を解除し、Game 宛ての `Scene.Exited` を届けます。

## Signal による同期通知

Signal は Prefab などで起きた変化を通知します。コールバック側で音の再生、カメラの切り替えなど、ゲーム固有の処理を決めます。

| API | 挙動 |
|---|---|
| `Signal<TEvent>::Connect(handler)` | `const TEvent&` を受け取るハンドラーを登録します。 |
| `Subscribe(handler)` | 購読を保持する `std::shared_ptr<void>` を返します。最後の所有者が手放すと購読が解除されます。 |
| `Emit(event)` | 登録順にハンドラーを同期呼び出しします。 |
| `Prefab::OnCollision()` / `CollisionEvent::other` | 追跡しているコライダーの接触相手を通知します。接触開始・終了を区別するイベントではないため、当たり続ける場合も考慮します。 |
| `Prefab::OnGrounded()` / `GroundedEvent::grounded` | 接地・離地で状態が変わったときに、新しい状態を通知します。 |
| `Character::OnPlayModeChanged()` / `PlayModeEvent::locked` | 自由操作とロックオンのモード切り替えを通知します。 |

`Connect()` で登録したハンドラーは Signal が保持します。参照先が先に消える場合は `Subscribe()` の戻り値を購読側のメンバーに保存します。戻り値を破棄すると購読もすぐに終了します。`Emit()` 中はハンドラー一覧を走査するため、その途中で同じ Signal にハンドラーを追加しないようにします。

[Signal.h](../../../ToyKit/include/KitEvent/Signal.h) · [Events.h](../../../ToyKit/include/KitEvent/Events.h) · [Prefab.h](../../../ToyKit/include/KitWorld/Prefab/Prefab.h) · [Character.h](../../../ToyKit/include/KitCharacter/Character.h)

## 使用例

接地状態が変わったときの通知を登録します。

```cpp
#include "ToyKit.h"
#include <cstdio>

void LogGrounding(toy::kit::Prefab& body)
{
    body.OnGrounded().Connect([](const toy::kit::GroundedEvent& event)
    {
        std::puts(event.grounded ? "Landed" : "Left ground");
    });
}
```

## 攻撃が命中したとき

Scene と Character Designer のプレビューは [BindDamageEvents](../../../ToyKit/include/KitScene/SceneCharacters.h) を個体ごとに一度呼びます。通常のシーンに登録した個体には追加の接続は不要です。

`Skill.Used` は `skillId` と `targetId`、`Item.Used` は `itemId` と `targetId` を文字列で通知します。効果の種類や数値は含めません。鬼退治では対象の実行時インスタンス ID を `targetId` に使い、回復量の表示には使用 API の戻り値から取得する `report.effects.Amount(type)` による HP・MP それぞれの実回復量を使います。

鬼退治の魔法メニューで発動に成功すると `Skill.Used`をシーンへ1件送ります。キャンセル、使用不可の行、戦闘入力からの詠唱では送りません。[魔法の使用 API](../../toykit/magic.md) の呼び出し側が通知します。

鬼退治では使用成功時に `Item.Used`を送ります。消費時には続けて `Inventory.Changed`（itemId、消費後の count）を送ります。キャンセルや使用不可の場合はどちらも送りません。[ItemUse API](../../toykit/inventory.md) 自体はイベントを発行しません。

所持品に追加できたときに `Inventory.Changed`（itemId、追加後の count）を、上限超過時に `Inventory.Full`（itemId）を送ります。失敗した配置は残ります。

StaticObject の取得が成立すると表示と衝突を無効にしてから `Item.Collected` を1件送ります。発行元の `definitionId` は型名（例 `Object/Peach`）、`placementId` は配置の `targetId`、`instanceId` は実行時の個体 ID、payload の `itemId` は取得種別、`collectorId` はプレイヤーの定義 ID です。`CollectEventReferences(const ObjectDesc&)` で保存済みの取得設定を検索できます。

NPC の操作が成立すると `Interaction.Activated` を Scene に1件送ります。発行元の `id` は定義 ID、`instanceId` は実行中の個体 ID、payload の `placementId` は配置 ID です。[会話を開始する Slot](../../toykit/phases.md#npc-の操作をフェーズで切り替える) は `PhaseScenario::SlotFilter()` で名前と配置を照合し、現在のフェーズと個体の生存を確認します。Signal / Slot の検索では Character の発行と Phase の購読を確認できます。

シーンに登録した Character の HP が減ると、被弾者を発行元として `Character.Damaged`、`Status.HPChanged`、撃破時のみ `Character.Died` を順に送ります。その時点で攻撃者を特定できれば、続いて攻撃者を発行元とする `Attack.Hit` を Scene に1件送ります。飛び道具では発射者が発行元です。発射者の消滅後や攻撃者のない直接ダメージでは被弾側の通知だけが届きます。

`source.placementId` は NPC・仲間の配置 ID で、配置 ID がない場合は空です。`source.definitionId` と `victimId` は Character の定義 ID です。手動生成時は `CharacterCreateInfo::definitionId` に指定し、未指定では空文字列になります。`source.instanceId` は発行元の個体 ID、`victimInstanceId` は符号なし64ビットの値を失わないよう十進文字列にした被弾者の個体 ID です。`amount` と `remainingHp` は実減少量と残り HP を表す整数です。配置 ID や配送用の targetId とは区別します。

近接の `OnAttackHit` は従来どおり同期通知です。突進の停止など即時の反応に使い、同じ打撃を Scene に二重に送らないでください。

## 個体ごとに Scene を購読する

`CharacterDesc::sceneSlots` に [SceneSlotDesc](../../../ToyKit/include/KitEvent/SceneSlotDesc.h) を追加します。次の例では自分の命中2回ごとに Attack.Hit、仲間 Momotaro が被弾するたびに Character.Damaged を受け取ります。

```json
"sceneSlots": [
  {"event": "Attack.Hit", "source": {"kind": "Self"}, "count": 2},
  {"event": "Character.Damaged", "source": {"kind": "Definition", "id": "Momotaro"}, "filter": {"role": "Player"}}
]
```

既定 Scope が Scene のイベントを選びます。実際に Scene 宛てに発行されたものだけを受信します。発行元を省略すると全員が対象です。`source.kind` は `Self`（自分の個体）、`Definition`（定義 ID）、`Placement`（配置 ID）から選びます。`Self` のときは id を省略します。例えば桃全体は `{"kind":"Definition","id":"Object/Peach"}`、配置した1個は `{"kind":"Placement","id":"Peach1"}` です。同じ配置 ID が複数シーンにある場合は、購読中のシーン内だけで照合します。条件に一致した回数は接続ごとに保持し、指定回数で通知してゼロに戻します。Phase の切り替えではリセットしません。

`CollectEventReferences(const CharacterDesc&)` は各購読を `EventUse::SceneSlot` として返します。`character::SaveCharacter` はプロジェクトのイベント定義と照合し、`character::ReadSlotSources(paths)` の候補と `character::ValidateSlotSources` で発行元の定義 ID・配置 ID を検証してから書き込みます。個体 ID、接続、受信済みの通知、回数の進捗は保存しません。

C++ で使う場合は `EventBus::ConnectSceneSlot(ownerInstanceId, desc, callback)` の戻り値を所有します。発行後に作った購読はそのイベントを受け取りません。コールバック内の再発行は次回の Dispatch に送り、同じ再発行の連鎖では通過済みの個体 Slot に戻りません。通常の名前付き ConnectSlot や別の更新での新規発行はこの制限の対象外です。

CharacterRuntime は次の Agent 判定で `Observation::events` を参照し、判定後にクリアします。`contains(name)` は遷移条件、`Entries()` は発行元と payload を含む受信順の列です。同名の受信も保持しますが、遷移の選択は1回の判定で1件です。停止・退場・状態終了・中断時にも破棄します。ポーズなどで判定が遅れた場合は個体ごとに最大256件を保持し、退場要求以外の古い通知から捨てます。退場要求だけで満杯なら新しい通知を捨てます。
