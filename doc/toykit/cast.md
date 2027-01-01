# Cast プリセット設計

基準は main の f60d257f。詠唱開始時の照準固定、予告、発射の時刻管理、終了と中断を ToyKit に集約する。初版は対象を指定する技を扱う。技の選択や再使用の判断は Behavior が行う。

## 既存の6技を基準にする

[禍影](../../Game/OniTaiji/src/MagakageActions.h) と [覚醒後のCalamity](../../Game/OniTaiji/src/CalamityActions.h) の呼び出し ID は維持する。表では OniTaiji. を省略した。

| ID | 時間基準と発射・判定 | 作品側の処理 |
|---|---|---|
| BlackFireball | 1.1 秒 | 黒炎弾 1 発 |
| ShadowDrain | 1.3 秒 | 3 方向、命中時に生存中の術者を 12 回復 |
| ShadowEcho | 1.1、1.5、1.9 秒 | 同じ照準点へ各 1 発 |
| ShadowCurse | 1.6 秒 | 半径 1.9 の輪から外向きに 12 発、呪印を付与 |
| WingVolley | モーションの 35、51、67% | 上段から左右 1 対ずつ。各翼から遮蔽を再確認 |
| CoreBeam | モーションの 60.5〜79% | 既存の攻撃判定を有効化。弾の生成は 0 回 |

禍影は最終発射から 0.4 秒後に完了し、通常被弾では中断しない。覚醒後の2技は既存の AttackAction が終了を決め、被弾で中断する。秒数への一律変換はモーション速度変更時に判定がずれるため避ける。

[ProjectileAttack](../../ToyKit/src/KitCharacter/Actions/Combat/ProjectileAttackAction.cpp) は初弾までの照準更新、最小距離、対象消失、各弾の遮蔽とクールダウンに独自の規則がある。初版は変更しない。

## 定義と登録

プリセット名は Cast。Guard と異なりモーションや発射内容に共通の既定値がないので、明示的に登録した ID だけ実行可能にする。Lua は従来どおり `ctx:request("OniTaiji.ShadowEcho")` を一度発行し、ハンドルで終了を待つ。requiredActions、StateGraph、ボスの行動順を維持する。

Character v17 の actionDefinitions に CastDesc を追加する。例は禍影の残響。

```json
{
  "id": "OniTaiji.ShadowEcho",
  "preset": "Cast",
  "settings": {
    "effect": "OniTaiji.ShadowEcho",
    "originHeight": 1.4,
    "cancelOnDamage": false,
    "timing": {
      "type": "Seconds",
      "charge": "charge",
      "release": "release",
      "blend": 0.12,
      "windup": 1.1,
      "waves": 3,
      "interval": 0.4,
      "recovery": 0.4
    }
  }
}
```

- ID は Behavior が要求する名前、effect は発射・演出処理のキー。異なる ID で同じ effect を再利用できる。1 wave は1回の発射処理で、弾の個数は effect が決める。
- timing は型付きの選択式。Seconds は上例の構えと解放を使う。Motion は motion キーと AttackTiming を持つ。翼弾は wingVolley、判定区間 0.35〜0.8、useHitbox=false、firstShot=0.35、interval=0.16、waves=3。紅蓮砲は coreBeam、useHitbox=true、waves=0、発射時刻なし。両方とも originHeight=2。
- 有限値、解決可能なモーション、非負の時間、1〜64 波、複数波なら正の間隔を検証する。Motion は判定区間と最終発射が 0〜1 に収まること。0 波は攻撃判定のみの Motion に限定する。64 は1更新での過剰な発射を防ぐ上限。
- ToyKit に標準の単発直進弾を用意し、ProjectileAsset を選べば作品コードなしで使えるようにする。作品独自の effect はモジュールが登録し、対応キャラクター、必要な素材、対応する時間基準や波数を検証する。翼弾は3波に限定する。未登録・不適合は理由を表示して実行を拒否する。

