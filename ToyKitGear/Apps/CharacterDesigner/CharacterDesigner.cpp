#include "Launcher/AssetLaunch.h"
#include "Camera/CameraManager.h"
#include "Common/DesignerControls.h"
#include "Entry.h"
#include "Project.h"
#include "ParametersPanel.h"
#include <cmath>
#include "RuntimePreview.h"
#include "BehaviorDesigner.h"
#include "AppearancePanel.h"
#include "MarkerPanel.h"
#include "LightPanel.h"
#include "KitCharacter/CharacterCreateInfo.h"
#include "Physics/PhysWorld.h"
#include "Guides.h"
#include "ToyLib.h"
#include "Asset/Geometry/Mesh.h"
#include "Render/LightingManager.h"
#include "GearUI/ImGuiSystem.h"
#include "GearUI/EditorUI.h"
#include "Animation/AnimationPlayer.h"
#include "Asset/Animation/AnimationClip.h"
#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_stdlib.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <future>
#include <vector>

namespace gear = toy::kit::gear;

namespace character_designer {
namespace fs = std::filesystem;

// SDL may finish on another thread, even after the workspace has closed.
static void SDLCALL Selected(void* data, const char* const* paths, int)
{
    std::unique_ptr<std::promise<std::string>> reply(
        static_cast<std::promise<std::string>*>(data));
    if (!paths)
    {
        reply->set_exception(std::make_exception_ptr(std::runtime_error(SDL_GetError())));
    }
    else
    {
        reply->set_value(paths[0] ? paths[0] : "");
    }
}

struct CharacterDesigner::GameList
{
    std::vector<fs::path> games;
    fs::path selected;
    std::string error;
    gear::ImGuiSystem::PanelHandle panel;
};

struct CharacterDesigner::Workspace
{
    CharacterDesigner& app;
    const Project project;
    std::vector<fs::path> games; // 一覧を開いたときに調べ直す。
    fs::path selectedGame, nextGame; // nextGame は UpdateGame で開く。
    toy::SkeletalMeshComponent* skin;
    gear::ImGuiSystem::PanelHandle panel;
    gear::ImGuiSystem::PanelHandle controls;
    CharacterDesc defaults; // 開いた定義、またはモデルを選び直した直後の値。
    bool showGrid = true;
    bool showAxes = true;
    CharacterDesc character;
    AppearancePanel appearance{app};
    LightPanel lightPanel;
    MarkerPanel markers;
    bool markersTabActive = false;
    BehaviorIndex index;
    std::unique_ptr<RuntimePreview> runtimeTest;
    // 生成失敗時だけ親の操作パネル内に同じ編集画面を表示する。
    bool behaviorScreen = false;
    gear::ImGuiSystem::PanelHandle behaviorWindow;

    void StopRuntime()
    {
        targetPosition = runtimeTest->TargetPosition();
        StopTest();
    }

    void CloseBehavior()
    {
        if (runtimeTest)
        {
            StopRuntime();
        }
        behaviorScreen = false;
        behaviorWindow.reset();
    }

    void DrawBehavior()
    {
        if (runtimeTest)
        {
            ImGui::SeparatorText("Runtime Preview");
            if (ImGui::Button(behaviorScreen ? "Stop" : "Stop test"))
            {
                StopRuntime();
                return;
            }
            runtimeTest->Controls(testTop);
            if (behaviorScreen)
            {
                designer.PreviewCode(project, character);
                runtimeTest->UpdateDraft(designer.Edits());
            }
            return;
        }
        try
        {
            designer.Draw(
                project, index, character, behaviorWindow ? nullptr : &behaviorScreen,
                [this](const auto &c, const auto &d) {
                    StartRuntime(c, d);
                    if (!error.empty())
                    {
                        designer.ReportError(error);
                    }
                },
                opened, savedCharacter,
                [this] {
                    RememberCharacter();
                }, ClipIssue());
        }
        catch (const std::exception& e)
        {
            designer.ReportError(e.what());
        }
        if (!behaviorScreen)
        {
            CloseBehavior();
        }
    }

    BehaviorDesigner designer;
    const toy::kit::StateMachineOption* newPreset = nullptr;

    void OpenBehavior()
    {
        auto* gui = gear::ImGuiSystem::Get(app);
        if (behaviorWindow)
        {
            gui->RaiseToolWindow();
            return;
        }
        if (opened.empty() || newPreset)
        {
            error = "最初にキャラクターを保存して専用グラフを作成してください。";
            return;
        }
        if (!index.definitions.contains(index.Id(character)))
        {
            error = "Missing " + character.stateGraph;
            return;
        }
        error.clear();
        if (!designer.Dirty())
        {
            designer.Open(index.Effective(character), index.nativeOnly.contains(index.Id(character)));
        }
        behaviorScreen = true;
        behaviorWindow = gui->OpenToolWindow("Behavior Designer — " + character.id + (index.nativeOnly.contains(index.Id(character)) ? " [C++]" : ""),
            [this] { DrawBehavior(); }, [this] { CloseBehavior(); },
            [this] { behaviorWindow.reset(); });
    }
    Vector3 targetPosition{0, 0, 8};
    bool testTop = true;
    float testRadius = 18;
    toy::Cube meshBounds;
    bool showBody = true;
    bool showAttack = false;
    bool showSensor = false;
    bool top = false;
    std::vector<CharacterEntry> entries;
    fs::path opened, pending, targetFile, pendingModel;
    std::vector<std::string> models;
    std::optional<CharacterDesc> savedCharacter;
    std::string saveId, parameterName, hitParameterName;
    bool newModel = false;
    bool saveAs = false;
    std::string error;
    std::string status;
    std::future<std::string> selection;
    int clip = 0;
    std::string newMotionKey, trialMotion;
    float rate = 1;
    float angle = 0;
    float height = 1.6f;
    float distance = 8;

    Workspace(CharacterDesigner& owner, const Project& folders) : app(owner), project(folders)
    {
        skin = app.GetActorManager()->Create<toy::Actor>()->CreateComponent<toy::SkeletalMeshComponent>();
        Refresh();
        const auto& launch = toy::launcher::AssetLaunch::Current();
        if (launch.game == project.game)
        {
            OpenCharacter(project.Paths().Resolve(launch.logical));
        }
        else
        {
            for (const auto& entry : entries)
            {
                OpenCharacter(entry.file);
                if (skin->GetMesh())
                {
                    break;
                }
            }
        }
        OpenControls();
        panel = gear::ImGuiSystem::Get(app)->RegisterPanel([this] { Draw(); });
    }

    std::vector<std::string> ClipNames(const std::string& model)
    {
        std::vector<std::string> names;
        const auto [meshMount, meshRelative] = app.GetAssetManager()->SplitPath(model);
        if (auto mesh = app.GetAssetManager()->GetMesh(meshMount, meshRelative))
        {
            for (const auto& item : mesh->GetAnimationClips())
            {
                names.push_back(item.mName);
            }
        }
        return names;
    }

    bool IsPlayer() const { return character.role == CharacterRole::Player; }

    int IdleClip() const { return IsPlayer() ? character.ResolvePlayerMotions().idle : character.motions.idle; }

    void Load(const CharacterDesc& next)
    {
        const auto& path = next.model;
        const auto [meshMount, meshRelative] = app.GetAssetManager()->SplitPath(path);
        auto mesh = app.GetAssetManager()->GetMesh(meshMount, meshRelative);
        if (!mesh || mesh->GetAnimationClips().empty())
        {
            error = "キャラクターを読み込めませんでした。 " + path;
            return;
        }
        if (const auto issue = MotionIssue(next, mesh->GetAnimationClips().size()); !issue.empty())
        {
            error = path + "  " + issue;
            return;
        }
        error.clear();
        status.clear();
        app.GetRenderer()->WaitIdle();
        character = next;
        newMotionKey.clear();
        trialMotion.clear();
        markers.selected = 0;
        defaults = character;
        appearance.Reload();
        skin->SetMesh(mesh);
        skin->Animation()->FixTranslation(next.appearance.rootBone);
        skin->SetContourColor(toy::kit::CharacterCreateInfo{}.contourColor);
        meshBounds = toy::BoundingVolumeComponent::MeshBounds(mesh->GetVertexArray());
        clip = IdleClip();
        skin->Animation()->Play(clip);
        lightPanel.Load(*skin, character.appearance.lights);
        rate = 1;
    }

