#include "GearUI/Theme.h"
#include "GearUI/Text.h"
#include "Utils/JsonHelper.h"
#include "Input/ToolShortcuts.h"
#include "Utils/Log.h"
#include "GearUI/ImGuiSystem.h"
#include "GearUI/ImeOverlay.h"
#include "ImGuiRenderer.h"
#include "Asset/AssetManager.h"
#include "Engine/Core/Application.h"
#include "Audio/AudioSystem.h"
#include "Render/IRenderer.h"
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>
#include <algorithm>
#include <cmath>
#include <utility>

namespace toy::kit::gear {
namespace {

// ランチャーや独自のコンテキストを持つツールと共存する。
struct ContextScope
{
    ImGuiContext* previous { ImGui::GetCurrentContext() };
    ~ContextScope() { ImGui::SetCurrentContext(previous); }
};

// ゲーム内のオーバーレイは従来の基準サイズを維持する。
UIScaleInfo OverlayScale(const IRenderer& renderer)
{
    return renderer.GetUIScaleInfo(1280.f, 720.f);
}

float DesktopScale(SDL_Window* window)
{
    const float scale = SDL_GetDisplayContentScale(SDL_GetDisplayForWindow(window));
    return scale > 0.f ? scale : 1.f;
}

// SDL バックエンドが設定したピクセル密度に、OS の表示倍率だけを加える。
void ApplyDesktopScale(ImGuiIO& io, float scale)
{
    io.DisplaySize = {io.DisplaySize.x / scale, io.DisplaySize.y / scale};
    io.DisplayFramebufferScale = {io.DisplayFramebufferScale.x * scale, io.DisplayFramebufferScale.y * scale};
}

// SDL のカーソルとマウスキャプチャはウィンドウ間で共有される。
void BeginPlatformFrame(SDL_Window* window)
{
    auto& io = ImGui::GetIO();
    if (SDL_GetKeyboardFocus() == window)
    {
        io.ConfigFlags &= ~ImGuiConfigFlags_NoMouseCursorChange;
        ImGui_ImplSDL3_SetMouseCaptureMode(ImGui_ImplSDL3_MouseCaptureMode_EnabledAfterDrag);
    }
    else
    {
        io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
        ImGui_ImplSDL3_SetMouseCaptureMode(ImGui_ImplSDL3_MouseCaptureMode_Disabled);
    }
    ImGui_ImplSDL3_NewFrame();
}

// 全ツール共通の配色と余白。強調色は1色にし、通常の操作は灰青にそろえる。
void ApplyStyle(ImGuiStyle& style)
{
    style.FontSizeBase = 18;
    style.WindowPadding = {14, 12};
    style.FramePadding = {9, 5};
    style.ItemSpacing = {8, 7};
    style.ItemInnerSpacing = {7, 5};
    style.WindowRounding = 6;
    style.ChildRounding = 6;
    style.PopupRounding = 6;
    style.FrameRounding = 5;
    style.GrabRounding = 5;
    style.TabRounding = 5;
    style.ScrollbarSize = 12;

    const ImVec4 accent{.35f, .80f, .74f, 1};
    auto set = [&](ImGuiCol id, ImVec4 color) { style.Colors[id] = color; };
    set(ImGuiCol_Text, {.90f, .93f, .95f, 1});
    set(ImGuiCol_TextDisabled, {.52f, .58f, .65f, 1});
    set(ImGuiCol_WindowBg, {.06f, .08f, .11f, 1});
    set(ImGuiCol_PopupBg, {.08f, .11f, .15f, 1});
    set(ImGuiCol_Border, {.20f, .26f, .33f, 1});
    set(ImGuiCol_Separator, {.20f, .26f, .33f, 1});
    set(ImGuiCol_FrameBg, {.11f, .15f, .20f, 1});
    set(ImGuiCol_FrameBgHovered, {.15f, .21f, .27f, 1});
    set(ImGuiCol_FrameBgActive, {.17f, .25f, .32f, 1});
    set(ImGuiCol_Button, {.17f, .22f, .29f, 1});
    set(ImGuiCol_ButtonHovered, {.23f, .31f, .40f, 1});
    set(ImGuiCol_ButtonActive, {.13f, .18f, .24f, 1});
    set(ImGuiCol_Header, {.12f, .25f, .29f, 1});
    set(ImGuiCol_HeaderHovered, {.15f, .32f, .36f, 1});
    set(ImGuiCol_HeaderActive, {.11f, .28f, .31f, 1});
    set(ImGuiCol_Tab, {.09f, .13f, .17f, 1});
    set(ImGuiCol_TabHovered, {.15f, .32f, .36f, 1});
    set(ImGuiCol_TabSelected, {.12f, .28f, .32f, 1});
    set(ImGuiCol_TabSelectedOverline, accent);
    set(ImGuiCol_CheckMark, accent);
    set(ImGuiCol_SliderGrab, {.30f, .66f, .62f, 1});
    set(ImGuiCol_SliderGrabActive, accent);
    set(ImGuiCol_TitleBgActive, {.09f, .13f, .17f, 1});
}

// 未指定の場合は日本語とダークテーマを使う。
void LoadToolSettings()
{
    nlohmann::json settings;
    std::string language;
    if (JsonHelper::LoadWithUserOverride("ToyLib/Settings/Application_Settings.json",
                                              "Game/Settings/System/Application_Settings.json",
                                              settings, /*createUserFile=*/false) &&
        settings.contains("developerMode"))
    {
        JsonHelper::GetString(settings["developerMode"], "language", language);
        std::string name;
        JsonHelper::GetString(settings["developerMode"], "theme", name);
        if (name == "light")
            theme::ApplyLight(ImGui::GetStyle());
    }
    SetLanguage(language == "en" ? Language::English : Language::Japanese);
}

} // namespace

void ImGuiSystem::ConfigureContext(const std::string& font)
{
    auto& io = ImGui::GetIO();
    // パネルの配置やログを作業ディレクトリの既定ファイルに書き出さない。
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    // 英字と日本語の大きさと太さをそろえるため、同じ書体を本文に使う。
    // 2つ目はコード編集用の等幅フォントで、日本語だけ本文の書体で補う。
    auto merge = [&] {
        if (!font.empty())
        {
            ImFontConfig config;
            config.MergeMode = true;
            io.Fonts->AddFontFromFileTTF(font.c_str(), 0, &config);
        }
    };
    if (font.empty() || !io.Fonts->AddFontFromFileTTF(font.c_str()))
    {
        io.Fonts->AddFontDefaultVector();
        merge();
    }
    io.Fonts->AddFontDefaultVector();
    merge();
    ApplyStyle(ImGui::GetStyle());
    LoadToolSettings();
}

struct ImGuiSystem::Backend
{
    IRenderer& renderer;
    ImGuiRenderer overlay;
    ImeOverlay ime;
    ImGuiContext* context { nullptr };
    bool platformReady    { false };
    bool ready            { false };
    bool mouse            { false };
    bool keyboard         { false };

