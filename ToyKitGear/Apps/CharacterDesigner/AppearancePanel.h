#pragma once
#include "KitStudio/HudDocument.h"
#include "KitUI/HUD/ActorHud.h"
#include "KitCore/DefinitionPaths.h"

#include "KitCore/ProjectPaths.h"
#include "KitCore/FlowProject.h"
#include "KitScene/EnvironmentDocument.h"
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
        marker->SetVisible(false);
        Scan();
        if (!mEnvironments.empty())
        {
            mEnvironmentId = mEnvironments.begin()->first;
        }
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
        DrawEnvironment();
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
        ImGui::InputText(Label("Name"), &c.name);
        ImGui::SliderFloat(Label("Height"), &look.nameHeight, -5, 30, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        if (ImGui::BeginCombo(Label("Preview HUD"), mPreviewId.c_str()))
        {
            for (const auto& [id, boards] : mPreviewHuds)
            {
                if (ImGui::Selectable(id.c_str(), id == mPreviewId))
                {
                    mPreviewId = id;
                    mPreviewStyle.clear();
                    dirty = true;
                }
            }
            ImGui::EndCombo();
        }
        const auto& styles = PreviewBoards().styles;
        if (!styles.empty() && ImGui::BeginCombo(Label("Name board style"),
            mPreviewStyle.empty() ? Tr("Automatic") : mPreviewStyle.c_str()))
        {
            if (ImGui::Selectable(Tr("Automatic"), mPreviewStyle.empty()))
            {
                mPreviewStyle.clear();
                dirty = true;
            }
            for (const auto& [id, style] : styles)
            {
                if (ImGui::Selectable(id.c_str(), id == mPreviewStyle))
                {
                    mPreviewStyle = id;
                    dirty = true;
                }
            }
            ImGui::EndCombo();
        }
        if (!mAssetWarning.empty())
        {
            ImGui::TextWrapped("%s", mAssetWarning.c_str());
        }

        ImGui::SeparatorText(Tr("Lock-on"));
        ImGui::TextWrapped("%s", Tr("Candidate and Locked are the images shown at the feet of a lock-on candidate and a locked target."));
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

    const toy::kit::CharacterRendering& PreviewRendering() const
    {
        static const toy::kit::CharacterRendering defaults;
        return mEnvironmentId.empty() ? defaults : mEnvironments.at(mEnvironmentId);
    }

    void DrawEnvironment()
    {
        if (ImGui::BeginCombo(Label("Preview environment"), mEnvironmentId.empty() ? Tr("Default") : mEnvironmentId.c_str()))
        {
            if (ImGui::Selectable(Label("Default"), mEnvironmentId.empty()))
            {
                mEnvironmentId.clear();
            }
            ImGui::PushID("scenes");
            for (const auto& [id, rendering] : mEnvironments)
            {
                if (ImGui::Selectable(id.c_str(), id == mEnvironmentId))
                {
                    mEnvironmentId = id;
                }
            }
            ImGui::PopID();
            ImGui::EndCombo();
        }
    }

    void Reload() { StopPreview(); dirty = true; previewGlow = false; }

    Vector3 PreviewGlow(const CharacterDesc& c) const
    {
        const auto& rgb = c.appearance.invulnerableGlowColor;
        return previewGlow && c.invulnerableDuringAttack ? Vector3(rgb[0], rgb[1], rgb[2]) : Vector3::Zero;
    }

    const toy::kit::HudNameBoards& PreviewBoards() const { return PreviewHud().nameBoards; }

    const toy::kit::HudLayoutDesc& PreviewHud() const
    {
        static const toy::kit::HudLayoutDesc empty;
        return mPreviewId.empty() ? empty : mPreviewHuds.at(mPreviewId);
    }

    // 選択はプレビュー専用。編集中のキャラクターにも HUD 原本にも書き込まない。
    toy::kit::HudLayoutDesc PlayHud(const std::string& character) const
    {
        auto hud = PreviewHud();
        if (!mPreviewStyle.empty())
        {
            hud.nameBoards.characters[character] = mPreviewStyle;
        }
        return hud;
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
        const auto& markers = PreviewHud().lockOnMarkers;
        const auto* style = mPreviewStyle.empty() ? PreviewBoards().Find(c.id) : &PreviewBoards().styles.at(mPreviewStyle);
        if (dirty || mLastCharacter != c.id)
        {
            mLastCharacter = c.id;
            warning.clear();
            board->SetFont({});
            if (style)
            {
                const auto [mount, path] = assets.SplitPath(style->font);
                board->SetFont(assets.GetFont(mount, path, style->fontSize));
                if (!board->GetFont())
                {
                    warning = Tr("Cannot load the font. ");
                }
                board->SetColor(style->color);
                board->SetBlackOutline(style->outline);
            }
            const auto& path = preview == 1 ? markers.candidate : markers.locked;
            try
            {
                marker->SetTexture(preview ? toy::kit::ActorHud::LoadMarkerTexture(assets, path) : nullptr);
            }
            catch (const std::runtime_error&)
            {
                marker->SetTexture(nullptr);
                warning += Tr("Cannot load the image. ");
            }
            toy::kit::ActorHud::ConfigureMarker(*marker, markers);
            dirty = false;
        }
        std::string text = c.name;
        auto status = rules.read ? rules.read(c.parameters) : std::nullopt;
        if (!text.empty() && status && style && style->showHp)
        {
            // 編集中は満タンの表示幅を確認する。Play 中は個体のネームボードを使う。
            status->hp = status->maxHp;
            text = toy::kit::ActorHud::NameText(c.name, status);
        }
        board->SetText(text);
        board->GetOwner()->SetPosition(Vector3(0, look.nameHeight, 0));
        board->SetVisible(visible && PreviewBoards().enabled && board->GetFont() && !text.empty());
        marker->SetVisible(visible && markers.enabled && marker->GetTexture() &&
                           markers.Includes(c.id));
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

public:
    void Scan()
    {
        mPreviewHuds.clear();
        mAssetWarning.clear();
        mEnvironments.clear();
        std::vector<std::string> scenes;
        try
        {
            scenes = toy::kit::SceneCatalog(paths).ids;
        }
        catch (const std::exception& error)
        {
            mAssetWarning += std::string(error.what()) + "\n";
        }
        for (const auto& scene : scenes)
        {
            try
            {
                if (auto env = toy::kit::LoadSceneEnvironment(paths, scene))
                {
                    mEnvironments.emplace(scene, env->Settings().characterRendering);
                }
                for (const auto& preset : toy::kit::EnvironmentDocument::LoadPresets(paths, scene))
                {
                    mEnvironments.emplace(scene + " / " + preset.PresetID(), preset.Settings().characterRendering);
                }
            }
            catch (const std::exception& error)
            {
                mAssetWarning += scene + " / " + error.what() + "\n";
            }
        }
        if (!mEnvironmentId.empty() && !mEnvironments.contains(mEnvironmentId))
        {
            mAssetWarning += mEnvironmentId + " / " + Tr("Cannot load the preview environment. Using defaults.") + "\n";
            mEnvironmentId.clear();
        }
        const toy::kit::HudDocument document(paths, {});
        for (const auto& id : document.AvailableHuds())
        {
            try
            {
                auto hud = toy::kit::LoadHudLayout(paths.Source(toy::kit::DefinitionPaths::HUD(id)));
                if (!hud.nameBoards.styles.empty() || !hud.lockOnMarkers.candidate.empty() || !hud.lockOnMarkers.locked.empty())
                {
                    mPreviewHuds.emplace(id, std::move(hud));
                }
            }
            catch (const std::exception& error)
            {
                mAssetWarning += id + " / " + error.what() + "\n";
            }
        }
        if (!mPreviewHuds.contains(mPreviewId))
        {
            mPreviewId = mPreviewHuds.empty() ? "" : mPreviewHuds.begin()->first;
        }
        if (!PreviewBoards().styles.contains(mPreviewStyle))
        {
            mPreviewStyle.clear();
        }
        sounds = paths.AssetFiles(toy::kit::DefinitionPaths::SE, {".wav"});

        dirty = true;
    }

private:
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
    std::map<std::string, toy::kit::HudLayoutDesc> mPreviewHuds;
    std::string mPreviewId;
    std::string mPreviewStyle;
    std::string mLastCharacter;
    std::map<std::string, toy::kit::CharacterRendering> mEnvironments;
    std::string mEnvironmentId;
    std::string mAssetWarning;
    std::vector<std::string> sounds;
    int preview{};
    bool dirty{true};
    std::string warning;
};

} // namespace character_designer
