#include "Launcher/AssetLaunch.h"
#include "Camera/CameraManager.h"
#include "Common/DesignerControls.h"
#include "Entry.h"
#include "Common/Project.h"
#include "KitStudio/GearPaths.h"
#include "GearEditor/PreviewGuides.h"
#include "GearEditor/Environment/LocalLightEditor.h"
#include "Graphics/Mesh/PrimitiveComponent.h"
#include "KitParticle/ParticleDefinition.h"
#include "ToyLib.h"
#include "GearUI/ImGuiSystem.h"
#include "GearUI/EditorUI.h"
#include "Graphics/Effect/ParticleComponent.h"
#include "Render/LightingManager.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <functional>
#include "GearUI/Text.h"

using toy::kit::gear::Label;
using toy::kit::gear::Tr;

namespace gear = toy::kit::gear;

namespace particle_designer {
namespace fs = std::filesystem;
using namespace toy;
using namespace toy::kit;
using studio::Utf8;
using studio::FindGames;
using studio::Project;

struct ParticleDesigner::Workspace
{
    ParticleDesigner& app;
    Project project;
    fs::path nextGame, opened;
    std::vector<fs::path> games;
    std::vector<std::string> definitions, textures;
    ParticleDefinition draft;
    std::string baseline, saveId, status;
    std::function<void()> pending;
    bool failed = false, grid = true;
    Actor* actor = nullptr;
    ParticleComponent* preview = nullptr;
    PrimitiveComponent* floor = nullptr;
    bool lightGuides = true;
    bool showFloor = true;
    Vector3 target = Vector3::Zero;
    float yaw = .55f, pitch = .3f, distance = 5;
    gear::ImGuiSystem::PanelHandle panel, controls;

    explicit Workspace(ParticleDesigner& owner) : app(owner), games(FindGames())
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
        controls = gear::RegisterStudioPanel(*gear::ImGuiSystem::Get(app), "ToyKit Particle Designer",
            [this] { Controls(); }, [this] { controls.reset(); });
    }

    void Refresh()
    {
        auto paths = project.Paths();
        definitions = paths.Files(GearPaths::Particles, {".json"});
        textures = paths.Files(GearPaths::Textures, {".png", ".jpg", ".jpeg", ".bmp"});
    }

    void Message(std::string message = {}, bool error = false)
    {
        status = std::move(message);
        failed = error;
    }

    void RemovePreview()
    {
        if (!preview)
        {
            return;
        }
        app.GetRenderer()->WaitIdle();
        actor->RemoveComponent(preview);
        preview = nullptr;
    }

    void Play()
    {
        if (preview)
        {
            app.GetRenderer()->WaitIdle();
        }
        floor->SetVisible(showFloor && draft.light.has_value());
        floor->SetLocalPositon(draft.desc.emission.offset - Vector3::UnitY);
        auto* next = draft.Attach(*actor, {}, preview);
        if (!next)
        {
            RemovePreview();
        }
        preview = next;
        if (!preview)
        {
            Message(Tr("Select a readable texture in the texture directory."), true);
        }
        else
        {
            Message();
        }
    }

    void Fit()
    {
        target = draft.desc.emission.offset;
        distance = draft.desc.mode == ParticleMode::SnowField ? draft.desc.field.extent.Length() :
            std::max(4.f, draft.desc.particle.size * 3 + draft.desc.motion.spread * draft.desc.particle.lifetime);
    }

    void Load(ParticleDefinition value, const fs::path& file)
    {
        draft = std::move(value);
        opened = file;
        baseline = ParticleJson(draft);
        Fit();
        Play();
    }

    void New()
    {
        Refresh();
        ParticleDefinition fresh;
        if (!textures.empty())
        {
            fresh.texture = textures.front();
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
            RemovePreview();
            actor->DestroyActor();
            app.GetAssetManager()->UnloadData(toy::Mount::Assets);
            app.GetAssetManager()->UnloadData(toy::kit::GearPaths::Root);
        }
        project = next;
        project.Mount(*app.GetAssetManager());
        actor = app.GetActorManager()->Create<Actor>();
        floor = actor->CreateComponent<PrimitiveComponent>();
        floor->SetPlane(30, 30);
        floor->SetColor(Vector3(.35f, .35f, .35f));
        floor->SetVisible(false);
        draft = {};
        opened.clear();
        baseline = ParticleJson(draft);
        Message();
        Refresh();
        auto launch = std::exchange(toy::launcher::AssetLaunch::Current(), {});
        if (launch.game == project.game)
        {
            auto file = project.Paths().Resolve(launch.logical);
            Load(ReadParticle(file), file);
        }
        else if (!definitions.empty())
        {
            auto file = project.Paths().Resolve(definitions.front());
            Load(ReadParticle(file), file);
        }
        else
        {
            New();
        }
    }

