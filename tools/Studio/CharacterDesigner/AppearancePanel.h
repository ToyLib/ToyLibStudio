#pragma once

#include "KitCore/ProjectPaths.h"
#include "Project.h"
#include "ToyLib.h"
#include "Audio/SoundComponent.h"
#include "Graphics/Billboard/TextBillboardComponent.h"
#include "Graphics/Sprite/GroundConformSpriteComponent.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <algorithm>

namespace character_designer {

// キャラクターの外見設定を編集し、プレビューで確認するためのパネル。
class AppearancePanel
{
public:
    explicit AppearancePanel(toy::Application& app) : assets(*app.GetAssetManager())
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
        ImGui::SeparatorText("Rendering");
        ImGui::Checkbox("Toon", &look.toon);
        ImGui::SetItemTooltip("陰影を段階的に描画します。輪郭は Toon がオフでも表示できます。");
        float width = std::max(0.f, (look.contour - 1.f) * 100.f);
        if (ImGui::DragFloat("Outline width", &width, .01f, 0.f, 20.f, "%.2f%%", ImGuiSliderFlags_AlwaysClamp))
        {
            look.contour = 1.f + width / 100.f;
        }
        ImGui::SetItemTooltip("輪郭用のモデルを拡大する割合です。0%% で非表示。0.1〜1%% から試してください。");
        ImGui::SeparatorText("Assets");
        if (ImGui::Button("Refresh assets"))
        {
            Scan();
        }
        ImGui::TextWrapped("画像は Studio/Textures、足音は Studio/SE から選びます。None で設定を解除できます。");
        ImGui::SeparatorText("Sound");
        soundPanelVisible = true;
        if (Pick("Footstep WAV", c.footstepSound, sounds))
        {
            StopPreview();
        }
        ImGui::BeginDisabled(c.footstepSound.empty());
        int volume = static_cast<int>(c.footstepVolume * 100.f + .5f);
        if (ImGui::SliderInt("Footstep Volume", &volume, 0, 100, "%d%%", ImGuiSliderFlags_AlwaysClamp))
        {
            c.footstepVolume = volume / 100.f;
            if (previewSound->IsPlaying())
            {
                previewSound->SetVolume(c.footstepVolume);
            }
        }
        if (ImGui::Button(previewSound->IsPlaying() ? "Stop##Footstep" : "Preview##Footstep"))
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
            ImGui::TextWrapped("足音を再生できません。WAV ファイルと音声出力を確認してください。");
        }
        ImGui::SeparatorText("Name board");
        if (Pick("Font", look.font, fonts))
        {
            dirty = true;
        }
        ImGui::BeginDisabled(look.font.empty());
        ImGui::InputText("Name", &c.name);
        if (ImGui::SliderInt("Font size", &look.fontSize, 1, 256, "%d", ImGuiSliderFlags_AlwaysClamp))
        {
            dirty = true;
        }
        ImGui::SliderFloat("Height", &look.nameHeight, -5, 30, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::Checkbox("Use Scene Settings", &look.useSceneNameBoard);
        if (look.useSceneNameBoard)
        {
            ImGui::TextWrapped("ゲームではシーンの表示距離を使用します。ここでは距離制限なしで表示します。");
        }
        ImGui::BeginDisabled(look.useSceneNameBoard);
        ImGui::DragFloat("Max Distance", &look.nameMaxDistance, 0.1f, 0, 1000, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::BeginDisabled(look.nameMaxDistance <= 0);
        ImGui::DragFloat("Fade Distance", &look.nameFadeDistance, 0.1f, 0, 1000, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::EndDisabled();
        ImGui::TextWrapped("最大距離が 0 なら常時表示。最大距離の手前から指定した幅でフェードします。");
        ImGui::EndDisabled();
        if (ImGui::ColorEdit3("Color", look.nameColor.data()))
        {
            dirty = true;
        }
        ImGui::Checkbox("Show HP", &look.showHpOnNameBoard);
        ImGui::EndDisabled();
        if (!look.font.empty() && c.name.empty())
        {
            ImGui::TextWrapped("名前を入力すると表示されます。");
        }

        ImGui::SeparatorText("Lock-on");
        ImGui::TextWrapped("Candidate は選択候補、Locked はロックオン中に足元に表示する画像です。");
        ImGui::Checkbox("Fit to Ground Plane", &look.fitToGroundPlane);
        ImGui::SetItemTooltip("地面より高い Plane や Ocean の表面に足元のマークを合わせます。");
        if (Pick("Candidate", look.candidateTexture, images))
        {
            preview = 1;
            dirty = true;
        }
        if (Pick("Locked", look.lockedTexture, images))
        {
            preview = 2;
            dirty = true;
        }
        ImGui::TextWrapped("プレビューだけに表示するマークを選びます。");
        if (ImGui::Combo("Preview", &preview, "Off\0Candidate\0Locked\0"))
        {
            dirty = true;
        }
        if (!dirty && !warning.empty())
        {
            ImGui::TextWrapped("%s", warning.c_str());
        }
    }

    void Reload() { StopPreview(); dirty = true; }

    void Update(const CharacterDesc& c, bool visible, const toy::kit::CharacterStatusRules& rules)
    {
        if (!visible || !soundPanelVisible)
        {
            StopPreview();
        }
        soundPanelVisible = false;
        const auto& look = c.appearance;
        if (dirty)
        {
            warning.clear();
            const auto [fontMount, fontRelative] = assets.SplitPath(look.font);
            board->SetFont(look.font.empty() ? nullptr : assets.GetFont(fontMount, fontRelative, look.fontSize));
            if (!look.font.empty() && !board->GetFont())
            {
                warning = "フォントを読み込めません。";
            }
            const auto& rgb = look.nameColor;
            board->SetColor(Vector3(rgb[0], rgb[1], rgb[2]));
            const auto& path = preview == 1 ? look.candidateTexture : look.lockedTexture;
            const auto [textureMount, textureRelative] = assets.SplitPath(path);
            marker->SetTexture(!preview || path.empty() ? nullptr : assets.GetTexture(textureMount, textureRelative));
            if (preview && !path.empty() && !marker->GetTexture())
            {
                warning += "画像を読み込めません。";
            }
            dirty = false;
        }
        std::string text = c.name;
        const auto status = rules.read ? rules.read(c.parameters) : std::nullopt;
        if (!text.empty() && status && look.showHpOnNameBoard)
        {
            // 編集中は満タンの表示幅を確認する。Play 中は個体のネームボードを使う。
            const auto maximum = std::to_string(status->maxHp);
            text += "  HP " + maximum + "/" + maximum;
        }
        board->SetDistanceFade(look.useSceneNameBoard ? 0.f : look.nameMaxDistance, look.nameFadeDistance);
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
        const toy::kit::StudioPaths paths(toy::kit::ProjectPaths::Base(assets));
        fonts = paths.AssetFiles(toy::kit::StudioPaths::Font, {".ttf", ".otf", ".ttc"});
        sounds = paths.AssetFiles(toy::kit::StudioPaths::SE, {".wav"});
        images = paths.Files(toy::kit::StudioPaths::Textures, {".png", ".jpg", ".jpeg", ".bmp"});
        dirty = true;
    }

    bool Pick(const char* label, std::string& value, const std::vector<std::string>& paths)
    {
        bool changed = false;
        if (ImGui::BeginCombo(label, value.empty() ? "None" : value.c_str()))
        {
            if (ImGui::IsWindowAppearing())
            {
                Scan();
            }
            if (ImGui::Selectable("None", value.empty()))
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
            ImGui::TextWrapped("素材一覧にありません。%s", value.c_str());
        }
        return changed;
    }

    toy::AssetManager& assets;
    toy::SoundComponent* previewSound{};
    bool soundPanelVisible = false;
    bool previewFailed = false;
    toy::TextBillboardComponent* board;
    toy::GroundConformSpriteComponent* marker;
    std::vector<std::string> fonts, images, sounds;
    int preview = 0;
    bool dirty = true;
    std::string warning;
};

} // namespace character_designer
