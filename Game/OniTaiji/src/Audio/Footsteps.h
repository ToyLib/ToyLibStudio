#pragma once

#include "KitCharacter/Character.h"
#include "KitCharacter/Definition/CharacterDesc.h"
#include "KitCore/GameApplication.h"
#include <cmath>

namespace onitaiji::sound
{

inline std::string_view Footing(std::string_view scene, Vector3 position)
{
    if (scene == "Snow")
    {
        return "Snow";
    }
    if (scene == "Mountain" || scene == "Onigashima")
    {
        return "Stone";
    }
    if (scene == "Coast")
    {
        return "Sand";
    }
    // 道は地形と別の景観メッシュ。生成スクリプトの道幅と広場の半径を使う。
    if (scene == "River")
    {
        if (position.z < 1.3f)
        {
            return "Gravel";
        }
        const float center = .68f * std::sin((position.z - 1.6f) * .24f / .87f);
        return std::abs(position.x - center) < 2.26f ? "Soil" : "Grass";
    }
    if (scene == "Village" || scene == "Ending")
    {
        if (scene == "Ending")
        {
            position -= Vector3(-17, 3.65f, -2.75f);
        }
        const float x = std::abs(position.x);
        const float z = position.z;
        if (x < 2.85f || (x < 17.f && std::abs(z - 4.f) < 2.36f) ||
            (std::abs(x - 10.f) < 1.9f && std::abs(z + 1.f) < 5.f))
        {
            return "Soil";
        }
        for (float center : {4.f, -17.f, 19.f})
        {
            if (std::hypot(x, z - center) < 5.48f)
            {
                return "Soil";
            }
        }
    }
    return "Grass";
}

inline void BindFootsteps(toy::Application* app, toy::kit::Character& body, const toy::kit::CharacterDesc& data)
{
    if (data.footstepSound.empty())
    {
        return;
    }
    // glTF の左右の足が下りる時点を、クリップの長さに対する割合で指定する。
    const auto& motion = data.motions;
    std::map<int, std::array<float, 2>> contacts;
    for (int clip : {motion.wander, motion.chase, motion.flee, motion.retreat, motion.strafe, motion.returnHome})
    {
        contacts[clip] = {.5f, 0.f};
    }
    if (data.id == "Momotaro")
    {
        const auto player = data.ResolvePlayerMotions();
        contacts[player.run] = {.33f, .83f};
        contacts[player.lockOnMove] = {.95f, .45f};
    }
    else if (data.id == "InumaruCompanion")
    {
        contacts[motion.wander] = contacts[motion.chase] = {0.f, .5f};
    }
    else if (data.id == "ShadowOni" || data.id == "Ninja")
    {
        contacts[motion.chase] = {.65f, .15f};
    }
    if (data.footstepSound != "Definitions/SE/Steps/Grass1.wav")
    {
        body.SetFootstepContacts(std::move(contacts));
        return;
    }
    body.SetFootstepContacts(std::move(contacts), [game = dynamic_cast<toy::kit::GameApplication*>(app)]
        (const Vector3& position, int foot)
    {
        const auto surface = Footing(game ? game->GetGameFlow().CurrentRegisteredID() : "", position);
        return "Definitions/SE/Steps/" + std::string(surface) + (foot == 0 ? "1.wav" : "2.wav");
    });
}

} // namespace onitaiji::sound