    Backend(Application& app, const std::string& font) : renderer(*app.GetRenderer())
    {
        ContextScope scope;
        context = ImGui::CreateContext();
        ImGui::SetCurrentContext(context);
        ImGuiSystem::ConfigureContext(font);
        platformReady = ImGui_ImplSDL3_InitForOther(app.GetSDLWindow());
        if (platformReady)
        {
            ime.Install(app.GetSDLWindow());
        }
        ready = platformReady && overlay.Initialize(renderer);
        if (!ready)
        {
            toy::LogError("ImGuiSystem: backend initialization failed: %s", SDL_GetError());
        }
    }

    ~Backend()
    {
        ContextScope scope;
        ImGui::SetCurrentContext(context);
        if (ready)
        {
            overlay.Shutdown();
        }
        if (platformReady)
        {
            ImGui_ImplSDL3_Shutdown();
        }
        ImGui::DestroyContext(context);
    }
};

// ゲームの描画デバイスとリソースを共有しない。部分的に初期化された場合も
// コンテキストを切り替えてから、初期化の逆順で破棄する。
struct ImGuiSystem::EditorWindow
{
    SDL_Window* window     { nullptr };
    SDL_Renderer* renderer { nullptr };
    ImeOverlay ime;
    ImGuiContext* context { nullptr };
    bool platformReady    { false };
    bool ready            { false };

    // Windows の表示倍率はウィンドウ座標に掛ける。Retina 等のピクセル密度は
    // ImGui の SDL バックエンドが DisplayFramebufferScale に設定する。
    float scale { 1.f };
    bool monitor{};
    Uint64 nextFrameNs{};
    Uint64 frameIntervalNs{};

    int Scaled(float value) const { return static_cast<int>(std::lround(value * scale)); }

