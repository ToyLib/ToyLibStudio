#include "Project.h"

#include <charconv>

namespace character_designer {
namespace {

std::string Literal(const std::string& value)
{
    std::string result = "\"";
    for (unsigned char ch : value)
    {
        // 固定長の8進エスケープなら直後の数字を巻き込まない。UTF-8 はそのまま表示する。
        if (ch < 32 || ch == 127)
        {
            result += '\\';
            result += char('0' + (ch >> 6));
            result += char('0' + ((ch >> 3) & 7));
            result += char('0' + (ch & 7));
        }
        else
        {
            if (ch == '"' || ch == '\\') result += '\\';
            result += char(ch);
        }
    }
    return result + '"';
}

std::string Literal(bool value) { return value ? "true" : "false"; }
std::string Literal(int value) { return std::to_string(value); }

std::string Literal(float value)
{
    // ロケールに依存せず、同じ float に戻る最短表記で出力する。
    char buffer[64];
    const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value, std::chars_format::general);
    std::string text(buffer, result.ptr);
    return text + (text.find_first_of(".eE") == std::string::npos ? ".0f" : "f");
}

std::string Literal(const toy::kit::character::BehaviorArgs& args)
{
    std::string result = "{";
    for (const auto& [key, value] : args)
    {
        if (result.size() > 1) result += ", ";
        result += "{" + Literal(key) + ", " + Literal(value) + "}";
    }
    return result + "}";
}

std::string Literal(const std::array<float, 3>& v)
{
    return "{" + Literal(v[0]) + ", " + Literal(v[1]) + ", " + Literal(v[2]) + "}";
}

} // namespace

