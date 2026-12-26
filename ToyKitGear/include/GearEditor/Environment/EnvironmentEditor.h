#pragma once

#include <string>

namespace toy { class Application; }

namespace toy::kit { class SceneEnvironment; class EnvironmentEditing; }

namespace toy::kit::gear {

// SceneViewer のセッション単位でプリセット編集の状態だけを保持する。
class EnvironmentEditor
{
public:
    void DrawContents(Application& app, EnvironmentEditing& environment, bool paused);
    static void DrawPreview(Application& app, SceneEnvironment& environment);

private:
    void DrawPresets(EnvironmentEditing& environment);
    std::string mNewPreset, mPendingPreset;
    bool mGuides = false;
    bool mCreateFailed = false, mSwitchFailed = false;
};

} // namespace toy::kit::gear
