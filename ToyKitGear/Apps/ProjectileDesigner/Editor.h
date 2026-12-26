#include "GearUI/Theme.h"
#include "KitStudio/AssetReferences.h"
#pragma once
#include "../Common/Project.h"
#include "../AssetDesigner/Preview.h"
#include "../Common/WriteText.h"
#include <map>
#include "Camera/CameraManager.h"
#include "GearEditor/PreviewGuides.h"
#include "KitProjectile/ProjectileDesc.h"
#include "KitProjectile/ProjectileGroup.h"
#include "KitProjectile/ProjectileEffect.h"
#include "KitProjectile/ProjectileShot.h"
#include "KitCore/ProjectPaths.h"
#include "KitParticle/ParticleDefinition.h"
#include "Physics/ColliderComponent.h"
#include "ToyLib.h"
#include <imgui_stdlib.h>
#include <climits>
#include <deque>
#include "GearUI/Text.h"

namespace studio::projectile_editor {
using namespace toy::kit;
using toy::kit::gear::Label;
using toy::kit::gear::Tr;

struct Editor
{
    toy::Application& app;
    fs::path game, opened;
    std::vector<std::string> particles;
    std::string id, status, diagnostic;
    ProjectileAsset asset, baseline;
    bool Dirty() const { return id != opened.stem().string() || asset != baseline; }
    ProjectileDesc& draft = asset.desc;
    std::map<std::string, std::string> originals;
    std::vector<std::string> scripts;
    bool shareLua = false;
    bool play = false, loop = false, aiming = true;
    float pitch = 1.46f, distance = 22, elapsed = 0;
    Vector3 aim{3,0,6};
    std::unique_ptr<Projectile> target;
    Vector3 center = Vector3::Zero;
    std::unique_ptr<ProjectileEffect> effect;
    std::unique_ptr<Projectile> impactEffect, lingering;
    float lingerRemaining = 0;
    std::vector<std::deque<Vector3>> trails;

    explicit Editor(toy::Application& owner) : app(owner) {}

    fs::path Directory() const { return game / "KitGear" / "Projectiles"; }

    void Stop()
    {
        impactEffect.reset();
        lingering.reset();
        effect.reset();
        trails.clear();
        target.reset();
        elapsed = 0;
        play = false;
    }

    void Open(const fs::path& path)
    {
        auto next = path.empty() ? ProjectileAsset{} : LoadProjectile(path);
        shareLua = false;
        originals.clear();
        if (!next.desc.individualScript.empty()) originals[next.desc.individualScript] = next.individualSource;
        if (!next.desc.groupScript.empty()) originals[next.desc.groupScript] = next.groupSource;
        Stop();
        asset = std::move(next);
        center = Vector3::Zero;
        pitch = draft.orbit && draft.orbit->startHeight != 0 ? .45f : 1.46f;
        opened = path;
        id = path.stem().string();
        baseline = asset;
        status.clear();
    }

    std::function<void(const fs::path&)> beforeSave;
    std::function<void()> saved;
    std::function<void(const std::string&, const std::string&)> scriptSaved;

    // A local script edit keeps its original disk baseline so Save detects the conflict.
    bool AcceptScript(const std::string& name, const std::string& source)
    {
        auto it = originals.find(name);
        if (it == originals.end() || it->second == source) return false;
        if ((draft.individualScript == name && asset.individualSource != it->second) ||
            (draft.groupScript == name && asset.groupSource != it->second))
        {
            status = Tr("Script changed on disk. Reload ") + name;
            return false;
        }
        auto refresh = [&](ProjectileAsset& value) {
            if (value.desc.individualScript == name) value.individualSource = source;
            if (value.desc.groupScript == name) value.groupSource = source;
        };
        refresh(asset);
        refresh(baseline);
        it->second = source;
        return true;
    }

    void ValidateImpact() const
    {
        ValidateProjectile(draft);
        if (!draft.impact) return;
        const auto& hit = *draft.impact;
        if (!hit.particle.empty())
        {
            const auto p = LoadParticle(app, hit.particle);
            if (p.id.empty()) throw std::invalid_argument(Tr("Select an available impact particle."));
            ValidateReferences(GearPaths(ProjectPaths::Base(*app.GetAssetManager())), p);
        }
        if (!hit.hitSE.empty() && !fs::is_regular_file(app.GetAssetManager()->ResolveLogicalPath(hit.hitSE)))
            throw std::invalid_argument(std::string(Tr("Missing impact sound")) + " " + hit.hitSE);
    }