    void UpdateScale()
    {
        const float next = SDL_GetDisplayContentScale(SDL_GetDisplayForWindow(window));
        if (next <= 0 || next == scale)
        {
            return;
        }

        int w, h;
        if (!SDL_GetWindowSize(window, &w, &h))
        {
            return;
        }
        const float previous = scale;
        scale = next;
        SDL_SetWindowMinimumSize(window, Scaled(monitor ? 320 : 520), Scaled(monitor ? 240 : 440));
        if (!(SDL_GetWindowFlags(window) & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED)))
        {
            SDL_SetWindowSize(window, Scaled(w / previous), Scaled(h / previous));
        }
    }

    EditorWindow(SDL_Window* game, const std::string& title, const std::string& font, bool isMonitor = false, int editorWidth = 560, int editorHeight = 720)
        : monitor(isMonitor)
    {
        ContextScope scope;
        const auto display = SDL_GetDisplayForWindow(game);
        scale = DesktopScale(game);
        SDL_Rect bounds{};
        const bool bounded = SDL_GetDisplayUsableBounds(display, &bounds);
        const int top = Scaled(32);
        const int gap = Scaled(8);
        const int w = monitor ? Scaled(360) : bounded
            ? std::clamp(bounds.w * 9 / 10, Scaled(520), Scaled(editorWidth)) : Scaled(editorWidth);
        const int h = monitor ? Scaled(520) : bounded
            ? std::clamp(bounds.h - top, Scaled(440), Scaled(editorHeight)) : Scaled(editorHeight);
        window = SDL_CreateWindow(title.c_str(), w, h,
            SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
        if (!window)
        {
            return;
        }
        SDL_SetWindowMinimumSize(window, Scaled(monitor ? 320 : 520), Scaled(monitor ? 240 : 440));
        // ゲームの隣に余白がなければ画面の端に寄せる。
        int x, y, width;
        if (bounded && SDL_GetWindowPosition(game, &x, &y) && SDL_GetWindowSize(game, &width, nullptr))
        {
            const int right = bounds.x + bounds.w - w;
            const int left = x - w - gap;
            const int preferred = x + width + gap;
            // 両方を開いたときに重ならないよう、モニターは左、エディタは右を優先する。
            const int start = monitor ? std::max(bounds.x, left)
                                      : (preferred <= right ? preferred : left >= bounds.x ? left : right);
            SDL_SetWindowPosition(window, std::max(bounds.x, start),
                                  std::max(bounds.y + top, std::min(y, bounds.y + bounds.h - h)));
        }
#if defined(__APPLE__)
        renderer = SDL_CreateRenderer(window, "metal,software");
#else
        renderer = SDL_CreateRenderer(window, "software");
#endif
        if (!renderer)
        {
            return;
        }
        if (!SDL_SetRenderVSync(renderer, 0))
        {
            toy::LogWarn("EditorWindow: failed to disable VSync: %s", SDL_GetError());
        }
        context = ImGui::CreateContext();
        ImGui::SetCurrentContext(context);
        ImGuiSystem::ConfigureContext(font);
        platformReady = ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
        if (platformReady)
        {
            ime.Install(window);
        }
        ready = platformReady && ImGui_ImplSDLRenderer3_Init(renderer);
        if (ready)
        {
            SDL_ShowWindow(window);
        }
    }

    ~EditorWindow()
    {
        ContextScope scope;
        if (context)
        {
            ImGui::SetCurrentContext(context);
            if (ready)
            {
                ImGui_ImplSDLRenderer3_Shutdown();
            }
            if (platformReady)
            {
                ImGui_ImplSDL3_Shutdown();
            }
            ImGui::DestroyContext(context);
        }
        if (renderer)
        {
            SDL_DestroyRenderer(renderer);
        }
        if (window)
        {
            SDL_DestroyWindow(window);
        }
    }
};

ImGuiSystem& ImGuiSystem::Attach(Application& app)
{
    if (auto* ui = Get(app))
    {
        return *ui;
    }
    app.InstallUI(std::unique_ptr<ImGuiSystem>(new ImGuiSystem(app)));
    return *Get(app);
}

bool ImGuiSystem::CanEditScenes() const
{
    return mSceneEditor && mSceneEditor->Available();
}

ImGuiSystem* ImGuiSystem::Get(const Application& app)
{
    return dynamic_cast<ImGuiSystem*>(app.GetApplicationUI());
}

void ImGuiSystem::BeforeSDLInit()
{
    ImeOverlay::SetHint();
}

void ImGuiSystem::Initialize()
{
    auto& assets = *mApp.GetAssetManager();
    if (!assets.FindMount(toy::Mount::ToyKit)) return;
    const auto font = assets.ResolvePath(toy::Mount::ToyKit, "Font/rounded-mplus-1c-bold.ttf").string();
    SDL_PathInfo info{};
    if (SDL_GetPathInfo(font.c_str(), &info) && info.type == SDL_PATHTYPE_FILE)
    {
        SetPanelFallbackFont(font);
    }
}

void ImGuiSystem::OnGameStarted()
{
    if (mMonitorFactory && mApp.IsDeveloperMode())
    {
        mMonitor = mMonitorFactory(mApp);
    }
}

bool ImGuiSystem::ProcessInput(const InputState& input)
{
    // 描画中のパネル変更を避け、次の入力処理でツールだけに渡す。
    if (mPendingShortcut != Key::Count)
    {
        const auto activated = input.WithKeyPressed(mPendingShortcut);
        mPendingShortcut = Key::Count;
        return ProcessInput(activated);
    }
    if (mMonitor)
    {
        mMonitor->ProcessInput(input);
    }
    return mSceneEditor && mSceneEditor->HandleInput(input);
}

void ImGuiSystem::Update()
{
    if (mMonitor)
    {
        mMonitor->Update();
    }
}

ImGuiSystem::ImGuiSystem(Application& app) : mApp(app) {}
ImGuiSystem::~ImGuiSystem() = default;

ImGuiSystem::PanelHandle ImGuiSystem::RegisterPanel(DrawPanel draw)
{
    if (!draw)
    {
        return {};
    }
    auto handle = std::make_shared<const DrawPanel>(std::move(draw));
    mPanels.emplace_back(handle);
    return handle;
}

void ImGuiSystem::SetEditorWindowTitle(const std::string& title)
{
    mEditorWindowTitle = title.empty() ? "Editor" : title;
    if (mEditor)
    {
        SDL_SetWindowTitle(mEditor->window, mEditorWindowTitle.c_str());
    }
}

ImGuiSystem::PanelHandle ImGuiSystem::RegisterEditorPanel(std::string title, DrawPanel draw, DrawPanel close)
{
    if (!draw || !close)
    {
        return {};
    }
    auto handle = std::make_shared<const DrawPanel>(std::move(draw));
    mTools.push_back({std::move(title), handle, std::move(close)});
    if (!mApp.UsesEditorWindow() || mFallback)
    {
        mPanels.emplace_back(handle);
        return handle;
    }
    mActiveTool = handle;
    if (mEditor)
    {
        SDL_RaiseWindow(mEditor->window);
    }
    return handle;
}

ImGuiSystem::PanelHandle ImGuiSystem::OpenToolWindow(std::string title, DrawPanel draw,
                                                      DrawPanel close, DrawPanel fallback)
{
    if (!draw || !close || !fallback || !mTool.draw.expired())
    {
        return {};
    }
    auto handle = std::make_shared<const DrawPanel>(std::move(draw));
    mTool = {std::move(title), handle, std::move(close)};
    mToolFallback = std::move(fallback);
    return handle;
}

void ImGuiSystem::RaiseToolWindow()
{
    if (mToolWindow)
    {
        SDL_RaiseWindow(mToolWindow->window);
    }
}

void ImGuiSystem::PrepareInput()
{
    if (mTool.draw.expired())
    {
        mToolWindow.reset();
        mTool = {};
        mToolFallback = {};
    }
    else if (mToolFallback)
    {
        auto fallback = std::exchange(mToolFallback, {});
        mToolWindow = std::make_unique<EditorWindow>(mApp.GetSDLWindow(), mTool.title, mPanelFallbackFont, false, 1280, 800);
        if (!mToolWindow->ready)
        {
            toy::LogWarn("%s: %s. Using parent panel.", mTool.title.c_str(), SDL_GetError());
            mToolWindow.reset();
            mTool = {};
            fallback();
        }
    }
    std::erase_if(mTools, [](const auto& tool) { return tool.draw.expired(); });
    if (mTools.empty())
    {
        if (mEditor && SDL_GetKeyboardFocus() == mEditor->window)
        {
            SDL_RaiseWindow(mApp.GetSDLWindow());
        }
        mEditor.reset();
        mEditorHidden = false;
    }
    else if (!mEditor && mApp.UsesEditorWindow() && !mFallback)
    {
        mEditor = std::make_unique<EditorWindow>(mApp.GetSDLWindow(), mEditorWindowTitle, mPanelFallbackFont);
        if (!mEditor->ready)
        {
            toy::LogWarn("%s: %s. Using game overlay.", mEditorWindowTitle.c_str(), SDL_GetError());
            mEditor.reset();
            mFallback = true;
            for (const auto& tool : mTools)
            {
                mPanels.push_back(tool.draw);
            }
        }
    }
    if (!mMonitor || !mMonitor->IsDetailsEnabled())
    {
        if (mMonitorWindow && SDL_GetKeyboardFocus() == mMonitorWindow->window)
        {
            SDL_RaiseWindow(mApp.GetSDLWindow());
        }
        mMonitorWindow.reset();
        mMonitorOverlay.reset();
    }
    else if (!mMonitorWindow && !mMonitorOverlay)
    {
        if (mApp.UsesEditorWindow())
        {
            auto* focus = SDL_GetKeyboardFocus();
            mMonitorWindow = std::make_unique<EditorWindow>(mApp.GetSDLWindow(), shortcut::Monitor.Title(),
                                                            mPanelFallbackFont, true);
            if (!mMonitorWindow->ready)
            {
                LogWarn("Debug Monitor: %s. Using game overlay.", SDL_GetError());
                mMonitorWindow.reset();
            }
            // ゲームを操作したまま監視を始められるよう、表示前の入力先を保つ。
            else if (focus && SDL_GetKeyboardFocus() != focus)
            {
                SDL_RaiseWindow(focus);
            }
        }
        if (!mMonitorWindow)
        {
            mMonitorOverlay = RegisterPanel([this] {
                if (mMonitor->IsDetailsEnabled())
                {
                    mMonitor->DrawPanel(false);
                }
            });
        }
    }
    std::erase_if(mPanels, [](const auto& panel) { return panel.expired(); });
    if (mPanels.empty() && !mVolumeOpen && !mHelpOpen)
    {
        mBackend.reset();
    }
    else if (!mBackend)
    {
        mBackend = std::make_unique<Backend>(mApp, mPanelFallbackFont);
    }
}

// SDL イベントを ImGui の入力に変換し、ゲーム側への伝達を止めるかどうかを返す。
bool ImGuiSystem::ProcessEvent(const SDL_Event& event)
{
    const auto* eventWindow = SDL_GetWindowFromEvent(&event);
    auto* target = mToolWindow && eventWindow == mToolWindow->window ? mToolWindow.get()
                 : mMonitorWindow && eventWindow == mMonitorWindow->window ? mMonitorWindow.get()
                 : mEditor && eventWindow == mEditor->window ? mEditor.get() : nullptr;
    if (target)
    {
        if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
        {
            if (target == mToolWindow.get())
            {
                auto close = mTool.close;
                if (!mTool.draw.expired())
                {
                    close();
                }
                return true;
            }
            if (target->monitor)
            {
                mMonitor->SetDetailsEnabled(false);
                return true;
            }
            // close 内で登録が変わっても走査を続けられるよう、通知先をコピーする。
            const auto tools = mTools;
            for (const auto& tool : tools)
            {
                if (!tool.draw.expired() && tool.close)
                {
                    tool.close();
                }
            }
            SDL_RaiseWindow(mApp.GetSDLWindow());
        }
        else
        {
            ContextScope scope;
            ImGui::SetCurrentContext(target->context);
            if (event.type == SDL_EVENT_WINDOW_DISPLAY_CHANGED ||
                event.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED)
            {
                target->UpdateScale();
            }

            // 描画と同じ論理座標に変換。ホイールのスクロール量は変更しない。
            auto& io = ImGui::GetIO();
            const float scale = target->scale;
            if (event.type == SDL_EVENT_MOUSE_MOTION)
            {
                io.AddMouseSourceEvent(event.motion.which == SDL_TOUCH_MOUSEID ? ImGuiMouseSource_TouchScreen : ImGuiMouseSource_Mouse);
                io.AddMousePosEvent(event.motion.x / scale, event.motion.y / scale);
                return true;
            }
            if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP)
            {
                io.AddMousePosEvent(event.button.x / scale, event.button.y / scale);
            }
            if (event.type == SDL_EVENT_MOUSE_WHEEL)
            {
                io.AddMousePosEvent(event.wheel.mouse_x / scale, event.wheel.mouse_y / scale);
            }
            target->ime.ProcessEvent(event);
            ImGui_ImplSDL3_ProcessEvent(&event);
        }
        return true;
    }
    // 一般向けのパネルは ImGui がキーボードを使用中でも同じキーで閉じられる。
    if (event.type == SDL_EVENT_KEY_DOWN && event.key.windowID == SDL_GetWindowID(mApp.GetSDLWindow()))
    {
        const auto matches = [&](const shortcut::Binding& binding) {
            return event.key.scancode == SDL_SCANCODE_F1 +
                static_cast<int>(binding.key) - static_cast<int>(Key::F1);
        };
        bool* panel = matches(shortcut::Help) ? &mHelpOpen :
                      matches(shortcut::Volume) ? &mVolumeOpen : nullptr;
        if (panel)
        {
            if (!event.key.repeat)
            {
                *panel = !*panel;
            }
            return true;
        }
    }
    if (!mBackend || !mBackend->platformReady)
    {
        return false;
    }
    ContextScope scope;
    ImGui::SetCurrentContext(mBackend->context);
    // SDL のマウス位置はウィンドウ座標。ゲーム側に渡すイベントは変更しない。
    // ボタン・ホイール操作だけが届いた場合も、その地点を先に ImGui に伝える。
    const auto sendPosition = [&](SDL_WindowID id, float x, float y, SDL_MouseID mouse)
    {
        auto* window = mApp.GetSDLWindow();
        if (id != SDL_GetWindowID(window))
        {
            return;
        }
        if (mApp.UsesDesktopWindow())
        {
            auto& io = ImGui::GetIO();
            const float scale = DesktopScale(window);
            io.AddMouseSourceEvent(mouse == SDL_TOUCH_MOUSEID ? ImGuiMouseSource_TouchScreen : ImGuiMouseSource_Mouse);
            io.AddMousePosEvent(x / scale, y / scale);
            return;
        }
        int w = 0, h = 0;
        if (!SDL_GetWindowSize(window, &w, &h))
        {
            return;
        }
        const auto ui = OverlayScale(mBackend->renderer);
        auto pixels = ui.WindowToPixels(Vector2(x, y), Vector2(float(w), float(h)));
        if (!pixels)
        {
            return;
        }
        if (auto pos = ui.PixelsToUI(*pixels))
        {
            auto& io = ImGui::GetIO();
            io.AddMouseSourceEvent(mouse == SDL_TOUCH_MOUSEID ? ImGuiMouseSource_TouchScreen : ImGuiMouseSource_Mouse);
            io.AddMousePosEvent(pos->x, pos->y);
        }
    };
    switch (event.type)
    {
    case SDL_EVENT_MOUSE_MOTION:
        sendPosition(event.motion.windowID, event.motion.x, event.motion.y, event.motion.which);
        return false; // SDL バックエンドに変換前の位置を再送させない
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        sendPosition(event.button.windowID, event.button.x, event.button.y, event.button.which);
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        sendPosition(event.wheel.windowID, event.wheel.mouse_x, event.wheel.mouse_y, event.wheel.which);
        break;
    }
    mBackend->ime.ProcessEvent(event);
    ImGui_ImplSDL3_ProcessEvent(&event);
    // ゲーム側で既に押されていたボタンの解放は通す。
    return (mVolumeOpen || mHelpOpen) && mBackend->mouse &&
           (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_WHEEL);
}

