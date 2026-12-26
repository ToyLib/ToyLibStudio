<p align="center">
  <img src="./toylib_logo.png" alt="ToyLib logo" width="300"/>
</p>

# ToyLib Studio

<p align="center">
  <a href="./LICENSE">
    <img src="https://img.shields.io/badge/License-MIT-blue.svg" alt="License: MIT">
  </a>
  <a href="https://github.com/ToyLib/ToyLibStudio/issues">
    <img src="https://img.shields.io/github/issues/ToyLib/ToyLibStudio" alt="Issues">
  </a>
  <a href="https://github.com/ToyLib/ToyLibStudio/stargazers">
    <img src="https://img.shields.io/github/stars/ToyLib/ToyLibStudio?style=social" alt="Stars">
  </a>
</p>

ToyLib Studio は、軽量ゲームエンジン ToyLib を基盤に、C++20 でゲームプログラミングを学びながら作品を作れる開発環境です。

「ゲームプログラマのオモチャ」をコンセプトに、描画や入力、シーン管理の仕組みをソースコードで追い、自分で拡張しながらゲームを作れます。

## はじめに

[環境を構築する](doc/setup/README.md) → [ランチャーで作品を選ぶ](doc/setup/launcher.md) → 好きなコースでゲームを作る。

| コース | 最初に作るもの | こんな人に |
|---|---|---|
| [ToyLib RAW](doc/toylib/README.md) | 動くバーを止めるゲーム | C++ で入力・描画・判定を組み立てたい |
| [ToyKit Gear](doc/toykit/README.md) | 師匠を探す 3D ゲーム | エディタで遊べる場面を作り、コードで拡張したい |

## サンプルから学ぶ

[Star Relay を3つの方法で作る](doc/examples/star-relay.md) では、Toby が集める星を8個から9個に増やします。師匠が登場する条件をどこで決めるか、同じ変更を3版で試して比べられます。

| 作品 | 最初に読むところ |
|---|---|
| [StarRelayRaw](Game/StarRelayRaw/README.md) | ToyLib で入力、星の回収、勝敗判定の順番を組み立てる |
| [StarRelay](Game/StarRelay/README.md) | ToyKit の C++ API で配置と進行条件を定義する |
| [StarRelayGear](Game/StarRelayGear/README.md) | Gear で配置を編集し、Lua で Toby の操作や師匠の反応を決める |

## ToyKit と ToyKit Gear の関係

**ToyKit** は、シーンやキャラクターの管理など、ゲーム制作でよく使う機能を提供します。必要に応じて **ToyKit Gear** を追加すると、シーンの編集や実行中のデバッグができます。

![ToyLib を共通基盤とする ToyKit と ToyGen。ToyKit Gear は ToyKit に追加できる編集・デバッグツール](doc/library-architecture.svg)

エディタを試すなら、[MyGame を作る](doc/toykit/starter.md) から始めてください。生成した作品には Gear が組み込まれているので、開発者モードで起動して [F10 → Layout](doc/toykit/layout.md) を開くと、師匠の位置を変更できます。

[マニュアル総合目次](doc/README.md) · [API リファレンス](doc/reference/README.md) · [ToyGen で AI と作る](doc/toygen/README.md) · [作品集](doc/examples/README.md)

## 📚 License

This project is licensed under the [MIT License](./LICENSE).

You are free to use ToyLib in:
- personal projects
- educational use
- commercial products

---

## ⚠ Trademark Notice

The name **"ToyLib"** and its logo are unregistered trademarks of **Daisuke Nishimori**.
They may not be used to represent other projects without explicit permission.

---

## 🤝 Contact & Feedback

Questions, ideas, and suggestions are welcome.
Please open an issue on the
[GitHub Issues page](https://github.com/ToyLib/ToyLibStudio/issues).
