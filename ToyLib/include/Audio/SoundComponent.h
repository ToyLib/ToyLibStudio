// Audio/SoundComponent.h
#pragma once
#include "Engine/Core/Component.h"
#include <string>
#include <memory>

namespace toy {
namespace detail { class EffectVoice; }
//----------------------------------------------
// SoundComponent
//  - Actor に取り付けて使用する 3D/2D サウンド再生コンポーネント
//  - 再生中の音源は AudioSystem が所有し、コンポーネントから弱参照で操作する。
//  - 距離減衰やループ、オート再生、排他制御などをサポート
//----------------------------------------------
class SoundComponent : public Component
{
public:
    SoundComponent(class Actor* owner, int updateOrder = 100);
    ~SoundComponent();
    
    // 再生する効果音ファイル（AssetManager 経由でロード）
    void SetSound(const std::string& mount, const std::string& path);
    
    // 再生 / 停止 / 状態チェック
    void Play();
    void Stop();
    bool IsPlaying() const;
    
    // 基本設定
    void SetVolume(float volume);
    void SetLoop(bool loop);
    void SetAutoPlay(bool autoPlay) { mAutoPlay = autoPlay; }
    
    // 既定は 2D。true で Actor に追従する。再生中の変更も即時反映する。
    void Enable3DSound(bool use3DSound);

    // 排他モード
    //  - true の場合、このコンポーネントが再生中なら再生しない
    void SetExclusive(bool isExclusive) { mIsExclusive = isExclusive; }
    
    // 毎フレーム呼ばれる（Actor の位置を反映し、減衰計算など）
    void OnUpdate(float deltaTime) override;
    
private:
    const Vector3* SpatialPosition() const;

    // 再生するサウンド名（AssetManager のキーになる）
    std::string mMount, mPath;
    
    // ボリューム（0.0〜1.0）
    float mVolume{1.0f};

    bool  mIsLoop{};      // ループ再生するか
    bool  mAutoPlay{};      // 生成直後に自動再生するか
    bool  mUse3DSound{};      // 3Dサウンド（距離減衰を使うか)
    bool  mIsExclusive{};      // 排他モード

    bool  mHasPlayed{};      // AutoPlay 用フラグ

    std::weak_ptr<detail::EffectVoice> mVoice;
};

} // namespace toy
