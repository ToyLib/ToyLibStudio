#include "Launcher/AssetLaunch.h"
#include "Entry.h"
#include "TerrainPick.h"
#include "Common/Project.h"
#include "GearEditor/PreviewGuides.h"
#include "Common/DesignerControls.h"
#include "../../../ToyKitGear/src/GearEditor/Layout/TerrainEditor.h"
#include "Camera/CameraManager.h"
#include "Graphics/Mesh/MeshComponent.h"
#include "Render/LightingManager.h"
#include "ToyLib.h"
#include <functional>
#include <imgui_stdlib.h>
#include "GearUI/Text.h"

using toy::kit::gear::Label;
using toy::kit::gear::Tr;

namespace gear = toy::kit::gear;

namespace terrain_designer {
using namespace toy;
using namespace toy::kit;
namespace fs = std::filesystem;

struct TerrainDesigner::Workspace
{
    TerrainDesigner& app;
    studio::Project project;
    std::vector<fs::path> games{studio::FindGames()};
    fs::path nextGame;
    std::vector<std::string> files, textures;
    std::string opened, id, status, newTexture, newName, copyName;
    std::function<void()> pending;
    TerrainAsset draft, baseline;
    bool Dirty() const { return !draft.grid.heights.empty() && (opened.empty() || draft != baseline); }
    gear::TerrainEditor editor;
    std::optional<gear::TerrainEditor::BrushPreview> brush;
    MeshComponent* preview{};
    bool requestNew{}, rebuild{}, failed{}, wire{}, sea{}, slope{};
    bool geometryChanged{}, relief{true}, painting{}, orbiting{};
    float lightAngle{135.f};
    uint64_t nextPreview{};
    float seaLevel{}, angle{35}, yaw{}, pitch{.75f}, distance{300};
    float dimensions[2]{200,200};
    int resolution{2};
    gear::ImGuiSystem::PanelHandle viewport, controls;

    explicit Workspace(TerrainDesigner& owner) : app(owner)
    {
        if (!toy::launcher::AssetLaunch::Current().game.empty())
        {
            nextGame = toy::launcher::AssetLaunch::Current().game;
        }
        else if (games.size() == 1)
        {
            nextGame = games.front();
        }
        preview = app.GetActorManager()->Create<Actor>()->CreateComponent<MeshComponent>();
        preview->SetToonRender(false);
        preview->SetEnableShadow(false);
        ShowControls();
        viewport = gear::ImGuiSystem::Get(app)->RegisterPanel([this] { Viewport(); });
    }

    void ShowControls()
    {
        controls = gear::RegisterStudioPanel(*gear::ImGuiSystem::Get(app),"ToyKit Terrain Designer",
            [this] { Controls(); },[this] { controls.reset(); });
    }

