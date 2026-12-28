# ToyLibStudio 共通開発ルール

このリポジトリで作業する Codex と Claude Code の共通ルールです。
作業対象のディレクトリに固有の開発ルールがある場合は、そちらも確認してください。

## 各層の責務

- `ToyLib` は描画、物理、入力などの汎用エンジン機能を担当する。
- `ToyKit` はゲーム制作向けの共通機能、データ定義、永続化の API を担当する。
- `ToyKitGear` は Designer の編集 UI とプレビューを担当する。
- `Game` は作品固有の仕様とコンテンツを担当する。

## Designer とデータ管理

- Designer は `Desc`、`Draft`、`StateGraph` などの型付きデータを編集する。
- Designer から JSON ファイルを直接読み書きしない。JSON のキー、構造、シリアライズ処理は ToyKit 側で管理する。
- 読み込み、検証、保存、削除、外部変更の検出、保存失敗時の復元は ToyKit の対象データ用 API を経由する。
- 必要な API がなければ ToyKit 側に追加する。既存の例として、キャラクター定義には `ReadCharacter` と `SaveCharacter`、行動定義には `BehaviorProject` を使う。

## 実装方針

- 既存の API と共通機能を確認し、再利用を優先する。
- 仕様変更時は旧仕様や互換処理を残さず、影響する既存データも新仕様に移行する。
- 公開 API を変更したら、関連する文書とテストを更新する。

## C++ コーディングスタイル

`ToyLib`、`ToyKit`、`ToyKitGear`、`Game/OniTaiji` の手書きの C++ に適用する。
新規実装や改修時に追加するコードは以下に従う。規約に合わせるためだけに既存の識別子をリネームしない。

### 命名規則

| 対象 | 規則 | 例 |
| --- | --- | --- |
| クラス・構造体・列挙型・列挙子 | PascalCase | `GameApplication`、`FlowState::Running` |
| 関数・メソッド | PascalCase | `SpawnCharacters()` |
| ローカル変数・引数 | camelCase | `playerPosition`、`deltaTime` |
| 内部状態を保持するメンバ変数 | `m` + PascalCase | `mCurrentScene` |
| 公開データ構造体のフィールド | `m` を付けず camelCase | `CharacterDesc::moveSpeed` |
| 名前付き定数 | `k` + PascalCase | `kMaxPlayers` |
| 名前空間 | 小文字 | `toy::kit` |

`Desc`、`Draft`、`Settings` など、データの受け渡しや編集を目的とする構造体には、公開データの命名規則を使う。

### 書式とコメント

- Allman スタイルを使い、クラス・構造体・関数・制御文の開き波括弧は次の行に置く。短いアクセサーは `float GetSpeed() const { return mSpeed; }` のように 1 行で書いてよい。
- インデントはスペース 4 つとする。`public:`、`protected:`、`private:` はクラス・構造体の宣言と同じ深さにそろえる。
- `if`、`else if`、`else`、`for`、`while`、`do ... while` の本体を必ず波括弧で囲む。早期 `return` などの 1 文だけでも、開き波括弧・本体・閉じ波括弧をそれぞれ別の行に書く。
- クラス・構造体では、メンバ変数の宣言時に `=` を使わず、`int count{};`、`bool active{};`、`Actor* target{};` のようにゼロ・偽・ヌルは `{}`、それ以外は `float speed{1.0f};` のように `{値}` で初期化する。`{}` で型や初期値が変わる場合は、必要な引数を明示して元の意味を保つ。
- コメントは日本語を基本とする。

## 検証

- 変更に関連するビルドとテストを実行する。
- データ形式を変更した場合は、保存と再読み込みで値が保たれることを確認する。
- 実際に確認した範囲と未確認事項を報告する。