    void ColliderEditor(const char* label, const char* tooltip, Collider& collider, const Collider& defaults)
    {
        const bool open = ImGui::TreeNode(label);
        ImGui::SetItemTooltip("%s", tooltip);
        if (!open)
        {
            return;
        }
        ImGui::DragFloat3("Offset", collider.offset.data(), .01f, -20, 20, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("判定の箱をずらす量です（X, Y, Z）。\n元モデルの単位で指定し、キャラクターの Scale に合わせて変わります。");
        ImGui::DragFloat3("Scale", collider.scale.data(), .01f, .01f, 10, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("モデルの大きさから求めた箱に掛ける倍率です（X: 幅, Y: 高さ, Z: 奥行き）。");
        if (ImGui::SmallButton("Revert collider"))
        {
            collider = defaults;
        }
        ImGui::SetItemTooltip("最後に読み込み、モデル選択、または保存した時点の値に戻します。");
        ImGui::TreePop();
    }

    void ChooseModel(bool create)
    {
        newModel = create;
        auto reply = std::make_unique<std::promise<std::string>>();
        selection = reply->get_future();
        static constexpr SDL_DialogFileFilter filter{"Animated model", "gltf;glb"};
        SDL_ShowOpenFileDialog(Selected, reply.release(), nullptr, &filter, 1, Utf8(project.Paths().Directory(toy::kit::GearPaths::Models)).c_str(), false);
    }

    void Refresh()
    {
        try
        {
            index.Refresh(project);
            entries = ListCharacters(project.Characters());
            if (std::none_of(entries.begin(), entries.end(), [&](const auto& e) { return e.file == targetFile; }))
            {
                targetFile.clear();
            }
        }
        catch (const std::exception& e)
        {
            error = e.what();
        }
    }

    CharacterDesc Read(const fs::path& file)
    {
        auto c = toy::kit::character::ReadCharacter(file);
        if (c.id != Utf8(file.stem()))
        {
            throw std::runtime_error("ファイル名と ID が一致しません。");
        }
        return c;
    }

    void RememberCharacter()
    {
        savedCharacter = character;
        defaults = character;
    }

    void UnsavedStatus() const
    {
        if (!skin->GetMesh() || savedCharacter == character)
        {
            return;
        }
        const bool structure = savedCharacter && (savedCharacter->role != character.role || savedCharacter->stateGraph != character.stateGraph);
        ImGui::TextColored({1, .8f, .35f, 1}, "%s", !savedCharacter ? "未保存のキャラクター" :
            structure ? "未保存  行動の構造変更あり" : "未保存  キャラクターの設定値");
    }

    void OpenCharacter(const fs::path& file)
    {
        try
        {
            Load(Read(file));
            if (!error.empty())
            {
                return;
            }
            opened = file;
            newPreset = nullptr;
            RememberCharacter();
        }
        catch (const std::exception& e)
        {
            error = Utf8(file.filename()) + "  " + e.what();
        }
    }

    // 選び直したモデルに合わせて、外観とアニメーションの参照を更新する。
    void ApplyModel(const fs::path& file)
    {
        const auto path = ModelPath(project.game, file);
        if (!newModel && path == character.model)
        {
            error.clear();
            return;
        }
        const auto clips = ClipNames(path);
        if (clips.empty())
        {
            throw std::runtime_error("アニメーション付きのモデルを選択してください。");
        }
        auto next = newModel ? CharacterDesc{} : character;
        next.model = path;
        if (newModel)
        {
            next.role = CharacterRole::NPC;
            next.stateGraph = "Idle";
        }
        bool removedRoot = false;
        if (!newModel && !next.appearance.rootBone.empty())
        {
            const auto [meshMount, meshRelative] = app.GetAssetManager()->SplitPath(path);
            const auto mesh = app.GetAssetManager()->GetMesh(meshMount, meshRelative);
            // 移動キャンセルの対象にはジョイント以外の親ノードも指定できる。
            // モデル交換後も同名のノードが階層にあれば設定を引き継ぐ。
            if (!mesh || !mesh->HasNode(next.appearance.rootBone))
            {
                next.appearance.rootBone.clear();
                removedRoot = true;
            }
        }
        if (newModel)
        {
            next.name = Utf8(file.stem());
            if (ValidId(next.name))
            {
                next.id = next.name;
            }
        }
        const auto oldClips = newModel ? std::vector<std::string>{} : ClipNames(character.model);
        auto previousClip = [&](int index) {
            if (size_t(index) >= oldClips.size())
            {
                return -1;
            }
            if (size_t(index) < clips.size() && clips[index] == oldClips[index])
            {
                return index;
            }
            return FindClip(clips, oldClips[index]);
        };
        std::string missing;
        for (const auto& binding : toy::kit::character::MotionBindings)
        {
            const auto old = character.motions.*binding.member;
            int index = previousClip(old);
            if (index < 0)
            {
                index = FindClip(clips, binding.key);
            }
            if (index < 0 && next.UsesMotion(binding))
            {
                missing += std::string(" ") + binding.label;
            }
            next.motions.*binding.member = std::max(index, 0);
        }
        for (auto& [key, index] : next.motions.custom)
        {
            const int match = previousClip(index);
            if (match < 0) missing += " " + key;
            index = std::max(match, 0);
        }
        if (next.player)
        {
            for (const auto& binding : toy::kit::character::PlayerMotionBindings)
            {
                auto& setting = next.player->motions.*binding.setting;
                if (!setting)
                {
                    continue;
                }
                int index = previousClip(*setting);
                if (index < 0)
                {
                    index = FindClip(clips, binding.key);
                }
                if (index < 0 && binding.alias)
                {
                    index = FindClip(clips, binding.alias);
                }
                if (index < 0)
                {
                    missing += std::string(" ") + binding.label;
                    setting.reset();
                    continue;
                }
                setting = index;
            }
        }
        if (newModel && ValidId(next.id) && std::any_of(entries.begin(), entries.end(),
            [&](const auto& entry) { return entry.file.stem() == next.id; }))
        {
            next.id.clear();
        }
        Load(next);
        if (!error.empty())
        {
            return;
        }
        if (newModel)
        {
            opened.clear();
            newPreset = character.role == CharacterRole::None ? nullptr : DefaultMachine(character.role);
            savedCharacter.reset();
        }
        if (!missing.empty())
        {
            status = "対応するクリップがありません。共通設定と追加キーは 0、Player 専用設定は Default に戻しました。Animation で確認してください。" + missing;
        }
        if (removedRoot)
        {
            status += " 変更先に同名のルートボーンがないため移動の補正を解除しました。";
        }
    }

    void SwitchCharacter()
    {
        designer = {};
        if (!pending.empty())
        {
            OpenCharacter(pending);
        }
        else if (pendingModel.empty())
        {
            ChooseModel(true);
        }
        else
        {
            newModel = true;
            try
            {
                ApplyModel(pendingModel);
            }
            catch (const std::exception& e)
            {
                error = e.what();
            }
        }
    }

    template<class Choose>
    void ModelPopup(const char* id, bool replacing, Choose choose)
    {
        if (!ImGui::BeginPopup(id))
        {
            return;
        }
        if (ImGui::IsWindowAppearing())
        {
            models = project.Paths().Meshes(toy::kit::GearPaths::Models);
        }
        if (ImGui::Selectable("Browse..."))
        {
            choose(fs::path{});
        }
        ImGui::Separator();
        if (models.empty())
        {
            ImGui::TextDisabled("Place animated models in %s", Utf8(project.Paths().Directory(toy::kit::GearPaths::Models)).c_str());
        }
        for (const auto& model : models)
        {
            const bool current = replacing && model == character.model;
            if (ImGui::Selectable(model.c_str(), current) && !current)
            {
                choose(project.Paths().Resolve(std::u8string(model.begin(), model.end())));
            }
            if (current)
            {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndPopup();
    }

    // 編集対象のファイルを選び、現在の下書きの保存と別のキャラクターへの切り替えを扱う。
    bool Files()
    {
        if (selection.valid())
        {
            if (selection.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            {
                ImGui::TextDisabled("モデルを選択してください。");
                return false;
            }
            try
            {
                const auto path = selection.get();
                if (!path.empty())
                {
                    ApplyModel(std::u8string(path.begin(), path.end()));
                }
            }
            catch (const std::exception& e)
            {
                error = e.what();
            }
        }

        bool change = false;
        const auto label = opened.empty() ? std::string("New character") : Utf8(opened.stem());
        if (ImGui::BeginCombo("編集中", label.c_str()))
        {
            if (ImGui::IsWindowAppearing())
            {
                Refresh();
            }
            for (const auto& entry : entries)
            {
                if (ImGui::Selectable(entry.label.c_str(), opened == entry.file))
                {
                    pending = entry.file;
                    change = true;
                }
            }
            ImGui::EndCombo();
        }
        if (gear::editor::FileButton("New", gear::editor::Action::First))
        {
            ImGui::OpenPopup("New model");
        }
        BehaviorTip("モデルを選び、新しいキャラクターと専用のステートマシンを作成します。");
        ModelPopup("New model", false, [&](const fs::path& path) {
            pending.clear();
            pendingModel = path;
            change = true;
        });
        const bool validMarkers = MarkerPanel::Valid(character.markers);
        const auto clips = ClipIssue();
        const char* reason = !clips.empty() ? clips.c_str() :
            !validMarkers ? "Markers の ID と座標を確認してください。" :
            designer.Dirty() ? "Behavior Designer の下書きを保存または破棄してください。" : nullptr;
        ImGui::BeginDisabled(reason != nullptr);
        ImGui::BeginDisabled(!ValidId(character.id));
        if (gear::editor::FileButton("Save", gear::editor::Action::NextSave))
        {
            saveAs = false;
            saveId = character.id;
            ImGui::OpenPopup("Save character");
        }
        BehaviorTip(reason ? reason : !ValidId(character.id) ? "半角英字から始まる ID を入力してください。" :
                    "キャラクター設定を保存します。Behavior の下書きは Behavior Designer で保存します。");
        ImGui::EndDisabled();
        if (gear::editor::FileButton("Save As..."))
        {
            saveAs = true;
            saveId.clear();
            ImGui::OpenPopup("Save character");
        }
        BehaviorTip(reason ? reason : "新しい ID で保存します。C++ 定義の個別差分は元の ID に残ります。");
        ImGui::EndDisabled();
        if (gear::editor::FileButton("Refresh"))
        {
            error.clear();
            Refresh();
        }
        BehaviorTip("キャラクターとステートマシンの一覧をディスクから再取得します。");
        if (designer.Dirty())
        {
            ImGui::TextWrapped("Behavior Designer で下書きを保存または破棄してください。");
        }
        if (!validMarkers)
        {
            ImGui::TextColored({1, .55f, .3f, 1}, "Markers の ID（空欄・重複）と座標を確認してください。");
        }
        if (change)
        {
            if (designer.Dirty() || (skin->GetMesh() && savedCharacter != character))
            {
                ImGui::OpenPopup("Unsaved changes");
            }
            else
            {
                SwitchCharacter();
            }
        }
        if (ImGui::BeginPopupModal("Unsaved changes", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted("未保存の変更を破棄して切り替えますか？");
            if (ImGui::Button("Discard"))
            {
                ImGui::CloseCurrentPopup();
                SwitchCharacter();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel"))
            {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }

        if (ImGui::BeginPopupModal("Save character", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            if (ImGui::IsWindowAppearing())
            {
                Refresh();
            }
            if (saveAs)
            {
                ImGui::InputText("ID", &saveId);
            }
            ImGui::PushTextWrapPos(400);
            const auto directory = opened.empty() || saveAs ? project.Characters() : opened.parent_path();
            ImGui::TextUnformatted(Utf8(directory).c_str());
            ImGui::PopTextWrapPos();
            const bool valid = ValidId(saveId);
            const auto file = directory / (valid ? saveId + ".json" : "");
            std::error_code ec;
            const bool exists = valid && fs::exists(file, ec);
            const bool duplicate = valid && std::any_of(entries.begin(), entries.end(), [&](const auto& entry) {
                return entry.file != file && entry.file.stem() == saveId;
            });
            if (!valid)
            {
                ImGui::TextUnformatted("半角英字で始まる有効な ID を入力してください。");
            }
            else
            {
                ImGui::Text("%s.json を保存します。", saveId.c_str());
            }
            if (index.assignments.contains(saveId))
            {
                ImGui::TextWrapped("この ID のステートマシンは C++ の AssignTo で固定されています。");
            }
            else if (!newPreset && index.nativeOnly.contains(index.Id(character)))
            {
                ImGui::TextWrapped("C++ 原本を参照します。別の ID に保存する場合、元のキャラクターの差分は引き継ぎません。");
            }
            else if (!index.Id(character).empty() && (newPreset || saveAs || opened.empty()))
            {
                ImGui::TextWrapped("専用の State Graph を作成し、ゲーム側の Lua も複製します。");
            }
            if (ec)
            {
                ImGui::TextUnformatted("保存先を確認できません。");
            }
            else if (duplicate || (saveAs && exists))
            {
                ImGui::TextUnformatted("既存の ID です。別の ID を指定してください。");
            }
            else if (exists)
            {
                ImGui::TextUnformatted("上書き前に元のファイルをバックアップします。");
            }
            ImGui::BeginDisabled(!valid || bool(ec) || duplicate || (saveAs && exists));
            if (ImGui::Button(exists && !saveAs ? "Overwrite" : "Save"))
            {
                try
                {
                    if (const auto issue = ClipIssue(); !issue.empty())
                    {
                        throw std::runtime_error(issue);
                    }
                    auto copy = character;
                    copy.id = saveId;
                    if (exists && !saveAs && savedCharacter &&
                        Read(file) != *savedCharacter)
                    {
                        throw std::runtime_error("キャラクターが外部で変更されています。再読込してください。");
                    }
                    if (copy.role == CharacterRole::None && index.Id(copy).empty())
                    {
                        toy::kit::character::SaveCharacter(directory, copy, exists);
                    }
                    else if (index.assignments.contains(saveId) || (!newPreset && index.nativeOnly.contains(index.Id(character))))
                    {
                        copy.stateGraph = index.assignments.contains(saveId) ? "" : index.Id(character);
                        index.Validate(project, copy, index.Effective(copy));
                        toy::kit::character::SaveCharacter(directory, copy, exists);
                    }
                    else if (newPreset)
                    {
                        const auto graph = newPreset->build(saveId);
                        BehaviorDraft{}.Save(project, copy, graph, {}, {}, directory, exists);
                    }
                    else
                    {
                        const auto& graph = index.definitions.at(copy.stateGraph);
                        const auto& users = index.users[copy.stateGraph];
                        const bool assignedElsewhere = std::ranges::any_of(users, [&](const auto& id) { return id != saveId; });
                        if (saveAs || opened.empty() || assignedElsewhere)
                        {
                            BehaviorDraft{}.Save(project, copy, graph, rt::DefinitionJson(graph), {}, directory, exists);
                        }
                        else
                        {
                            index.Validate(project, copy, graph);
                            toy::kit::character::SaveCharacter(directory, copy, exists);
                        }
                    }
                    character = copy;
                    newPreset = nullptr;
                    designer = {};
                    opened = file;
                    RememberCharacter();
                    error.clear();
                    status = "保存しました。 " + Utf8(file);
                    Refresh();
                }
                catch (const std::exception& e)
                {
                    error = e.what();
                }
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("Cancel"))
            {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        return !selection.valid();
    }

    void Inspector()
    {
        auto& c = character;
        ImGui::TextWrapped("Model  %s", c.model.c_str());
        ImGui::BeginDisabled(behaviorScreen);
        if (ImGui::Button("Open Model..."))
        {
            ImGui::OpenPopup("Replace model");
        }
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("モデルだけを差し替えます。名前と能力値を維持し、\nクリップは名前で照合します。");
        ModelPopup("Replace model", !!skin->GetMesh(), [&](const fs::path& file) {
            if (file.empty())
            {
                ChooseModel(!skin->GetMesh());
                return;
            }
            newModel = !skin->GetMesh();
            try
            {
                ApplyModel(file);
            }
            catch (const std::exception& e)
            {
                error = e.what();
            }
        });
        if (!skin->GetMesh())
        {
            ImGui::TextWrapped("New でモデルフォルダー内のアニメーション付きモデルを選択してください。");
            return;
        }
        ImGui::BeginDisabled(behaviorScreen || designer.Dirty() || (!opened.empty() && index.assignments.contains(c.id)));
        ImGui::InputText("ID", &c.id);
        ImGui::EndDisabled();
        BehaviorTip(index.assignments.contains(c.id) ? "C++ の割り当てに使う ID です。別キャラクターを作る場合は Save As を使います。" :
            "ファイル名になる識別子です。半角英字で始め、半角英数字と _ を使います。");
        ImGui::InputText("Name", &c.name);
        ImGui::SetItemTooltip("ネームボードに表示する名前です。");
        using namespace toy::kit::character;
        if (ImGui::BeginCombo("Role", RoleNames[static_cast<int>(c.role)]))
        {
            for (auto role : {CharacterRole::None, CharacterRole::Player, CharacterRole::NPC, CharacterRole::Enemy, CharacterRole::Companion})
            {
                if (!index.Id(c).empty() && role == CharacterRole::None)
                {
                    continue;
                }
                if (!ImGui::Selectable(RoleNames[static_cast<int>(role)], role == c.role) || role == c.role)
                {
                    continue;
                }
                parameters::ChangeRole(c, role);
                if (index.Id(c).empty())
                {
                    newPreset = role == CharacterRole::None ? nullptr : DefaultMachine(role);
                }
                clip = IdleClip();
                skin->Animation()->Play(clip);
            }
            ImGui::EndCombo();
        }
        BehaviorTip("役割に応じて使用可能な Action とプリセットが変わります。");
        const auto requirement = CombatRequirementFor(c.role);
        ImGui::BeginDisabled(requirement != toy::kit::CombatRequirement::Optional);
        bool melee = c.combat.has_value();
        if (ImGui::Checkbox("Melee attack", &melee))
        {
            parameters::SetMelee(c, melee);
        }
        ImGui::EndDisabled();
        BehaviorTip(requirement == toy::kit::CombatRequirement::Required ? "この役割は近接攻撃の判定が必須です。" :
                    requirement == toy::kit::CombatRequirement::Forbidden ? "この役割では近接攻撃の判定を使えません。" :
                    "オフにすると攻撃判定、Hit parameters、Knockback の設定を削除します。個体のパラメーターは保持します。");
        if (c.UsesAgentMovement())
        {
            ImGui::TextDisabled("Movement: Agent");
            ImGui::DragFloat("Turn speed", &c.turnSpeedDegPerSec, 1.f, 0.f, FLT_MAX, "%.1f deg/s", ImGuiSliderFlags_AlwaysClamp);
            BehaviorTip("移動系 Action の指示で旋回します。720 度/秒なら 0.25 秒で反転します。0 で即時に向きを変えます。");
            ImGui::BeginDisabled(c.turnSpeedDegPerSec == toy::kit::DefaultTurnSpeedDegPerSec);
            if (ImGui::SmallButton("Reset turn speed"))
            {
                c.turnSpeedDegPerSec = toy::kit::DefaultTurnSpeedDegPerSec;
            }
            ImGui::EndDisabled();
        }
        else if (IsPlayer())
        {
            ImGui::TextDisabled("Movement: Player input");
        }
        ImGui::Checkbox("Align to ground", &c.enableGroundPose);
        ImGui::SetItemTooltip("オンにすると、斜面に合わせて体が傾きます。オフでは直立を保ちます。");
        ImGui::SliderFloat("Scale", &c.scale, 0.1f, 6, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("キャラクター全体の大きさの倍率です。");
        ImGui::SliderFloat("Yaw", &c.yaw, -180, 180, "%.0f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("モデルの向きの補正です（度）。\nモデルの正面と進む向きを合わせます。");
    }

    void Markers() { markers.Draw(character.markers, height, top); }

    void Appearance()
    {
        lightPanel.Draw(*skin, character.appearance.lights);
        appearance.Draw(character);
    }

    void Colliders()
    {
        auto& c = character;
        ImGui::SeparatorText("Collider   /   X Y Z");
        if (!skin->GetMesh())
        {
            return;
        }
        ColliderEditor("Body", "体の当たり判定です。", c.body, defaults.body);
        if (c.combat)
        {
            ColliderEditor("Attack", "攻撃が当たる範囲です。攻撃モーション中だけ有効になります。", c.combat->attack, defaults.combat.value_or(toy::kit::CombatDesc{}).attack);
        }
    }

    void Sensor()
    {
        auto& c = character;
        ImGui::SeparatorText("Vision");
        ImGui::SliderFloat("FOV", &c.vision.fov, 1, 180, "%.0f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("正面の視野角です（度）。");
        ImGui::SliderFloat("Distance", &c.vision.distance, 1, 50, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("視界の最大距離です。");
        ImGui::SliderFloat("Near distance", &c.vision.nearDistance, 0, 50, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("この距離以内では、背後の相手も検知します（黄色の円）。\n0 で無効になります。半径は最大でも Distance までです。");
        ImGui::Checkbox("Require LOS", &c.vision.requireLOS);
        ImGui::SetItemTooltip("オンにすると、近距離でも壁や地面に遮られた相手を検知しません。\nガイドは遮蔽物を考慮しません。");
    }

    std::string ClipIssue() const
    {
        const auto mesh = skin->GetMesh();
        if (auto issue = lightPanel.Issue(character.appearance.lights); !issue.empty()) return issue;
        return mesh ? MotionIssue(character, mesh->GetAnimationClips().size()) : "先にモデルを選択してください。";
    }

    void StartRuntime(const CharacterDesc& data, const rt::StateGraph& definition, std::string action = {}, bool actionLab = false)
    {
        try
        {
            const auto selected = targetFile.empty() ? std::nullopt : std::optional{Read(targetFile)};
            app.GetRenderer()->WaitIdle();
            runtimeTest = std::make_unique<RuntimePreview>(app, project, data, definition, selected ? *selected : data, targetPosition, action, actionLab,
                behaviorScreen ? &designer.Edits() : nullptr, trialMotion);
            skin->SetVisible(false);
            error.clear();
        }
        catch (const std::exception& e)
        {
            error = e.what();
        }
    }

    // キャラクターに割り当てる状態グラフと振る舞いを選び、現在の定義との対応を表示する。
    void Assignment(const rt::CharacterRegistry& registry)
    {
        auto& c = character;
        const bool assigned = index.assignments.contains(c.id);
        const auto label = index.Id(c) + (index.nativeOnly.contains(index.Id(c)) ? " [C++]" : " [Designer]");
        ImGui::BeginDisabled(assigned || behaviorScreen || designer.Dirty());
        if (ImGui::BeginCombo("State Machine", newPreset && !assigned ? "New from preset" : label.c_str()))
        {
            if (opened.empty() && ImGui::Selectable("New from preset", newPreset != nullptr))
            {
                c.stateGraph.clear();
                newPreset = DefaultMachine(c.role);
            }
            for (const auto& [id, d] : index.definitions)
            {
                if (ImGui::Selectable((index.nativeOnly.contains(id) ? id + " (C++)" : id).c_str(), !newPreset && id == c.stateGraph))
                {
                    c.stateGraph = id;
                    newPreset = nullptr;
                }
            }
            ImGui::EndCombo();
        }
        BehaviorTip(assigned ? "C++ の AssignTo がこの ID に割り当てています。変更はゲームの RegisterStates で行います。" :
            behaviorScreen || designer.Dirty() ? "Behavior Designer の編集を保存または破棄し、ウィンドウを閉じてください。" :
            "C++ は構造固定、Designer は構造も編集できます。キャラクターの保存で割り当てを確定します。");
        ImGui::EndDisabled();
        if (assigned)
        {
            ImGui::TextDisabled("C++  /  割り当て固定");
            BehaviorTip("AssignTo で指定されています。Behavior とパラメーターは Behavior Designer で調整できます。");
        }
        if (newPreset && !assigned)
        {
            MachinePicker(c, newPreset);
            ImGui::TextWrapped("キャラクターの保存時に専用グラフを作成します。");
            return;
        }
        if (!index.nativeOnly.contains(index.Id(c)) && std::ranges::any_of(index.users[c.stateGraph], [&](const auto& id) { return id != c.id; }))
        {
            ImGui::TextWrapped("他のキャラクターが使用中のため、保存時にグラフと Lua を複製します。");
        }
        if (!index.definitions.contains(index.Id(c)))
        {
            ImGui::TextWrapped("Missing: %s", index.Id(c).c_str());
            return;
        }
        const auto& d = index.Effective(c);
        if (ImGui::Button("Open Behavior Designer"))
        {
            OpenBehavior();
        }
        BehaviorTip(index.nativeOnly.contains(index.Id(c)) ? "C++ のステート構造を確認し、このキャラクター専用の差分を編集します。" :
            "ステート、遷移、Behavior を編集します。");
        const auto users = registry.CollectActionUsers(d);
        ImGui::SeparatorText("Actions");
        if (designer.Dirty())
        {
            ImGui::TextDisabled("保存済みの行動を表示しています。");
        }
        if (registry.offline)
        {
            ImGui::TextWrapped("ゲーム未リンクのため Action Lab と単体試行は利用できません。");
        }
        ImGui::BeginDisabled(behaviorScreen || registry.offline);
        if (ImGui::Button("Action Lab"))
        {
            StartRuntime(c, d, {}, true);
        }
        BehaviorTip(registry.offline ? "ゲームの C++ 実装が未リンクです。リンク済みの Studio で試してください。" :
                    behaviorScreen ? "先に Behavior Designer を閉じてください。" : "Action の競合や中断を個別に試します。");
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextDisabled("継続・競合の単体テスト");
        for (const auto& [id, states] : users)
        {
            ImGui::PushID(id.c_str());
            const auto it = registry.actions.find(id);
            const bool known = it != registry.actions.end();
            const bool allowed = known && (!it->second.playerOnly || c.role == CharacterRole::Player);
            const bool available = allowed && !registry.offline && it->second.Executable();
            if (id == "ToyKit.PlayMotion")
            {
                if (trialMotion.empty())
                    trialMotion = c.motions.custom.empty() ? "idle" : c.motions.custom.begin()->first;
                ImGui::SetNextItemWidth(130);
                if (ImGui::BeginCombo("##motionKey", trialMotion.c_str()))
                {
                    for (const auto& [name, index] : toy::kit::character::ResolveMotionClips(c))
                    {
                        if (ImGui::Selectable(name.c_str(), name == trialMotion)) trialMotion = name;
                    }
                    ImGui::EndCombo();
                }
                ImGui::SameLine();
            }
            ImGui::BeginDisabled(behaviorScreen || !available);
            if (ImGui::SmallButton("Try"))
            {
                StartRuntime(c, d, id);
            }
            BehaviorTip(behaviorScreen ? "先に Behavior Designer を閉じてください。" :
                        registry.offline ? "ゲームの実装が未リンクです。" : !known ? "未登録の Action です。" :
                        !allowed ? "Player 専用です。" : !available ? "個体やシーンの実装が必要なため、単体では実行できません。" :
                        id == "ToyKit.SetLight" ? "先頭のライトを初期設定と逆の状態にします。" :
                        "この Action だけを試します。複数の状態で使う場合は最初の状態の設定を使います。");
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::TextUnformatted(id.c_str());
            if (known && ImGui::IsItemHovered())
            {
                ImGui::SetTooltip("%s", it->second.description.c_str());
            }
            std::string list;
            for (const auto& state : states)
            {
                list += (list.empty() ? "" : ", ") + state;
            }
            ImGui::TextWrapped("  %s", list.c_str());
            if (!known)
            {
                ImGui::TextDisabled("未登録");
            }
            else if (!allowed)
            {
                ImGui::TextDisabled("Player 専用");
            }
            else if (!available && !registry.offline)
            {
                ImGui::TextWrapped("単体試行不可。必要な実装  %s",
                                   it->second.service.empty() ? id.c_str() : it->second.service.c_str());
            }
            ImGui::PopID();
        }
        try
        {
            index.Validate(project, c, d);
        }
        catch (const std::exception& e)
        {
            ImGui::TextWrapped("%s", e.what());
        }
    }

    void Attributes()
    {
        parameters::Integers("Integer parameters", character.parameters, parameterName);
        if (character.role != CharacterRole::None)
        {
            if (IsPlayer())
            {
                parameters::Player(character);
            }
            if (character.combat)
            {
                parameters::Knockback(character.combat->knockback);
                parameters::Integers("Hit parameters", character.combat->hitParameters, hitParameterName);
            }
            ImGui::TextWrapped("対象選択と行動の調整は Behavior Designer の Agent と State parameters で行います。");
            const auto registry = rt::CharacterRegistry::ForProject(project.game, character);
            Assignment(registry);
            return;
        }
    }

    void GuideControls()
    {
        auto toggle = [](const char* label, bool& value, ImU32 color)
        {
            ImGui::PushStyleColor(ImGuiCol_Text, color);
            ImGui::Checkbox(label, &value);
            ImGui::PopStyleColor();
        };
        toggle("Body", showBody, BodyColor);
        if (character.combat)
        {
            ImGui::SameLine();
            toggle("Attack", showAttack, AttackColor);
        }
        ImGui::SameLine();
        toggle("Sensor", showSensor, VisionColor);
        if (!runtimeTest)
        {
            ImGui::SameLine();
            if (ImGui::Checkbox("Top view", &top) && top)
            {
                showSensor = true;
            }
        }
        ImGui::Checkbox("Grid", &showGrid);
        ImGui::SameLine();
        ImGui::Checkbox("Axes", &showAxes);
        ImGui::SameLine();
        toggle("Markers", markers.visible, IM_COL32(255, 210, 65, 255));
        if (showSensor)
        {
            ImGui::SameLine();
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(NearColor), "Near  %.1f", NearRadius(character));
        }
        if (!runtimeTest && ImGui::TreeNode("Camera"))
        {
            ImGui::BeginDisabled(top);
            ImGui::SliderFloat("Height", &height, -2, 8, "%.1f");
            ImGui::SliderFloat("Zoom", &distance, 2, 30, "%.1f", ImGuiSliderFlags_AlwaysClamp);
            if (ImGui::Button("Reset view"))
            {
                height = 1.6f;
                distance = 8;
                angle = 0;
            }
            ImGui::EndDisabled();
            ImGui::TreePop();
        }
    }

    // モデルのアニメーションクリップを選び、キャラクターが各動作で使う割り当てを編集する。
    void Animations()
    {
        auto* player = skin->Animation();
        if (!player)
        {
            return;
        }
        const auto& clips = skin->GetMesh()->GetAnimationClips();
        auto label = [&](int i) {
            return std::to_string(i) + "   " + (size_t(i) < clips.size() ? clips[i].mName : "Invalid clip");
        };
        auto preview = [&](int index, bool once)
        {
            if (size_t(index) >= clips.size())
            {
                error = "モデルのクリップ範囲外です。割り当てを確認してください。";
                return;
            }
            clip = index;
            // 単発モーションは終端で止め、同じ行の再生ボタンで何度でも確認できる。
            if (once)
            {
                player->PlayOnce(clip, -1);
            }
            else
            {
                player->Play(clip);
            }
            player->Resume();
        };
        ImGui::Text("Preview   %s", label(clip).c_str());
        if (player->IsFinished() && !player->IsLooping())
        {
            if (ImGui::Button("Replay"))
            {
                preview(clip, true);
            }
        }
        else if (ImGui::Button(player->IsPaused() ? "Play" : "Pause"))
        {
            player->IsPaused() ? player->Resume() : player->Pause();
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-50);
        ImGui::SliderFloat("Rate", &rate, .1f, 2, "%.1fx", ImGuiSliderFlags_AlwaysClamp);
        player->SetSpeed(rate);

        if (ImGui::BeginCombo("Browse clips", label(clip).c_str()))
        {
            for (int i = 0; i < int(clips.size()); ++i)
            {
                if (ImGui::Selectable(label(i).c_str(), clip == i))
                {
                    preview(i, false);
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SeparatorText("Action assignments");
        if (ImGui::Button("Revert assignments"))
        {
            trialMotion.clear();
            character.motions = defaults.motions;
            if (IsPlayer() && (character.player || defaults.player))
            {
                auto control = character.ResolvePlayer();
                control.motions = defaults.ResolvePlayer().motions;
                if (!defaults.player && control == toy::kit::PlayerControlDesc{}) character.player.reset();
                else character.player = control;
            }
            preview(IdleClip(), false);
        }
        auto& custom = character.motions.custom;
        ImGui::SeparatorText("PlayMotion");
        ImGui::SetNextItemWidth(-100);
        ImGui::InputTextWithHint("##motionKey", "Motion key", &newMotionKey);
        BehaviorTip("英字で始まるキーを入力します。Browse clips で選択中のクリップを登録します。");
        ImGui::SameLine();
        const bool validKey = toy::kit::character::ValidCustomMotionKey(newMotionKey) && !custom.contains(newMotionKey);
        ImGui::BeginDisabled(!validKey || size_t(clip) >= clips.size());
        if (ImGui::Button("Add key"))
        {
            custom.emplace(newMotionKey, clip);
            newMotionKey.clear();
        }
        ImGui::EndDisabled();
        if (!newMotionKey.empty() && !validKey)
            ImGui::TextWrapped("使用済み、予約済み、または無効なキーです。");
        if (!ImGui::BeginTable("Motion clips", 3, ImGuiTableFlags_RowBg))
        {
            return;
        }
        ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthFixed, 112);
        ImGui::TableSetupColumn("Clip", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Preview", ImGuiTableColumnFlags_WidthFixed, 58);
        ImGui::TableHeadersRow();
        auto row = [&](const auto& binding, int index, std::optional<int>* setting = nullptr)
        {
            ImGui::PushID(binding.key);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(binding.label);
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-1);
            const bool inherited = setting && !setting->has_value();
            const auto title = (inherited ? "Default   " : "") + label(index);
            if (ImGui::BeginCombo("##clip", title.c_str()))
            {
                if (setting && ImGui::Selectable("Default", inherited) && !inherited)
                {
                    setting->reset();
                }
                for (int i = 0; i < int(clips.size()); ++i)
                {
                    if (ImGui::Selectable(label(i).c_str(), !inherited && index == i))
                    {
                        index = i;
                        if (setting)
                        {
                            *setting = i;
                        }
                        else
                        {
                            preview(i, binding.once);
                        }
                    }
                    if (i == index)
                    {
                        ImGui::SetItemDefaultFocus();
                    }
                }
                ImGui::EndCombo();
            }
            ImGui::TableNextColumn();
            if (ImGui::Button(binding.once ? "Once" : "Loop", {-1, 0}))
            {
                preview(index, binding.once);
            }
            ImGui::PopID();
            return index;
        };
        if (IsPlayer())
        {
            for (const auto& binding : toy::kit::character::PlayerMotionBindings)
            {
                auto control = character.ResolvePlayer();
                auto& setting = control.motions.*binding.setting;
                const auto previous = setting;
                row(binding, character.ResolvePlayerMotions().*binding.member, &setting);
                if (setting != previous)
                {
                    character.player = control;
                    preview(character.ResolvePlayerMotions().*binding.member, binding.once);
                }
            }
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextDisabled("Common");
        }
        ImGui::PushID("common");
        for (const auto& binding : toy::kit::character::MotionBindings)
        {
            if (character.UsesMotion(binding))
            {
                auto& index = character.motions.*binding.member;
                index = row(binding, index);
            }
        }
        ImGui::PopID();
        ImGui::PushID("custom");
        std::string removed;
        for (auto& [key, index] : custom)
        {
            const toy::kit::character::MotionBinding binding{key.c_str(), key.c_str(), nullptr, true};
            index = row(binding, index);
            ImGui::PushID(key.c_str());
            if (ImGui::SmallButton("Remove")) removed = key;
            ImGui::PopID();
        }
        if (!removed.empty())
        {
            custom.erase(removed);
            if (trialMotion == removed) trialMotion.clear();
        }
        ImGui::PopID();
        ImGui::EndTable();
        if (IsPlayer() && character.ResolvePlayerMotions().jump == IdleClip())
        {
            ImGui::TextWrapped("Jump と Idle が同じです。ジャンプ用のクリップを確認してください。");
        }
    }

    void StopTest()
    {
        app.GetRenderer()->WaitIdle();
        runtimeTest.reset();
        skin->SetVisible(true);
    }

    void TestViewport(const ImVec2& size, float width, const Matrix4& projection, auto* preview, const std::string& label)
    {
        const auto& io = ImGui::GetIO();
        const auto& body = preview->Body();
        const float w = size.x - width;
        ImGui::Text("%s   /   %s", label.c_str(), testTop ? "クリックでターゲットを移動" : "ドラッグで回転");
        const auto area = ImGui::GetContentRegionAvail();
        ImGui::InvisibleButton("Test area", {std::max(area.x, 1.f), std::max(area.y, 1.f)});
        Matrix4 view;
        if (testTop)
        {
            if (ImGui::IsItemHovered())
            {
                testRadius = std::clamp(testRadius - io.MouseWheel, 5.f, 70.f);
            }
            // 真上から +Z を上に表示。ガイドと同じ投影倍率でマウスを地面のXZへ戻す。
            const float scale = std::max(projection.mat[0][0] * size.x / w, projection.mat[1][1]);
            const float elevation = testRadius * scale;
            view = Matrix4::CreateLookAt(Vector3(0, elevation, 0), Vector3::Zero, Vector3::UnitZ);
            if (preview->HasTarget() && ImGui::IsItemActive())
            {
                const float x = (2 * io.MousePos.x - w) / (size.x * projection.mat[0][0]);
                const float z = (1 - 2 * io.MousePos.y / size.y) / projection.mat[1][1];
                preview->MoveTarget(Vector3(x * elevation, 0, z * elevation));
                targetPosition = preview->TargetPosition();
            }
        }
        else
        {
            if (ImGui::IsItemActive())
            {
                angle += io.MouseDelta.x * .01f;
            }
            if (ImGui::IsItemHovered())
            {
                distance = std::clamp(distance - io.MouseWheel, 2.f, 30.f);
            }
            const Vector3 at = body.GetPosition() + Vector3(0, height, 0);
            view = Matrix4::CreateLookAt(at + Vector3(std::sin(angle) * distance, 3, std::cos(angle) * distance),
                                         at, Vector3::UnitY);
        }
        app.GetCameraManager()->SetManualView(view);
        Guides world{view, projection, size, ImGui::GetWindowDrawList()};
        if (showGrid)
        {
            world.Grid(48);
        }
        if (showAxes)
        {
            world.Axes();
        }
        if (preview->HasTarget())
        {
            const auto target = preview->TargetPosition();
            constexpr auto color = IM_COL32(255, 136, 210, 255);
            world.Line(target - Vector3::UnitX, target + Vector3::UnitX, color);
            world.Line(target - Vector3::UnitZ, target + Vector3::UnitZ, color);
            world.Line(target, target + Vector3(0, 3.5f, 0), color);
        }
        if (body.IsDespawned())
        {
            return;
        }
        // 本体のローカル座標で作った判定と視野を、移動・回転後の位置に重ねる。
        Guides local{body.GetWorldTransform() * view, projection, size, world.draw};
        local.Line(Vector3::Zero, Vector3(0, 0, 2), VisionColor);
        DrawGuides(local, testTop);
    }

    void DrawGuides(const Guides& guides, bool overhead)
    {
        const auto& c = character;
        if (markers.visible)
        {
            for (size_t i = 0; i < c.markers.size(); ++i)
            {
                guides.Marker(c.markers[i], i == markers.selected);
            }
        }
        if (showSensor)
        {
            guides.Sensor(c, overhead);
        }
        if (showBody)
        {
            guides.Box(ColliderBounds(meshBounds, c.scale, c.body), BodyColor);
        }
        if (showAttack && c.combat)
        {
            if (runtimeTest)
            {
                guides.Range(runtimeTest->AttackRange());
            }
            const bool inactive = runtimeTest && !runtimeTest->Body().IsAttackColliderActive();
            const auto color = inactive ? IM_COL32(255, 112, 86, 100) : AttackColor;
            guides.Box(ColliderBounds(meshBounds, c.scale, c.combat->attack), color);
        }
    }

    void OpenControls()
    {
        controls = gear::RegisterStudioPanel(*gear::ImGuiSystem::Get(app), "ToyKit Character Designer",
            [this] { DrawControls(); }, [this] { controls.reset(); });
    }

    float PanelWidth(float width) const
    {
        if (behaviorScreen && !behaviorWindow && !runtimeTest)
        {
            return std::min(1050.f, width * .84f);
        }
        return std::min(480.f, width * .46f);
    }

    void GameSelector()
    {
        bool confirm = false;
        if (ImGui::BeginCombo("Game", Utf8(project.game.filename()).c_str()))
        {
            if (ImGui::IsWindowAppearing())
            {
                games = FindGames();
            }
            for (const auto& game : games)
            {
                const bool current = game.filename() == project.game.filename();
                if (!ImGui::Selectable(Utf8(game.filename()).c_str(), current) || current)
                {
                    continue;
                }
                if (designer.Dirty() || (skin->GetMesh() && savedCharacter != character))
                {
                    selectedGame = game;
                    confirm = true;
                }
                else
                {
                    nextGame = game;
                }
            }
            ImGui::EndCombo();
        }
        if (confirm)
        {
            ImGui::OpenPopup("Change game");
        }
        if (ImGui::BeginPopupModal("Change game", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted("ゲームを切り替えると未保存の変更は破棄されます。");
            if (ImGui::Button("続ける"))
            {
                nextGame = selectedGame;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("キャンセル"))
            {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }

    // キャラクターのプレビューと定義編集を同じ画面から操作し、選択に応じて編集項目を切り替える。
    void DrawControls()
    {
        // 別ウィンドウでは共通エディタがツールバー下の描画領域を指定する。
        if (!gear::ImGuiSystem::Get(app)->HasEditorWindow())
        {
            const auto size = ImGui::GetIO().DisplaySize;
            const float w = PanelWidth(size.x);
            ImGui::SetNextWindowPos({size.x - w, 0});
            ImGui::SetNextWindowSize({w, size.y});
        }
        constexpr auto flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
        if (ImGui::Begin("Character Designer controls", nullptr, flags))
        {
            UnsavedStatus();
            if (runtimeTest || (behaviorScreen && !behaviorWindow))
            {
                if (behaviorWindow)
                {
                    ImGui::TextWrapped("プレビューの操作は Behavior Designer で行います。");
                    if (ImGui::Button("Show Behavior Designer"))
                    {
                        OpenBehavior();
                    }
                }
                else
                {
                    DrawBehavior();
                }
                ImGui::End();
                return;
            }
            if (behaviorWindow)
            {
                ImGui::TextWrapped("対象の変更やキャラクターの保存は Behavior Designer を閉じてから行えます。");
            }
            else
            {
                if (!selection.valid())
                {
                    GameSelector();
                }
                if (!Files())
                {
                    ImGui::End();
                    return;
                }
            }
            const bool canTest = character.role != CharacterRole::None;
            const auto clipIssue = ClipIssue();
            if (!index.Id(character).empty())
            {
                const char* label = behaviorWindow ? "Show Behavior Designer" :
                    designer.Dirty() ? "Behavior Designer *" : "Behavior Designer";
                if (ImGui::Button(label))
                {
                    OpenBehavior();
                }
                BehaviorTip("現在のステートマシンを開きます。C++ 定義では構造は閲覧専用です。");
                ImGui::SameLine();
                std::string blocked;
                if (newPreset || !index.definitions.contains(index.Id(character)))
                {
                    blocked = "保存済みグラフを選択してください。";
                }
                else
                {
                    try
                    {
                        const auto registry = rt::CharacterRegistry::ForProject(project.game, character);
                        blocked = registry.UnlinkedDependency(index.Effective(character));
                    }
                    catch (const std::exception& e)
                    {
                        blocked = e.what();
                    }
                }
                ImGui::BeginDisabled(!canTest || behaviorScreen || !blocked.empty() || !clipIssue.empty());
                if (ImGui::Button("Test Character"))
                {
                    StartRuntime(character, index.Effective(character));
                }
                BehaviorTip(behaviorScreen ? "Behavior Designer を閉じてください。" : !blocked.empty() ? blocked.c_str() :
                    "保存済みのグラフとキャラクター専用の設定で試します。");
                ImGui::EndDisabled();
                const auto labelTarget = targetFile.empty() ? std::string("Current") : Utf8(targetFile.stem());
                if (ImGui::BeginCombo("Test target", labelTarget.c_str()))
                {
                    if (ImGui::Selectable("Current", targetFile.empty()))
                    {
                        targetFile.clear();
                    }
                    for (const auto& entry : entries)
                    {
                        if (ImGui::Selectable(entry.label.c_str(), entry.file == targetFile))
                        {
                            targetFile = entry.file;
                        }
                    }
                    ImGui::EndCombo();
                }
                if (!blocked.empty())
                {
                    ImGui::TextWrapped("%s", blocked.c_str());
                }
                for (const auto& issue : index.issues)
                {
                    ImGui::TextWrapped("%s", issue.c_str());
                }
            }
            if (skin->GetMesh() && !clipIssue.empty())
            {
                ImGui::TextWrapped("%s", clipIssue.c_str());
            }
            if (!canTest)
            {
                ImGui::TextWrapped("動作テストには Character で Role を選んでください。");
            }
            if (!error.empty())
            {
                ImGui::TextWrapped("%s", error.c_str());
            }
            else if (!status.empty())
            {
                ImGui::TextWrapped("%s", status.c_str());
            }
            if (skin->GetMesh() && !ValidId(character.id))
            {
                ImGui::TextWrapped("ID は半角英字で始め、半角英数字と _ のみを使ってください。_ は連続して使えません。");
            }
            ImGui::SeparatorText(character.id.empty() ? "Character" : character.id.c_str());
            GuideControls();
            if (ImGui::BeginTabBar("Settings", ImGuiTabBarFlags_FittingPolicyScroll))
            {
                auto tab = [&](const char* title, auto method)
                {
                    if (!ImGui::BeginTabItem(title))
                    {
                        return;
                    }
                    if (method == &Workspace::Markers && !markersTabActive)
                    {
                        markers.visible = true;
                    }
                    markersTabActive = method == &Workspace::Markers;
                    if (ImGui::BeginChild(title, {0, 0}) && (skin->GetMesh() || method == &Workspace::Inspector))
                    {
                        (this->*method)();
                    }
                    ImGui::EndChild();
                    ImGui::EndTabItem();
                };
                tab("Character", &Workspace::Inspector);
                tab("Attributes", &Workspace::Attributes);
                tab("Appearance", &Workspace::Appearance);
                tab("Animation", &Workspace::Animations);
                tab("Markers", &Workspace::Markers);
                tab("Collider", &Workspace::Colliders);
                tab("Sensor", &Workspace::Sensor);
                ImGui::EndTabBar();
            }
        }
        ImGui::End();
    }

    void Viewport(const ImVec2& size, float width)
    {
        const auto& io = ImGui::GetIO();
        const auto& c = character;
        skin->SetToonRender(c.appearance.toon);
        skin->SetContourFactor(c.appearance.contour);
        skin->SetLocalScale(c.scale);
        skin->SetYawOffset(Math::ToRadians(c.yaw));
        // 統合表示は投影中心だけを左へ移す。ガイドも同じ投影行列を使う。
        auto projection = app.GetRenderer()->GetProjectionMatrix();
        projection.mat[2][0] = -width / size.x;
        app.GetRenderer()->SetProjectionMatrix(projection);
        if (runtimeTest)
        {
            TestViewport(size, width, projection, runtimeTest.get(), runtimeTest->Machine().Current());
            return;
        }
        Matrix4 view;
        if (top)
        {
            ImGui::TextUnformatted("上面図（前方は +Z 方向）");
            // サイドパネルを除いた表示領域に、全方位の近距離判定も含めて収める。
            const float r = NearRadius(c);
            const float extent = std::max(r, c.vision.distance * std::sin(Math::ToRadians(c.vision.fov * .5f)));
            const float dx = extent * projection.mat[0][0] * size.x / (size.x - width);
            const float dy = (c.vision.distance + r) * .5f * projection.mat[1][1];
            const Vector3 target(0, 0, (c.vision.distance - r) * .5f);
            const float above = std::max(meshBounds.max.y * c.scale + 2, 1.2f * std::max(dx, dy));
            view = Matrix4::CreateLookAt(target + Vector3(0, above, 0), target, Vector3::UnitZ);
        }
        else
        {
            ImGui::TextUnformatted("ドラッグで回転 / ホイールでズーム");
            const auto area = ImGui::GetContentRegionAvail();
            ImGui::InvisibleButton("Orbit", {std::max(area.x, 1.f), std::max(area.y, 1.f)});
            if (ImGui::IsItemActive())
            {
                angle += io.MouseDelta.x * .01f;
            }
            if (ImGui::IsItemHovered())
            {
                distance = std::clamp(distance - io.MouseWheel, 2.f, 30.f);
            }
            const Vector3 at(0, height, 0);
            const Vector3 eye = at + Vector3(std::sin(angle) * distance, 0.5f, std::cos(angle) * distance);
            view = Matrix4::CreateLookAt(eye, at, Vector3::UnitY);
        }
        app.GetCameraManager()->SetManualView(view);
        if (!skin->GetMesh())
        {
            return;
        }
        Guides guides{view, projection, size, ImGui::GetWindowDrawList()};
        if (showGrid)
        {
            guides.Grid(top ? c.vision.distance : distance);
        }
        if (showAxes)
        {
            guides.Axes();
        }
        lightPanel.DrawGuides(guides, c.appearance.lights);
        DrawGuides(guides, top);
    }

    void Draw()
    {
        if (gear::ImGuiSystem::Get(app)->IsEditorHidden())
        {
            return;
        }
        const auto size = ImGui::GetIO().DisplaySize;
        if (size.x <= 0 || size.y <= 0)
        {
            return;
        }
        const float width = controls && !gear::ImGuiSystem::Get(app)->HasEditorWindow() ? PanelWidth(size.x) : 0;
        constexpr auto flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground;
        ImGui::SetNextWindowPos({0, 0});
        ImGui::SetNextWindowSize({size.x - width, size.y});
        if (ImGui::Begin("Viewport", nullptr, flags))
        {
            if (!controls && ImGui::Button("Controls (F10)"))
            {
                OpenControls();
            }
            Viewport(size, width);
        }
        ImGui::End();
    }
};

CharacterDesigner::CharacterDesigner() = default;

CharacterDesigner::~CharacterDesigner() = default;

void CharacterDesigner::Open(const fs::path& game)
{
    const Project project{game};
    std::error_code ec;
    if (!project.Paths().EnsureDirectories(ec))
    {
        mGameList->error = "KitGear フォルダを準備できません。 " + ec.message();
        ShowGameList();
        return;
    }
    mGameList->error.clear();
    project.Mount(*GetAssetManager());
    mWorkspace = std::make_unique<Workspace>(*this, project);
}

void CharacterDesigner::ShowGameList()
{
    mGameList->panel = gear::ImGuiSystem::Get(*this)->RegisterPanel([this]
    {
        ImGui::SetNextWindowPos({24, 24}, ImGuiCond_Appearing);
        if (ImGui::Begin("Select game", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            if (!mGameList->error.empty())
            {
                ImGui::TextWrapped("%s", mGameList->error.c_str());
            }
            if (mGameList->games.empty())
            {
                ImGui::TextUnformatted("Game または Sandbox の作品内に KitGear を作成して Refresh を押してください。");
            }
            for (const auto& game : mGameList->games)
            {
                if (ImGui::Button(Utf8(game.filename()).c_str(), {240, 0}))
                {
                    mGameList->selected = game;
                }
            }
            if (ImGui::Button("Refresh"))
            {
                mGameList->games = FindGames();
            }
        }
        ImGui::End();
    });
}

void CharacterDesigner::InitGame()
{
    // ゲーム側にフォント設定がなくてもランチャーと同じ日本語フォントを使う。
    GetRenderer()->SetClearColor(Vector3(0.085f, 0.105f, 0.14f));
    auto lights = GetRenderer()->GetLightingManager();
    lights->SetAmbientColor(Vector3(0.55f, 0.56f, 0.6f));
    lights->SetDirectionalLight({
        .Position = Vector3{-4, 8, 5},
        .DiffuseColor = Vector3{0.65f, 0.62f, 0.58f},
        .SpecColor = Vector3{0.18f, 0.18f, 0.18f},
    });
    // テスト中もゲームと同じ接地・重力処理を通すための水平な床。
    const Vector3 a(-60, 0, -60), b(-60, 0, 60), c(60, 0, 60), d(60, 0, -60);
    GetPhysWorld()->Terrain().SetPolygons({{a, b, c}, {a, c, d}});
    mGameList = std::make_unique<GameList>();
    mGameList->games = FindGames();
    // 1つだけならすぐに開く。
    auto& launch = toy::launcher::AssetLaunch::Current();
    if (!launch.game.empty())
    {
        Open(launch.game);
        launch = {};
    }
    else if (mGameList->games.size() == 1)
    {
        Open(mGameList->games.front());
    }
    else
    {
        ShowGameList();
    }
}

toy::SimulationMode CharacterDesigner::GetSimulationMode() const
{
    if (mWorkspace && mWorkspace->runtimeTest)
    {
        return mWorkspace->runtimeTest->Mode();
    }
    return toy::SimulationMode::Running;
}

void CharacterDesigner::ProcessInput(const toy::InputState& input)
{
    if (!mWorkspace || !mWorkspace->runtimeTest)
    {
        return;
    }
    if (SDL_GetKeyboardFocus() != GetSDLWindow() || gear::ImGuiSystem::Get(*this)->WantsKeyboard())
    {
        return;
    }
    if (mWorkspace->runtimeTest)
    {
        mWorkspace->runtimeTest->ProcessInput(input);
    }
}

void CharacterDesigner::UpdateGame(float deltaTime)
{
    // パネルの登録を変えるので、選択の反映は描画の外で行う。
    if (!mGameList->selected.empty())
    {
        const auto game = mGameList->selected;
        mGameList->selected.clear();
        mGameList->panel = {};
        Open(game);
    }
    else if (mWorkspace && !mWorkspace->nextGame.empty())
    {
        const auto game = mWorkspace->nextGame;
        GetRenderer()->WaitIdle();
        mWorkspace->skin->GetOwner()->DestroyActor();
        mWorkspace->appearance.RemoveActors();
        mWorkspace.reset();
        GetAssetManager()->UnloadData(toy::Mount::Assets);
        GetAssetManager()->UnloadData(toy::kit::GearPaths::Root);
        Open(game);
    }
    if (!mWorkspace)
    {
        return;
    }
    studio::UpdateControlsShortcut(*this, mWorkspace->controls, [this] { mWorkspace->OpenControls(); });
    mWorkspace->appearance.Update(mWorkspace->character, !mWorkspace->runtimeTest && mWorkspace->skin->GetMesh(),
                                   mWorkspace->index.status);
    if (mWorkspace->runtimeTest)
    {
        mWorkspace->runtimeTest->Update(deltaTime);
    }
}

void CharacterDesigner::ShutdownGame()
{
    mGameList.reset();
    mWorkspace.reset();
}

} // namespace character_designer
