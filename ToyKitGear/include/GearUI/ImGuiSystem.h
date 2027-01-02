#pragma once

#include "Engine/Core/IApplicationUI.h"
#include "Input/InputSystem.h"
#include <SDL3/SDL_events.h>
#include <functional>
#include <memory>
#include <vector>
#include <string>

namespace toy { class Application; }
namespace toy::shortcut { struct Binding; }

namespace toy::kit::gear {

//=============================================================================
// ImGuiSystem
//  ゲーム画面では登録順に全パネルを描画し、外部ウィンドウでは選択中のツールだけを描画する。
//  登録はメインスレッドで行う。最後の PanelHandle を手放すと登録が解除される。
//=============================================================================
class ImGuiSystem final : public IApplicationUI
{
public:
    using DrawPanel = std::function<void()>;
    using PanelHandle = std::shared_ptr<const DrawPanel>;

    // 起動側が Initialize 前に必要な機能を登録する。複数回呼んでも UI は共有する。
    static ImGuiSystem& Attach(Application& app);
    static ImGuiSystem* Get(const Application& app);

    // GearUI がウィンドウを管理し、登録されたモニターが入力と表示内容を担当する。
    struct Monitor
    {
        virtual ~Monitor() = default;
        virtual void ProcessInput(const InputState&) = 0;
        virtual void Update() = 0;
        virtual bool IsDetailsEnabled() const = 0;
        virtual void SetDetailsEnabled(bool enabled) = 0;
        virtual void DrawPanel(bool external) = 0;
    };
    using MonitorFactory = std::unique_ptr<Monitor> (*)(Application&);
    void RegisterMonitor(MonitorFactory factory) { mMonitorFactory = factory; }
    Monitor* GetMonitor() const { return mMonitor.get(); }

    struct SceneEditor
    {
        virtual ~SceneEditor() = default;
        virtual bool Available() const = 0;
        virtual bool HandleInput(const InputState&) = 0;
    };
    void RegisterSceneEditor(std::unique_ptr<SceneEditor> editor) { mSceneEditor = std::move(editor); }
    bool CanEditScenes() const;

    ~ImGuiSystem() override;

    // 最初のパネルを描画する前に、標準フォントにない文字用のフォントを指定する。
    void SetPanelFallbackFont(const std::string& path) { mPanelFallbackFont = path; }
    [[nodiscard]] PanelHandle RegisterPanel(DrawPanel draw);

    // 全ツールで共有する外部ウィンドウのタイトル。空文字列で既定値に戻す。
    void SetEditorWindowTitle(const std::string& title);

    // draw と close は両方必須。外部ウィンドウの終了要求時に登録中の各ツールの close を呼ぶ。
    // ゲーム画面に表示する場合は draw のみを使う。ハンドルの破棄では close は呼ばれない。
    [[nodiscard]] PanelHandle RegisterEditorPanel(std::string title, DrawPanel draw, DrawPanel close);
    // 共用 Editor と同時表示する独立枠（1つ）。失敗時は次の入力準備で fallback を呼ぶ。
    [[nodiscard]] PanelHandle OpenToolWindow(std::string title, DrawPanel draw, DrawPanel close, DrawPanel fallback);
    void RaiseToolWindow();
    bool HasToolWindow() const { return bool(mToolWindow); }
    // 画面内の編集パネルだけを隠す。HUD の直接操作など、独立したパネルは継続する。
    bool HasMonitorWindow() const { return bool(mMonitorWindow); }
    bool HasAuxiliaryWindow() const override { return HasEditorWindow() || HasMonitorWindow() || HasToolWindow(); }
    void ToggleEditorOverlay() { mEditorHidden = !mEditorHidden; }
    bool IsEditorHidden() const { return mEditorHidden; }
    bool HasEditorWindow() const override { return bool(mEditor); }

    // 直前のフレームで ImGui が必要とした入力。ゲームの停止・入力制御は呼び出し側が決める。
    bool WantsMouse() const override;
    bool WantsKeyboard() const override;

    // 現在の ImGui コンテキストにゲーム内ツール共通のフォントと配色を設定する。
    static void ConfigureContext(const std::string& font = {});

private:
    explicit ImGuiSystem(Application& app);
    void BeforeSDLInit() override;
    void Initialize() override;
    void OnGameStarted() override;
    void Submit() override;
    void PrepareInput() override;
    bool ProcessEvent(const SDL_Event& event) override;
    bool ProcessInput(const InputState& input) override;
    void Update() override;
    void Render() override;
    void Shutdown() override;
    MonitorFactory mMonitorFactory{};
    std::unique_ptr<Monitor> mMonitor;
    std::unique_ptr<SceneEditor> mSceneEditor;

    struct EditorPanel
    {
        std::string title;
        std::weak_ptr<const DrawPanel> draw;
        DrawPanel close;
    };
    struct EditorWindow;
    std::string mEditorWindowTitle{"Editor"};
    std::unique_ptr<EditorWindow> mEditor;
    std::vector<EditorPanel> mTools;
    EditorPanel mTool;
    DrawPanel mToolFallback;
    std::unique_ptr<EditorWindow> mToolWindow;
    std::weak_ptr<const DrawPanel> mActiveTool;
    bool mEditorHidden{};
    bool mFallback{};
    // F4 はエディタの選択ツールや Tab による非表示の対象に含めない。
    std::unique_ptr<EditorWindow> mMonitorWindow;
    PanelHandle mMonitorOverlay;
    void RenderWindow(EditorWindow& target);
    void DrawEditorTools();
    const shortcut::Binding* mPendingShortcut{};
    int mHelpSelection{};
    bool mHelpOpen{};
    bool mHelpStudio{};
    void RenderHelp();
    bool mVolumeOpen{};
    void RenderVolume();

    struct Backend;
    Application& mApp;
    std::vector<std::weak_ptr<const DrawPanel>> mPanels;
    std::string mPanelFallbackFont;
    std::unique_ptr<Backend> mBackend;
};

} // namespace toy::kit::gear
