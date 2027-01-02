#include "KitCore/Application/Icon.h"
#include "../../JsonDocument.h"
#include "../../ProjectDefaultsCodec.h"
#include "CharacterValidation.h"
#include "../../KitWorld/Light/LocalLightCodec.h"
#include "../../JsonKeys.h"
#include "../../KitGameplay/Interaction/InteractionJson.h"
#include "../../KitGameplay/GameplayEffectJson.h"
#include "../../KitEvent/EventFilterJson.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "KitCharacter/Definition/CharacterFile.h"
#include "KitWorld/Object/ObjectJson.h"
#include "KitScene/Layout/SceneLayoutDocument.h"
#include "KitStudio/Asset/AssetReferences.h"
#include "KitCore/Flow/FlowProject.h"
#include <set>
#include "KitEvent/EventDocument.h"
#include "Utils/JsonHelper.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_set>
#include <type_traits>
#include <fstream>
#include <stdexcept>

namespace toy::kit::character {
MotionClips ResolveMotionClips(const CharacterDesc& data)
{
    MotionClips clips;
    const auto resolved = data.ResolveMotions();
    for (const auto& binding : MotionBindings)
    {
        if (const int clip = resolved.*binding.member; clip >= 0)
        {
            clips.emplace(binding.key, clip);
        }
    }
    clips.insert(data.motions.custom.begin(), data.motions.custom.end());
    return clips;
}

bool ValidCustomMotionKey(const std::string& key)
{
    return ValidId(key) && key != "custom" &&
           std::ranges::find(MotionBindings, key, &MotionBinding::key) == std::end(MotionBindings);
}

namespace
{
int MotionClip(const CharacterDesc& data, const ResolvedMotions& resolved, std::string_view key)
{
    const auto binding = std::ranges::find(MotionBindings, key, &MotionBinding::key);
    if (binding != std::end(MotionBindings))
    {
        return resolved.*binding->member;
    }
    const auto it = data.motions.custom.find(std::string(key));
    return it == data.motions.custom.end() ? -1 : it->second;
}

auto FindSpeed(const CharacterDesc& data, const ResolvedMotions& resolved, int clip)
{
    return std::ranges::find_if(data.motionSpeeds, [&](const auto& entry)
    {
        return MotionClip(data, resolved, entry.first) == clip;
    });
}
}

float GetMotionSpeed(const CharacterDesc& data, std::string_view key)
{
    if (data.motionSpeeds.empty())
    {
        return 1.f;
    }
    const auto resolved = data.ResolveMotions();
    const int clip = MotionClip(data, resolved, key);
    if (clip < 0)
    {
        return 1.f;
    }
    const auto owner = FindSpeed(data, resolved, clip);
    return owner == data.motionSpeeds.end() ? 1.f : owner->second;
}

void SetMotionSpeed(CharacterDesc& data, std::string_view key, float speed)
{
    const auto resolved = data.ResolveMotions();
    const int clip = MotionClip(data, resolved, key);
    if (clip < 0 || !std::isfinite(speed) || speed <= 0.f)
    {
        throw std::invalid_argument("Invalid motion speed: " + std::string(key));
    }
    const auto owner = FindSpeed(data, resolved, clip);
    if (speed == 1.f)
    {
        if (owner != data.motionSpeeds.end())
        {
            data.motionSpeeds.erase(owner);
        }
        return;
    }
    data.motionSpeeds[owner == data.motionSpeeds.end() ? std::string(key) : owner->first] = speed;
}

void SetMotionClip(CharacterDesc& data, std::string_view key, std::optional<int> clip)
{
    const auto binding = std::ranges::find(MotionBindings, key, &MotionBinding::key);
    const std::string name(key);
    if ((clip && *clip < 0) || (binding == std::end(MotionBindings) && !ValidCustomMotionKey(name)))
    {
        throw std::invalid_argument("Invalid motion assignment: " + name);
    }
    const auto previous = ResolveMotionClips(data);
    if (binding != std::end(MotionBindings))
    {
        data.motions.*binding->setting = clip;
    }
    else if (clip)
    {
        data.motions.custom[name] = *clip;
    }
    else
    {
        data.motions.custom.erase(name);
    }

    // 代替先も含めて再解決し、合流した場合は変更先に元からある倍率を優先する。
    const auto current = ResolveMotionClips(data);
    std::set<int> occupied;
    for (const auto& [owner, speed] : data.motionSpeeds)
    {
        if (current.contains(owner) && previous.contains(owner) && current.at(owner) == previous.at(owner))
        {
            occupied.insert(current.at(owner));
        }
    }
    std::erase_if(data.motionSpeeds, [&](const auto& entry)
    {
        const auto it = current.find(entry.first);
        if (it == current.end())
        {
            return true;
        }
        const auto old = previous.find(entry.first);
        return (old == previous.end() || old->second != it->second) && !occupied.insert(it->second).second;
    });
}

void ResetMotionAssignments(CharacterDesc& data, const CharacterDesc& defaults)
{
    data.motions = defaults.motions;
    data.motionSpeeds = defaults.motionSpeeds;
    data.motionTransitions = defaults.motionTransitions;
}

std::map<int, float> ResolveMotionSpeeds(const CharacterDesc& data)
{
    if (data.motionSpeeds.empty())
    {
        return {};
    }
    return detail::ResolveSpeeds(data, ResolveMotionClips(data));
}

std::vector<toy::AnimationTransition> ResolveMotionTransitions(const CharacterDesc& data)
{
    if (data.motionTransitions.empty())
    {
        return {};
    }
    return detail::ResolveTransitions(data, ResolveMotionClips(data));
}

bool ValidMotions(const CharacterDesc& c, std::size_t clipCount)
{
    const auto clips = ResolveMotionClips(c);
    try
    {
        detail::ValidateMotionAssignments(c, clips);
    }
    catch (const std::invalid_argument&)
    {
        return false;
    }
    catch (const std::runtime_error&)
    {
        return false;
    }
    return std::ranges::all_of(clips, [clipCount](const auto& entry)
    {
        return static_cast<std::size_t>(entry.second) < clipCount;
    });
}

bool ValidId(const std::string& id)
{
    return DefinitionPaths::ValidId(id);
}

bool ValidSkillId(const std::string& id)
{
    if (id.find('.') == std::string::npos)
    {
        return false;
    }
    size_t first = 0;
    for (;;)
    {
        const auto dot = id.find('.', first);
        if (!ValidId(id.substr(first, dot - first)))
        {
            return false;
        }
        if (dot == std::string::npos)
        {
            return true;
        }
        first = dot + 1;
    }
}

namespace {
using Json = nlohmann::json;
constexpr int RuntimeVersion = 17;

Json Box(const Collider& collider)
{
    return {{"offset", collider.offset}, {"scale", collider.scale}};
}

template<class Enum, std::size_t N>
Enum ReadEnum(const Json& object, const char* key, const char* const (&names)[N])
{
    const auto& value = object.at(key);
    for (std::size_t i = 0; i < N; ++i)
    {
        if (value == names[i])
        {
            return static_cast<Enum>(i);
        }
    }
    throw std::runtime_error(std::string("Invalid character field: ") + key);
}

void WriteParameters(Json& data, const char* key, const IntParameters& parameters)
{
    if (!parameters.values.empty())
    {
        data[key] = parameters.values;
    }
}

void WriteSkillSound(Json& row, const char* key, const SkillSound& s)
{
    if (s.path.empty())
    {
        return;
    }
    if (!DefinitionPaths::ValidSEPath(s.path))
    {
        throw std::invalid_argument("Invalid SE path: " + s.path);
    }
    row[key] = {{"path", s.path}, {"volume", s.volume}};
}

Json EncodeApproach(const MeleeApproach& step)
{
    return {{"stopDistance", step.stopDistance}, {"maxDistance", step.maxDistance}, {"returnRatio", step.returnRatio}};
}

MeleeApproach ReadApproach(const Json& step)
{
    detail::CheckKeys(step, {"stopDistance", "maxDistance", "returnRatio"});
    return {step.at("stopDistance").get<float>(), step.at("maxDistance").get<float>(), step.at("returnRatio").get<float>()};
}

Json Encode(const CharacterDesc& c)
{
    detail::ValidateCharacterBody(c);
    Json data = {
        {"version", RuntimeVersion}, {"role", RoleNames[static_cast<int>(c.role)]}, {"id", c.id}, {"name", c.name}, {"model", c.model},
        {"enableGroundPose", c.enableGroundPose},
        {"footstepSound", c.footstepSound}, {"footstepVolume", c.footstepVolume},
        {"scale", c.scale}, {"yaw", c.yaw},
        {"body", Box(c.body)},
        {"vision", {{"fov", c.vision.fov}, {"distance", c.vision.distance},
                    {"nearDistance", c.vision.nearDistance}, {"requireLOS", c.vision.requireLOS}}}
    };
    for (const auto& slot : c.sceneSlots)
    {
        data["sceneSlots"].push_back(detail::WriteSceneSlot(slot));
    }
    if (c.interaction)
    {
        data["interaction"] = detail::WriteInteraction(*c.interaction);
    }
    if (c.UsesAgentMovement())
    {
        data["turnSpeedDegPerSec"] = c.turnSpeedDegPerSec;
    }
    if (!c.stateGraph.empty())
    {
        data["stateGraph"] = c.stateGraph;
    }
    for (const auto& marker : c.markers)
    {
        data["markers"].push_back({{"id", marker.id}, {"position", marker.position}});
    }
    const auto& look = c.appearance;
    data["appearance"] = {
        {"rootBone", look.rootBone},
        {"nameHeight", look.nameHeight}
    };
    for (const auto& part : c.hurtboxes)
    {
        data["hurtboxes"].push_back({{"id", part.id}, {"bone", part.bone}, {"box", Box(part.box)},
                                     {"damageMultiplier", part.damageMultiplier}});
    }
    if (c.flight)
    {
        const auto& f = *c.flight;
        data["flight"] = {{"height", f.height}, {"riseSpeed", f.riseSpeed}, {"fallSpeed", f.fallSpeed}};
    }
    if (c.invulnerableDuringAttack)
    {
        data["invulnerableDuringAttack"] = true;
    }
    if (look.invulnerableGlowColor != AppearanceDesc{}.invulnerableGlowColor)
    {
        data["appearance"]["invulnerableGlowColor"] = look.invulnerableGlowColor;
    }
    for (const auto& entry : look.lights)
    {
        data["appearance"]["lights"].push_back({{"bone", entry.bone}, {"light", entry.light}});
    }
    // 役割を切り替えても、現在使っていないクリップの編集値を失わない。
    if (!c.motionSpeeds.empty())
    {
        data["motionSpeeds"] = c.motionSpeeds;
    }
    for (const auto& rule : c.motionTransitions)
    {
        data["motionTransitions"].push_back({{"from", rule.from}, {"to", rule.to},
                                             {"blendSec", rule.blendSec}});
    }
    if (!c.motions.custom.empty())
    {
        data["motions"]["custom"] = c.motions.custom;
    }
    for (const auto& binding : MotionBindings)
    {
        if (const auto clip = c.motions.*binding.setting)
        {
            data["motions"][binding.key] = *clip;
        }
    }
    if (c.player)
    {
        const auto& control = *c.player;
        auto& player = data["player"];
        player["orbitWallCollision"] = control.orbitWallCollision;
        player["followWallCollision"] = control.followWallCollision;
        const PlayerControlDesc defaults;
        if (control.orbitDistanceScale != defaults.orbitDistanceScale)
        {
            player["orbitDistanceScale"] = control.orbitDistanceScale;
        }
        if (control.followDistance != defaults.followDistance)
        {
            player["followDistance"] = control.followDistance;
        }
        if (control.followHeight != defaults.followHeight)
        {
            player["followHeight"] = control.followHeight;
        }
        if (control.followTargetDistance != defaults.followTargetDistance)
        {
            player["followTargetDistance"] = control.followTargetDistance;
        }
        if (control.inheritFollowView != defaults.inheritFollowView)
        {
            player["inheritFollowView"] = control.inheritFollowView;
        }
        if (control.lockOn.has_value() || control.breakDistance != defaults.breakDistance ||
            control.lostGraceSec != defaults.lostGraceSec)
        {
            auto& lock = player["lockOn"];
            lock = {{"breakDistance", control.breakDistance}, {"lostGraceSec", control.lostGraceSec}};
            if (control.lockOn.has_value())
            {
                lock["enabled"] = *control.lockOn;
            }
        }
    }
    WriteParameters(data, "parameters", c.parameters);
    for (const auto& [id, r] : c.resources)
    {
        data["resources"][id] = {{"maximum", r.maximum}, {"regenPerSecond", r.regenPerSecond}};
    }
    for (const auto& binding : c.actions)
    {
        Json row = Json::object();
        if (const auto* cast = std::get_if<CastDesc>(&binding))
        {
            row = {{"effect", cast->effect}, {"originHeight", cast->originHeight}, {"cancelOnDamage", cast->cancelOnDamage}};
            if (!cast->projectile.empty())
            {
                row["projectile"] = cast->projectile;
            }
            auto& timing = row["timing"];
            timing = {{"waves", cast->waves}, {"interval", cast->interval}};
            if (const auto* sec = std::get_if<CastSeconds>(&cast->timing))
            {
                timing.update(Json{{"type", "Seconds"}, {"charge", sec->charge}, {"release", sec->release},
                                   {"blend", sec->blend}, {"windup", sec->windup}, {"recovery", sec->recovery}});
            }
            else
            {
                const auto& motion = std::get<CastMotion>(cast->timing);
                timing.update(Json{{"type", "Motion"}, {"motion", motion.motion}, {"hitStart", motion.hitStart},
                                   {"hitEnd", motion.hitEnd}, {"useHitbox", motion.useHitbox}, {"firstShot", motion.firstShot}});
            }
        }
        else if (const auto* guard = std::get_if<GuardDesc>(&binding))
        {
            row = {{"angleDeg", guard->angleDeg}, {"reduction", guard->reduction}, {"startup", guard->startup}};
            if (!guard->motion.empty())
            {
                row["motion"] = guard->motion;
            }
        }
        else if (const auto* dodge = std::get_if<DodgeDesc>(&binding))
        {
            row = {{"distance", dodge->distance}, {"duration", dodge->duration},
                   {"recovery", dodge->recovery}, {"cooldown", dodge->cooldown}};
            if (!dodge->motion.empty())
            {
                row["motion"] = dodge->motion;
            }
            if (const auto& window = dodge->invulnerable)
            {
                row["invulnerable"] = {{"start", window->start}, {"end", window->end}};
            }
        }
        else if (const auto* rush = std::get_if<RushDesc>(&binding))
        {
            const auto& r = *rush;
            row = {{"speed", r.speed}, {"duration", r.duration}, {"stopDistance", r.stopDistance},
                   {"minDistance", r.minDistance}, {"maxDistance", r.maxDistance}, {"cooldownSec", r.cooldownSec},
                   {"tracking", r.tracking}, {"requireClearPath", r.requireClearPath},
                   {"knockback", {{"enabled", r.knockback.enabled}, {"distance", r.knockback.distance},
                                  {"duration", r.knockback.duration}}}};
            WriteSkillSound(row, "sound", r.sound);
        }
        else if (const auto* shot = std::get_if<ProjectileAttackDesc>(&binding))
        {
            const auto& a = *shot;
            row = {{"projectile", a.projectile}, {"count", a.count}, {"firstShot", a.firstShot},
                   {"interval", a.interval}, {"height", a.height}, {"minDistance", a.minDistance},
                   {"duration", a.duration}, {"lockDirection", a.lockDirection}, {"airborne", a.airborne}};
            if (a.cooldownSec)
            {
                row["cooldownSec"] = *a.cooldownSec;
            }
            WriteSkillSound(row, "sound", a.sound);
        }
        else if (const auto* heal = std::get_if<CombatHealDesc>(&binding))
        {
            using Target = CombatHealDesc::Target;
            row = {{"motion", heal->motion}, {"range", heal->range}, {"height", heal->height},
                   {"target", heal->target == Target::Ally ? "Ally" : heal->target == Target::Area ? "Area" : "Self"},
                   {"activation", heal->activation}, {"effects", detail::WriteEffects(heal->effects)},
                   {"resource", heal->resource}, {"cost", heal->cost}, {"cooldown", heal->cooldown},
                   {"description", heal->description}};
        }
        else if (const auto* area = std::get_if<AreaAttackDesc>(&binding))
        {
            row = {{"motion", area->motion}, {"radius", area->radius}, {"height", area->height},
                   {"activation", area->activation}, {"damage", area->damage}, {"atTarget", area->atTarget},
                   {"description", area->description}};
        }
        else if (const auto* effect = std::get_if<ApplyEffectDesc>(&binding))
        {
            row = {{"effect", effect->effect}, {"description", effect->description}};
        }
        else if (const auto* play = std::get_if<PlayMotionDesc>(&binding))
        {
            row = {{"motion", play->motion}, {"mode", "TargetedAttack"}};
            if (const auto* normal = std::get_if<MotionPlayback>(&play->mode))
            {
                row["mode"] = "Normal";
                row["blendIn"] = normal->blendIn;
                row["blendOut"] = normal->blendOut;
                row["loop"] = normal->loop;
            }
            if (!play->description.empty())
            {
                row["description"] = play->description;
            }
        }
        else if (const auto* leap = std::get_if<LeapAttackDesc>(&binding))
        {
            row = {{"motion", leap->motion}, {"startRange", leap->startRange}, {"approach", EncodeApproach(leap->approach)}};
            if (!leap->description.empty())
            {
                row["description"] = leap->description;
            }
        }
        else if (const auto* melee = std::get_if<WindowMeleeDesc>(&binding))
        {
            row = {{"motion", melee->motion}, {"timingSource", "HitWindows"}};
            if (!melee->description.empty())
            {
                row["description"] = melee->description;
            }
            if (const auto& step = melee->approach)
            {
                row["approach"] = EncodeApproach(*step);
            }
        }
        else if (const auto* skill = std::get_if<SkillDesc>(&binding))
        {
            const auto& a = *skill;
            if (a.type != SkillType::Heal && !a.usableFromMenu && !a.effects.empty())
            {
                throw std::invalid_argument("Unsupported skill effects: " + a.id);
            }
            row = {{"category", a.category == SkillCategory::Magic ? "Magic" : "Physical"},
                     {"name",a.name},{"description",a.description},{"icon",a.icon},
                     {"sortOrder",a.sortOrder},{"usableFromMenu",a.usableFromMenu},{"start", a.start}, {"end", a.end}, {"trail", a.trail}};
            if (a.usableFromMenu || a.type == SkillType::Heal)
            {
                row["effects"] = detail::WriteEffects(a.effects);
            }
            WriteSkillSound(row, "cast", a.cast);
            if (a.type != SkillType::Heal)
            {
                WriteSkillSound(row, "hit", a.hit);
            }
            if (a.type == SkillType::Melee)
            {
                if (!a.motion.empty())
                {
                    row["motion"] = a.motion;
                }
                row.update({{"range", a.range}, {"approach", a.approach},
                            {"hitStop", a.hitStop}, {"light", a.light}, {"flashSeconds", a.flashSeconds}});
            }
            else
            {
                row.update({{"resource", a.resource}, {"cost", a.cost}, {"cooldown", a.cooldown},
                            {"projectile", a.projectile}, {"motion", a.motion}});
                if (a.type == SkillType::FireProjectile)
                {
                    row.update({{"forward", a.forward},
                                {"height", a.height}, {"requireTarget", a.requireTarget}});
                    if (a.damage)
                    {
                        row["damage"] = *a.damage;
                    }
                }
            }
        }
        data["actionDefinitions"].push_back({{"id", ActionId(binding)}, {"preset", ActionPreset(binding)},
                                             {"settings", std::move(row)}});
    }
    if (c.combat)
    {
        auto& combat = data["combat"];
        combat["hitboxes"] = Json::array();
        for (const auto& part : c.combat->hitboxes)
        {
            combat["hitboxes"].push_back({{"id", part.id}, {"bone", part.bone}, {"box", Box(part.box)}});
        }
        for (const auto& window : c.combat->windows)
        {
            combat["windows"].push_back({{"clip", window.clip}, {"start", window.start},
                                          {"end", window.end}, {"hitboxes", window.hitboxes}});
        }
        WriteParameters(combat, "hitParameters", c.combat->hitParameters);
        combat["knockback"] = {{"enabled", c.combat->knockback.enabled}, {"distance", c.combat->knockback.distance},
                               {"duration", c.combat->knockback.duration}};
    }
    return data;
}

// 数値変換前に範囲と整数型を検証し、壊れた設定を暗黙に丸めない。
template<typename T>
T Number(const Json& value, T low, T high)
{
    if (!value.is_number() || (std::is_integral_v<T> && !value.is_number_integer()))
    {
        throw std::runtime_error("Invalid numeric type.");
    }
    using Checked = std::conditional_t<std::is_integral_v<T>, double, T>;
    const auto number = value.get<Checked>();
    if (!(number >= low && number <= high))
    {
        throw std::runtime_error("Invalid number or out of range.");
    }
    return static_cast<T>(number);
}

IntParameters ReadParameters(const Json& data, const char* key)
{
    IntParameters result;
    if (data.contains(key))
    {
        for (const auto& [name, value] : data.at(key).get_ref<const Json::object_t&>())
        {
            result.SetInt(name, Number(value, std::numeric_limits<int>::min(), std::numeric_limits<int>::max()));
        }
    }
    return result;
}

std::array<float, 3> ReadTriple(const Json& values, const char* key)
{
    if (!values.is_array() || values.size() != 3)
    {
        throw std::runtime_error(std::string("Expected three numbers for ") + key);
    }
    return values.get<std::array<float, 3>>();
}

void ReadBody(const Json& box, Collider& body)
{
    detail::CheckKeys(box, {"offset", "scale"});
    if (box.contains("offset"))
    {
        body.offset = ReadTriple(box.at("offset"), "body.offset");
    }
    if (box.contains("scale"))
    {
        body.scale = ReadTriple(box.at("scale"), "body.scale");
    }
}

void ReadVision(const Json& source, VisionDesc& vision)
{
    detail::CheckKeys(source, {"fov", "distance", "nearDistance", "requireLOS"});
    vision.fov = source.value("fov", vision.fov);
    vision.distance = source.value("distance", vision.distance);
    vision.nearDistance = source.value("nearDistance", vision.nearDistance);
    vision.requireLOS = source.value("requireLOS", vision.requireLOS);
}

void ReadAppearance(const Json& source, AppearanceDesc& look)
{
    detail::CheckKeys(source, {"rootBone",
                               "invulnerableGlowColor", "nameHeight",
                               "lights"});
    if (source.contains("lights"))
    {
        const auto& lights = source.at("lights");
        if (!lights.is_array())
        {
            throw std::invalid_argument("appearance.lights must be an array");
        }
        for (const auto& entry : lights)
        {
            detail::CheckKeys(entry, {"bone", "light"});
            look.lights.push_back({entry.value("bone", std::string{}), entry.at("light").get<LocalLightDesc>()});
        }
    }
    look.rootBone = source.value("rootBone", look.rootBone);
    if (source.contains("invulnerableGlowColor"))
    {
        look.invulnerableGlowColor = ReadTriple(source.at("invulnerableGlowColor"), "appearance.invulnerableGlowColor");
    }
    look.nameHeight = source.value("nameHeight", look.nameHeight);
}

// キャラクター定義を内部表現に変換し、役割や戦闘設定に応じて必要なモーションを検証する。
void ReadSkillSound(const Json& row, const char* key, SkillSound& s)
{
    if (!row.contains(key))
    {
        return;
    }
    const auto& value = row.at(key);
    detail::CheckKeys(value, {"path", "volume"});
    s.path = value.at("path");
    if (!DefinitionPaths::ValidSEPath(s.path))
    {
        throw std::invalid_argument("Invalid SE path: " + s.path);
    }
    s.volume = Number(value.at("volume"), 0.f, 1.f);
}

void ReadActionDefinitions(const Json& data, CharacterDesc& c)
{
    constexpr float limit = std::numeric_limits<float>::max();
    if (data.contains("resources"))
    {
        for (const auto& [id, r] : data.at("resources").get_ref<const Json::object_t&>())
        {
            detail::CheckKeys(r, {"maximum", "regenPerSecond"});
            if (!ValidId(id))
            {
                throw std::invalid_argument("Invalid resource: " + id);
            }
            c.resources[id] = {Number(r.at("maximum"), std::numeric_limits<float>::min(), limit),
                               Number(r.at("regenPerSecond"), 0.f, limit)};
        }
    }
    if (!data.contains("actionDefinitions"))
    {
        return;
    }
    for (const auto& binding : data.at("actionDefinitions").get_ref<const Json::array_t&>())
    {
        detail::CheckKeys(binding, {"id", "preset", "settings"});
        const auto id = binding.at("id").get<std::string>();
        const auto type = binding.at("preset").get<std::string>();
        const auto& row = binding.at("settings");
        if (!row.is_object())
        {
            throw std::invalid_argument("Invalid Action settings: " + id);
        }
        if (type == "Cast")
        {
            detail::CheckKeys(row, {"effect", "originHeight", "cancelOnDamage", "projectile", "timing"});
            auto& cast = c.AddAction<CastDesc>();
            cast.id = id;
            cast.effect = row.at("effect").get<std::string>();
            cast.originHeight = row.value("originHeight", cast.originHeight);
            cast.cancelOnDamage = row.value("cancelOnDamage", true);
            cast.projectile = row.value("projectile", std::string{});
            const auto& t = row.at("timing");
            if (t.contains("waves") && (!t.at("waves").is_number_integer() || t.at("waves") < 0 || t.at("waves") > 64))
            {
                throw std::invalid_argument("Invalid Cast waves: " + id);
            }
            cast.waves = t.value("waves", 1);
            cast.interval = t.value("interval", 0.f);
            if (t.at("type") == "Seconds")
            {
                detail::CheckKeys(t, {"type", "charge", "release", "blend", "windup", "recovery", "waves", "interval"});
                cast.timing = CastSeconds{t.at("charge").get<std::string>(), t.at("release").get<std::string>(),
                                          t.value("blend", .12f), t.at("windup").get<float>(), t.value("recovery", .4f)};
            }
            else if (t.at("type") == "Motion")
            {
                detail::CheckKeys(t, {"type", "motion", "hitStart", "hitEnd", "firstShot", "useHitbox", "waves", "interval"});
                cast.timing = CastMotion{t.at("motion").get<std::string>(), t.at("hitStart").get<float>(),
                                         t.at("hitEnd").get<float>(), t.value("firstShot", 0.f), t.value("useHitbox", false)};
            }
            else
            {
                throw std::invalid_argument("Invalid Cast timing: " + id);
            }
            continue;
        }
        if (type == "Guard")
        {
            detail::CheckKeys(row, {"angleDeg", "reduction", "startup", "motion"});
            auto& guard = c.AddAction<GuardDesc>();
            guard.id = id;
            guard.angleDeg = row.value("angleDeg", guard.angleDeg);
            guard.reduction = row.value("reduction", guard.reduction);
            guard.startup = row.value("startup", guard.startup);
            guard.motion = row.value("motion", std::string{});
            continue;
        }
        if (type == "Dodge")
        {
            detail::CheckKeys(row, {"distance", "duration", "recovery", "cooldown", "motion", "invulnerable"});
            auto& dodge = c.AddAction<DodgeDesc>();
            dodge.id = id;
            dodge.distance = row.value("distance", dodge.distance);
            dodge.duration = row.value("duration", dodge.duration);
            dodge.recovery = row.value("recovery", dodge.recovery);
            dodge.cooldown = row.value("cooldown", dodge.cooldown);
            dodge.motion = row.value("motion", std::string{});
            if (row.contains("invulnerable"))
            {
                const auto& window = row.at("invulnerable");
                detail::CheckKeys(window, {"start", "end"});
                dodge.invulnerable = DodgeWindow{window.at("start").get<float>(), window.at("end").get<float>()};
            }
            continue;
        }
        if (type == "Rush")
        {
            detail::CheckKeys(row, {"speed", "duration", "stopDistance", "minDistance", "maxDistance",
                                    "cooldownSec", "tracking", "requireClearPath", "knockback", "sound"});
            auto& r = c.AddAction<RushDesc>();
            r.id = id;
            row.at("speed").get_to(r.speed);
            row.at("duration").get_to(r.duration);
            row.at("stopDistance").get_to(r.stopDistance);
            row.at("minDistance").get_to(r.minDistance);
            row.at("maxDistance").get_to(r.maxDistance);
            row.at("cooldownSec").get_to(r.cooldownSec);
            row.at("tracking").get_to(r.tracking);
            row.at("requireClearPath").get_to(r.requireClearPath);
            const auto& kb = row.at("knockback");
            detail::CheckKeys(kb, {"enabled", "distance", "duration"});
            kb.at("enabled").get_to(r.knockback.enabled);
            kb.at("distance").get_to(r.knockback.distance);
            kb.at("duration").get_to(r.knockback.duration);
            ReadSkillSound(row, "sound", r.sound);
            continue;
        }
        if (type == "ProjectileAttack")
        {
            detail::CheckKeys(row, {"projectile", "count", "firstShot", "interval", "height", "minDistance",
                                    "duration", "cooldownSec", "lockDirection", "airborne", "sound"});
            auto& a = c.AddAction<ProjectileAttackDesc>();
            a.id = id;
            row.at("projectile").get_to(a.projectile);
            a.count = Number(row.at("count"), 1, 256);
            row.at("firstShot").get_to(a.firstShot);
            row.at("interval").get_to(a.interval);
            row.at("height").get_to(a.height);
            row.at("minDistance").get_to(a.minDistance);
            row.at("duration").get_to(a.duration);
            row.at("lockDirection").get_to(a.lockDirection);
            row.at("airborne").get_to(a.airborne);
            if (row.contains("cooldownSec"))
            {
                a.cooldownSec = Number(row.at("cooldownSec"), 0.f, std::numeric_limits<float>::max());
            }
            ReadSkillSound(row, "sound", a.sound);
            continue;
        }
        if (type == "Heal" && row.contains("target"))
        {
            detail::CheckKeys(row, {"motion", "target", "range", "height", "activation", "effects",
                                    "resource", "cost", "cooldown", "description"});
            auto& heal = c.AddAction<CombatHealDesc>();
            heal.id = id;
            using Target = CombatHealDesc::Target;
            const auto target = row.at("target").get<std::string>();
            if (target != "Self" && target != "Ally" && target != "Area")
            {
                throw std::invalid_argument("Invalid Heal target: " + id);
            }
            heal.target = target == "Ally" ? Target::Ally : target == "Area" ? Target::Area : Target::Self;
            row.at("motion").get_to(heal.motion);
            heal.range = row.value("range", heal.range);
            heal.height = row.value("height", heal.height);
            heal.activation = row.value("activation", heal.activation);
            heal.effects = detail::ReadEffects(row.at("effects"));
            heal.resource = row.value("resource", std::string{});
            heal.cost = row.value("cost", 0.f);
            heal.cooldown = row.value("cooldown", 0.f);
            heal.description = row.value("description", std::string{});
            continue;
        }
        if (type == "AreaAttack")
        {
            detail::CheckKeys(row, {"motion", "radius", "height", "activation", "damage", "atTarget", "description"});
            auto& area = c.AddAction<AreaAttackDesc>();
            area.id = id;
            row.at("motion").get_to(area.motion);
            row.at("radius").get_to(area.radius);
            row.at("height").get_to(area.height);
            row.at("activation").get_to(area.activation);
            area.damage = Number(row.at("damage"), 1, std::numeric_limits<int>::max());
            row.at("atTarget").get_to(area.atTarget);
            area.description = row.value("description", std::string{});
            continue;
        }
        if (type == "ApplyEffect")
        {
            detail::CheckKeys(row, {"effect", "description"});
            c.actions.emplace_back(ApplyEffectDesc{id, row.at("effect").get<std::string>(),
                                                  row.value("description", std::string{})});
            continue;
        }
        if (type == "PlayMotion" && !row.empty())
        {
            auto& play = c.AddAction<PlayMotionDesc>();
            play.id = id;
            row.at("motion").get_to(play.motion);
            play.description = row.value("description", std::string{});
            if (row.at("mode") == "Normal")
            {
                detail::CheckKeys(row, {"motion", "description", "mode", "loop", "blendIn", "blendOut"});
                play.mode = MotionPlayback{row.value("blendIn", .1f), row.value("blendOut", 0.f), row.value("loop", false)};
            }
            else if (row.at("mode") == "TargetedAttack")
            {
                detail::CheckKeys(row, {"motion", "description", "mode"});
                play.mode = TargetedMotion{};
            }
            else
            {
                throw std::invalid_argument("Invalid PlayMotion mode: " + id);
            }
            continue;
        }
        if (type == "LeapAttack")
        {
            detail::CheckKeys(row, {"motion", "description", "startRange", "approach"});
            auto& leap = c.AddAction<LeapAttackDesc>();
            leap.id = id;
            leap.motion = row.at("motion").get<std::string>();
            leap.description = row.value("description", std::string{});
            leap.startRange = row.at("startRange").get<float>();
            leap.approach = ReadApproach(row.at("approach"));
            continue;
        }
        if (type == "Melee" && row.contains("timingSource"))
        {
            detail::CheckKeys(row, {"motion", "timingSource", "description", "approach"});
            if (row.at("timingSource") != "HitWindows")
            {
                throw std::invalid_argument("Invalid melee timing: " + id);
            }
            auto& melee = c.AddAction<WindowMeleeDesc>();
            melee.id = id;
            melee.motion = row.at("motion").get<std::string>();
            melee.description = row.value("description", std::string{});
            if (row.contains("approach"))
            {
                melee.approach = ReadApproach(row.at("approach"));
            }
            continue;
        }
        if (type != "Heal" && type != "FireProjectile" && (type != "Melee" || row.empty()))
        {
            detail::CheckKeys(row, {});
            c.actions.emplace_back(PresetActionDesc{id, type});
            continue;
        }
        auto& a = c.AddAction<SkillDesc>();
        a.id = id;
        const auto category = row.at("category").get<std::string>();
        if (category == "Magic")
        {
            a.category = SkillCategory::Magic;
        }
        else if (category != "Physical")
        {
            throw std::invalid_argument("Invalid skill category: " + a.id);
        }
        a.name = row.at("name");
        a.description = row.at("description");
        a.icon = row.at("icon");
        a.sortOrder = Number(row.at("sortOrder"), std::numeric_limits<int>::min(), std::numeric_limits<int>::max());
        a.usableFromMenu = row.at("usableFromMenu").get<bool>();
        if (a.category == SkillCategory::Magic && a.name.find_first_not_of(" \t\r\n") == std::string::npos)
        {
            throw std::invalid_argument("Missing magic name: " + a.id);
        }
        if (a.usableFromMenu || type == "Heal")
        {
            a.effects = detail::ReadEffects(row.at("effects"));
        }
        else if (row.contains("effects"))
        {
            throw std::invalid_argument("Unexpected skill effects: " + a.id);
        }
        ValidateIcon(a.icon);
        a.start = Number(row.at("start"), 0.f, 1.f);
        a.end = Number(row.at("end"), a.start, 1.f);
        a.trail = row.at("trail");
        ReadSkillSound(row, "cast", a.cast);
        ReadSkillSound(row, "hit", a.hit);
        if (type == "Melee")
        {
            detail::CheckKeys(row, {"category","name","description","icon","sortOrder","usableFromMenu",
                                        "start","end","trail","cast","hit","range","approach",
                                    "hitStop","light","flashSeconds","motion","effects"});
            a.motion = row.value("motion", std::string{});
            a.range = Number(row.at("range"), 0.f, limit);
            a.approach = Number(row.at("approach"), 0.f, limit);
            a.hitStop = Number(row.at("hitStop"), 0.f, limit);
            a.light = row.at("light");
            a.flashSeconds = Number(row.at("flashSeconds"), 0.f, limit);
            if ((c.role == CharacterRole::Player && !c.combat) || (!a.light.empty() && a.flashSeconds == 0))
            {
                throw std::invalid_argument("Invalid melee settings: " + a.id);
            }
        }
        else
        {
            a.resource = row.at("resource");
            if (!c.resources.contains(a.resource))
            {
                throw std::invalid_argument("Unknown resource: " + a.resource);
            }
            a.cost = Number(row.at("cost"), 0.f, c.resources.at(a.resource).maximum);
            a.cooldown = Number(row.at("cooldown"), 0.f, limit);
            a.motion = row.at("motion").get<std::string>();
            a.projectile = row.at("projectile");
            if (!ValidId(a.projectile))
            {
                throw std::invalid_argument("Invalid projectile: " + a.projectile);
            }
            if (type == "Heal")
            {
                detail::CheckKeys(row, {"category","name","description","icon","sortOrder","usableFromMenu",
                                        "start","end","trail","cast","resource","cost",
                                        "cooldown","motion","projectile","effects"});
                a.type = SkillType::Heal;
            }
            else if (type == "FireProjectile")
            {
                detail::CheckKeys(row, {"category","name","description","icon","sortOrder","usableFromMenu",
                                        "start","end","trail","cast","hit","resource","cost",
                                        "cooldown","motion","projectile","damage","height","forward","requireTarget","effects"});
                a.type = SkillType::FireProjectile;
                if (row.contains("damage"))
                {
                    a.damage = Number(row.at("damage"), 0, std::numeric_limits<int>::max());
                }
                a.forward = Number(row.at("forward"), -limit, limit);
                a.height = Number(row.at("height"), -limit, limit);
                a.requireTarget = row.at("requireTarget");
            }
            else
            {
                throw std::invalid_argument("Unknown Action type: " + type);
            }
        }
    }
}

CharacterDesc Decode(const Json& data, bool prototype = false)
{
    const auto& version = data.at("version");
    if (!version.is_number_integer() || version != RuntimeVersion)
    {
        throw std::runtime_error("Unsupported character version. Expected 17.");
    }

    detail::CheckKeys(data, {"version", "id", "role", "name", "model", "scale", "yaw", "markers", "stateGraph", "interaction", "sceneSlots",
                             "flight", "invulnerableDuringAttack", "enableGroundPose", "footstepVolume", "footstepSound", "body", "hurtboxes", "vision", "appearance",
                             "motions", "motionSpeeds", "motionTransitions", "combat", "player", "parameters", "resources", "actionDefinitions", "turnSpeedDegPerSec"});
    CharacterDesc c;
    if (data.contains("sceneSlots"))
    {
        for (const auto& item : data.at("sceneSlots").get_ref<const Json::array_t&>())
        {
            c.sceneSlots.push_back(detail::ReadSceneSlot(item));
        }
    }
    if (data.contains("interaction"))
    {
        c.interaction = detail::ReadInteraction(data.at("interaction"));
    }
    c.parameters = ReadParameters(data, "parameters");
    data.at("model").get_to(c.model);
    if (!prototype && c.model.empty())
    {
        throw std::runtime_error("Empty character model path.");
    }
    if (data.contains("markers"))
    {
        std::unordered_set<std::string> ids;
        for (const auto& entry : data.at("markers").get_ref<const Json::array_t&>())
        {
            detail::CheckKeys(entry, {"id", "position"});
            CharacterMarker marker;
            marker.id = entry.at("id").get<std::string>();
            if (marker.id.find_first_not_of(" \t\r\n\f\v") == std::string::npos ||
                marker.id.find('\0') != std::string::npos || !ids.insert(marker.id).second)
            {
                throw std::runtime_error("Invalid or duplicate character marker ID: " + marker.id);
            }
            const auto& p = entry.at("position");
            if (!p.is_array() || p.size() != 3)
            {
                throw std::runtime_error("Character marker position must be [x,y,z]");
            }
            constexpr float limit = std::numeric_limits<float>::max();
            for (size_t i = 0; i < 3; ++i)
            {
                marker.position[i] = Number(p.at(i), -limit, limit);
            }
            c.markers.push_back(std::move(marker));
        }
    }
    c.footstepVolume = Number(data.at("footstepVolume"), 0.f, 1.f);
    data.at("footstepSound").get_to(c.footstepSound);
    c.role = ReadEnum<CharacterRole>(data, "role", RoleNames);
    if (data.contains("flight"))
    {
        const auto& f = data.at("flight");
        detail::CheckKeys(f, {"height", "riseSpeed", "fallSpeed"});
        const auto read = [&](const char* name)
        {
            return Number(f.at(name), 0.f, std::numeric_limits<float>::max());
        };
        c.flight = FlightDesc{read("height"), read("riseSpeed"), read("fallSpeed")};
    }
    c.invulnerableDuringAttack = data.value("invulnerableDuringAttack", false);
    data.at("enableGroundPose").get_to(c.enableGroundPose);

    if (c.UsesAgentMovement())
    {
        const auto& speed = data.at("turnSpeedDegPerSec");
        if (!speed.is_number())
        {
            throw std::invalid_argument("Invalid turnSpeedDegPerSec");
        }
        speed.get_to(c.turnSpeedDegPerSec);
    }
    else if (data.contains("turnSpeedDegPerSec"))
    {
        throw std::invalid_argument("Invalid turnSpeedDegPerSec");
    }
    if (data.contains("stateGraph"))
    {
        c.stateGraph = data.at("stateGraph").get<std::string>();
        if (!ValidId(c.stateGraph))
        {
            throw std::runtime_error("Invalid state graph ID");
        }
    }
    data.at("id").get_to(c.id);
    data.at("name").get_to(c.name);
    if ((!(prototype && c.id.empty()) && !ValidId(c.id)) || c.name.find('\0') != std::string::npos)
    {
        throw std::runtime_error("Invalid character ID or name.");
    }
    c.scale = data.value("scale", c.scale);
    c.yaw = data.value("yaw", c.yaw);
    if (data.contains("hurtboxes"))
    {
        c.hurtboxes.clear();
        for (const auto& row : data.at("hurtboxes").get_ref<const Json::array_t&>())
        {
            detail::CheckKeys(row, {"id", "bone", "box", "damageMultiplier"});
            auto& part = c.hurtboxes.emplace_back();
            row.at("id").get_to(part.id);
            row.at("bone").get_to(part.bone);
            ReadBody(row.at("box"), part.box);
            row.at("damageMultiplier").get_to(part.damageMultiplier);
        }
    }
    if (data.contains("body"))
    {
        ReadBody(data.at("body"), c.body);
    }
    if (data.contains("vision"))
    {
        ReadVision(data.at("vision"), c.vision);
    }
    if (data.contains("appearance"))
    {
        ReadAppearance(data.at("appearance"), c.appearance);
    }

    if (data.contains("combat"))
    {
        c.combat.emplace();
        const auto& combat = data.at("combat");
        detail::CheckKeys(combat, {"hitboxes", "windows", "hitParameters", "knockback"});
        c.combat->hitParameters = ReadParameters(combat, "hitParameters");
        if (combat.contains("hitboxes"))
        {
            c.combat->hitboxes.clear();
            for (const auto& row : combat.at("hitboxes").get_ref<const Json::array_t&>())
            {
                detail::CheckKeys(row, {"id", "bone", "box"});
                auto& part = c.combat->hitboxes.emplace_back();
                row.at("id").get_to(part.id);
                row.at("bone").get_to(part.bone);
                ReadBody(row.at("box"), part.box);
            }
        }
        if (combat.contains("windows"))
        {
            for (const auto& row : combat.at("windows").get_ref<const Json::array_t&>())
            {
                detail::CheckKeys(row, {"clip", "start", "end", "hitboxes"});
                auto& window = c.combat->windows.emplace_back();
                window.clip = Number<int>(row.at("clip"), 0, std::numeric_limits<int>::max());
                row.at("start").get_to(window.start);
                row.at("end").get_to(window.end);
                row.at("hitboxes").get_to(window.hitboxes);
            }
        }
        if (combat.contains("knockback"))
        {
            const auto& kb = combat.at("knockback");
            detail::CheckKeys(kb, {"enabled", "distance", "duration"});
            auto& target = c.combat->knockback;
            kb.at("enabled").get_to(target.enabled);
            target.distance = kb.at("distance").get<float>();
            target.duration = kb.at("duration").get<float>();
        }
    }

    if (data.contains("player"))
    {
        const auto& player = data.at("player");
        detail::CheckKeys(player, {"orbitWallCollision", "followWallCollision", "orbitDistanceScale", "followDistance", "followHeight", "followTargetDistance", "inheritFollowView", "lockOn"});
        auto& control = c.player.emplace();
        control.orbitWallCollision = player.value("orbitWallCollision", control.orbitWallCollision);
        control.followWallCollision = player.value("followWallCollision", control.followWallCollision);
        control.orbitDistanceScale = player.value("orbitDistanceScale", control.orbitDistanceScale);
        control.followDistance = player.value("followDistance", control.followDistance);
        control.followHeight = player.value("followHeight", control.followHeight);
        control.followTargetDistance = player.value("followTargetDistance", control.followTargetDistance);
        control.inheritFollowView = player.value("inheritFollowView", control.inheritFollowView);
        if (player.contains("lockOn"))
        {
            const auto& lock = player.at("lockOn");
            detail::CheckKeys(lock, {"enabled", "breakDistance", "lostGraceSec"});
            if (lock.contains("enabled"))
            {
                control.lockOn = lock.at("enabled").get<bool>();
            }
            control.breakDistance = lock.value("breakDistance", control.breakDistance);
            control.lostGraceSec = lock.value("lostGraceSec", control.lostGraceSec);
        }
    }
    if (data.contains("motionSpeeds"))
    {
        for (const auto& [key, value] : data.at("motionSpeeds").get_ref<const Json::object_t&>())
        {
            if (!value.is_number())
            {
                throw std::invalid_argument("Invalid motion speed: " + key);
            }
            c.motionSpeeds.emplace(key, value.get<float>());
        }
    }
    if (data.contains("motionTransitions"))
    {
        for (const auto& rule : data.at("motionTransitions").get_ref<const Json::array_t&>())
        {
            detail::CheckKeys(rule, {"from", "to", "blendSec"});
            c.motionTransitions.push_back({rule.at("from").get<std::string>(), rule.at("to").get<std::string>(),
                                           rule.at("blendSec").get<float>()});
        }
    }
    c.motions = {};
    const auto& motions = data.at("motions");
    for (const auto& [key, value] : motions.get_ref<const Json::object_t&>())
    {
        if (key == "custom")
        {
            for (const auto& [name, clip] : value.get_ref<const Json::object_t&>())
            {
                c.motions.custom.emplace(name, Number(clip, 0, std::numeric_limits<int>::max()));
            }
            continue;
        }
        const auto binding = std::ranges::find(MotionBindings, key, &MotionBinding::key);
        if (binding == std::end(MotionBindings))
        {
            throw std::invalid_argument("Unknown motion: " + key);
        }
        c.motions.*binding->setting = Number(value, std::numeric_limits<int>::min(), std::numeric_limits<int>::max());
    }
    ReadActionDefinitions(data, c);
    detail::ValidateCharacterBody(c);
    return c;
}
} // namespace

Json EncodeCharacterDefaults(const CharacterDesc& desc)
{
    return Encode(desc);
}

CharacterDesc DecodeCharacterDefaults(const Json& data)
{
    auto complete = EncodeCharacterDefaults({});
    complete.update(data, true);
    return Decode(complete, true);
}

std::string CharacterJson(const CharacterDesc& character)
{
    return Encode(character).dump(2) + "\n";
}

CharacterDesc ParseCharacter(const std::string& json)
{
    return Decode(Json::parse(json));
}

CharacterDesc ReadCharacter(const std::filesystem::path& file)
{
    std::ifstream input(file);
    if (!input)
    {
        throw std::runtime_error("Cannot open character file.");
    }
    return Decode(Json::parse(input));
}

std::vector<SlotSource> ReadSlotSources(const DefinitionPaths& paths)
{
    std::vector<SlotSource> sources{{SourceKind::All}, {SourceKind::Self}};
    std::set<std::string> emitters;
    for (const auto* folder : {DefinitionPaths::Characters, DefinitionPaths::Objects})
    {
        const DefinitionFiles files(paths, folder);
        for (const auto& [id, relative] : files.Entries())
        {
            if (relative.empty())
            {
                continue;
            }
            try
            {
                const auto path = paths.JsonSource(folder, relative);
                if (std::string_view(folder) == DefinitionPaths::Characters)
                {
                    const auto actor = ReadCharacter(path);
                    if (actor.id == id && actor.role != CharacterRole::None)
                    {
                        emitters.insert(id);
                    }
                }
                else
                {
                    const auto object = ReadObject(path);
                    if (object.id == id && object.interaction)
                    {
                        emitters.insert("Object/" + id);
                    }
                }
            }
            catch (const std::exception&) { continue; } // 壊れた定義は候補に含めない。
        }
    }
    for (const auto& type : emitters)
    {
        sources.push_back({SourceKind::Definition, type});
    }
    std::set<std::string> ids;
    for (const auto& scene : SceneCatalog(paths).ids)
    {
        const auto path = paths.Source(DefinitionPaths::ScenePath(scene, DefinitionPaths::SceneFile::Layout));
        if (path.empty())
        {
            continue;
        }
        std::string error;
        const auto layout = OpenSceneLayout(path.string(), error);
        if (!layout)
        {
            continue;
        }
        const auto& desc = layout->desc;
        for (const auto* items : {&desc.npcs, &desc.companions, &desc.staticObjects})
        {
            for (const auto& item : *items)
            {
                if (!item.targetId.empty() && emitters.contains(item.type))
                {
                    ids.insert(item.targetId);
                }
            }
        }
    }
    for (const auto& id : ids)
    {
        sources.push_back({SourceKind::Placement, id});
    }
    return sources;
}

void ValidateSlotSources(const CharacterDesc& data, const std::function<bool(const SlotSource&)>& exists)
{
    for (const auto& slot : data.sceneSlots)
    {
        const auto& source = slot.source;
        if (source.kind == SourceKind::All || source.kind == SourceKind::Self ||
            (source.kind == SourceKind::Definition && source.id == data.id))
        {
            continue;
        }
        if (!exists(source))
        {
            throw std::invalid_argument("Unknown scene slot source: " + source.id);
        }
    }
}

//=============================================================================
// キャラクター定義の保存
//  書き出した JSON を読み込み時と同じ規則で検証してからファイルを開く。
//  既存ファイルはバックアップを取って置き換え、新規作成時は同名ファイルの上書きを防ぐ。
//=============================================================================
void SaveCharacter(const DefinitionPaths& paths, const std::filesystem::path& directory, const CharacterDesc& c, const CharacterDesc* original)
{
    const auto data = Encode(c);
    Decode(data);
    for (const auto& action : c.ActionsOf<SkillDesc>())
    {
        RequireIcon(paths, action.icon);
    }
    if (!c.sceneSlots.empty())
    {
        const auto registry = ProjectEvents(paths);
        ValidateSceneSlots(c.sceneSlots, &registry);
        const auto sources = ReadSlotSources(paths);
        ValidateSlotSources(c, sources);
    }
    const auto file = directory / DefinitionPaths::JsonFile(c.id);
    paths.RequireJsonFile(DefinitionPaths::Characters, file, c.id);
    detail::SaveDefinition(file, data, original, ReadCharacter, Encode);
}
} // namespace toy::kit::character
