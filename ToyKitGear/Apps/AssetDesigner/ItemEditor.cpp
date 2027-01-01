#include "Editor.h"
#include "../Common/GameplayEffectEditor.h"
#include "KitGameplay/Item/ItemDocument.h"
#include "GearUI/ImGuiSystem.h"
#include "Graphics/Sprite/NineSliceSpriteComponent.h"
#include "UI/UILayout.h"
#include <imgui_stdlib.h>

namespace studio::assets {
namespace {
using namespace toy::kit;
using gear::Label;
using gear::Tr;

class ItemEditor final : public Editor
{
    toy::Application& app;
    ItemDocument document;
    ItemDesc draft;
    History<ItemDesc> history;
    std::string status, shown;
    std::vector<std::string> references;
    gear::ImGuiSystem::PanelHandle panel;
    toy::Actor* actor{};
    toy::NineSliceSpriteComponent* icon{};

    void Refresh()
    {
        try { references = document.References(); }
        catch (const std::exception& e) { status = e.what(); }
    }

    void Draw()
    {
        if (gear::ImGuiSystem::Get(app)->IsEditorHidden())
        {
            return;
        }
        const auto size = ImGui::GetIO().DisplaySize;
        const float width = std::min(460.f, size.x * .5f);
        ImGui::SetNextWindowPos({size.x - width, 0});
        ImGui::SetNextWindowSize({width, size.y});
        if (ImGui::Begin("Item Designer", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove |
                          ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings))
        {
            ImGui::SeparatorText(Tr("Item Designer"));
            ImGui::BeginDisabled(!document.IsNew());
            ImGui::InputText(Label("Item ID"), &draft.id);
            ImGui::EndDisabled();
            ImGui::InputText(Label("Name"), &draft.name);
            ImGui::InputText(Label("Category"), &draft.category);
            if (ImGui::BeginCombo(Label("Icon"), draft.icon.c_str()))
            {
                if (ImGui::Selectable(Label("None"), draft.icon.empty()))
                {
                    draft.icon.clear();
                }
                for (const auto& path : document.Icons())
                {
                    if (ImGui::Selectable(path.c_str(), draft.icon == path))
                    {
                        draft.icon = path;
                    }
                }
                ImGui::EndCombo();
            }
            ImGui::InputTextMultiline(Label("Description"), &draft.description, {0, 100});
            ImGui::InputInt(Label("Stack limit"), &draft.maxStack);
            ImGui::InputInt(Label("Sort order"), &draft.sortOrder);
            bool usable = draft.use.has_value();
            if (ImGui::Checkbox(Label("Usable item"), &usable))
            {
                if (usable)
                {
                    draft.use.emplace().effects.push_back(toy::kit::effect::Definitions().front().Create());
                }
                else
                {
                    draft.use.reset();
                }
            }
            if (draft.use)
            {
                ImGui::Checkbox(Label("Consume on use"), &draft.use->consume);
                gear::EditGameplayEffects(draft.use->effects);
            }
            if (ImGui::Button(Label("Save")))
            {
                try
                {
                    beforeSave(document.Destination(draft.id));
                    document.Save(draft);
                    ChangedDocument();
                    status = Tr("Saved");
                    Refresh();
                }
                catch (const std::exception& e) { status = e.what(); }
            }
            if (!document.IsNew())
            {
                ImGui::SameLine();
                if (ImGui::Button(Label("Delete")))
                {
                    ImGui::OpenPopup("delete-item");
                }
                if (ImGui::BeginPopup("delete-item"))
                {
                    ImGui::Text("%s  %s", Tr("Delete item?"), draft.id.c_str());
                    if (ImGui::Button(Label("Delete")))
                    {
                        try
                        {
                            document.Delete();
                            draft = {};
                            references.clear();
                            status.clear();
                            ChangedDocument();
                        }
                        catch (const std::exception& e) { status = e.what(); }
                        ImGui::CloseCurrentPopup();
                    }
                    ImGui::SameLine();
                    if (ImGui::Button(Label("Cancel")))
                    {
                        ImGui::CloseCurrentPopup();
                    }
                    ImGui::EndPopup();
                }
            }
            ImGui::SeparatorText(Tr("Object references"));
            for (const auto& ref : references)
            {
                ImGui::TextUnformatted(ref.c_str());
            }
            if (!status.empty())
            {
                ImGui::TextWrapped("%s", status.c_str());
            }
        }
        ImGui::End();
    }
public:
    ItemEditor(toy::Application& owner, const Project& project) : app(owner), document(project.Paths()) {}
    void Start(const Key& key) override
    {
        if (!key.logical.empty())
        {
            document.Open(key.logical.stem().string());
        }
        draft = document.Baseline();
        ResetHistory();
        Resume();
    }
    bool Dirty() const override { return draft != document.Baseline(); }
    fs::path File() const override { return document.Logical(); }
    void ResetHistory() override { history.Reset(draft); }
    void Commands() override { Changes(history, draft, [this](const auto& value) { draft = value; }); }
    void Suspend() override
    {
        panel.reset();
        ReleaseActor(actor);
        icon = nullptr;
        shown.clear();
    }
    void Resume() override
    {
        DefaultLighting(app);
        Refresh();
        actor = app.GetActorManager()->Create<toy::Actor>();
        icon = actor->CreateComponent<toy::NineSliceSpriteComponent>(100, toy::VisualLayer::UI);
        icon->SetBorder(0);
        icon->SetVisible(false);
        panel = gear::ImGuiSystem::Get(app)->RegisterPanel([this] { Draw(); });
    }
    void Tick(float) override
    {
        const auto area = toy::GetUIRootRect(app.GetRenderer());
        icon->SetOffset(Vector3{area.size.x * .4f - 80, area.size.y * .5f - 80, 0});
        icon->SetSize(Vector2{160, 160});
        if (shown == draft.icon)
        {
            return;
        }
        shown = draft.icon;
        icon->SetVisible(false);
        if (shown.empty())
        {
            return;
        }
        auto* assets = app.GetAssetManager();
        const auto [mount, file] = assets->SplitPath(shown);
        auto texture = assets->GetTexture(mount, file);
        icon->SetTexture(texture);
        icon->SetVisible(bool(texture));
    }
};
}
Tool MakeItem(toy::Application& app, const Project& project)
{
    return std::make_unique<ItemEditor>(app, project);
}
} // namespace studio::assets
