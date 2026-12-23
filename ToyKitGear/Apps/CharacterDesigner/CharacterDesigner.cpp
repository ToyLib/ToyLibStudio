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
#include "GearUI/Text.h"

using toy::kit::gear::Label;
using toy::kit::gear::Tr;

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
            ImGui::SeparatorText(Tr("Runtime Preview"));
            if (ImGui::Button(behaviorScreen ? Label("Stop") : Label("Stop test")))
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
            error = Tr("Save the character first to create its own graph.");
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
            error = Tr("Cannot load the character. ") + path;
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
        ImGui::DragFloat3(Label("Offset"), collider.offset.data(), .01f, -20, 20, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("%s", Tr("Offsets the collider box (X, Y, Z).\nIn model units; it follows the character's Scale."));
        ImGui::DragFloat3(Label("Scale"), collider.scale.data(), .01f, .01f, 10, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("%s", Tr("Multiplies the box derived from the model size (X: width, Y: height, Z: depth)."));
        if (ImGui::SmallButton(Label("Revert collider")))
        {
            collider = defaults;
        }
        ImGui::SetItemTooltip("%s", Tr("Restores the values from the last load, model selection or save."));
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
            throw std::runtime_error(Tr("The file name and ID do not match."));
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
        ImGui::TextColored({1, .8f, .35f, 1}, "%s", !savedCharacter ? Tr("Unsaved character") :
            structure ? Tr("Unsaved: behavior structure changed") : Tr("Unsaved: character settings"));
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
            throw std::runtime_error(Tr("Select an animated model."));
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
            status = Tr("Some clips have no match. Common settings and added keys were set to 0, and Player settings to Default. Check the Animation tab.") + missing;
        }
        if (removedRoot)
        {
            status += Tr(" Root motion correction was removed because the new model has no root bone of that name.");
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
        if (ImGui::Selectable(Label("Browse...")))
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
                ImGui::TextDisabled("%s", Tr("Select a model."));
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
        const auto label = opened.empty() ? std::string(Tr("New character")) : Utf8(opened.stem());
        if (ImGui::BeginCombo(Tr("Editing"), label.c_str()))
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
        if (gear::editor::FileButton(Label("New"), gear::editor::Action::First))
        {
            ImGui::OpenPopup(Label("New model"));
        }
        BehaviorTip(Tr("Choose a model to create a character with its own state machine."));
        ModelPopup("New model", false, [&](const fs::path& path) {
            pending.clear();
            pendingModel = path;
            change = true;
        });
        const bool validMarkers = MarkerPanel::Valid(character.markers);
        const auto clips = ClipIssue();
        const char* reason = !clips.empty() ? clips.c_str() :
            !validMarkers ? Tr("Check the marker IDs and positions.") :
            designer.Dirty() ? Tr("Save or discard the Behavior Designer draft.") : nullptr;
        ImGui::BeginDisabled(reason != nullptr);
        ImGui::BeginDisabled(!ValidId(character.id));
        if (gear::editor::FileButton(Label("Save"), gear::editor::Action::NextSave))
        {
            saveAs = false;
            saveId = character.id;
            ImGui::OpenPopup(Label("Save character"));
        }
        BehaviorTip(reason ? reason : !ValidId(character.id) ? Tr("Enter an ID that starts with a letter.") :
                    Tr("Saves the character. Save behavior drafts in Behavior Designer."));
        ImGui::EndDisabled();
        if (gear::editor::FileButton(Label("Save As...")))
        {
            saveAs = true;
            saveId.clear();
            ImGui::OpenPopup(Label("Save character"));
        }
        BehaviorTip(reason ? reason : Tr("Saves under a new ID. Overrides for a C++ definition stay with the original ID."));
        ImGui::EndDisabled();
        if (gear::editor::FileButton(Label("Refresh")))
        {
            error.clear();
            Refresh();
        }
        BehaviorTip(Tr("Reloads the character and state machine lists from disk."));
        if (designer.Dirty())
        {
            ImGui::TextWrapped("%s", Tr("Save or discard the draft in Behavior Designer."));
        }
        if (!validMarkers)
        {
            ImGui::TextColored({1, .55f, .3f, 1}, "%s", Tr("Check marker IDs (empty or duplicate) and positions."));
        }
        if (change)
        {
            if (designer.Dirty() || (skin->GetMesh() && savedCharacter != character))
            {
                ImGui::OpenPopup(Label("Unsaved changes"));
            }
            else
            {
                SwitchCharacter();
            }
        }
        if (ImGui::BeginPopupModal(Label("Unsaved changes"), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted(Tr("Discard unsaved changes and switch?"));
            if (ImGui::Button(Label("Discard")))
            {
                ImGui::CloseCurrentPopup();
                SwitchCharacter();
            }
            ImGui::SameLine();
            if (ImGui::Button(Label("Cancel")))
            {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }

        if (ImGui::BeginPopupModal(Label("Save character"), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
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
                ImGui::TextUnformatted(Tr("Enter a valid ID that starts with a letter."));
            }
            else
            {
                ImGui::Text(Tr("Saves %s.json."), saveId.c_str());
            }
            if (index.assignments.contains(saveId))
            {
                ImGui::TextWrapped("%s", Tr("The state machine for this ID is fixed by AssignTo in C++."));
            }
            else if (!newPreset && index.nativeOnly.contains(index.Id(character)))
            {
                ImGui::TextWrapped("%s", Tr("Uses the C++ original. Saving under another ID does not carry over the overrides."));
            }
            else if (!index.Id(character).empty() && (newPreset || saveAs || opened.empty()))
            {
                ImGui::TextWrapped("%s", Tr("Creates its own state graph and copies the game's Lua."));
            }
            if (ec)
            {
                ImGui::TextUnformatted(Tr("Cannot check the destination."));
            }
            else if (duplicate || (saveAs && exists))
            {
                ImGui::TextUnformatted(Tr("This ID exists. Choose another."));
            }
            else if (exists)
            {
                ImGui::TextUnformatted(Tr("The original is backed up before overwriting."));
            }
            ImGui::BeginDisabled(!valid || bool(ec) || duplicate || (saveAs && exists));
            if (ImGui::Button(exists && !saveAs ? Label("Overwrite") : Label("Save")))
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
                        throw std::runtime_error(Tr("The character was changed outside the editor. Reload it."));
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
                    status = Tr("Saved. ") + Utf8(file);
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
            if (ImGui::Button(Label("Cancel")))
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
        ImGui::TextWrapped(Tr("Model  %s"), c.model.c_str());
        ImGui::BeginDisabled(behaviorScreen);
        if (ImGui::Button(Label("Open Model...")))
        {
            ImGui::OpenPopup(Label("Replace model"));
        }
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("%s", Tr("Replaces only the model. Name and stats are kept,\nand clips are matched by name."));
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
            ImGui::TextWrapped("%s", Tr("Use New to pick an animated model in the models folder."));
            return;
        }
        ImGui::BeginDisabled(behaviorScreen || designer.Dirty() || (!opened.empty() && index.assignments.contains(c.id)));
        ImGui::InputText("ID", &c.id);
        ImGui::EndDisabled();
        BehaviorTip(index.assignments.contains(c.id) ? Tr("ID used by C++ assignments. Use Save As to make another character.") :
            Tr("Identifier used as the file name. Start with a letter; use letters, digits and _."));
        ImGui::InputText(Label("Name"), &c.name);
        ImGui::SetItemTooltip("%s", Tr("Name shown on the name board."));
        using namespace toy::kit::character;
        if (ImGui::BeginCombo(Label("Role"), RoleNames[static_cast<int>(c.role)]))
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
        BehaviorTip(Tr("The role determines the available actions and presets."));
        const auto requirement = CombatRequirementFor(c.role);
        ImGui::BeginDisabled(requirement != toy::kit::CombatRequirement::Optional);
        bool melee = c.combat.has_value();
        if (ImGui::Checkbox(Label("Melee attack"), &melee))
        {
            parameters::SetMelee(c, melee);
        }
        ImGui::EndDisabled();
        BehaviorTip(requirement == toy::kit::CombatRequirement::Required ? Tr("This role requires a melee attack.") :
                    requirement == toy::kit::CombatRequirement::Forbidden ? Tr("This role cannot use a melee attack.") :
                    Tr("Turning it off removes the attack collider, hit parameters and knockback. Other parameters are kept."));
        if (c.UsesAgentMovement())
        {
            ImGui::TextDisabled("%s", Tr("Movement: Agent"));
            ImGui::DragFloat(Label("Turn speed"), &c.turnSpeedDegPerSec, 1.f, 0.f, FLT_MAX, "%.1f deg/s", ImGuiSliderFlags_AlwaysClamp);
            BehaviorTip(Tr("Turns as movement actions direct. At 720 deg/s it reverses in 0.25 s. 0 turns instantly."));
            ImGui::BeginDisabled(c.turnSpeedDegPerSec == toy::kit::DefaultTurnSpeedDegPerSec);
            if (ImGui::SmallButton(Label("Reset turn speed")))
            {
                c.turnSpeedDegPerSec = toy::kit::DefaultTurnSpeedDegPerSec;
            }
            ImGui::EndDisabled();
        }
        else if (IsPlayer())
        {
            ImGui::TextDisabled("%s", Tr("Movement: Player input"));
        }
        ImGui::Checkbox(Label("Align to ground"), &c.enableGroundPose);
        ImGui::SetItemTooltip("%s", Tr("On tilts the body with slopes. Off stays upright."));
        ImGui::SliderFloat(Label("Scale"), &c.scale, 0.1f, 6, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("%s", Tr("Scale of the whole character."));
        ImGui::SliderFloat(Label("Yaw"), &c.yaw, -180, 180, "%.0f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("%s", Tr("Corrects the model's facing (degrees)\nso its front matches the moving direction."));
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
        ImGui::SeparatorText(Tr("Collider   /   X Y Z"));
        if (!skin->GetMesh())
        {
            return;
        }
        ColliderEditor(Label("Body"), Tr("Body collider."), c.body, defaults.body);
        if (c.combat)
        {
            ColliderEditor(Label("Attack"), Tr("Area the attack hits. Active only during the attack motion."), c.combat->attack, defaults.combat.value_or(toy::kit::CombatDesc{}).attack);
        }
    }

    void Sensor()
    {
        auto& c = character;
        ImGui::SeparatorText(Tr("Vision"));
        ImGui::SliderFloat(Label("FOV"), &c.vision.fov, 1, 180, "%.0f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("%s", Tr("Field of view in front (degrees)."));
        ImGui::SliderFloat(Label("Distance"), &c.vision.distance, 1, 50, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("%s", Tr("Maximum sight distance."));
        ImGui::SliderFloat(Label("Near distance"), &c.vision.nearDistance, 0, 50, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("%s", Tr("Within this range, targets behind are detected too (yellow circle).\n0 disables it. The radius is capped at Distance."));
        ImGui::Checkbox(Label("Require LOS"), &c.vision.requireLOS);
        ImGui::SetItemTooltip("%s", Tr("On ignores targets hidden by walls or ground, even nearby.\nThe guide does not account for obstacles."));
    }

    std::string ClipIssue() const
    {
        const auto mesh = skin->GetMesh();
        if (auto issue = lightPanel.Issue(character.appearance.lights); !issue.empty()) return issue;
        return mesh ? MotionIssue(character, mesh->GetAnimationClips().size()) : Tr("Select a model first.");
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
        const auto label = index.Id(c) + (index.nativeOnly.contains(index.Id(c)) ? " [C++]" : Tr(" [Designer]"));
        ImGui::BeginDisabled(assigned || behaviorScreen || designer.Dirty());
        if (ImGui::BeginCombo(Label("State Machine"), newPreset && !assigned ? Tr("New from preset") : label.c_str()))
        {
            if (opened.empty() && ImGui::Selectable(Label("New from preset"), newPreset != nullptr))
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
        BehaviorTip(assigned ? Tr("Assigned to this ID by AssignTo in C++. Change it in the game's RegisterStates.") :
            behaviorScreen || designer.Dirty() ? Tr("Save or discard the Behavior Designer edits and close the window.") :
            Tr("C++ has a fixed structure; Designer lets you edit it. Saving the character confirms the assignment."));
        ImGui::EndDisabled();
        if (assigned)
        {
            ImGui::TextDisabled("%s", Tr("C++  /  fixed assignment"));
            BehaviorTip(Tr("Set by AssignTo. Behaviors and parameters can be tuned in Behavior Designer."));
        }
        if (newPreset && !assigned)
        {
            MachinePicker(c, newPreset);
            ImGui::TextWrapped("%s", Tr("Its own graph is created when the character is saved."));
            return;
        }
        if (!index.nativeOnly.contains(index.Id(c)) && std::ranges::any_of(index.users[c.stateGraph], [&](const auto& id) { return id != c.id; }))
        {
            ImGui::TextWrapped("%s", Tr("Another character uses this graph, so it and its Lua are copied on save."));
        }
        if (!index.definitions.contains(index.Id(c)))
        {
            ImGui::TextWrapped(Tr("Missing: %s"), index.Id(c).c_str());
            return;
        }
        const auto& d = index.Effective(c);
        if (ImGui::Button(Label("Open Behavior Designer")))
        {
            OpenBehavior();
        }
        BehaviorTip(index.nativeOnly.contains(index.Id(c)) ? Tr("View the C++ state structure and edit this character's overrides.") :
            Tr("Edit states, transitions and behaviors."));
        const auto users = registry.CollectActionUsers(d);
        ImGui::SeparatorText(Tr("Actions"));
        if (designer.Dirty())
        {
            ImGui::TextDisabled("%s", Tr("Showing the saved behavior."));
        }
        if (registry.offline)
        {
            ImGui::TextWrapped("%s", Tr("Action Lab and single tries are unavailable because the game is not linked."));
        }
        ImGui::BeginDisabled(behaviorScreen || registry.offline);
        if (ImGui::Button(Label("Action Lab")))
        {
            StartRuntime(c, d, {}, true);
        }
        BehaviorTip(registry.offline ? Tr("The game's C++ code is not linked. Try in a linked Studio.") :
                    behaviorScreen ? Tr("Close Behavior Designer first.") : Tr("Test action conflicts and interrupts one by one."));
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextDisabled("%s", Tr("Duration and conflict test"));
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
            if (ImGui::SmallButton(Label("Try")))
            {
                StartRuntime(c, d, id);
            }
            BehaviorTip(behaviorScreen ? Tr("Close Behavior Designer first.") :
                        registry.offline ? Tr("The game code is not linked.") : !known ? Tr("Unregistered action.") :
                        !allowed ? Tr("Player only.") : !available ? Tr("Needs actor or scene code, so it cannot run alone.") :
                        id == "ToyKit.SetLight" ? Tr("Toggles the first light from its initial state.") :
                        Tr("Tries only this action. If used in several states, the first state's settings apply."));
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
                ImGui::TextDisabled("%s", Tr("Unregistered"));
            }
            else if (!allowed)
            {
                ImGui::TextDisabled("%s", Tr("Player only"));
            }
            else if (!available && !registry.offline)
            {
                ImGui::TextWrapped(Tr("Cannot try alone. Required code:  %s"),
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
        parameters::Integers(Label("Integer parameters"), character.parameters, parameterName);
        if (character.role != CharacterRole::None)
        {
            if (IsPlayer())
            {
                parameters::Player(character);
            }
            if (character.combat)
            {
                parameters::Knockback(character.combat->knockback);
                parameters::Integers(Label("Hit parameters"), character.combat->hitParameters, hitParameterName);
            }
            ImGui::TextWrapped("%s", Tr("Tune targeting and behavior in Behavior Designer under Agent and State parameters."));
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
        toggle(Label("Body"), showBody, BodyColor);
        if (character.combat)
        {
            ImGui::SameLine();
            toggle(Label("Attack"), showAttack, AttackColor);
        }
        ImGui::SameLine();
        toggle(Label("Sensor"), showSensor, VisionColor);
        if (!runtimeTest)
        {
            ImGui::SameLine();
            if (ImGui::Checkbox(Label("Top view"), &top) && top)
            {
                showSensor = true;
            }
        }
        ImGui::Checkbox(Label("Grid"), &showGrid);
        ImGui::SameLine();
        ImGui::Checkbox(Label("Axes"), &showAxes);
        ImGui::SameLine();
        toggle(Label("Markers"), markers.visible, IM_COL32(255, 210, 65, 255));
        if (showSensor)
        {
            ImGui::SameLine();
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(NearColor), Tr("Near  %.1f"), NearRadius(character));
        }
        if (!runtimeTest && ImGui::TreeNode(Label("Camera")))
        {
            ImGui::BeginDisabled(top);
            ImGui::SliderFloat(Label("Height"), &height, -2, 8, "%.1f");
            ImGui::SliderFloat(Label("Zoom"), &distance, 2, 30, "%.1f", ImGuiSliderFlags_AlwaysClamp);
            if (ImGui::Button(Label("Reset view")))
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
            return std::to_string(i) + "   " + (size_t(i) < clips.size() ? clips[i].mName : Tr("Invalid clip"));
        };
        auto preview = [&](int index, bool once)
        {
            if (size_t(index) >= clips.size())
            {
                error = Tr("Outside the model's clip range. Check the assignment.");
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
        ImGui::Text(Tr("Preview   %s"), label(clip).c_str());
        if (player->IsFinished() && !player->IsLooping())
        {
            if (ImGui::Button(Label("Replay")))
            {
                preview(clip, true);
            }
        }
        else if (ImGui::Button(player->IsPaused() ? Label("Play") : Label("Pause")))
        {
            player->IsPaused() ? player->Resume() : player->Pause();
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-50);
        ImGui::SliderFloat(Label("Rate"), &rate, .1f, 2, "%.1fx", ImGuiSliderFlags_AlwaysClamp);
        player->SetSpeed(rate);

        if (ImGui::BeginCombo(Label("Browse clips"), label(clip).c_str()))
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
        ImGui::SeparatorText(Tr("Action assignments"));
        if (ImGui::Button(Label("Revert assignments")))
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
        ImGui::InputTextWithHint("##motionKey", Tr("Motion key"), &newMotionKey);
        BehaviorTip(Tr("Enter a key starting with a letter. Registers the clip selected in Browse clips."));
        ImGui::SameLine();
        const bool validKey = toy::kit::character::ValidCustomMotionKey(newMotionKey) && !custom.contains(newMotionKey);
        ImGui::BeginDisabled(!validKey || size_t(clip) >= clips.size());
        if (ImGui::Button(Label("Add key")))
        {
            custom.emplace(newMotionKey, clip);
            newMotionKey.clear();
        }
        ImGui::EndDisabled();
        if (!newMotionKey.empty() && !validKey)
            ImGui::TextWrapped("%s", Tr("The key is used, reserved or invalid."));
        if (!ImGui::BeginTable("Motion clips", 3, ImGuiTableFlags_RowBg))
        {
            return;
        }
        ImGui::TableSetupColumn(Label("Action"), ImGuiTableColumnFlags_WidthFixed, 112);
        ImGui::TableSetupColumn(Label("Clip"), ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn(Label("Preview"), ImGuiTableColumnFlags_WidthFixed, 58);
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
            const auto title = (inherited ? Tr("Default   ") : "") + label(index);
            if (ImGui::BeginCombo("##clip", title.c_str()))
            {
                if (setting && ImGui::Selectable(Label("Default"), inherited) && !inherited)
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
            if (ImGui::Button(binding.once ? Label("Once") : Label("Loop"), {-1, 0}))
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
            ImGui::TextDisabled("%s", Tr("Common"));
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
            if (toy::kit::gear::editor::DangerButton(Label("Remove"), {}, true)) removed = key;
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
            ImGui::TextWrapped("%s", Tr("Jump and Idle are the same. Check the jump clip."));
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
        ImGui::Text("%s   /   %s", label.c_str(), testTop ? Tr("Click to move the target") : Tr("Drag to orbit"));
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
        if (ImGui::BeginCombo(Label("Game"), Utf8(project.game.filename()).c_str()))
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
            ImGui::OpenPopup(Label("Change game"));
        }
        if (ImGui::BeginPopupModal(Label("Change game"), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted(Tr("Switching games discards unsaved changes."));
            if (ImGui::Button(Tr("Continue")))
            {
                nextGame = selectedGame;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button(Tr("Cancel")))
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
        if (ImGui::Begin(Label("Character Designer controls"), nullptr, flags))
        {
            UnsavedStatus();
            if (runtimeTest || (behaviorScreen && !behaviorWindow))
            {
                if (behaviorWindow)
                {
                    ImGui::TextWrapped("%s", Tr("Control the preview from Behavior Designer."));
                    if (ImGui::Button(Label("Show Behavior Designer")))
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
                ImGui::TextWrapped("%s", Tr("Close Behavior Designer to switch targets or save the character."));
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
                    designer.Dirty() ? Tr("Behavior Designer *") : Tr("Behavior Designer");
                if (ImGui::Button(label))
                {
                    OpenBehavior();
                }
                BehaviorTip(Tr("Opens the current state machine. C++ structures are read-only."));
                ImGui::SameLine();
                std::string blocked;
                if (newPreset || !index.definitions.contains(index.Id(character)))
                {
                    blocked = Tr("Select a saved graph.");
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
                if (ImGui::Button(Label("Test Character")))
                {
                    StartRuntime(character, index.Effective(character));
                }
                BehaviorTip(behaviorScreen ? Tr("Close Behavior Designer.") : !blocked.empty() ? blocked.c_str() :
                    Tr("Tests with the saved graph and this character's settings."));
                ImGui::EndDisabled();
                const auto labelTarget = targetFile.empty() ? std::string(Tr("Current")) : Utf8(targetFile.stem());
                if (ImGui::BeginCombo(Label("Test target"), labelTarget.c_str()))
                {
                    if (ImGui::Selectable(Label("Current"), targetFile.empty()))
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
                ImGui::TextWrapped("%s", Tr("Choose a Role on the Character tab to run a test."));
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
                ImGui::TextWrapped("%s", Tr("IDs start with a letter and use only letters, digits and _. No consecutive _."));
            }
            ImGui::SeparatorText(character.id.empty() ? Tr("Character") : character.id.c_str());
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
                tab(Label("Character"), &Workspace::Inspector);
                tab(Label("Attributes"), &Workspace::Attributes);
                tab(Label("Appearance"), &Workspace::Appearance);
                tab(Label("Animation"), &Workspace::Animations);
                tab(Label("Markers"), &Workspace::Markers);
                tab(Label("Collider"), &Workspace::Colliders);
                tab(Label("Sensor"), &Workspace::Sensor);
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
            ImGui::TextUnformatted(Tr("Top view (forward is +Z)"));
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
            ImGui::TextUnformatted(Tr("Drag to orbit / Scroll to zoom"));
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
            if (!controls && ImGui::Button(Label("Controls (F10)")))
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
        mGameList->error = Tr("Cannot prepare the KitGear folder. ") + ec.message();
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
        if (ImGui::Begin(Label("Select game"), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            if (!mGameList->error.empty())
            {
                ImGui::TextWrapped("%s", mGameList->error.c_str());
            }
            if (mGameList->games.empty())
            {
                ImGui::TextUnformatted(Tr("Create KitGear in a Game or Sandbox project and press Refresh."));
            }
            for (const auto& game : mGameList->games)
            {
                if (ImGui::Button(Utf8(game.filename()).c_str(), {240, 0}))
                {
                    mGameList->selected = game;
                }
            }
            if (ImGui::Button(Label("Refresh")))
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
