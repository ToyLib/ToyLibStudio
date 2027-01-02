#pragma once

#include "KitCharacter/CharacterRuntime.h"
#include "Asset/AssetManager.h"
#include "Engine/Core/Application.h"
#include "Asset/Material/Texture.h"
#include "Graphics/Sprite/TextSpriteComponent.h"
#include <cmath>

namespace toy::kit
{
struct ActionSlotState
{
    bool enabled{true};
    float seconds{};
};

struct ActionSlot
{
    Button button{};
    std::string label;
    std::string icon;
    Vector3 color;
    std::string skillId{};
};

// HUD の一つのパネルとして配置し、各ボタンの表示部品は同じ Actor に持たせる。
class ActionBar final : public toy::Actor
{
public:
    ActionBar(toy::Application* app, std::shared_ptr<toy::TextFont> font,
               std::shared_ptr<toy::TextFont> small, const runtime::CharacterRuntime* player,
              const std::array<ActionSlot, 8>& slots, Button modifier = Button::L2)
        : Actor(app), mSlots(slots), mModifier(modifier)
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
        for (size_t i = 0; i < mSlots.size(); ++i)
        {
            const auto& slot = mSlots[i];
            auto& tile = mTiles[i];
            const float x = (i < 4 ? -116.f : 116.f) + kX[i % 4];
            const float y = kY[i % 4];
            tile.rim = picture(disc, 90, x, y, 54, 54);
            tile.face = picture(disc, 91, x, y, 49, 49);
            tile.name = slot.label;
            std::string iconPath = slot.icon;
            if (!slot.skillId.empty() && player)
            {
                const auto& skills = player->Skills();
                const auto skill = std::ranges::find(skills, slot.skillId, &toy::kit::SkillDesc::id);
                if (skill != skills.end())
                {
                    tile.name = skill->name;
                    iconPath = skill->icon;
                    tile.usesMp = skill->resource == "MP";
                }
            }
            if (!iconPath.empty())
            {
                auto [mount, path] = assets->SplitPath(iconPath);
                auto icon = assets->GetTexture(mount, path);
                if (icon)
                {
                    tile.icon = picture(icon, 92, x, y - 7, 25, 25);
                }
            }
            tile.label = text(tile.icon ? small : font, x, y + (tile.icon ? 12 : 0), "");
            picture(disc, 94, x + 19, y - 17, 21, 21)->SetColor(Vector3{.06f, .06f, .11f});
            tile.key = text(small, x + 19, y - 17, "");
        }
        mTrigger = picture(disc, 90, 0, 0, 58, 34);
        mCaption = text(font, 0, 0, "");
        Show(false);
    }

    void Show(bool visible)
    {
        if (!visible)
        {
            Read({});
        }
        for (auto* sprite : mSprites)
        {
            sprite->SetVisible(visible);
        }
    }

    void Read(const toy::InputState& input)
    {
        mHeld = input.Down(mModifier);
        for (size_t i = 0; i < mSlots.size(); ++i)
        {
            mTiles[i].pressed = input.Down(mSlots[i].button) && mHeld;
        }
    }

    bool Held() const { return mHeld; }

    void Paint(const std::array<ActionSlotState, 8>& states, bool magicCooling)
    {
        const Vector3 gold{1.f, .81f, .39f};
        const Vector3 ink{.07f, .08f, .14f};
        const auto* input = GetApp()->GetInputSystem();
        const auto caption = input->ButtonLabel(mModifier);
        mCaption->SetText(caption);
        mCaption->SetScale(caption.size() > 5 ? .55f : 1.f, 1.f);
        mTrigger->SetColor(mHeld ? gold : ink);
        mCaption->SetColor(mHeld ? ink : gold);
        for (size_t i = 0; i < mTiles.size(); ++i)
        {
            auto& tile = mTiles[i];
            const bool assigned = states[i].enabled && !tile.name.empty();
            const float seconds = states[i].seconds;
            const bool cooling = seconds > 0 || (magicCooling && tile.usesMp);
            const bool selected = assigned && tile.pressed;
            const float alpha = assigned ? (mHeld || selected ? 1.f : .85f) : .48f;
            tile.rim->SetColor(selected ? Vector3::One : assigned && mHeld ? gold : Vector3(.58f, .53f, .43f));
            tile.face->SetColor(selected ? gold : assigned && !cooling ? mSlots[i].color : ink);
            tile.face->SetAlpha(alpha);
            tile.rim->SetAlpha(alpha);
            tile.key->SetText(input->ButtonLabel(mSlots[i].button));
            tile.key->SetColor(assigned ? gold : Vector3(.62f, .62f, .65f));
            if (tile.icon)
            {
                tile.icon->SetAlpha(!assigned ? 0.f : cooling ? .32f : alpha);
            }
            tile.label->SetText(!assigned ? "－" : seconds > 0
                ? std::to_string(static_cast<int>(std::ceil(seconds))) + "秒" : tile.name);
            tile.label->SetAlpha(assigned ? 1.f : .38f);
        }
    }

private:
    static constexpr std::array<float, 4> kX{-54, 0, 54, 0};
    static constexpr std::array<float, 4> kY{0, -45, 0, 45};
    std::array<ActionSlot, 8> mSlots;
    Button mModifier{};
    struct Tile
    {
        toy::SpriteComponent* rim{};
        toy::SpriteComponent* face{};
        toy::SpriteComponent* icon{};
        toy::TextSpriteComponent* label{};
        toy::TextSpriteComponent* key{};
        std::string name;
        bool usesMp{};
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

}
