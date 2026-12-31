# Scene Editor の演出・戦闘タブ

鬼ヶ島で Scene Editor を開き「演出・戦闘」を選びます。編集中はゲームを停止し、保存した値はシーンに再入場したときに読み込みます。

## カットシーン

Unfold は災いの変身です。カットの帯は再生時間に比例し、黄色い線は効果の開始時刻を表します。Rumble は地鳴り、Roar は咆哮と波のエフェクトです。開始からの秒数をスライダーで変更できます。

カメラと注視点は災いの中心からのローカル座標です。X が右、Y が上、Z が前方です。各カットの長さには補間時間を含みます。追加・削除・並べ替えで全長を変えた場合は、効果の時刻が全長以内に収まるように調整します。

## ボス戦

Calamity と MagakageBoss の形態変更 HP を 1〜99% で調整します。確認用の最大 HP を変えると、切り替え時の HP をゲージと数値で確認できます。最大 HP 自体はキャラクター定義にあります。OniTaiji では次の形態が引き継ぐ HP にも同じ割合を使います。

## プロジェクトへの組み込み

[DirectionDocument](../../../ToyKit/include/KitStudio/DirectionDocument.h) に DefinitionPaths とシーン ID を渡し、Baseline から DirectionDesc を取得します。保存先は Scenes 配下の各シーンの Direction.json です。Save は座標、長さ、補間、効果の時刻、HP の範囲を検証し、外部変更があれば書き込みを拒否します。再読み込みで未保存の編集は失われます。

新規 ID はゲーム側で使用先を登録します。[AppendShots](../../../ToyKit/include/KitCutscene/ShotSequence.h) に CutDesc、ローカル座標をワールド座標へ変換する関数、効果名から呼び出す関数への対応表を渡します。効果名は作品の定義に用意し、エディタで時刻を調整します。BattleDesc::TransitionHP で実際の最大 HP に対する下限を計算し、StopAtHealth に渡します。
