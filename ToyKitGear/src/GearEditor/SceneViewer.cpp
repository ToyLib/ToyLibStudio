#include "KitCore/GameFlow.h"
#include "Input/ToolShortcuts.h"
#include "Camera/CameraManager.h"
#include "SceneViewerSession.h"
#include "KitStudio/StudioPaths.h"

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
            mFlow = nullptr;
            mEvents.reset();
        }
    });
}

bool SceneViewer::Available() const
{
    return mFlow && GetApp()->IsDeveloperMode() && StudioPaths::IsManaged(*GetApp()->GetAssetManager());
}

bool SceneViewer::HandleInput(const InputState& input)
{
    if (!mFlow || !mFlow->IsSceneReady())
    {
        return false;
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
    if (input.Keyboard.Pressed(shortcut::Editor.key) && Available())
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

SceneViewer::~SceneViewer() = default;

void SceneViewer::Open(IScene& owner, bool stage)
{
    auto* gui = ImGuiSystem::Get(*GetApp());
    if (!gui || HasSession())
    {
        return;
    }
    owner.RefreshStudioObjects();
    owner.RefreshCharacters();
    mSession = std::make_unique<Session>(owner, *GetApp());
    mPanel = RegisterStudioPanel(*gui, "Scene Editor",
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
        else if (!mSession->owner->GetAudio().IsCodeDefined())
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
        if (mTab == SceneEditorTab::Stage)
        {
            mSession->stagePanel.Restore(*mSession->owner, mSession->document.desc);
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
                mSession->hud = std::make_unique<HudEditor>(mSession->assetRoot, mSession->owner->GetSceneID());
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
        mSession->view = GetApp()->GetRenderer()->GetViewMatrix();
        Show();
        for (const auto& group : mSession->draft.groups)
        {
            for (const auto& row : group.rows)
            {
                if (row.data != row.initial)
                {
                    mSession->Preview(row);
                }
            }
        }
    }
    else
    {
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
    if (mSession->hud)
    {
        mSession->owner->Hud().SetImagePreview(false);
        mSession->owner->ReloadHud();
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
    const float scale = separate ? 1.f : std::clamp((size.x * 0.5f - 36) / 510, 0.65f, 1.0f);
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
        ImGui::SetNextWindowSize({510 * scale, 660 * scale}, ImGuiCond_Once);
        ImGui::SetNextWindowSizeConstraints({std::min(width, 510 * scale), std::min(height, 360 * scale)},
                                            {width, height});
    }
    ImGui::Begin("Scene Editor", nullptr, flags);
    if (separate)
    {
        ImGui::TextColored({0.40f, 0.86f, 0.80f, 1}, "SCENE EDITOR");
        ImGui::SameLine(150 * scale);
    }
    ImGui::TextDisabled(IsOnUIStack() ? "PAUSED" : "LIVE");
    if (!separate)
    {
        ImGui::SetItemTooltip("Tab で操作パネルを非表示・再表示します。Top View の配置点や HUD の枠・ハンドルは引き続き操作できます。");
    }
    ImGui::SameLine();
    if (ImGui::Button("Check"))
    {
        std::optional<SceneLayoutDesc> layout;
        std::string layoutError;
        if (session.dirty)
        {
            try
            {
                layout = ParseSceneLayout(session.draft.Serialize().dump());
            }
            catch (const std::exception& e)
            {
                layoutError = e.what();
            }
        }
        session.diagnostics = session.owner->CheckScene({
            .layout = layout ? &*layout : nullptr,
            .audio = session.audio.Dirty() ? &session.audio.Draft() : nullptr,
            .hud = session.hud && session.hud->Dirty() ? &session.hud->hud : nullptr});
        if (!layoutError.empty())
        {
            session.diagnostics.insert(session.diagnostics.begin(), layoutError);
        }
        ImGui::OpenPopup("Scene Check");
    }
    ImGui::SetItemTooltip("現在のシーンを検査します。Stage、Layout、Environment、Audio、HUD の下書きも含みます。保存は行いません。");
    ImGui::SetNextWindowSizeConstraints({0,0}, {size.x * .9f, size.y * .75f});
    if (ImGui::BeginPopup("Scene Check"))
    {
        ImGui::PushTextWrapPos(std::min(580.f * scale, size.x * .8f));
        if (session.diagnostics.empty())
        {
            ImGui::TextUnformatted("No issues found.");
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
        if (ImGui::Button(IsOnUIStack() ? "Play" : "Pause"))
        {
            SetPaused(!IsOnUIStack());
        }
        ImGui::SetItemTooltip("環境をプレビューしながらゲームの進行を再開・一時停止します。");
    }
    ImGui::SameLine();
    const bool hudDirty = session.hud && session.hud->Dirty();
    bool close = ImGui::Button((session.dirty || session.audio.Dirty() || hudDirty) ? "Discard & close" : "Close");
    ImGui::SetItemTooltip("エディタを閉じます。Stage、Layout、Audio、HUD の未保存の変更は破棄されます。");
    ImGui::Separator();

    const float tabWidth = (ImGui::GetContentRegionAvail().x - 4 * ImGui::GetStyle().ItemSpacing.x) / 5;
    ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, {.5f, .5f});
    ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(.09f, .42f, .44f, 1));
    auto tab = [&](const char* label, SceneEditorTab id, const char* help) {
        if (ImGui::Selectable(label, mTab == id, 0, {tabWidth, ImGui::GetFrameHeight()}))
        {
            SelectTab(id);
        }
        ImGui::SetItemTooltip("%s", help);
    };
    ImGui::BeginDisabled(session.HasCodeLayout());
    tab(session.dirty ? "Stage *" : "Stage", SceneEditorTab::Stage, "2D 背景、地形のモデルや当たり判定を編集します。Layout と一緒に保存します。");
    ImGui::SameLine();
    tab(session.dirty ? "Layout *" : "Layout", SceneEditorTab::Layout, "キャラクターやオブジェクトの配置を編集します。Stage と一緒に保存します。");
    ImGui::EndDisabled();
    ImGui::SameLine();
    const auto* env = session.owner->GetEnvironment();
    ImGui::BeginDisabled(env && env->IsCodeDefined());
    tab("Environment", SceneEditorTab::Environment, "時刻、天候、照明 などを編集します。環境設定は個別に保存します。");
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(session.owner->GetAudio().IsCodeDefined());
    tab(session.audio.Dirty() ? "Audio *" : "Audio", SceneEditorTab::Audio, "シーンの BGM を試聴し、Audio.json に保存します。");
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(session.owner->HasCodeHud());
    tab(hudDirty ? "HUD *" : "HUD", SceneEditorTab::HUD, "ゲーム画面上で HUD の表示枠を移動・リサイズします。");
    ImGui::EndDisabled();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
    ImGui::Separator();

    if (session.HasCodeLayout() || session.owner->HasCodeHud() || (env && env->IsCodeDefined()) || session.owner->GetAudio().IsCodeDefined())
    {
        ImGui::TextDisabled("Disabled tabs are defined in C++.");
    }
    if (mTab == SceneEditorTab::Check)
    {
        ImGui::TextWrapped("Use Check to inspect the scene. Edit the definitions in C++ and rebuild to apply changes.");
    }
    else if (mTab == SceneEditorTab::HUD)
    {
        session.hud->DrawPanel(GetUIRootRect(GetApp()->GetRenderer()));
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
        auto& environment = session.owner->EnsureEnvironment();
        session.environmentEditor.DrawContents(*GetApp(), environment);
        session.files.DrawEnvironment(session.owner->GetSceneID(), environment);
    }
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
