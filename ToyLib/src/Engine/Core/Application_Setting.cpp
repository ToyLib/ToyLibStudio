#include "Utils/Log.h"
#include "Engine/Core/Application.h"
#include "Utils/JsonHelper.h"
#include "Render/RenderBackendState.h"
#include "Audio/AudioSystem.h"

namespace toy {

//=============================================================
// Application::LoadSettings
//   - デフォルトのウィンドウサイズ
//=============================================================
bool Application::LoadSettings(const std::string& defaultPath, const std::string& userPath)
{
    //---------------------------------------------------------
    // デフォルト設定を読み込み、実行環境ごとの設定ファイル(userPath)で上書き。
    // userPath が無ければデフォルト値で新規生成する。
    //---------------------------------------------------------
    nlohmann::json data;
    if (!JsonHelper::LoadWithUserOverride(defaultPath, userPath, data))
    {
        toy::LogError("Failed to open Application settings file: %s", defaultPath.c_str());
        return false;
    }

    if (data.contains("debug"))
    {
        toy::LogWarn("%s / %s: replace debug with developerMode.", defaultPath.c_str(), userPath.c_str());
        return false;
    }
    
    //---------------------------------------------------------
    // 描画バックエンド
    //   "renderer_backend": "GL" "VK"
    //---------------------------------------------------------
    if (RenderBackendState::Get().Type() == RenderBackendType::Unknown)
    {
        std::string backend;
        JsonHelper::GetString(data, "renderer_backend", backend);
        RenderBackendState::Get().Set(ParseRenderBackend(backend));
    }

    //---------------------------------------------------------
    // ウィンドウサイズ、
    //   "screen": {
    //       "screen_width":    1280
    //       "screen_height":  768
    //  }
    //---------------------------------------------------------
    if (data.contains("screen"))
    {
        JsonHelper::GetInt(data["screen"], "screen_width",  mScreenWidth);
        JsonHelper::GetInt(data["screen"], "screen_height", mScreenHeight);
        JsonHelper::GetBool(data["screen"], "fullscreen", mIsFullScreen);
        JsonHelper::GetBool(data["screen"], "fullscreen_use_setting_resolution",
                             mFullscreenUseSettingResolution);

        // フルスクリーン時に狙う解像度も同じ設定値を使う
        mFullscreenWidth  = mScreenWidth;
        mFullscreenHeight = mScreenHeight;
    }
    
    //---------------------------------------------------------
    // ターゲットFPS
    //   "target_fps": 60 (0=Unlimited)
    //---------------------------------------------------------
    JsonHelper::GetInt(data, "target_fps", mTargetFPS);

    //---------------------------------------------------------
    // サウンド
    //   "sound": {
    //       "master_volume": 1.0,
    //       "bgm_volume": 1.0
    //   }
    //---------------------------------------------------------
    if (data.contains("sound"))
    {
        float masterVolume = mAudioSystem->GetMasterVolume();
        JsonHelper::GetFloat(data["sound"], "master_volume", masterVolume);
        mAudioSystem->SetMasterVolume(masterVolume);

        float bgmVolume = mAudioSystem->GetMusicVolume();
        JsonHelper::GetFloat(data["sound"], "bgm_volume", bgmVolume);
        mAudioSystem->SetMusicVolume(bgmVolume);
    }

    //---------------------------------------------------------
    // Developer Mode
    //   developerMode.editorWindow は未指定なら従来のゲーム画面内表示。
    //---------------------------------------------------------
#ifdef TOY_DISTRIBUTION
    mDeveloperMode = mEditorWindow = false;
#else
    JsonHelper::GetBool(data["developerMode"], "enabled", mDeveloperMode);
    JsonHelper::GetBool(data["developerMode"], "editorWindow", mEditorWindow);
#endif

    
    toy::Log("Loaded Application settings from %s (override: %s)", defaultPath.c_str(), userPath.c_str());
    return true;
}

} // namespace toy
