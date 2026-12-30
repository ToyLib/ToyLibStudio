# Hero と Noriko の描画比較

macOS・Apple M4 Pro、1280 × 720。OpenGL と Vulkan のそれぞれで、同じカメラと再生時刻の Assimp 経路と cgltf 経路を比較した。画像は左から GL 旧・GL 新・VK 旧・VK 新。数値は切り出し・縮小前の RGB 値を比較した結果。1階調は8ビットの色成分で1/255に相当する。

## Noriko

![Noriko の待機・歩行と norikotest2 の Action](noriko-render-comparison.png)

計測当時、OniTaiji の Assets/Field と KitGear/Models/Field にある noriko.glb はバイト単位で同一。両パスで IDLE 中央の新旧差は GL 38画素、VK 42画素、最大1階調だった。以下は Assets/Field で各クリップの25%、50%、75%を調べた結果。各列は3時点での最大値。

| ファイル | モーション | GL 差分画素数 | VK 差分画素数 | 最大色差 |
|---|---|---:|---:|---:|
| noriko.glb | IDLE | 75 | 76 | 1階調 |
| noriko.glb | WALK | 265 | 403 | 3階調 |
| norikotest2.glb | Action | 200 | 202 | 3階調 |

待機中の顔の向きと歩行中の脚の位置に目立つずれは見られなかった。

## Hero

![ToyKit の Hero M と Hero F の立ち・走り・斬撃](hero-render-comparison.png)

[全モデルの比較](assimp-render-diff.csv) のうち Hero は ToyKit 14件、鬼退治6件。standing 中央の結果は次のとおり。

| 対象 | 件数 | GL 差分画素数 / 件 | VK 差分画素数 / 件 |
|---|---:|---:|---:|
| ToyKit の男性7件、鬼退治の hero_m、hero_m_legacy、hero_f_blue | 10 | 0 | 0 |
| ToyKit の女性7件、鬼退治の hero_f とそのコピー | 9 | 20 | 20 |
| 鬼退治の AceRTP_hero | 1 | 32 | 12 |

20画素の差はすべて1階調。追加で ToyKit の hero_m と hero_f を standing・run・slash の25%、50%、75%で確認した。両 API で男性は全9時点、女性は走りと斬撃の全6時点で完全一致した。女性の standing だけ50%で20画素、75%で11画素に1階調の差があった。

### AceRTP_hero の対照実験

画面上端に装備が見切れたため、このモデルのみ追加検証ではカメラを引いた。3クリップ計9時点で、1フレームあたりの差は最大 GL 50画素、VK 29画素。8階調を超える差は最大 GL 11画素、VK 2画素だった。姿勢行列の要素差は最大約 7.16 × 10⁻⁷。検証用に旧経路の行列を新経路に渡すと、両 API の全9時点で画素差がゼロになった。

[モーションごとの計測値](hero-noriko-motion.csv) の changed は差のある画素数、over_8 は1成分でも差が8階調を超えた画素数、max は最大階調差。対象は代表フレームで、連続再生の全フレームや全色の全クリップは検証していない。
