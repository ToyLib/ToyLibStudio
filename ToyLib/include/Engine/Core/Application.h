#pragma once

#include "Engine/Developer/DebugStats.h"
#include "Engine/Core/ActorManager.h"
#include "Engine/Core/IApplicationUI.h"

#include <SDL3/SDL.h>
#include <memory>
#include <string>

namespace toy {

// ツールのプレビュー用。UI と UpdateGame は実時間で動かす。
enum class SimulationMode { Running, Paused, Step };
inline constexpr float SimulationStepSeconds = 1.f / 60.f;


//=============================================================================
// Application
//  エンジンの初期化から終了までを管理する。
//  メインループでは入力、フレーム更新、描画の順に各システムを呼び出す。
//=============================================================================
class Application
{
public:
    Application();
    virtual ~Application();
    
    // ゲームの UI 座標系。物理ウィンドウの設定とは独立し、Initialize 前に指定する。
    static constexpr int DefaultVirtualWidth = 1280;
    static constexpr int DefaultVirtualHeight = 720;
    void SetInitialVirtualResolution(int width, int height);

    // Initialize 前に指定。ゲームの画面設定から独立し、OS の論理サイズで開く。
    void SetDesktopWindowSize(int width, int height);
    bool UsesDesktopWindow() const { return mDesktopWindow; }

    // アプリ全体の初期化（SDL, Renderer, 各Subsystem 初期化）
    bool Initialize();
    
    // メインループ（ProcessInput → UpdateFrame → Draw）
    void RunLoop();
    
    // 全解放
    void Shutdown();
    
    //-----------------------------------------
    // システム取得
    //-----------------------------------------
    ActorManager*          GetActorManager() const { return mActorManager.get(); }
    class IRenderer*       GetRenderer()        const { return mRenderer.get(); }
    class PhysWorld*       GetPhysWorld()       const { return mPhysWorld.get(); }
    class AssetManager*    GetAssetManager()    const { return mAssetManager.get(); }
    class AudioSystem*      GetAudioSystem()      const { return mAudioSystem.get(); }
    class InputSystem*     GetInputSystem()     const { return mInputSys.get(); }
    class EnvironmentSystem* GetEnvironmentSystem() const { return mEnvironment.get(); }
    class TimeOfDaySystem* GetTimeOfDaySystem() const { return mTimeOfDaySys.get(); }
    class CameraManager*   GetCameraManager()   const { return mCameraManager.get(); }
    void SetNameBoardDistance(const struct NameBoardDistance* distance) { mNameBoardDistance = distance; }
    const NameBoardDistance* GetNameBoardDistance() const { return mNameBoardDistance; }
    // Initialize 前に一度だけ登録する。UI を使わないアプリでは nullptr。
    void InstallUI(std::unique_ptr<IApplicationUI> ui);
    IApplicationUI* GetApplicationUI() const { return mApplicationUI.get(); }
    class UIStack*         GetUIStack()         const { return mUIStack.get(); }
    
    float GetTimeSeconds() const { return SDL_GetTicks() * 0.001f; }
    
    //-----------------------------------------
    // ウィンドウ操作
    //-----------------------------------------
    bool IsFullScreen() const { return mIsFullScreen; }
    void SetFullscreen(bool enable);
    void ToggleFullscreen();
    
    //-----------------------------------------
    // デバッグ情報
    //-----------------------------------------
    const DebugStats& GetCompletedFrameStats() const { return mCompletedFrameStats; }
    DebugStats&       GetDebugStats()        { return mDebugStats; }
    const DebugStats& GetDebugStats()  const { return mDebugStats; }
    bool UsesEditorWindow() const { return mDeveloperMode && mEditorWindow; }
    bool IsDeveloperMode()             const { return mDeveloperMode; }
    void SetDeveloperMode(bool enabled)      { mDeveloperMode = enabled; }
    bool AreDebugLinesVisible() const { return mDebugLinesVisible; }
    void SetDebugLinesVisible(bool visible) { mDebugLinesVisible = visible; }
    bool AreCollidersVisible() const { return mCollidersVisible; }
    void SetCollidersVisible(bool visible) { mCollidersVisible = visible; }
    
