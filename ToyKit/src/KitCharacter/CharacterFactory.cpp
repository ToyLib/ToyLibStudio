#include "Definition/CharacterValidation.h"
#include "Utils/Log.h"
#include "KitCharacter/CharacterFactory.h"
#include "KitCharacter/CharacterRuntime.h"
#include "KitCharacter/Definition/CharacterFile.h"
#include "Asset/Animation/AnimationClip.h"
#include "Asset/AssetManager.h"

namespace toy::kit::character {
namespace {
Vector3 XYZ(const std::array<float, 3>& v)
{
    return Vector3(v[0], v[1], v[2]);
}

void ApplyBody(const CharacterDesc& c, CharacterCreateInfo& body)
{
    detail::ValidateCharacterBody(c);
    body.definitionId = c.id;
    body.model = c.model;
    if (c.UsesAgentMovement())
    {
        body.control = CharacterCreateInfo::Control::Agent;
        body.turnSpeedDegPerSec = c.turnSpeedDegPerSec;
    }
    body.parameters = c.parameters;
    body.markers = c.markers;
    body.lights = c.appearance.lights;
    body.idleClip = c.ResolveMotions().idle;
    body.invulnerableDuringAttack = c.invulnerableDuringAttack;
    body.invulnerableGlowColor = XYZ(c.appearance.invulnerableGlowColor);
    body.enableGroundPose = c.enableGroundPose;
    body.footstepSound = c.footstepSound;
    body.footstepVolume = c.footstepVolume;
    body.nameBoard.showHp = c.appearance.showHpOnNameBoard;
    body.nameBoard.name = c.appearance.font.empty() ? "" : c.name;
    body.nameBoard.fontPath = c.appearance.font;
    body.nameBoard.fontSize = c.appearance.fontSize;
    body.nameBoard.color = XYZ(c.appearance.nameColor);
    body.nameBoard.outline = c.appearance.nameOutline;
    body.candidateTexture = c.appearance.candidateTexture;
    body.fitToGroundPlane = c.appearance.fitToGroundPlane;
    body.lockedTexture = c.appearance.lockedTexture;
    body.nameBoard.useSceneDistance = c.appearance.useSceneNameBoard;
    body.nameBoard.maxDistance = c.appearance.nameMaxDistance;
    body.nameBoard.fadeDistance = c.appearance.nameFadeDistance;
    body.nameBoard.height = c.appearance.nameHeight;
    body.cancelRootTranslationBone = c.appearance.rootBone;
    body.toonRender = c.appearance.toon;
    body.contourFactor = c.appearance.contour;
    body.scale = c.scale;
    body.yawOffsetDeg = c.yaw;
    body.colliderOffset = XYZ(c.body.offset);
    body.colliderScale = XYZ(c.body.scale);
    body.hurtboxes = c.hurtboxes;
    body.visionFovDeg = c.vision.fov;
    body.visionMaxDist = c.vision.distance;
    body.visionNearDist = c.vision.nearDistance;
    body.visionRequireLOS = c.vision.requireLOS;
}

void ConfigureAIBody(CharacterCreateInfo& body, toy::ColliderFilter filter)
{
    body.colliderFlags = toy::C_GROUND | toy::C_WALL | toy::C_FOOT;
    body.enableVision = true;
    body.visionFilter = filter;
}
} // namespace

CharacterCreateInfo MakeCharacterCreateInfo(const CharacterDesc& c)
{
    CharacterCreateInfo body;
    ApplyBody(c, body);
    if (c.combat)
    {
        body.hitboxes = c.combat->hitboxes;
        body.windows = c.combat->windows;
        body.hitParameters = c.combat->hitParameters;
        body.knockback = c.combat->knockback;
    }
    return body;
}

CharacterCreateInfo MakeNPCCreateInfo(const CharacterDesc& c)
{
    CharacterCreateInfo body;
    ApplyBody(c, body);
    ConfigureAIBody(body, EnemyVisionFilter(EnemyTargeting::Fixed));
    return body;
}

std::string ColliderModelIssue(const CharacterDesc& data, const toy::Mesh& mesh)
{
    const auto check = [&](const auto& parts) -> std::string
    {
        for (const auto& part : parts)
        {
            if (!part.bone.empty() && !mesh.BoneIndices().contains(part.bone))
            {
                return "Unknown collider bone: " + part.id + " / " + part.bone;
            }
        }
        return {};
    };
    if (auto issue = check(data.hurtboxes); !issue.empty() || !data.combat)
    {
        return issue;
    }
    for (const auto& window : data.combat->windows)
    {
        if (static_cast<size_t>(window.clip) >= mesh.GetAnimationClips().size())
        {
            return "Unknown hit window clip: " + std::to_string(window.clip);
        }
    }
    return check(data.combat->hitboxes);
}

bool ValidCharacterModel(toy::Application& app, const CharacterDesc& data)
{
    auto* assets = app.GetAssetManager();
    const auto [mount, path] = assets->SplitPath(data.model);
    const auto mesh = assets->GetMesh(mount, path);
    return mesh && ValidMotions(data, mesh->GetAnimationClips().size()) && ColliderModelIssue(data, *mesh).empty();
}

namespace {
auto Factory(runtime::CharacterTemplate resolved, CharacterRole role, EnemyTargeting targeting)
{
    if (resolved.data.role != role)
    {
        throw std::invalid_argument("Unexpected role for " + resolved.data.id);
    }
    return [definition = std::make_shared<const runtime::CharacterTemplate>(std::move(resolved)), targeting]
        (toy::Application* app, const Vector3& pos, Prefab* target) -> std::unique_ptr<runtime::CharacterRuntime> {
        try
        {
            if (!ValidCharacterModel(*app, definition->data))
            {
                throw std::runtime_error("Invalid model or animation");
            }
            return std::make_unique<runtime::CharacterRuntime>(app, definition->Instantiate(), AgentPlacement{pos}, target, targeting);
        }
        catch (const std::exception& e)
        {
            toy::LogError("%s: %s", definition->data.id.c_str(), e.what());
            return nullptr;
        }
    };
}
}

CompanionFactory MakeCompanionFactory(runtime::CharacterTemplate resolved)
{
    return [create = Factory(std::move(resolved), CharacterRole::Companion, EnemyTargeting::Fixed)]
        (toy::Application* app, const Vector3& pos, Prefab& leader) { return create(app, pos, &leader); };
}

NPCFactory MakeNPCFactory(runtime::CharacterTemplate resolved)
{
    return Factory(std::move(resolved), CharacterRole::NPC, EnemyTargeting::Fixed);
}

EnemyFactory MakeEnemyFactory(runtime::CharacterTemplate resolved, EnemyTargeting targeting)
{
    return Factory(std::move(resolved), CharacterRole::Enemy, targeting);
}

CharacterCreateInfo MakeEnemyCreateInfo(const CharacterDesc& c, EnemyTargeting targeting)
{
    auto body = MakeCharacterCreateInfo(c);
    ConfigureAIBody(body, EnemyVisionFilter(targeting));
    body.colliderFlags |= toy::C_BODY | toy::C_ENEMY_TEAM;
    return body;
}

CharacterCreateInfo MakeCompanionCreateInfo(const CharacterDesc& c)
{
    auto body = MakeCharacterCreateInfo(c);
    body.colliderFlags = toy::C_PLAYER_TEAM | toy::C_BODY | toy::C_FOOT | toy::C_GROUND | toy::C_WALL;
    body.enableVision = true;
    body.visionFilter = EnemyBodyFilter();

    return body;
}

} // namespace toy::kit::character
