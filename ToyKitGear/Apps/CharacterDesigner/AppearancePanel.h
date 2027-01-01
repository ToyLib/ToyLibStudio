#pragma once
#include "KitUI/HUD/ActorHud.h"
#include "KitCore/DefinitionPaths.h"

#include "KitCore/ProjectPaths.h"
#include "Project.h"
#include "ToyLib.h"
#include "Audio/SoundComponent.h"
#include "Graphics/Billboard/TextBillboardComponent.h"
#include "Graphics/Sprite/GroundConformSpriteComponent.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <algorithm>
#include "GearUI/Text.h"

using toy::kit::gear::Items;
using toy::kit::gear::Label;
using toy::kit::gear::Tr;

namespace character_designer {

// キャラクターの外見設定を編集し、プレビューで確認するためのパネル。
class AppearancePanel
{
public:
    AppearancePanel(toy::Application& app, const toy::kit::DefinitionPaths& projectPaths)
        : assets(*app.GetAssetManager()), paths(projectPaths)
    {
        board = app.GetActorManager()->Create<toy::Actor>()->CreateComponent<toy::TextBillboardComponent>(101);
        previewSound = board->GetOwner()->CreateComponent<toy::SoundComponent>();
        board->SetScale(.01f);
        board->SetVisible(false);
        marker = app.GetActorManager()->Create<toy::Actor>()->CreateComponent<toy::GroundConformSpriteComponent>();
        marker->SetSize(5, 5);
        marker->SetBlendAdd(false);
        marker->SetGroundLift(.2f);
        marker->SetVisible(false);
        Scan();
    }

    AppearancePanel(const AppearancePanel&) = delete;
    AppearancePanel& operator=(const AppearancePanel&) = delete;

    void RemoveActors()
    {
        StopPreview();
        board->GetOwner()->DestroyActor();
        marker->GetOwner()->DestroyActor();
    }

