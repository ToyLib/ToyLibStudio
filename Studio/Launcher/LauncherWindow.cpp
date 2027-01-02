#include "GearUI/Theme.h"
#include "GearUI/Text.h"
#include "Utils/Log.h"
#include "Input/Shortcuts.h"
#include "LauncherWindow.h"
#include "../ToyLua/Playground.h"
#include "GearUI/LuaEditorStyle.h"
#include "ActiveGames.h"
#include <algorithm>
#include "GearUI/ImeOverlay.h"
#include "SettingsPanel.h"

#if defined(__APPLE__)
#include "MacWindow.h"
#endif

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <string>

namespace toy::launcher
{
using toy::kit::gear::Label;
using toy::kit::gear::Tr;
namespace
{

constexpr const char* FONT_PATH = "ToyKit/Assets/Font/rounded-mplus-1c-bold.ttf";
constexpr float FONT_SIZE = 18.0f;
constexpr int WINDOW_WIDTH = 820;
constexpr int WINDOW_HEIGHT = 640;
constexpr float WINDOW_OPACITY = 0.85f;

// F6 のゲームプレビューでは SDL ウィンドウが作り直されるため、位置とサイズだけを引き継ぐ。
struct WindowPlacement
{
    SDL_Rect rect{};
    bool maximized{};

    static WindowPlacement Read(SDL_Window* window)
    {
        WindowPlacement value;
        auto& r = value.rect;
        SDL_GetWindowPosition(window, &r.x, &r.y);
        SDL_GetWindowSize(window, &r.w, &r.h);
        value.maximized = (SDL_GetWindowFlags(window) & SDL_WINDOW_MAXIMIZED) != 0;
        return value;
    }

    void Apply(SDL_Window* window) const
    {
        if (maximized)
        {
            SDL_MaximizeWindow(window);
            return;
        }
        if (rect.w <= 0 || rect.h <= 0) return;
        if (SDL_GetWindowFlags(window) & SDL_WINDOW_MAXIMIZED)
            SDL_RestoreWindow(window);
        SDL_SetWindowSize(window, rect.w, rect.h);
        SDL_SetWindowPosition(window, rect.x, rect.y);
    }

    WindowPlacement ForToyLua(SDL_DisplayID display) const
    {
        SDL_Rect bounds{};
        if (maximized || !SDL_GetDisplayUsableBounds(display, &bounds)) return *this;
        const float scale = SDL_GetDisplayContentScale(display);
        if (scale <= 0) return *this;
        auto target = *this;
        auto& r = target.rect;
        r.w = std::max(rect.w, std::min(int(1280 * scale), bounds.w * 9 / 10));
        r.h = std::max(rect.h, std::min(int(800 * scale), bounds.h * 9 / 10));
        r.x = std::clamp(rect.x - (r.w - rect.w) / 2, bounds.x, bounds.x + std::max(0, bounds.w - r.w));
        r.y = std::clamp(rect.y - (r.h - rect.h) / 2, bounds.y, bounds.y + std::max(0, bounds.h - r.h));
        return target;
    }
};

// SDL と ImGui の初期化と後始末
class GuiWindow
{
public:
    GuiWindow() = default;
    GuiWindow(const GuiWindow&) = delete;
    GuiWindow& operator=(const GuiWindow&) = delete;

    ~GuiWindow()
    {
        // 起動に失敗した場合も、初期化できたリソースだけを依存関係の逆順に解放する。
        if (mBackendInitialized)
        {
            ImGui_ImplSDLRenderer3_Shutdown();
            ImGui_ImplSDL3_Shutdown();
        }
        if (mImGuiCreated)
        {
            ImGui::DestroyContext();
        }
        if (mRenderer)
        {
            SDL_DestroyRenderer(mRenderer);
        }
        if (mWindow)
        {
            SDL_DestroyWindow(mWindow);
        }
        if (mSdlInitialized)
        {
            SDL_Quit();
        }
    }

