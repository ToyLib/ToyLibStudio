#include "KitCharacter/Definition/ColliderLimits.h"
#include "KitCharacter/Combat/Health.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "GearUI/Theme.h"
#include "Camera/CameraManager.h"
#include "Common/DesignerControls.h"
#include "../Common/InteractionEditor.h"
#include "AssetDesigner/Editor.h"
#include "Project.h"
#include "SkillPanel.h"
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

struct Workspace final : studio::assets::Editor
{
    toy::Application& app;
    studio::assets::History<CharacterDesc> history;
    const Project project;
    toy::SkeletalMeshComponent* skin{};
    gear::ImGuiSystem::PanelHandle panel;
    gear::ImGuiSystem::PanelHandle controls;
    CharacterDesc defaults; // 開いた定義、またはモデルを選び直した直後の値。
    bool showGrid{true};
    bool showAxes{true};
    CharacterDesc character;
    std::optional<AppearancePanel> appearance;
    LightPanel lightPanel;
    MarkerPanel markers;
    bool markersTabActive{};
    BehaviorIndex index;
    std::unique_ptr<RuntimePreview> runtimeTest;
    // 生成失敗時だけ親の操作パネル内に同じ編集画面を表示する。
    bool behaviorScreen{};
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
    const toy::kit::StateMachineOption* newPreset{};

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
    bool testTop{true};
    float testRadius{18};
    toy::Cube meshBounds;
    bool showBody{true};
    bool showHurt{};
    bool showAttack{};
    bool showSensor{};
    bool top{};
    std::vector<CharacterEntry> entries;
    fs::path opened, targetFile, pendingModel;
    std::vector<std::string> models;
    std::optional<CharacterDesc> savedCharacter;
    parameters::SkillPanel skills;
    std::string saveId, parameterName, hitParameterName;
    bool newModel{};
    bool saveAs{};
    std::string error;
    std::string status;
    std::future<std::string> selection;
    int clip{};
    std::string newMotionKey, trialMotion;
    rt::DodgeRequest mTrialDirection{1.f, 0.f};
    rt::MoveToRequest mTrialDestination{2.f, 0.f};
    bool mRequiredMotionsOnly{};
    float rate{1};
    float angle{};
    float height{1.6f};
    float distance{8};

    Workspace(toy::Application& owner, const studio::Project& selected) : app(owner), project(selected) {}

    void Start(const studio::assets::Key& key) override
    {
        Resume();
        if (!key.logical.empty())
        {
            OpenCharacter(project.Paths().JsonSource(toy::kit::DefinitionPaths::Characters, key.logical));
        }
        if (!key.logical.empty() && File() != key.logical)
        {
            throw std::runtime_error(error);
        }
    }

    bool Dirty() const override
    {
        return designer.Dirty() || studio::assets::NeedsSave(!opened.empty(), !character.model.empty(),
            savedCharacter && *savedCharacter != character);
    }

    void ResetHistory() override { history.Reset(character); }

    fs::path File() const override
    {
        return project.Paths().Logical(opened);
    }

    void Commands() override
    {
        if (runtimeTest || behaviorScreen || !skin->GetMesh())
        {
            return;
        }
        Changes(history, character, [&](const CharacterDesc& value) {
            auto initial = defaults;
            Load(value);
            defaults = initial;
        });
    }

    void Suspend() override
    {
        CloseBehavior();
        controls.reset();
        panel.reset();
        if (appearance)
        {
            appearance->RemoveActors();
        }
        appearance.reset();
        lightPanel = {};
        if (skin)
        {
            skin->GetOwner()->DestroyActor();
        }
        skin = nullptr;
        app.GetPhysWorld()->Terrain().SetPolygons({});
    }

    void Resume() override
    {
        app.GetRenderer()->SetClearColor(Vector3(0.085f, 0.105f, 0.14f));
        auto lights = app.GetRenderer()->GetLightingManager();
        lights->SetAmbientColor(Vector3(0.55f, 0.56f, 0.6f));
        lights->SetDirectionalLight({
            .Position = Vector3{-4, 8, 5},
            .DiffuseColor = Vector3{0.65f, 0.62f, 0.58f},
            .SpecColor = Vector3{0.18f, 0.18f, 0.18f},
        });
        // テスト中もゲームと同じ接地・重力処理を通すための水平な床。
        const Vector3 a(-60, 0, -60), b(-60, 0, 60), c(60, 0, 60), d(60, 0, -60);
        app.GetPhysWorld()->Terrain().SetPolygons({{a, b, c}, {a, c, d}});
        appearance.emplace(app, project.Paths());
        skin = app.GetActorManager()->Create<toy::Actor>()->CreateComponent<toy::SkeletalMeshComponent>();
        Refresh();
        if (!character.model.empty())
        {
            auto initial = defaults;
            Load(character);
            defaults = initial;
        }
        OpenControls();
        panel = gear::ImGuiSystem::Get(app)->RegisterPanel([this] { Draw(); });
    }

