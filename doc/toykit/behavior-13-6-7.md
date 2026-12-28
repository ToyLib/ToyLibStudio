# Phase 13.6 と 13.7　制作と実行の設計

[ロードマップ](behavior-roadmap.md) ｜ [共通 Behavior](behavior-13-5.md)

## 13.6　Studio 内で振る舞いを作って試す（実装済み）

[巡回例と操作手順](designers/character.md) ｜ [巡回用のグラフ](../../Game/StarRelay/Scenes/Delivery.cpp) ｜ [制作・再読込テスト](../../tests/Smoke/DesignerRuntime.cpp)

巡回例では Master に ToyKit.WalkToOffset を装備し、初期割り当ては Receptionist を維持した。歩行は Tick ごとにそのフレーム分の移動を要求する。13.7 の継続型 Action とは寿命が異なる。

StarRelay の Master を題材にする。既定の Receptionist はそのまま残し、別のグラフを選択すれば巡回を試せるようにする。ゲーム固有の距離条件は既存登録を使う。新しい C++ は時間判定と移動など他のキャラクターにも使える機能に限定する。

| 段階 | 操作と実装 | 検証 |
|---|---|---|
| 13.6.0 | State Graph、State、Transition、Behavior の表示を揃える。単発の手動遷移と保存されるルールを区別する | 未保存編集、複製、画面往復を維持 |
| 13.6.1 | 同じ下書きにグラフと一覧の二つの表示を用意。ノード選択で詳細を編集。始点・終点と登録条件を選んで接続。実行中は現在地と直前の経路を強調 | 双方向、割り込み、Pop、全状態からのルールを区別。保存・再読込で優先順を維持 |
| 13.6.2 | Lua の request 文字列で登録済み候補と説明を表示。入力の要否、宣言・装備を確認し、フック雛形を挿入。リテラルの未登録 ID と構文エラー行に移動 | 日本語コメント、引用符、既存の閉じ括弧、別ファイル切替、入力必須の Move を確認。動的な ID は実行時検査 |
| 13.6.3 | プレビュー限定の Agent 停止、状態固定、手動遷移、スタック、拒否理由、Lua の print と self を表示。固定中も Tick と Input は継続 | Pause / Step、Push / Pop、再開、無効な要求、再読込時に別個体へ混ざらないことを確認 |
| 13.6.4 | Waiting → Patrol → Waiting の時間遷移と、両状態から Greeting への接近割り込みを作る。離脱時は Waiting。登録済みの機能だけを Lua と JSON から組み合わせる | 接近を時間より優先し、離脱と反復時の位置を確認。GL / Vulkan の既定本編を回帰検査 |

グラフ座標とデバッグ設定はゲームデータに保存しない。自動配置を使う。API 情報は 13.5 の登録から取得し、未リンク時の制約を維持する。self は Lua コードを呼ばずに基本値だけを読み、表示量とログ件数を制限する。シーン依存の効果は本編に任せる。

## 13.7　複数フレームにまたがる Action（実装済み）

Agent が状態を選び、Behavior が要求し、ActionController が個体別の実行中 Action を管理する。State を攻撃モーションごとに増やさない。まずテスト専用の斬撃・詠唱で検証し、OniTaiji の実装は Phase 14 で移す。

| 段階 | 仕様 | 完了条件 |
|---|---|---|
| 13.7.0 | ActionSpec に瞬間・継続、占有チャネル（移動・上半身など）、優先度、割り込み可否を宣言。継続型は個体別インスタンスを生成 | 既存の瞬間要求と戻り値を維持。多重要求で二重起動しない |
| 13.7.1 | 受付時に世代付きハンドルを発行。Start → Update → Completed / Cancelled / Failed を一度だけ通知。受付拒否にはハンドルを発行しない | C++ と Lua で同じ状態照会・取消・結果取得。古いハンドルから別の実行を操作できない |
| 13.7.2 | 競合時は全チャネルを先に検査。空きなら受付、同優先度は先着、上位かつ中断可能なら交代。強制 Reset・死亡・破棄は全件取消 | 拒否時に既存動作や MP を変えない。終了フック内の再要求は次の更新まで保留 |
| 13.7.3 | 所有 State の Exit で取消。Suspend は原則取消、明示した動作だけ休止・復帰。発射済みの弾はシーン所有。攻撃判定と消費の確定時点を Action ごとに指定 | 詠唱中断で未発射、発射後は弾を維持、消費・命中は一度。Pause 中の時計停止と Step を確認 |
| 13.7.4 | Designer に実行中のチャネル、進捗、中断理由と履歴を表示。シーン依存は Ingame の検討対象 | 斬撃中の移動、被弾による取消、同時要求、死亡、再読込を両言語で比較 |