    bool Initialize(const char* title)
    {
        kit::gear::ImeOverlay::SetHint();
        mSdlInitialized = SDL_Init(SDL_INIT_VIDEO);
        if (!mSdlInitialized)
        {
            return false;
        }

        const float contentScale = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
        const float scale = contentScale > 0.0f ? contentScale : 1.0f;

        SDL_WindowFlags windowFlags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN |
                                      SDL_WINDOW_TRANSPARENT | SDL_WINDOW_HIGH_PIXEL_DENSITY;
#ifdef __linux__
        // COSMIC に縮められないよう固定サイズで作成し、表示後にリサイズ可にする
        // (Plasma では後から切り替えると閉じるボタンが消えるので COSMIC のみ)
        const char* desktop = SDL_getenv("XDG_CURRENT_DESKTOP");
        if (desktop && SDL_strstr(desktop, "COSMIC"))
        {
            windowFlags &= ~SDL_WINDOW_RESIZABLE;
            mFramesUntilResizable = 2;
        }
#endif

        mWindow = SDL_CreateWindow(
            title,
            static_cast<int>(WINDOW_WIDTH * scale),
            static_cast<int>(WINDOW_HEIGHT * scale),
            windowFlags);
        if (!mWindow)
        {
            return false;
        }

        mRenderer = SDL_CreateRenderer(mWindow, nullptr);
        if (!mRenderer)
        {
            return false;
        }

#if defined(__APPLE__)
        ApplyMacTitleBarStyle(mWindow);
#endif

        SDL_SetRenderVSync(mRenderer, 1);
        SDL_ShowWindow(mWindow);

        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        mImGuiCreated = true;

        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;

        ImGuiStyle& style = ImGui::GetStyle();
        ApplyColors(false);
        style.ScaleAllSizes(scale);
        style.FontSizeBase = FONT_SIZE;
        style.FontScaleDpi = scale;

        if (!SDL_GetPathInfo(FONT_PATH, nullptr) ||
            !io.Fonts->AddFontFromFileTTF(FONT_PATH, FONT_SIZE))
        {
            toy::LogWarn("[Launch] Font not found: %s", FONT_PATH);
            io.Fonts->AddFontDefault();
        }

        // Keep the launcher default and use the second font for code only.
        io.Fonts->AddFontDefaultVector();
        if (SDL_GetPathInfo(FONT_PATH, nullptr))
        {
            ImFontConfig config;
            config.MergeMode = true;
            io.Fonts->AddFontFromFileTTF(FONT_PATH, 0, &config);
        }

        if (!ImGui_ImplSDL3_InitForSDLRenderer(mWindow, mRenderer))
        {
            return false;
        }
        if (!ImGui_ImplSDLRenderer3_Init(mRenderer))
        {
            ImGui_ImplSDL3_Shutdown();
            return false;
        }
        mBackendInitialized = true;
        mIme.Install(mWindow);
        return true;
    }

    void ProcessEvent(const SDL_Event& event)
    {
        ImGui_ImplSDL3_ProcessEvent(&event);
        mIme.ProcessEvent(event);
    }

    void ApplyColors(bool light)
    {
        if (light)
        {
            kit::gear::theme::ApplyLight(ImGui::GetStyle());
            return;
        }
        ImGui::StyleColorsDark();
        ImGuiStyle& style = ImGui::GetStyle();
        style.Colors[ImGuiCol_WindowBg] =
            ImVec4(15 / 255.0f, 15 / 255.0f, 15 / 255.0f, WINDOW_OPACITY);
        style.Colors[ImGuiCol_Text] = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
        style.Colors[ImGuiCol_TextDisabled] = ImVec4(0.5f, 0.5f, 0.5f, 1.0f);
        style.Colors[ImGuiCol_ModalWindowDimBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.5f);
    }

    void BeginFrame(bool light)
    {
        if (light != kit::gear::theme::IsLight())
            ApplyColors(light);
        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
    }

    void EndFrame()
    {
        const ImGuiIO& io = ImGui::GetIO();
        mIme.Draw();
        ImGui::Render();
        SDL_SetRenderScale(mRenderer, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
        // 透明でクリアし、ImGui の背景色だけを半透明で重ねる
        SDL_SetRenderDrawColorFloat(mRenderer, 0.0f, 0.0f, 0.0f, 0.0f);
        SDL_RenderClear(mRenderer);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), mRenderer);
        SDL_RenderPresent(mRenderer);

