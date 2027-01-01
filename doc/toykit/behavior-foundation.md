# Behavior の Action 割り当て

StateGraph の State ID を設定単位とする。behavior は再利用可能な定義 ID、implementation は実装選択、parameters は数値設定、actionBindings はスロット名から装備 Action ID への上書きとする。同じ定義を複数 State から利用できる。独立した設定 ID は導入しない。

## 定義と解決

- CharacterRegistry の BehaviorSpec に actionSlots を集約する。標準30種の JSON が役割、表示名、許可する Action プリセット、既定 ID、必須性を定める。標準の固定 requiredActions 宣言を廃止する。直接 ID を呼ぶ独自 Lua・C++ は直接依存を宣言する。
- State ごとに上書きと既定を合成し、直接依存と合わせて必要 ID を重複なく求める。存在、プリセット一致、Player 制限は各利用キャラクターの装備に対して検証する。未知スロット、必須の空指定はエラー。未指定なら既定を使用する。
- C++ と Lua の RequestSlot は同じ解決済み ID を通常の実行許可検査へ渡す。引数、ハンドル、完了判定、結果通知、抽選順序を保つ。直接 Request は作品固有処理で使用できる。
- CharacterAPI、Designer、Lua 解析、自動装備、プレビューが同じ定義を参照する。編集用コピーもスロットを保持する。保存と復元は ToyKit が担当する。

## 移行と検証

1. 全作品の State 別の必要 Action、実装、使用キャラクターを記録する。
2. 型、登録、解決、保存、実行 API を整備する。
3. 標準定義と両実装を移行し、作品データを監査する。割り当てを変更しない State は上書きを省略する。直接登録の挙動差を確認し、同等のものだけ統合する。
4. Designer、検証ツール、生成物、文書を更新する。旧形式の読み替えを設けない。
5. 全作品の移行前後を比較し、差し替え、型不一致、保存再読込、C++ と Lua の実行をテストする。新しい AI は別フェーズとする。
