#pragma once
#include "FlightPanel.h"
#include "KitGameplay/Projectile/ProjectileJson.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "GearUI/Theme.h"
#include "../Common/Project.h"
#include "../AssetDesigner/Preview.h"
#include "KitGameplay/Projectile/ProjectileDocument.h"
#include "Camera/CameraManager.h"
#include "GearEditor/PreviewGuides.h"
#include "KitGameplay/Projectile/ProjectileDesc.h"
#include "KitGameplay/Projectile/ProjectileGroup.h"
#include "KitGameplay/Projectile/ProjectileEffect.h"
#include "KitGameplay/Projectile/ProjectileShot.h"
#include "KitWorld/Particle/ParticleEffectDesc.h"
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
    DefinitionPaths paths{{}, {}};
    ProjectileDocument document;
    std::vector<std::string> particles;
    std::string id, status, diagnostic;
    ProjectileAsset asset;
    bool Dirty() const { return id != document.File().stem().string() || document.Dirty(asset); }
    ProjectileDesc& draft{asset.desc};
    std::vector<std::string> scripts;
    bool shareLua{};
    bool play{}, loop{}, aiming{true};
    float pitch{1.46f}, distance{22}, elapsed{};
    Vector3 aim{3,0,6};
    std::unique_ptr<Projectile> target;
    Vector3 center{};
    std::unique_ptr<ProjectileEffect> effect;
    std::unique_ptr<Projectile> impactEffect, lingering;
    float lingerRemaining{};
    std::vector<std::deque<Vector3>> trails;

    explicit Editor(toy::Application& owner) : app(owner) {}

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
        auto next = document.Open(paths, path);
        shareLua = false;
        Stop();
        asset = std::move(next);
        center = Vector3::Zero;
        pitch = draft.orbit && draft.orbit->startHeight != 0 ? .45f : 1.46f;
        id = path.stem().string();
        status.clear();
    }

    std::function<void(const fs::path&)> beforeSave;
    std::function<void()> saved;
    std::function<void(const std::string&, const std::string&)> scriptSaved;

    bool AcceptScript(const std::string& name, const std::string& source)
    {
        const auto result = document.AcceptScript(asset, name, source);
        if (result == ProjectileDocument::Update::Conflict)
        {
            status = Tr("Script changed on disk. Reload ") + name;
        }
        return result == ProjectileDocument::Update::Accepted;
    }

    void Save()
    {
        const auto file = ProjectileDocument::Destination(paths, id);
        ProjectileDocument::ResolvePreview(paths, draft);
        if (beforeSave)
        {
            beforeSave(file);
        }
        const auto written = document.Save(paths, file, asset, shareLua);
        shareLua = false;
        if (saved)
        {
            saved();
        }
        if (scriptSaved)
        {
            for (const auto& [name, source] : written)
            {
                scriptSaved(name, source);
            }
        }
        RefreshScripts();
        status = Tr("Saved ") + id;
    }

    void RefreshScripts() { scripts = ProjectileDocument::ListScripts(paths); }

    const toy::ColliderComponent* Lock() const
    {
        return aiming && target ? target->GetActorHandle().Resolve()->GetComponent<toy::ColliderComponent>() : nullptr;
    }

    // ゲーム側のフォールバックを保ちながら、プレビューでは Lua エラーを表示する。
    ProjectileBehavior ScriptBehavior(const std::string& code, bool shared)
    {
        if (code.empty())
        {
            return {};
        }
        return [this, shared, tick = LuaProjectileBehavior(code)](const FlightContext& ctx) {
            try
            {
                auto action = tick(ctx);
                if (shared ? action != "Orbit" && action != "Release"
                           : action != "Straight" && action != "Stop" && action != "Home")
                {
                    throw std::invalid_argument(Tr("Unknown action: ") + action);
                }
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
        asset.Validate();
        const auto particles = ProjectileDocument::ResolvePreview(paths, draft);
        ProjectileCreateInfo marker;
        marker.lifeTime = draft.LifeTime();
        marker.colliderHalfSize = .1f;
        target = std::make_unique<Projectile>(&app, marker);
        target->SetPosition(aim);
        effect = std::make_unique<ProjectileEffect>(app, asset, particles.flight, center, Lock() ? aim - center : Vector3::UnitZ,
            Lock(), [this](const auto& source, bool shared) { return ScriptBehavior(source, shared); });
        for (size_t i = 0; i < effect->Count(); ++i)
        {
            trails.emplace_back().push_back(effect->Shot(i).GetPosition());
        }
        status = Tr("Playing");
        play = false;
    }

    // 現在の先頭弾の位置で、物理判定を発生させずに命中演出を確認する。
    void PreviewImpact(bool hurtbox)
    {
        if (!draft.impact)
        {
            return;
        }
        const auto particles = ProjectileDocument::ResolvePreview(paths, draft);
        const auto position = effect ? effect->Shot(0).GetPosition() : center;
        Stop();
        const auto& hit = *draft.impact;
        lingerRemaining = hit.lingerSec;
        if (lingerRemaining > 0)
        {
            auto info = MakeProjectileCreateInfo(draft, particles.flight);
            info.lifeTime = lingerRemaining;
            lingering = std::make_unique<Projectile>(&app, info);
            lingering->SetPosition(position);
            lingering->SetVisible(true);
        }
        impactEffect = PlayProjectileImpact(app, hit, particles.impact, position, hurtbox);
        status = Tr(hurtbox ? "Target impact" : "Wall impact");
    }

    void Update(float dt)
    {
        try
        {
            if (play)
            {
                Start();
            }
            if (lingering && (lingerRemaining -= dt) <= 0)
            {
                lingering.reset();
            }
            if (impactEffect && impactEffect->IsExpired())
            {
                impactEffect.reset();
            }
            if (!effect)
            {
                return;
            }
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
                if (trails[i].size() > 160)
                {
                    trails[i].pop_front();
                }
            }
        }
        catch (const std::exception& e) { Stop(); status = e.what(); }
    }

    void Controls()
    {
        ImGui::TextColored(toy::kit::gear::theme::Accent(), "%s", Tr("PROJECTILE DESIGNER"));
        if (ImGui::InputText(Label("Name"), &id))
        {
            shareLua = false;
        }
        const bool copy = !document.File().empty() && document.File().stem() != id;
        if (copy && (document.HasOriginal(draft.individualScript) || document.HasOriginal(draft.groupScript)))
        {
            ImGui::Checkbox(Label("Share original Lua files"), &shareLua);
            ImGui::TextWrapped("%s", Tr(shareLua ? "Edits affect all users of these scripts." :
                                                  "Copy Lua files under the new name."));
        }
        if (ImGui::Button(Label(copy ? "Save As..." : "Save")) && !paths.GameRoot().empty())
        {
            Save();
        }
        ImGui::TextWrapped("%s", status.c_str());
        if (!diagnostic.empty())
        {
            ImGui::TextWrapped("%s", diagnostic.c_str());
        }
        if (ImGui::Button(Label("Play / Restart")))
        {
            play = true;
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("Stop")))
        {
            Stop();
        }
        ImGui::SameLine();
        ImGui::Checkbox(Label("Loop"), &loop);
        ImGui::SameLine();
        ImGui::Text("%.2f s", elapsed);
        ImGui::SeparatorText(Tr("Appearance"));
        if (ImGui::BeginCombo(Label("Particle"), draft.particle.c_str()))
        {
            for (auto& name : particles)
            {
                if (ImGui::Selectable(name.c_str()))
                {
                    draft.particle = name;
                }
            }
            ImGui::EndCombo();
        }
        bool impact = draft.impact.has_value();
        if (ImGui::Checkbox(Label("Custom impact"), &impact))
        {
            if (impact)
            {
                draft.impact.emplace();
            }
            else
            {
                draft.impact.reset();
            }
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
                if (ImGui::Selectable(Tr("None"), h.particle.empty()))
                {
                    h.particle.clear();
                }
                for (const auto& name : particles)
                {
                    if (ImGui::Selectable(name.c_str(), h.particle == name))
                    {
                        h.particle = name;
                    }
                }
                ImGui::EndCombo();
            }
            if (!h.particle.empty())
            {
                ImGui::DragFloat(Label("Impact duration (s)"), &h.particleSec, .01f, .001f, 1000, "%.3f", ImGuiSliderFlags_AlwaysClamp);
            }
            ImGui::InputTextWithHint(Label("Target hit SE"), toy::kit::DefinitionPaths::SEPath("...").c_str(), &h.hitSE);
            if (!h.hitSE.empty())
            {
                ImGui::SliderFloat(Label("Volume"), &h.volume, 0, 1, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            }
            const bool targetHit = ImGui::Button(Label("Target impact"));
            ImGui::SameLine();
            const bool wallHit = ImGui::Button(Label("Wall impact"));
            ImGui::TreePop();
            if (targetHit || wallHit)
            {
                PreviewImpact(targetHit);
            }
        }
        FlightPanel{asset, document, paths, id, scripts}.Draw();
        ImGui::SeparatorText(Tr("Preview##View"));
        if (ImGui::Checkbox(Label("Lock target"), &aiming) && aiming)
        {
            play = true;
        }
        ImGui::DragFloat3(Label("Target##Aim"), &aim.x, .1f);
        ImGui::DragFloat3(Label("Caster"), &center.x, .1f);
        ImGui::SliderFloat(Label("Zoom"), &distance, 2, 120);
        ImGui::SliderFloat(Label("Elevation##Camera"), &pitch, .1f, 1.56f);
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
            catch (const std::exception& e)
            {
                const std::string message = e.what();
                status = Tr(e.what());
                for (const char* prefix : {"Script changed on disk. Reload ", "Missing impact sound"})
                {
                    if (message.starts_with(prefix))
                    {
                        status = Tr(prefix) + message.substr(std::char_traits<char>::length(prefix));
                    }
                }
            }
        }
        ImGui::End();
        if (size.x <= width || size.y <= 0)
        {
            return;
        }
        const auto view = Matrix4::CreateLookAt(Vector3(0, std::sin(pitch), -std::cos(pitch))*distance,
                                                Vector3::Zero, Vector3::UnitY);
        app.GetCameraManager()->SetManualView(view);
        const auto proj = studio::assets::Projection(app, size, sidebar, width);
        PreviewGuides guides{view, proj, size, ImGui::GetBackgroundDrawList()};
        guides.Grid(std::min(50.f,distance));
        guides.Axes();
        for (auto& path : trails)
        {
            for (size_t i = 1; i < path.size(); ++i)
            {
                guides.Line(path[i-1], path[i], IM_COL32(82,222,205,160));
            }
        }
        if (aiming)
        {
            guides.Line(aim-Vector3::UnitX*.4f, aim+Vector3::UnitX*.4f, IM_COL32(255,160,60,255));
            guides.Line(aim-Vector3::UnitZ*.4f, aim+Vector3::UnitZ*.4f, IM_COL32(255,160,60,255));
        }
    }
};
}
