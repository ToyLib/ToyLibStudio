#include "FieldScene.h"
#include "KitCharacter/Actions/AttackAction.h"
#include "Asset/AssetManager.h"
#include "Asset/Material/Texture.h"
#include "Graphics/Sprite/TextSpriteComponent.h"
#include "UI/UIStack.h"
#include <cmath>
#include <span>

namespace onitaiji
{
namespace
{
using toy::Button;
struct CommandSlot
{
    Button button;
    const char* key;
    const char* label;
    const char* icon;
    Vector3 color;
};

// 左は村の桃の力と同じ順。右は桃太郎の Field / Battle 入力に合わせる。
const std::array<CommandSlot, 8> kSlots{{
    {Button::DPadLeft, "←", "生命", "Items/Peach", Vector3{.22f, .59f, .38f}},
    {Button::DPadUp, "↑", "記憶", "Items/Peach", Vector3{.18f, .46f, .78f}},
    {Button::DPadRight, "→", "破邪", "Items/Peach", Vector3{.68f, .29f, .23f}},
    {Button::DPadDown, "↓", "", "", {}},
    {Button::X, "X", "回復", "Skills/Heal", Vector3{.12f, .46f, .38f}},
    {Button::Y, "Y", "火球", "Skills/FireBall", Vector3{.68f, .23f, .12f}},
    {Button::B, "B", "剣撃", "", Vector3{.24f, .34f, .60f}},
    {Button::A, "A", "跳躍", "", Vector3{.28f, .41f, .50f}}
}};
constexpr std::array<float, 4> kX{-54, 0, 54, 0};
constexpr std::array<float, 4> kY{0, -45, 0, 45};
}

// HUD の一つのパネルとして配置し、各ボタンの表示部品は同じ Actor に持たせる。
class CommandBar final : public toy::Actor
{
public:
    CommandBar(toy::Application* app, std::shared_ptr<toy::TextFont> font,
               std::shared_ptr<toy::TextFont> small)
        : Actor(app)
    {
        auto* assets = app->GetAssetManager();
        auto disc = assets->GetRoundedRectTexture(12);
        auto picture = [&](auto texture, int order, float x, float y, float w, float h)
        {
            auto* sprite = CreateComponent<toy::SpriteComponent>(order);
            sprite->SetTexture(texture);
            sprite->SetScale(w / texture->GetWidth(), h / texture->GetHeight());
            Place(sprite, x, y);
            return sprite;
        };
        auto text = [&](auto face, float x, float y, const char* label)
        {
            auto* sprite = CreateComponent<toy::TextSpriteComponent>(98);
            sprite->SetFont(face);
            sprite->SetShadow(Vector2{1, 2}, .85f);
            sprite->SetText(label);
            Place(sprite, x, y);
            return sprite;
        };
        for (size_t i = 0; i < kSlots.size(); ++i)
        {
            const auto& slot = kSlots[i];
            auto& tile = mTiles[i];
            const float x = (i < 4 ? -116.f : 116.f) + kX[i % 4];
            const float y = kY[i % 4];
            tile.rim = picture(disc, 90, x, y, 54, 54);
            tile.face = picture(disc, 91, x, y, 49, 49);
            if (*slot.icon)
            {
                auto icon = assets->GetTexture("Definitions", std::string("Textures/") + slot.icon + ".png");
                if (icon)
                {
                    tile.icon = picture(icon, 92, x, y - 7, 25, 25);
                }
            }
            tile.label = text(tile.icon ? small : font, x, y + (tile.icon ? 12 : 0), "");
            picture(disc, 94, x + 19, y - 17, 21, 21)->SetColor(Vector3{.06f, .06f, .11f});
            tile.key = text(small, x + 19, y - 17, slot.key);
        }
        mTrigger = picture(disc, 90, 0, 0, 58, 34);
        mCaption = text(font, 0, 0, "L2");
        Show(false);
    }

    void Show(bool visible)
    {
        for (auto* sprite : mSprites)
        {
            sprite->SetVisible(visible);
        }
    }

    void Read(const toy::InputState& input)
    {
        mHeld = input.Down(Button::L2);
        for (size_t i = 0; i < kSlots.size(); ++i)
        {
            mTiles[i].pressed = input.Down(kSlots[i].button) && mHeld;
        }
    }

    bool Held() const { return mHeld; }

