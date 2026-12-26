#pragma once

#include "KitScene/IScene.h"
#include <vector>

namespace toy { class Application; }

namespace toy::kit::gear {

// 編集中の BGM 設定を手元に持つ。Dirty はシーンが保持している保存済み設定との差を表す。
class AudioPanel
{
public:
    explicit AudioPanel(IScene& scene) : mScene(scene), bgm(scene.GetAudio().Settings()) {}
    SceneAudioDesc& Draft() { return bgm; }
    const SceneAudioDesc& Draft() const { return bgm; }
    bool Dirty() const { return bgm != mScene.GetAudio().Settings(); }
    void Revert(Application& app);
    void Draw(Application& app, class SceneFileControls& files);

private:
    void DrawBGM(Application& app);
    IScene& mScene;
    SceneAudioDesc bgm;
    std::vector<std::string> mTracks;
    bool mPreviewFailed = false;
    std::string mStatus;
};

} // namespace toy::kit::gear