        if (mFramesUntilResizable > 0 && --mFramesUntilResizable == 0)
        {
            SDL_SetWindowResizable(mWindow, true);
        }
    }

    SDL_Window* Window() const { return mWindow; }
    SDL_Renderer* Renderer() const { return mRenderer; }

    // タイトルバーに隠れる高さ
    float TopInset() const
    {
#if defined(__APPLE__)
        return GetMacTitleBarHeight(mWindow);
#else
        return 0.0f;
#endif
    }

private:
    kit::gear::ImeOverlay mIme;
    SDL_Window* mWindow       { nullptr };
    SDL_Renderer* mRenderer   { nullptr };
    bool mSdlInitialized      { false };
    bool mImGuiCreated        { false };
    bool mBackendInitialized  { false };
    int mFramesUntilResizable { 0 }; // 0 より大きい間はリサイズ不可 (起動直後のみ)
};

constexpr const char* UNSAVED_POPUP = "Unsaved settings";

enum class Category { Games, Studio, ToyLua, Settings };

const std::filesystem::path gameDir = "Game";

struct LauncherState
{
    Category category { Category::Games };
    SettingsPage page { SettingsPage::Application };
    std::span<const LaunchRow> currentGames;
    std::vector<ActiveGames::Row> gameRows;
    std::vector<int> navigation;
    bool builtOnly { false };
    ActiveGames build;
    const bool hasSource { ActiveGames::HasSource(gameDir) };
    bool buildLoaded { false };
    bool saveFailed { false };
    int selectedGame { 0 };
    int selectedTool { 0 };
    bool scrollToSelected { true };

    // この操作は、未保存の設定があれば確認してから行う
    LaunchRequest launchRequest;
    bool exitRequest  { false };

    void ReloadGames()
    {
        buildLoaded = build.Load(gameDir);
        gameRows.clear();
        navigation.clear();
        if (!buildLoaded)
        {
            return;
        }
        gameRows = build.Rows(currentGames);
        for (const auto& row : gameRows)
        {
            if (row.launchIndex >= 0)
            {
                navigation.push_back(row.launchIndex);
            }
        }
        if (navigation.empty())
        {
            builtOnly = false;
        }
    }

    void SelectCategory(Category id)
    {
        if (hasSource && id == Category::Games)
        {
            ReloadGames();
            saveFailed = false;
        }
        category = id;
        scrollToSelected = true;
    }
};

void HandleListKeys(int count, int offset, int& selected, LauncherState& state)
{
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false))
    {
        state.exitRequest = true;
    }
    if (count == 0)
    {
        return;
    }
    const int step = int(ImGui::IsKeyPressed(ImGuiKey_DownArrow)) - int(ImGui::IsKeyPressed(ImGuiKey_UpArrow));
    if (step)
    {
        if (state.category == Category::Games && state.buildLoaded)
        {
            const auto& order = state.navigation;
            auto index = std::find(order.begin(), order.end(), selected) - order.begin();
            selected = order[(index + step + count) % count];
        }
        else
        {
            selected = (selected + step + count) % count;
        }
        state.scrollToSelected = true;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
        ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false))
    {
        state.launchRequest = {offset + selected};
    }
}

