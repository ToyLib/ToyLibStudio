#pragma once
#include "../Common/Project.h"
#include "../Common/WriteText.h"
#include <map>
#include "Camera/CameraManager.h"
#include "GearEditor/PreviewGuides.h"
#include "KitProjectile/ProjectileDesc.h"
#include "KitProjectile/ProjectileGroup.h"
#include "KitProjectile/ProjectileEffect.h"
#include "KitParticle/ParticleDefinition.h"
#include "Physics/ColliderComponent.h"
#include "ToyLib.h"
#include <imgui_stdlib.h>
#include <deque>
#include "GearUI/Text.h"

namespace studio::projectile_editor {
using namespace toy::kit;
using toy::kit::gear::Label;
using toy::kit::gear::Tr;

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
    Vector3 center = Vector3::Zero;
    std::unique_ptr<ProjectileEffect> effect;
    std::vector<std::deque<Vector3>> trails;

    explicit Editor(toy::Application& owner) : app(owner)
    {
        if (!games.empty()) pending = games.front();
    }

    fs::path Directory() const { return game / "KitGear" / "Projectiles"; }

    void Stop()
    {
        effect.reset();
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
        center = Vector3::Zero;
        pitch = draft.orbit && draft.orbit->startHeight != 0 ? .45f : 1.46f;
        opened = path;
        original = path.empty() ? "" : ProjectileJson(draft);
        id = path.stem().string();
        dirty = false;
        status.clear();
    }