std::string CharacterCpp(const CharacterData& c, bool includeDefaults)
{
    using namespace toy::kit::character;
    const CharacterData defaults;
    std::string code = "toy::kit::character::CharacterData c;\n";
    auto assign = [&](const std::string& key, const auto& value, const auto& initial)
    {
        if (includeDefaults || value != initial)
            code += "c." + key + " = " + Literal(value) + ";\n";
    };

    assign("id", c.id, defaults.id);
    assign("stateGraph", c.stateGraph, defaults.stateGraph);
    for (const auto& id : c.actions) code += "c.actions.push_back(" + Literal(id) + ");\n";
    assign("name", c.name, defaults.name);
    code += std::string("c.role = toy::kit::character::CharacterRole::") + RoleNames[static_cast<int>(c.role)] + ";\n";
    assign("footstepVolume", c.footstepVolume, defaults.footstepVolume);
    assign("footstepSound", c.footstepSound, defaults.footstepSound);
    assign("model", c.model, defaults.model);
    for (const auto& marker : c.markers)
        code += "c.markers.push_back({" + Literal(marker.id) + ", " + Literal(marker.position) + "});\n";
    assign("hasCombat", c.hasCombat, defaults.hasCombat);
    assign("enableGroundPose", c.enableGroundPose, defaults.enableGroundPose);
    assign("scale", c.scale, defaults.scale);
    assign("yaw", c.yaw, defaults.yaw);

    const auto& look = c.appearance;
    const auto& base = defaults.appearance;
    assign("appearance.font", look.font, base.font);
    assign("appearance.fontSize", look.fontSize, base.fontSize);
    assign("appearance.nameColor", look.nameColor, base.nameColor);
    assign("appearance.useSceneNameBoard", look.useSceneNameBoard, base.useSceneNameBoard);
    assign("appearance.nameMaxDistance", look.nameMaxDistance, base.nameMaxDistance);
    assign("appearance.nameFadeDistance", look.nameFadeDistance, base.nameFadeDistance);
    assign("appearance.nameHeight", look.nameHeight, base.nameHeight);
    assign("appearance.showHpOnNameBoard", look.showHpOnNameBoard, base.showHpOnNameBoard);
    assign("appearance.candidateTexture", look.candidateTexture, base.candidateTexture);
    assign("appearance.fitToGroundPlane", look.fitToGroundPlane, base.fitToGroundPlane);
    assign("appearance.lockedTexture", look.lockedTexture, base.lockedTexture);
    assign("appearance.rootBone", look.rootBone, base.rootBone);
    assign("appearance.toon", look.toon, base.toon);
    assign("appearance.contour", look.contour, base.contour);

    assign("body.offset", c.body.offset, defaults.body.offset);
    assign("body.scale", c.body.scale, defaults.body.scale);
    assign("fov", c.fov, defaults.fov);
    assign("sight", c.sight, defaults.sight);
    assign("nearDistance", c.nearDistance, defaults.nearDistance);
    assign("requireLOS", c.requireLOS, defaults.requireLOS);
    if (c.hasCombat)
    {
        assign("hp", c.hp, defaults.hp);
        assign("despawnOnDeath", c.despawnOnDeath, defaults.despawnOnDeath);
        assign("damage", c.damage, defaults.damage);
        assign("knockback.enabled", c.knockback.enabled, defaults.knockback.enabled);
        assign("knockback.distance", c.knockback.distance, defaults.knockback.distance);
        assign("knockback.duration", c.knockback.duration, defaults.knockback.duration);
        assign("attack.offset", c.attack.offset, defaults.attack.offset);
        assign("attack.scale", c.attack.scale, defaults.attack.scale);
        assign("behavior.disengageDistance", c.behavior.disengageDistance, defaults.behavior.disengageDistance);
        const auto style = c.behavior.GetCombatStyle();
        if (includeDefaults || style != CombatStyle::Custom)
            code += std::string("c.behavior.SetCombatStyle(toy::kit::character::CombatStyle::") +
                    CombatStyleNames[static_cast<int>(style)] + ");\n";
        const auto preset = MakeCombatPersonality(style);
        assign("behavior.personality.approachOnAttack", c.behavior.personality.approachOnAttack, preset.approachOnAttack);
        assign("behavior.personality.maxApproach", c.behavior.personality.maxApproach, preset.maxApproach);
        for (const auto& p : CombatParameters)
            assign(std::string("behavior.personality.") + p.key, c.behavior.personality.*p.member,
                   preset.*p.member);
    }

    if (c.role == CharacterRole::Companion)
    {
        assign("companion.followDistance", c.companion.followDistance, defaults.companion.followDistance);
        assign("companion.stopDistance", c.companion.stopDistance, defaults.companion.stopDistance);
        assign("companion.maxLeaderDistance", c.companion.maxLeaderDistance, defaults.companion.maxLeaderDistance);
        assign("companion.returnDistance", c.companion.returnDistance, defaults.companion.returnDistance);
    }
    if (c.role == CharacterRole::Companion || c.role == CharacterRole::Enemy)
    {
        const auto& t = c.behavior.targeting;
        code += std::string("c.behavior.targeting.policy = toy::kit::TargetPolicy::") +
                toy::kit::TargetPolicyNames[static_cast<int>(t.policy)] + ";\n";
        assign("behavior.targeting.switchCooldownSec", t.switchCooldownSec, defaults.behavior.targeting.switchCooldownSec);
    }

    if (const auto& machine = c.behavior.machine)
    {
        code += "c.behavior.machine.emplace();\n";
        code += "c.behavior.machine->initial = " + Literal(machine->initial) + ";\n";
        for (const auto& state : machine->states)
            code += "c.behavior.machine->states.push_back({" + Literal(state.id) + ", " + Literal(state.behavior) +
                    ", " + Literal(state.script) + ", " + Literal(state.parameters) + "});\n";
        for (const auto& rule : machine->transitions)
            code += "c.behavior.machine->transitions.push_back({" + Literal(rule.from) + ", " + Literal(rule.to) +
                    ", " + Literal(rule.condition) + ", " + Literal(rule.args) + "});\n";
    }
    else
    {
        const auto& ai = c.behavior.standard;
        if (includeDefaults || c.role == CharacterRole::Enemy || c.role == CharacterRole::NPC ||
            ai.routine != Routine::Idle || ai.trigger != CombatTrigger::None)
        {
            code += std::string("c.behavior.standard.routine = toy::kit::character::Routine::") +
                    RoutineNames[static_cast<int>(ai.routine)] + ";\n";
            if (includeDefaults || c.role == CharacterRole::Enemy || ai.trigger != CombatTrigger::None)
                code += std::string("c.behavior.standard.trigger = toy::kit::character::CombatTrigger::") +
                        TriggerNames[static_cast<int>(ai.trigger)] + ";\n";
        }
        if (ai.routine == Routine::Lua)
        {
            assign("behavior.script", c.behavior.script, defaults.behavior.script);
            for (const auto& [key, value] : c.behavior.scriptParameters)
                code += "c.behavior.scriptParameters[" + Literal(key) + "] = " + Literal(value) + ";\n";
        }
    }
    assign("behavior.wanderRadius", c.behavior.wanderRadius, defaults.behavior.wanderRadius);
    if (c.role == CharacterRole::NPC)
        for (const auto& p : ChaseParameters)
            assign(std::string("behavior.chase.") + p.key, c.behavior.chase.*p.member, defaults.behavior.chase.*p.member);
    for (const auto& p : FleeParameters)
        assign(std::string("behavior.flee.") + p.key, c.behavior.flee.*p.member, defaults.behavior.flee.*p.member);
    for (const auto& p : MotionBindings)
        if (c.UsesMotion(p))
            assign(std::string("motions.") + p.key, c.motions.*p.member, defaults.motions.*p.member);

    if (c.role == CharacterRole::Player)
    {
        assign("player.orbitWallCollision", c.player.orbitWallCollision, defaults.player.orbitWallCollision);
        assign("player.followWallCollision", c.player.followWallCollision, defaults.player.followWallCollision);
        assign("player.lockOn", c.player.lockOn, defaults.player.lockOn);
        assign("player.breakDistance", c.player.breakDistance, defaults.player.breakDistance);
        assign("player.lostGraceSec", c.player.lostGraceSec, defaults.player.lostGraceSec);
        for (const auto& p : PlayerMotionBindings)
            assign(std::string("player.motions.") + p.key, c.player.motions.*p.member, defaults.player.motions.*p.member);
    }
    return code;
}

} // namespace character_designer
