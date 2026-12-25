# 実行時のリソースと制作データ

`TOY_DEVELOPMENT_MODE` は通常 ON。Debug / Release と独立し、Studio 無効構成や単一ゲームでも
開発データを参照できる。OFF は配布用で、登録ゲームが一つなら直接起動し、複数なら
`--game ID` で選ぶ。開発者設定にかかわらず起動メニュー、エディタ、モニターを開かない。

| 経路 | 開発 | 配布 |
| --- | --- | --- |
| Launcher / Application の相対パスによる設定読込 | 初期化前に確定したソースルート | 実行ファイルのディレクトリ |
| GameRegistration → ProjectPaths::Mount | Game または Sandbox の作品、共通 ToyKit/Assets | 配布に含めた作品と共通素材 |
| GearPaths、Lua、インゲーム保存 | 同じ作品の KitGear、Scripts、Assets | 同梱データの読込のみ |
| Designer / Browser | 同じソースルートを明示、編集前に検証 | 配置しない |
| Vulkan 計算用 ProjectShaders | 実行ファイル側の生成物 | 同梱する生成物 |
| GearSettings | OS のユーザー設定 | 持ち込まない |

従来の作業ディレクトリ任せの起動と二重コピーを解消する。テスト用の複製は実際の編集先と分ける。
