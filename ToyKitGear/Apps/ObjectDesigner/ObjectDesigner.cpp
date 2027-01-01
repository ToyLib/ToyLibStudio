#include "KitWorld/Object/ObjectJson.h"
#include "../Common/InteractionEditor.h"
#include "../Common/RenderingPreview.h"
#include "Graphics/Billboard/BillboardComponent.h"
#include "Graphics/Mesh/PrimitiveComponent.h"
#include "KitWorld/Light/LocalLightRuntime.h"
#include "Engine/Core/Application.h"
#include "KitWorld/Particle/ParticleRuntime.h"
#include "KitWorld/Particle/ParticleJson.h"
#include "GearUI/Theme.h"
#include "KitStudio/Asset/AssetReferences.h"
#include "GearEditor/Environment/ParticleEditor.h"
#include "GearEditor/Environment/LocalLightEditor.h"

#include "Camera/CameraManager.h"
#include "Common/DesignerControls.h"
#include "AssetDesigner/Editor.h"
#include "Common/Project.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "GearEditor/PreviewGuides.h"
#include "KitWorld/Object/ObjectRuntime.h"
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
            if (ImGui::Selectable(Label(entry.name), active) && !active)
            {
                p.shape = entry.shape;
            }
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
            {
                shape.size = Vector3{std::max(.001f, xyz[0]), std::max(.001f, xyz[1]), std::max(.001f, xyz[2])};
            }
        }
        else if constexpr (std::is_same_v<T, primitive::Ring>)
        {
            if (number(Label("Inner radius"), shape.innerRadius, .05f, 0))
            {
                shape.innerRadius = std::min(shape.innerRadius, std::max(0.f, shape.outerRadius - .001f));
            }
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
                {
                    shape.height = std::max(shape.height, 2 * shape.radius);
                }
            }
        }
    }, p.shape);
    float rgb[]{p.color.x, p.color.y, p.color.z};
    if (ImGui::ColorEdit3(Label("Color"), rgb, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR))
    {
        p.color = Vector3{std::max(0.f, rgb[0]), std::max(0.f, rgb[1]), std::max(0.f, rgb[2])};
    }
    const bool grid = std::holds_alternative<primitive::Grid>(p.shape);
    ImGui::BeginDisabled(grid);
    int mode = int(grid ? PrimitiveDrawMode::Wire : p.mode);
    ImGui::SetNextItemWidth(120);
    if (ImGui::Combo(Label("Mode"), &mode, Items("Lit\0Unlit\0Wire\0")))
    {
        p.mode = PrimitiveDrawMode(mode);
    }
    ImGui::EndDisabled();
}

struct Workspace final : studio::assets::Editor
{
    toy::Application& app;
    Project project;
    fs::path opened;
    studio::assets::History<ObjectDesc> history;
    std::vector<std::string> models, textures, sounds;
    gear::RenderingPreview renderingPreview;
    ObjectDesc draft;
    ObjectDesc baseline;
    std::string saveId, status;
    std::function<void()> pending;
    bool failed{}, grid{true}, guide{true};
    Actor* actor{};
    MeshComponent* mesh{};
    PrimitiveComponent* figure{};
    BillboardComponent* board{};
    SoundComponent* audio{};
    std::vector<ParticleComponent*> effects;
    std::vector<PointLightComponent*> lights;
    bool lightGuides{};
    Cube bounds{};
    Vector3 target{};
    float lightAzimuth{-38.66f}, lightElevation{51.33f};
    float yaw{.55f}, pitch{.3f}, distance{5};
    gear::ImGuiSystem::PanelHandle panel, controls;

    Workspace(toy::Application& owner, const studio::Project& selected) : app(owner), project(selected) {}

