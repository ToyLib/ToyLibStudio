#pragma once
#include "../Common/Project.h"
#include "../Common/WriteText.h"
#include <map>
#include "Camera/CameraManager.h"
#include "GearEditor/PreviewGuides.h"
#include "KitProjectile/ProjectileDesc.h"
#include "KitProjectile/ProjectileGroup.h"
#include "KitProjectile/Projectile.h"
#include "KitParticle/ParticleDefinition.h"
#include "Physics/ColliderComponent.h"
#include "ToyLib.h"
#include <imgui_stdlib.h>
#include <deque>

namespace studio::projectile_editor {
using namespace toy::kit;

struct Editor
{
    toy::Application& app;
    std::vector<fs::path> games = FindGames();
    fs::path game, opened, pending, initialFile;
    std::vector<std::string> ids, particles;
    std::string id, original, status, diagnostic;
    ProjectileAsset asset;
    ProjectileDesc& draft = asset.desc;
    std::map<std::string, std::string> originals;
    std::vector<std::string> scripts;
    bool dirty = false, play = false, loop = false, aiming = true;
    float pitch = 1.46f, distance = 22, elapsed = 0;
    Vector3 aim{3,0,6};
    std::unique_ptr<Projectile> target;
    std::vector<std::unique_ptr<Projectile>> shots;
    std::unique_ptr<ProjectileGroup> group;
    std::vector<std::deque<Vector3>> trails;

    explicit Editor(toy::Application& owner) : app(owner)
    {
        if (!games.empty()) pending = games.front();
    }

    fs::path Directory() const { return game / "KitGear" / "Projectiles"; }

    void Stop()
    {
        group.reset();
        shots.clear();
        trails.clear();
        target.reset();
        elapsed = 0;
        play = false;
    }

    void Open(const fs::path& path)
    {
        auto next = path.empty() ? ProjectileAsset{} : LoadProjectile(path);
        originals.clear();
        if (!next.desc.individualScript.empty()) originals[next.desc.individualScript] = next.individualSource;
        if (!next.desc.groupScript.empty()) originals[next.desc.groupScript] = next.groupSource;
        Stop();
        asset = std::move(next);
        opened = path;
        original = path.empty() ? "" : ProjectileJson(draft);
        id = path.stem().string();
        dirty = false;
        status.clear();
    }

