#pragma once

#include "KitCharacter/Character.h"
#include "KitCharacter/Definition/CharacterDesc.h"
#include "KitCore/GameApplication.h"
#include "KitScene/IScene.h"
#include "GroundAreas.h"
#include <algorithm>

namespace onitaiji::sound
{

inline constexpr toy::kit::FootstepSounds kSteps[] =
{
    {"Grass", "Definitions/SE/Steps/Grass1.wav", "Definitions/SE/Steps/Grass2.wav"},
    {"Snow", "Definitions/SE/Steps/Snow1.wav", "Definitions/SE/Steps/Snow2.wav"},
    {"Stone", "Definitions/SE/Steps/Stone1.wav", "Definitions/SE/Steps/Stone2.wav"},
    {"Sand", "Definitions/SE/Steps/Sand1.wav", "Definitions/SE/Steps/Sand2.wav"},
    {"Gravel", "Definitions/SE/Steps/Gravel1.wav", "Definitions/SE/Steps/Gravel2.wav"},
    {"Soil", "Definitions/SE/Steps/Soil1.wav", "Definitions/SE/Steps/Soil2.wav"},
};

inline std::string_view Footing(std::string_view scene, Vector3 position,
                                const toy::kit::SceneLayoutDesc* layout = nullptr)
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
    const bool river = scene == "River";
    if (!river && scene != "Village" && scene != "Ending")
    {
        return "Grass";
    }
    // 景観は非衝突メッシュ。配置の平行移動・回転・拡大率を戻して道を判定する。
    if (layout)
    {
        const auto& objects = layout->staticObjects;
        const auto it = std::ranges::find(objects, river ? "Object/RiverView" : "Object/VillageView",
                                          &toy::kit::PlacementDesc::type);
        if (it == objects.end() || it->scale.value_or(1.f) <= 0.f)
        {
            return "Grass";
        }
        auto inverse = it->rotation;
        inverse.Conjugate();
        position = Vector3::Transform(position - it->position, inverse) * (1.f / it->scale.value_or(1.f));
    }
    return river ? toy::kit::FootstepSurfaceAt(kRiverPaths, position, "Grass") :
                   toy::kit::FootstepSurfaceAt(kVillagePaths, position, "Grass");
}

inline void BindFootsteps(toy::Application* app, toy::kit::Character& body, const toy::kit::CharacterDesc& data)
{
    if (data.footstepSound.empty())
    {
        return;
    }
    // glTF の左右の足が下りる時点を、クリップの長さに対する割合で指定する。
    const auto& motion = data.ResolveMotions();
    std::map<int, std::array<float, 2>> contacts;
    for (int clip : {motion.wander, motion.chase, motion.flee, motion.retreat, motion.strafe, motion.returnHome})
    {
        contacts[clip] = {.5f, 0.f};
    }
    if (data.id == "Momotaro")
    {
        const auto player = data.ResolveMotions();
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
    if (!data.parameters.GetInt("surfaceFootsteps").value_or(0))
    {
        body.SetFootstepContacts(std::move(contacts));
        return;
    }
    auto* game = dynamic_cast<toy::kit::GameApplication*>(app);
    body.SetFootstepContacts(std::move(contacts), [game, fallback = data.footstepSound]
        (const Vector3& position, int foot)
    {
        const auto* scene = game ? game->GetGameFlow().CurrentScene() : nullptr;
        if (!scene)
        {
            return fallback;
        }
        const auto surface = Footing(game->GetGameFlow().CurrentRegisteredID(), position, scene->GetSceneLayoutDesc());
        return std::string(toy::kit::SelectFootstep(kSteps, surface, foot, fallback));
    });
}

} // namespace onitaiji::sound