    void Try(const std::function<void()>& action)
    {
        try
        {
            failed = false;
            status.clear();
            action();
        }
        catch (const std::exception& e)
        {
            failed = true;
            status = e.what();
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

    void Refresh()
    {
        files = TerrainAsset::List(project.Paths());
        const std::initializer_list<std::string_view> images = {".png",".jpg",".jpeg",".bmp"};
        const auto& paths = project.Paths();
        textures = paths.AssetFiles(GearPaths::Terrain,images);
        std::erase_if(textures,[](const auto& file) {
            return !file.starts_with("ToyKit/Terrain/Textures/") && !file.starts_with("KitGear/Terrain/Textures/");
        });
        const auto general = paths.AssetFiles(GearPaths::Textures,images);
        textures.insert(textures.end(),general.begin(),general.end());
    }

    void UpdateLighting()
    {
        const auto lights = app.GetRenderer()->GetLightingManager();
        if (relief)
        {
            const float azimuth = Math::ToRadians(lightAngle);
            lights->SetAmbientColor(Vector3(.22f,.24f,.28f));
            lights->SetDirectionalLight({
                .Position = Vector3(std::cos(azimuth),.45f,std::sin(azimuth)),
                .DiffuseColor = Vector3(1.1f,1.08f,1.04f), .SpecColor = Vector3::Zero});
        }
        else
        {
            lights->SetAmbientColor(Vector3(.65f,.65f,.65f));
            lights->SetDirectionalLight({
                .Position = Vector3(-4,8,5), .DiffuseColor = Vector3(.65f,.62f,.58f), .SpecColor = Vector3(.2f,.2f,.2f)});
        }
    }

    void Update()
    {
        if (!nextGame.empty())
        {
            Try([&] {
                studio::Project next{std::exchange(nextGame,{})};
                std::error_code ec;
                if (!next.Paths().EnsureDirectories(ec))
                {
                    throw std::runtime_error(ec.message());
                }
                app.GetRenderer()->WaitIdle();
                preview->SetVisible(false);
                project = next;
                project.Mount(*app.GetAssetManager());
                opened.clear();
                rebuild = false;
                draft = {};
                Refresh();
                newTexture = textures.empty() ? "" : textures.front();
                auto launch = std::exchange(toy::launcher::AssetLaunch::Current(), {});
                if (launch.game == project.game)
                {
                    Set(TerrainAsset::Load(project.Paths().Resolve(launch.logical)), studio::Utf8(launch.logical));
                }
            });
        }
        // Bound GPU uploads during a continuous brush stroke.
        if (rebuild && SDL_GetTicks() >= nextPreview)
        {
            nextPreview = SDL_GetTicks()+50;
            rebuild = false;
            Try([&] {
                auto surface = relief ? std::make_shared<Material>() : draft.Surface(*app.GetAssetManager());
                if (relief)
                {
                    surface->SetDiffuseColor(Vector3(.76f,.76f,.74f));
                }
                auto geometry = geometryChanged
                    ? draft.grid.Geometry(draft.repeat[0],draft.repeat[1],relief ? 2.f : 1.f)
                    : preview->GetVertexArray(0);
                app.GetRenderer()->WaitIdle();
                preview->SetGeometry(geometry,surface);
                preview->SetVisible(true);
                geometryChanged = false;
            });
        }
    }

    void Fit()
    {
        distance = std::max(draft.grid.width,draft.grid.depth)*1.65f;
        pitch = .75f;
        yaw = 0;
    }

    void Set(TerrainAsset value, std::string path)
    {
        editor.Start(value.grid);
        draft = std::move(value);
        opened = std::move(path);
        baseline = draft;
        geometryChanged = rebuild = true;
        preview->SetVisible(false);
        Fit();
    }

    void Save(bool copy, const std::string& targetId = {})
    {
        Try([&] {
            const auto& name = targetId.empty() ? id : targetId;
            if (copy && !GearPaths::ValidId(name))
            {
                throw std::runtime_error(Tr("Use an ID starting with a letter."));
            }
            const auto target = copy ? (project.Paths().Relative(GearPaths::Terrain)/(name+".terrain.json")).generic_string() : opened;
            draft.Surface(*app.GetAssetManager());
            draft.Save(project.Paths().Resolve(target),!copy);
            opened = target;
            baseline = draft;
            status = Tr("Saved ") + opened;
            Refresh();
        });
    }

    bool Texture(std::string& selected)
    {
        bool changed = false;
        if (ImGui::BeginCombo(Label("Texture"),selected.empty() ? Tr("Select texture...") : selected.c_str()))
        {
            if (ImGui::IsWindowAppearing())
            {
                Refresh();
            }
            for (const auto& texture : textures)
            {
                if (ImGui::Selectable(texture.c_str(),texture == selected))
                {
                    selected = texture;
                    changed = true;
                }
            }
            ImGui::EndCombo();
        }
        return changed;
    }

    void GridFields()
    {
        ImGui::DragFloat2(Label("Size X / Z"),dimensions,1,1,10000,"%.1f",ImGuiSliderFlags_AlwaysClamp);
        ImGui::Combo(Label("Resolution"),&resolution,"33 x 33\0" "65 x 65\0" "129 x 129\0" "257 x 257\0");
    }

    void ResizeDialog()
    {
        if (ImGui::Button(Label("Resize...")))
        {
            dimensions[0] = draft.grid.width;
            dimensions[1] = draft.grid.depth;
            resolution = 0;
            while (resolution < 3 && (32u << resolution)+1 < draft.grid.resolution)
            {
                ++resolution;
            }
            ImGui::OpenPopup(Label("Resize terrain"));
        }
        if (!ImGui::BeginPopupModal(Label("Resize terrain"),nullptr,ImGuiWindowFlags_AlwaysAutoResize))
        {
            return;
        }
        GridFields();
        ImGui::TextUnformatted(Tr("Resampling clears brush history. Lower resolutions lose detail."));
        if (ImGui::Button(Label("Resample")))
        {
            draft.grid = draft.grid.Resized(dimensions[0],dimensions[1],(32u << resolution)+1);
            editor.Start(draft.grid);
            Fit();
            geometryChanged = rebuild = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("Cancel")))
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    void NewDialog()
    {
        if (!ImGui::BeginPopupModal(Label("New Terrain"),nullptr,ImGuiWindowFlags_AlwaysAutoResize))
        {
            return;
        }
        ImGui::InputText(Label("Name"),&newName);
        GridFields();
        Texture(newTexture);
        if (textures.empty())
        {
            ImGui::TextWrapped("%s", Tr("Add an image to KitGear/Textures."));
        }
        const bool valid = GearPaths::ValidId(newName);
        if (!valid)
        {
            ImGui::TextDisabled("%s", Tr("Start with a letter. Use letters, digits and _."));
        }
        ImGui::BeginDisabled(!valid || newTexture.empty());
        if (ImGui::Button(Label("Create")))
        {
            Try([&] {
                TerrainAsset value;
                value.texture = newTexture;
                value.grid.width = dimensions[0];
                value.grid.depth = dimensions[1];
                value.grid.resolution = (32u << resolution)+1;
                value.grid.heights.resize(value.grid.resolution*value.grid.resolution);
                value.Surface(*app.GetAssetManager());
                Set(std::move(value),{});
                id = newName;
            });
            if (!failed)
            {
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(Label("Cancel")))
        {
            ImGui::CloseCurrentPopup();
        }
        if (failed)
        {
            ImGui::TextWrapped("%s",status.c_str());
        }
        ImGui::EndPopup();
    }

    // 地形の編集対象を切り替え、生成したデータをプロジェクトに保存する。
    void Files()
    {
        if (ImGui::BeginCombo(Label("Game"),project.game.empty() ? Tr("Select game...") : studio::Utf8(project.game.filename()).c_str()))
        {
            if (ImGui::IsWindowAppearing())
            {
                games = studio::FindGames();
            }
            for (const auto& game : games)
            {
                if (ImGui::Selectable(studio::Utf8(game.filename()).c_str(),game == project.game))
                {
                    Change([this,game] { nextGame = game; });
                }
            }
            ImGui::EndCombo();
        }
        if (project.game.empty())
        {
            return;
        }
        if (ImGui::BeginCombo(Label("Terrain"),opened.empty() ? Tr("Open terrain...") : opened.c_str()))
        {
            if (ImGui::IsWindowAppearing())
            {
                Refresh();
            }
            for (const auto& file : files)
            {
                if (ImGui::Selectable(file.c_str(),file == opened))
                {
                    Change([this,file] { Set(TerrainAsset::Load(project.Paths().Resolve(file)),file); });
                }
            }
            ImGui::EndCombo();
        }
        if (ImGui::Button(Label("New Terrain...")))
        {
            Refresh();
            newName = "Field";
            failed = false;
            Change([this] { requestNew = true; });
        }
        if (std::exchange(requestNew,false))
        {
            ImGui::OpenPopup(Label("New Terrain"));
        }
        NewDialog();
        if (pending)
        {
            ImGui::OpenPopup(Label("Discard changes?"));
            if (ImGui::BeginPopupModal(Label("Discard changes?"),nullptr,ImGuiWindowFlags_AlwaysAutoResize))
            {
                if (ImGui::Button(Label("Discard")))
                {
                    auto action = std::exchange(pending,{});
                    Try(action);
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button(Label("Cancel")))
                {
                    pending = {};
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
        }
        if (draft.grid.heights.empty())
        {
            return;
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("Save")))
        {
            if (opened.empty())
            {
                Save(true);
            }
            else
            {
                ImGui::OpenPopup(Label("Save shared terrain?"));
            }
        }
        if (ImGui::BeginPopupModal(Label("Save shared terrain?"),nullptr,ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted(Tr("All scenes using this terrain will change."));
            if (ImGui::Button(Label("Overwrite")))
            {
                Save(false);
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button(Label("Cancel")))
            {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("Save As...")))
        {
            copyName = opened.empty() ? id : fs::path(opened).stem().stem().string()+"_Copy";
            ImGui::OpenPopup(Label("Save As"));
        }
        if (ImGui::BeginPopupModal(Label("Save As"),nullptr,ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::InputText(Label("Name"),&copyName);
            ImGui::BeginDisabled(!GearPaths::ValidId(copyName));
            if (ImGui::Button(Label("Save copy")))
            {
                Save(true,copyName);
                if (!failed)
                {
                    ImGui::CloseCurrentPopup();
                }
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button(Label("Cancel")))
            {
                ImGui::CloseCurrentPopup();
            }
            if (failed)
            {
                ImGui::TextWrapped("%s",status.c_str());
            }
            ImGui::EndPopup();
        }
        ResizeDialog();
        ImGui::SameLine();
        ImGui::Text("%s%s   %.1f x %.1f   %u x %u",opened.empty() ? id.c_str() : opened.c_str(),
                    Dirty() ? " *" : "",draft.grid.width,draft.grid.depth,draft.grid.resolution,draft.grid.resolution);
    }

    float Width() const { return std::min(450.f,ImGui::GetIO().DisplaySize.x*.49f); }

    void Controls()
    {
        brush.reset();
        const auto size = ImGui::GetIO().DisplaySize;
        if (!gear::ImGuiSystem::Get(app)->HasEditorWindow())
        {
            ImGui::SetNextWindowPos({size.x-Width(),0});
            ImGui::SetNextWindowSize({Width(),size.y});
        }
        if (ImGui::Begin("Terrain Designer",nullptr,ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                         ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings))
        {
            ImGui::TextColored({.4f,.86f,.8f,1},"%s", Tr("TERRAIN DESIGNER"));
            Files();
            if (!status.empty())
            {
                ImGui::TextWrapped("%s",status.c_str());
            }
            if (!draft.grid.heights.empty())
            {
                if (ImGui::CollapsingHeader(Label("Material"),ImGuiTreeNodeFlags_DefaultOpen))
                {
                    bool edit = Texture(draft.texture);
                    edit |= ImGui::ColorEdit3(Label("Tint"),draft.color.data());
                    if (ImGui::DragFloat2(Label("UV repeat"),draft.repeat.data(),.1f,.01f,1024,"%.2f",ImGuiSliderFlags_AlwaysClamp))
                    {
                        geometryChanged = edit = true;
                    }
                    edit |= ImGui::SliderFloat(Label("Shininess"),&draft.shininess,1,256,"%.0f",ImGuiSliderFlags_AlwaysClamp);
                    if (edit)
                    {
                        rebuild = true;
                    }
                }
                ImGui::SeparatorText(Tr("Sculpt / Top view"));
                if (editor.Sculpt(draft.grid,std::clamp(ImGui::GetContentRegionAvail().x,100.f,370.f),yaw,brush))
                {
                    geometryChanged = rebuild = true;
                }
            }
        }
        ImGui::End();
    }

    void DrawBrush(const studio::PreviewGuides& world, const gear::TerrainEditor::BrushPreview& cursor)
    {
        const auto& grid = draft.grid;
        const float cells = float(grid.resolution-1);
        const auto [x,z,r,color] = cursor;
        auto surface = [&](float px, float pz) {
            const float y = grid.SampleGrid((.5f+px/grid.width)*cells,(.5f-pz/grid.depth)*cells);
            return Vector3(px,y,pz);
        };
        const float w = grid.width*.5f, d = grid.depth*.5f;
        auto inside = [&](Vector3 p) {
            return std::abs(p.x) <= w && std::abs(p.z) <= d;
        };

        // Sample more densely on large brushes to follow ridges between grid cells.
        const int segments = std::clamp(int(8*r*cells/std::min(grid.width,grid.depth)),64,1024);
        auto previous = surface(x+r,z);
        for (int i = 1; i <= segments; ++i)
        {
            const float theta = Math::ToRadians(360.f*i/segments);
            const auto point = surface(x+r*std::cos(theta),z+r*std::sin(theta));
            if (inside(previous) && inside(point))
            {
                world.Line(previous,point,color);
            }
            previous = point;
        }
        const auto center = surface(x,z);
        if (inside(center))
        {
            for (float arm : {-r*.18f,r*.18f})
            {
                world.Line(center,surface(std::clamp(x+arm,-w,w),z),color);
                world.Line(center,surface(x,std::clamp(z+arm,-d,d)),color);
            }
        }
    }

    void Guides(const studio::PreviewGuides& world)
    {
        const auto& grid = draft.grid;
        if (grid.heights.empty())
        {
            return;
        }
        const auto n = grid.resolution;
        const unsigned step = std::max(1u,(n-1)/32);
        if (wire || slope)
        {
            for (unsigned z = 0; z+step < n; z += step)
            {
                for (unsigned x = 0; x+step < n; x += step)
                {
                    const auto i = z*n+x;
                    const auto a = grid.Point(i), b = grid.Point(i+step), c = grid.Point(i+n*step);
                    const auto normal = Vector3::Normalize(Vector3::Cross(b-a,c-a));
                    const bool steep = slope && normal.y < std::cos(Math::ToRadians(angle));
                    if (!steep && !wire)
                    {
                        continue;
                    }
                    const auto color = steep ? IM_COL32(255,86,44,230) : IM_COL32(180,230,245,95);
                    world.Line(a,b,color);
                    world.Line(a,c,color);
                    if (steep)
                    {
                        world.Line(b,c,color);
                    }
                }
            }
        }
        if (sea)
        {
            for (int i = -8; i <= 8; ++i)
            {
                const float x = grid.width*i/16, z = grid.depth*i/16;
                world.Line(Vector3(x,seaLevel,-grid.depth/2),Vector3(x,seaLevel,grid.depth/2),IM_COL32(55,170,255,160));
                world.Line(Vector3(-grid.width/2,seaLevel,z),Vector3(grid.width/2,seaLevel,z),IM_COL32(55,170,255,160));
            }
        }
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
        ImGui::SetNextWindowSize({size.x-width,size.y});
        if (ImGui::Begin("Terrain preview",nullptr,ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                         ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings))
        {
            if (!controls && ImGui::Button(Label("Controls (F10)")))
            {
                ShowControls();
            }
            if (ImGui::Button(Label("Fit")))
            {
                Fit();
            }
            ImGui::SameLine();
            if (ImGui::Checkbox(Label("Relief"),&relief))
            {
                UpdateLighting();
                if (!draft.grid.heights.empty())
                {
                    geometryChanged = rebuild = true;
                }
            }
            ImGui::SetItemTooltip("%s", Tr("Show slopes with a matte surface and stronger shading. Turn off to see the material."));
            ImGui::SameLine();
            ImGui::Checkbox(Label("Wire grid"),&wire);
            ImGui::SameLine();
            ImGui::Checkbox(Label("Sea level"),&sea);
            ImGui::SameLine();
            ImGui::Checkbox(Label("Slope"),&slope);
            if (relief)
            {
                ImGui::SetNextItemWidth(160);
                if (ImGui::SliderFloat(Label("Light direction"),&lightAngle,0,360,"%.0f deg"))
                {
                    UpdateLighting();
                }
            }
            if (sea)
            {
                ImGui::DragFloat(Label("Water Y"),&seaLevel,.1f);
            }
            if (slope)
            {
                ImGui::SliderFloat(Label("Angle"),&angle,0,90,"%.0f deg");
            }
            ImGui::TextDisabled("%s", Tr("Left drag: paint  /  Right drag: orbit  /  Scroll: zoom  /  Shift: reverse"));
            const auto area = ImGui::GetContentRegionAvail();
            ImGui::InvisibleButton("Terrain input",{std::max(1.f,area.x),std::max(1.f,area.y)},
                                   ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
            const bool active = ImGui::IsItemActive();
            const bool begin = ImGui::IsItemActivated();
            if (begin || !active)
            {
                orbiting = begin && ImGui::IsMouseClicked(ImGuiMouseButton_Right);
                painting = false;
            }
            if (orbiting && !begin)
            {
                yaw -= io.MouseDelta.x*.01f;
                pitch = std::clamp(pitch+io.MouseDelta.y*.01f,.02f,1.56f);
            }
            if (ImGui::IsItemHovered())
            {
                distance = std::clamp(distance*std::pow(.85f,io.MouseWheel),.2f,40000.f);
            }
            const Vector3 dir(std::sin(yaw)*std::cos(pitch),std::sin(pitch),-std::cos(yaw)*std::cos(pitch));
            auto view = Matrix4::CreateLookAt(dir*distance,Vector3::Zero,Vector3::UnitY);
            app.GetCameraManager()->SetManualView(view);
            const float nearZ = distance*.001f, farZ = distance*10;
            auto proj = Matrix4::CreatePerspectiveFOV(Math::ToRadians(55.f),size.x,size.y,nearZ,farZ);
            proj.mat[2][0] = -width/size.x;
            app.GetRenderer()->SetProjectionMatrix(proj);
            const studio::PreviewGuides world{view,proj,size,ImGui::GetWindowDrawList()};
            auto cursor = controls ? brush : std::nullopt;
            if (!draft.grid.heights.empty() && preview->IsVisible())
            {
                if (!active && !io.WantTextInput && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z)
                    && editor.UndoStroke(draft.grid))
                {
                    geometryChanged = rebuild = true;
                }
                if (!orbiting && ImGui::IsItemHovered())
                {
                    const auto hit = PickTerrain(draft.grid,dir*distance,view,proj,
                        2*io.MousePos.x/size.x-1,1-2*io.MousePos.y/size.y,nearZ,farZ);
                    if (hit)
                    {
                        cursor = editor.Cursor(hit->x,hit->z);
                        if (begin && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                        {
                            painting = true;
                        }
                        if (painting && editor.SculptAt(draft.grid,*cursor,begin))
                        {
                            geometryChanged = rebuild = true;
                        }
                    }
                }
            }
            Guides(world);
            if (cursor && !draft.grid.heights.empty())
            {
                DrawBrush(world,*cursor);
            }
        }
        ImGui::End();
    }
};
TerrainDesigner::TerrainDesigner() = default;
TerrainDesigner::~TerrainDesigner() = default;

void TerrainDesigner::InitGame()
{
    GetRenderer()->SetClearColor(Vector3(.07f, .095f, .13f));
    mWorkspace = std::make_unique<Workspace>(*this);
    mWorkspace->UpdateLighting();
}

void TerrainDesigner::UpdateGame(float)
{
    studio::UpdateControlsShortcut(*this, mWorkspace->controls, [this] { mWorkspace->ShowControls(); });
    mWorkspace->Update();
}

void TerrainDesigner::ShutdownGame() { mWorkspace.reset(); }
} // namespace terrain_designer