    void Save()
    {
        if (id.empty() || id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") != std::string::npos)
            throw std::invalid_argument("Use letters, digits and _ for the name.");
        if (std::find(particles.begin(), particles.end(), draft.particle) == particles.end())
            throw std::invalid_argument("Select an available particle.");
        const auto file = Directory() / (id + ".json");
        ValidateProjectileAsset(asset);
        std::map<std::string, std::string> changes;
        if (!draft.individualScript.empty()) changes[draft.individualScript] = asset.individualSource;
        if (!draft.groupScript.empty())
        {
            if (changes.contains(draft.groupScript) && changes.at(draft.groupScript) != asset.groupSource)
                throw std::runtime_error("Use different filenames for different scripts.");
            changes[draft.groupScript] = asset.groupSource;
        }
        std::vector<std::string> written;
        try
        {
            for (const auto& [name, source] : changes)
            {
                const auto path = ProjectileScriptPath(file, name);
                const bool replace = originals.contains(name);
                if (replace)
                {
                    if (ReadProjectileScript(file, name) != originals.at(name))
                        throw std::runtime_error("Script changed on disk. Reload " + name);
                    if (source == originals.at(name)) continue;
                }
                WriteText(path, source, replace);
                written.push_back(name);
            }
            SaveProjectile(file, draft, file == opened ? original : "");
        }
        catch (...)
        {
            for (const auto& name : written)
            {
                const auto path = ProjectileScriptPath(file, name);
                if (originals.contains(name)) WriteText(path, originals.at(name), true);
                else fs::remove(path);
            }
            throw;
        }
        originals = changes;
        RefreshScripts();
        if (std::find(ids.begin(), ids.end(), id) == ids.end()) ids.push_back(id);
        opened = file;
        original = ProjectileJson(draft);
        dirty = false;
        status = "Saved " + id;
    }

    void RefreshScripts()
    {
        scripts.clear();
        const auto folder = game / "KitGear" / "Scripts" / "Projectiles";
        if (!fs::is_directory(folder)) return;
        for (const auto& entry : fs::directory_iterator(folder))
            if (!entry.is_symlink() && entry.is_regular_file() && entry.path().extension() == ".lua" &&
                GearPaths::ValidId(entry.path().stem().string()))
                scripts.push_back(entry.path().filename().string());
        std::sort(scripts.begin(), scripts.end());
    }

    void Switch()
    {
        auto next = std::exchange(pending, {});
        app.GetRenderer()->WaitIdle();
        Open({});
        if (!game.empty()) app.GetAssetManager()->UnloadData(toy::Mount::KitGear);
        game = next;
        Project{game}.Mount(*app.GetAssetManager());
        particles = ParticleIds(app);
        RefreshScripts();
        ids.clear();
        if (fs::is_directory(Directory()))
            for (const auto& entry : fs::directory_iterator(Directory()))
                if (entry.is_regular_file() && entry.path().extension() == ".json")
                    ids.push_back(entry.path().stem().string());
        std::sort(ids.begin(), ids.end());
        if (!initialFile.empty()) Open(Directory() / std::exchange(initialFile, {}));
        else if (!ids.empty()) Open(Directory() / (ids.front() + ".json"));
    }

    const toy::ColliderComponent* Lock() const
    {
        return aiming && target ? target->GetActorHandle().Resolve()->GetComponent<toy::ColliderComponent>() : nullptr;
    }

    // ゲーム側のフォールバックを保ちながら、プレビューでは Lua エラーを表示する。
    ProjectileBehavior ScriptBehavior(const std::string& code, bool shared)
    {
        if (code.empty()) return {};
        return [this, shared, tick = LuaProjectileBehavior(code)](const FlightContext& ctx) {
            try
            {
                auto action = tick(ctx);
                if (shared ? action != "Orbit" && action != "Release"
                           : action != "Straight" && action != "Stop" && action != "Home")
                    throw std::invalid_argument("Unknown action: " + action);
                return action;
            }
            catch (const std::exception& e)
            {
                diagnostic = e.what();
                loop = false;
                throw;
            }
        };
    }

    void Start()
    {
        Stop();
        diagnostic.clear();
        ValidateProjectileAsset(asset);
        const auto desc = MakeProjectileCreateInfo(app, draft);
        ProjectileCreateInfo marker;
        marker.lifeTime = desc.lifeTime;
        marker.colliderHalfSize = .1f;
        target = std::make_unique<Projectile>(&app, marker);
        target->SetPosition(aim);
        std::optional<GroupBehavior> pattern;
        if (draft.orbit)
        {
            pattern.emplace(*draft.orbit, draft.motion.speed, ScriptBehavior(asset.groupSource, true));
            group = std::make_unique<ProjectileGroup>(*pattern);
        }
        const int count = pattern ? pattern->Count() : 1;
        for (int i = 0; i < count; ++i)
        {
            auto& shot = shots.emplace_back(std::make_unique<Projectile>(&app, desc));
            if (pattern) shot->SetPosition(pattern->Slot(i).offset);
            shot->StartMotion(Lock() ? aim : Vector3::UnitZ, draft.motion, Lock(), ScriptBehavior(asset.individualSource, false));
            if (pattern) group->Attach(i, *shot);
            shot->SetVisible(true);
            trails.emplace_back().push_back(shot->GetPosition());
        }
        status = "Playing";
        play = false;
    }

    void Update(float dt)
    {
        try
        {
            if (!pending.empty()) Switch();
            if (play) Start();
            if (shots.empty()) return;
            if (shots.front()->IsExpired())
            {
                group.reset();
                shots.clear();
                target.reset();
                play = loop;
                status = "Finished";
                return;
            }
            elapsed += dt;
            target->SetPosition(aim);
            if (group) group->Update(dt, Vector3::Zero);
            for (size_t i = 0; i < shots.size(); ++i)
            {
                shots[i]->UpdateMotion(dt, Lock());
                trails[i].push_back(shots[i]->GetPosition());
                if (trails[i].size() > 160) trails[i].pop_front();
            }
        }
        catch (const std::exception& e) { Stop(); status = e.what(); }
    }

    void Controls()
    {
        ImGui::TextColored({.45f,.92f,.84f,1}, "PROJECTILE DESIGNER");
        ImGui::BeginDisabled(dirty);
        if (ImGui::BeginCombo("Game", game.filename().string().c_str()))
        {
            for (auto& g : games)
                if (ImGui::Selectable(Utf8(g.filename()).c_str(), game == g)) pending = g;
            ImGui::EndCombo();
        }
        if (ImGui::BeginCombo("Open", opened.stem().string().c_str()))
        {
            for (auto& name : ids)
                if (ImGui::Selectable(name.c_str())) pendingFile = Directory() / (name + ".json");
            ImGui::EndCombo();
        }
        if (ImGui::Button("New")) Open({});
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(dirty ? "Discard changes" : "Reload")) Open(opened);
        ImGui::SameLine();
        if (ImGui::Button("Save") && !game.empty()) Save();
        dirty |= ImGui::InputText("Name", &id);
        ImGui::TextWrapped("%s", status.c_str());
        if (!diagnostic.empty()) ImGui::TextWrapped("%s", diagnostic.c_str());
        if (ImGui::Button("Play / Restart")) play = true;
        ImGui::SameLine();
        if (ImGui::Button("Stop")) Stop();
        ImGui::SameLine();
        ImGui::Checkbox("Loop", &loop);
        ImGui::SameLine();
        ImGui::Text("%.2f s", elapsed);
        ImGui::SeparatorText("Appearance");
        if (ImGui::BeginCombo("Particle", draft.particle.c_str()))
        {
            for (auto& name : particles)
                if (ImGui::Selectable(name.c_str())) { draft.particle = name; dirty = true; }
            ImGui::EndCombo();
        }
        ImGui::SeparatorText("Flight");
        if (ImGui::RadioButton("Single", !draft.orbit) && draft.orbit)
        {
            draft.orbit.reset();
            draft.groupScript.clear();
            asset.groupSource.clear();
            dirty = true;
        }
        ImGui::SameLine();
        if (ImGui::RadioButton("Barrage", draft.orbit.has_value()) && !draft.orbit)
        {
            draft.orbit.emplace();
            draft.motion.chargeSec = 0;
            dirty = true;
        }
        auto field = [&](const char* label, float& value) { dirty |= ImGui::DragFloat(label, &value, .05f, 0, 1000); };
        field("Speed", draft.motion.speed);
        field("Lifetime (s)", draft.flightSec);
        if (!draft.orbit) field("Charge (s)", draft.motion.chargeSec);
        field("Homing", draft.motion.homingRate);
        if (draft.orbit)
        {
            auto& o = *draft.orbit;
            if (ImGui::Button("Ring")) { o = {}; dirty = true; }
            ImGui::SameLine();
            if (ImGui::Button("Fan")) { o = {9,.4f,0,0,30,120,true}; dirty = true; }
            ImGui::SameLine();
            if (ImGui::Button("Spiral")) { o = {16,2,.2f,.06f,0,360,true}; dirty = true; }
            dirty |= ImGui::DragInt("Count", &o.count, 1, 1, MaxProjectileCount, "%d", ImGuiSliderFlags_AlwaysClamp);
            field("Radius", o.radius);
            dirty |= ImGui::SliderFloat("Start angle", &o.startDeg, -180, 180);
            dirty |= ImGui::SliderFloat("Arc", &o.arcDeg, 1, 360);
            field("Orbit (s)", o.orbitSec);
            field("Interval (s)", o.intervalSec);
            dirty |= ImGui::Checkbox("Radial release", &o.radial);
            if (draft.groupScript.empty() && o.orbitSec + (o.count-1)*o.intervalSec >= draft.flightSec)
                ImGui::TextWrapped("Some shots expire before release.");
            Script("Group Behavior", draft.groupScript, asset.groupSource, "Group",
                   "return {onTick = function(self, ctx)\n  if ctx.elapsed < 0.5 then return 'Orbit' end\n  return 'Release'\nend}");
        }
        Script("Individual Behavior", draft.individualScript, asset.individualSource, "Individual",
               "return {onTick = function(self, ctx)\n  if ctx.elapsed < .2 then return 'Straight' end\n  if ctx.elapsed < .5 then return 'Stop' end\n  return 'Home'\nend}");
        ImGui::SeparatorText("Preview");
        if (ImGui::Checkbox("Lock target", &aiming) && aiming) play = true;
        ImGui::DragFloat3("Target", &aim.x, .1f);
        ImGui::SliderFloat("Zoom", &distance, 2, 120);
        ImGui::SliderFloat("Elevation", &pitch, .1f, 1.56f);
    }