    // モデルと外観に関する項目をまとめて編集し、プレビューに使う値を更新する。
    void Draw(CharacterDesc& c)
    {
        auto& look = c.appearance;
        ImGui::SeparatorText(Tr("Rendering"));
        ImGui::Checkbox(Label("Toon"), &look.toon);
        ImGui::SetItemTooltip("%s", Tr("Draws shading in steps. The outline can be shown even when Toon is off."));
        float width = (look.contour - 1.f) * 100.f;
        if (ImGui::DragFloat(Label("Outline width"), &width, .01f, -10.f, 20.f, "%.2f%%", ImGuiSliderFlags_AlwaysClamp))
        {
            look.contour = 1.f + width / 100.f;
        }
        ImGui::SetItemTooltip("%s", Tr("Scale of the outline model. 0% or less hides it. Try 0.1-1% first."));
        ImGui::Checkbox(Label("Invulnerable during attacks"), &c.invulnerableDuringAttack);
        ImGui::BeginDisabled(!c.invulnerableDuringAttack);
        ImGui::ColorEdit3(Label("Invulnerable glow"), look.invulnerableGlowColor.data());
        ImGui::SetItemTooltip("%s", Tr("Black disables the glow without disabling invulnerability."));
        ImGui::Checkbox(Label("Preview glow"), &previewGlow);
        ImGui::EndDisabled();
        ImGui::SeparatorText(Tr("Assets"));
        if (ImGui::Button(Label("Refresh assets")))
        {
            Scan();
        }
        using Paths = toy::kit::DefinitionPaths;
        ImGui::TextWrapped(Tr("Images come from %s and footsteps from %s. Choose None to clear."),
                           Paths::Prefix(Paths::Textures).c_str(), Paths::Prefix(Paths::SE).c_str());
        ImGui::SeparatorText(Tr("Sound"));
        panelVisible = true;
        if (Pick(Label("Footstep WAV"), c.footstepSound, sounds))
        {
            StopPreview();
        }
        ImGui::BeginDisabled(c.footstepSound.empty());
        int volume = static_cast<int>(c.footstepVolume * 100.f + .5f);
        if (ImGui::SliderInt(Label("Footstep Volume"), &volume, 0, 100, "%d%%", ImGuiSliderFlags_AlwaysClamp))
        {
            c.footstepVolume = volume / 100.f;
            if (previewSound->IsPlaying())
            {
                previewSound->SetVolume(c.footstepVolume);
            }
        }
        if (ImGui::Button(previewSound->IsPlaying() ? Label("Stop##Footstep") : Label("Preview##Footstep")))
        {
            if (previewSound->IsPlaying())
            {
                StopPreview();
            }
            else
            {
                StartPreview(c);
            }
        }
        ImGui::EndDisabled();
        if (previewFailed)
        {
            ImGui::TextWrapped("%s", Tr("Cannot play the footstep. Check the WAV file and audio device."));
        }
        ImGui::SeparatorText(Tr("Name board"));
        if (Pick(Label("Font"), look.font, fonts))
        {
            dirty = true;
        }
        ImGui::BeginDisabled(look.font.empty());
        ImGui::InputText(Label("Name"), &c.name);
        if (ImGui::SliderInt(Label("Font size"), &look.fontSize, 1, 256, "%d", ImGuiSliderFlags_AlwaysClamp))
        {
            dirty = true;
        }
        ImGui::SliderFloat(Label("Height"), &look.nameHeight, -5, 30, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::Checkbox(Label("Use Scene Settings"), &look.useSceneNameBoard);
        if (look.useSceneNameBoard)
        {
            ImGui::TextWrapped("%s", Tr("The game uses the scene's display distance. It is shown here without a distance limit."));
        }
        ImGui::BeginDisabled(look.useSceneNameBoard);
        ImGui::DragFloat(Label("Max Distance"), &look.nameMaxDistance, 0.1f, 0, 1000, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::BeginDisabled(look.nameMaxDistance <= 0);
        ImGui::DragFloat(Label("Fade Distance"), &look.nameFadeDistance, 0.1f, 0, 1000, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::EndDisabled();
        ImGui::TextWrapped("%s", Tr("A max distance of 0 always shows it. It fades over the given width before the max distance."));
        ImGui::EndDisabled();
        if (ImGui::ColorEdit3(Label("Color"), look.nameColor.data()))
        {
            dirty = true;
        }
        ImGui::Checkbox(Label("Black outline"), &look.nameOutline);
        ImGui::Checkbox(Label("Show HP"), &look.showHpOnNameBoard);
        ImGui::EndDisabled();
        if (!look.font.empty() && c.name.empty())
        {
            ImGui::TextWrapped("%s", Tr("Enter a name to show it."));
        }

        ImGui::SeparatorText(Tr("Lock-on"));
        ImGui::TextWrapped("%s", Tr("Candidate and Locked are the images shown at the feet of a lock-on candidate and a locked target."));
        ImGui::Checkbox(Label("Fit to Ground Plane"), &look.fitToGroundPlane);
        ImGui::SetItemTooltip("%s", Tr("Places the foot mark on a Plane or Ocean surface above the ground."));
        if (Pick(Label("Candidate"), look.candidateTexture, images))
        {
            preview = 1;
            dirty = true;
        }
        if (Pick(Label("Locked"), look.lockedTexture, images))
        {
            preview = 2;
            dirty = true;
        }
        ImGui::TextWrapped("%s", Tr("Selects the mark shown in this preview only."));
        if (ImGui::Combo(Label("Preview"), &preview, Items("Off\0Candidate\0Locked\0")))
        {
            dirty = true;
        }
        if (!dirty && !warning.empty())
        {
            ImGui::TextWrapped("%s", warning.c_str());
        }
    }

    void Reload() { StopPreview(); dirty = true; previewGlow = false; }

    Vector3 PreviewGlow(const CharacterDesc& c) const
    {
        const auto& rgb = c.appearance.invulnerableGlowColor;
        return previewGlow && c.invulnerableDuringAttack ? Vector3(rgb[0], rgb[1], rgb[2]) : Vector3::Zero;
    }

    void Update(const CharacterDesc& c, bool visible, const toy::kit::CharacterStatusRules& rules)
    {
        if (!visible || !panelVisible)
        {
            previewGlow = false;
            StopPreview();
        }
        panelVisible = false;
        const auto& look = c.appearance;
        if (dirty)
        {
            warning.clear();
            const auto [fontMount, fontRelative] = assets.SplitPath(look.font);
            board->SetFont(look.font.empty() ? nullptr : assets.GetFont(fontMount, fontRelative, look.fontSize));
            if (!look.font.empty() && !board->GetFont())
            {
                warning = Tr("Cannot load the font. ");
            }
            const auto& rgb = look.nameColor;
            board->SetColor(Vector3(rgb[0], rgb[1], rgb[2]));
            const auto& path = preview == 1 ? look.candidateTexture : look.lockedTexture;
            const auto [textureMount, textureRelative] = assets.SplitPath(path);
            marker->SetTexture(!preview || path.empty() ? nullptr : assets.GetTexture(textureMount, textureRelative));
            if (preview && !path.empty() && !marker->GetTexture())
            {
                warning += Tr("Cannot load the image. ");
            }
            dirty = false;
        }
        std::string text = c.name;
        auto status = rules.read ? rules.read(c.parameters) : std::nullopt;
        if (!text.empty() && status && look.showHpOnNameBoard)
        {
            // 編集中は満タンの表示幅を確認する。Play 中は個体のネームボードを使う。
            status->hp = status->maxHp;
            text = toy::kit::ActorHud::NameText(c.name, status);
        }
        board->SetDistanceFade(look.useSceneNameBoard ? 0.f : look.nameMaxDistance, look.nameFadeDistance);
        board->SetBlackOutline(look.nameOutline);
        board->SetText(text);
        board->GetOwner()->SetPosition(Vector3(0, look.nameHeight, 0));
        board->SetVisible(visible && board->GetFont() && !text.empty());
        marker->SetFitToGroundPlane(look.fitToGroundPlane);
        marker->SetVisible(visible && marker->GetTexture());
    }

private:
    void StartPreview(const CharacterDesc& c)
    {
        const auto [mount, path] = assets.SplitPath(c.footstepSound);
        previewSound->SetSound(mount, path);
        previewSound->SetVolume(c.footstepVolume);
        previewSound->SetLoop(true);
        previewSound->Play();
        previewFailed = !previewSound->IsPlaying();
    }

    void StopPreview()
    {
        previewFailed = false;
        previewSound->Stop();
    }

    void Scan()
    {
        fonts = paths.AssetFiles(toy::kit::DefinitionPaths::Font, {".ttf", ".otf", ".ttc"});
        sounds = paths.AssetFiles(toy::kit::DefinitionPaths::SE, {".wav"});
        images = paths.Files(toy::kit::DefinitionPaths::Textures, {".png", ".jpg", ".jpeg", ".bmp"});
        dirty = true;
    }

    bool Pick(const char* label, std::string& value, const std::vector<std::string>& paths)
    {
        bool changed = false;
        if (ImGui::BeginCombo(label, value.empty() ? Tr("None") : value.c_str()))
        {
            if (ImGui::IsWindowAppearing())
            {
                Scan();
            }
            if (ImGui::Selectable(Label("None"), value.empty()))
            {
                value.clear();
                changed = true;
            }
            for (const auto& path : paths)
            {
                if (ImGui::Selectable(path.c_str(), path == value))
                {
                    value = path;
                    changed = true;
                }
                if (path == value)
                {
                    ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::EndCombo();
        }
        if (!value.empty() && !std::binary_search(paths.begin(), paths.end(), value))
        {
            ImGui::TextWrapped(Tr("Not in the asset list. %s"), value.c_str());
        }
        return changed;
    }

    toy::AssetManager& assets;
    toy::kit::DefinitionPaths paths;
    toy::SoundComponent* previewSound{};
    bool previewGlow{};
    bool panelVisible{};
    bool previewFailed{};
    toy::TextBillboardComponent* board;
    toy::GroundConformSpriteComponent* marker;
    std::vector<std::string> fonts, images, sounds;
    int preview{};
    bool dirty{true};
    std::string warning;
};

} // namespace character_designer
