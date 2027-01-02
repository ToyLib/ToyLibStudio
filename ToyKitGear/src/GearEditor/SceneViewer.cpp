#include "GearUI/Theme.h"
#include "GearEditor/PhaseMonitor.h"
#include "Utils/Log.h"
#include "KitCore/Flow/GameFlow.h"
#include "Input/ToolShortcuts.h"
#include "Camera/CameraManager.h"
#include "SceneViewerSession.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "GearUI/Text.h"
#include "GearUI/ShortcutTitle.h"

using toy::kit::gear::Label;
using toy::kit::gear::Tr;

namespace toy::kit::gear {

SceneViewer& SceneViewer::Attach(Application& app, GameFlow& flow, std::string stage)
{
    auto viewer = std::unique_ptr<SceneViewer>(new SceneViewer(app, flow, std::move(stage)));
    auto& result = *viewer;
    ImGuiSystem::Attach(app).RegisterSceneEditor(std::move(viewer));
    return result;
}

SceneViewer::SceneViewer(Application& app, GameFlow& flow, std::string stage)
    : UIScreen(&app), mFlow(&flow), mSelector(&app)
{
    SetPausesGame(true);
    SetModal(true);
    SetTransition({.duration = 0.f});
    using Event = GameFlow::SceneEvent;
    mEvents = mFlow->SubscribeSceneEvents([this, stage = std::move(stage)](Event event) mutable {
        if (event == Event::Ready)
        {
            if (!stage.empty() && stage == mFlow->CurrentRegisteredID() && Available())
            {
                Open(*mFlow->CurrentScene(), true);
            }
            stage.clear();
            return;
        }
        stage.clear();
        Close();
        if (event == Event::Shutdown)
        {
            mPhasePanel.reset();
            mFlow = nullptr;
            mEvents.reset();
        }
    });
}

bool SceneViewer::Available() const
{
    if (!mFlow || !GetApp()->IsDeveloperMode())
    {
        return false;
    }
    if (const auto* scene = mFlow->CurrentScene())
    {
        return scene->Paths().Enabled();
    }
    // 起動時のシーン選択は最初の Init より前に行われる。
    return DefinitionPaths(*GetApp()->GetAssetManager()).Enabled();
}

bool SceneViewer::HandleInput(const InputState& input)
{
    if (!mFlow || !mFlow->IsSceneReady())
    {
        return false;
    }
    if (shortcut::PhaseMonitor.Pressed(input) && Available())
    {
        if (mPhasePanel)
        {
            mPhasePanel.reset();
        }
        else
        {
            ShowPhaseMonitor();
        }
        return true;
    }
    const bool select = input.Keyboard.Pressed(shortcut::Selector.key);
    if (mSelector.IsOpen())
    {
        if (select || input.Keyboard.Pressed(Key::Escape) || !Available())
        {
            mSelector.Close();
        }
        return true;
    }
    if (select && Available())
    {
        mSelector.Open(*mFlow, *this);
        return true;
    }
    if (shortcut::Editor.Pressed(input) && Available())
    {
        if (HasSession())
        {
            Close();
        }
        else
        {
            Open(*mFlow->CurrentScene());
        }
        return true;
    }
    return IsOnUIStack();
}

std::shared_ptr<PhaseHistory> SceneViewer::ShowPhaseMonitor()
{
    auto* gui = ImGuiSystem::Get(*GetApp());
    if (!gui || !Available())
    {
        return {};
    }
    auto history = mFlow->WatchPhases();
    if (mPhasePanel)
    {
        gui->RaiseToolWindow();
        return history;
    }
    auto monitor = std::make_shared<PhaseMonitor>();
    auto draw = [this, monitor, history]()
    {
        if (mFlow)
        {
            monitor->Draw(*history, mFlow->GetEventRegistry(), mFlow);
            if (auto jump = monitor->TakeJump())
            {
                if (HasSession())
                {
                    monitor->ReportError(Tr("Finish editing the scene first."));
                }
                else if (!onPhaseJump)
                {
                    monitor->ReportError(Tr("Launch the game from Studio."));
                }
                else
                {
                    try
                    {
                        onPhaseJump(*jump, history);
                    }
                    catch (const std::exception& e)
                    {
                        monitor->ReportError(e.what());
                    }
                }
            }
        }
    };
    auto fallback = [this, gui, draw]()
    {
        mPhasePanel = gui->RegisterPanel([this, draw]()
        {
            ImGui::SetNextWindowSize({900, 550}, ImGuiCond_FirstUseEver);
            bool open = true;
            if (ImGui::Begin(ShortcutTitle(shortcut::PhaseMonitor).c_str(), &open))
            {
                draw();
            }
            ImGui::End();
            if (!open)
            {
                mPhasePanel.reset();
            }
        });
    };
    mPhasePanel = gui->OpenToolWindow(ShortcutTitle(shortcut::PhaseMonitor).c_str(), draw,
        [this]() { mPhasePanel.reset(); }, fallback);
    if (!mPhasePanel)
    {
        fallback();
    }
    return history;
}

SceneViewer::~SceneViewer() = default;

void SceneViewer::Open(IScene& owner, bool stage)
{
    auto* gui = ImGuiSystem::Get(*GetApp());
    if (!gui || HasSession())
    {
        return;
    }
    owner.ReloadDefinitions(toy::kit::SceneReloadScope::SpawnAssets);
    mSession = std::make_unique<Session>(owner);
    mPanel = RegisterStudioPanel(*gui, Tr("Scene Editor"),
        [this] { DrawPanel(); }, [this] { Close(); });
    // 操作パネルの表示先やポーズ状態に関係なく、ゲーム画面に編集状態を示す。
    mEditBorder = gui->RegisterPanel([] {
        const auto* viewport = ImGui::GetMainViewport();
        const auto pos = viewport->Pos;
        const auto size = viewport->Size;
        if (size.x <= 3 || size.y <= 3)
        {
            return;
        }
        ImGui::GetForegroundDrawList()->AddRect(
            {pos.x + 1, pos.y + 1}, {pos.x + size.x - 1, pos.y + size.y - 1},
            IM_COL32(255, 48, 48, 230), 0.f, 3.f);
    });
    SetPaused(true);
    mTab = SceneEditorTab::Environment;
    SelectTab(stage ? SceneEditorTab::Stage : SceneEditorTab::Layout);
}

void SceneViewer::SelectTab(SceneEditorTab tab)
{
    if (!mSession)
    {
        return;
    }
    if (mSession->HasCodeLayout() && (tab == SceneEditorTab::Stage || tab == SceneEditorTab::Layout))
    {
        if (!mSession->owner->HasCodeHud())
        {
            tab = SceneEditorTab::HUD;
        }
        else if (!mSession->owner->HasCodeAudio())
        {
            tab = SceneEditorTab::Audio;
        }
        else
        {
            const auto* env = mSession->owner->GetEnvironment();
            tab = env && env->IsCodeDefined() ? SceneEditorTab::Check : SceneEditorTab::Environment;
        }
    }
    if (tab != SceneEditorTab::Environment)
    {
        SetPaused(true);
    }
    if (tab != mTab)
    {
        mSession->direction.Stop(*GetApp()->GetRenderer());
        if (mTab == SceneEditorTab::Stage)
        {
            mSession->stagePanel.Restore(*mSession->owner, mSession->draft.Source());
        }
        mSession->RestoreOverview(*GetApp()->GetRenderer());
        GetApp()->GetAudioSystem()->StopMusic(toy::MusicLayer::Preview);
        if (mTab == SceneEditorTab::HUD)
        {
            mSession->hud->CancelDrag();
            mSession->owner->Hud().SetImagePreview(false);
        }
        if (tab == SceneEditorTab::HUD)
        {
            if (!mSession->hud)
            {
                mSession->hud = std::make_unique<HudEditor>(mSession->paths, mSession->owner->GetSceneID());
                for (const auto& [id, data] : mSession->owner->CapturePresets())
                {
                    mSession->hud->capturePresets.push_back(id);
                }
                for (const auto& [id, handle] : mSession->owner->Captures())
                {
                    if (handle.Resolve())
                    {
                        mSession->hud->captureIds.push_back(id);
                    }
                }
            }
            GetApp()->GetCameraManager()->SetManualView(mSession->view);
        }
    }
    mTab = tab;
}

void SceneViewer::SetPaused(bool paused)
{
    if (paused == IsOnUIStack())
    {
        return;
    }
    if (paused)
    {
        // 再開時にカメラを戻せるように視点を保存し、下書きで変更した行だけプレビューに反映する。
        mSession->pausedClock = *GetApp()->GetTimeOfDaySystem();
        mSession->pausedEnvironment = GetApp()->GetEnvironmentSystem()->Capture();
        mSession->view = GetApp()->GetRenderer()->GetViewMatrix();
        Show();
        for (const auto& group : mSession->draft.groups)
        {
            for (const auto& row : group.rows)
            {
                if (row.Changed())
                {
                    mSession->preview.Apply(row);
                }
            }
        }
    }
    else
    {
        mSession->RestorePhaseEnvironment(*GetApp(), mSession->pausedClock, mSession->pausedEnvironment);
        // 再生中は配置プレビューを実体から外し、下書きだけを保持する。
        mMarker.reset();
        mSession->RestoreOverview(*GetApp()->GetRenderer());
        mSession->Restore();
        GetApp()->GetCameraManager()->SetManualView(mSession->view);
        Hide();
    }
}

void SceneViewer::Close()
{
    if (!HasSession())
    {
        return;
    }
    GetApp()->GetAudioSystem()->StopMusic(toy::MusicLayer::Preview);
    mSession->direction.Stop(*GetApp()->GetRenderer());
    if (mSession->hud)
    {
        mSession->hud->EndPreview(*mSession->owner, GetUIRootRect(GetApp()->GetRenderer()));
    }
    if (mSession->EnvironmentDirty() || !mSession->runtimePreset.empty())
    {
        const auto liveClock = *GetApp()->GetTimeOfDaySystem();
        const auto liveEnvironment = GetApp()->GetEnvironmentSystem()->Capture();
        auto& env = mSession->owner->Editing().Environment();
        if (mSession->EnvironmentDirty())
        {
            env.Reset();
        }
        if (!mSession->runtimePreset.empty() && env.Document().PresetID() == "Default" &&
            !Session::SwitchPresetKeepingPreview(*GetApp(), env, mSession->runtimePreset))
        {
            toy::LogWarn("Failed to restore environment preset: %s", mSession->runtimePreset.c_str());
        }
        if (!IsOnUIStack())
        {
            mSession->RestorePhaseEnvironment(*GetApp(), liveClock, liveEnvironment);
        }
    }
    mEditBorder.reset();
    mPanel.reset();
    SetPaused(false);
    mSession.reset();
}

// シーン編集パネルの表示とタブの選択を管理し、現在の作業を各専用エディターに渡す。
void SceneViewer::DrawPanel()
{
    if (!HasSession() || (IsOnUIStack() && !HasFocus()))
    {
        return;
    }
    auto& session = *mSession;
    const bool separate = ImGuiSystem::Get(*GetApp())->HasEditorWindow();
    // 共通フレームのウィンドウ座標を使う。縮小時も中央の注視点を隠さず、
    // 左側の F3 パネルにはフォントや余白の変更を持ち越さない。
    const auto size = ImGui::GetIO().DisplaySize;
    const float scale = separate ? 1.f : std::clamp((size.x * 0.5f - 36) / 560, 0.65f, 1.0f);
    const auto& style = ImGui::GetStyle();
    ImGui::PushFont(nullptr, style.FontSizeBase * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {style.WindowPadding.x * scale, style.WindowPadding.y * scale});
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {style.FramePadding.x * scale, style.FramePadding.y * scale});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {style.ItemSpacing.x * scale, style.ItemSpacing.y * scale});
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse;
    if (separate)
    {
        flags |= ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove;
    }
    else
    {
        // 初期配置だけを指定し、タブ切り替え後もドラッグした位置とサイズを保つ。
        const float width = std::max(1.f, size.x - 24);
        const float height = std::max(1.f, size.y - 24);
        ImGui::SetNextWindowPos({size.x - 12, 12}, ImGuiCond_Once, {1, 0});
        ImGui::SetNextWindowSize({560 * scale, 700 * scale}, ImGuiCond_Once);
        ImGui::SetNextWindowSizeConstraints({std::min(width, 560 * scale), std::min(height, 360 * scale)},
                                            {width, height});
    }
    ImGui::Begin("Scene Editor", nullptr, flags);
    if (separate)
    {
        ImGui::TextColored(toy::kit::gear::theme::Accent(), "%s", Tr("SCENE EDITOR"));
        ImGui::SameLine(150 * scale);
    }
    ImGui::TextDisabled("%s", IsOnUIStack() ? Tr("PAUSED") : Tr("LIVE"));
    if (!separate)
    {
        ImGui::SetItemTooltip("%s", Tr("Tab hides or shows the panel. Placement points in Top View and HUD boxes and handles stay usable."));
    }
    ImGui::SameLine();
    const bool layoutDirty = session.LayoutDirty();
    if (ImGui::Button(Label("Check")))
    {
        session.CheckScene(layoutDirty);
        ImGui::OpenPopup(Label("Scene Check"));
    }
    ImGui::SetItemTooltip("%s\n%s", Tr("Scene Check"), Tr("Checks the current scene, including Stage, Layout, Environment, Audio, HUD, Menu and Cutscenes & Bosses drafts. Nothing is saved."));
    ImGui::SetNextWindowSizeConstraints({0,0}, {size.x * .9f, size.y * .75f});
    if (ImGui::BeginPopup(Label("Scene Check")))
    {
        ImGui::PushTextWrapPos(std::min(580.f * scale, size.x * .8f));
        ImGui::TextUnformatted(Tr("Scene Check"));
        ImGui::Separator();
        if (session.diagnostics.empty())
        {
            ImGui::TextUnformatted(Tr("No issues found."));
        }
        for (const auto& issue : session.diagnostics)
        {
            ImGui::TextUnformatted(issue.c_str());
            ImGui::Separator();
        }
        ImGui::PopTextWrapPos();
        ImGui::EndPopup();
    }
    if (mTab == SceneEditorTab::Environment)
    {
        ImGui::SameLine();
        if (ImGui::Button(IsOnUIStack() ? Label("Play") : Label("Pause")))
        {
            SetPaused(!IsOnUIStack());
        }
        ImGui::SetItemTooltip("%s", Tr("Resumes or pauses the game while previewing the environment."));
    }
    ImGui::SameLine();
    struct Tab
    {
        SceneEditorTab id;
        const char* label;
        const char* modifiedLabel;
        const char* widthLabel;
        bool dirty{};
        bool disabled{};
        const char* help;
    };
    const bool codeLayout = session.HasCodeLayout();
    const auto* env = session.owner->GetEnvironment();
    const Tab tabs[] = {
        {SceneEditorTab::Stage, Label("Stage"), Label("Stage *"), Tr("Stage *"),
         layoutDirty, codeLayout,
         Tr("Edits 2D backgrounds, terrain models and colliders. Saved together with Layout.")},
        {SceneEditorTab::Layout, Label("Layout"), Label("Layout *"), Tr("Layout *"),
         layoutDirty, codeLayout,
         Tr("Edits character and object placement. Saved together with Stage.")},
        {SceneEditorTab::Environment, Label("Environment"), Label("Environment *"), Tr("Environment *"),
         session.EnvironmentDirty(), env && env->IsCodeDefined(),
         Tr("Edits time, weather and lighting. Environment settings are saved separately.")},
        {SceneEditorTab::Audio, Label("Audio"), Label("Audio *"), Tr("Audio *"),
         session.audio.Dirty(), session.owner->HasCodeAudio(),
         Tr("Previews the scene BGM and saves it to Audio.json.")},
        {SceneEditorTab::HUD, "HUD", Label("HUD *"), Tr("HUD *"),
         session.hud && session.hud->Dirty(), session.owner->HasCodeHud(),
         Tr("Moves and resizes HUD boxes on the game screen.")},
        {SceneEditorTab::Menu, Label("Menu"), Label("Menu *"), Tr("Menu *"),
         session.menu.Dirty(), false,
         Tr("Menu Designer")},
        {SceneEditorTab::Direction, Label("Cutscenes & Bosses"), Label("Cutscenes & Bosses *"), Tr("Cutscenes & Bosses *"),
         session.direction.Dirty(), false,
         Tr("Cutscenes and boss battles")}
    };
    const bool dirty = std::ranges::any_of(tabs, [](const Tab& tab) { return tab.dirty; });
    bool close = ImGui::Button(dirty ? Label("Discard & close") : Label("Close"));
    ImGui::SetItemTooltip("%s", Tr("Closes the editor. Unsaved Stage, Layout, Environment, Audio, HUD, Menu and Cutscenes & Bosses changes are discarded."));
    ImGui::Separator();

    // 変更マークが付いてもタブ幅が変わらないようにする。
    float spare = ImGui::GetContentRegionAvail().x - (std::size(tabs) - 1) * ImGui::GetStyle().ItemSpacing.x;
    for (const auto& tab : tabs)
    {
        spare -= ImGui::CalcTextSize(tab.widthLabel).x;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, {.5f, .5f});
    ImGui::PushStyleColor(ImGuiCol_Header, theme::Primary());
    for (size_t i = 0; i < std::size(tabs); ++i)
    {
        const auto& tab = tabs[i];
        if (i != 0)
        {
            ImGui::SameLine();
        }
        ImGui::BeginDisabled(tab.disabled);
        const float width = ImGui::CalcTextSize(tab.widthLabel).x + spare / std::size(tabs);
        if (ImGui::Selectable(tab.dirty ? tab.modifiedLabel : tab.label, mTab == tab.id, 0, {width, ImGui::GetFrameHeight()}))
        {
            SelectTab(tab.id);
        }
        ImGui::SetItemTooltip("%s", tab.help);
        ImGui::EndDisabled();
    }
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
    ImGui::Separator();

    ImGui::PushID(static_cast<int>(mTab));
    if (std::ranges::any_of(tabs, [](const Tab& tab) { return tab.disabled; }))
    {
        ImGui::TextDisabled("%s", Tr("Disabled tabs are defined in C++."));
    }
    if (mTab == SceneEditorTab::Check)
    {
        ImGui::TextWrapped("%s", Tr("Use Check to inspect the scene. Edit the definitions in C++ and rebuild to apply changes."));
    }
    else if (mTab == SceneEditorTab::HUD)
    {
        session.hud->DrawPanel(GetUIRootRect(GetApp()->GetRenderer()));
        if (!session.hud->editMenu.empty())
        {
            session.menu.Open(session.hud->editMenu);
            session.hud->editMenu.clear();
            SelectTab(SceneEditorTab::Menu);
        }
    }
    else if (mTab == SceneEditorTab::Direction)
    {
        session.direction.Draw(session.paths, session.owner->GetSceneID(), session.draft.desc, *GetApp()->GetRenderer());
    }
    else if (mTab == SceneEditorTab::Menu)
    {
        session.menu.Draw(session.owner->MenuProviderIds(), [&] { return session.owner->ReloadDefinitions(SceneReloadScope::Menus); });
    }
    else if (mTab == SceneEditorTab::Audio)
    {
        session.audio.Draw(*GetApp(), session.files);
    }
    else if (mTab != SceneEditorTab::Environment)
    {
        if (session.Layout(mTab, *GetApp(), scale))
        {
            close = true;
        }
    }
    else
    {
        auto& environment = session.owner->Editing().Environment();
        const auto liveClock = *GetApp()->GetTimeOfDaySystem();
        const auto liveEnvironment = GetApp()->GetEnvironmentSystem()->Capture();
        const bool paused = IsOnUIStack();
        if (session.PrepareEnvironment(*GetApp(), environment))
        {
            session.files.DrawEnvironment(*session.owner);
            const auto* phase = session.owner->Phases().State();
            if (paused && phase && (phase->time || phase->weather))
            {
                ImGui::TextDisabled("%s", Tr("Phase overrides resume on Play."));
            }
            session.environmentEditor.DrawContents(*GetApp(), environment, paused);
            if (session.editorPreset != environment.Document().PresetID())
            {
                session.editorPreset = environment.Document().PresetID();
                session.runtimePreset.clear();
            }
            if (!paused)
            {
                session.RestorePhaseEnvironment(*GetApp(), liveClock, liveEnvironment);
            }
        }
        else
        {
            ImGui::TextWrapped("%s", Tr("Cannot load the environment. The current settings are kept."));
        }
    }
    ImGui::PopID();
    ImGui::End();
    ImGui::PopStyleVar(3);
    ImGui::PopFont();
    if (close)
    {
        if (session.reload)
        {
            // 遷移予約が成立した時だけ通知でセッションを閉じる。
            mFlow->RequestChange(std::move(session.reload));
        }
        else
        {
            Close();
        }
        return;
    }

    if (!IsOnUIStack())
    {
        return;
    }
    if (!session.overhead)
    {
        session.RestoreOverview(*GetApp()->GetRenderer());
    }
    if (mTab != SceneEditorTab::HUD && (mTab != SceneEditorTab::Layout || (!session.overhead && !session.draft.selected)))
    {
        if (mMarker)
        {
            GetApp()->GetCameraManager()->SetManualView(session.view);
        }
        if (mTab != SceneEditorTab::Layout)
        {
            mMarker.reset();
            return;
        }
    }
    if (!mMarker)
    {
        mMarker = ImGuiSystem::Get(*GetApp())->RegisterPanel([this] { DrawMarker(); });
    }
}

} // namespace toy::kit::gear