void ImGuiSystem::RenderWindow(EditorWindow& target)
{
    const auto flags = SDL_GetWindowFlags(target.window);
    if (flags & SDL_WINDOW_MINIMIZED)
    {
        target.frameIntervalNs = 0;
        return;
    }

    const auto begin = SDL_GetTicksNS();
    const Uint64 interval = SDL_NS_PER_SECOND / ((flags & SDL_WINDOW_INPUT_FOCUS) ? 30 : 10);
    if (target.frameIntervalNs != interval)
    {
        target.frameIntervalNs = interval;
        target.nextFrameNs = begin;
    }
    if (begin < target.nextFrameNs)
    {
        return;
    }
    // 本体のフレーム時間の揺れを吸収し、長い停止後の追い付き描画はしない。
    target.nextFrameNs = begin + interval - (begin - target.nextFrameNs) % interval;

    ContextScope scope;
    ImGui::SetCurrentContext(target.context);
    ImGui_ImplSDLRenderer3_NewFrame();
    BeginPlatformFrame(target.window);
    auto& io = ImGui::GetIO();
    ApplyDesktopScale(io, target.scale);
    ImGui::NewFrame();
    if (target.monitor)
    {
        mMonitor->DrawPanel(true);
    }
    else if (&target == mToolWindow.get())
    {
        if (auto draw = mTool.draw.lock())
        {
            ImGui::SetNextWindowPos({0, 0});
            ImGui::SetNextWindowSize(io.DisplaySize);
            if (ImGui::Begin("Tool", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings))
            {
                (*draw)();
            }
            ImGui::End();
        }
    }
    else
    {
        DrawEditorTools();
    }
    target.ime.Draw();
    ImGui::Render();
    auto* r = target.renderer;
    const auto dpi = ImGui::GetIO().DisplayFramebufferScale;
    SDL_SetRenderScale(r, dpi.x, dpi.y);
    const auto& bg = ImGui::GetStyleColorVec4(ImGuiCol_WindowBg);
    SDL_SetRenderDrawColorFloat(r, bg.x, bg.y, bg.z, 1);
    SDL_RenderClear(r);
    ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), r);
    SDL_RenderPresent(r);
    mApp.GetDebugStats().AuxiliaryUITimeMs += float(SDL_GetTicksNS() - begin) * 1.e-6f;
}