    void Save()
    {
        if (id.empty() || id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") != std::string::npos)
            throw std::invalid_argument(Tr("Use letters, digits and _ for the name."));
        const auto particle = LoadParticle(app, draft.particle);
        if (particle.id.empty()) throw std::invalid_argument(Tr("Select an available particle."));
        ValidateReferences(GearPaths(ProjectPaths::Base(*app.GetAssetManager())), particle);
        ValidateImpact();
        const auto file = Directory() / (id + ".json");
        if (beforeSave) beforeSave(file);
        auto output = asset;
        const bool duplicate = !opened.empty() && file != opened && !shareLua;
        if (duplicate)
        {
            // Keep a single shared script within the copy if both slots use the same source.
            auto clone = [&](std::string& name, const char* suffix) {
                if (!originals.contains(name)) return;
                auto target = id + suffix + ".lua";
                const auto path = ProjectileScriptPath(file, target);
                if (originals.contains(target) || fs::exists(path))
                    throw std::runtime_error("Lua already exists: " + target);
                name = target;
            };
            clone(output.desc.individualScript, "Individual");
            if (draft.groupScript == draft.individualScript)
                output.desc.groupScript = output.desc.individualScript;
            else clone(output.desc.groupScript, "Group");
        }
        ValidateProjectileAsset(output);
        const auto& desc = output.desc;
        std::map<std::string, std::string> changes;
        if (!desc.individualScript.empty()) changes[desc.individualScript] = asset.individualSource;
        if (!desc.groupScript.empty())
        {
            if (changes.contains(desc.groupScript) && changes.at(desc.groupScript) != asset.groupSource)
                throw std::runtime_error(Tr("Use different filenames for different scripts."));
            changes[desc.groupScript] = asset.groupSource;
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
            SaveProjectile(file, desc, file == opened ? &baseline.desc : nullptr);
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
        asset = std::move(output);
        shareLua = false;
        originals = changes;
        opened = file;
        baseline = asset;
        if (saved) saved();
        if (scriptSaved)
            for (const auto& name : written) scriptSaved(name, changes.at(name));
        RefreshScripts();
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

    // 現在の先頭弾の位置で、物理判定を発生させずに命中演出を確認する。
    void PreviewImpact(bool hurtbox)
    {
        if (!draft.impact) return;
        ValidateImpact();
        const auto position = effect ? effect->Shot(0).GetPosition() : center;
        Stop();
        const auto& hit = *draft.impact;
        lingerRemaining = hit.lingerSec;
        if (lingerRemaining > 0)
        {
            auto info = MakeProjectileCreateInfo(app, draft);
            info.lifeTime = lingerRemaining;
            lingering = std::make_unique<Projectile>(&app, info);
            lingering->SetPosition(position);
            lingering->SetVisible(true);
        }
        impactEffect = PlayProjectileImpact(app, hit, position, hurtbox);
        status = Tr(hurtbox ? "Target impact" : "Wall impact");
    }

    void Update(float dt)
    {
        try
        {
            if (play) Start();
            if (lingering && (lingerRemaining -= dt) <= 0) lingering.reset();
            if (impactEffect && impactEffect->IsExpired()) impactEffect.reset();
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
        ImGui::TextColored(toy::kit::gear::theme::Accent(), "%s", Tr("PROJECTILE DESIGNER"));
        if (ImGui::InputText(Label("Name"), &id)) shareLua = false;
        const bool copy = !opened.empty() && opened.stem() != id;
        if (copy && (originals.contains(draft.individualScript) || originals.contains(draft.groupScript)))
        {
            ImGui::Checkbox(Label("Share original Lua files"), &shareLua);
            ImGui::TextWrapped("%s", Tr(shareLua ? "Edits affect all users of these scripts." :
                                                  "Copy Lua files under the new name."));
        }
        if (ImGui::Button(Label(copy ? "Save As..." : "Save")) && !game.empty()) Save();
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
                if (ImGui::Selectable(name.c_str())) { draft.particle = name; }
            ImGui::EndCombo();
        }
        bool impact = draft.impact.has_value();
        if (ImGui::Checkbox(Label("Custom impact"), &impact))
        {
            if (impact) draft.impact.emplace();
            else draft.impact.reset();
        }
        if (draft.impact && ImGui::TreeNode(Label("Impact settings")))
        {
            auto& h = *draft.impact;
            ImGui::DragFloat(Label("Collider half size"), &h.colliderHalfSize, .01f, .001f, 1000, "%.3f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::DragInt(Label("Damage"), &h.damage, 1, 0, INT_MAX, "%d", ImGuiSliderFlags_AlwaysClamp);
            ImGui::Checkbox(Label("Inherit shooter knockback"), &h.inheritKnockback);
            ImGui::DragFloat(Label("Linger after impact (s)"), &h.lingerSec, .01f, 0, 1000, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            if (ImGui::BeginCombo(Label("Impact particle"), h.particle.empty() ? Tr("None") : h.particle.c_str()))
            {
                if (ImGui::Selectable(Tr("None"), h.particle.empty())) h.particle.clear();
                for (const auto& name : particles)
                    if (ImGui::Selectable(name.c_str(), h.particle == name)) h.particle = name;
                ImGui::EndCombo();
            }
            if (!h.particle.empty())
                ImGui::DragFloat(Label("Impact duration (s)"), &h.particleSec, .01f, .001f, 1000, "%.3f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::InputTextWithHint(Label("Target hit SE"), "KitGear/SE/...", &h.hitSE);
            if (!h.hitSE.empty()) ImGui::SliderFloat(Label("Volume"), &h.volume, 0, 1, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            const bool targetHit = ImGui::Button(Label("Target impact"));
            ImGui::SameLine();
            const bool wallHit = ImGui::Button(Label("Wall impact"));
            ImGui::TreePop();
            if (targetHit || wallHit) PreviewImpact(targetHit);
        }
        ImGui::SeparatorText(Tr("Flight"));
        if (ImGui::RadioButton(Label("Single"), !draft.orbit) && draft.orbit)
        {
            draft.orbit.reset();
            draft.groupScript.clear();
            asset.groupSource.clear();
        }
        ImGui::SameLine();
        if (ImGui::RadioButton(Label("Barrage"), draft.orbit.has_value()) && !draft.orbit)
        {
            draft.orbit.emplace();
            draft.motion.chargeSec = 0;
        }
        auto field = [&](const char* label, float& value) { ImGui::DragFloat(label, &value, .05f, 0, 1000); };
        field(Label("Speed"), draft.motion.speed);
        field(Label("Lifetime (s)"), draft.flightSec);
        if (!draft.orbit) field(Label("Charge (s)"), draft.motion.chargeSec);
        field(Label("Homing"), draft.motion.homingRate);
        if (draft.orbit)
        {
            auto& o = *draft.orbit;
            if (ImGui::Button(Label("Ring"))) { o = {}; }
            ImGui::SameLine();
            if (ImGui::Button(Label("Fan"))) { o = {9,.4f,0,0,30,120,true}; }
            ImGui::SameLine();
            if (ImGui::Button(Label("Spiral"))) { o = {16,2,.2f,.06f,0,360,true}; }
            ImGui::DragInt(Label("Count"), &o.count, 1, 1, MaxProjectileCount, "%d", ImGuiSliderFlags_AlwaysClamp);
            field(Label("Radius"), o.radius);
            ImGui::DragFloat(Label("Start height"), &o.startHeight, .05f);
            ImGui::SliderFloat(Label("Start angle"), &o.startDeg, -180, 180);
            ImGui::SliderFloat(Label("Arc"), &o.arcDeg, 1, 360);
            field(Label("Orbit (s)"), o.orbitSec);
            field(Label("Interval (s)"), o.intervalSec);
            ImGui::Checkbox(Label("Radial release"), &o.radial);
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


    void Script(const char* label, std::string& name, std::string& code, const char* suffix, const char* example)
    {
        ImGui::PushID(label);
        std::string selected;
        if (ImGui::BeginCombo(Label(label), name.empty() ? Tr("Built-in") : name.c_str()))
        {
            if (ImGui::Selectable(Label("Built-in"))) { name.clear(); code.clear(); }
            if (ImGui::Selectable(Label("New Lua...")))
            {
                name = (id.empty() ? "Projectile" : id) + suffix + ".lua";
                code = example;
            }
            for (const auto& script : scripts)
                if (ImGui::Selectable(script.c_str())) selected = script;
            ImGui::EndCombo();
        }
        if (!name.empty() || !code.empty())
        {
            ImGui::InputText(Label("Lua file"), &name);
            ImGui::TextDisabled("%s", label[0] == 'G' ? "Orbit / Release [, deg/s, height/s]" : "Straight / Stop / Home");
            ImGui::InputTextMultiline("##Lua", &code, {-1,110});
        }
        ImGui::PopID();
        if (!selected.empty())
        {
            auto source = ReadProjectileScript(Directory() / "draft.json", selected);
            originals[selected] = source;
            name = selected;
            code = std::move(source);
        }
    }

    void Draw(float sidebar = 0)
    {
        const auto size = ImGui::GetIO().DisplaySize;
        const float width = std::min(27.f * ImGui::GetFontSize(), size.x * .49f);
        ImGui::SetNextWindowPos({size.x-width, 0});
        ImGui::SetNextWindowSize({width, size.y});
        if (ImGui::Begin("Projectile Designer", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove))
        {
            try
            {
                Controls();
            }
            catch (const std::exception& e) { status = e.what(); }
        }
        ImGui::End();
        if (size.x <= width || size.y <= 0) return;
        const auto view = Matrix4::CreateLookAt(Vector3(0, std::sin(pitch), -std::cos(pitch))*distance,
                                                Vector3::Zero, Vector3::UnitY);
        app.GetCameraManager()->SetManualView(view);
        const auto proj = studio::assets::Projection(app, size, sidebar, width);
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