    SDL_Window* GetSDLWindow() const { return mWindow; }

protected:
    //-----------------------------------------
    // ゲーム側でオーバーライドするフック関数
    //-----------------------------------------
    virtual SimulationMode GetSimulationMode() const { return SimulationMode::Running; }
    virtual void UpdateGame(float deltaTime) { }
    // nullptr の場合は "ToyLib Game" を使用する。
    virtual const char* GetGameWindowTitle() const { return nullptr; }
    virtual void InitGame() {}
    virtual void ShutdownGame() {}
    virtual bool CanClose() { return true; }
    virtual void ProcessInput(const struct InputState& input) {}
    // モーダル UI の表示中に必要なメニュー操作だけを扱う。
    virtual void ProcessCapturedInput(const struct InputState&) {}

    void InitAssetManager(const std::string& path);
    
private:
    //-----------------------------------------
    // 内部処理（ゲームループ関連）
    //-----------------------------------------
    void LoadData();
    void UnloadData();
    void ProcessInput();
    void UpdateFrame();
    void Draw();

    //-----------------------------------------
    // ウィンドウ／アプリ設定
    //-----------------------------------------
    bool  mIsFullScreen           { false };  // フルスクリーン状態

    int mVirtualWidth { DefaultVirtualWidth };
    int mVirtualHeight { DefaultVirtualHeight };

    // 現在のウィンドウの「物理解像度」（描画用）
    int   mScreenWidth  { 1280 };
    int   mScreenHeight { 720 };

    SDL_Window* mWindow { nullptr };   // SDLウィンドウ
#if TOY_ENABLE_OPENGL
    SDL_GLContext mGLContext { nullptr }; // GLコンテキスト
#endif

    // ウィンドウモード時の「論理ウィンドウサイズ」（復帰用）
    int   mWindowedWidth  { 1600 };
    int   mWindowedHeight { 900 };

    // 設定ファイルで指定された「希望フルスクリーン解像度」
    // （mScreenWidth/Height はリサイズの度に上書きされるため別保持）
    int   mFullscreenWidth  { 0 };
    int   mFullscreenHeight { 0 };
    // true: mFullscreenWidth/Height に最も近いモードへ切り替える（排他フルスクリーン）
    // false: 常にOS/デスクトップ解像度のボーダレスフルスクリーンにする
    // ※ Windowsはこの値に関わらず常にfalse相当として扱われる
    //   （SetFullscreen()内の kAllowExclusiveResolution 参照）
    bool  mFullscreenUseSettingResolution { true };

    bool  mIsActive { false };
    bool  mIsPause  { false };
    Uint64 mTicksCount {};            // 前フレームの時刻（ns 単位）

    // ウィンドウ操作関連ヘルパー
    void HandleWindowResized();
    
    // アスペクト比固定関連
    float mTargetAspect { 16.0f / 9.0f };  // 幅 / 高さ
    bool  mDesktopWindow { false };
    bool  mIsAdjustingSize      { false };      // 自前でサイズ変更中か（イベントループ防止）
    int   mFramesUntilResizable { 0 };     // 0 より大きい間はリサイズ不可（起動直後のみ）
    
    //-----------------------------------------
    // サブシステム
    //-----------------------------------------
    std::unique_ptr<class IRenderer>       mRenderer;
    std::unique_ptr<class InputSystem>     mInputSys;
    std::unique_ptr<class PhysWorld>       mPhysWorld;
    std::unique_ptr<class AssetManager>    mAssetManager;
    std::unique_ptr<class AudioSystem>      mAudioSystem;
    std::unique_ptr<class EnvironmentSystem> mEnvironment;
    std::unique_ptr<class TimeOfDaySystem> mTimeOfDaySys;
    std::unique_ptr<class CameraManager>   mCameraManager;
    const NameBoardDistance* mNameBoardDistance { nullptr };
    // UIScreen を持つ UI と ActorManager の破棄が終わるまでスタックを保持する。
    std::unique_ptr<class UIStack>         mUIStack;
    std::unique_ptr<IApplicationUI> mApplicationUI;

    
    //-----------------------------------------
    // Actor 管理
    //-----------------------------------------
    std::unique_ptr<ActorManager> mActorManager;

    //-----------------------------------------
    // デバッグ情報
    //-----------------------------------------
    DebugStats mDebugStats {};
    DebugStats mCompletedFrameStats {};
    bool mEditorWindow { false };
    bool mDeveloperMode      { false };
    bool mDebugLinesVisible { false };
    bool mCollidersVisible { false };
    
    //-----------------------------------------
    // 設定読み込み
    //-----------------------------------------
    bool LoadSettings(const std::string& defaultPath, const std::string& userPath);
    
    
    //-----------------------------------------
    // 設定読み込み
    //-----------------------------------------
    int mTargetFPS          { 60 };
};

} // namespace toy