void ImGuiSystem::DrawEditorTools()
{
    const auto tools = mTools;
    auto active = mActiveTool.lock();
    const auto size = ImGui::GetIO().DisplaySize;
    const bool singleTool = tools.size() == 1;
    const float bar = singleTool ? 0.f : ImGui::GetFrameHeight() + 16;
    if (singleTool)
    {
        active = tools.front().draw.lock();
    }
    else
    {
        ImGui::SetNextWindowPos({0, 0});
        ImGui::SetNextWindowSize({size.x, bar});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {10, 8});
        ImGui::Begin("Editor tools", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings);
        for (const auto& tool : tools)
        {
            auto draw = tool.draw.lock();
            if (!draw)
            {
                continue;
            }
            if (!active)
            {
                active = draw;
            }
            if (active == draw)
            {
                ImGui::PushStyleColor(ImGuiCol_Button, theme::Primary());
            }
            const bool clicked = ImGui::Button(tool.title.c_str());
            if (active == draw)
            {
                ImGui::PopStyleColor();
            }
            if (clicked)
            {
                active = draw;
            }
            ImGui::SameLine();
        }
        ImGui::End();
        ImGui::PopStyleVar();
    }
    if (active)
    {
        mActiveTool = active;
        ImGui::SetNextWindowPos({0, bar});
        ImGui::SetNextWindowSize({size.x, std::max(1.f, size.y - bar)});
        (*active)();
    }
}

