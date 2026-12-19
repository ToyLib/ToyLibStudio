#include "KitStudio/AssetLaunch.h"
#include "Camera/CameraManager.h"
#include "KitEditor/EditorPanel.h"
#include "Entry.h"
#include "Project.h"
#include "LuaEditor.h"
#include "KitScript/LuaBehavior.h"
#include <cmath>
#include "BehaviorTest.h"
#include "PlayerTest.h"
#include "RuntimePreview.h"
#include "BehaviorDesigner.h"
#include "AppearancePanel.h"
#include "MarkerPanel.h"
#include "KitCharacter/CharacterDesc.h"
#include "StatePanel.h"
#include "Physics/PhysWorld.h"
#include "Guides.h"
#include "ToyLib.h"
#include "Asset/Geometry/Mesh.h"
#include "Render/LightingManager.h"
#include "KitDeveloper/ImGuiSystem.h"
#include "KitDeveloper/EditorUI.h"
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

namespace character_designer {
namespace fs = std::filesystem;

// SDL may finish on another thread, even after the workspace has closed.
static void SDLCALL Selected(void* data, const char* const* paths, int)
{
    std::unique_ptr<std::promise<std::string>> reply(
        static_cast<std::promise<std::string>*>(data));
    if (!paths)
        reply->set_exception(std::make_exception_ptr(std::runtime_error(SDL_GetError())));
    else
        reply->set_value(paths[0] ? paths[0] : "");
}

struct CharacterDesigner::GameList
{
    std::vector<fs::path> games;
    fs::path selected;
    std::string error;
    toy::ImGuiSystem::PanelHandle panel;
};

struct CharacterDesigner::Workspace
{
    CharacterDesigner& app;
    const Project project;
    std::vector<fs::path> games; // 一覧を開いたときに調べ直す。
    fs::path selectedGame, nextGame; // nextGame は UpdateGame で開く。
    toy::SkeletalMeshComponent* skin;
    toy::ImGuiSystem::PanelHandle panel;
    toy::ImGuiSystem::PanelHandle controls;
    CharacterData defaults; // 開いた定義、またはモデルを選び直した直後の値。
    bool showGrid = true;
    bool showAxes = true;
    CharacterData character;
    AppearancePanel appearance{app};
    MarkerPanel markers;
    bool markersTabActive = false;
    BehaviorIndex index;
    std::unique_ptr<RuntimePreview> runtimeTest;
    // 生成失敗時だけ親の操作パネル内に同じ編集画面を表示する。
    bool behaviorScreen = false;
    toy::ImGuiSystem::PanelHandle behaviorWindow;

    void StopRuntime()
    {
        targetPosition = runtimeTest->TargetPosition();
        StopTest();
    }

    void CloseBehavior()
    {
        if (runtimeTest) StopRuntime();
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
            designer.Draw(project, index, character, behaviorWindow ? nullptr : &behaviorScreen,
                [this](const auto& c, const auto& d) {
                    StartRuntime(c, d);
                    if (!error.empty()) designer.ReportError(error);
                },
                opened, savedJson, [this] { RememberCharacter(); });
        }
        catch (const std::exception& e) { designer.ReportError(e.what()); }
        if (!behaviorScreen) CloseBehavior();
    }

    BehaviorDesigner designer;
    bool newIdle = false;

    void OpenBehavior()
    {
        auto* gui = toy::ImGuiSystem::Get(app);
        if (behaviorWindow) { gui->RaiseToolWindow(); return; }
        if (opened.empty() || newIdle) { error = "最初にキャラクターを保存して専用グラフを作成してください。"; return; }
        if (!index.definitions.contains(character.stateGraph)) { error = "Missing " + character.stateGraph; return; }
        error.clear();
        if (!designer.Dirty()) designer.Open(index.definitions.at(character.stateGraph));
        behaviorScreen = true;
        behaviorWindow = gui->OpenToolWindow("Behavior Designer — " + character.id,
            [this] { DrawBehavior(); }, [this] { CloseBehavior(); },
            [this] { behaviorWindow.reset(); });
    }
    std::unique_ptr<BehaviorTest> test;
    std::unique_ptr<PlayerTest> playerTest;
    PlayerTestMode playerMode = PlayerTestMode::Free;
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
    std::string savedJson, saveId;
    toy::kit::character::BehaviorData savedBehavior;
    toy::kit::character::CharacterRole savedRole{};
    bool newModel = false;
    bool saveAs = false;
    std::string error;
    std::string status;
    std::future<std::string> selection;
    int clip = 0;
    float rate = 1;
    float angle = 0;
    float height = 1.6f;
    float distance = 8;
    std::string copyStatus;
    bool includeDefaults = false;
    std::vector<std::string> scripts;
    std::string scriptName, scriptSource, scriptOriginal, scriptError;
    bool creatingScript = false;
    std::string editingFile;
    bool missingModule = false;
    states::Panel statePanel;
    LuaEditor luaEditor;
    struct ScriptDefaultsCache
    {
        std::map<std::string, float> values;
        double nextCheck = 0;
    };
    std::map<fs::path, ScriptDefaultsCache> defaultsByScript;
    int scriptTemplate = 0;

    Workspace(CharacterDesigner& owner, const Project& folders) : app(owner), project(folders)
    {
        skin = app.GetActorManager()->Create<toy::Actor>()->CreateComponent<toy::SkeletalMeshComponent>();
        Refresh();
        const auto& launch = toy::kit::AssetLaunch::Current();
        if (launch.game == project.game) OpenCharacter(project.Paths().Resolve(launch.logical));
        else for (const auto& entry : entries)
        {
            OpenCharacter(entry.file);
            if (skin->GetMesh()) break;
        }
        OpenControls();
        panel = toy::ImGuiSystem::Get(app)->RegisterPanel([this] { Draw(); });
    }

    std::vector<std::string> ClipNames(const std::string& model)
    {
        std::vector<std::string> names;
        const auto [meshMount, meshRelative] = app.GetAssetManager()->SplitPath(model);
        if (auto mesh = app.GetAssetManager()->GetMesh(meshMount, meshRelative))
            for (const auto& item : mesh->GetAnimationClips()) names.push_back(item.mName);
        return names;
    }

    bool IsPlayer() const { return character.role == toy::kit::character::CharacterRole::Player; }

    int IdleClip() const { return IsPlayer() ? character.player.motions.idle : character.motions.idle; }

    void Load(const CharacterData& next)
    {
        const auto& path = next.model;
        const auto [meshMount, meshRelative] = app.GetAssetManager()->SplitPath(path);
        auto mesh = app.GetAssetManager()->GetMesh(meshMount, meshRelative);
        if (!mesh || mesh->GetAnimationClips().empty())
        {
            error = "キャラクターを読み込めませんでした。 " + path;
            return;
        }
        if (!ValidMotions(next, mesh->GetAnimationClips().size()))
        {
            error = "割り当てたクリップが見つかりません。 " + path;
            return;
        }
        error.clear();
        status.clear();
        app.GetRenderer()->WaitIdle();
        character = next;
        statePanel = {};
        defaultsByScript.clear();
        markers.selected = 0;
        // 非戦闘の JSON に省略されたクリップも、後で戦闘を有効にできるようにする。
        for (const auto& binding : toy::kit::character::MotionBindings)
            if (size_t(character.motions.*binding.member) >= mesh->GetAnimationClips().size())
                character.motions.*binding.member = 0;
        defaults = character;
        appearance.Reload();
        skin->SetMesh(mesh);
        skin->Animation()->FixTranslation(next.appearance.rootBone);
        skin->SetContourColor(toy::kit::CharacterDesc{}.contourColor);
        meshBounds = toy::BoundingVolumeComponent::MeshBounds(mesh->GetVertexArray());
        clip = IdleClip();
        skin->Animation()->Play(clip);
        rate = 1;
    }