// 起動候補のうちスクロール位置から見える範囲を描き、選択行を区別する。
void DrawLaunchList(std::span<const LaunchRow> labels, int offset, int& selected, LauncherState& state)
{
    const bool games = state.category == Category::Games;
    const bool edit = games && state.buildLoaded;
    bool changed = false;
    if (edit)
    {
        auto& choices = state.build.games;
        const auto count = std::count_if(choices.begin(), choices.end(), [](const auto& pair) { return pair.second; });
        ImGui::AlignTextToFramePadding();
        ImGui::Text(Tr("Next build  %d / %d"), int(count), int(choices.size()));
        ImGui::SameLine();
        const bool all = ImGui::Button(Label("Select all"));
        ImGui::SameLine();
        const bool none = ImGui::Button(Label("Clear selection"));
        if (all || none)
        {
            for (auto& entry : choices)
            {
                entry.second = all;
            }
            changed = true;
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(labels.empty());
        if (ImGui::Checkbox(Label("Show built games only"), &state.builtOnly))
        {
            state.scrollToSelected = true;
        }
        ImGui::EndDisabled();
    }
    else if (games && state.hasSource)
    {
        if (!state.build.duplicate.empty())
        {
            ImGui::TextWrapped(Tr("Duplicate ID in Game and Sandbox: %s"), state.build.duplicate.c_str());
        }
        else
        {
            ImGui::TextWrapped("%s", Tr("Cannot load games. Check sources and ActiveGames.txt."));
        }
    }
    ImGui::BeginChild(games ? "games" : "tools", ImVec2(0.f, -ImGui::GetTextLineHeightWithSpacing()),
                      ImGuiChildFlags_Borders);
    if (!edit && labels.empty())
    {
        ImGui::TextDisabled("%s", Tr("Nothing available to launch"));
    }
    const float rowHeight = ImGui::GetFrameHeight() * 1.45f;
    const int total = static_cast<int>(edit ? state.gameRows.size() : labels.size());
    for (int display = 0; display < total; ++display)
    {
        const auto* source = edit ? &state.gameRows[display] : nullptr;
        const int row = source ? source->launchIndex : display;
        const bool pending = row < 0;
        if (pending && state.builtOnly)
        {
            continue;
        }
        ImGui::PushID(display);
        const auto item = pending ? LaunchRow{source->id, source->id.c_str()} : labels[row];
        const bool sandbox = pending ? state.build.sandbox.contains(source->id) : item.sandbox;
        bool* next = nullptr;
        if (source)
        {
            auto it = state.build.games.find(source->id);
            if (it != state.build.games.end())
            {
                next = &it->second;
            }
            const float top = ImGui::GetCursorPosY();
            ImGui::SetCursorPosY(top + (rowHeight - ImGui::GetFrameHeight()) * .5f);
            if (next)
            {
                if (ImGui::Checkbox("##build", next))
                {
                    changed = true;
                }
                ImGui::SetItemTooltip(Tr("Include %s in the next build (auto-save)"), source->id.c_str());
            }
            else
            {
                ImGui::Dummy({ImGui::GetFrameHeight(), ImGui::GetFrameHeight()});
            }
            ImGui::SameLine();
            ImGui::SetCursorPosY(top);
        }
        if (row > 0 && item.separatorBefore)
        {
            ImGui::Separator();
        }
        const auto pos = ImGui::GetCursorScreenPos();
        const float width = ImGui::GetContentRegionAvail().x;
        const bool buttons = games && !pending;
        const float gap = ImGui::GetStyle().ItemSpacing.x;
        const float buttonWidth = ImGui::GetFontSize() * 2.6f;
        // VK 専用の行も GL 列を空け、バッジと選択背景の右端を揃える。
        const float titleWidth = buttons ? std::max(1.f, width - (OpenGLEnabled ? 2 : 1) * (buttonWidth + gap)) : width;
        if (pending)
        {
            ImGui::Dummy({width, rowHeight});
        }
        else if (ImGui::Selectable("##item", row == selected, 0, ImVec2(titleWidth, rowHeight)))
        {
            selected = row;
            state.launchRequest = {offset + row};
        }
        // タイトル選択とボタンの当たり判定を分ける。VK は常に右端。
        if (buttons)
        {
            const auto launch = [&](const char* label, RenderBackendType backend, const char* hint)
            {
                ImGui::SameLine(0.f, OpenGLEnabled && item.vulkanOnly ? buttonWidth + 2 * gap : gap);
                ImGui::SetCursorScreenPos({ImGui::GetCursorScreenPos().x,
                                           pos.y + (rowHeight - ImGui::GetFrameHeight()) * .5f});
                if (ImGui::Button(label, {buttonWidth, 0.f}))
                {
                    selected = row;
                    state.launchRequest = {offset + row, backend};
                }
                ImGui::SetItemTooltip("%s", hint);
            };
            if (OpenGLEnabled && !item.vulkanOnly)
            {
                launch("GL", RenderBackendType::OpenGL, Tr("Launch with OpenGL this time"));
            }
            launch("VK", RenderBackendType::Vulkan, !OpenGLEnabled || item.vulkanOnly ? Tr("Vulkan only") : Tr("Launch with Vulkan this time"));
        }
        auto* draw = ImGui::GetWindowDrawList();
        const float pad = ImGui::GetStyle().FramePadding.x * 2;
        const float y = pos.y + (rowHeight - ImGui::GetTextLineHeight()) * .5f;
        float right = pos.x + titleWidth - pad;
        const auto drawBadge = [&](const char* text, ImU32 background, ImU32 foreground)
        {
            if (!text)
            {
                return;
            }
            const float left = right - ImGui::CalcTextSize(text).x - pad * 2;
            if (left < pos.x + pad + ImGui::GetFontSize() * 3)
            {
                return;
            }
            draw->AddRectFilled({left, y - 2}, {right, y + ImGui::GetTextLineHeight() + 2},
                                background, rowHeight * .2f);
            draw->AddText({left + pad, y}, foreground, text);
            right = left - pad;
        };
        if (pending)
        {
            drawBadge(next && *next ? Tr("Adding") : Tr("Not built"), IM_COL32(60, 64, 74, 255), IM_COL32(193, 199, 210, 255));
        }
        else if (next && !*next)
        {
            drawBadge(Tr("Removing"), IM_COL32(96, 53, 21, 255), IM_COL32(255, 189, 116, 255));
        }
        if (sandbox)
        {
            drawBadge("Sandbox", IM_COL32(96, 53, 21, 255), IM_COL32(255, 189, 116, 255));
        }
        drawBadge(item.badge, IM_COL32(25, 72, 66, 255), IM_COL32(139, 239, 208, 255));
        drawBadge(item.frameworkBadge, IM_COL32(55, 46, 105, 255), IM_COL32(209, 201, 255, 255));
        draw->PushClipRect(pos, {right, pos.y + rowHeight}, true);
        draw->AddText({pos.x + pad, y}, ImGui::GetColorU32(pending ? ImGuiCol_TextDisabled : ImGuiCol_Text), item.label);
        draw->PopClipRect();
        if (!pending && row == selected && state.scrollToSelected)
        {
            ImGui::SetScrollHereY();
            state.scrollToSelected = false;
        }
        ImGui::PopID();
    }
    ImGui::EndChild();
    if (changed)
    {
        state.saveFailed = !state.build.Save();
        if (state.saveFailed)
        {
            state.ReloadGames();
        }
    }
    if (games && state.saveFailed)
    {
        ImGui::TextColored(toy::kit::gear::theme::Error(), "%s", Tr("Could not save ActiveGames.txt."));
    }
    else if (edit)
    {
        ImGui::TextDisabled("%s", Tr("Auto-saved. Rebuild to apply. Click a title or press Enter to launch."));
    }
    else if (games)
    {
        ImGui::TextDisabled("%s", OpenGLEnabled ? Tr("Title or Enter to launch. GL / VK sets the backend for this run.")
                                          : Tr("Title, Enter or VK to launch with Vulkan."));
    }
    else
    {
        ImGui::TextDisabled("%s", Tr("Click to launch. Up/down to select. Enter to launch. Esc to quit."));
    }
}

void DrawMenu(LauncherState& state, bool unsaved)
{
    ImGui::BeginChild("menu", ImVec2(ImGui::GetFontSize() * 9.5f, 0.0f), ImGuiChildFlags_Borders);
    ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0.1f, 0.5f));
    const auto category = [&](Category id, const char* label)
    {
        if (ImGui::Selectable(label, state.category == id, 0, {0, ImGui::GetFrameHeight() * 1.6f}))
        {
            state.SelectCategory(id);
        }
    };
    category(Category::Games, Label("Games"));
    category(Category::Studio, "ToyKit Gear");
    category(Category::ToyLua, "ToyLua");
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    const auto settingsLabel = std::string(Tr("Settings")) + (unsaved ? " *" : "") + "###settings";
    category(Category::Settings, settingsLabel.c_str());
    ImGui::PopStyleVar();
    ImGui::EndChild();
}