void ImGuiSystem::RenderHelp()
{
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {0.5f, 0.5f});
    if (ImGui::Begin(shortcut::Help.Title().c_str(), &mHelpOpen,
                     ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings))
    {
        if (ImGui::IsWindowAppearing())
        {
            mHelpStudio = CanEditScenes();
            mHelpSelection = 0;
        }
        std::array<const shortcut::Binding*, shortcut::All.size()> rows{};
        int count = 0;
        for (const auto& binding : shortcut::All)
        {
            if ((binding.scope == shortcut::Scope::Developer && !mMonitor) ||
                (binding.scope == shortcut::Scope::Studio && !mHelpStudio))
            {
                continue;
            }
            rows[count++] = &binding;
        }

        ImGui::TextDisabled("Click or Up/Down + Enter");
        ImGui::Separator();
        const bool focused = ImGui::IsWindowFocused();
        if (focused)
        {
            ImGui::SetNextFrameWantCaptureKeyboard(true);
            const int step = ImGui::IsKeyPressed(ImGuiKey_DownArrow) - ImGui::IsKeyPressed(ImGuiKey_UpArrow);
            mHelpSelection = (mHelpSelection + step + count) % count;
        }
        for (int i = 0; i < count; ++i)
        {
            const auto& binding = *rows[i];
            const bool selected = focused && i == mHelpSelection;
            const bool clicked = ImGui::Selectable(binding.name, selected);
            if (ImGui::IsItemHovered())
            {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            }
            ImGui::SameLine(ImGui::GetFontSize() * 4.f);
            ImGui::TextUnformatted(binding.label);
            if (clicked || (selected && (ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
                                         ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false))))
            {
                mHelpOpen = false;
                if (binding.key == shortcut::Volume.key)
                {
                    mVolumeOpen = !mVolumeOpen;
                }
                else if (binding.key != shortcut::Help.key)
                {
                    mPendingShortcut = binding.key;
                }
            }
        }
    }
    ImGui::End();
}