    void Paint(std::span<const float> powers, bool magicCooling, std::size_t firstPower, bool skipMemory)
    {
        const Vector3 gold{1.f, .81f, .39f};
        const Vector3 ink{.07f, .08f, .14f};
        mTrigger->SetColor(mHeld ? gold : ink);
        mCaption->SetColor(mHeld ? ink : gold);
        for (size_t i = 0; i < mTiles.size(); ++i)
        {
            auto& tile = mTiles[i];
            const auto& slot = kSlots[i];
            const bool power = !(skipMemory && i == 1) && i >= firstPower && i - firstPower < powers.size();
            const bool assigned = i >= 4 || power;
            const float seconds = power ? powers[i - firstPower] : 0.f;
            const bool cooling = seconds > 0 || (magicCooling && (slot.button == Button::X || slot.button == Button::Y));
            const bool selected = assigned && tile.pressed;
            const float alpha = assigned ? (mHeld || selected ? 1.f : .85f) : .48f;
            tile.rim->SetColor(selected ? Vector3::One : assigned && mHeld ? gold : Vector3(.58f, .53f, .43f));
            tile.face->SetColor(selected ? gold : assigned && !cooling ? slot.color : ink);
            tile.face->SetAlpha(alpha);
            tile.rim->SetAlpha(alpha);
            tile.key->SetColor(assigned ? gold : Vector3(.62f, .62f, .65f));
            if (tile.icon)
            {
                tile.icon->SetAlpha(!assigned ? 0.f : cooling ? .32f : alpha);
            }
            tile.label->SetText(!assigned ? "－" : seconds > 0
                ? std::to_string(static_cast<int>(std::ceil(seconds))) + "秒" : slot.label);
            tile.label->SetAlpha(assigned ? 1.f : .38f);
        }
    }

private:
    struct Tile
    {
        toy::SpriteComponent* rim{};
        toy::SpriteComponent* face{};
        toy::SpriteComponent* icon{};
        toy::TextSpriteComponent* label{};
        toy::TextSpriteComponent* key{};
        bool pressed{};
    };
    std::array<Tile, 8> mTiles{};
    std::vector<toy::SpriteComponent*> mSprites;
    toy::SpriteComponent* mTrigger{};
    toy::TextSpriteComponent* mCaption{};
    bool mHeld{};

    void Place(toy::SpriteComponent* sprite, float x, float y)
    {
        sprite->SetIsTopLeft(false);
        sprite->SetOffset(Vector3{x, y, 0});
        mSprites.push_back(sprite);
    }
};

void FieldScene::BindCommandBar()
{
    if (std::string_view(GetSceneID()) == "River")
    {
        return;
    }
    mCommandBar = CreateActor<CommandBar>(StandardFont(18), StandardFont(14));
    Hud().Bind("CommandBar", toy::kit::HudSlotType::Panel, {Vector2(20, 554), Vector2(400, 148)},
        [this](const toy::UIRect& rect, const std::string&)
        {
            mCommandBar->SetPosition(Vector3{rect.Left() + rect.size.x / 2, rect.Top() + rect.size.y / 2, 0});
        },
        [this]
        {
            if (!mPlayer || mLost || mGroupFailed || GetApp()->GetUIStack()->IsGamePaused())
            {
                return false;
            }
            const auto& phase = Phases().Current();
            return mCommandBar->Held() || mPlayer->IsTargetLocked() || phase.starts_with("Wave") ||
                phase == "Duel" || phase == "MidBoss" || phase == "ShadowBattle" ||
                phase == "GrandmotherFound" || phase == "GrandmotherHealed" || CanUsePeaches();
        },
        [this](bool visible) { mCommandBar->Show(visible); });
}

void FieldScene::ReadCommandInput(const toy::InputState& input)
{
    if (mCommandBar)
    {
        mCommandBar->Read(input);
    }
}

void FieldScene::UpdateCommandBar()
{
    if (mCommandBar && mPlayer)
    {
        const auto mp = mPlayer->Resource("MP").lock();
        std::span<const float> powers;
        std::size_t firstPower{};
        if (Phases().Current() == "GrandmotherFound" || Phases().Current() == "VillageWave1" ||
            Phases().Current() == "VillageWave3Purified" || Phases().Current() == "VillageWaveBoss")
        {
            powers = std::span{mCooldowns}.first<1>();
        }
        else if (Phases().Current() == "GrandmotherHealed")
        {
            firstPower = 1;
            powers = std::span{mCooldowns}.subspan<1, 1>();
        }
        else if (Phases().Current().starts_with("VillageWave2"))
        {
            powers = std::span{mCooldowns}.first<2>();
        }
        else if (CanUsePeaches())
        {
            powers = mCooldowns;
        }
        mCommandBar->Paint(powers, mp && mp->cooldown.IsActive(), firstPower, Phases().Current() == "VillageWave3");
    }
}
}
