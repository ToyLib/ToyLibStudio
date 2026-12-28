#pragma once
#include "Document.h"
#include "Preview.h"
#include "Engine/Core/Application.h"
#include "GearUI/Text.h"
#include <imgui.h>
#include <functional>
#include <memory>

namespace studio::assets {
struct Editor
{
    virtual ~Editor() = default;
    virtual bool Dirty() const = 0;
    virtual void Tick(float) = 0;
    virtual void Input(const toy::InputState&) {}
    virtual toy::SimulationMode Mode() const { return toy::SimulationMode::Running; }
    virtual void Suspend() = 0;
    virtual void Start(const Key&) { Resume(); }
    virtual void Resume() = 0;
    virtual fs::path File() const = 0;
    virtual void ResetHistory() = 0;
    // Suspended editors have no actors. Rebuild only when brought to the foreground.
    virtual bool UsesParticle(const std::string&) const { return false; }
    virtual void ScriptSaved(const std::string&, const std::string&) {}
    std::function<void(const std::string&, const std::string&)> scriptSaved;
    bool previewChanged{};
    virtual void Commands() {}
    std::function<void(const fs::path&)> beforeSave;
    std::function<void()> documentChanged;
    void ChangedDocument()
    {
        if (documentChanged)
        {
            documentChanged();
        }
    }
    std::function<void(const std::string&)> openParticle;
    void ParticleLink(const std::string& id)
    {
        if (!id.empty() && ImGui::SmallButton((std::string(toy::kit::gear::Tr("Edit Particle")) + "  " + id).c_str()))
        {
            openParticle(id);
        }
    }
    template<class T, class Apply>
    void Changes(History<T>& history, const T& value, Apply apply)
    {
        if (!ImGui::IsAnyItemActive() || history.states.empty())
        {
            history.Record(value);
        }
        for (int step : {-1, 1})
        {
            ImGui::BeginDisabled(step < 0 ? history.cursor == 0 : history.cursor+1 >= history.states.size());
            if (ImGui::Button(toy::kit::gear::Label(step < 0 ? "Undo" : "Redo")))
            {
                if (auto next = history.Step(step))
                {
                    apply(*next);
                }
            }
            ImGui::EndDisabled();
            if (step < 0)
            {
                ImGui::SameLine();
            }
        }
    }
};
using Tool = std::unique_ptr<Editor>;
Tool MakeItem(toy::Application&, const Project&);
Tool MakeObject(toy::Application&, const Project&);
Tool MakeParticle(toy::Application&, const Project&);
Tool MakeProjectile(toy::Application&, const Project&);
Tool MakeCharacter(toy::Application&, const Project&);
Tool MakeTerrain(toy::Application&, const Project&);
}