[CharacterRegistry](../../ToyKit/src/KitCharacter/Module/CharacterRegistry.cpp) は作品モジュールを先に導入する。ここでは effect と説明を登録し、RegisterBindings で各 CastDesc から ActionSource::Character の ActionSpec を作る。現行の6件の RegisterAction は移行時に削除し、同一 ID を二重登録しない。明示設定専用の Cast は標準 ID に依存せず Designer の追加候補に載せる。CharacterAPI.json は作品の C++ 登録を記録し、移行した6件は除外する。BehaviorAPI.lua には各キャラクターの定義から6件の ID と説明を収集する。

## 実行と中断

1. Movement と UpperBody を占有し、優先度 1、割り込み・Pop 復帰なし。対象の被弾中心を開始時に一度取得し、術者位置と originHeight から ClearAttackPath を確認する。拒否時は音や予告を出さない。禍影は移動可否と撃破を確認して向きを合わせ、Motion は現行どおり AttackAction の開始成功を待つ。
2. 成功後に予告を1回開始する。照準はワールド座標の値で保持し、対象が移動・消失しても追尾しない。発射原点は毎回術者から求める。禍影の発光と ShadowArt、CalamityAttack、SE、技固有の射線判定は作品側が担当する。
3. Seconds は Action の経過秒、Motion は攻撃中の正規化再生時刻を AttackAction.Update の直前に読む。初回発射時だけ Seconds の release を単発再生する。未処理の波番号を保持し、更新が複数の時刻をまたいでも順に各1回だけ発射する。中断・死亡時は残りを発射しない。
4. Finish は予告を1回解除し、Motion は AttackAction.Finish に委譲する。死亡・被弾・次の技のモーションを上書きしない。発射済みの弾は個体別の Resident で更新し、通常終了や被弾中断後も残す。術者の死亡・消滅時は現行どおり消去する。
5. 照準点、現在の段階、次の発射、発射済み波数を InspectCast で公開する。Designer は型付き設定を編集し、単体試行と Action Lab で照準線、予告、発射数、中断を確認できるようにする。JSON の読み書きと検証は ToyKit が担当する。

## 実装順と回帰確認

1. 移行前の6技の発射時刻・数・中断・予告解除をテストで固定する。CastDesc、保存と再読込、不正値の検証を追加する。
2. ToyKit に CastAction、標準直進弾、作品用の発射・演出登録と個体別の管理を実装する。20 / 60 Hz、低フレーム時の複数波、対象移動・消失、遮蔽、発射直前の死亡、2個体の同時実行を確認する。
3. Character Designer、Action Lab、API 生成と補完を対応させる。プロジェクトをリンクしていない編集環境でも未解決の effect を保存時に落とさない。
4. MagakageBoss と CalamityAwakened の2定義と作品コードを同時に移行する。旧実装を削除する。吸命・呪印、翼の対、紅蓮砲の判定時間、ボス遷移、既存 ProjectileAttack を GameplaySmoke と OniTaijiEventSmoke で照合する。

影響は中〜大。特に作品単位で登録していた技の一覧とキャラクター別の実行定義の整合、AttackAction の更新順、発射後の弾の寿命が回帰リスク。ToyLib、入力、既存の Lua 要求 API の変更は想定しない。

## 検証方法

- [CharacterTests](../../tests/ToyKit/CharacterTests.cpp) は Seconds と Motion を同じキャラクターに登録して保存・再読込し、連射間隔 0 の拒否を確認する。
- [GameplaySmoke](../../tests/Smoke/GameplaySmoke.cpp) の CheckBossCast は移行前から同じ6技を 20 / 60 Hz で実行し、予告値、完了、解放と終了の時刻を照合する。移行後は Cast の登録、波数、翼の発射時刻も確認する。
- CheckCastLab は被弾後の手動解除、標準直進弾、対象移動と消失、複数波をまたぐ更新、被弾中断を確認する。
- [OniTaijiEventSmoke](../../tests/Smoke/OniTaijiEventSmoke.cpp) の --battle-arts と --battle-arts-evade で、6発の翼弾、紅蓮砲の命中と回避、4術の弾数、吸命、呪印、戦闘後の遷移を比較する。
