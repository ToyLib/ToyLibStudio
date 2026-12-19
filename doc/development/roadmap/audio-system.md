# AudioSystem 設計整理

main 14b4bf31 から codex/audio-system で実施。SoundMixer の公開操作と OpenAL を維持し、リソース、再生状態、デバイスの寿命を分ける。

| 段階 | 実施内容 | 確認事項 |
|---|---|---|
| Phase 0 | 呼び出し元と終了順を調査し、回帰テストを追加 | シーン曲、割り込み、試聴と復帰、2D・3D・追従音、キャッシュ回収 |
| Phase 1 | AudioDevice、AudioSource とリスナー更新の分離 | 初期化失敗、終了順、所有権と解放 |
| Phase 2 | MusicPlayer と MusicStream を分離し、各ストリームに専用のデコーダを持たせる | 試聴、割り込み、シーンの優先順、同曲継続、フェードとループ |
| Phase 3 | SoundEffectPlayer と SoundComponent で再生処理を共有 | 定位、音量、有効設定、再生中のバッファ保持 |
| Phase 4 | F7 の Audio タブ、利用ガイド、統合テスト | 再生状況と実際の状態の一致、ゲームと Studio の互換性 |

各段階でビルドと対象テストを実行し、個別にコミットする。別バックエンド、専用スレッド、ソースプール、エフェクト、クロスフェード、Audio Bus、非同期ロードは対象外。

### Phase 0

SceneAudio がシーン曲、AudioPanel が試聴、KitCore とゲームが単発音、Actor が SoundComponent を使う。Application はゲーム終了とキャッシュ解放の後に OpenAL を停止する。単発音と追従音は再生中の SoundEffect を保持する。従来の SetSoundEnable は単発音の新規再生にだけ作用する。

ビルド先から `TOY_TEST_AUDIO_LIFETIME=1 ./MaterialSmoke GL` または VK で実行する。OniTaiji の同一曲を三段に重ね、逆順に解除する。音量ゼロで API 成否、定位切替、バッファ保持を検査する。聴感やサンプル単位の再開位置は判定しない。

### Phase 1

AudioDevice がコンテキストを管理し、UpdateListener は従来のカメラ座標変換を維持する。音声が使えない場合は再生開始を見送る。Music と単発音のソースは AudioSource で所有し、バッファ解放前に破棄する。

### Phase 2

Music は検証済みのパスと形式を保持する。MusicPlayer は三つの再生枠の優先順位と復帰を管理し、MusicStream はそれぞれ専用の MusicDecoder、ソース、キューを所有する。低レベルの ReadChunk と Rewind は MusicDecoder に移した。初回は形式の検証と再生開始でファイルをそれぞれ開く。再生中に全曲をメモリへ展開しない。

### Phase 3

SoundEffectPlayer が単発音と Component の再生を所有し、EffectVoice が定位、音量、ループ、バッファ保持を担当する。Component は弱参照で操作する。SetSoundEnable(false) は両方の新規再生を抑止し、再生中の音は継続する。Component の音量も 0〜1 に揃える。

### Phase 4

[F7 の Audio](../../reference/toylib/10-audio.md#f4-の-audio-タブ) が選択されている間に SoundMixer::GetStats() で曲名とソース状態を取得する。シーン曲と割り込みの一時停止、試聴失敗時の継続、解除時の復帰、Component の開始・停止を MaterialSmoke で検査した。

macOS / M4 Pro の Debug で CMake と Xcode のビルド、CTest 22 件、GameplaySmoke、GL・VK の MaterialSmoke（音声検査有効）と OverlaySmoke が成功。ビルド先の検証用コピーで Audio タブを選択し、両バックエンドで描画を確認した。GL で OpenAL Soft のドライバを無効にした場合にも Unavailable の状態で OverlaySmoke が完走した。Windows・Linux、Release、聴感の確認は未実施。