void DrawSettings(LauncherState& state, SettingsPanel& settings)
{
    const float width = (ImGui::GetContentRegionAvail().x - 2 * ImGui::GetStyle().ItemSpacing.x) / 3;
    const auto tab = [&](SettingsPage page, const char* name)
    {
        const std::string label = std::string(Tr(name)) + (settings.IsDirty(page) ? " *" : "") + "###" + name;
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(
            state.page == page ? ImGuiCol_HeaderActive : ImGuiCol_FrameBg));
        if (ImGui::Button(label.c_str(), {width, ImGui::GetFrameHeight() * 1.35f}))
        {
            state.page = page;
        }
        ImGui::PopStyleColor();
    };
    tab(SettingsPage::Application, "Application");
    ImGui::SameLine();
    tab(SettingsPage::Renderer, "Rendering");
    ImGui::SameLine();
    tab(SettingsPage::Input, "Input");
    settings.Draw(state.page);
}

// 未保存の設定を残したまま起動・終了しようとしたときの確認
// 続けてよくなったら true
bool ConfirmUnsaved(LauncherState& state, SettingsPanel& settings)
{
    if (!ImGui::IsPopupOpen(Label(UNSAVED_POPUP)))
    {
        ImGui::OpenPopup(Label(UNSAVED_POPUP));
    }

    ImGui::SetNextWindowPos(
        ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal(
            Label(UNSAVED_POPUP), nullptr,
            ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
                ImGuiWindowFlags_NoSavedSettings))
    {
        return false;
    }

    const bool exiting = state.exitRequest;
    ImGui::TextUnformatted(Tr("You have unsaved settings."));
    ImGui::Spacing();

    const ImVec2 buttonSize(ImGui::GetFontSize() * 8.0f, 0.0f);
    bool proceed = false;
    bool close = false;

    if (ImGui::Button(exiting ? Label("Save and quit") : Label("Save and launch"), buttonSize))
    {
        SettingsPage failed{};
        proceed = settings.SaveAll(failed);
        if (!proceed)
        {
            // エラーを表示しているページへ移る
            state.category = Category::Settings;
            state.page = failed;
            state.launchRequest = {};
            state.exitRequest = false;
        }
        close = true;
    }
    ImGui::SameLine();
    if (ImGui::Button(exiting ? Label("Discard and quit") : Label("Discard and launch"), buttonSize))
    {
        proceed = true;
        close = true;
    }
    ImGui::SameLine();
    if (ImGui::Button(Label("Cancel"), buttonSize) ||
        (!ImGui::IsWindowAppearing() && ImGui::IsKeyPressed(ImGuiKey_Escape, false)))
    {
        state.launchRequest = {};
        state.exitRequest = false;
        close = true;
    }

    if (close)
    {
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
    return proceed;
}

void DrawLauncher(std::span<const LaunchRow> labels, std::span<const LaunchRow> tools,
                  LauncherState& state, SettingsPanel& settings, float topInset)
{
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + topInset);
    DrawMenu(state, settings.HasUnsaved());
    ImGui::SameLine();
    ImGui::BeginChild("content");
    const bool canNavigate = state.launchRequest.row < 0 && !state.exitRequest &&
        !ImGui::IsAnyItemActive() && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup);
    if (state.category == Category::Settings)
    {
        DrawSettings(state, settings);
        if (canNavigate && ImGui::IsKeyPressed(ImGuiKey_Escape, false))
        {
            state.SelectCategory(Category::Games);
        }
    }
    else
    {
        const bool studio = state.category == Category::Studio;
        const auto rows = studio ? tools : labels;
        const int offset = studio ? static_cast<int>(labels.size()) : 0;
        int& selected = studio ? state.selectedTool : state.selectedGame;
        if (canNavigate)
        {
            HandleListKeys(static_cast<int>(rows.size()), offset, selected, state);
        }
        if (studio || !state.buildLoaded)
        {
            ImGui::TextUnformatted(studio ? Tr("Select a tool") : Tr("Select a game"));
        }
        DrawLaunchList(rows, offset, selected, state);
    }
    ImGui::EndChild();
}

} // namespace