void ImGuiSystem::RenderVolume()
{
    auto* audioSystem = mApp.GetAudioSystem();
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {0.5f, 0.5f});
    if (ImGui::Begin(shortcut::Volume.Title().c_str(), &mVolumeOpen,
                     ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings))
    {
        auto slider = [audioSystem](const char* label, float value, auto setter)
        {
            int percent = static_cast<int>(std::lround(value * 100.f));
            ImGui::SetNextItemWidth(220.f);
            if (ImGui::SliderInt(label, &percent, 0, 100, "%d%%", ImGuiSliderFlags_AlwaysClamp))
            {
                (audioSystem->*setter)(percent / 100.f);
            }
        };
        slider("Master", audioSystem->GetMasterVolume(), &AudioSystem::SetMasterVolume);
        slider("BGM", audioSystem->GetMusicVolume(), &AudioSystem::SetMusicVolume);
    }
    ImGui::End();
}

void ImGuiSystem::Render()
{
    if (mEditor)
    {
        RenderWindow(*mEditor);
    }
    if (mToolWindow && !mToolFallback && !mTool.draw.expired())
    {
        RenderWindow(*mToolWindow);
    }
    if (mMonitorWindow && mMonitor->IsDetailsEnabled())
    {
        RenderWindow(*mMonitorWindow);
    }
    if (!mBackend)
    {
        return;
    }
    auto& backend = *mBackend;
    backend.mouse = backend.keyboard = false;
    if (!backend.ready)
    {
        return;
    }

    ContextScope scope;
    ImGui::SetCurrentContext(backend.context);
    backend.overlay.BeginFrame();
    BeginPlatformFrame(mApp.GetSDLWindow());
    auto& io = ImGui::GetIO();
    if (mApp.UsesDesktopWindow())
    {
        ApplyDesktopScale(io, DesktopScale(mApp.GetSDLWindow()));
    }
    else
    {
        const auto ui = OverlayScale(backend.renderer);
        if (io.DisplaySize.x > 0 && io.DisplaySize.y > 0 &&
            ui.screenW > 0 && ui.screenH > 0 && ui.scale > 0)
        {
            io.DisplaySize = {ui.screenW / ui.scale, ui.screenH / ui.scale};
            io.DisplayFramebufferScale = {ui.scale, ui.scale};
        }
    }
    ImGui::NewFrame();

    // Tab の長押しでは繰り返さず、入力欄やダイアログ内のフォーカス移動を優先する。
    if (!mEditor && !mTools.empty() && !io.WantTextInput && !io.KeyMods &&
        ImGui::IsKeyPressed(ImGuiKey_Tab, false) && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup))
    {
        ToggleEditorOverlay();
    }

    // コールバック中に追加されたパネルは次フレームから。解除済みのものは呼ばない。
    const auto panels = mPanels;
    for (const auto& panel : panels)
    {
        if (auto draw = panel.lock())
        {
            if (mEditorHidden && std::any_of(mTools.begin(), mTools.end(),
                                             [&](const auto& tool) { return tool.draw.lock() == draw; }))
            {
                continue;
            }
            (*draw)();
        }
    }

    if (mVolumeOpen)
    {
        RenderVolume();
    }
    if (mHelpOpen)
    {
        RenderHelp();
    }
    backend.ime.Draw();
    ImGui::Render();
    backend.mouse = io.WantCaptureMouse;
    backend.keyboard = io.WantCaptureKeyboard;
}

// カメラ変更などをゲーム描画前に確定し、描画コマンドだけを最終パスで発行する。
void ImGuiSystem::Submit()
{
    if (!mBackend || !mBackend->ready)
    {
        return;
    }
    ContextScope scope;
    ImGui::SetCurrentContext(mBackend->context);
    auto* data = ImGui::GetDrawData();
    if (data && data->TotalVtxCount)
    {
        mBackend->overlay.Submit();
    }
}

bool ImGuiSystem::WantsMouse() const { return mBackend && mBackend->mouse; }
bool ImGuiSystem::WantsKeyboard() const { return mBackend && mBackend->keyboard; }

void ImGuiSystem::Shutdown()
{
    mSceneEditor.reset();
    mTool = {};
    mToolFallback = {};
    mToolWindow.reset();
    mMonitorOverlay.reset();
    mMonitorWindow.reset();
    mMonitor.reset();
    mTools.clear();
    mEditor.reset();
    mPanels.clear();
    mBackend.reset();
}

} // namespace toy::kit::gear
