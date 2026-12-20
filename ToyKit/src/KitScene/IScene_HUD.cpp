#include "Utils/Log.h"
#include "KitScene/IScene.h"
#include "KitCore/GameFlow.h"
#include "KitUI/HUD/HudWidgets.h"
#include "Graphics/Sprite/TextSpriteComponent.h"
#include "UI/MessageBoxActor.h"
#include "UI/UIStack.h"
#include "Asset/AssetManager.h"
#include "Graphics/Sprite/NineSliceSpriteComponent.h"
#include "Graphics/Effect/SceneCaptureComponent.h"
#include "Engine/Core/ActorManager.h"
#include <algorithm>

namespace toy::kit {

std::shared_ptr<TextFont> IScene::StandardFont(int size) const
{
    const auto [fontMount, fontRelative] = mApp->GetAssetManager()->SplitPath(StandardUI::FontPath);
    return mApp->GetAssetManager()->GetFont(fontMount, fontRelative, size);
}

std::string IScene::ButtonLabel(Button button) const
{
    const auto* input = mApp->GetInputSystem();
    return input ? input->ButtonLabel(button) : std::string{};
}

bool IScene::ShowResult(const ResultDesc& desc)
{
    if (!mFlow || mResultMenu || (!desc.retry && desc.titleScene.empty()) ||
        (desc.retry && mRegisteredID.empty()) ||
        (!desc.titleScene.empty() && !mFlow->HasScene(desc.titleScene)))
    {
        return false;
    }

    std::vector<std::string> labels;
    if (desc.retry)
    {
        const auto key = ButtonLabel(Button::A);
        labels.push_back(desc.retryText + (key.empty() ? "" : "   " + key));
    }
    if (!desc.titleScene.empty())
    {
        labels.push_back(desc.titleText);
    }

    // 入力から直接開いて Tick が止まる場合にも結果を反映する。
    mHud.UpdateValues();
    auto list = desc.list;
    list.heading = desc.title;
    list.pauseGame = true;
    list.allowCancel = false;
    mResultMenu = CreateActor<ChoiceListActor>(list);
    mResultMenu->Show(labels, [this, retry = desc.retry, title = desc.titleScene](int index) {
        if (retry && index == 0)
        {
            RequestRestart();
        }
        else
        {
            RequestChange(title);
        }
    });
    return true;
}

MessageBoxActor* IScene::CreateHudMessageBox(std::string id, const MessageBoxActor::Desc& desc)
{
    auto* box = CreateActor<MessageBoxActor>(desc);
    Hud().BindMessageBox(std::move(id), box);
    return box;
}

Actor* IScene::HudCaptureActor(const std::string& preset) const
{
    auto it = mHudCaptures.find(preset);
    return it != mHudCaptures.end() ? it->second.Resolve() : nullptr;
}

Actor* IScene::EnsureHudCapture(const std::string& preset)
{
    if (auto* existing = HudCaptureActor(preset))
    {
        return existing;
    }
    auto it = mCapturePresets.find(preset);
    if (it == mCapturePresets.end())
    {
        return nullptr;
    }
    auto data = it->second;
    data.surface = false;
    // HUD の切り替えごとに mActors に無効なハンドルを蓄積しない。mHudCaptures で寿命を管理する。
    auto* actor = mApp->GetActorManager()->Create<Actor>();
    mHudCaptures[preset] = actor->GetHandle();
    actor->SetUpdateWhilePaused(true);
    if (data.mode == CaptureMode::Water)
    {
        actor->SetRotation(Quaternion(Vector3::UnitX, Math::ToRadians(90.f)));
    }
    auto* capture = AttachCapture(*actor, data);
    if (data.attachment.mode != CaptureMount::World)
    {
        if (auto* player = mCharacters.Player())
        {
            capture->Bind(player->GetActorHandle());
        }
        else
        {
            toy::LogWarn("Missing Player for HUD capture %s", preset.c_str());
        }
    }
    return actor;
}

// 編集パネルでの変更は描画中に届くため、テクスチャのロードと部品の生成は次の更新で行う。
void IScene::UpdateHud()
{
    if (!mHud.Empty())
    {
        mHud.Resize(GetUIRootRect(mApp->GetRenderer()));
    }
    mHud.UpdateVisibility();
    auto& sample = mHud.preview;
    if (sample.changed)
    {
        sample.changed = false;
        if (sample.id.empty())
        {
            if (mHudSample)
            {
                mHudSample->SetEnabled(false);
            }
        }
        else
        {
            if (!mHudSample)
            {
                MessageBoxActor::Desc desc;
                const auto [fontMount, fontRelative] = mApp->GetAssetManager()->SplitPath(desc.defaultFontPath);
                desc.font = mApp->GetAssetManager()->GetFont(fontMount, fontRelative, 24);
                mHudSample = CreateActor<MessageBoxActor>(desc);
            }
            sample.style.ApplyTo(*mHudSample, sample.rect);
            sample.pages = mHudSample->PreviewMessage(sample.text);
        }
    }
    if (!mHud.ImagesChanged())
    {
        return;
    }
    const auto& images = mHud.Images();
    if (!images.empty() && !mHudImageActor)
    {
        mHudImageActor = CreateActor<toy::Actor>();
    }
    while (mHudSprites.size() < images.size())
    {
        mHudSprites.push_back(mHudImageActor->CreateComponent<toy::NineSliceSpriteComponent>());
    }
    for (size_t i = 0; i < mHudSprites.size(); ++i)
    {
        auto* sprite = mHudSprites[i];
        sprite->SetVisible(false);
        if (i >= images.size() || !images[i].visible)
        {
            sprite->SetTexture(nullptr);
            continue;
        }
        const auto& image = images[i];
        std::shared_ptr<Texture> texture;
        if (image.captureId.empty() && image.capturePreset.empty())
        {
            const auto [textureMount, textureRelative] = mApp->GetAssetManager()->SplitPath(image.texture);
            texture = mApp->GetAssetManager()->GetTexture(textureMount, textureRelative);
        }
        else if (auto* actor = image.capturePreset.empty() ? CaptureActor(image.captureId) : EnsureHudCapture(image.capturePreset))
        {
            if (auto* capture = actor->GetComponent<SceneCaptureComponent>())
            {
                texture = capture->GetColorTexture();
            }
        }
        if (!texture)
        {
            sprite->SetTexture(nullptr);
        }
        if (!texture || texture->GetWidth() <= 0 || texture->GetHeight() <= 0)
        {
            continue;
        }
        sprite->SetTexture(texture);
        sprite->SetDrawOrder(image.drawOrder);
        sprite->SetOffset(Vector3(image.rect.Left(), image.rect.Top(), 0));
        sprite->SetSize(image.rect.size);
        const auto& slice = image.nineSlice;
        // 分割なしでは中央の 1 枚だけを描く。小さい画像への差し替えでも UV を反転させない。
        if (slice.enabled && slice.Fits(texture->GetWidth(), texture->GetHeight()))
        {
            sprite->SetBorder(slice.left, slice.top, slice.right, slice.bottom);
        }
        else
        {
            sprite->SetBorder(0);
        }
        sprite->SetCornerScale(slice.cornerScale);
        sprite->SetVisible(true);
    }
    std::erase_if(mHudCaptures, [&](const auto& entry) {
        if (std::ranges::any_of(images, [&](const HudImage& image) {
                return image.visible && image.capturePreset == entry.first;
        }))
        {
            return false;
        }
        if (auto* actor = entry.second.Resolve())
        {
            actor->DestroyActor();
        }
        return true;
    });
    mHud.MarkImagesApplied();
}

} // namespace toy::kit