    void Start(const studio::assets::Key& key) override
    {
        Resume();
        Try([&] {
            if (!key.logical.empty())
            {
                auto file = project.Paths().JsonSource(toy::kit::DefinitionPaths::Objects, key.logical);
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
        });
        if (!key.logical.empty() && File() != key.logical)
        {
            throw std::runtime_error(status);
        }
    }

    void Tick(float) override
    {
        studio::UpdateControlsShortcut(app, controls, [this] { ShowControls(); });
    }

    void ResetHistory() override { history.Reset(draft); }

    fs::path File() const override
    {
        return project.Paths().Logical(opened);
    }

    void Commands() override
    {
        Changes(history, draft, [&](const auto& value) {
            Try([&] { Load(value, opened, true); });
        });
    }

    void Suspend() override
    {
        controls.reset();
        panel.reset();
        if (actor && audio)
        {
            audio->Stop();
        }
        studio::assets::ReleaseActor(actor);
    }

    void Resume() override
    {
        studio::assets::DefaultLighting(app);
        actor = app.GetActorManager()->Create<Actor>();
        mesh = actor->CreateComponent<MeshComponent>();
        figure = actor->CreateComponent<PrimitiveComponent>();
        figure->SetVisible(false);
        board = actor->CreateComponent<BillboardComponent>();
        audio = actor->CreateComponent<SoundComponent>();
        effects.clear();
        lights.clear();
        Refresh();
        if (draft.primitive || draft.IsBillboard() || !draft.model.empty())
        {
            auto savedDistance = distance;
            Try([&] { Load(draft, opened, true); });
            distance = savedDistance;
            if (previewChanged && !failed && effects.size() != draft.particles.size())
            {
                Message("Cannot rebuild particle preview", true);
            }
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
        renderingPreview.Scan(paths);
        models = paths.Meshes(toy::kit::DefinitionPaths::Objects);
        auto shared = paths.Meshes(toy::kit::DefinitionPaths::Models);
        models.insert(models.end(), shared.begin(), shared.end());
        textures = paths.AssetFiles(toy::kit::DefinitionPaths::Textures, {".png", ".jpg", ".jpeg", ".bmp"});
        sounds = paths.AssetFiles(toy::kit::DefinitionPaths::SE, {".wav"});
    }

    void Message(std::string message = {}, bool error = false)
    {
        status = std::move(message);
        failed = error;
    }

    bool HasVisual() const
    {
        if (draft.primitive)
        {
            return figure && figure->IsVisible();
        }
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
        if (draft.useSceneRendering)
        {
            MeshComponent& visual = draft.primitive ? static_cast<MeshComponent&>(*figure) : *mesh;
            renderingPreview.Rendering().defaults.Apply(visual);
        }
        ApplyObjectShadow(*actor, draft, bounds, true);
    }

    bool UsesParticle(const std::string& id) const override
    {
        return std::ranges::any_of(draft.particles, [&](const auto& ref) { return ref.type == id; });
    }

    void RefreshEffects()
    {
        app.GetRenderer()->WaitIdle();
        size_t used = 0;
        for (const auto& ref : draft.particles)
        {
            auto* reuse = used < effects.size() ? effects[used] : nullptr;
            if (auto* effect = AttachParticle(*actor, LoadParticle(project.Paths(), ref.type), ref, reuse))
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

    void Load(ObjectDesc value, const fs::path& file, bool replaceAsset = false)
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
            if (!ApplyPrimitive(*figure, *value.primitive))
            {
                throw std::runtime_error("Cannot create primitive");
            }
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
            baseline = draft;
            history = {};
        }
        Message();
    }

    void New(const std::string& path, bool texture = false, const ShapeOption* shape = nullptr)
    {
        ObjectDesc fresh;
        if (shape)
        {
            fresh.primitive = PrimitiveDesc{shape->shape};
        }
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
        if (toy::kit::DefinitionPaths::ValidId(stem))
        {
            fresh.id = stem;
            const auto dir = project.Paths().Directory(toy::kit::DefinitionPaths::Objects);
            for (int suffix = 2; fs::exists(dir / toy::kit::DefinitionPaths::JsonFile(fresh.id)); ++suffix)
            {
                fresh.id = stem + std::to_string(suffix);
            }
        }
        Load(fresh, {});
        ChangedDocument();
    }

    bool Dirty() const override
    {
        return studio::assets::NeedsSave(!opened.empty(), draft.primitive || draft.IsBillboard() || !draft.model.empty(),
                                         draft != baseline);
    }

    void Save(const std::string& id, bool copy)
    {
        const auto paths = project.Paths();
        const DefinitionFiles files(paths, toy::kit::DefinitionPaths::Objects);
        const auto file = files.Destination(paths, id, copy ? fs::path{} : opened);
        ValidateReferences(paths, draft);
        auto value = draft;
        // 保存が成功するまでは、切り替え前の個別設定を編集中の値として保持する。
        if (value.useSceneRendering)
        {
            value.toon = false;
            value.outline = {};
        }
        value.id = id;
        beforeSave(file);
        SaveObject(paths, file, value, copy || opened.empty() ? nullptr : &baseline);
        opened = file;
        draft = value;
        baseline = draft;
        ChangedDocument();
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
        ImGui::TextUnformatted(opened.empty() ? Tr("New") : Utf8(opened.filename()).c_str());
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
                {
                    if (ImGui::MenuItem(option.name))
                    {
                        Change([this, shape = &option] { New(shape->name, false, shape); });
                    }
                }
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
        if (ImGui::BeginPopupModal(Label("Save As"), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::InputText(Label("New ID"), &saveId);
            ImGui::Text("%s/%s.json", Utf8(project.Paths().Directory(toy::kit::DefinitionPaths::Objects).lexically_relative(project.game)).c_str(), saveId.c_str());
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
        if (opened.empty() && !toy::kit::DefinitionPaths::ValidId(draft.id))
        {
            ImGui::TextDisabled("%s", Tr("ID: letters, digits and _ starting with a letter"));
        }
        if (Dirty())
        {
            ImGui::TextColored(toy::kit::gear::theme::Warning(), "%s", Tr("Unsaved changes"));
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
            if (value.primitive != draft.primitive && ApplyPrimitive(*figure, *value.primitive))
            {
                draft.primitive = value.primitive;
            }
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
                draft.pivot = static_cast<BillboardPivot>(pivot);
                Transform();
                Fit();
            }
            int shading = static_cast<int>(draft.shading);
            if (ImGui::Combo(Label("Shading"), &shading, Items("Unlit\0SimpleLit\0")))
            {
                draft.shading = static_cast<BillboardShading>(shading);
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
            ImGui::Checkbox(Label("Shadow"), &draft.shadow);
            ImGui::Checkbox(Label("Use scene rendering"), &draft.useSceneRendering);
            if (draft.useSceneRendering)
            {
                if (draft.toon || draft.outline != ObjectOutline{})
                {
                    ImGui::TextWrapped("%s", Tr("Saving removes local toon and outline settings. Turn this off before saving to restore them."));
                }
                renderingPreview.Draw();
            }
            else
            {
                ImGui::Checkbox(Label("Toon"), &draft.toon);
            }
            if (!draft.useSceneRendering && ImGui::CollapsingHeader(Label("Outline")))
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
        if (!image)
        {
            ImGui::EndDisabled();
        }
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
            if (ImGui::Button(Label("Preview##Audio")))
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
        if (changed)
        {
            SyncLocalLights(*actor, draft.lights, lights);
        }
        for (size_t i = 0; i < draft.particles.size(); ++i)
        {
            ImGui::PushID(static_cast<int>(i));
            ParticleLink(draft.particles[i].type);
            ImGui::PopID();
        }
        if (gear::EditParticles(project.Paths(), draft.particles, false))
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
            ImGui::TextColored(toy::kit::gear::theme::Accent(), "%s", Tr("OBJECT DESIGNER"));
            ImGui::SetNextItemWidth(-90);
            Files();
            if (!status.empty())
            {
                ImGui::PushStyleColor(ImGuiCol_Text, failed ? toy::kit::gear::theme::Error() : toy::kit::gear::theme::Accent());
                ImGui::TextWrapped("%s", status.c_str());
                ImGui::PopStyleColor();
            }
            if (actor && ImGui::BeginTabBar("Settings"))
            {
                if (ImGui::BeginTabItem(Label("Settings")))
                {
                    if (ImGui::BeginChild("ObjectSettings"))
                    {
                        Inspector();
                    }
                    ImGui::EndChild();
                    ImGui::EndTabItem();
                }
                if (HasVisual() && ImGui::BeginTabItem(Label("Interaction")))
                {
                    if (ImGui::BeginChild("ObjectInteraction"))
                    {
                        gear::EditInteraction(draft.interaction, InteractionKind::Collect, &project.Paths());
                    }
                    ImGui::EndChild();
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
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
        studio::assets::PlacePreview(size, width);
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
            const auto view = studio::assets::Orbit(app, target, yaw, pitch, distance);
            const auto proj = studio::assets::Projection(app, size, studio::assets::Sidebar(), width);
            studio::PreviewGuides world{view, proj, size, ImGui::GetWindowDrawList()};
            if (grid)
            {
                world.Grid(std::min(50.f, distance));
                world.Axes();
            }
            if (actor && lightGuides)
            {
                for (const auto& light : draft.lights)
                {
                    gear::DrawLightGuide(world, light, actor->GetWorldTransform());
                }
            }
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


} // namespace object_designer

studio::assets::Tool studio::assets::MakeObject(toy::Application& app, const studio::Project& project)
{
    return std::make_unique<object_designer::Workspace>(app, project);
}
