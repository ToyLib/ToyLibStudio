#include "Utils/Log.h"
#include "KitScene/IScene.h"
#include "KitScene/SceneDiagnostics.h"
#include "KitScene/SceneDefinitionResolver.h"
#include "KitCharacter/Actions/AttackAction.h"
#include <limits>
#include "KitCore/GameFlow.h"
#include "KitUI/HUD/HudWidgets.h"
#include "Graphics/Sprite/TextSpriteComponent.h"
#include "UI/MessageBoxActor.h"
#include "UI/ConfirmDialogActor.h"
#include "UI/UIStack.h"
#include "Asset/AssetManager.h"
#include "Graphics/Sprite/NineSliceSpriteComponent.h"
#include "KitObject/SceneCaptureRuntime.h"
#include "Engine/Core/ActorManager.h"
#include <algorithm>

namespace toy::kit {

void IScene::UpdatePhaseScreen(float deltaTime)
{
    const auto* phase = mPhases.State();
    if (!phase || !phase->screen)
    {
        return;
    }
    const auto& screen = *phase->screen;
    mScreenTime += deltaTime;
    const float reveal = screen.fadeOut + screen.blackout;
    const float end = reveal + screen.fadeIn + screen.hold;
    auto* renderer = mApp->GetRenderer();
    if (renderer && !screen.title.empty() && mScreenTime >= screen.fadeOut)
    {
        if (!mScreenBackground)
        {
            auto* card = CreateActor<Actor>();
            mScreenBackground = card->CreateComponent<SpriteComponent>(200);
            mScreenBackground->SetTexture(mApp->GetAssetManager()->GetWhite1x1Texture());
            mScreenBackground->SetIsTopLeft(false);
            mScreenBackground->SetColor(Vector3{});
            mScreenTitle = card->CreateComponent<TextSpriteComponent>(201);
            mScreenTitle->SetIsTopLeft(false);
        }
        if (!mScreenTitle->IsVisible() || mScreenTitle->GetText().empty())
        {
            mScreenBackground->SetVisible(true);
            mScreenTitle->SetVisible(true);
            mScreenTitle->SetFont(StandardFont(screen.fontSize));
            mScreenTitle->SetColor(Vector3{screen.color[0], screen.color[1], screen.color[2]});
            mScreenTitle->SetText(screen.title);
        }
        const auto root = toy::GetUIRootRect(renderer);
        const auto center = root.GetPoint(toy::UIAnchor::Center);
        mScreenBackground->GetOwner()->SetPosition(Vector3{center.x, center.y, 0.f});
        mScreenBackground->SetScale(root.size.x, root.size.y);
    }
    if (mScreenFinished)
    {
        return;
    }
    // 章タイトルは暗転の下で生成し、背景と一緒にフェードインする。
    float alpha = 1.f;
    if (mScreenTime < screen.fadeOut)
    {
        alpha = mScreenTime / screen.fadeOut;
    }
    else if (mScreenTime >= reveal)
    {
        if (screen.fadeIn > 0.f)
        {
            alpha = std::max(0.f, 1.f - (mScreenTime - reveal) / screen.fadeIn);
        }
        else if (!screen.title.empty())
        {
            alpha = 0.f;
        }
    }
    if (mFlow)
    {
        mFlow->SetFade(alpha);
    }
    else if (renderer)
    {
        renderer->SetFade(alpha);
    }
    if (mScreenTime >= end)
    {
        mScreenFinished = true;
        EmitSignal(Events::Phase::ScreenFinished, {{"sceneId", mSceneID}, {"phaseId", mPhases.Current()}});
    }
}

void IScene::SetHudLayout(HudLayoutDesc layout)
{
    layout.Validate();
    mCodeHud = std::move(layout);
}

void IScene::ValidateActorHudAssets(const HudLayoutDesc& hud) const
{
    auto* assets = mApp->GetAssetManager();
    for (const auto& image : {hud.lockOnMarkers.candidate, hud.lockOnMarkers.locked})
    {
        if (!image.empty())
        {
            const auto [mount, path] = assets->SplitPath(image);
            if (!assets->GetTexture(mount, path))
            {
                throw std::runtime_error("Cannot load lock-on marker: " + image);
            }
        }
    }
    for (const auto& [id, style] : hud.nameBoards.styles)
    {
        const auto [mount, path] = assets->SplitPath(style.font);
        if (!assets->GetFont(mount, path, style.fontSize))
        {
            throw std::runtime_error("Cannot load name board font: " + style.font);
        }
    }
}

bool IScene::ApplyHud(const SceneDefinitionResolver& resolver)
{
    SceneDiagnostics report{Paths()};
    auto layout = resolver.Hud(mCodeHud, report);
    mHudFile = report.hudFile;
    mHudLoadIssues = report.issues;
    if (layout)
    {
        InspectHud(report, *layout);
    }
    for (const auto& issue : report.issues)
    {
        toy::LogWarn("[Scene] %s", issue.c_str());
    }
    if (!layout)
    {
        return false;
    }
    try
    {
        // メニューを差し替える前に表示素材を読み込む。以降は AssetManager のキャッシュを使う。
        ValidateActorHudAssets(*layout);
        LoadMenus(mMenuRoots, &*layout);
        mHud.SetLayout(std::move(*layout), GetUIRootRect(mApp->GetRenderer()));
    }
    catch (const std::exception& error)
    {
        mHudLoadIssues.push_back(error.what());
        toy::LogWarn("[Scene] HUD: %s", error.what());
        return false;
    }
    return true;
}


bool IScene::ReadPlayerGauge(const HudGaugeSource& source, HudGauge& gauge)
{
    auto* player = PlayerRuntime();
    if (!player || !player->GetBody().IsActive())
    {
        return false;
    }
    if (source.kind == HudGaugeSource::Kind::PlayerHP)
    {
        return mActorHud.ApplyHealth(gauge, player->GetBody().GetStatus());
    }
    const auto resource = player->Resource(source.resource).lock();
    if (!resource)
    {
        return false;
    }
    if (source.kind == HudGaugeSource::Kind::PlayerCooldown)
    {
        gauge.SetRatio(resource->cooldown.Progress());
        return true;
    }
    // 従来の MP と同様、表示時だけ整数に切り捨てる。
    auto display = [](float value) {
        return static_cast<int>(std::min<double>(value, std::numeric_limits<int>::max()));
    };
    const auto& pool = resource->pool;
    gauge.SetValue(display(pool.Value()), display(pool.Max()));
    if (pool.Max() < 1 || pool.Max() > double(std::numeric_limits<int>::max()))
    {
        gauge.SetRatio(pool.Value() / pool.Max());
    }
    return true;
}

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

void IScene::EmitHudEvent(const std::string& event)
{
    // 編集中や外部で変更された HUD の不正なイベントでゲームを停止させない。
    try { EmitSignal(event); }
    catch (const std::exception& e) { toy::LogError("HUD %s: %s", event.c_str(), e.what()); }
}

bool IScene::OpenHudMenu(const InputState& input)
{
    for (const auto& slot : mHud.Layout().slots)
    {
        if (slot.menu && std::ranges::any_of(slot.menu->buttons, [&](Button b) { return input.Pressed(b); }))
        {
            return ShowMenu(slot.menu->id, &slot.layout);
        }
    }
    return false;
}

std::vector<MenuAction> IScene::GetPauseMenuItems()
{
    return PauseActions(mHud.Layout().pauseMenu);
}

bool IScene::ShowResult(const ResultDesc& desc)
{
    if (!mFlow || mResultMenu || (!desc.retry && desc.titleScene.empty()) ||
        (desc.retry && !mRegistered) ||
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
    mResultMenu->Show(labels, [this, retry = desc.retry, phase = desc.retryPhase, title = desc.titleScene](int index) {
        if (retry && index == 0)
        {
            if (phase.empty())
            {
                RequestRestart();
            }
            else
            {
                mFlow->RequestPhaseStart(GetSceneID(), phase, GameFlow::PhaseStartMode::Retry);
            }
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
    auto settings = desc;
    if (!settings.font && settings.defaultFontPath.empty())
    {
        settings.defaultFontPath = StandardUI::FontPath;
    }
    auto* box = CreateActor<MessageBoxActor>(settings);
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
                desc.font = StandardFont(24);
                mHudSample = CreateActor<MessageBoxActor>(desc);
            }
            ApplyHudMessageStyle(*mHudSample, sample.rect, sample.style);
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
