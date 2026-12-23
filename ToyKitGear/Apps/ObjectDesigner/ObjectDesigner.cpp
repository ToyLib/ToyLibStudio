#include "GearEditor/Environment/ParticleEditor.h"
#include "GearEditor/Environment/LocalLightEditor.h"
#include "Launcher/AssetLaunch.h"
#include "Camera/CameraManager.h"
#include "Common/DesignerControls.h"
#include "Entry.h"
#include "Common/Project.h"
#include "KitStudio/GearPaths.h"
#include "GearEditor/PreviewGuides.h"
#include "KitObject/ObjectPlacement.h"
#include "ToyLib.h"
#include "GearUI/ImGuiSystem.h"
#include "GearUI/EditorUI.h"
#include "Graphics/Effect/ParticleComponent.h"
#include "Physics/BoundingVolumeComponent.h"
#include "Render/LightingManager.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <functional>
#include "GearUI/Text.h"

using toy::kit::gear::Items;
using toy::kit::gear::Label;
using toy::kit::gear::Tr;

namespace gear = toy::kit::gear;

namespace object_designer {
namespace fs = std::filesystem;
using namespace toy;
using namespace toy::kit;
using studio::Utf8;
using studio::FindGames;
using studio::Project;

struct ShapeOption { const char* name; primitive::Shape shape; };
static const ShapeOption shapes[] = {
    {"Box", primitive::Box{}}, {"Sphere", primitive::Sphere{}},
    {"Plane", primitive::Plane{}}, {"Cylinder", primitive::Cylinder{}},
    {"Cone", primitive::Cone{}}, {"Capsule", primitive::Capsule{}},
    {"Ring", primitive::Ring{0.5f, 1.f}}, {"Grid", primitive::Grid{}}
};

static void EditPrimitive(PrimitiveDesc& p)
{
    const auto selected = p.shape.index();
    auto number = [](const char* label, float& value, float speed, float minimum) {
        ImGui::SetNextItemWidth(95);
        return ImGui::DragFloat(label, &value, speed, minimum, 100000.f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
    };
    const auto current = std::ranges::find_if(shapes, [&](const auto& entry) {
        return entry.shape.index() == selected;
    });
    if (ImGui::BeginCombo(Label("Shape"), Label(current->name)))
    {
        for (const auto& entry : shapes)
        {
            const bool active = entry.shape.index() == selected;
            if (ImGui::Selectable(Label(entry.name), active) && !active) p.shape = entry.shape;
        }
        ImGui::EndCombo();
    }
    std::visit([&](auto& shape) {
        using T = std::decay_t<decltype(shape)>;
        auto size = [&](const char* label, float& v) { number(label, v, .05f, .001f); };
        if constexpr (std::is_same_v<T, primitive::Box>)
        {
            float xyz[]{shape.size.x, shape.size.y, shape.size.z};
            if (ImGui::DragFloat3(Label("Size"), xyz, .05f))
                shape.size = Vector3{std::max(.001f, xyz[0]), std::max(.001f, xyz[1]), std::max(.001f, xyz[2])};
        }
        else if constexpr (std::is_same_v<T, primitive::Ring>)
        {
            if (number(Label("Inner radius"), shape.innerRadius, .05f, 0))
                shape.innerRadius = std::min(shape.innerRadius, std::max(0.f, shape.outerRadius - .001f));
            number(Label("Outer radius"), shape.outerRadius, .05f, shape.innerRadius + .001f);
        }
        else if constexpr (requires { shape.width; })
        {
            size(Label("Width"), shape.width);
            ImGui::SameLine();
            size(Label("Depth"), shape.depth);
            if constexpr (std::is_same_v<T, primitive::Grid>)
            {
                int divisions[]{int(shape.xDivisions), int(shape.zDivisions)};
                if (ImGui::DragInt2(Label("Divisions X/Z"), divisions, 1, 1, 512, "%d", ImGuiSliderFlags_AlwaysClamp))
                {
                    shape.xDivisions = divisions[0];
                    shape.zDivisions = divisions[1];
                }
            }
        }
        else
        {
            size(Label("Radius"), shape.radius);
            if constexpr (requires { shape.height; })
            {
                ImGui::SameLine();
                size(Label("Height"), shape.height);
                if constexpr (std::is_same_v<T, primitive::Capsule>)
                    shape.height = std::max(shape.height, 2 * shape.radius);
            }
        }
    }, p.shape);
    float rgb[]{p.color.x, p.color.y, p.color.z};
    if (ImGui::ColorEdit3(Label("Color"), rgb, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR))
        p.color = Vector3{std::max(0.f, rgb[0]), std::max(0.f, rgb[1]), std::max(0.f, rgb[2])};
    const bool grid = std::holds_alternative<primitive::Grid>(p.shape);
    ImGui::BeginDisabled(grid);
    int mode = int(grid ? PrimitiveDrawMode::Wire : p.mode);
    ImGui::SetNextItemWidth(120);
    if (ImGui::Combo(Label("Mode"), &mode, Items("Lit\0Unlit\0Wire\0"))) p.mode = PrimitiveDrawMode(mode);
    ImGui::EndDisabled();
}

struct ObjectDesigner::Workspace
{
    ObjectDesigner& app;
    Project project;
    fs::path nextGame, opened;
    std::vector<fs::path> games;
    std::vector<std::string> definitions, models, textures, sounds;
    ObjectData draft;
    std::string baseline, saveId, status;
    std::function<void()> pending;
    bool failed = false, grid = true, guide = true;
    Actor* actor = nullptr;
    MeshComponent* mesh = nullptr;
    PrimitiveComponent* figure = nullptr;
    BillboardComponent* board = nullptr;
    SoundComponent* audio = nullptr;
    std::vector<ParticleComponent*> effects;
    std::vector<PointLightComponent*> lights;
    bool lightGuides = false;
    Cube bounds{};
    Vector3 target = Vector3::Zero;
    float lightAzimuth = -38.66f, lightElevation = 51.33f;
    float yaw = .55f, pitch = .3f, distance = 5;
    gear::ImGuiSystem::PanelHandle panel, controls;

    explicit Workspace(ObjectDesigner& owner) : app(owner), games(FindGames())
    {
        if (!toy::launcher::AssetLaunch::Current().game.empty())
        {
            nextGame = toy::launcher::AssetLaunch::Current().game;
        }
        else if (games.size() == 1)
        {
            nextGame = games.front();
        }
        ShowControls();
        panel = gear::ImGuiSystem::Get(app)->RegisterPanel([this] { Viewport(); });
    }

    void ShowControls()
    {
        controls = gear::RegisterStudioPanel(*gear::ImGuiSystem::Get(app), "ToyKit Object Designer",
            [this] { Controls(); }, [this] { controls.reset(); });
    }

    void Refresh()
    {
        auto paths = project.Paths();
        definitions = paths.Files(GearPaths::Objects, {".json"});
        models = paths.Meshes(GearPaths::Objects);
        auto shared = paths.Meshes(GearPaths::Models);
        models.insert(models.end(), shared.begin(), shared.end());
        textures = paths.AssetFiles(GearPaths::Textures, {".png", ".jpg", ".jpeg", ".bmp"});
        sounds = paths.AssetFiles(GearPaths::SE, {".wav"});
    }

    void Message(std::string message = {}, bool error = false)
    {
        status = std::move(message);
        failed = error;
    }

    bool HasVisual() const
    {
        if (draft.primitive) return figure && figure->IsVisible();
        return draft.IsBillboard() ? board && board->GetTexture() : mesh && mesh->GetMesh();
    }

    void Fit()
    {
        if (!HasVisual())
        {
            return;
        }
        target = Vector3::Transform((bounds.min + bounds.max) * .5f + draft.offset, actor->GetWorldTransform());
        distance = std::max(.1f, (bounds.max - bounds.min).Length() * draft.scale * 1.65f);
    }

    void Transform()
    {
        actor->SetScale(draft.scale);
        actor->SetRotation(Quaternion::FromEulerDegrees(draft.rotation));
        if (draft.IsBillboard())
        {
            ApplyObjectBillboard(*board, draft);
            auto texture = board->GetTexture();
            bounds = draft.BillboardBounds(texture->GetWidth(), texture->GetHeight());
        }
        else if (draft.primitive)
        {
            bounds = draft.PrimitiveBounds();
            ApplyObjectMesh(*figure, draft);
        }
        else
        {
            ApplyObjectMesh(*mesh, draft);
        }
        ApplyObjectShadow(*actor, draft, bounds, true);
    }

    void RefreshEffects()
    {
        app.GetRenderer()->WaitIdle();
        size_t used = 0;
        for (const auto& ref : draft.particles)
        {
            auto* reuse = used < effects.size() ? effects[used] : nullptr;
            if (auto* effect = LoadParticle(app, ref.type).Attach(*actor, ref, reuse))
            {
                if (!reuse)
                {
                    effects.push_back(effect);
                }
                ++used;
            }
        }
        while (effects.size() > used)
        {
            actor->RemoveComponent(effects.back());
            effects.pop_back();
        }
    }

    void Load(ObjectData value, const fs::path& file, bool replaceAsset = false)
    {
        auto* assets = app.GetAssetManager();
        if (value.IsBillboard())
        {
            const auto [textureMount, textureRelative] = assets->SplitPath(value.texture);
            auto texture = assets->GetTexture(textureMount, textureRelative);
            if (!texture)
            {
                throw std::runtime_error("Cannot load texture: " + value.texture);
            }
            app.GetRenderer()->WaitIdle();
            board->SetTexture(texture);
        }
        else if (value.primitive)
        {
            if (!value.primitive->Apply(*figure)) throw std::runtime_error("Cannot create primitive");
        }
        else
        {
            const auto [meshMount, meshRelative] = assets->SplitPath(value.model);
            auto asset = assets->GetMesh(meshMount, meshRelative);
            if (!asset || asset->GetVertexArray().empty())
            {
                throw std::runtime_error("Cannot load mesh: " + value.model);
            }
            app.GetRenderer()->WaitIdle();
            mesh->SetMesh(asset);
            bounds = BoundingVolumeComponent::MeshBounds(asset->GetVertexArray());
        }
        audio->Stop();
        mesh->SetVisible(!value.IsBillboard() && !value.primitive);
        figure->SetVisible(value.primitive.has_value());
        board->SetVisible(value.IsBillboard());
        draft = std::move(value);
        Transform();
        SyncLocalLights(*actor, draft.lights, lights);
        RefreshEffects();
        Fit();
        if (!replaceAsset)
        {
            opened = file;
            baseline = ObjectJson(draft);
        }
        Message();
    }

    void New(const std::string& path, bool texture = false, const ShapeOption* shape = nullptr)
    {
        ObjectData fresh;
        if (shape) fresh.primitive = PrimitiveDesc{shape->shape};
        else if (texture)
        {
            fresh.texture = path;
            fresh.scale = .01f;
        }
        else
        {
            fresh.model = path;
        }
        auto stem = fs::path(path).stem().string();
        if (GearPaths::ValidId(stem))
        {
            fresh.id = stem;
            const auto dir = project.Paths().Directory(GearPaths::Objects);
            for (int suffix = 2; fs::exists(dir / (fresh.id + ".json")); ++suffix)
            {
                fresh.id = stem + std::to_string(suffix);
            }
        }
        Load(fresh, {});
    }

    void SwitchGame()
    {
        Project next{std::exchange(nextGame, {})};
        std::error_code ec;
        if (!next.Paths().EnsureDirectories(ec))
        {
            return Message(ec.message(), true);
        }
        if (actor)
        {
            app.GetRenderer()->WaitIdle();
            audio->Stop();
            actor->DestroyActor();
            app.GetAssetManager()->UnloadData(toy::Mount::Assets);
            app.GetAssetManager()->UnloadData(toy::kit::GearPaths::Root);
        }
        project = next;
        project.Mount(*app.GetAssetManager());
        actor = app.GetActorManager()->Create<Actor>();
        mesh = actor->CreateComponent<MeshComponent>();
        figure = actor->CreateComponent<PrimitiveComponent>();
        figure->SetVisible(false);
        board = actor->CreateComponent<BillboardComponent>();
        audio = actor->CreateComponent<SoundComponent>();
        effects.clear();
        lights.clear();
        draft = {};
        opened.clear();
        baseline = ObjectJson(draft);
        Message();
        Refresh();
        auto launch = std::exchange(toy::launcher::AssetLaunch::Current(), {});
        if (launch.game == project.game)
        {
            auto file = project.Paths().Resolve(launch.logical);
            Load(ReadObject(file), file);
        }
        else if (!definitions.empty())
        {
            auto file = project.Paths().Resolve(definitions.front());
            Load(ReadObject(file), file);
        }
        else if (!models.empty())
        {
            New(models.front());
        }
        else if (!textures.empty())
        {
            New(textures.front(), true);
        }
    }

    bool Dirty() const { return actor && ObjectJson(draft) != baseline; }

    void Save(const std::string& id, bool copy)
    {
        if (!GearPaths::ValidId(id))
        {
            throw std::runtime_error("Use letters, digits and _ starting with a letter.");
        }
        Refresh();
        auto file = copy || opened.empty() ? project.Paths().Directory(GearPaths::Objects) / (id + ".json") : opened;
        for (const auto& path : definitions)
        {
            if (fs::path(path).stem() == id && (copy || project.Paths().Resolve(path) != opened))
            {
                throw std::runtime_error("ID already exists. Choose a different ID.");
            }
        }
        for (const auto& path : {draft.model, draft.texture, draft.sound})
        {
            if (!path.empty() && !fs::is_regular_file(project.Paths().Resolve(path)))
            {
                throw std::runtime_error("Missing asset: " + path);
            }
        }
        auto value = draft;
        value.id = id;
        SaveObject(file, value, copy || opened.empty() ? "" : baseline);
        opened = file;
        draft = value;
        baseline = ObjectJson(draft);
        Refresh();
        Message(Tr("Saved  •  Layout > + Static > Object/") + id);
    }

    template<class F> void Try(F fn)
    {
        try
        {
            fn();
        }
        catch (const std::exception& e)
        {
            Message(e.what(), true);
        }
    }

    void Change(std::function<void()> action)
    {
        if (Dirty())
        {
            pending = std::move(action);
        }
        else
        {
            Try(action);
        }
    }

    // オブジェクト定義のファイル一覧から、編集対象の切り替えと保存を行う。
    void Files()
    {
        if (ImGui::BeginCombo(Label("Game"), project.game.empty() ? Tr("Select game...") : Utf8(project.game.filename()).c_str()))
        {
            if (ImGui::IsWindowAppearing())
            {
                games = FindGames();
            }
            for (const auto& game : games)
            {
                if (ImGui::Selectable(Utf8(game.filename()).c_str(), game == project.game) && game != project.game)
                {
                    Change([this, game] { nextGame = game; });
                }
            }
            ImGui::EndCombo();
        }
        if (!actor)
        {
            ImGui::TextWrapped("%s", Tr("Create a KitGear folder in the Game or Sandbox project and reopen the Game list."));
            return;
        }
        if (ImGui::BeginCombo(Label("Object"), opened.empty() ? Tr("New object") : draft.id.c_str()))
        {
            if (ImGui::IsWindowAppearing())
            {
                Refresh();
            }
            if (definitions.empty())
            {
                ImGui::TextDisabled("%s", Tr("No saved objects"));
            }
            for (const auto& path : definitions)
            {
                const auto file = project.Paths().Resolve(path);
                if (ImGui::Selectable(path.c_str(), opened == file))
                {
                    Change([this, file] { Load(ReadObject(file), file); });
                }
            }
            ImGui::EndCombo();
        }
        if (gear::editor::FileButton(Label("New"), gear::editor::Action::First))
        {
            ImGui::OpenPopup(Label("Choose asset"));
        }
        if (ImGui::BeginPopup(Label("Choose asset")))
        {
            if (ImGui::IsWindowAppearing())
            {
                Refresh();
            }
            auto choose = [&](const char* label, const auto& paths, bool texture) {
                if (!ImGui::BeginMenu(label, !paths.empty()))
                {
                    return;
                }
                for (const auto& path : paths)
                {
                    if (ImGui::Selectable(path.c_str()))
                    {
                        Change([this, path, texture] { New(path, texture); });
                    }
                }
                ImGui::EndMenu();
            };
            if (ImGui::BeginMenu(Label("Primitive")))
            {
                for (const auto& option : shapes)
                    if (ImGui::MenuItem(option.name))
                        Change([this, shape = &option] { New(shape->name, false, shape); });
                ImGui::EndMenu();
            }
            choose(Label("Mesh"), models, false);
            choose(Label("Texture"), textures, true);
            ImGui::EndPopup();
        }
        ImGui::BeginDisabled(!HasVisual());
        if (gear::editor::FileButton(Label("Save"), gear::editor::Action::NextSave))
        {
            Try([&] { Save(draft.id, false); });
        }
        ImGui::SetItemTooltip("%s", Tr("New objects are saved as <ID>.json in the configured folder.\nA backup is made before overwriting."));
        if (gear::editor::FileButton(Label("Save As...")))
        {
            saveId.clear();
            Message();
            ImGui::OpenPopup(Label("Save As"));
        }
        ImGui::EndDisabled();
        ImGui::BeginDisabled(opened.empty());
        if (gear::editor::FileButton(Label("Reload")))
        {
            Change([this] { Load(ReadObject(opened), opened); });
        }
        ImGui::EndDisabled();
        if (ImGui::BeginPopupModal(Label("Save As"), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::InputText(Label("New ID"), &saveId);
            ImGui::Text("%s/%s.json", Utf8(project.Paths().Directory(GearPaths::Objects).lexically_relative(project.game)).c_str(), saveId.c_str());
            if (failed)
            {
                ImGui::TextWrapped("%s", status.c_str());
            }
            if (ImGui::Button(Label("Create")))
            {
                Try([&] { Save(saveId, true); ImGui::CloseCurrentPopup(); });
            }
            ImGui::SameLine();
            if (ImGui::Button(Label("Cancel")))
            {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        if (pending && !ImGui::IsPopupOpen(Label("Unsaved changes")))
        {
            ImGui::OpenPopup(Label("Unsaved changes"));
        }
        if (ImGui::BeginPopupModal(Label("Unsaved changes"), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted(Tr("Discard unsaved edits?"));
            if (ImGui::Button(Label("Discard")))
            {
                ImGui::CloseCurrentPopup();
                Try(std::exchange(pending, {}));
            }
            ImGui::SameLine();
            if (ImGui::Button(Label("Cancel")))
            {
                pending = {};
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        ImGui::BeginDisabled(!opened.empty());
        ImGui::InputText("ID", &draft.id);
        ImGui::EndDisabled();
        if (opened.empty() && !GearPaths::ValidId(draft.id))
        {
            ImGui::TextDisabled("%s", Tr("ID: letters, digits and _ starting with a letter"));
        }
        if (Dirty())
        {
            ImGui::TextColored({1,.8f,.35f,1}, "%s", Tr("Unsaved changes"));
        }
    }

    bool Pick(const char* label, const std::vector<std::string>& items, std::string& current, bool optional)
    {
        bool changed = false;
        if (ImGui::BeginCombo(label, current.empty() ? Tr("None") : current.c_str()))
        {
            if (ImGui::IsWindowAppearing())
            {
                Refresh();
            }
            if (optional && ImGui::Selectable(Label("None"), current.empty()))
            {
                current.clear();
                changed = true;
            }
            for (const auto& path : items)
            {
                if (ImGui::Selectable(path.c_str(), path == current))
                {
                    current = path;
                    changed = true;
                }
            }
            ImGui::EndCombo();
        }
        return changed;
    }

    // 選択したオブジェクトの種類に応じて、保存対象になるプロパティを切り替える。
    void Inspector()
    {
        const bool image = draft.IsBillboard();
        ImGui::SeparatorText(draft.primitive ? Tr("Primitive") : image ? Tr("Billboard") : Tr("Mesh"));
        auto value = draft;
        if (value.primitive)
        {
            EditPrimitive(*value.primitive);
            if (value.primitive != draft.primitive && value.primitive->Apply(*figure))
                draft.primitive = value.primitive;
        }
        else if (image ? Pick(Label("Texture"), textures, value.texture, false) : Pick(Label("Model"), models, value.model, false))
        {
            Try([&] { Load(value, opened, true); });
        }
        if (!HasVisual())
        {
            return;
        }
        auto xyz = [](const char* label, Vector3& v, float speed, bool positive = false) {
            float data[]{v.x, v.y, v.z};
            if (!ImGui::DragFloat3(label, data, speed, positive ? .001f : 0, positive ? 10000.f : 0,
                                   "%.3f", positive ? ImGuiSliderFlags_AlwaysClamp : 0))
            {
                return false;
            }
            v = Vector3(data[0], data[1], data[2]);
            return true;
        };
        ImGui::DragFloat(Label("Scale"), &draft.scale, .001f, .0001f, 10000, "%.4f", ImGuiSliderFlags_AlwaysClamp);
        if (image)
        {
            int facing = static_cast<int>(draft.facing);
            if (ImGui::Combo(Label("Facing"), &facing, Items("YAxis\0CameraFacing\0ScreenAligned\0")))
            {
                draft.facing = static_cast<BillboardFacing>(facing);
            }
            int pivot = static_cast<int>(draft.pivot);
            if (ImGui::Combo(Label("Pivot"), &pivot, Items("Center\0BottomCenter\0")))
            {
                draft.pivot = static_cast<BillboardComponent::Pivot>(pivot);
                Transform();
                Fit();
            }
            int shading = static_cast<int>(draft.shading);
            if (ImGui::Combo(Label("Shading"), &shading, Items("Unlit\0SimpleLit\0")))
            {
                draft.shading = static_cast<BillboardComponent::Shading>(shading);
            }
            ImGui::Checkbox(Label("Fog"), &draft.fog);
            ImGui::SameLine();
            ImGui::Checkbox(Label("Alpha mask"), &draft.alphaMask);
            xyz(Label("Image offset"), draft.offset, .5f);
        }
        else
        {
            xyz(Label("Rotation (deg)"), draft.rotation, .5f);
            xyz(Label("Visual offset"), draft.offset, .01f);
            const bool lit = !draft.primitive || figure->GetDrawMode() == PrimitiveDrawMode::Lit;
            ImGui::BeginDisabled(!lit);
            ImGui::Checkbox(Label("Toon"), &draft.toon);
            ImGui::SameLine();
            ImGui::Checkbox(Label("Shadow"), &draft.shadow);
            if (ImGui::CollapsingHeader(Label("Outline")))
            {
                auto& line = draft.outline;
                ImGui::DragFloat(Label("Factor"), &line.factor, .001f, 1, 2, "%.3f", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SetItemTooltip("%s", Tr("Set to 1 to hide the outline."));
                auto color = [](const char* label, Vector3& v) {
                    float rgb[]{v.x, v.y, v.z};
                    if (ImGui::ColorEdit3(label, rgb))
                    {
                        v = Vector3(rgb[0], rgb[1], rgb[2]);
                    }
                };
                color(Label("Start color"), line.start);
                ImGui::DragFloat(Label("Cycle (sec)"), &line.cycleSec, .01f, 0, 60, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SetItemTooltip("%s", Tr("Set to 0 to keep the outline at the start color."));
                if (line.cycleSec > 0)
                {
                    color(Label("End color"), line.end);
                }
            }
        }
        if (!image) ImGui::EndDisabled();
        ImGui::Checkbox(Label("Simple shadow"), &draft.simpleShadow);
        ImGui::SetItemTooltip("%s", Tr("Shows a simple shadow. In game it follows the terrain; in preview it sits at the object's bottom."));
        if (draft.simpleShadow)
        {
            int mode = static_cast<int>(draft.shadowMode);
            if (ImGui::Combo(Label("Shadow mode"), &mode, Items("Contact\0Directional\0")))
            {
                draft.shadowMode = static_cast<SimpleShadowMode>(mode);
            }
            if (draft.shadowMode == SimpleShadowMode::Directional)
            {
                ImGui::SliderFloat(Label("Max stretch"), &draft.maxStretch, 1.f, 8.f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                if (ImGui::TreeNode(Label("Preview light")))
                {
                    ImGui::TextDisabled("%s", Tr("Preview only / not saved"));
                    bool changed = ImGui::SliderFloat(Label("Azimuth"), &lightAzimuth, -180.f, 180.f, "%.0f deg", ImGuiSliderFlags_AlwaysClamp);
                    changed |= ImGui::SliderFloat(Label("Elevation"), &lightElevation, 0.f, 90.f, "%.0f deg", ImGuiSliderFlags_AlwaysClamp);
                    if (changed)
                    {
                        const float a = Math::ToRadians(lightAzimuth);
                        const float e = Math::ToRadians(lightElevation);
                        const Vector3 source(std::sin(a) * std::cos(e), std::sin(e), std::cos(a) * std::cos(e));
                        app.GetRenderer()->GetLightingManager()->SetLightDirection(source, Vector3::Zero);
                    }
                    ImGui::TreePop();
                }
            }
            ImGui::DragFloat(Label("Shadow scale"), &draft.shadowScale, .01f, .01f, 10.f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SliderFloat(Label("Shadow alpha"), &draft.shadowAlpha, 0.f, 1.f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        }
        Transform();
        if (ImGui::CollapsingHeader(Label("Box collider"), ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::Checkbox(Label("Wall"), &draft.wall); ImGui::SameLine();
            ImGui::Checkbox(Label("Ground"), &draft.ground); ImGui::SameLine();
            ImGui::Checkbox(Label("Ceiling"), &draft.ceiling);
            ImGui::Checkbox(Label("Gravity"), &draft.gravity);
            ImGui::SetItemTooltip("%s", Tr("Falls to the ground by gravity in game. Stays at the origin in preview."));
            if (!(draft.wall || draft.ground || draft.ceiling || draft.gravity))
            {
                ImGui::TextDisabled("%s", Tr("Display only"));
            }
            xyz(Label("Box offset"), draft.boxOffset, .01f);
            xyz(Label("Box scale"), draft.boxScale, .01f, true);
            if (ImGui::Button(image ? Label("Fit to image") : Label("Fit to mesh")))
            {
                draft.boxOffset = Vector3::Zero;
                draft.boxScale = Vector3::One;
            }
            ImGui::SameLine();
            ImGui::Checkbox(Label("Show box"), &guide);
        }
        if (ImGui::CollapsingHeader(Label("Spatial sound")))
        {
            if (Pick("WAV", sounds, draft.sound, true))
            {
                audio->Stop();
            }
            if (ImGui::SliderFloat(Label("Volume"), &draft.volume, 0, 1))
            {
                audio->SetVolume(draft.volume);
            }
            if (ImGui::Checkbox(Label("Loop"), &draft.loop))
            {
                audio->SetLoop(draft.loop);
            }
            ImGui::BeginDisabled(draft.sound.empty());
            if (ImGui::Button(Label("Preview")))
            {
                audio->Stop();
                const auto [mount, path] = app.GetAssetManager()->SplitPath(draft.sound);
                audio->SetSound(mount, path);
                audio->SetVolume(draft.volume);
                audio->SetLoop(draft.loop);
                audio->Play();
                if (!audio->IsPlaying())
                {
                    Message(Tr("Cannot preview WAV. Check the file and audio device."), true);
                }
            }
            ImGui::SameLine();
            if (ImGui::Button(Label("Stop")))
            {
                audio->Stop();
            }
            ImGui::EndDisabled();
        }
        ImGui::SeparatorText(Tr("Lights"));
        ImGui::Checkbox(Label("Light guides"), &lightGuides);
        bool changed = false;
        if (ImGui::Button(Label("Add point light")))
        {
            draft.lights.push_back({.name = "Point"});
            changed = true;
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("Add spot light")))
        {
            draft.lights.push_back({.name = "Spot", .type = LocalLightType::Spot,
                                    .position = Vector3(0, 3, 0), .target = Vector3::Zero});
            changed = true;
        }
        for (size_t i = 0; i < draft.lights.size(); ++i)
        {
            ImGui::PushID(static_cast<int>(i));
            bool remove = false;
            if (ImGui::TreeNode(Label("Light"), "%zu  %s", i + 1, draft.lights[i].name.c_str()))
            {
                changed |= gear::EditLocalLight(draft.lights[i]);
                remove = toy::kit::gear::editor::DangerButton(Label("Remove light"));
                ImGui::TreePop();
            }
            ImGui::PopID();
            if (remove)
            {
                draft.lights.erase(draft.lights.begin() + i);
                changed = true;
                break;
            }
        }
        if (changed) SyncLocalLights(*actor, draft.lights, lights);
        if (gear::EditParticles(app, draft.particles, false))
        {
            RefreshEffects();
        }
    }

    float Width() const
    {
        return std::min(450.f, ImGui::GetIO().DisplaySize.x * .49f);
    }

    void Controls()
    {
        if (!gear::ImGuiSystem::Get(app)->HasEditorWindow())
        {
            const auto size = ImGui::GetIO().DisplaySize;
            ImGui::SetNextWindowPos({size.x - Width(), 0});
            ImGui::SetNextWindowSize({Width(), size.y});
        }
        if (ImGui::Begin("Object Designer", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                         ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings))
        {
            ImGui::TextColored({.4f,.86f,.8f,1}, "%s", Tr("OBJECT DESIGNER"));
            ImGui::SetNextItemWidth(-90);
            Files();
            if (!status.empty())
            {
                ImGui::PushStyleColor(ImGuiCol_Text, failed ? ImVec4(1,.55f,.4f,1) : ImVec4(.4f,.9f,.7f,1));
                ImGui::TextWrapped("%s", status.c_str());
                ImGui::PopStyleColor();
            }
            if (actor)
            {
                Inspector();
            }
        }
        ImGui::End();
    }

    void Viewport()
    {
        if (gear::ImGuiSystem::Get(app)->IsEditorHidden())
        {
            return;
        }
        const auto& io = ImGui::GetIO();
        const auto size = io.DisplaySize;
        if (size.x <= 0 || size.y <= 0)
        {
            return;
        }
        const float width = controls && !gear::ImGuiSystem::Get(app)->HasEditorWindow() ? Width() : 0;
        ImGui::SetNextWindowPos({0,0});
        ImGui::SetNextWindowSize({size.x - width, size.y});
        if (ImGui::Begin(Label("Object preview"), nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                         ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings))
        {
            if (!controls && ImGui::Button(Label("Controls (F10)")))
            {
                ShowControls();
            }
            if (ImGui::Button(draft.IsBillboard() ? Label("Frame image") : Label("Frame mesh")))
            {
                Fit();
            }
            ImGui::SameLine();
            ImGui::Checkbox(Label("Grid"), &grid);
            ImGui::SameLine();
            ImGui::TextDisabled("%s", Tr("Drag to orbit  /  Scroll to zoom"));
            auto area = ImGui::GetContentRegionAvail();
            ImGui::InvisibleButton("Orbit", {std::max(1.f, area.x), std::max(1.f, area.y)});
            if (ImGui::IsItemActive())
            {
                yaw += io.MouseDelta.x * .01f;
                pitch = std::clamp(pitch + io.MouseDelta.y * .01f, -1.54f, 1.54f);
            }
            if (ImGui::IsItemHovered())
            {
                distance = std::max(.05f, distance * std::pow(.85f, io.MouseWheel));
            }
            const Vector3 dir(std::sin(yaw)*std::cos(pitch), std::sin(pitch), std::cos(yaw)*std::cos(pitch));
            auto view = Matrix4::CreateLookAt(target + dir * distance, target, Vector3::UnitY);
            auto* renderer = app.GetRenderer();
            app.GetCameraManager()->SetManualView(view);
            auto proj = renderer->GetProjectionMatrix();
            proj.mat[2][0] = -width / size.x;
            renderer->SetProjectionMatrix(proj);
            studio::PreviewGuides world{view, proj, size, ImGui::GetWindowDrawList()};
            if (grid)
            {
                world.Grid(std::min(50.f, distance));
                world.Axes();
            }
            if (actor && lightGuides)
                for (const auto& light : draft.lights) gear::DrawLightGuide(world, light, actor->GetWorldTransform());
            if (HasVisual() && guide)
            {
                studio::PreviewGuides local{actor->GetWorldTransform() * view, proj, size, world.draw};
                local.Box(draft.Bounds(bounds), draft.wall || draft.ground || draft.ceiling || draft.gravity ?
                          IM_COL32(85,226,255,230) : IM_COL32(190,200,210,90));
            }
        }
        ImGui::End();
    }
};

ObjectDesigner::ObjectDesigner() = default;
ObjectDesigner::~ObjectDesigner() = default;

void ObjectDesigner::InitGame()
{
    GetRenderer()->SetClearColor(Vector3(.07f, .095f, .13f));
    GetRenderer()->GetLightingManager()->SetAmbientColor(Vector3(.65f,.65f,.65f));
    GetRenderer()->GetLightingManager()->SetDirectionalLight({
        .Position = Vector3(-4,8,5), .DiffuseColor = Vector3(.65f,.62f,.58f), .SpecColor = Vector3(.2f,.2f,.2f)});
    mWorkspace = std::make_unique<Workspace>(*this);
}

void ObjectDesigner::UpdateGame(float)
{
    studio::UpdateControlsShortcut(*this, mWorkspace->controls, [this] { mWorkspace->ShowControls(); });
    if (!mWorkspace->nextGame.empty())
    {
        mWorkspace->Try([this] { mWorkspace->SwitchGame(); });
    }
}

void ObjectDesigner::ShutdownGame() { mWorkspace.reset(); }
} // namespace object_designer
