#include "KitWorld/Particle/ParticleJson.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "AssetDesigner/Editor.h"
#include "GearUI/ImGuiSystem.h"
#include "Editor.h"

namespace studio::assets {
struct ProjectileEditor final : Editor
{
    projectile_editor::Editor editor;
    toy::kit::gear::ImGuiSystem::PanelHandle panel;
    History<std::pair<std::string, toy::kit::ProjectileAsset>> history;
    bool restart{};

    ProjectileEditor(toy::Application& app, const Project& project) : editor(app)
    {
        editor.paths = project.Paths();
        editor.beforeSave = [this](const fs::path& path) { beforeSave(path); };
        editor.scriptSaved = [this](const auto& name, const auto& source) { scriptSaved(name, source); };
        editor.saved = [this] { ChangedDocument(); };
    }

    void Start(const Key& key) override
    {
        if (!key.logical.empty())
        {
            editor.Open(editor.paths.JsonSource(toy::kit::DefinitionPaths::Projectiles, key.logical));
        }
        Resume();
    }

    bool UsesParticle(const std::string& id) const override
    {
        return editor.draft.particle == id || (editor.draft.impact && editor.draft.impact->particle == id);
    }

    void ScriptSaved(const std::string& name, const std::string& source) override
    {
        if (editor.AcceptScript(name, source))
        {
            ResetHistory();
            previewChanged = true;
        }
    }

    void Resume() override
    {
        DefaultLighting(editor.app);
        editor.particles = toy::kit::ListParticleIds(editor.paths);
        editor.RefreshScripts();
        editor.play = restart || previewChanged;
        panel = toy::kit::gear::ImGuiSystem::Get(editor.app)->RegisterPanel([this] {
            editor.Draw(Sidebar());
        });
    }

    void Suspend() override
    {
        restart = editor.effect != nullptr;
        editor.Stop();
        panel.reset();
    }

    void Commands() override
    {
        ParticleLink(editor.draft.particle);
        if (editor.draft.impact && editor.draft.impact->particle != editor.draft.particle)
        {
            ParticleLink(editor.draft.impact->particle);
        }
        Changes(history, std::make_pair(editor.id, editor.asset), [&](const auto& state) {
            editor.Stop();
            editor.id = state.first;
            editor.asset = state.second;
        });
    }

    void ResetHistory() override { history.Reset({editor.id, editor.asset}); }

    fs::path File() const override
    {
        if (editor.document.File().empty())
        {
            return {};
        }
        return toy::kit::DefinitionPaths::Projectile(editor.document.File().stem().string());
    }
    bool Dirty() const override
    {
        return NeedsSave(!editor.document.File().empty(), !editor.id.empty() || !editor.draft.particle.empty(), editor.Dirty());
    }
    void Tick(float dt) override { editor.Update(dt); }
};

Tool MakeProjectile(toy::Application& app, const studio::Project& project)
{
    return std::make_unique<ProjectileEditor>(app, project);
}
}