    void Save()
    {
        if (id.empty() || id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") != std::string::npos)
            throw std::invalid_argument(Tr("Use letters, digits and _ for the name."));
        if (std::find(particles.begin(), particles.end(), draft.particle) == particles.end())
            throw std::invalid_argument(Tr("Select an available particle."));
        const auto file = Directory() / (id + ".json");
        ValidateProjectileAsset(asset);
        std::map<std::string, std::string> changes;
        if (!draft.individualScript.empty()) changes[draft.individualScript] = asset.individualSource;
        if (!draft.groupScript.empty())
        {
            if (changes.contains(draft.groupScript) && changes.at(draft.groupScript) != asset.groupSource)
                throw std::runtime_error(Tr("Use different filenames for different scripts."));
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
                        throw std::runtime_error(Tr("Script changed on disk. Reload ") + name);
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
        status = Tr("Saved ") + id;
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
                    throw std::invalid_argument(Tr("Unknown action: ") + action);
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
        ProjectileCreateInfo marker;
        marker.lifeTime = draft.LifeTime();
        marker.colliderHalfSize = .1f;
        target = std::make_unique<Projectile>(&app, marker);
        target->SetPosition(aim);
        effect = std::make_unique<ProjectileEffect>(app, asset, center, Lock() ? aim - center : Vector3::UnitZ,
            Lock(), [this](const auto& source, bool shared) { return ScriptBehavior(source, shared); });
        for (size_t i = 0; i < effect->Count(); ++i)
            trails.emplace_back().push_back(effect->Shot(i).GetPosition());
        status = Tr("Playing");
        play = false;
    }

    void Update(float dt)
    {
        try
        {
            if (!pending.empty()) Switch();
            if (play) Start();
            if (!effect) return;
            if (effect->IsExpired())
            {
                effect.reset();
                target.reset();
                play = loop;
                status = Tr("Finished");
                return;
            }
            elapsed += dt;
            target->SetPosition(aim);
            effect->Update(dt, center, Lock());
            for (size_t i = 0; i < effect->Count(); ++i)
            {
                trails[i].push_back(effect->Shot(i).GetPosition());
                if (trails[i].size() > 160) trails[i].pop_front();
            }
        }
        catch (const std::exception& e) { Stop(); status = e.what(); }
    }

    void Controls()
    {
        ImGui::TextColored({.45f,.92f,.84f,1}, "%s", Tr("PROJECTILE DESIGNER"));
        ImGui::BeginDisabled(dirty);
        if (ImGui::BeginCombo(Label("Game"), game.filename().string().c_str()))
        {
            for (auto& g : games)
                if (ImGui::Selectable(Utf8(g.filename()).c_str(), game == g)) pending = g;
            ImGui::EndCombo();
        }
        if (ImGui::BeginCombo(Label("Open"), opened.stem().string().c_str()))
        {
            for (auto& name : ids)
                if (ImGui::Selectable(name.c_str())) pendingFile = Directory() / (name + ".json");
            ImGui::EndCombo();
        }
        if (ImGui::Button(Label("New"))) Open({});
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(dirty ? Label("Discard changes") : Label("Reload"))) Open(opened);
        ImGui::SameLine();
        if (ImGui::Button(Label("Save")) && !game.empty()) Save();
        dirty |= ImGui::InputText(Label("Name"), &id);
        ImGui::TextWrapped("%s", status.c_str());
        if (!diagnostic.empty()) ImGui::TextWrapped("%s", diagnostic.c_str());
        if (ImGui::Button(Label("Play / Restart"))) play = true;
        ImGui::SameLine();
        if (ImGui::Button(Label("Stop"))) Stop();
        ImGui::SameLine();
        ImGui::Checkbox(Label("Loop"), &loop);
        ImGui::SameLine();
        ImGui::Text("%.2f s", elapsed);
        ImGui::SeparatorText(Tr("Appearance"));
        if (ImGui::BeginCombo(Label("Particle"), draft.particle.c_str()))
        {
            for (auto& name : particles)
                if (ImGui::Selectable(name.c_str())) { draft.particle = name; dirty = true; }
            ImGui::EndCombo();
        }
        ImGui::SeparatorText(Tr("Flight"));
        if (ImGui::RadioButton(Label("Single"), !draft.orbit) && draft.orbit)
        {
            draft.orbit.reset();
            draft.groupScript.clear();
            asset.groupSource.clear();
            dirty = true;
        }
        ImGui::SameLine();
        if (ImGui::RadioButton(Label("Barrage"), draft.orbit.has_value()) && !draft.orbit)
        {
            draft.orbit.emplace();
            draft.motion.chargeSec = 0;
            dirty = true;
        }
        auto field = [&](const char* label, float& value) { dirty |= ImGui::DragFloat(label, &value, .05f, 0, 1000); };
        field(Label("Speed"), draft.motion.speed);
        field(Label("Lifetime (s)"), draft.flightSec);
        if (!draft.orbit) field(Label("Charge (s)"), draft.motion.chargeSec);
        field(Label("Homing"), draft.motion.homingRate);
        if (draft.orbit)
        {
            auto& o = *draft.orbit;
            if (ImGui::Button(Label("Ring"))) { o = {}; dirty = true; }
            ImGui::SameLine();
            if (ImGui::Button(Label("Fan"))) { o = {9,.4f,0,0,30,120,true}; dirty = true; }
            ImGui::SameLine();
            if (ImGui::Button(Label("Spiral"))) { o = {16,2,.2f,.06f,0,360,true}; dirty = true; }
            dirty |= ImGui::DragInt(Label("Count"), &o.count, 1, 1, MaxProjectileCount, "%d", ImGuiSliderFlags_AlwaysClamp);
            field(Label("Radius"), o.radius);
            dirty |= ImGui::DragFloat(Label("Start height"), &o.startHeight, .05f);
            dirty |= ImGui::SliderFloat(Label("Start angle"), &o.startDeg, -180, 180);
            dirty |= ImGui::SliderFloat(Label("Arc"), &o.arcDeg, 1, 360);
            field(Label("Orbit (s)"), o.orbitSec);
            field(Label("Interval (s)"), o.intervalSec);
            dirty |= ImGui::Checkbox(Label("Radial release"), &o.radial);
            if (draft.groupScript.empty() && o.orbitSec + (o.count-1)*o.intervalSec >= draft.flightSec)
                ImGui::TextWrapped("%s", Tr("Some shots expire before release."));
            Script("Group Behavior", draft.groupScript, asset.groupSource, "Group",
                   "return {onTick = function(self, ctx)\n  if ctx.elapsed < 0.5 then return 'Orbit' end\n  return 'Release'\nend}");
        }
        Script("Individual Behavior", draft.individualScript, asset.individualSource, "Individual",
               "return {onTick = function(self, ctx)\n  if ctx.elapsed < .2 then return 'Straight' end\n  if ctx.elapsed < .5 then return 'Stop' end\n  return 'Home'\nend}");
        ImGui::SeparatorText(Tr("Preview##View"));
        if (ImGui::Checkbox(Label("Lock target"), &aiming) && aiming) play = true;
        ImGui::DragFloat3(Label("Target##Aim"), &aim.x, .1f);
        ImGui::DragFloat3(Label("Caster"), &center.x, .1f);
        ImGui::SliderFloat(Label("Zoom"), &distance, 2, 120);
        ImGui::SliderFloat(Label("Elevation##Camera"), &pitch, .1f, 1.56f);
    }

    fs::path pendingFile;

    void Script(const char* label, std::string& name, std::string& code, const char* suffix, const char* example)
    {
        ImGui::PushID(label);
        std::string selected;
        if (ImGui::BeginCombo(Label(label), name.empty() ? Tr("Built-in") : name.c_str()))
        {
            if (ImGui::Selectable(Label("Built-in"))) { name.clear(); code.clear(); dirty = true; }
            if (ImGui::Selectable(Label("New Lua...")))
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
            dirty |= ImGui::InputText(Label("Lua file"), &name);
            ImGui::TextDisabled("%s", label[0] == 'G' ? "Orbit / Release [, deg/s, height/s]" : "Straight / Stop / Home");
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
        const float width = std::min(27.f * ImGui::GetFontSize(), size.x * .49f);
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