    bool Dirty() const { return actor && ParticleJson(draft) != baseline; }

    void Save(const std::string& id, bool copy)
    {
        if (!GearPaths::ValidId(id))
        {
            throw std::runtime_error(Tr("Use letters, digits and _ starting with a letter."));
        }
        Refresh();
        auto file = copy || opened.empty() ? project.Paths().Directory(GearPaths::Particles) / (id + ".json") : opened;
        for (const auto& path : definitions)
        {
            if (fs::path(path).stem() == id && (copy || project.Paths().Resolve(path) != opened))
            {
                throw std::runtime_error(Tr("ID already exists. Choose a different ID."));
            }
        }
        if (!fs::is_regular_file(project.Paths().Resolve(draft.texture)))
        {
            throw std::runtime_error(Tr("Missing texture: ") + draft.texture);
        }
        auto value = draft;
        value.id = id;
        SaveParticle(file, value, copy || opened.empty() ? "" : baseline);
        opened = file;
        draft = value;
        baseline = ParticleJson(draft);
        Refresh();
        Message(Tr("Saved  •  Layout > + Particle > ") + id);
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

    // パーティクル定義の読み込みと保存を扱い、プレビューに使う編集対象を切り替える。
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
        if (ImGui::BeginCombo(Label("Particle"), opened.empty() ? Tr("New particle") : draft.id.c_str()))
        {
            if (ImGui::IsWindowAppearing())
            {
                Refresh();
            }
            if (definitions.empty())
            {
                ImGui::TextDisabled("%s", Tr("No saved particles"));
            }
            for (const auto& path : definitions)
            {
                const auto file = project.Paths().Resolve(path);
                if (ImGui::Selectable(path.c_str(), opened == file))
                {
                    Change([this, file] { Load(ReadParticle(file), file); });
                }
            }
            ImGui::EndCombo();
        }
        if (gear::editor::FileButton(Label("New"), gear::editor::Action::First))
        {
            Change([this] { New(); });
        }
        ImGui::BeginDisabled(draft.texture.empty());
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
            Change([this] { Load(ReadParticle(opened), opened); });
        }
        ImGui::EndDisabled();
        if (ImGui::BeginPopupModal(Label("Save As"), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::InputText(Label("New ID"), &saveId);
            ImGui::Text("%s/%s.json", Utf8(project.Paths().Directory(GearPaths::Particles).lexically_relative(project.game)).c_str(), saveId.c_str());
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

    // パーティクルの発生条件と寿命中の変化を編集し、プレビューに反映する。
    void Inspector()
    {
        ImGui::SeparatorText(Tr("Preview##View"));
        bool changed = ImGui::Button(Label("Play / Restart"));
        ImGui::SameLine();
        ImGui::BeginDisabled(!preview);
        const bool paused = preview && preview->Emitter().State() == ParticleState::Paused;
        if (ImGui::Button(paused ? Label("Resume") : Label("Pause")) && preview)
        {
            if (paused)
            {
                preview->Resume();
            }
            else
            {
                preview->Pause();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("Stop")) && preview)
        {
            preview->Stop();
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("Clear")) && preview)
        {
            preview->Clear();
        }
        ImGui::EndDisabled();
        ImGui::TextDisabled("%s", Tr("Editing a value restarts the preview."));
        auto& d = draft.desc;
        changed |= Pick(Label("Texture"), textures, draft.texture, false);
        int mode = int(d.mode);
        const char* modes[] = {Tr("Spark"), Tr("Water"), Tr("Smoke"), Tr("SnowField")};
        static_assert(IM_ARRAYSIZE(modes) == IM_ARRAYSIZE(ParticleModes));
        if (ImGui::Combo(Label("Mode##Particle"), &mode, modes, IM_ARRAYSIZE(modes)))
        {
            // モード固有の初期値だけを更新し、編集中の粒子数や寿命は維持する。
            const ParticleDesc presets[] = {ParticlePreset::Spark(), ParticlePreset::Water(),
                                            ParticlePreset::Smoke(), ParticlePreset::SnowField()};
            const auto& defaults = presets[mode];
            d.mode = defaults.mode;
            d.render.additive = defaults.render.additive;
            d.motion.gravity = defaults.motion.gravity;
            d.motion.lift = defaults.motion.lift;
            if (!d.emission.rate)
            {
                d.emission.rate = defaults.emission.rate;
            }
            changed = true;
            Fit();
        }
        auto number = [&](const char* label, float& v, float min = 0, float max = 1000) {
            changed |= ImGui::DragFloat(label,&v,.02f,min,max,"%.2f",ImGuiSliderFlags_AlwaysClamp);
        };
        ImGui::SeparatorText(Tr("Emission"));
        int count = int(d.emission.capacity);
        if (ImGui::DragInt(Label("Max particles"),&count,1,1,65536,"%d",ImGuiSliderFlags_AlwaysClamp))
        {
            d.emission.capacity = count;
            changed = true;
        }
        bool loop = !d.emission.duration;
        if (ImGui::Checkbox(Label("Loop"),&loop))
        {
            d.emission.duration = loop ? 0 : d.particle.lifetime;
            changed = true;
        }
        if (!loop)
        {
            number(Label("Duration (s)"),d.emission.duration,.01f);
        }
        number(Label("Particle life (s)"),d.particle.lifetime,.01f);
        changed |= ImGui::Checkbox(Label("Warm start"),&d.emission.warmStart);
        changed |= ImGui::DragFloat3(Label("Offset"),&d.emission.offset.x,.02f);
        if (d.mode == ParticleMode::SnowField)
        {
            changed |= ImGui::DragFloat3(Label("Field size"),&d.field.extent.x,.1f,.01f,10000,"%.2f",ImGuiSliderFlags_AlwaysClamp);
            changed |= ImGui::DragFloat3(Label("Wind"),&d.motion.wind.x,.01f);
            changed |= ImGui::Checkbox(Label("Respawn at top"),&d.field.respawnTop);
        }
        else
        {
            number(Label("Rate / sec"),d.emission.rate,0,65536);
            number(Label("Ramp (s)"),d.emission.ramp);
            number(Label("Spread"),d.motion.spread);
            changed |= ImGui::DragFloat3(Label("Velocity"),&d.motion.wind.x,.01f);
        }
        if (d.mode == ParticleMode::Smoke)
        {
            number(Label("Lift"),d.motion.lift);
        }
        else if (d.mode != ParticleMode::Spark)
        {
            number(Label("Gravity"),d.motion.gravity);
        }
        ImGui::SeparatorText(Tr("Appearance"));
        number(Label("Size"),d.particle.size,.01f);
        changed |= ImGui::ColorEdit3(Label("Tint"),&d.render.tint.x);
        changed |= ImGui::SliderFloat(Label("Opacity"),&d.render.opacity,0,1);
        changed |= ImGui::Checkbox(Label("Additive blend"),&d.render.additive);
        ImGui::SeparatorText(Tr("Effect light"));
        bool hasLight = draft.light.has_value();
        if (ImGui::Checkbox(Label("Attach light"), &hasLight))
        {
            if (hasLight) draft.light.emplace();
            else draft.light.reset();
            changed = true;
        }
        if (draft.light)
        {
            ImGui::PushID("effect-light");
            changed |= gear::EditLocalLight(*draft.light);
            ImGui::Checkbox(Label("Light guides"), &lightGuides);
            if (ImGui::Checkbox(Label("Preview floor"), &showFloor)) floor->SetVisible(showFloor);
            ImGui::PopID();
        }
        if (changed)
        {
            Play();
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
        if (ImGui::Begin("Particle Designer", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                         ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings))
        {
            ImGui::TextColored({.4f,.86f,.8f,1}, "%s", Tr("PARTICLE DESIGNER"));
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
        if (ImGui::Begin("Particle preview", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                         ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings))
        {
            if (!controls && ImGui::Button(Label("Controls (F10)")))
            {
                ShowControls();
            }
            if (ImGui::Button(Label("Frame effect")))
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
            if (lightGuides && draft.light && preview)
                gear::DrawLightGuide(world, *draft.light, Matrix4::CreateTranslation(preview->GetEmitterPosition()));
            if (grid)
            {
                world.Grid(std::min(50.f, distance));
                world.Axes();
            }
        }
        ImGui::End();
    }
};

ParticleDesigner::ParticleDesigner() = default;
ParticleDesigner::~ParticleDesigner() = default;

void ParticleDesigner::InitGame()
{
    GetRenderer()->SetClearColor(Vector3(.07f, .095f, .13f));
    GetRenderer()->GetLightingManager()->SetAmbientColor(Vector3(.65f,.65f,.65f));
    GetRenderer()->GetLightingManager()->SetDirectionalLight({
        .Position = Vector3(-4,8,5), .DiffuseColor = Vector3(.65f,.62f,.58f), .SpecColor = Vector3(.2f,.2f,.2f)});
    mWorkspace = std::make_unique<Workspace>(*this);
}

void ParticleDesigner::UpdateGame(float)
{
    studio::UpdateControlsShortcut(*this, mWorkspace->controls, [this] { mWorkspace->ShowControls(); });
    if (!mWorkspace->nextGame.empty())
    {
        mWorkspace->Try([this] { mWorkspace->SwitchGame(); });
    }
}

void ParticleDesigner::ShutdownGame() { mWorkspace.reset(); }
} // namespace particle_designer