    void ColliderEditor(const char* label, const char* tooltip, Collider& collider, const Collider& defaults)
    {
        const bool open = ImGui::TreeNode(label);
        ImGui::SetItemTooltip("%s", tooltip);
        if (!open) return;
        ImGui::DragFloat3("Offset", collider.offset.data(), .01f, -20, 20, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("判定の箱をずらす量です（X, Y, Z）。\n元モデルの単位で指定し、キャラクターの Scale に合わせて変わります。");
        ImGui::DragFloat3("Scale", collider.scale.data(), .01f, .01f, 10, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("モデルの大きさから求めた箱に掛ける倍率です（X: 幅, Y: 高さ, Z: 奥行き）。");
        if (ImGui::SmallButton("Reset collider")) collider = defaults;
        ImGui::SetItemTooltip("キャラクターを開いた時点（モデルを選び直した場合はその直後）の値に戻します。");
        ImGui::TreePop();
    }

    void ChooseModel(bool create)
    {
        newModel = create;
        auto reply = std::make_unique<std::promise<std::string>>();
        selection = reply->get_future();
        static constexpr SDL_DialogFileFilter filter{"Animated model", "gltf;glb"};
        SDL_ShowOpenFileDialog(Selected, reply.release(), nullptr, &filter, 1, Utf8(project.Paths().Directory(toy::kit::StudioPaths::Models)).c_str(), false);
    }

    void Refresh()
    {
        try
        {
            index.Refresh(project);
            entries = ListCharacters(project.Characters());
            if (std::none_of(entries.begin(), entries.end(), [&](const auto& e) { return e.file == targetFile; }))
                targetFile.clear();
        }
        catch (const std::exception& e) { error = e.what(); }
    }

    CharacterData Read(const fs::path& file)
    {
        auto c = toy::kit::character::ReadCharacter(file);
        if (c.id != Utf8(file.stem())) throw std::runtime_error("ファイル名と ID が一致しません。");
        return c;
    }

    void RememberCharacter()
    {
        savedJson = toy::kit::character::CharacterJson(character);
        savedBehavior = character.behavior;
        savedRole = character.role;
    }

    void UnsavedStatus() const
    {
        if (!skin->GetMesh() || savedJson == toy::kit::character::CharacterJson(character)) return;
        const bool structure = savedRole != character.role || !states::SameStructure(savedBehavior, character.behavior);
        ImGui::TextColored({1, .8f, .35f, 1}, "%s", savedJson.empty() ? "未保存のキャラクター" :
            structure ? "未保存  行動の構造変更あり" : "未保存  キャラクターの設定値");
        if (test || playerTest) ImGui::TextWrapped("キャラクターの設定は Stop test 後に Save で保存します。");
    }

    void OpenCharacter(const fs::path& file)
    {
        try
        {
            Load(Read(file));
            if (!error.empty()) return;
            opened = file;
            newIdle = false;
            RememberCharacter();
        }
        catch (const std::exception& e) { error = Utf8(file.filename()) + "  " + e.what(); }
    }

    void ApplyModel(const fs::path& file)
    {
        const auto path = ModelPath(project.game, file);
        if (!newModel && path == character.model) { error.clear(); return; }
        const auto clips = ClipNames(path);
        if (clips.empty())
            throw std::runtime_error("アニメーション付きのモデルを選択してください。");
        auto next = newModel ? CharacterData{} : character;
        next.model = path;
        if (newModel && project.Paths().Enabled())
        {
            next.role = toy::kit::character::CharacterRole::NPC;
            next.hasCombat = false;
            next.stateGraph = "Idle";
            next.actions = {"ToyKit.Idle"};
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
            if (ValidId(next.name)) next.id = next.name;
        }
        const auto oldClips = newModel ? std::vector<std::string>{} : ClipNames(character.model);
        auto previousClip = [&](int index) {
            if (size_t(index) >= oldClips.size()) return -1;
            if (size_t(index) < clips.size() && clips[index] == oldClips[index]) return index;
            return FindClip(clips, oldClips[index]);
        };
        std::string missing;
        for (const auto& binding : toy::kit::character::MotionBindings)
        {
            const auto old = character.motions.*binding.member;
            int index = previousClip(old);
            if (index < 0) index = FindClip(clips, binding.key);
            if (index < 0 && next.role != toy::kit::character::CharacterRole::Player && next.UsesMotion(binding))
                missing += std::string(" ") + binding.label;
            next.motions.*binding.member = std::max(index, 0);
        }
        for (const auto& binding : toy::kit::character::PlayerMotionBindings)
        {
            const int old = character.player.motions.*binding.member;
            int index = previousClip(old);
            if (index < 0) index = FindClip(clips, binding.key);
            if (index < 0 && binding.alias) index = FindClip(clips, binding.alias);
            if (index < 0 && next.role == toy::kit::character::CharacterRole::Player) missing += std::string(" ") + binding.label;
            next.player.motions.*binding.member = std::max(index, 0);
        }
        if (newModel && ValidId(next.id) && std::any_of(entries.begin(), entries.end(),
            [&](const auto& entry) { return entry.file.stem() == next.id; }))
            next.id.clear();
        Load(next);
        if (!error.empty()) return;
        if (newModel)
        {
            opened.clear();
            newIdle = !character.stateGraph.empty();
            savedJson.clear();
        }
        if (!missing.empty()) status = "クリップ 0 を仮に割り当てました。Animation で確認してください。" + missing;
        if (removedRoot) status += " 変更先に同名のルートボーンがないため移動の補正を解除しました。";
    }

    void SwitchCharacter()
    {
        designer = {};
        if (!pending.empty()) OpenCharacter(pending);
        else if (pendingModel.empty()) ChooseModel(true);
        else
        {
            newModel = true;
            try { ApplyModel(pendingModel); }
            catch (const std::exception& e) { error = e.what(); }
        }
    }

    template<class Choose>
    void ModelPopup(const char* id, bool replacing, Choose choose)
    {
        if (!ImGui::BeginPopup(id)) return;
        if (ImGui::IsWindowAppearing())
            models = project.Paths().Meshes(toy::kit::StudioPaths::Models);
        if (ImGui::Selectable("Browse...")) choose(fs::path{});
        ImGui::Separator();
        if (models.empty()) ImGui::TextDisabled("Place animated models in %s", Utf8(project.Paths().Directory(toy::kit::StudioPaths::Models)).c_str());
        for (const auto& model : models)
        {
            const bool current = replacing && model == character.model;
            if (ImGui::Selectable(model.c_str(), current) && !current)
                choose(project.Paths().Resolve(std::u8string(model.begin(), model.end())));
            if (current) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndPopup();
    }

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
                if (!path.empty()) ApplyModel(std::u8string(path.begin(), path.end()));
            }
            catch (const std::exception& e) { error = e.what(); }
        }

        bool change = false;
        const auto label = opened.empty() ? std::string("New character") : Utf8(opened.stem());
        if (ImGui::BeginCombo("編集中", label.c_str()))
        {
            if (ImGui::IsWindowAppearing()) Refresh();
            for (const auto& entry : entries)
                if (ImGui::Selectable(entry.label.c_str(), opened == entry.file))
                {
                    pending = entry.file;
                    change = true;
                }
            ImGui::EndCombo();
        }
        if (toy::editor::FileButton("New", toy::editor::Action::First)) ImGui::OpenPopup("New model");
        ModelPopup("New model", false, [&](const fs::path& path) {
            pending.clear();
            pendingModel = path;
            change = true;
        });
        const bool validMarkers = MarkerPanel::Valid(character.markers);
        const bool missingScript = UsesLua() && !ScriptExists();
        ImGui::BeginDisabled(!skin->GetMesh() || !validMarkers || missingScript || designer.Dirty());
        ImGui::BeginDisabled(!ValidId(character.id));
        if (toy::editor::FileButton("Save", toy::editor::Action::NextSave)) { saveAs = false; saveId = character.id; ImGui::OpenPopup("Save character"); }
        ImGui::EndDisabled();
        if (toy::editor::FileButton("Save As...")) { saveAs = true; saveId.clear(); ImGui::OpenPopup("Save character"); }
        ImGui::EndDisabled();
        if (toy::editor::FileButton("Refresh")) { error.clear(); Refresh(); }
        if (designer.Dirty()) ImGui::TextWrapped("Behavior Designer で下書きを保存または破棄してください。");
        if (missingScript)
            ImGui::TextWrapped("Parameters で Assets/Scripts 内の Lua ファイルを選択または作成してください。");
        if (!validMarkers)
            ImGui::TextColored({1, .55f, .3f, 1}, "Markers の ID（空欄・重複）と座標を確認してください。");
        if (change)
        {
            if (designer.Dirty() || (skin->GetMesh() && savedJson != toy::kit::character::CharacterJson(character)))
                ImGui::OpenPopup("Unsaved changes");
            else SwitchCharacter();
        }
        if (ImGui::BeginPopupModal("Unsaved changes", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted("未保存の変更を破棄して切り替えますか？");
            if (ImGui::Button("Discard")) { ImGui::CloseCurrentPopup(); SwitchCharacter(); }
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }

        if (ImGui::BeginPopupModal("Save character", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            if (ImGui::IsWindowAppearing()) Refresh();
            if (saveAs) ImGui::InputText("ID", &saveId);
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
            if (!valid) ImGui::TextUnformatted("半角英字で始まる有効な ID を入力してください。");
            else ImGui::Text("%s.json を保存します。", saveId.c_str());
            if (!character.stateGraph.empty() && (newIdle || saveAs || opened.empty()))
                ImGui::TextWrapped("専用の State Graph を作成し、ゲーム側の Lua も複製します。");
            if (ec) ImGui::TextUnformatted("保存先を確認できません。");
            else if (duplicate || (saveAs && exists)) ImGui::TextUnformatted("既存の ID です。別の ID を指定してください。");
            else if (exists) ImGui::TextUnformatted("上書き前に元のファイルをバックアップします。");
            ImGui::BeginDisabled(!valid || bool(ec) || duplicate || (saveAs && exists));
            if (ImGui::Button(exists && !saveAs ? "Overwrite" : "Save"))
            {
                try
                {
                    auto copy = character;
                    copy.id = saveId;
                    const auto assets = project.game / "Assets";
                    if (exists && !saveAs && !savedJson.empty() &&
                        toy::kit::character::CharacterJson(Read(file)) != savedJson)
                        throw std::runtime_error("キャラクターが外部で変更されています。再読込してください。");
                    if (newIdle)
                    {
                        rt::StateGraph graph{saveId, "Idle", {{"Idle", "ToyKit.Idle", {}, {}, "C++"}}, {}};
                        BehaviorDraft{}.Save(project, copy, graph, {}, {}, directory, exists);
                    }
                    else if (!copy.stateGraph.empty())
                    {
                        const auto& graph = index.definitions.at(copy.stateGraph);
                        const auto& users = index.users[copy.stateGraph];
                        const bool assignedElsewhere = std::ranges::any_of(users, [&](const auto& id) { return id != saveId; });
                        if (saveAs || opened.empty() || assignedElsewhere)
                            BehaviorDraft{}.Save(project, copy, graph, rt::DefinitionJson(graph), {}, directory, exists);
                        else
                        {
                            index.Validate(project, copy, graph);
                            toy::kit::character::SaveCharacter(directory, copy, exists, assets);
                        }
                    }
                    else toy::kit::character::SaveCharacter(directory, copy, exists, assets);
                    character = copy;
                    newIdle = false;
                    designer = {};
                    opened = file;
                    RememberCharacter();
                    error.clear();
                    status = "保存しました。 " + Utf8(file);
                    Refresh();
                }
                catch (const std::exception& e) { error = e.what(); }
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        return !selection.valid();
    }

    void Inspector()
    {
        auto& c = character;
        ImGui::TextWrapped("Model  %s", c.model.c_str());
        ImGui::BeginDisabled(behaviorScreen);
        if (ImGui::Button("Open Model...")) ImGui::OpenPopup("Replace model");
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("モデルだけを差し替えます。名前と能力値を維持し、\nクリップは名前で照合します。");
        ModelPopup("Replace model", !!skin->GetMesh(), [&](const fs::path& file) {
            if (file.empty()) { ChooseModel(!skin->GetMesh()); return; }
            newModel = !skin->GetMesh();
            try { ApplyModel(file); }
            catch (const std::exception& e) { error = e.what(); }
        });
        if (!skin->GetMesh())
        {
            ImGui::TextWrapped("New でモデルフォルダー内のアニメーション付きモデルを選択してください。");
            return;
        }
        ImGui::BeginDisabled(behaviorScreen);
        ImGui::InputText("ID", &c.id);
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("ファイル名になる識別子です（<ID>.json）。\n半角英字で始め、半角英数字と _ を使います。");
        ImGui::InputText("Name", &c.name);
        ImGui::SetItemTooltip("ネームボードに表示する名前です。");
        using namespace toy::kit::character;
        ImGui::BeginDisabled(c.behavior.machine.has_value());
        if (ImGui::BeginCombo("Role", RoleNames[static_cast<int>(c.role)]))
        {
            for (auto role : {CharacterRole::None, CharacterRole::Player, CharacterRole::NPC, CharacterRole::Enemy, CharacterRole::Companion})
            {
                if (!c.stateGraph.empty() && role == CharacterRole::None) continue;
                if (!ImGui::Selectable(RoleNames[static_cast<int>(role)], role == c.role)) continue;
                c.role = role;
                if (role == CharacterRole::Enemy && !c.stateGraph.empty()) c.hasCombat = true;
                if (role == CharacterRole::Companion)
                {
                    c.hasCombat = true;
                    c.behavior.standard = {Routine::Idle, CombatTrigger::OnSight};
                }
                clip = IdleClip();
                skin->Animation()->Play(clip);
                if (role != CharacterRole::NPC && (c.behavior.standard.routine == Routine::Chase ||
                                                   c.behavior.standard.routine == Routine::Lua))
                    c.behavior.standard.routine = Routine::Idle;
            }
            ImGui::EndCombo();
        }
        ImGui::EndDisabled();
        ImGui::BeginDisabled(c.role == CharacterRole::Companion || (c.role == CharacterRole::Enemy && (c.behavior.machine || !c.stateGraph.empty())));
        ImGui::Checkbox("Combat stats", &c.hasCombat);
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("HP、攻撃力、攻撃判定、戦闘の性格を持たせます。\n戦わない NPC はオフにします。");
        ImGui::Checkbox("Align to ground", &c.enableGroundPose);
        ImGui::SetItemTooltip("オンにすると、斜面に合わせて体が傾きます。オフでは直立を保ちます。");
        ImGui::SliderFloat("Scale", &c.scale, 0.1f, 6, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("キャラクター全体の大きさの倍率です。");
        ImGui::SliderFloat("Yaw", &c.yaw, -180, 180, "%.0f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("モデルの向きの補正です（度）。\nモデルの正面と進む向きを合わせます。");
    }

    void Markers() { markers.Draw(character.markers, height, top); }

    void Appearance() { appearance.Draw(character); }

    void Colliders()
    {
        auto& c = character;
        ImGui::SeparatorText("Collider   /   X Y Z");
        if (!skin->GetMesh()) return;
        ColliderEditor("Body", "体の当たり判定です。", c.body, defaults.body);
        if (c.hasCombat) ColliderEditor("Attack", "攻撃が当たる範囲です。攻撃モーション中だけ有効になります。", c.attack, defaults.attack);
    }

    void Sensor()
    {
        auto& c = character;
        ImGui::SeparatorText("Vision");
        ImGui::SliderFloat("FOV", &c.fov, 1, 180, "%.0f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("正面の視野角です（度）。");
        ImGui::SliderFloat("Distance", &c.sight, 1, 50, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("視界の最大距離です。");
        ImGui::SliderFloat("Near distance", &c.nearDistance, 0, 50, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("この距離以内では、背後の相手も検知します（黄色の円）。\n0 で無効になります。半径は最大でも Distance までです。");
        ImGui::Checkbox("Require LOS", &c.requireLOS);
        ImGui::SetItemTooltip("オンにすると、近距離でも壁や地面に遮られた相手を検知しません。\nガイドは遮蔽物を考慮しません。");
    }

    bool UsesLua() const
    {
        using namespace toy::kit::character;
        return !character.behavior.machine && character.role == CharacterRole::NPC && character.behavior.standard.routine == Routine::Lua;
    }

    bool ScriptExists() const { return ScriptExists(character.behavior.script); }

    bool ScriptExists(const std::string& script) const
    {
        std::error_code ec;
        return fs::is_regular_file(toy::kit::character::NPCScriptPath(project.game / "Assets",
                                                                    script), ec);
    }

    void ScriptReference()
    {
        using Registry = toy::kit::LuaAPIRegistry;
        if (ImGui::SmallButton("API Reference")) ImGui::OpenPopup("Lua API");
        ImGui::SetNextWindowSize({std::min(610.f, ImGui::GetIO().DisplaySize.x * .85f),
                                  std::min(500.f, ImGui::GetIO().DisplaySize.y * .75f)}, ImGuiCond_Appearing);
        if (!ImGui::BeginPopup("Lua API")) return;
        const auto gameName = Utf8(project.game.filename());
        const auto& gameAPI = Registry::Published(gameName);
        const auto& standard = toy::kit::LuaBehavior::StandardAPI().Entries();
        auto draw = [](const Registry::Info& info) {
            if (!ImGui::TreeNode(info.signature.c_str())) return;
            ImGui::TextWrapped("%s", info.description.c_str());
            if (info.legacySelf) ImGui::TextDisabled("Alias   self:%s", info.name.c_str());
            if (!info.event.empty()) ImGui::TextDisabled("Context   %s", info.event.c_str());
            if (!info.example.empty())
            {
                ImGui::TextWrapped("%s", info.example.c_str());
                if (ImGui::SmallButton("Copy example")) ImGui::SetClipboardText(info.example.c_str());
            }
            ImGui::TreePop();
        };
        using Scope = Registry::Scope;
        using Kind = Registry::Kind;
        auto parameters = [&] {
            ImGui::SeparatorText("Parameters");
            Registry params;
            for (const auto& [key, value] : ScriptDefaults(scriptSource)) params.Parameter(key, value);
            if (params.Entries().empty()) ImGui::TextDisabled("parameters = { speed = 2 }");
            for (const auto& info : params.Entries()) draw(info);
        };
        if (ImGui::BeginTabBar("Scope"))
        {
            auto npc = [&] {
                if (!ImGui::BeginTabItem("NPC")) return;
                ImGui::TextWrapped("onStart または onUpdate を定義します。ステートでは onEnter だけでも開始できます。");
                for (const auto& info : standard)
                    if (info.AvailableIn(Scope::NPC)) draw(info);
                parameters();
                ImGui::EndTabItem();
            };
            auto player = [&] {
                if (!ImGui::BeginTabItem("Player Input")) return;
                ImGui::TextWrapped("現在のステートの onInput(self) で入力を読み、操作名を返します。nil なら要求なし。");
                ImGui::SeparatorText("onInput");
                for (const auto& info : standard)
                    if (info.AvailableIn(Scope::Player) && info.scope != Scope::Common) draw(info);
                ImGui::SeparatorText("Return values");
                bool found = false;
                for (const auto& info : gameAPI)
                    if (info.AvailableIn(Scope::Player) && info.kind == Kind::Action)
                    {
                        draw(info);
                        found = true;
                    }
                if (!found) ImGui::TextDisabled("nil only");
                ImGui::SeparatorText("Behavior");
                for (const auto& info : standard)
                    if (info.scope == Scope::Common) draw(info);
                parameters();
                ImGui::EndTabItem();
            };
            if (IsPlayer()) player();
            npc();
            if (!IsPlayer()) player();
            if (ImGui::BeginTabItem("Combat / Game"))
            {
                ImGui::TextWrapped("ゲーム側のスクリプト用です。各ステートの onInput からは呼べません。");
                ImGui::SeparatorText(gameName.c_str());
                if (gameAPI.empty()) ImGui::TextDisabled("No game API registered");
                for (const auto& info : gameAPI)
                    if (info.AvailableIn(Scope::Game)) draw(info);
                ImGui::SeparatorText("Notify");
                for (const auto& info : gameAPI)
                    if (info.AvailableIn(Scope::Notify)) draw(info);
                for (const auto& info : standard)
                    if (info.AvailableIn(Scope::Notify)) draw(info);
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::EndPopup();
    }

    void EditFile(const std::string& path, bool allowMissing)
    {
        const bool missing = allowMissing && !ScriptExists(path);
        auto text = missing ? std::string{} : ReadScript(project.game / "Assets", path);
        scriptSource = scriptOriginal = std::move(text);
        editingFile = path;
        missingModule = missing;
        creatingScript = false;
        luaEditor.Open(scriptSource);
        scriptError.clear();
    }

    PreviewPlayback* Playback() const
    {
        if (playerTest) return playerTest.get();
        return test.get();
    }

    void ScriptUsers(const std::string& path)
    {
        if (auto* preview = Playback())
        {
            const auto files = preview->Files();
            const auto it = files.find(path);
            if (it == files.end()) return;
            std::string users;
            for (const auto& [id, use] : it->second)
            {
                if (!users.empty()) users += " / ";
                users += id;
                if (!use.entry) users += " (require)";
                if (use.loaded) users += " v" + std::to_string(use.lua->Preview()->revision);
                if (use.lua->ReloadPending()) users += " (次の入場時)";
            }
            ImGui::TextWrapped("このテストでの保存の影響先  %s", users.c_str());
            for (const auto& [id, use] : it->second)
            {
                const auto* source = use.LoadedSource();
                if (!source || *source == scriptOriginal) continue;
                ImGui::PushID(id.c_str());
                ImGui::BeginDisabled(scriptSource != scriptOriginal);
                if (ImGui::SmallButton("実行版をエディタに戻す"))
                {
                    scriptSource = *source;
                    luaEditor.Open(scriptSource);
                    scriptError.clear();
                }
                ImGui::EndDisabled();
                ImGui::SameLine();
                ImGui::Text("%s  v%u", id.c_str(), use.lua->Preview()->revision);
                ImGui::PopID();
            }
        }
        else if (const auto& machine = character.behavior.machine)
        {
            std::string users;
            for (const auto& state : machine->states)
                if (state.script == path) users += state.id + "  ";
            if (!users.empty()) ImGui::TextWrapped("このファイルを使う状態  %s", users.c_str());
        }
    }

    void ScriptFiles(const std::string& root)
    {
        auto* preview = Playback();
        if (!preview) return;
        const auto files = preview->Files();
        const auto entry = files.find(root);
        if (entry == files.end()) return;
        const auto dirty = scriptOriginal != scriptSource;
        ImGui::BeginDisabled(dirty);
        if (ImGui::BeginCombo("Script / require", editingFile.c_str()))
        {
            for (const auto& [path, users] : files)
            {
                if (std::ranges::none_of(entry->second, [&](const auto& user) {
                    return user.second.entry && users.contains(user.first);
                })) continue;
                if (ImGui::Selectable(path.c_str(), path == editingFile))
                {
                    try { EditFile(path, path != root); }
                    catch (const std::exception& e) { scriptError = e.what(); }
                }
            }
            ImGui::EndCombo();
        }
        ImGui::EndDisabled();
        if (dirty) ImGui::SetItemTooltip("保存または破棄してから切り替えます。");
    }

    bool ScriptControls()
    {
        if (!UsesLua()) return false;
        return ScriptControls(character.behavior.script, character.behavior.scriptParameters);
    }

    bool ScriptControls(std::string& script, toy::kit::character::BehaviorArgs& values, bool* saved = nullptr)
    {
        const auto previous = script;
        const auto assets = project.game / "Assets";
        bool changed = false;
        if (saved) ImGui::TextWrapped("%s", script.c_str());
        if (!saved && ImGui::BeginCombo("Script", script.empty() ? "Select..." : script.c_str()))
        {
            if (ImGui::IsWindowAppearing()) scripts = ListScripts(assets);
            if (scripts.empty()) ImGui::TextDisabled("No Lua files in Assets/Scripts");
            for (const auto& path : scripts)
            {
                if (ImGui::Selectable(path.c_str(), path == script))
                {
                    script = path;
                    changed = true;
                }
            }
            ImGui::EndCombo();
        }
        if (!saved && ImGui::Button("New Lua..."))
        {
            creatingScript = true;
            missingModule = false;
            scriptName = ValidId(character.id) ? character.id + "Behavior" : "FollowTarget";
            scriptError.clear();
            scriptTemplate = 0;
            scriptSource = scriptOriginal = IsPlayer() ? PlayerScriptTemplate() : NPCScriptTemplate();
            luaEditor.Open(scriptSource);
            ImGui::OpenPopup("Lua script");
        }
        if (!saved) ImGui::SameLine();
        ImGui::BeginDisabled(!ScriptExists(script));
        if (ImGui::Button("Edit Lua..."))
        {
            try
            {
                EditFile(script, false);
                ImGui::OpenPopup("Lua script");
            }
            catch (const std::exception& e) { error = e.what(); }
        }
        ImGui::EndDisabled();
        ImGui::SetNextWindowSize({std::min(860.f, ImGui::GetIO().DisplaySize.x * .92f),
                                  std::min(640.f, ImGui::GetIO().DisplaySize.y * .88f)}, ImGuiCond_Appearing);
        if (ImGui::BeginPopupModal("Lua script"))
        {
            if (creatingScript)
            {
                ImGui::InputText("Name", &scriptName);
                const char* templates[] = {"Follow target", "Look at target", "Empty"};
                ImGui::BeginDisabled(scriptOriginal != scriptSource || IsPlayer());
                if (!IsPlayer() && ImGui::Combo("Template", &scriptTemplate, templates, IM_ARRAYSIZE(templates)))
                {
                    scriptSource = scriptOriginal = NPCScriptTemplate(static_cast<ScriptTemplate>(scriptTemplate));
                    luaEditor.Open(scriptSource);
                }
                ImGui::EndDisabled();
            }
            else ScriptFiles(script);
            const auto path = creatingScript ? "Scripts/" + scriptName + ".lua" : editingFile;
            const bool module = !creatingScript && path != script;
            ScriptReference();
            ImGui::SameLine();
            ImGui::TextWrapped("Assets/%s%s", path.c_str(), creatingScript || missingModule || scriptSource != scriptOriginal ? "  * 未保存" : "");
            if (!creatingScript) ScriptUsers(path);
            if (missingModule) ImGui::TextWrapped("見つからなかったモジュールです。保存すると新規作成します。");
            const bool valid = !creatingScript || ValidId(scriptName);
            if (!valid) ImGui::TextWrapped("名前は英字で始め、半角英数字と単独の _ を使ってください。");
            if (!scriptError.empty()) ImGui::TextWrapped("%s", scriptError.c_str());
            luaEditor.Draw(scriptSource, std::max(80.f, ImGui::GetContentRegionAvail().y -
                ImGui::GetFrameHeightWithSpacing() - 2 * ImGui::GetTextLineHeightWithSpacing()));
            ImGui::TextDisabled("Save Lua はファイルに直接書き込みます。キャラクター設定の保存は別です。");
            ImGui::BeginDisabled(!valid);
            const bool saveKey = ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_S, ImGuiInputFlags_RouteFocused);
            if (ImGui::Button(creatingScript ? "Create & select" : "Save Lua") || (valid && saveKey))
            {
                try
                {
                    SaveScript(assets, path, scriptSource, creatingScript || missingModule ? nullptr : &scriptOriginal);
                    missingModule = false;
                    if (module)
                    {
                        if (auto* preview = Playback()) preview->ReloadFile(path);
                    }
                    else
                    {
                        script = path;
                        changed = true;
                        if (saved) *saved = true;
                    }
                    error.clear();
                    scriptError.clear();
                    scriptOriginal = scriptSource;
                    if (creatingScript || !saveKey) ImGui::CloseCurrentPopup();
                }
                catch (const std::exception& e) { scriptError = e.what(); }
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button(scriptSource != scriptOriginal ? "Discard" : "Close")) ImGui::CloseCurrentPopup();
            ImGui::SameLine();
            ImGui::TextDisabled("Ctrl / Cmd + S");
            ImGui::EndPopup();
        }
        if (script != previous) values.clear();
        const auto file = assets / script;
        auto& cache = defaultsByScript[file];
        auto& scriptDefaults = cache.values;
        if (changed || ImGui::GetTime() >= cache.nextCheck)
        {
            cache.nextCheck = ImGui::GetTime() + .5;
            scriptDefaults.clear();
            if (ScriptExists(script))
            {
                try { scriptDefaults = ScriptDefaults(ReadScript(assets, script)); }
                catch (const std::exception& e) { error = e.what(); }
            }
        }
        if (!scriptDefaults.empty() || !values.empty())
        {
            ImGui::SeparatorText("Lua parameters");
            for (const auto& [name, initial] : scriptDefaults)
            {
                ImGui::PushID(name.c_str());
                float value = values.contains(name) ? values.at(name) : initial;
                if (ImGui::InputFloat(name.c_str(), &value, 0, 0, "%.7g") && std::isfinite(value))
                {
                    if (value == initial) values.erase(name);
                    else values[name] = value;
                    changed = true;
                }
                ImGui::SetItemTooltip("Lua の初期値  %g", initial);
                ImGui::PopID();
            }
            for (const auto& [name, value] : values)
                if (!scriptDefaults.contains(name)) ImGui::TextDisabled("Undeclared  %s = %g", name.c_str(), value);
            ImGui::BeginDisabled(values.empty());
            if (ImGui::SmallButton("Reset Lua parameters"))
            {
                values.clear();
                changed = true;
            }
            ImGui::EndDisabled();
        }
        return changed;
    }

    void StartRuntime(const CharacterData& data, const rt::StateGraph& definition, std::string action = {}, bool actionLab = false)
    {
        try
        {
            const auto& other = index.characters.empty() ? data : index.characters.begin()->second;
            app.GetRenderer()->WaitIdle();
            runtimeTest = std::make_unique<RuntimePreview>(app, project, data, definition, other, targetPosition, action, actionLab,
                behaviorScreen ? &designer.Edits() : nullptr);
            skin->SetVisible(false);
            error.clear();
        }
        catch (const std::exception& e) { error = e.what(); }
    }

    void Assignment(const rt::CharacterRegistry& registry)
    {
        auto& c = character;
        ImGui::BeginDisabled(behaviorScreen || designer.Dirty());
        if (ImGui::BeginCombo("State Graph", c.stateGraph.c_str()))
        {
            for (const auto& [id, d] : index.definitions)
                if (ImGui::Selectable(id.c_str(), !newIdle && id == c.stateGraph))
                {
                    c.stateGraph = id;
                    newIdle = false;
                }
            ImGui::EndCombo();
        }
        ImGui::EndDisabled();
        if (newIdle)
        {
            ImGui::TextWrapped("保存時に C++ の Idle プリセットを使う専用グラフを作成します。");
            return;
        }
        if (std::ranges::any_of(index.users[c.stateGraph], [&](const auto& id) { return id != c.id; }))
            ImGui::TextWrapped("他のキャラクターが使用中のため、保存時にグラフと Lua を複製します。");
        if (!index.definitions.contains(c.stateGraph)) { ImGui::TextWrapped("Missing: %s", c.stateGraph.c_str()); return; }
        const auto& d = index.definitions.at(c.stateGraph);
        if (ImGui::Button("Open Behavior Designer")) OpenBehavior();
        ImGui::SeparatorText("Actions");
        if (registry.offline) ImGui::TextWrapped("ゲーム未リンクのため Action Lab と単体試行は利用できません。");
        ImGui::BeginDisabled(behaviorScreen || registry.offline);
        if (ImGui::Button("Action Lab")) StartRuntime(c, d, {}, true);
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextDisabled("継続・競合の単体テスト");
        std::set<std::string> names(c.actions.begin(), c.actions.end());
        for (const auto& [id, spec] : registry.actions)
            if (!spec.playerOnly || c.role == toy::kit::character::CharacterRole::Player) names.insert(id);
        for (const auto& id : names)
        {
            ImGui::PushID(id.c_str());
            bool enabled = std::ranges::find(c.actions, id) != c.actions.end();
            if (ImGui::Checkbox(id.c_str(), &enabled))
            {
                if (enabled) c.actions.push_back(id);
                else std::erase(c.actions, id);
            }
            ImGui::SameLine();
            const auto it = registry.actions.find(id);
            const bool available = !registry.offline && it != registry.actions.end() && it->second.Executable();
            ImGui::BeginDisabled(behaviorScreen || !enabled || !available);
            if (ImGui::SmallButton("Try")) StartRuntime(c, d, id);
            ImGui::EndDisabled();
            if (it != registry.actions.end())
            {
                ImGui::SameLine();
                ImGui::TextDisabled("%s", it->second.description.c_str());
                if (!available) ImGui::TextWrapped("単体試行不可。必要な実装  %s",
                    it->second.service.empty() ? id.c_str() : it->second.service.c_str());
            }
            ImGui::PopID();
        }
        try { index.Validate(project, c, d); }
        catch (const std::exception& e) { ImGui::TextWrapped("%s", e.what()); }
    }

    void Parameters()
    {
        if (!character.stateGraph.empty())
        {
            if (IsPlayer()) parameters::Player(character);
            if (character.hasCombat) parameters::Stats(character);
            if (std::ranges::find(character.actions, "ToyKit.Flee") != character.actions.end())
                parameters::Flee(character.behavior);
            const bool ally = character.role == toy::kit::character::CharacterRole::Companion;
            const auto registry = rt::CharacterRegistry::ForProject(project.game, character);
            if (ally)
            {
                const auto graph = index.definitions.find(character.stateGraph);
                const bool stateFollow = graph != index.definitions.end() &&
                    std::ranges::any_of(graph->second.states, [&](const auto& row) {
                        auto spec = registry.behaviors.find(row.behavior);
                        return spec != registry.behaviors.end() &&
                               spec->second.parameterSchema == "ToyKit.Preset.FollowLeader";
                    });
                parameters::Companion(character, stateFollow);
            }
            if (ally || character.role == toy::kit::character::CharacterRole::Enemy)
            {
                if (ImGui::CollapsingHeader("Targeting")) parameters::Targeting(character.behavior);
                if (ImGui::CollapsingHeader("Combat")) parameters::Combat(character.behavior);
            }
            Assignment(registry);
            return;
        }
        parameters::Draw(character, defaults, [this] {
            if (character.role != toy::kit::character::CharacterRole::None)
                statePanel.Draw(character, project.game / "Assets", [this](auto& state) {
                    ScriptControls(state.script, state.parameters);
                });
            ScriptControls();
        });
    }

    void Json() { Source(false); }
    void Cpp() { Source(true); }

    void Source(bool cpp)
    {
        if (ImGui::IsWindowAppearing()) copyStatus.clear();
        if (!ValidId(character.id))
        {
            ImGui::TextWrapped("Character タブで有効な ID を入力してください。");
            return;
        }
        if (cpp)
        {
            ImGui::TextWrapped("KitCharacter/CharacterFactory.h をインクルードし、関数内の JSON 読み込み部分と置き換えます。");
            if (ImGui::Checkbox("Include defaults", &includeDefaults)) copyStatus.clear();
            ImGui::SetItemTooltip("ToyKit の初期値と同じ項目も出力します。");
        }
        auto text = cpp ? CharacterCpp(character, includeDefaults) : CharacterJson(character);
        if (ImGui::Button("Copy to clipboard"))
            copyStatus = SDL_SetClipboardText(text.c_str())
                ? (cpp ? "C++ をコピーしました。" : "JSON をコピーしました。") : SDL_GetError();
        ImGui::SameLine();
        ImGui::TextUnformatted(copyStatus.c_str());
        ImGui::InputTextMultiline("##source", &text, {-1, -1}, ImGuiInputTextFlags_ReadOnly);
    }

    bool CanShowAttack() const
    {
        using namespace toy::kit::character;
        return character.hasCombat && (!test || character.role == CharacterRole::Companion || (character.role == CharacterRole::Enemy &&
               (character.behavior.machine || character.behavior.standard.trigger != CombatTrigger::None)));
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
        if (CanShowAttack())
        {
            ImGui::SameLine();
            toggle("Attack", showAttack, AttackColor);
        }
        ImGui::SameLine();
        toggle("Sensor", showSensor, VisionColor);
        if (!test && !playerTest)
        {
            ImGui::SameLine();
            if (ImGui::Checkbox("Top view", &top) && top) showSensor = true;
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
        if (!test && !playerTest && ImGui::TreeNode("Camera"))
        {
            ImGui::BeginDisabled(top);
            ImGui::SliderFloat("Height", &height, -2, 8, "%.1f");
            ImGui::SliderFloat("Zoom", &distance, 2, 30, "%.1f", ImGuiSliderFlags_AlwaysClamp);
            if (ImGui::Button("Reset view")) { height = 1.6f; distance = 8; angle = 0; }
            ImGui::EndDisabled();
            ImGui::TreePop();
        }
    }

    void Animations()
    {
        auto* player = skin->Animation();
        if (!player) return;
        const auto& clips = skin->GetMesh()->GetAnimationClips();
        auto label = [&](int i) { return std::to_string(i) + "   " + clips[i].mName; };
        auto preview = [&](int index, bool once)
        {
            clip = index;
            // 単発モーションは終端で止め、同じ行の再生ボタンで何度でも確認できる。
            if (once) player->PlayOnce(clip, -1);
            else player->Play(clip);
            player->Resume();
        };
        ImGui::Text("Preview   %s", label(clip).c_str());
        if (player->IsFinished() && !player->IsLooping())
        {
            if (ImGui::Button("Replay")) preview(clip, true);
        }
        else if (ImGui::Button(player->IsPaused() ? "Play" : "Pause"))
            player->IsPaused() ? player->Resume() : player->Pause();
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-50);
        ImGui::SliderFloat("Rate", &rate, .1f, 2, "%.1fx", ImGuiSliderFlags_AlwaysClamp);
        player->SetSpeed(rate);

        if (ImGui::BeginCombo("Browse clips", label(clip).c_str()))
        {
            for (int i = 0; i < int(clips.size()); ++i)
                if (ImGui::Selectable(label(i).c_str(), clip == i)) preview(i, false);
            ImGui::EndCombo();
        }
        ImGui::SeparatorText("Action assignments");
        if (ImGui::Button("Reset assignments"))
        {
            if (IsPlayer()) character.player.motions = defaults.player.motions;
            else character.motions = defaults.motions;
            preview(IdleClip(), false);
        }
        if (!ImGui::BeginTable("Motion clips", 3, ImGuiTableFlags_RowBg)) return;
        ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthFixed, 112);
        ImGui::TableSetupColumn("Clip", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Preview", ImGuiTableColumnFlags_WidthFixed, 58);
        ImGui::TableHeadersRow();
        auto row = [&](const auto& binding, int& index)
        {
            ImGui::PushID(binding.key);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(binding.label);
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-1);
            if (ImGui::BeginCombo("##clip", label(index).c_str()))
            {
                for (int i = 0; i < int(clips.size()); ++i)
                {
                    if (ImGui::Selectable(label(i).c_str(), index == i))
                    {
                        index = i;
                        preview(index, binding.once);
                    }
                    if (i == index) ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }
            ImGui::TableNextColumn();
            if (ImGui::Button(binding.once ? "Once" : "Loop", {-1, 0})) preview(index, binding.once);
            ImGui::PopID();
        };
        if (IsPlayer())
        {
            for (const auto& binding : toy::kit::character::PlayerMotionBindings)
                row(binding, character.player.motions.*binding.member);
        }
        else
        {
            for (const auto& binding : toy::kit::character::MotionBindings)
                if (character.UsesMotion(binding)) row(binding, character.motions.*binding.member);
        }
        ImGui::EndTable();
        if (IsPlayer() && character.player.motions.jump == character.player.motions.idle)
            ImGui::TextWrapped("Jump と Idle が同じです。ジャンプ用のクリップを確認してください。");
    }

    void StartTest()
    {
        if (!skin->GetMesh()) return;
        error.clear();
        if (UsesLua() && !ScriptExists())
        {
            if (test) StopTest();
            error = "Lua ファイルが見つかりません。Parameters で Script を選択してください。";
            return;
        }
        if (character.role == toy::kit::character::CharacterRole::Companion && !character.companion.IsValid())
        {
            error = "Companion: Stop < Follow <= Return < Max にしてください。";
            return;
        }
        CharacterData target;
        if (!IsPlayer() || playerMode != PlayerTestMode::Free)
        {
            try { target = targetFile.empty() ? character : Read(targetFile); }
            catch (const std::exception& e) { error = e.what(); return; }
            if (IsPlayer() && playerMode == PlayerTestMode::Enemy &&
                target.role != toy::kit::character::CharacterRole::Enemy)
            {
                error = "テスト相手に Role が Enemy のキャラクターを選んでください。";
                return;
            }
            const auto [meshMount, meshRelative] = app.GetAssetManager()->SplitPath(target.model);
            const auto mesh = app.GetAssetManager()->GetMesh(meshMount, meshRelative);
            if (!mesh || !ValidMotions(target, mesh->GetAnimationClips().size()))
            {
                error = "テスト相手のモデルまたはモーションを読み込めませんでした。";
                return;
            }
        }
        app.GetRenderer()->WaitIdle();
        test.reset();
        playerTest.reset();
        try
        {
            if (IsPlayer()) playerTest = std::make_unique<PlayerTest>(app, character, playerMode, target);
            else test = std::make_unique<BehaviorTest>(app, character, targetPosition, target);
        }
        catch (const std::exception& e)
        {
            error = e.what();
            skin->SetVisible(true);
            return;
        }
        skin->SetVisible(false);
    }

    void StopTest()
    {
        app.GetRenderer()->WaitIdle();
        test.reset();
        playerTest.reset();
        runtimeTest.reset();
        skin->SetVisible(true);
    }

    void EditStateScripts(auto& preview)
    {
        if (auto& machine = character.behavior.machine)
        {
            for (auto& state : machine->states)
            {
                if (state.behavior != "ToyKit.Lua") continue;
                ImGui::PushID(state.id.c_str());
                if (ImGui::CollapsingHeader(("Edit Lua / " + state.id).c_str()))
                {
                    for (const auto& other : machine->states)
                        if (other.id != state.id && other.script == state.script)
                            ImGui::TextWrapped("同じファイルを使用中  %s", other.id.c_str());
                    bool saved = false;
                    if (ScriptControls(state.script, state.parameters, &saved)) preview.ReloadState(state, saved);
                }
                ImGui::PopID();
            }
        }
    }

    void TestControls()
    {
        if (ImGui::Button("Stop test")) { StopTest(); return; }
        ImGui::SameLine();
        if (ImGui::Button("Restart")) { StartTest(); return; }
        if (!error.empty()) ImGui::TextWrapped("%s", error.c_str());
        if (playerTest)
        {
            playerTest->DrawStatus();
            EditStateScripts(*playerTest);
            GuideControls();
            return;
        }
        ImGui::SameLine();
        ImGui::Checkbox("Top view", &testTop);
        // 選び直した動き方は、最初の状態から確認できるように生成し直す。
        const auto previousScript = character.behavior.script;
        const bool changedRoutine = !character.behavior.machine && parameters::BehaviorControls(character);
        const bool changedScript = ScriptControls();
        if (changedRoutine || previousScript != character.behavior.script) StartTest();
        else if (changedScript) test->ReloadLua(character.behavior.scriptParameters);
        if (!test) return;
        test->PlaybackControls();
        EditStateScripts(*test);
        ImGui::SeparatorText(character.role == toy::kit::character::CharacterRole::Companion ? "Leader" : "Target");
        ImGui::BeginDisabled(!test->HasTarget());
        ImGui::TextWrapped("Top view ではクリックまたはドラッグでプレイヤーを移動できます。ホイールでズームします。");
        bool moved = ImGui::SliderFloat("Target X", &targetPosition.x, -48, 48, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        moved |= ImGui::SliderFloat("Target Z", &targetPosition.z, -48, 48, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        auto place = [&](const char* label, float z)
        {
            if (ImGui::Button(label))
            {
                targetPosition = test->Body().GetPosition() + test->Body().GetForward() * z;
                moved = true;
            }
        };
        place("Close", 1);
        ImGui::SameLine();
        place("In front", std::min(8.f, character.sight * .7f));
        ImGui::SameLine();
        place("Behind", -7);
        ImGui::SameLine();
        place("Far", character.sight + 5);
        if (moved)
        {
            test->MoveTarget(targetPosition);
            targetPosition = test->TargetPosition();
        }
        ImGui::EndDisabled();
        if (testTop)
            ImGui::SliderFloat("View radius", &testRadius, 5, 70, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        test->DrawStatus();
        if (CanShowAttack() && showAttack)
            ImGui::TextWrapped("円は攻撃開始距離の上限（%.2f）を示します。箱は攻撃の当たり判定で、有効な間は明るくなります。",
                               character.behavior.personality.attackRange);
        ImGui::SeparatorText("Guides");
        GuideControls();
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
            if (ImGui::IsItemHovered()) testRadius = std::clamp(testRadius - io.MouseWheel, 5.f, 70.f);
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
            if (ImGui::IsItemActive()) angle += io.MouseDelta.x * .01f;
            if (ImGui::IsItemHovered()) distance = std::clamp(distance - io.MouseWheel, 2.f, 30.f);
            const Vector3 at = body.GetPosition() + Vector3(0, height, 0);
            view = Matrix4::CreateLookAt(at + Vector3(std::sin(angle) * distance, 3, std::cos(angle) * distance),
                                         at, Vector3::UnitY);
        }
        app.GetCameraManager()->SetManualView(view);
        Guides world{view, projection, size, ImGui::GetWindowDrawList()};
        if (showGrid) world.Grid(48);
        if (showAxes) world.Axes();
        if (preview->HasTarget())
        {
            const auto target = preview->TargetPosition();
            constexpr auto color = IM_COL32(255, 136, 210, 255);
            world.Line(target - Vector3::UnitX, target + Vector3::UnitX, color);
            world.Line(target - Vector3::UnitZ, target + Vector3::UnitZ, color);
            world.Line(target, target + Vector3(0, 3.5f, 0), color);
        }
        if (body.IsDespawned()) return;
        // 本体のローカル座標で作った判定と視野を、移動・回転後の位置に重ねる。
        Guides local{body.GetWorldTransform() * view, projection, size, world.draw};
        local.Line(Vector3::Zero, Vector3(0, 0, 2), VisionColor);
        DrawGuides(local, testTop);
    }

    void DrawGuides(const Guides& guides, bool overhead)
    {
        const auto& c = character;
        if (markers.visible)
            for (size_t i = 0; i < c.markers.size(); ++i)
                guides.Marker(c.markers[i], i == markers.selected);
        if (showSensor) guides.Sensor(c, overhead);
        if (showBody) guides.Box(ColliderBounds(meshBounds, c.scale, c.body), BodyColor);
        if (showAttack && CanShowAttack())
        {
            if (test) guides.Range(c.behavior.personality.attackRange);
            const bool inactive = (test && !test->AttackActive()) ||
                                  (playerTest && !playerTest->Body().IsAttackColliderActive());
            const auto color = inactive ? IM_COL32(255, 112, 86, 100) : AttackColor;
            guides.Box(ColliderBounds(meshBounds, c.scale, c.attack), color);
        }
    }

    void OpenControls()
    {
        controls = toy::kit::RegisterStudioPanel(*toy::ImGuiSystem::Get(app), "ToyKit Character Designer",
            [this] { DrawControls(); }, [this] { controls.reset(); });
    }

    float PanelWidth(float width) const
    {
        if (behaviorScreen && !behaviorWindow && !runtimeTest) return std::min(1050.f, width * .84f);
        return std::min(480.f, width * .46f);
    }

    void GameSelector()
    {
        bool confirm = false;
        if (ImGui::BeginCombo("Game", Utf8(project.game.filename()).c_str()))
        {
            if (ImGui::IsWindowAppearing()) games = FindGames();
            for (const auto& game : games)
            {
                const bool current = game.filename() == project.game.filename();
                if (!ImGui::Selectable(Utf8(game.filename()).c_str(), current) || current) continue;
                if (designer.Dirty() || (skin->GetMesh() && savedJson != toy::kit::character::CharacterJson(character)))
                {
                    selectedGame = game;
                    confirm = true;
                }
                else nextGame = game;
            }
            ImGui::EndCombo();
        }
        if (confirm) ImGui::OpenPopup("Change game");
        if (ImGui::BeginPopupModal("Change game", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted("ゲームを切り替えると未保存の変更は破棄されます。");
            if (ImGui::Button("続ける")) { nextGame = selectedGame; ImGui::CloseCurrentPopup(); }
            ImGui::SameLine();
            if (ImGui::Button("キャンセル")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
    }

    void DrawControls()
    {
        // 別ウィンドウでは共通エディタがツールバー下の描画領域を指定する。
        if (!toy::ImGuiSystem::Get(app)->HasEditorWindow())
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
                    if (ImGui::Button("Show Behavior Designer")) OpenBehavior();
                }
                else DrawBehavior();
                ImGui::End();
                return;
            }
            if (test || playerTest)
            {
                TestControls();
                ImGui::End();
                return;
            }
            if (behaviorWindow)
            {
                ImGui::TextWrapped("対象の変更やキャラクターの保存は Behavior Designer を閉じてから行えます。");
            }
            else
            {
                if (!selection.valid()) GameSelector();
                if (!Files()) { ImGui::End(); return; }
            }
            using toy::kit::character::CharacterRole;
            const bool canTest = character.role != CharacterRole::None;
            if (!character.stateGraph.empty())
            {
                const char* label = behaviorWindow ? "Show Behavior Designer" :
                    designer.Dirty() ? "Behavior Designer *" : "Behavior Designer";
                if (ImGui::Button(label)) OpenBehavior();
                ImGui::SameLine();
                std::string blocked;
                if (newIdle || !index.definitions.contains(character.stateGraph)) blocked = "保存済みグラフを選択してください。";
                else
                {
                    try
                    {
                        const auto registry = rt::CharacterRegistry::ForProject(project.game, character);
                        blocked = registry.UnlinkedDependency(character, index.definitions.at(character.stateGraph));
                    }
                    catch (const std::exception& e) { blocked = e.what(); }
                }
                ImGui::BeginDisabled(behaviorScreen || !blocked.empty());
                if (ImGui::Button("Test Character")) StartRuntime(character, index.definitions.at(character.stateGraph));
                ImGui::EndDisabled();
                if (!blocked.empty()) ImGui::TextWrapped("%s", blocked.c_str());
                for (const auto& issue : index.issues) ImGui::TextWrapped("%s", issue.c_str());
            }
            else
            {
                if (IsPlayer())
                {
                    int mode = static_cast<int>(playerMode);
                    const char* modes[] = {"Free", "Dummy", "Enemy"};
                    if (ImGui::Combo("Player test", &mode, modes, IM_ARRAYSIZE(modes)))
                        playerMode = static_cast<PlayerTestMode>(mode);
                }
                ImGui::BeginDisabled(!skin->GetMesh() || !canTest);
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * .46f);
                ImGui::BeginDisabled(IsPlayer() && playerMode == PlayerTestMode::Free);
                const auto targetLabel = targetFile.empty() ? std::string("Current") : Utf8(targetFile.stem());
                if (ImGui::BeginCombo("テスト相手", targetLabel.c_str()))
                {
                    if (ImGui::Selectable("Current", targetFile.empty())) targetFile.clear();
                    for (const auto& entry : entries)
                        if (ImGui::Selectable(entry.label.c_str(), entry.file == targetFile)) targetFile = entry.file;
                    ImGui::EndCombo();
                }
                ImGui::EndDisabled();
                ImGui::SameLine();
                if (ImGui::Button("Test Character"))
                {
                    StartTest();
                    ImGui::EndDisabled();
                    ImGui::End();
                    return;
                }
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("%s", character.behavior.machine ? "設定した状態と遷移を試します。" :
                        IsPlayer() ? "ToyKit 標準のプレイヤー操作を試します。" : "Parameters の標準行動を試します。");
                ImGui::EndDisabled();
            }
            if (!canTest) ImGui::TextWrapped("動作テストには Character で Role を選んでください。");
            if (!error.empty()) ImGui::TextWrapped("%s", error.c_str());
            else if (!status.empty()) ImGui::TextWrapped("%s", status.c_str());
            if (skin->GetMesh() && !ValidId(character.id))
                ImGui::TextWrapped("ID は半角英字で始め、半角英数字と _ のみを使ってください。_ は連続して使えません。");
            ImGui::SeparatorText(character.id.empty() ? "Character" : character.id.c_str());
            GuideControls();
            if (ImGui::BeginTabBar("Settings", ImGuiTabBarFlags_FittingPolicyScroll))
            {
                auto tab = [&](const char* title, auto method)
                {
                    if (!ImGui::BeginTabItem(title)) return;
                    if (method == &Workspace::Markers && !markersTabActive) markers.visible = true;
                    markersTabActive = method == &Workspace::Markers;
                    if (ImGui::BeginChild(title, {0, 0}) && (skin->GetMesh() || method == &Workspace::Inspector))
                        (this->*method)();
                    ImGui::EndChild();
                    ImGui::EndTabItem();
                };
                tab("Character", &Workspace::Inspector);
                tab("Parameters", &Workspace::Parameters);
                tab("Appearance", &Workspace::Appearance);
                tab("Animation", &Workspace::Animations);
                tab("Markers", &Workspace::Markers);
                tab("Collider", &Workspace::Colliders);
                tab("Sensor", &Workspace::Sensor);
                tab("JSON", &Workspace::Json);
                tab("C++", &Workspace::Cpp);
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
        if (playerTest)
        {
            // カメラのビューは Character 側で更新する。編集用の視点で上書きしない。
            const auto view = app.GetRenderer()->GetViewMatrix();
            Guides world{view, projection, size, ImGui::GetWindowDrawList()};
            if (showGrid) world.Grid(48);
            if (showAxes) world.Axes();
            Guides local{playerTest->Body().GetWorldTransform() * view, projection, size, world.draw};
            DrawGuides(local, false);
            return;
        }
        if (test)
        {
            TestViewport(size, width, projection, test.get(), test->States() ? std::string(test->States()->Current()) : test->StateName());
            return;
        }
        Matrix4 view;
        if (top)
        {
            ImGui::TextUnformatted("上面図（前方は +Z 方向）");
            // サイドパネルを除いた表示領域に、全方位の近距離判定も含めて収める。
            const float r = NearRadius(c);
            const float extent = std::max(r, c.sight * std::sin(Math::ToRadians(c.fov * .5f)));
            const float dx = extent * projection.mat[0][0] * size.x / (size.x - width);
            const float dy = (c.sight + r) * .5f * projection.mat[1][1];
            const Vector3 target(0, 0, (c.sight - r) * .5f);
            const float above = std::max(meshBounds.max.y * c.scale + 2, 1.2f * std::max(dx, dy));
            view = Matrix4::CreateLookAt(target + Vector3(0, above, 0), target, Vector3::UnitZ);
        }
        else
        {
            ImGui::TextUnformatted("ドラッグで回転 / ホイールでズーム");
            const auto area = ImGui::GetContentRegionAvail();
            ImGui::InvisibleButton("Orbit", {std::max(area.x, 1.f), std::max(area.y, 1.f)});
            if (ImGui::IsItemActive()) angle += io.MouseDelta.x * .01f;
            if (ImGui::IsItemHovered()) distance = std::clamp(distance - io.MouseWheel, 2.f, 30.f);
            const Vector3 at(0, height, 0);
            const Vector3 eye = at + Vector3(std::sin(angle) * distance, 0.5f, std::cos(angle) * distance);
            view = Matrix4::CreateLookAt(eye, at, Vector3::UnitY);
        }
        app.GetCameraManager()->SetManualView(view);
        if (!skin->GetMesh()) return;
        Guides guides{view, projection, size, ImGui::GetWindowDrawList()};
        if (showGrid) guides.Grid(top ? c.sight : distance);
        if (showAxes) guides.Axes();
        DrawGuides(guides, top);
    }

    void Draw()
    {
        if (toy::ImGuiSystem::Get(app)->IsEditorHidden()) return;
        const auto size = ImGui::GetIO().DisplaySize;
        if (size.x <= 0 || size.y <= 0) return;
        const float width = controls && !toy::ImGuiSystem::Get(app)->HasEditorWindow() ? PanelWidth(size.x) : 0;
        constexpr auto flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground;
        ImGui::SetNextWindowPos({0, 0});
        ImGui::SetNextWindowSize({size.x - width, size.y});
        if (ImGui::Begin("Viewport", nullptr, flags))
        {
            if (!controls && ImGui::Button("Controls")) OpenControls();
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
        mGameList->error = "Studio フォルダを準備できません。 " + ec.message();
        ShowGameList();
        return;
    }
    mGameList->error.clear();
    project.Mount(*GetAssetManager());
    mWorkspace = std::make_unique<Workspace>(*this, project);
}

void CharacterDesigner::ShowGameList()
{
    mGameList->panel = toy::ImGuiSystem::Get(*this)->RegisterPanel([this]
    {
        ImGui::SetNextWindowPos({24, 24}, ImGuiCond_Appearing);
        if (ImGui::Begin("Select game", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            if (!mGameList->error.empty()) ImGui::TextWrapped("%s", mGameList->error.c_str());
            if (mGameList->games.empty())
                ImGui::TextUnformatted("Game または Sandbox の作品内に Studio を作成して Refresh を押してください。");
            for (const auto& game : mGameList->games)
                if (ImGui::Button(Utf8(game.filename()).c_str(), {240, 0})) mGameList->selected = game;
            if (ImGui::Button("Refresh")) mGameList->games = FindGames();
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
    auto& launch = toy::kit::AssetLaunch::Current();
    if (!launch.game.empty())
    {
        Open(launch.game);
        launch = {};
    }
    else if (mGameList->games.size() == 1) Open(mGameList->games.front());
    else ShowGameList();
}

toy::SimulationMode CharacterDesigner::GetSimulationMode() const
{
    if (mWorkspace && mWorkspace->runtimeTest) return mWorkspace->runtimeTest->Mode();
    if (mWorkspace && mWorkspace->playerTest) return mWorkspace->playerTest->Mode();
    if (mWorkspace && mWorkspace->test) return mWorkspace->test->Mode();
    return toy::SimulationMode::Running;
}

void CharacterDesigner::ProcessInput(const toy::InputState& input)
{
    if (!mWorkspace || (!mWorkspace->playerTest && !mWorkspace->runtimeTest)) return;
    if (SDL_GetKeyboardFocus() != GetSDLWindow() || toy::ImGuiSystem::Get(*this)->WantsKeyboard()) return;
    if (mWorkspace->runtimeTest) mWorkspace->runtimeTest->ProcessInput(input);
    else mWorkspace->playerTest->ProcessInput(input);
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
        GetAssetManager()->UnloadData(toy::kit::StudioPaths::Root);
        Open(game);
    }
    if (!mWorkspace) return;
    mWorkspace->appearance.Update(mWorkspace->character, !mWorkspace->test && !mWorkspace->playerTest && !mWorkspace->runtimeTest && mWorkspace->skin->GetMesh());
    if (mWorkspace->runtimeTest) mWorkspace->runtimeTest->Update(deltaTime);
    if (mWorkspace->test) mWorkspace->test->Update(deltaTime);
    if (mWorkspace->playerTest) mWorkspace->playerTest->Update(deltaTime);
}

void CharacterDesigner::ShutdownGame()
{
    mGameList.reset();
    mWorkspace.reset();
}

} // namespace character_designer