    toy::SimulationMode Mode() const override
    {
        return runtimeTest ? runtimeTest->Mode() : toy::SimulationMode::Running;
    }

    void Input(const toy::InputState& input) override
    {
        if (runtimeTest && SDL_GetKeyboardFocus() == app.GetSDLWindow() && !gear::ImGuiSystem::Get(app)->WantsKeyboard())
        {
            runtimeTest->ProcessInput(input);
        }
    }

    void Tick(float dt) override
    {
        studio::UpdateControlsShortcut(app, controls, [this] { OpenControls(); });
        appearance->Update(character, !runtimeTest && skin->GetMesh(), index.status);
        if (runtimeTest)
        {
            runtimeTest->Update(dt);
        }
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

    int IdleClip() const { return character.ResolveMotions().idle; }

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
        appearance->Reload();
        skin->SetMesh(mesh);
        skin->Animation()->FixTranslation(next.appearance.rootBone);
        skin->Animation()->SetClipSpeeds(toy::kit::character::ResolveMotionSpeeds(next));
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
        using toy::kit::ColliderLimits;
        ImGui::DragFloat3(Label("Offset"), collider.offset.data(), .01f,
                          -ColliderLimits::kMaxOffset, ColliderLimits::kMaxOffset, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("%s", Tr("Offsets the collider box (X, Y, Z).\nIn model units; it follows the character's Scale."));
        ImGui::DragFloat3(Label("Scale"), collider.scale.data(), .01f,
                          ColliderLimits::MinimumScale(false), ColliderLimits::kMaxScale, "%.2f", ImGuiSliderFlags_AlwaysClamp);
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
        SDL_ShowOpenFileDialog(Selected, reply.release(), nullptr, &filter, 1, Utf8(project.Paths().Directory(toy::kit::DefinitionPaths::Models)).c_str(), false);
    }

    void Refresh()
    {
        try
        {
            index.Refresh(project.Paths(), project.CurrentEvents());
            entries = ListCharacters(project.Paths());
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
        project.Paths().RequireJsonFile(toy::kit::DefinitionPaths::Characters, file, file.stem().string());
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
        ImGui::TextColored(toy::kit::gear::theme::Warning(), "%s", !savedCharacter ? Tr("Unsaved character") :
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
        const auto path = ModelPath(project.Paths(), file);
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
            const auto old = next.motions.*binding.setting;
            if (!old && (!next.RequiresMotion(binding.id) || next.ResolveMotions().*binding.member >= 0))
            {
                continue;
            }
            int index = previousClip(old.value_or(-1));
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
            }
            next.motions.*binding.setting = std::max(index, 0);
        }
        for (auto& [key, index] : next.motions.custom)
        {
            const int match = previousClip(index);
            if (match < 0)
            {
                missing += " " + key;
            }
            index = std::max(match, 0);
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
            ChangedDocument();
            ResetHistory();
        }
        if (!missing.empty())
        {
            status = Tr("Unmatched clips were set to 0. Check the Animation tab.") + missing;
        }
        if (removedRoot)
        {
            status += Tr(" Root motion correction was removed because the new model has no root bone of that name.");
        }
    }

    void SwitchCharacter()
    {
        designer = {};
        if (pendingModel.empty())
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
            models = project.Paths().Meshes(toy::kit::DefinitionPaths::Models);
        }
        if (ImGui::Selectable(Label("Browse...")))
        {
            choose(fs::path{});
        }
        ImGui::Separator();
        if (models.empty())
        {
            ImGui::TextDisabled(Tr("Place animated models in %s"), Utf8(project.Paths().Directory(toy::kit::DefinitionPaths::Models)).c_str());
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
        ImGui::TextUnformatted(label.c_str());
        if (gear::editor::FileButton(Label("New"), gear::editor::Action::First))
        {
            ImGui::OpenPopup(Label("New model"));
        }
        BehaviorTip(Tr("Choose a model to create a character with its own state machine."));
        ModelPopup("New model", false, [&](const fs::path& path) {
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
            ImGui::TextColored(toy::kit::gear::theme::Error(), "%s", Tr("Check marker IDs (empty or duplicate) and positions."));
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
            const auto file = valid ? directory / toy::kit::DefinitionPaths::JsonFile(saveId) : directory;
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
                    beforeSave(file);
                    const auto* original = !saveAs && savedCharacter ? &*savedCharacter : nullptr;
                    if (copy.role == CharacterRole::None && index.Id(copy).empty())
                    {
                        toy::kit::character::SaveCharacter(project.Paths(), directory, copy, original);
                    }
                    else if (index.assignments.contains(saveId) || (!newPreset && index.nativeOnly.contains(index.Id(character))))
                    {
                        copy.stateGraph = index.assignments.contains(saveId) ? "" : index.Id(character);
                        index.Validate(project.Paths(), project.CurrentEvents(), copy, index.Effective(copy));
                        toy::kit::character::SaveCharacter(project.Paths(), directory, copy, original);
                    }
                    else if (newPreset)
                    {
                        const auto graph = newPreset->build(saveId);
                        BehaviorDraft{}.Save(project.Paths(), project.CurrentEvents(), copy, graph, {}, {}, directory, original);
                    }
                    else
                    {
                        const auto& graph = index.definitions.at(copy.stateGraph);
                        const auto& users = index.users[copy.stateGraph];
                        const bool assignedElsewhere = std::ranges::any_of(users, [&](const auto& id) { return id != saveId; });
                        if (saveAs || opened.empty() || assignedElsewhere)
                        {
                            BehaviorDraft{}.Save(project.Paths(), project.CurrentEvents(), copy, graph, graph, {}, directory, original);
                        }
                        else
                        {
                            index.Validate(project.Paths(), project.CurrentEvents(), copy, graph);
                            toy::kit::character::SaveCharacter(project.Paths(), directory, copy, original);
                        }
                    }
                    character = copy;
                    newPreset = nullptr;
                    designer = {};
                    opened = file;
                    RememberCharacter();
                    ChangedDocument();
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
        appearance->Draw(character);
    }

    static constexpr ImU32 kHurtColor{IM_COL32(255, 205, 72, 255)};

    template<class Part>
    void EditParts(std::vector<Part>& parts, const char* prefix, const char* add)
    {
        ImGui::PushID(prefix);
        if (ImGui::Button(add))
        {
            Part next;
            for (size_t n = 1; ; ++n)
            {
                next.id = prefix + std::to_string(n);
                const auto used = [&](const auto& part) { return part.id == next.id; };
                if (!std::ranges::any_of(character.hurtboxes, used) &&
                    (!character.combat || !std::ranges::any_of(character.combat->hitboxes, used)))
                {
                    break;
                }
            }
            parts.push_back(next);
        }
        for (size_t i = 0; i < parts.size(); ++i)
        {
            auto& part = parts[i];
            ImGui::PushID(static_cast<int>(i));
            const bool open = ImGui::TreeNode("part", "%s", part.id.c_str());
            if (open)
            {
                const auto previous = part.id;
                ImGui::InputText("ID", &part.id);
                if (ImGui::BeginCombo(Label("Bone"), part.bone.empty() ? Tr("Actor") : part.bone.c_str()))
                {
                    if (ImGui::Selectable(Tr("Actor"), part.bone.empty()))
                    {
                        part.bone.clear();
                    }
                    for (const auto& [name, index] : skin->GetMesh()->BoneIndices())
                    {
                        if (!name.empty() && ImGui::Selectable(name.c_str(), name == part.bone))
                        {
                            part.bone = name;
                        }
                    }
                    ImGui::EndCombo();
                }
                const bool boneLocal = !part.bone.empty();
                using toy::kit::ColliderLimits;
                const float step = boneLocal ? .0001f : .01f;
                const char* format = boneLocal ? "%.4f" : "%.2f";
                ImGui::DragFloat3(Label("Offset"), part.box.offset.data(), step,
                                  -ColliderLimits::kMaxOffset, ColliderLimits::kMaxOffset, format, ImGuiSliderFlags_AlwaysClamp);
                ImGui::DragFloat3(Label(boneLocal ? "Radius" : "Scale"), part.box.scale.data(),
                                  step, ColliderLimits::MinimumScale(boneLocal), ColliderLimits::kMaxScale, format, ImGuiSliderFlags_AlwaysClamp);
                if constexpr (std::is_same_v<Part, toy::kit::HurtboxDesc>)
                {
                    ImGui::DragFloat(Label("Damage multiplier"), &part.damageMultiplier, .05f, 0.f, FLT_MAX,
                                     "%.2f", ImGuiSliderFlags_AlwaysClamp);
                }
                ImGui::BeginDisabled(parts.size() == 1);
                const bool remove = ImGui::SmallButton(Label("Remove"));
                ImGui::EndDisabled();
                if constexpr (std::is_same_v<Part, toy::kit::HitboxDesc>)
                {
                    for (auto& window : character.combat->windows)
                    {
                        if (remove)
                        {
                            std::erase(window.hitboxes, previous);
                        }
                        else if (previous != part.id)
                        {
                            std::replace(window.hitboxes.begin(), window.hitboxes.end(), previous, part.id);
                        }
                    }
                }
                ImGui::TreePop();
                if (remove)
                {
                    parts.erase(parts.begin() + i);
                    ImGui::PopID();
                    break;
                }
            }
            ImGui::PopID();
        }
        ImGui::PopID();
    }

    void EditWindows(toy::kit::CombatDesc& combat)
    {
        ImGui::SeparatorText(Tr("Hit windows"));
        if (ImGui::Button(Label("Add hit window")))
        {
            combat.windows.push_back({clip, 0.f, 1.f, {combat.hitboxes.front().id}});
        }
        const auto& clips = skin->GetMesh()->GetAnimationClips();
        for (size_t i = 0; i < combat.windows.size(); ++i)
        {
            auto& window = combat.windows[i];
            ImGui::PushID(static_cast<int>(i));
            const auto name = [&](int index)
            {
                return std::to_string(index) + " " + (static_cast<size_t>(index) < clips.size()
                    ? clips[index].mName : Tr("Invalid clip"));
            };
            if (ImGui::BeginCombo(Label("Clip"), name(window.clip).c_str()))
            {
                for (int n = 0; n < static_cast<int>(clips.size()); ++n)
                {
                    if (ImGui::Selectable(name(n).c_str(), window.clip == n))
                    {
                        window.clip = n;
                    }
                }
                ImGui::EndCombo();
            }
            ImGui::SliderFloat(Label("Start"), &window.start, 0.f, 1.f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SliderFloat(Label("End"), &window.end, 0.f, 1.f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
            for (const auto& part : combat.hitboxes)
            {
                bool selected = std::ranges::find(window.hitboxes, part.id) != window.hitboxes.end();
                if (ImGui::Checkbox(part.id.c_str(), &selected))
                {
                    if (selected)
                    {
                        window.hitboxes.push_back(part.id);
                    }
                    else
                    {
                        std::erase(window.hitboxes, part.id);
                    }
                }
            }
            const bool remove = ImGui::SmallButton(Label("Remove"));
            ImGui::PopID();
            ImGui::Separator();
            if (remove)
            {
                combat.windows.erase(combat.windows.begin() + i);
                break;
            }
        }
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
        EditParts(c.hurtboxes, "hurt", Label("Add hurtbox"));
        if (c.combat)
        {
            ImGui::TextDisabled("%s", Tr("Area the attack hits. Active only during the attack motion."));
            EditParts(c.combat->hitboxes, "hit", Label("Add hitbox"));
            EditWindows(*c.combat);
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
        if (auto issue = lightPanel.Issue(character.appearance.lights); !issue.empty())
        {
            return issue;
        }
        if (mesh)
        {
            if (auto issue = toy::kit::character::ColliderModelIssue(character, *mesh); !issue.empty())
            {
                return issue;
            }
        }
        return mesh ? MotionIssue(character, mesh->GetAnimationClips().size()) : Tr("Select a model first.");
    }

    void StartRuntime(const CharacterDesc& data, const rt::StateGraph& definition, std::string action = {}, bool actionLab = false)
    {
        try
        {
            const auto selected = targetFile.empty() ? std::nullopt : std::optional{Read(targetFile)};
            app.GetRenderer()->WaitIdle();
            runtimeTest = std::make_unique<RuntimePreview>(app, project, data, definition, selected ? *selected : data, targetPosition, action, actionLab,
                behaviorScreen ? &designer.Edits() : nullptr, trialMotion, mTrialDestination, mTrialDirection,
                appearance->PlayHud(data.id), appearance->PreviewRendering());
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
            if (known && it->second.argument == toy::kit::runtime::ActionArgument::Motion)
            {
                if (trialMotion.empty())
                {
                    trialMotion = c.motions.custom.empty() ? "idle" : c.motions.custom.begin()->first;
                }
                ImGui::SetNextItemWidth(130);
                if (ImGui::BeginCombo("##motionKey", trialMotion.c_str()))
                {
                    for (const auto& [name, index] : toy::kit::character::ResolveMotionClips(c))
                    {
                        if (ImGui::Selectable(name.c_str(), name == trialMotion))
                        {
                            trialMotion = name;
                        }
                    }
                    ImGui::EndCombo();
                }
                ImGui::SameLine();
            }
            if (known && it->second.argument == rt::ActionArgument::Dodge)
            {
                ActionLab::EditDirection(mTrialDirection);
            }
            if (known && it->second.argument == rt::ActionArgument::MoveTo)
            {
                ActionLab::EditDestination(mTrialDestination);
            }
            ImGui::BeginDisabled(behaviorScreen || !available);
            if (ImGui::SmallButton(Label("Try")))
            {
                StartRuntime(c, d, id);
            }
            BehaviorTip(behaviorScreen ? Tr("Close Behavior Designer first.") :
                        registry.offline ? Tr("The game code is not linked.") : !known ? Tr("Unregistered action.") :
                        !allowed ? Tr("Player only.") : !available ? Tr("Needs actor or scene code, so it cannot run alone.") :
                        known && it->second.argument == toy::kit::runtime::ActionArgument::Light ? Tr("Toggles the first light from its initial state.") :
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
            index.Validate(project.Paths(), project.CurrentEvents(), c, d);
        }
        catch (const std::exception& e)
        {
            ImGui::TextWrapped("%s", e.what());
        }
    }

    void Interaction()
    {
        gear::EditInteraction(character.interaction, toy::kit::InteractionKind::Talk);
    }

    void Attributes()
    {
        const bool health = index.status.read == toy::kit::health::ReadStatus;
        if (health)
        {
            parameters::Health(character.parameters);
        }
        parameters::Integers(Label("Integer parameters"), character.parameters, parameterName, health);
        if (character.role != CharacterRole::None)
        {
            try { parameters::SceneSlots(character, project.CurrentEvents(), index.slotSources); }
            catch (const std::exception& e) { toy::kit::gear::EventProblem(e.what()); }
            if (IsPlayer())
            {
                parameters::Player(character);
            }
            if (character.combat)
            {
                parameters::Knockback(character.combat->knockback);
                parameters::Integers(Label("Hit parameters"), character.combat->hitParameters, hitParameterName);
            }
            const auto registry = rt::CharacterResolver::ForProject(project.Paths(), character).registry;
            const auto users = index.definitions.contains(index.Id(character)) ?
                registry.CollectActionUsers(index.Effective(character)) : rt::CharacterRegistry::ActionUsers{};
            skills.Bindings(character, project.Paths(), registry, users);
            if (character.role == CharacterRole::Enemy || character.role == CharacterRole::Companion)
            {
                parameters::CombatActions(character, project.Paths(), users);
            }
            ImGui::TextWrapped("%s", Tr("Tune targeting and behavior in Behavior Designer under Agent and State parameters."));
            if ((IsPlayer() && (registry.skillProjectiles.has_value() || !character.actions.empty() || !character.resources.empty())) ||
                (character.role == toy::kit::CharacterRole::Companion && character.FindAction<toy::kit::CombatHealDesc>()))
            {
                skills.Draw(character, registry, project.Paths());
            }
            Assignment(registry);
            return;
        }
    }

    void GuideControls()
    {
        auto toggle = [](const char* label, bool& value, ImU32 color)
        {
            ImGui::PushStyleColor(ImGuiCol_Text, toy::kit::gear::theme::GuideLabel(color));
            ImGui::Checkbox(label, &value);
            ImGui::PopStyleColor();
        };
        toggle(Label("Body"), showBody, BodyColor);
        ImGui::SameLine();
        toggle(Label("Hurtboxes"), showHurt, kHurtColor);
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
            ImGui::TextColored(toy::kit::gear::theme::GuideLabel(NearColor), Tr("Near  %.1f"), NearRadius(character));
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
    void MotionTransitions(toy::AnimationPlayer& player, std::size_t clipCount)
    {
        ImGui::SeparatorText(Tr("Motion transitions"));
        auto& rules = character.motionTransitions;
        if (ImGui::Button(Label("Add transition")))
        {
            rules.emplace_back();
        }
        if (rules.empty())
        {
            return;
        }
        const auto clips = toy::kit::character::ResolveMotionClips(character);
        auto selectMotion = [&](const char* title, std::string& key)
        {
            ImGui::SetNextItemWidth(-120.f);
            if (ImGui::BeginCombo(Label(title), key.empty() ? "---" : key.c_str()))
            {
                for (const auto& [name, index] : clips)
                {
                    const auto item = name + "  (" + std::to_string(index) + ")";
                    if (ImGui::Selectable(item.c_str(), name == key))
                    {
                        key = name;
                    }
                }
                ImGui::EndCombo();
            }
        };
        for (std::size_t i = 0; i < rules.size(); ++i)
        {
            ImGui::PushID(static_cast<int>(i));
            auto& rule = rules[i];
            ImGui::Separator();
            selectMotion("Source motion", rule.from);
            selectMotion("Destination motion", rule.to);
            ImGui::SetNextItemWidth(-150.f);
            ImGui::DragFloat(Label("Transition blend (s)"), &rule.blendSec, .01f, 0.f,
                             std::numeric_limits<float>::max(), "%.3f", ImGuiSliderFlags_AlwaysClamp);
            const bool preview = ImGui::Button(Label("Preview transition"));
            ImGui::SameLine();
            const bool remove = ImGui::Button(Label("Delete"));
            ImGui::PopID();
            if (remove)
            {
                rules.erase(rules.begin() + i);
                player.SetTransitions({});
                break;
            }
            if (preview)
            {
                try
                {
                    const auto resolved = toy::kit::character::ResolveMotionTransitions(character);
                    const auto& transition = resolved.at(i);
                    if (std::size_t(transition.from) >= clipCount || std::size_t(transition.to) >= clipCount)
                    {
                        error = Tr("Outside the model's clip range. Check the assignment.");
                        continue;
                    }
                    player.SetTransitions({});
                    player.Play(transition.from);
                    player.Seek(0.f);
                    player.SetTransitions(resolved);
                    clip = transition.to;
                    player.Play(clip);
                    player.Resume();
                }
                catch (const std::invalid_argument& issue)
                {
                    error = issue.what();
                }
            }
        }
    }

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
            player->SetTransitions({});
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
        ImGui::SetNextItemWidth(-145.f);
        ImGui::SliderFloat(Label("Preview speed only"), &rate, .1f, 2, "%.1fx", ImGuiSliderFlags_AlwaysClamp);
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
        MotionTransitions(*player, clips.size());
        ImGui::SeparatorText(Tr("Action assignments"));
        if (ImGui::Button(Label("Revert assignments")))
        {
            trialMotion.clear();
            character.motions = defaults.motions;
            character.motionTransitions = defaults.motionTransitions;
            character.motionSpeeds = defaults.motionSpeeds;
            player->SetClipSpeeds(toy::kit::character::ResolveMotionSpeeds(character));
            player->SetTransitions({});
            preview(IdleClip(), false);
        }
        auto& custom = character.motions.custom;
        if (character.role == toy::kit::CharacterRole::Enemy || character.role == toy::kit::CharacterRole::Companion || character.flight)
        {
            bool enabled = character.flight.has_value();
            if (ImGui::Checkbox("Flight", &enabled))
            {
                if (enabled)
                {
                    character.flight.emplace();
                    for (const auto& binding : toy::kit::character::MotionBindings)
                    {
                        auto& setting = character.motions.*binding.setting;
                        if (!setting && binding.category == std::string_view("Flight"))
                        {
                            setting = IdleClip();
                        }
                    }
                }
                else
                {
                    character.flight.reset();
                }
            }
            if (auto& flight = character.flight)
            {
                ImGui::InputFloat("Height above ground", &flight->height);
                ImGui::InputFloat("Rise speed", &flight->riseSpeed);
                ImGui::InputFloat("Descent speed", &flight->fallSpeed);
                ImGui::TextUnformatted("PlayMotion: takeOff / hover / glide / land");
            }
        }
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
        {
            ImGui::TextWrapped("%s", Tr("The key is used, reserved or invalid."));
        }
        ImGui::Checkbox(Label("Required motions only"), &mRequiredMotionsOnly);
        ImGui::TextWrapped("%s", Tr("Motions using the same clip share its speed."));
        if (!ImGui::BeginTable("Motion clips", 4, ImGuiTableFlags_RowBg))
        {
            return;
        }
        ImGui::TableSetupColumn(Label("Action"), ImGuiTableColumnFlags_WidthFixed, 112);
        ImGui::TableSetupColumn(Label("Clip"), ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn(Label("Motion speed"), ImGuiTableColumnFlags_WidthFixed, 78);
        ImGui::TableSetupColumn(Label("Preview"), ImGuiTableColumnFlags_WidthFixed, 58);
        ImGui::TableHeadersRow();
        auto assignments = toy::kit::character::ResolveMotionClips(character);
        auto& speeds = character.motionSpeeds;
        auto refreshSpeeds = [&]()
        {
            assignments = toy::kit::character::ResolveMotionClips(character);
            try
            {
                player->SetClipSpeeds(toy::kit::character::ResolveMotionSpeeds(character));
            }
            catch (const std::invalid_argument& issue)
            {
                error = issue.what();
            }
        };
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
            std::string title = index < 0 ? Tr("Unassigned") : label(index);
            if (inherited && index >= 0)
            {
                auto source = binding.fallback;
                while (source != toy::kit::MotionKey::Count)
                {
                    const auto& fallback = toy::kit::character::MotionBindings[static_cast<std::size_t>(source)];
                    if (character.motions.*fallback.setting)
                    {
                        title = std::string(fallback.key) + " → " + title;
                        break;
                    }
                    source = fallback.fallback;
                }
            }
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
            ImGui::BeginDisabled(index < 0);
            auto owner = std::ranges::find_if(speeds, [&](const auto& entry)
            {
                auto it = assignments.find(entry.first);
                return it != assignments.end() && it->second == index;
            });
            float speed = owner == speeds.end() ? 1.f : owner->second;
            ImGui::SetNextItemWidth(-1);
            if (ImGui::DragFloat("##speed", &speed, .01f, .001f, std::numeric_limits<float>::max(),
                                 "%.3fx", ImGuiSliderFlags_AlwaysClamp))
            {
                if (speed == 1.f)
                {
                    if (owner != speeds.end())
                    {
                        speeds.erase(owner);
                    }
                }
                else
                {
                    speeds[owner == speeds.end() ? std::string(binding.key) : owner->first] = speed;
                }
                refreshSpeeds();
            }
            ImGui::TableNextColumn();
            if (ImGui::Button(binding.once ? Label("Once") : Label("Loop"), {-1, 0}))
            {
                preview(index, binding.once);
            }
            ImGui::EndDisabled();
            ImGui::PopID();
            return index;
        };
        for (const std::string_view category : {"Basic", "Combat", "AI", "Skill", "Flight"})
        {
            bool heading = false;
            for (const auto& binding : toy::kit::character::MotionBindings)
            {
                if (category != binding.category)
                {
                    continue;
                }
                if (mRequiredMotionsOnly && !character.RequiresMotion(binding.id) &&
                    !std::ranges::any_of(character.ActionsOf<toy::kit::SkillDesc>(), [&](const auto& skill)
                    {
                        return skill.motion == binding.key;
                    }))
                {
                    continue;
                }
                if (!heading)
                {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextDisabled("%s", category.data());
                    heading = true;
                }
                auto& setting = character.motions.*binding.setting;
                const auto previous = setting;
                row(binding, character.ResolveMotions().*binding.member, &setting);
                const int resolved = character.ResolveMotions().*binding.member;
                if (setting != previous)
                {
                    if (resolved < 0)
                    {
                        speeds.erase(binding.key);
                    }
                    refreshSpeeds();
                    if (resolved >= 0)
                    {
                        preview(resolved, binding.once);
                    }
                }
            }
        }
        ImGui::PushID("custom");
        std::string removed;
        for (auto& [key, index] : custom)
        {
            const toy::kit::character::MotionBinding binding{toy::kit::MotionKey::Count, key.c_str(), key.c_str(), "Custom", nullptr, nullptr, toy::kit::MotionKey::Count, true};
            const int previous = index;
            index = row(binding, index);
            if (index != previous)
            {
                refreshSpeeds();
            }
            ImGui::PushID(key.c_str());
            if (toy::kit::gear::editor::DangerButton(Label("Remove"), {}, true))
            {
                removed = key;
            }
            ImGui::PopID();
        }
        if (!removed.empty())
        {
            custom.erase(removed);
            speeds.erase(removed);
            refreshSpeeds();
            if (trialMotion == removed)
            {
                trialMotion.clear();
            }
        }
        ImGui::PopID();
        ImGui::EndTable();
        if (IsPlayer() && character.ResolveMotions().jump == IdleClip())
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
        const float w = size.x - width - studio::assets::Sidebar();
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
                const float x = (2 * (io.MousePos.x - studio::assets::Sidebar()) - w) / (size.x * projection.mat[0][0]);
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
        if (const auto leap = preview->Leap())
        {
            world.Line(leap->origin, leap->destination, NearColor);
            world.Line(leap->destination, leap->destination + Vector3::UnitY, NearColor);
            world.Line(leap->origin, body.GetPosition(), VisionColor);
        }
        if (const auto cast = preview->Cast())
        {
            world.Line(cast->origin, cast->aim, NearColor);
            world.Line(cast->aim, cast->aim + Vector3::UnitY, VisionColor);
        }
        if (const auto guard = body.InspectGuard())
        {
            const auto center = body.GetPosition() + Vector3::UnitY * .05f;
            const auto forward = guard->forward;
            const Vector3 side(forward.z, 0, -forward.x);
            const auto color = guard->ready ? VisionColor : NearColor;
            auto previous = center;
            for (int i = 0; i <= 48; ++i)
            {
                const float angle = Math::ToRadians(guard->angleDeg * (i / 48.f - .5f));
                const auto point = center + (forward * std::cos(angle) + side * std::sin(angle)) * 2.f;
                world.Line(previous, point, color);
                previous = point;
            }
            world.Line(previous, center, color);
        }
        if (const auto dodge = preview->Dodge())
        {
            world.Line(dodge->origin, dodge->destination, NearColor);
            world.Line(dodge->destination, dodge->destination + Vector3::UnitY, NearColor);
            world.Line(dodge->origin, body.GetPosition(), dodge->protectedNow ? VisionColor : BodyColor);
        }
        else if (const auto goal = preview->Destination())
        {
            const Vector3 center(goal->x, 0, goal->z);
            world.Line(body.GetPosition(), center, NearColor);
            world.Line(center, center + Vector3::UnitY, NearColor);
            Guides arrival{Matrix4::CreateTranslation(center) * view, projection, size, world.draw};
            arrival.Range(goal->stopDistance);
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
        const auto drawPart = [&](const auto& part, ImU32 color)
        {
            if (part.bone.empty())
            {
                guides.Box(ColliderBounds(meshBounds, c.scale, part.box), color);
                return;
            }
            auto* model = skin;
            if (runtimeTest)
            {
                auto* actor = runtimeTest->Body().GetActorHandle().Resolve();
                model = actor ? actor->GetComponent<toy::SkeletalMeshComponent>() : nullptr;
            }
            Matrix4 bone;
            if (!model || !model->BoneWorld(part.bone, bone))
            {
                return;
            }
            if (runtimeTest)
            {
                auto inverse = runtimeTest->Body().GetWorldTransform();
                inverse.Invert();
                bone *= inverse;
            }
            auto local = guides;
            local.view = bone * guides.view;
            const auto& p = part.box.offset;
            const auto& s = part.box.scale;
            const Vector3 center(p[0], p[1], p[2]);
            const Vector3 radius(s[0], s[1], s[2]);
            local.Box({center - radius, center + radius}, color);
        };
        if (showHurt)
        {
            for (const auto& part : c.hurtboxes)
            {
                drawPart(part, kHurtColor);
            }
        }
        if (showAttack && c.combat)
        {
            if (runtimeTest)
            {
                guides.Range(runtimeTest->AttackRange());
            }
            for (size_t i = 0; i < c.combat->hitboxes.size(); ++i)
            {
                const auto& part = c.combat->hitboxes[i];
                bool active = true;
                if (runtimeTest)
                {
                    const auto boxes = runtimeTest->Body().Hitboxes();
                    active = i < boxes.size() && boxes[i]->GetEnabled();
                }
                else if (const auto* animation = skin->Animation())
                {
                    for (const auto& window : c.combat->windows)
                    {
                        if (window.clip == animation->CurrentClip())
                        {
                            const float t = animation->GetNormalizedTime();
                            active = t >= window.start && t < window.end &&
                                std::ranges::find(window.hitboxes, part.id) != window.hitboxes.end();
                            if (active)
                            {
                                break;
                            }
                        }
                    }
                }
                drawPart(part, active ? AttackColor : IM_COL32(255, 112, 86, 100));
            }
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
            return std::min(1050.f, width * .68f);
        }
        return std::min(480.f, width * .46f);
    }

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
                designer.EventDefinitions(project);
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
                        const auto registry = rt::CharacterResolver::ForProject(project.Paths(), character).registry;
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
                    constexpr std::string_view kIgnoredGraph = ": the StateGraphs JSON with the same name as a C++ original is not used.";
                    if (issue.ends_with(kIgnoredGraph))
                    {
                        ImGui::TextWrapped("%.*s%s", static_cast<int>(issue.size() - kIgnoredGraph.size()), issue.c_str(),
                                           Tr(": the StateGraphs JSON with the same name as a C++ original is not used."));
                    }
                    else
                    {
                        ImGui::TextWrapped("%s", issue.c_str());
                    }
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
                tab(Label("Character##Basic"), &Workspace::Inspector);
                if (character.role == CharacterRole::NPC)
                {
                    tab(Label("Interaction"), &Workspace::Interaction);
                }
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
        appearance->PreviewRendering().Resolve(c.id).Apply(*skin);
        skin->SetGlowColor(appearance->PreviewGlow(c));
        skin->SetLocalScale(c.scale);
        skin->SetYawOffset(Math::ToRadians(c.yaw));
        // 統合表示は投影中心だけを左へ移す。ガイドも同じ投影行列を使う。
        const auto projection = studio::assets::Projection(app, size, studio::assets::Sidebar(), width);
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
            const float dx = extent * projection.mat[0][0] * size.x / (size.x - width - studio::assets::Sidebar());
            const float dy = (c.vision.distance + r) * .5f * projection.mat[1][1];
            const Vector3 target(0, 0, (c.vision.distance - r) * .5f);
            const float above = std::max(meshBounds.max.y * c.scale + 2, 1.2f * std::max(dx, dy));
            view = Matrix4::CreateLookAt(target + Vector3(0, above, 0), target, Vector3::UnitZ);
        }
        else
        {
            ImGui::TextUnformatted(Tr("Drag to orbit / Scroll to zoom"));
            const auto area = ImGui::GetContentRegionAvail();
            ImGui::InvisibleButton(Label("Orbit"), {std::max(area.x, 1.f), std::max(area.y, 1.f)});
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
        studio::assets::PlacePreview(size, width);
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


} // namespace character_designer

studio::assets::Tool studio::assets::MakeCharacter(toy::Application& app, const studio::Project& project)
{
    return std::make_unique<character_designer::Workspace>(app, project);
}