    fs::path pendingFile;

    void Script(const char* label, std::string& name, std::string& code, const char* suffix, const char* example)
    {
        ImGui::PushID(label);
        std::string selected;
        if (ImGui::BeginCombo(label, name.empty() ? "Built-in" : name.c_str()))
        {
            if (ImGui::Selectable("Built-in")) { name.clear(); code.clear(); dirty = true; }
            if (ImGui::Selectable("New Lua..."))
            {
                name = (id.empty() ? "Projectile" : id) + suffix + ".lua";
                code = example;
                dirty = true;
            }
            for (const auto& script : scripts)
                if (ImGui::Selectable(script.c_str())) selected = script;
            ImGui::EndCombo();
        }
        if (!name.empty() || !code.empty())
        {
            dirty |= ImGui::InputText("Lua file", &name);
            ImGui::TextDisabled("%s", label[0] == 'G' ? "Orbit / Release" : "Straight / Stop / Home");
            dirty |= ImGui::InputTextMultiline("##Lua", &code, {-1,110});
        }
        ImGui::PopID();
        if (!selected.empty())
        {
            auto source = ReadProjectileScript(Directory() / "draft.json", selected);
            originals[selected] = source;
            name = selected;
            code = std::move(source);
            dirty = true;
        }
    }

    void Draw()
    {
        const auto size = ImGui::GetIO().DisplaySize;
        const float width = std::min(440.f, size.x * .49f);
        ImGui::SetNextWindowPos({size.x-width, 0});
        ImGui::SetNextWindowSize({width, size.y});
        if (ImGui::Begin("Projectile Designer", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove))
        {
            try
            {
                Controls();
                if (!pendingFile.empty()) Open(std::exchange(pendingFile, {}));
            }
            catch (const std::exception& e) { status = e.what(); }
        }
        ImGui::End();
        if (size.x <= width || size.y <= 0) return;
        const auto view = Matrix4::CreateLookAt(Vector3(0, std::sin(pitch), -std::cos(pitch))*distance,
                                                Vector3::Zero, Vector3::UnitY);
        app.GetCameraManager()->SetManualView(view);
        auto proj = app.GetRenderer()->GetProjectionMatrix();
        proj.mat[2][0] = -width / size.x;
        app.GetRenderer()->SetProjectionMatrix(proj);
        PreviewGuides guides{view, proj, size, ImGui::GetBackgroundDrawList()};
        guides.Grid(std::min(50.f,distance));
        guides.Axes();
        for (auto& path : trails)
            for (size_t i = 1; i < path.size(); ++i)
                guides.Line(path[i-1], path[i], IM_COL32(82,222,205,160));
        if (aiming)
        {
            guides.Line(aim-Vector3::UnitX*.4f, aim+Vector3::UnitX*.4f, IM_COL32(255,160,60,255));
            guides.Line(aim-Vector3::UnitZ*.4f, aim+Vector3::UnitZ*.4f, IM_COL32(255,160,60,255));
        }
    }
};
}
