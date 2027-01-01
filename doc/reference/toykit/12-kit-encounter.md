# KitGameplay/Encounter で戦闘進行を管理する

通常の出現数と撃破目標は KitGameplay/Spawn と KitScenario/Phase の設定で扱います。個体を区別するボス戦や、増援が続く戦闘では、シーンに次の追跡用オブジェクトを置きます。敵の生成・破棄は引き続き生成元が担当します。

## ボスの追跡と形態変更

[BossEncounter](../../../ToyKit/include/KitGameplay/Encounter/BossEncounter.h) の `Track(boss)` を出現時に呼びます。別個体を登録すると追跡対象が切り替わります。

- `Resolve()` は現在の Character を返します。破棄後は nullptr になります。HUD などで使う直前に取得します。
- `Matches(event.source)` は個体 ID と定義 ID を照合します。退場後に配信された撃破通知も照合できます。
- `HasLeft()` は未登録、破棄済み、退場済みのときに true です。`MissingFor(dt, timeout)` はボスを取得できない時間を秒単位で計測します。監視が必要な間だけ毎フレーム一度呼びます。
- `Reset()` は追跡情報と経過時間を破棄します。

同じヘッダーの `StopAtHealth` は標準の被ダメージ処理に HP 下限を設定し、初到達時に一度だけ通知します。最大 HP の半分で形態変更する例です。

```cpp
mBossEncounter.Track(boss);
toy::kit::StopAtHealth(boss, boss.GetStatus()->maxHp / 2, [this](toy::kit::Character& body)
{
    mTransformOrigin = body.GetPosition();
    EmitSignal("Battle.Transform");
});
```

下限は 1 以上かつ現在 HP 未満で指定します。ステータスがない場合、不正な下限、空の通知関数は例外になります。通知は個体の OnDamaged に登録されます。追跡のリセットとは独立しているため、個体より短命な参照を捕捉しないでください。同じ個体で戦闘を続ける場合は到達後に `toy::kit::health::SetMinimumHP(boss, 0)` で下限を解除します。

## 増援がある戦闘

[EnemyWave](../../../ToyKit/include/KitGameplay/Encounter/EnemyWave.h) は出現時に `Track(enemy)` で登録します。重複、撃破済み、クリア後の登録は false を返します。

- `Remaining()` は参照できる未撃破の個体数です。退場してハンドルが失効した個体も除外します。撃破数そのものが条件の場合は KitScenario/Phase の撃破目標を使います。
- `Members()` は追跡中のハンドルを参照します。登録やリセットをまたいで保持せず、使用時に各ハンドルを確認します。
- `TryClear()` は補充が終了した後に呼びます。一体以上登録されてから残数がゼロになった時だけ、一度 true を返します。`Reset()` で次の戦闘を開始できます。

OniTaiji の村防衛戦では第三波の出現時から追跡し、発生源を浄化した後にだけ全滅を判定します。鬼ヶ島では分身を追跡して祭壇付近の移動範囲を制御し、撃破による遷移は KitScenario/Phase の目標に任せています。
