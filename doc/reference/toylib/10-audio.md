# 第10章 Audio

[機能目次](README.md) · [宣言索引](headers.md) · [RAW 教材](../../toylib/README.md)

`AudioSystem` は BGM と手軽な効果音再生を扱います。Actor の位置にひもづく効果音には `SoundComponent` を使います。

ToyKit の [UI を登録したアプリ](12-engine-developer.md#imgui-の開発用パネル) では開発者モードの設定にかかわらず、ゲームウィンドウで **F2** を押すと音量パネルを開閉できます。**Master** は全体、**BGM** は音楽だけに適用されます。再生中の音にも即座に反映され、ゲームは停止しません。変更はその起動中のみ有効です。

## F4 の Audio タブ

開発者モードで **F4 → Audio** を開くと、OpenAL の利用可否、音量、Scene・Override・Preview の曲名と状態を確認できます。Preview、Override、Scene の順に優先され、上位の曲を解除すると下位の曲が続きから再開します。Idle は停止中または再生待ちです。Playing sources は再生中の BGM、単発音、Component 音の合計で、一時停止中の曲を含みません。音量を変更するときは F2 を使います。

`AudioSystem::GetStats()` で同じ情報を取得できます。OpenAL の初期化に失敗した場合は Unavailable と表示され、ゲームは無音で継続できます。

## BGM と全体設定

[AudioSystem](../../../ToyLib/include/Audio/AudioSystem.h) は Application が初期化・終了します。論理パスを受け取る `PlayLogicalMusic` は [AssetManager](03-asset.md) のマウント表で再生元を決めます。マウントと相対パスを個別に渡す場合は `PlayMusic` を使います。Audio.json では `BGM/...` を Assets、`Definitions/BGM/...` をゲームの定義マウントから読み込みます。

```cpp
auto* audio = GetApp()->GetAudioSystem();
audio->PlayMusic(toy::MusicLayer::Scene, toy::Mount::Assets, "BGM/Field.ogg");
audio->PlayMusic(toy::MusicLayer::Override, toy::Mount::Definitions, "BGM/Battle.ogg",
                 {.volume = 0.8f, .fadeInSec = 1.0f});

// 戦闘終了時に元の曲へ戻す。
audio->StopMusic(toy::MusicLayer::Override);
```

| API | 挙動 |
|---|---|
| `PlayMusic(layer, mount, path, params)` | Ogg Vorbis をストリーミング再生します。MusicParams の既定値は音量 1、フェードイン 0 秒。失敗時は false を返し、既存の曲を維持します。Scene に同じ曲を指定すると再生位置を保って音量だけを更新します。 |
| `StopMusic(layer)` / `StopAllMusic()` | 指定した層だけ、または全曲を停止します。 |
| `IsPlaying(layer)` | 再生中に true を返します。一時停止と再生待ちは false です。 |
| `SetLayerVolume(layer, volume)` | 指定した層の現在の曲に音量を設定します。 |
| `SetMusicEnabled(enabled)` / `SetSEEnabled(enabled)` | 音楽を無効にすると全曲停止します。SE の無効化は単発音と SoundComponent の新規再生を抑止し、再生中の音は継続します。 |
| `SetMasterVolume(volume)` / `SetMusicVolume(volume)` | 0〜1 の全体音量と音楽音量を設定します。初期値は Application_Settings.json の sound.master_volume と sound.bgm_volume です。取得には GetMasterVolume と GetMusicVolume を使います。 |

## 単発の効果音

```cpp
audio->PlaySE(toy::Mount::ToyKit, "SE/Hit.wav", {.volume = 0.6f});
audio->PlaySE3D(toy::Mount::Assets, "SE/Explosion.wav", position);
```

16 bit PCM の WAV を使います。SoundParams の音量は既定で 1 です。PlaySE3D は再生開始時の位置に固定します。定位にはモノラル WAV を使ってください。

## Actor の効果音

| API | 挙動 |
|---|---|
| `SoundComponent::SetSound(mount, path)` | 再生する効果音のファイル名を設定します。 |
| `Play()` / `Stop()` / `IsPlaying()` | 再生、停止、再生状態の確認を行います。 |
| `Enable3DSound(enable)` | 既定の `false` は 2D 再生です。`true` は Actor の位置に追従し、距離に応じて減衰します。再生中にも切り替えられます。 |
| `SetLoop(loop)` / `SetVolume(volume)` | ループと音量（0〜1）を設定します。再生中にも反映します。 |
| `SetExclusive(exclusive)` | 有効にすると、すでに再生中の `Play()` をスキップします。 |

追従音やループ音は、音を出す Actor へ Component を取り付けて使います。

```cpp
auto* sound = actor->CreateComponent<toy::SoundComponent>();
sound->SetSound(toy::Mount::Assets, "SE/Engine.wav");
sound->Enable3DSound(true);
sound->SetLoop(true);
sound->Play();
```

[SoundComponent.h](../../../ToyLib/include/Audio/SoundComponent.h)


## 使用例

Actor が所属するアプリの音声システムで、星を取った瞬間に一度だけ呼びます。毎フレーム呼ぶと再生が重なります。[実装例](../../../Game/StarRelayRaw/GameApp.cpp) では移動音を別の SoundComponent で管理しています。

```cpp
#include "ToyLib.h"

void PlayPickup(toy::Actor& actor)
{
    actor.GetApp()->GetAudioSystem()->PlaySE(toy::Mount::ToyKit, "SE/Cast.wav", {.volume = .4f});
}
```
