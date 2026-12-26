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
        if (!path.empty() && *path.begin() == DefinitionPaths::Root && !DefinitionPaths::IsManaged(*assets))
        {
            throw std::runtime_error("Character requires a definitions mount");
        }
        auto c = ReadCharacterAsset(root, path);
        const auto [meshMount, meshRelative] = assets->SplitPath(c.model);
        auto mesh = assets->GetMesh(meshMount, meshRelative);
        if (!mesh || !ValidMotions(c, mesh->GetAnimationClips().size()))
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

// 再出現までに JSON が更新される場合があるので、生成のたびに Role も確認する。
std::optional<CharacterDesc> LoadForRole(toy::Application& app, const std::filesystem::path& path,
                                            CharacterRole role)
{
    auto c = LoadCharacter(app, path);
    if (c && c->role != role)
    {
        toy::LogError("%s : expected role %s", path.string().c_str(), RoleNames[static_cast<int>(role)]);
        return std::nullopt;
    }
    return c;
}

CompanionFactory MakeCompanionFactory(std::filesystem::path path,
                                      std::shared_ptr<runtime::CharacterDefinitions> definitions)
{
    return [path = std::move(path), definitions = std::move(definitions)](toy::Application* app, const Vector3& pos, Prefab& leader) {
        auto c = LoadForRole(*app, path, CharacterRole::Companion);
        return c ? CreateCompanion(*c, app, pos, leader, definitions) : nullptr;
    };
}

NPCFactory MakeNPCFactory(std::filesystem::path path)
{
    return [path = std::move(path)](toy::Application* app, const Vector3& pos, Prefab* target) {
        auto c = LoadForRole(*app, path, CharacterRole::NPC);
        return c ? CreateNPC(*c, app, pos, target) : nullptr;
    };
}

CharacterCreateInfo MakeEnemyCreateInfo(const CharacterDesc& c, EnemyTargeting targeting)
{
    auto body = MakeCharacterCreateInfo(c);
    ConfigureAIBody(body, EnemyVisionFilter(targeting));
    body.colliderFlags |= toy::C_HURTBOX | toy::C_ENEMY_TEAM;
    return body;
}

static std::unique_ptr<TypedAgent<Character>> MakeEnemy(const CharacterDesc& c, toy::Application* app,
    const Vector3& pos, Prefab* target, EnemyTargeting targeting,
    const std::shared_ptr<runtime::CharacterDefinitions>& definitions = {})
{
    auto registry = runtime::CharacterRegistry::ForRuntime(*app->GetAssetManager(), c, definitions);
    return std::make_unique<runtime::CharacterRuntime>(app, c, AgentPlacement{pos}, target,
                                                        std::move(registry), nullptr, targeting);
}

EnemyFactory MakeEnemyFactory(std::filesystem::path path, EnemyTargeting targeting,
                              std::shared_ptr<runtime::CharacterDefinitions> definitions)
{
    return [path = std::move(path), targeting, definitions = std::move(definitions)](toy::Application* app, const Vector3& pos, Prefab* target) {
        auto c = LoadForRole(*app, path, CharacterRole::Enemy);
        try
        {
            return c ? MakeEnemy(*c, app, pos, target, targeting, definitions) : nullptr;
        }
        catch (const std::exception& e)
        {
            toy::LogError("[Enemy] %s: %s", path.string().c_str(), e.what());
            return std::unique_ptr<TypedAgent<Character>>{};
        }
    };
}

std::unique_ptr<TypedAgent<Character>> CreateEnemy(const CharacterDesc& c, toy::Application* app,
                                                    const Vector3& pos, Prefab* target)
{
    return MakeEnemy(c, app, pos, target, EnemyTargeting::Fixed);
}

std::unique_ptr<IAgent> CreateNPC(const CharacterDesc& c, toy::Application* app,
                                  const Vector3& pos, Prefab* target)
{
    auto registry = runtime::CharacterRegistry::ForRuntime(*app->GetAssetManager(), c);
    return std::make_unique<runtime::CharacterRuntime>(app, c, AgentPlacement{pos}, target, std::move(registry));
}

} // namespace toy::kit::character
