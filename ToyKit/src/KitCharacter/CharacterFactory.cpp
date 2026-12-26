#include "CharacterValidation.h"
#include "Utils/Log.h"
#include "KitCore/ProjectPaths.h"
#include "KitCore/DefinitionPaths.h"
#include "KitCharacter/CharacterFactory.h"
#include "KitCharacter/CharacterRuntime.h"
#include "KitCharacter/CharacterCatalog.h"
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
    body.model = c.model;
    if (c.UsesAgentMovement())
    {
        body.control = CharacterCreateInfo::Control::Agent;
        body.turnSpeedDegPerSec = c.turnSpeedDegPerSec;
    }
    body.parameters = c.parameters;
    body.markers = c.markers;
    body.lights = c.appearance.lights;
    body.idleClip = c.motions.idle;
    body.invulnerableDuringAttack = c.invulnerableDuringAttack;
    body.invulnerableGlowColor = XYZ(c.appearance.invulnerableGlowColor);
    body.enableGroundPose = c.enableGroundPose;
    body.footstepSound = c.footstepSound;
    body.footstepVolume = c.footstepVolume;
    body.showHpOnNameBoard = c.appearance.showHpOnNameBoard;
    body.displayName = c.appearance.font.empty() ? "" : c.name;
    body.fontPath = c.appearance.font;
    body.fontSize = c.appearance.fontSize;
    body.nameColor = XYZ(c.appearance.nameColor);
    body.candidateTexture = c.appearance.candidateTexture;
    body.fitToGroundPlane = c.appearance.fitToGroundPlane;
    body.lockedTexture = c.appearance.lockedTexture;
    body.useSceneNameBoard = c.appearance.useSceneNameBoard;
    body.nameMaxDistance = c.appearance.nameMaxDistance;
    body.nameFadeDistance = c.appearance.nameFadeDistance;
    body.nameYOffset = c.appearance.nameHeight;
    body.cancelRootTranslationBone = c.appearance.rootBone;
    body.toonRender = c.appearance.toon;
    body.contourFactor = c.appearance.contour;
    body.scale = c.scale;
    body.yawOffsetDeg = c.yaw;
    body.colliderOffset = XYZ(c.body.offset);
    body.colliderScale = XYZ(c.body.scale);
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
        body.enableAttackCollider = true;
        body.attackColliderOffset = XYZ(c.combat->attack.offset);
        body.attackColliderScale = XYZ(c.combat->attack.scale);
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

std::optional<CharacterDesc> LoadCharacter(toy::Application& app, const std::filesystem::path& relativePath)
{
    namespace fs = std::filesystem;
    auto* assets = app.GetAssetManager();
    const DefinitionPaths root(*assets);
    try
    {
        const auto path = relativePath.lexically_normal();
        if (!path.empty() && *path.begin() == DefinitionPaths::Root && !root.Enabled())
        {
            throw std::runtime_error("Character requires a definitions mount");
        }
        auto c = ReadCharacterAsset(root, path);
        if (!ValidCharacterModel(app, c))
        {
            throw std::runtime_error("Invalid character animation");
        }
        return c;
    }
    catch (const std::exception& e)
    {
        toy::LogError("%s : %s", relativePath.string().c_str(), e.what());
        return std::nullopt;
    }
}

bool ValidCharacterModel(toy::Application& app, const CharacterDesc& data)
{
    auto* assets = app.GetAssetManager();
    const auto [mount, path] = assets->SplitPath(data.model);
    const auto mesh = assets->GetMesh(mount, path);
    return mesh && ValidMotions(data, mesh->GetAnimationClips().size());
}

namespace {
auto Factory(runtime::CharacterTemplate resolved, CharacterRole role, EnemyTargeting targeting)
{
    if (resolved.data.role != role) throw std::invalid_argument("Unexpected role for " + resolved.data.id);
    return [definition = std::make_shared<const runtime::CharacterTemplate>(std::move(resolved)), targeting]
        (toy::Application* app, const Vector3& pos, Prefab* target) -> std::unique_ptr<runtime::CharacterRuntime> {
        try
        {
            if (!ValidCharacterModel(*app, definition->data)) throw std::runtime_error("Invalid model or animation");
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
    body.colliderFlags |= toy::C_HURTBOX | toy::C_ENEMY_TEAM;
    return body;
}

std::unique_ptr<TypedAgent<Character>> CreateEnemy(const CharacterDesc& c, toy::Application* app,
                                                    const Vector3& pos, Prefab* target)
{
    auto registry = runtime::CharacterRegistry::ForRuntime(*app->GetAssetManager(), c);
    return std::make_unique<runtime::CharacterRuntime>(app, ResolveCharacter(std::move(registry), c), AgentPlacement{pos}, target);
}

std::unique_ptr<IAgent> CreateNPC(const CharacterDesc& c, toy::Application* app,
                                  const Vector3& pos, Prefab* target)
{
    auto registry = runtime::CharacterRegistry::ForRuntime(*app->GetAssetManager(), c);
    return std::make_unique<runtime::CharacterRuntime>(app, ResolveCharacter(std::move(registry), c), AgentPlacement{pos}, target);
}

} // namespace toy::kit::character
