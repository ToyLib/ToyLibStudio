#pragma once

#include "KitScene/SceneAudioDesc.h"
#include <utility>

namespace toy::kit {

SceneAudioDesc ParseSceneAudio(const std::string& json);
std::string SceneAudioJson(const SceneAudioDesc& desc);

// 直近の読み込み・保存に成功した定義と競合検出用の原本を保持する。
class SceneAudioDocument
{
public:
    explicit SceneAudioDocument(std::string path = {}) : mPath(std::move(path)) {}
    const SceneAudioDesc& Settings() const { return mSettings; }
    const std::string& Path() const { return mPath; }
    bool Reload();
    bool Save(const SceneAudioDesc& settings);
    static bool SaveAs(const std::string& path, const SceneAudioDesc& settings);

private:
    SceneAudioDesc mSettings;
    std::string mPath, mSource;
};

} // namespace toy::kit
