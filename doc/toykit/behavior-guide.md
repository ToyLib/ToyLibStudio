# はじめての Behavior 制作

道端の NPC が、近づいてきた相手に顔を向けます。相手が少し離れても目で追い、十分遠ざかったら見送ります。この動きを、標準の **WatchTarget（注視）** から作ってみましょう。

[1. プリセットを試す](#try) ｜ [2. Lua で改造する](#lua) ｜ [3. Action を選ぶ](#actions) ｜ [4. 次の教材を探す](#next)

## まず「いつ」と「何をする」を分ける

| 用語 | 今回の例 | 担当すること |
|---|---|---|
| State（状態） | 道端で待っている | 今どの場面にいるかを表す。StateGraph の遷移条件で別の状態に移る |
| Behavior（振る舞い） | 相手が 8 m 以内なら見る | 現在の状況から、どの Action を要求するか決める |
| Action（動作） | その場で待つ、相手を向く | キャラクターに具体的な動作をさせる |
| パラメーター | 注視距離 8 m | コードを変えずに調整できる値 |

「相手を見る」と「見ない」は、今回は同じ State の中で判断します。挨拶の後に会話へ移るなど、次の場面に別の Behavior を割り当てたいときに State を分けます。

<a id="try"></a>
## 1. 標準の注視を試す

1. **ToyKit Gear → Asset Designer → キャラクター** で編集用の NPC を選び、**Behavior Designer** を開きます。練習には、自動で別の状態へ移らない初期 State が便利です。
2. **States** でその State を選び、**Behavior → Preset** で `WatchTarget` を検索し、Lua 版を選びます。**State parameters** の注視距離を 8 m にします。視界センサーは不要です。
3. **Play** を押し、**Runtime Preview** で **Target present** をオンにします。上面図の NPC の横をクリックするか、**Target XZ** で標的を動かします。正面に置くと振り向きが見えにくいので、左右に動かしましょう。
4. 6 m で相手を向き、9 m では相手を動かしても向きが変わらないことを確認します。範囲を出ても、最初の向きには戻りません。**Recent actions** を見ると、止まったままでも何を要求したか分かります。
5. **Stop** して注視距離を 4 m に変え、再び 6 m で試します。今度は振り向きません。次の練習のために 8 m に戻します。

**Preset options → View source (read only)** で [WatchTarget.lua](../../ToyKit/Assets/Behaviors/WatchTarget.lua) を開きます。上から順に読むと、毎回 `Idle` を要求し、`ctx:distance()` で相手との水平距離を調べ、範囲内なら `FaceTarget` も要求しています。待機と旋回を組み合わせると、その場で相手を向けます。

`ctx:param("noticeDistance")` が画面の注視距離です。[WatchTarget.json](../../ToyKit/Assets/Behaviors/WatchTarget.json) の `defaults` が初期値、`fields` が表示名や単位、`actionSlots` が使う動作と既定の Action の一覧です。今回の編集は画面だけで行えます。

<a id="lua"></a>
## 2. いったん気づいた相手を 10 m まで見送る

標準版では、8 m の境目を行き来すると注視が何度も切り替わります。そこで [Flee](../../ToyKit/Assets/Behaviors/Flee.lua) が逃げ始めと逃げ終わりを別々に決める方法を借ります。**9 m にいる相手を、近づいてきたときは無視し、遠ざかるときは見続ける**のが今回の目標です。

**Preset options → Lua name** に作品内で未使用の名前（例 `WatchVisitor`）を指定し、**Convert to Lua** で複製します。注視距離と必要な Action は引き継がれます。複製したコード全体を次に置き換えます。

```lua
---@type StateBehavior
local WatchVisitor = {}

function WatchVisitor:onEnter()
    self.watching = false
end

function WatchVisitor:onTick(ctx)
    local d = ctx:distance()
    local start = ctx:param("noticeDistance")

    if not d or d >= start + 2 then
        self.watching = false
    elseif d <= start then
        self.watching = true
    end

    ctx:requestSlot("idle")
    if self.watching then
        ctx:requestSlot("faceTarget")
    end
end

return WatchVisitor
```

- **入ったとき**に `onEnter` が呼ばれます。`self.watching` は「見ているか」を覚える変数です。State に入り直すたびに未注視に戻します。
- **判断するたび**に `onTick` が呼ばれます。`ctx` は状況を調べたり、動作を頼んだりする窓口です。`d` は今回だけ使う距離です。相手がいないと `nil` になるので、数値と比べる前に `not d` で調べます。
- **8 m を超えて 10 m 未満**では、どちらの条件にも入りません。ここで値を書き換えないことが、前回の判断を保つ仕組みです。

### 同じ 9 m を二度試す

**Check syntax → Play** の順に進み、再生を止めずに上から順に試します。距離は NPC から測ります。

| 順番 | 標的の位置 | 注視 | 要求する Action |
|---|---|---|---|
| 1 | 右 9 m | まだ見ない | Idle |
| 2 | 右 8 m | 見始める | Idle ＋ FaceTarget |
| 3 | 左 9 m | 左に振り向く | Idle ＋ FaceTarget |
| 4 | 右 10 m | 左を向いたまま | Idle |
| 5 | 右 6 m → 標的をオフ | 注視を解除 | Idle ＋ FaceTarget → Idle |
| 6 | 標的を 9 m で再表示 | まだ見ない | Idle |

手順 4 は左を向き終えてから試します。意図どおりなら **Stop → Save** でグラフとスクリプトを保存します。**Play** は下書き、**Test Character** は保存済みの内容を使います。

**練習問題**　5 m で見始め、8 m で見終えるにはどこを変えるでしょうか。

<details>
<summary>答えを見る</summary>

注視距離を 5 m にし、コードの `start + 2` を `start + 3` にします。6 m → 5 m → 6 m → 8 m と動かし、二度目の 6 m だけ注視することを確認します。

</details>

<a id="actions"></a>
## 3. 作りたい動きから Action を選ぶ

標準プリセットで使う動作から 14 種類を紹介します。表では共通の `ToyKit.` を省いています。例えば逃げる判断を読むなら `ToyKit.Preset.Flee`、このプリセットから逃走を頼むなら `ctx:requestSlot("flee")` です。

| Action | 使いどころ | 読むプリセット |
|---|---|---|
| Idle | その場で待つ | Idle |
| FaceTarget | 相手の方向へ旋回する | WatchTarget |
| WalkToOffset | 出現地点からのずれを指定して歩く。x と z が両方 0 なら持ち場へ戻る | Wander、Guard |
| Patrol | 設定した巡回経路をたどる | Patrol |
| ReturnHome | 初期位置へ帰る。帰還後の遷移には `ToyKit.AtHome` を使う | ReturnHome |
| FollowLeader | Companion がリーダーについていく | FollowLeader |
| RunToTarget | 指定した距離まで相手に走り寄る | Follow |
| AdjustDistance | 目標距離より遠ければ前進、近ければ後退する | KeepDistance |
| Flee | 相手に背を向けて逃げる | Flee |
| Chase | 近接戦闘で攻撃対象を追う | AggressiveMelee |
| Observe | 攻撃の機会を待ちながら相手を観察する | DefensiveMelee |
| Strafe | 相手の周囲を左右に回り込む | Playful |
| Retreat | 攻撃後に相手から距離を取る | HitAndRun |
| Melee | 近接攻撃を一回開始する | AggressiveMelee |

### 「近づく」の書き分け

[Chase.lua](../../ToyKit/Assets/Behaviors/Chase.lua) は視認してから `RunToTarget` を要求します。名前が似た戦闘用 Action の `Chase` と区別しましょう。[KeepDistance.lua](../../ToyKit/Assets/Behaviors/KeepDistance.lua) は前進にも後退にも `AdjustDistance` を使います。既定値での判断を並べると、渡す値の意味が分かります。

| 今の距離 | 判断 | 要求 |
|---|---|---|
| 2 m | 近すぎるので 3 m まで下がる | AdjustDistance、stopDistance = 3 |
| 5 m | 3〜7 m の範囲内なので動かない | Idle ＋ FaceTarget |
| 9 m | 遠すぎるので 7 m まで近づく | AdjustDistance、stopDistance = 7 |

`ctx:request("ToyKit.AdjustDistance", {stopDistance = 3, speed = 2})` の波括弧は、今回の動作に渡す値のまとまりです。目標距離は 3 m、速さは毎秒 2 m です。

### 一撃が終わるまで待つ

[AggressiveMelee.lua](../../ToyKit/Assets/Behaviors/AggressiveMelee.lua) では、攻撃開始の結果が `Started` のときだけ、その一撃を識別する番号（ハンドル）を `self.attack` に保存します。次の更新からは `ActionWait.poll` で同じ一撃を確認し、実行中ならそこで判断を終えます。攻撃が終わってから再攻撃までの待ち時間を数えます。[Lua Utilities](lua-utilities.md) に待ち時間と終了判定の使い方があります。

<a id="next"></a>
## 4. 次に読むプリセットを選ぶ

[全25種の一覧](behavior-library.md) から Lua と設定ファイルを開けます。最初は同じ Action を使う二つを選び、どの条件で動きが変わるか比べてみましょう。

| 作りたいもの | 読む順番と注目点 |
|---|---|
| 町の住人 | Idle → Wander → Lazy。歩く場所と、休む時間を決める箇所を探す |
| 巡回する衛兵 | Patrol → Guard → ReturnHome。経路、警戒範囲、帰還後の遷移を分けて考える |
| ついてくる仲間 | Follow → FollowLeader。通常の標的とリーダーの違いを確認する |
| 人見知りする動物 | WatchTarget → KeepDistance → Shy。適正範囲の端で止まるか、中央まで動くかを比べる |
| 寄ってくる動物 | Curious → Playful → Friendly。接近後の観察、回り込み、一度だけの挨拶を比べる |
| 逃げる動物 | Flee → TimedFlee → Timid。距離、時間、確率を一つずつ試す |
| 縄張りを守る敵 | Chase → Territorial。自分からの距離と出現地点からの距離を区別する |
| 近接攻撃をする敵 | AggressiveMelee → DefensiveMelee → HitAndRun → StrafeAndAttack。攻撃の前後に何をするか比べる |
| 弱ると行動が変わる敵 | Coward → Berserker。HP が減ったときに逃げるか、攻撃間隔を短くするかを比べる |

## 思ったとおりに動かないとき

| 症状 | 最初に確かめること |
|---|---|
| 変更した動きが出ない | Play の現在の State と遷移理由（Reason）を見る。編集した State に入っているか確認する |
| 注視しない | Target present、水平距離、Recent actions を確認する。Chase など視認が必要なものでは視界センサーも確認する |
| プリセットが灰色 | 候補にマウスを置き、Role の制限や未登録の Action を確認する |
| Convert to Lua がない | Lua 実装を選ぶ。C++ 版では変換できない |
| 新しく書いた Action が動かない | API Reference で ID を確認し、文字列で直接指定する。使用 Action が変わったら Stop → Play で再構成する |

現行の Designer では各 State の Behavior から必要な Action を集めて自動装備します。別の State が使っている Action でも、今の Behavior で使うことを示す必要があります。変数で ID を渡す場合は [Lua で使用する Action](designers/character.md#lua-で使用する-action) の宣言方法を参照してください。