LaunchRequest RunLauncherWindow(std::span<const LaunchRow> labels, std::span<const LaunchRow> tools,
                      int selected, bool& cancelled, const char* title)
{
    GuiWindow window;
    if (!window.Initialize(title))
    {
        toy::LogError("[Launch] %s", SDL_GetError());
        return {};
    }

    static WindowPlacement launcherPlacement, previewPlacement;
    SDL_Window* native = window.Window();
    bool inToyLua = toylua::Playground::resuming();
    if (inToyLua) previewPlacement.Apply(native);
    toylua::Playground playground;
    LauncherState state;
    state.currentGames = labels;
    state.SelectCategory(inToyLua ? Category::ToyLua : Category::Games);
    state.selectedGame = selected;
    // パッドの初期化に失敗してもキーボードの編集は可能にする。
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD))
    {
        toy::LogWarn("[Launch] %s", SDL_GetError());
    }
    SettingsPanel settings;
    LaunchRequest result;

    // 入力の直後は数フレーム描き、何も無い間はイベントを待つ
    int framesToRender = 3;

    while (!cancelled && result.row < 0 && !result.preview)
    {
        SDL_Event event;
        bool hasEvent = framesToRender > 0
            ? SDL_PollEvent(&event)
            : SDL_WaitEventTimeout(&event, 500);
        while (hasEvent)
        {
            if (settings.ProcessEvent(event))
            {
                framesToRender = 3;
                hasEvent = SDL_PollEvent(&event);
                continue;
            }
            window.ProcessEvent(event);
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED ||
                toy::IsQuitShortcut(event))
            {
                state.exitRequest = true;
                state.launchRequest = {};
            }
            framesToRender = 3;
            hasEvent = SDL_PollEvent(&event);
        }
        if (framesToRender > 0)
        {
            --framesToRender;
        }

        window.BeginFrame(settings.LightTheme());

        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(viewport->WorkPos);
        ImGui::SetNextWindowSize(viewport->WorkSize);
        ImGui::Begin("Launcher", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                         ImGuiWindowFlags_NoSavedSettings);

        if (state.category == Category::ToyLua)
        {
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + window.TopInset());
            ImGui::PushFont(nullptr, lua_editor::FontSize);
            const bool stay = playground.draw(window.Renderer());
            ImGui::PopFont();
            if (!stay) state.SelectCategory(Category::Games);
            if (playground.needsFrame()) framesToRender = 3;
        }
        else
        {
            DrawLauncher(labels, tools, state, settings, window.TopInset());
        }

        if (playground.previewRequested && !state.exitRequest)
        {
            state.launchRequest.preview = playground.script();
            playground.previewRequested = false;
        }
        if (state.launchRequest.row >= 0 || state.launchRequest.preview || state.exitRequest)
        {
            if (!settings.HasUnsaved() || ConfirmUnsaved(state, settings))
            {
                cancelled = state.exitRequest;
                if (!cancelled)
                {
                    result = state.launchRequest;
                }
            }
            // 確認の表示が遅れないように、描き続ける
            framesToRender = 3;
        }

        ImGui::End();
        window.EndFrame();
        if (result.preview)
        {
            previewPlacement = WindowPlacement::Read(native);
            playground.suspend();
        }
        else if (inToyLua != (state.category == Category::ToyLua))
        {
            inToyLua = state.category == Category::ToyLua;
            if (inToyLua)
            {
                launcherPlacement = WindowPlacement::Read(native);
                launcherPlacement.ForToyLua(SDL_GetDisplayForWindow(native)).Apply(native);
            }
            else launcherPlacement.Apply(native);
            framesToRender = 3;
        }
    }

    return result;
}

} // namespace toy::launcher