更新は遷移適用、Behavior の Tick、実行中 Action の時間更新、終了結果の確定の順。入力からの要求も同じ受付経路を通し、1 シミュレーションステップに一度だけ時間を進める。結果は次の Behavior 更新から参照できる。再読込時は新しいスクリプトの検証後に旧所有分を終了し、検証失敗時は実行中の動作を維持する。

### 実装と使い方

[ActionController](../../ToyKit/src/KitCharacter/Actions/ActionController.cpp) ｜ [C++ API](../../ToyKit/include/KitCharacter/CharacterRuntime.h) ｜ [テスト実装](../../tests/Smoke/ActionLifecycle.h) ｜ [Designer での確認](designers/character.md)

既存の瞬間 Action は handler を使う。継続型は create で新しい ActionInstance を返す。両方の同時指定は登録エラー。次は独立したタイマーの例。

```cpp
struct Charge final : runtime::ActionInstance
{
    float elapsed = 0;
    runtime::ActionStatus Update(Character&, float dt) override
    {
        elapsed += dt;
        return elapsed >= 0.5f ? runtime::ActionStatus::Completed : runtime::ActionStatus::Running;
    }
};

runtime::ActionSpec spec{"Game.Charge", "詠唱", {}};
spec.policy.channels = {"UpperBody"};
spec.policy.duration = 0.5f;
spec.policy.cancelOnDamage = true;
spec.create = [] { return std::make_unique<Charge>(); };
registry.RegisterAction(std::move(spec));
```

- canStart は副作用を持たない事前判定。チャネル検査の後、既存 Action を中断する前に呼ぶ。受付拒否時にはコストを消費しない。duration は表示用の目安。終了は Update の戻り値で確定する。Start / Update の例外は Failed として記録する。
- Finish は終了ごとに一度呼ばれる。戻り値を空文字にすれば後続なし。宣言済みの Action ID を返すと次の更新で所有 State の Context から要求する。状態を離れた場合は破棄する。終了処理内の直接の再入要求は拒否する。
- チャネルは継続中だけ占有する。中断可能な既存 Action より新しい要求の優先度が高いときに交代する。interruptible は優先度による交代の可否であり、所有者の明示取消や死亡による強制終了には適用しない。resumeOnPop の場合、休止中は占有と時間更新を止める。
- C++ は `auto [result, handle] = ctx.Request(id);` で要求し、`ctx.Status(handle)` と `ctx.Cancel(handle)` を使う。結果だけが必要なら `ctx.Request(id).result` を読む。ハンドルはプロセス内で個別に採番し、保存しない。受付拒否と瞬間 Action のハンドルは C++ では 0、Lua では nil。
- Lua は処理中の State ごとに self にハンドルを保持できる。照会は所有する個体と State に限定し、終了履歴は個体ごとに直近 64 件を残す。期限切れや別の所有者は Unknown を返す。

```lua
local M = {}
function M:onEnter(ctx)
    local result, handle = ctx:request("Game.Charge")
    self.charge = handle
end
function M:onTick(ctx, dt)
    if not self.charge then return end
    local status, elapsed, reason = ctx:status(self.charge)
    if status ~= "Running" and status ~= "Suspended" then
        print(status, elapsed, reason)
        self.charge = nil
    end
end
return M
```

途中取消は ctx:cancel(self.charge) を呼ぶ。スクリプトの入替は検証を先に行い、成功時に旧状態の継続 Action を終了する。テストでは発射回数をカウンタで確認する。弾の生成・残存、MP や攻撃判定への接続は Phase 14 で各ゲームの実装に合わせる。
