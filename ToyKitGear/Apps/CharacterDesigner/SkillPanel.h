#pragma once
#include "KitCharacter/Definition/CharacterFile.h"
#include "KitProjectile/ProjectileJson.h"
#include "KitCore/DefinitionPaths.h"
#include "ParametersPanel.h"
#include "../Common/GameplayEffectEditor.h"
#include "KitProjectile/ProjectileDesc.h"
#include "KitCharacter/Combat/Health.h"
#include "KitCharacter/Module/CharacterRegistry.h"
#include <climits>

namespace character_designer::parameters {

inline void Health(toy::IntParameters& p)
{
    ImGui::SeparatorText(Tr("Health"));
    bool enabled = p.values.contains("maxHp");
    if (ImGui::Checkbox(Label("Use HP"), &enabled))
    {
        if (enabled)
        {
            p.SetInt("maxHp", 100);
        }
        else
        {
            p.values.erase("maxHp");
            p.values.erase("despawnOnDeath");
        }
    }
    if (!enabled)
    {
        return;
    }
    ImGui::DragInt(Label("Maximum HP"), &p.values.at("maxHp"), 1, 1, INT_MAX, "%d", clamp);
    bool despawn = p.GetInt("despawnOnDeath").value_or(1) == 1;
    if (ImGui::Checkbox(Label("Despawn on death"), &despawn))
    {
        p.SetInt("despawnOnDeath", despawn);
    }
}

inline void Sound(const char* label, toy::kit::SkillSound& sound)
{
    ImGui::PushID(label);
    ImGui::InputTextWithHint(label, toy::kit::DefinitionPaths::SEPath("...").c_str(), &sound.path);
    if (!sound.path.empty())
    {
        ImGui::SliderFloat(Label("Volume"), &sound.volume, 0, 1, "%.2f", clamp);
    }
    ImGui::PopID();
}

inline void ProjectileId(std::string& projectile, const toy::kit::DefinitionPaths& paths)
{
    if (ImGui::BeginCombo(Label("Projectile ID"), projectile.c_str()))
    {
        const auto ids = toy::kit::ListProjectileIds(paths);
        if (ids.empty())
        {
            ImGui::TextDisabled("%s", Tr("No projectiles in this project."));
        }
        for (const auto& id : ids)
        {
            const bool selected = id == projectile;
            if (ImGui::Selectable(id.c_str(), selected))
            {
                projectile = id;
            }
            if (selected)
            {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }
}

inline void CombatActions(CharacterDesc& c, const toy::kit::DefinitionPaths& paths,
                          const toy::kit::runtime::CharacterRegistry::ActionUsers& users = {})
{
    if (!ImGui::CollapsingHeader(Label("Combat actions")))
    {
        return;
    }
    bool rush = c.FindAction<toy::kit::RushDesc>() != nullptr;
    ImGui::BeginDisabled(std::ranges::any_of(c.ActionsOf<toy::kit::RushDesc>(), [&](const auto& r)
    {
        return users.contains(r.id) || r.id != "ToyKit.Rush";
    }));
    if (ImGui::Checkbox("ToyKit.Rush", &rush))
    {
        if (rush)
        {
            c.AddAction<toy::kit::RushDesc>();
        }
        else
        {
            c.RemoveActions<toy::kit::RushDesc>();
        }
    }
    ImGui::EndDisabled();
    for (auto& binding : c.actions)
    {
        auto* r = std::get_if<toy::kit::RushDesc>(&binding);
        if (!r)
        {
            continue;
        }
        ImGui::PushID(r->id.c_str());
        ImGui::TextDisabled("%s", r->id.c_str());
        ImGui::DragFloat(Label("Speed"), &r->speed, .1f, .01f, FLT_MAX, "%.2f", clamp);
        ImGui::DragFloat(Label("Rush duration (s)"), &r->duration, .01f, .01f, FLT_MAX, "%.2f", clamp);
        ImGui::DragFloat(Label("Stop distance"), &r->stopDistance, .1f, 0, FLT_MAX, "%.2f", clamp);
        ImGui::DragFloat(Label("Minimum distance"), &r->minDistance, .1f, 0, FLT_MAX, "%.2f", clamp);
        ImGui::DragFloat(Label("Maximum distance (0 = unlimited)"), &r->maxDistance, .1f, 0, FLT_MAX, "%.2f", clamp);
        ImGui::DragFloat(Label("Cooldown (s)"), &r->cooldownSec, .1f, 0, FLT_MAX, "%.2f", clamp);
        ImGui::Checkbox(Label("Track target during rush"), &r->tracking);
        ImGui::Checkbox(Label("Require clear path"), &r->requireClearPath);
        Knockback(r->knockback);
        Sound(Label("Start SE"), r->sound);
        ImGui::PopID();
    }
    bool fire = c.FindAction<toy::kit::ProjectileAttackDesc>() != nullptr;
    const auto* shot = c.FindAction<toy::kit::ProjectileAttackDesc>();
    ImGui::BeginDisabled(shot && users.contains(shot->id));
    if (ImGui::Checkbox("ToyKit.ProjectileAttack", &fire))
    {
        if (fire)
        {
            c.AddAction<toy::kit::ProjectileAttackDesc>();
            if (!c.motions.projectileAttack)
            {
                c.motions.projectileAttack = c.motions.attack;
            }
        }
        else
        {
            c.RemoveActions<toy::kit::ProjectileAttackDesc>();
        }
    }
    ImGui::EndDisabled();
    if (auto* a = c.FindAction<toy::kit::ProjectileAttackDesc>())
    {
        ImGui::PushID("ProjectileAttack");
        ProjectileId(a->projectile, paths);
        ImGui::TextUnformatted("PlayMotion: projectileAttack");
        ImGui::DragInt(Label("Shot count"), &a->count, 1, 1, 256, "%d", clamp);
        ImGui::SliderFloat(Label("First shot (normalized)"), &a->firstShot, 0, .999f, "%.3f", clamp);
        ImGui::SliderFloat(Label("Shot interval (normalized)"), &a->interval, 0, .999f, "%.3f", clamp);
        if (a->firstShot + (a->count - 1) * a->interval >= 1.f)
        {
            ImGui::TextWrapped("%s", Tr("The last shot must fire before the motion ends."));
        }
        ImGui::DragFloat(Label("Launch height"), &a->height, .01f, 0, FLT_MAX, "%.2f", clamp);
        ImGui::DragFloat(Label("Minimum distance"), &a->minDistance, .1f, 0, FLT_MAX, "%.2f", clamp);
        ImGui::DragFloat(Label("Attack duration (s)"), &a->duration, .01f, .01f, FLT_MAX, "%.2f", clamp);
        ImGui::Checkbox(Label("Lock first shot direction"), &a->lockDirection);
        ImGui::BeginDisabled(!c.flight && !a->airborne);
        ImGui::Checkbox(Label("Require flight altitude"), &a->airborne);
        ImGui::EndDisabled();
        bool useState = !a->cooldownSec;
        if (ImGui::Checkbox(Label("Use state attack cooldown"), &useState))
        {
            a->cooldownSec = useState ? std::nullopt : std::optional<float>(1.f);
        }
        if (a->cooldownSec)
        {
            ImGui::DragFloat(Label("Cooldown (s)"), &*a->cooldownSec, .1f, 0, FLT_MAX, "%.2f", clamp);
        }
        Sound(Label("Shot SE"), a->sound);
        ImGui::PopID();
    }
}

inline void Skill(toy::kit::SkillDesc& a, const CharacterDesc& c, const toy::kit::DefinitionPaths& paths)
{
    using namespace toy::kit;
    auto number = [](const char* label, float& v) {
        ImGui::DragFloat(label, &v, .01f, 0, FLT_MAX, "%.2f", clamp);
    };
    bool magic = a.category == SkillCategory::Magic;
    if (ImGui::Checkbox(Label("Magic skill"), &magic))
    {
        a.category = magic ? SkillCategory::Magic : SkillCategory::Physical;
    }
    ImGui::InputText(Label("Name"), &a.name);
    ImGui::InputText(Label("Description"), &a.description);
    ImGui::InputInt(Label("Sort order"), &a.sortOrder);
    if (ImGui::BeginCombo(Label("Icon"), a.icon.c_str()))
    {
        if (ImGui::Selectable(Label("None"), a.icon.empty()))
        {
            a.icon.clear();
        }
        for (const auto& file : paths.Files(DefinitionPaths::Textures, {".png", ".jpg", ".jpeg", ".bmp"}))
        {
            if (ImGui::Selectable(file.c_str(), file == a.icon))
            {
                a.icon = file;
            }
        }
        ImGui::EndCombo();
    }
    if (ImGui::Checkbox(Label("Usable from menu"), &a.usableFromMenu) && a.type != SkillType::Heal)
    {
        if (a.usableFromMenu)
        {
            a.effects.push_back(toy::kit::effect::Definitions().front().Create());
        }
        else
        {
            a.effects.clear();
        }
    }
    if (a.usableFromMenu || a.type == SkillType::Heal)
    {
        gear::EditGameplayEffects(a.effects);
    }
    ImGui::SliderFloat(Label("Activation start"), &a.start, 0, a.end, "%.2f", clamp);
    ImGui::SliderFloat(Label("Activation end"), &a.end, a.start, 1, "%.2f", clamp);
    ImGui::Checkbox(Label("Weapon trail"), &a.trail);
    if (ImGui::BeginCombo(Label("Cast motion"), a.motion.empty() && a.type == SkillType::Melee ? "attack" : a.motion.c_str()))
    {
        for (const auto& [key, clip] : toy::kit::character::ResolveMotionClips(c))
        {
            const auto label = key + " (" + std::to_string(clip) + ")";
            if (ImGui::Selectable(label.c_str(), key == a.motion))
            {
                a.motion = key;
            }
        }
        ImGui::EndCombo();
    }
    ProjectileId(a.projectile, paths);
    Sound(Label("Start SE"), a.cast);
    if (a.type == SkillType::Melee)
    {
        Sound(Label("Hit SE"), a.hit);
    }
    if (a.type == SkillType::FireProjectile)
    {
        Sound(Label("Override hit SE"), a.hit);
    }
    if (a.type == SkillType::Melee)
    {
        number(Label("Attack range"), a.range);
        number(Label("Max approach"), a.approach);
        number(Label("Hit stop (s)"), a.hitStop);
        ImGui::InputText(Label("Hit light"), &a.light);
        number(Label("Flash duration (s)"), a.flashSeconds);
        return;
    }
    if (ImGui::BeginCombo(Label("Resource"), a.resource.c_str()))
    {
        for (const auto& [id, r] : c.resources)
        {
            if (ImGui::Selectable(id.c_str(), id == a.resource))
            {
                a.resource = id;
            }
        }
        ImGui::EndCombo();
    }
    number(Label("Cost"), a.cost);
    number(Label("Cooldown (s)"), a.cooldown);
    if (a.type == SkillType::FireProjectile)
    {
        bool overrideDamage = a.damage.has_value();
        if (ImGui::Checkbox(Label("Override projectile damage"), &overrideDamage))
        {
            a.damage = overrideDamage ? std::optional<int>(1) : std::nullopt;
        }
        if (a.damage)
        {
            ImGui::DragInt(Label("Damage"), &*a.damage, 1, 0, INT_MAX, "%d", clamp);
        }
        ImGui::DragFloat(Label("Forward offset"), &a.forward, .01f);
        ImGui::DragFloat(Label("Launch height"), &a.height, .01f);
        ImGui::Checkbox(Label("Require target"), &a.requireTarget);
    }
}

struct SkillPanel
{
    std::string resource, action;
    int type{};
    std::string bindingId, preset, windowMotion;

    static void SelectMotion(std::string& motion, const std::vector<std::string>& choices)
    {
        if (ImGui::BeginCombo(Label("Motion key"), motion.c_str()))
        {
            for (const auto& key : choices)
            {
                if (ImGui::Selectable(key.c_str(), key == motion))
                {
                    motion = key;
                }
            }
            ImGui::EndCombo();
        }
    }

    static void EditActionMotion(std::string& motion, const CharacterDesc& c)
    {
        if (ImGui::BeginCombo(Label("Motion key"), motion.empty() ? Tr("Automatic") : motion.c_str()))
        {
            if (ImGui::Selectable(Tr("Automatic"), motion.empty()))
            {
                motion.clear();
            }
            for (const auto& [key, clip] : toy::kit::character::ResolveMotionClips(c))
            {
                if (ImGui::Selectable(key.c_str(), key == motion))
                {
                    motion = key;
                }
            }
            ImGui::EndCombo();
        }
    }

    static void EditDodge(toy::kit::DodgeDesc& dodge, const CharacterDesc& c)
    {
        ImGui::DragFloat(Label("Distance"), &dodge.distance, .05f, .01f, FLT_MAX, "%.2f", clamp);
        if (ImGui::DragFloat(Label("Dodge duration (s)"), &dodge.duration, .01f, .01f, FLT_MAX, "%.2f", clamp) &&
            dodge.invulnerable && dodge.invulnerable->end > dodge.duration)
        {
            dodge.invulnerable->end = dodge.duration;
            dodge.invulnerable->start = std::min(dodge.invulnerable->start, dodge.duration - .001f);
        }
        ImGui::DragFloat(Label("Recovery (s)"), &dodge.recovery, .01f, 0, FLT_MAX, "%.2f", clamp);
        ImGui::DragFloat(Label("Cooldown (s)"), &dodge.cooldown, .01f, 0, FLT_MAX, "%.2f", clamp);
        EditActionMotion(dodge.motion, c);
        bool enabled = dodge.invulnerable.has_value();
        if (ImGui::Checkbox(Label("Dodge invulnerability"), &enabled))
        {
            if (enabled)
            {
                dodge.invulnerable = toy::kit::DodgeWindow{0.f, dodge.duration};
            }
            else
            {
                dodge.invulnerable.reset();
            }
        }
        if (auto& window = dodge.invulnerable)
        {
            ImGui::SliderFloat(Label("Invulnerability start (s)"), &window->start, 0.f, window->end - .001f, "%.3f", clamp);
            ImGui::SliderFloat(Label("Invulnerability end (s)"), &window->end, window->start + .001f, dodge.duration, "%.3f", clamp);
        }
    }

    static void EditCast(toy::kit::CastDesc& cast, const CharacterDesc& c,
                         const toy::kit::runtime::CharacterRegistry& registry, const toy::kit::DefinitionPaths& paths)
    {
        using namespace toy::kit;
        if (ImGui::BeginCombo(Label("Cast effect"), cast.effect.c_str()))
        {
            if (ImGui::Selectable("ToyKit.Projectile", cast.effect == "ToyKit.Projectile"))
            {
                cast.effect = "ToyKit.Projectile";
            }
            for (const auto& [name, effect] : registry.castEffects)
            {
                if (ImGui::Selectable(name.c_str(), cast.effect == name))
                {
                    cast.effect = name;
                    cast.projectile.clear();
                }
            }
            ImGui::EndCombo();
        }
        if (cast.effect == "ToyKit.Projectile")
        {
            ProjectileId(cast.projectile, paths);
        }
        ImGui::DragFloat(Label("Cast height"), &cast.originHeight, .05f);
        ImGui::Checkbox(Label("Cancel on damage"), &cast.cancelOnDamage);
        bool normalized = std::holds_alternative<CastMotion>(cast.timing);
        if (ImGui::Checkbox(Label("Use motion timing"), &normalized))
        {
            if (normalized)
            {
                cast.timing = CastMotion{};
            }
            else
            {
                cast.timing = CastSeconds{};
                cast.waves = std::max(cast.waves, 1);
            }
        }
        std::vector<std::string> choices;
        for (const auto& [key, clip] : character::ResolveMotionClips(c))
        {
            choices.push_back(key);
        }
        ImGui::DragInt(Label("Cast waves"), &cast.waves, 1.f, normalized ? 0 : 1, 64, "%d", clamp);
        if (cast.waves > 1)
        {
            ImGui::DragFloat(Label(normalized ? "Wave interval (normalized)" : "Interval (s)"),
                             &cast.interval, .01f, .001f, normalized ? 1.f : FLT_MAX, "%.3f", clamp);
        }
        if (auto* sec = std::get_if<CastSeconds>(&cast.timing))
        {
            ImGui::TextUnformatted(Tr("Cast motion"));
            ImGui::PushID("charge");
            SelectMotion(sec->charge, choices);
            ImGui::PopID();
            ImGui::TextUnformatted(Tr("Release motion"));
            SelectMotion(sec->release, choices);
            ImGui::DragFloat(Label("Blend seconds"), &sec->blend, .01f, 0.f, FLT_MAX, "%.2f", clamp);
            ImGui::DragFloat(Label("Cast windup (s)"), &sec->windup, .01f, 0.f, FLT_MAX, "%.2f", clamp);
            ImGui::DragFloat(Label("Recovery (s)"), &sec->recovery, .01f, 0.f, FLT_MAX, "%.2f", clamp);
        }
        else
        {
            auto& motion = std::get<CastMotion>(cast.timing);
            SelectMotion(motion.motion, choices);
            ImGui::Checkbox(Label("Use hitbox"), &motion.useHitbox);
            ImGui::SliderFloat(Label("Cast hit start"), &motion.hitStart, 0.f, 1.f);
            ImGui::SliderFloat(Label("Cast hit end"), &motion.hitEnd, 0.f, 1.f);
            if (cast.waves)
            {
                ImGui::SliderFloat(Label("First shot (normalized)"), &motion.firstShot, 0.f, 1.f);
            }
        }
    }

    static void EditApproach(toy::kit::MeleeApproach& step)
    {
        ImGui::DragFloat(Label("Melee stop distance (m)"), &step.stopDistance, .05f, 0.f, FLT_MAX, "%.2f", clamp);
        ImGui::DragFloat(Label("Max approach (m)"), &step.maxDistance, .05f, .01f, FLT_MAX, "%.2f", clamp);
        ImGui::SliderFloat(Label("Return ratio"), &step.returnRatio, 0.f, 1.f, "%.2f", clamp);
    }

    void Bindings(CharacterDesc& c, const toy::kit::DefinitionPaths& paths, const toy::kit::runtime::CharacterRegistry& registry,
                  const toy::kit::runtime::CharacterRegistry::ActionUsers& users)
    {
        using namespace toy::kit;
        if (!ImGui::CollapsingHeader(Label("Actions")))
        {
            return;
        }
        ImGui::PushID("Bindings");
        ImGui::InputTextWithHint(Label("Action ID"), "Game.Action", &bindingId);
        const bool valid = character::ValidSkillId(bindingId) && !bindingId.starts_with("ToyKit.") &&
                           !registry.actions.contains(bindingId);
        std::vector<std::string> motionKeys;
        for (const auto& [key, clip] : character::ResolveMotionClips(c))
        {
            motionKeys.push_back(key);
        }
        std::vector<std::string> choices;
        if (c.combat && (c.role == CharacterRole::Enemy || c.role == CharacterRole::Companion))
        {
            for (const auto& [key, clip] : character::ResolveMotionClips(c))
            {
                if (std::ranges::find(c.combat->windows, clip, &HitWindow::clip) != c.combat->windows.end())
                {
                    choices.push_back(key);
                }
            }
        }
        if (ImGui::BeginCombo(Label("Preset"), preset.c_str()))
        {
            if ((c.role == CharacterRole::Player || c.role == CharacterRole::Companion) &&
                !motionKeys.empty() && ImGui::Selectable("Heal", preset == "Heal"))
            {
                preset = "Heal";
            }
            if (c.combat && !motionKeys.empty() && ImGui::Selectable("AreaAttack", preset == "AreaAttack"))
            {
                preset = "AreaAttack";
            }
            if (c.role == CharacterRole::Player && ImGui::Selectable("ApplyEffect", preset == "ApplyEffect"))
            {
                preset = "ApplyEffect";
            }
            if (c.role != CharacterRole::None && ImGui::Selectable("Cast", preset == "Cast"))
            {
                preset = "Cast";
            }
            if (!choices.empty() && ImGui::Selectable("LeapAttack", preset == "LeapAttack"))
            {
                preset = "LeapAttack";
            }
            for (const auto& [name, id] : registry.presets)
            {
                const auto& spec = registry.actions.at(id);
                if ((spec.source != runtime::ActionSource::Character || name == "Dodge" || name == "Guard") && (!spec.playerOnly || c.role == CharacterRole::Player) &&
                    ImGui::Selectable(name.c_str(), name == preset))
                {
                    preset = name;
                }
            }
            ImGui::EndCombo();
        }
        const bool windows = (preset == "Melee" || preset == "LeapAttack") && !choices.empty();
        if (windows)
        {
            ImGui::TextDisabled("%s", Tr("Hit windows"));
            SelectMotion(windowMotion, choices);
        }
        const auto provider = registry.presets.find(preset);
        const auto* spec = provider == registry.presets.end() ? nullptr : &registry.actions.at(provider->second);
        const bool supported = preset == "Heal" ?
            !motionKeys.empty() && (c.role == CharacterRole::Player || c.role == CharacterRole::Companion) :
            preset == "AreaAttack" ? c.combat && !motionKeys.empty() :
            preset == "ApplyEffect" ? c.role == CharacterRole::Player :
            preset == "LeapAttack" ? windows :
            preset == "Cast" ? c.role != CharacterRole::None :
            spec && (spec->source != runtime::ActionSource::Character || preset == "Dodge" || preset == "Guard") &&
            (!spec->playerOnly || c.role == CharacterRole::Player);
        ImGui::BeginDisabled(!valid || !supported ||
                             (windows && std::ranges::find(choices, windowMotion) == choices.end()));
        if (ImGui::Button(Label("Add action")))
        {
            if (preset == "Heal")
            {
                c.actions.emplace_back(CombatHealDesc{bindingId, motionKeys.front()});
            }
            else if (preset == "AreaAttack")
            {
                c.actions.emplace_back(AreaAttackDesc{bindingId, motionKeys.front()});
            }
            else if (preset == "ApplyEffect")
            {
                c.actions.emplace_back(ApplyEffectDesc{bindingId, bindingId});
            }
            else if (preset == "Cast")
            {
                auto& cast = c.AddAction<CastDesc>();
                cast.id = bindingId;
                const auto ids = ListProjectileIds(paths);
                if (!ids.empty())
                {
                    cast.projectile = *ids.begin();
                }
            }
            else if (preset == "Guard")
            {
                c.AddAction<GuardDesc>().id = bindingId;
            }
            else if (preset == "Dodge")
            {
                c.AddAction<DodgeDesc>().id = bindingId;
            }
            else if (preset == "LeapAttack")
            {
                c.actions.emplace_back(LeapAttackDesc{bindingId, windowMotion});
            }
            else if (windows)
            {
                c.actions.emplace_back(WindowMeleeDesc{bindingId, windowMotion});
            }
            else
            {
                c.actions.emplace_back(PresetActionDesc{bindingId, preset});
            }
            bindingId.clear();
        }
        ImGui::EndDisabled();
        for (const auto& [id, spec] : registry.actions)
        {
            const auto source = spec.source == runtime::ActionSource::Standard ? "ToyKit" :
                                spec.source == runtime::ActionSource::Native ? "C++" : "Character";
            if (!ImGui::TreeNode(id.c_str(), "%s  /  %s  [%s]", id.c_str(), spec.preset.c_str(), source))
            {
                continue;
            }
            ImGui::TextWrapped("%s", spec.description.c_str());
            if (const auto it = users.find(id); it != users.end())
            {
                for (const auto& state : it->second)
                {
                    ImGui::BulletText("%s", state.c_str());
                }
            }
            auto row = std::ranges::find(c.actions, id, ActionId);
            const bool standardDodge = id == "ToyKit.Dodge";
            const bool standardGuard = id == "ToyKit.Guard";
            if (standardGuard && row == c.actions.end() && ImGui::Button(Label("Customize guard")))
            {
                c.AddAction<GuardDesc>();
                row = std::prev(c.actions.end());
            }
            if (standardDodge && row == c.actions.end() && ImGui::Button(Label("Customize dodge")))
            {
                c.AddAction<DodgeDesc>();
                row = std::prev(c.actions.end());
            }
            if (row != c.actions.end())
            {
                if (auto* heal = std::get_if<CombatHealDesc>(&*row))
                {
                    SelectMotion(heal->motion, motionKeys);
                    ImGui::InputText(Label("Description"), &heal->description);
                    const char* targets[]{Tr("Self"), Tr("Ally"), Tr("Area")};
                    int index = static_cast<int>(heal->target);
                    if (ImGui::Combo(Label("Heal target"), &index, targets, 3))
                    {
                        heal->target = static_cast<CombatHealDesc::Target>(index);
                    }
                    if (heal->target != CombatHealDesc::Target::Self)
                    {
                        ImGui::DragFloat(Label("Area radius"), &heal->range, .1f, .01f, FLT_MAX, "%.2f", clamp);
                        ImGui::DragFloat(Label("Height tolerance"), &heal->height, .1f, 0.f, FLT_MAX, "%.2f", clamp);
                    }
                    ImGui::SliderFloat(Label("Activation progress"), &heal->activation, 0.f, .999f);
                    gear::EditGameplayEffects(heal->effects);
                    if (ImGui::BeginCombo(Label("Resource"), heal->resource.c_str()))
                    {
                        if (ImGui::Selectable(Tr("None"), heal->resource.empty()))
                        {
                            heal->resource.clear();
                            heal->cost = heal->cooldown = 0.f;
                        }
                        for (const auto& [key, resource] : c.resources)
                        {
                            if (ImGui::Selectable(key.c_str(), key == heal->resource))
                            {
                                heal->resource = key;
                                heal->cost = std::min(heal->cost, resource.maximum);
                            }
                        }
                        ImGui::EndCombo();
                    }
                    if (!heal->resource.empty())
                    {
                        ImGui::DragFloat(Label("Cost"), &heal->cost, 1.f, 0, FLT_MAX, "%.2f", clamp);
                        ImGui::DragFloat(Label("Cooldown (s)"), &heal->cooldown, .1f, 0, FLT_MAX, "%.2f", clamp);
                    }
                }
                if (auto* area = std::get_if<AreaAttackDesc>(&*row))
                {
                    SelectMotion(area->motion, motionKeys);
                    ImGui::InputText(Label("Description"), &area->description);
                    ImGui::Checkbox(Label("Center on target"), &area->atTarget);
                    ImGui::DragFloat(Label("Area radius"), &area->radius, .1f, .01f, FLT_MAX, "%.2f", clamp);
                    ImGui::DragFloat(Label("Height tolerance"), &area->height, .1f, 0.f, FLT_MAX, "%.2f", clamp);
                    ImGui::SliderFloat(Label("Activation progress"), &area->activation, 0.f, .999f);
                    ImGui::DragInt(Label("Damage"), &area->damage, 1.f, 1, INT_MAX, "%d", clamp);
                }
                if (auto* effect = std::get_if<ApplyEffectDesc>(&*row))
                {
                    ImGui::InputText(Label("Effect ID"), &effect->effect);
                    ImGui::InputText(Label("Description"), &effect->description);
                }
                if (auto* cast = std::get_if<CastDesc>(&*row))
                {
                    EditCast(*cast, c, registry, paths);
                }
                if (auto* guard = std::get_if<GuardDesc>(&*row))
                {
                    ImGui::DragFloat(Label("Guard angle"), &guard->angleDeg, 1.f, .1f, 360.f, "%.1f", clamp);
                    ImGui::SliderFloat(Label("Damage reduction"), &guard->reduction, .001f, 1.f, "%.3f", clamp);
                    ImGui::DragFloat(Label("Guard startup (s)"), &guard->startup, .01f, 0.f, FLT_MAX, "%.2f", clamp);
                    EditActionMotion(guard->motion, c);
                }
                if (auto* dodge = std::get_if<DodgeDesc>(&*row))
                {
                    EditDodge(*dodge, c);
                }
                if (const auto* skill = std::get_if<SkillDesc>(&*row))
                {
                    ImGui::TextDisabled("%s", skill->motion.empty() ? "attack" : skill->motion.c_str());
                }
                if (spec.preset == "PlayMotion" && !motionKeys.empty())
                {
                    bool fixed = std::holds_alternative<PlayMotionDesc>(*row);
                    if (ImGui::Checkbox(Label("Fixed motion"), &fixed))
                    {
                        if (fixed)
                        {
                            *row = PlayMotionDesc{id, motionKeys.front()};
                        }
                        else
                        {
                            *row = PresetActionDesc{id, "PlayMotion"};
                        }
                    }
                }
                if (auto* play = std::get_if<PlayMotionDesc>(&*row))
                {
                    SelectMotion(play->motion, motionKeys);
                    ImGui::InputText(Label("Description"), &play->description);
                    if (c.combat && (c.role == CharacterRole::Enemy || c.role == CharacterRole::Companion))
                    {
                        bool targeted = std::holds_alternative<TargetedMotion>(play->mode);
                        if (ImGui::Checkbox(Label("Targeted attack without hitbox"), &targeted))
                        {
                            if (targeted)
                            {
                                play->mode = TargetedMotion{};
                            }
                            else
                            {
                                play->mode = MotionPlayback{};
                            }
                        }
                    }
                    if (auto* normal = std::get_if<MotionPlayback>(&play->mode))
                    {
                        ImGui::Checkbox(Label("Loop"), &normal->loop);
                        ImGui::DragFloat(Label("Motion blend in (s)"), &normal->blendIn, .01f, 0.f, FLT_MAX, "%.2f", clamp);
                        ImGui::DragFloat(Label("Motion blend out (s)"), &normal->blendOut, .01f, 0.f, FLT_MAX, "%.2f", clamp);
                    }
                }
                if (auto* leap = std::get_if<LeapAttackDesc>(&*row))
                {
                    ImGui::TextDisabled("%s", Tr("Hit windows"));
                    SelectMotion(leap->motion, choices);
                    ImGui::InputText(Label("Description"), &leap->description);
                    ImGui::DragFloat(Label("Leap start range (m)"), &leap->startRange, .05f, .01f, FLT_MAX, "%.2f", clamp);
                    EditApproach(leap->approach);
                }
                if (auto* melee = std::get_if<WindowMeleeDesc>(&*row))
                {
                    ImGui::TextDisabled("%s", Tr("Hit windows"));
                    SelectMotion(melee->motion, choices);
                    ImGui::InputText(Label("Description"), &melee->description);
                    bool stepping = melee->approach.has_value();
                    if (ImGui::Checkbox(Label("Melee approach"), &stepping))
                    {
                        if (stepping)
                        {
                            melee->approach.emplace();
                        }
                        else
                        {
                            melee->approach.reset();
                        }
                    }
                    if (auto& step = melee->approach)
                    {
                        EditApproach(*step);
                        ImGui::TextWrapped("%s", Tr("Attack start range is set by the state."));
                    }
                }
                ImGui::BeginDisabled(!valid || bindingId.empty() || std::holds_alternative<ProjectileAttackDesc>(*row));
                if (ImGui::Button(Label("Duplicate")))
                {
                    auto copy = *row;
                    std::visit([&](auto& item) { item.id = bindingId; }, copy);
                    c.actions.push_back(std::move(copy));
                    bindingId.clear();
                    ImGui::EndDisabled();
                    ImGui::TreePop();
                    break;
                }
                ImGui::EndDisabled();
                ImGui::BeginDisabled(!standardDodge && !standardGuard && users.contains(id));
                if (gear::editor::DangerButton(standardGuard ? Label("Restore default guard") : standardDodge ? Label("Restore default dodge") : Label("Remove"), {}, true))
                {
                    c.actions.erase(row);
                }
                ImGui::EndDisabled();
            }
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    void Draw(CharacterDesc& c, const toy::kit::runtime::CharacterRegistry& registry,
              const toy::kit::DefinitionPaths& paths)
    {
        using namespace toy::kit;
        ImGui::PushID("Skills");
        ImGui::SeparatorText(Tr("Resources"));
        ImGui::TextWrapped("%s", Tr("Actions using the same resource share its cooldown."));
        for (auto& [id, r] : c.resources)
        {
            ImGui::PushID(id.c_str());
            ImGui::TextUnformatted(id.c_str());
            ImGui::DragFloat(Label("Maximum"), &r.maximum, 1, .01f, FLT_MAX, "%.2f", clamp);
            ImGui::DragFloat(Label("Regen per second"), &r.regenPerSecond, .1f, 0, FLT_MAX, "%.2f", clamp);
            ImGui::BeginDisabled(std::ranges::any_of(c.ActionsOf<CombatHealDesc>(), [&](const auto& a) { return a.resource == id; }) ||
                                 std::ranges::any_of(c.ActionsOf<SkillDesc>(), [&](const auto& a) { return a.resource == id; }));
            const bool remove = gear::editor::DangerButton(Label("Remove"), {}, true);
            ImGui::EndDisabled();
            ImGui::PopID();
            if (remove)
            {
                c.resources.erase(id);
                break;
            }
        }
        ImGui::InputTextWithHint(Label("Resource ID"), "MP", &resource);
        ImGui::BeginDisabled(!ValidId(resource) || c.resources.contains(resource));
        if (ImGui::Button(Label("Add resource")))
        {
            c.resources.try_emplace(resource);
            resource.clear();
        }
        ImGui::EndDisabled();
        if (c.role != CharacterRole::Player)
        {
            ImGui::PopID();
            return;
        }
        ImGui::SeparatorText(Tr("Player actions"));
        const char* types[] = {Tr("Melee"), Tr("Heal"), Tr("Fire projectile")};
        for (auto it = c.actions.begin(); it != c.actions.end(); ++it)
        {
            auto* skill = std::get_if<SkillDesc>(&*it);
            if (!skill || !ImGui::TreeNode(skill->id.c_str(), "%s  (%s)", skill->id.c_str(), types[int(skill->type)]))
            {
                continue;
            }
            Skill(*skill, c, paths);
            ImGui::TreePop();
        }
        ImGui::Combo(Label("Action type"), &type, types, 3);
        ImGui::InputTextWithHint(Label("Action ID"), "Game.HighHeal", &action);
        const auto kind = static_cast<SkillType>(type);
        const bool melee = kind == SkillType::Melee;
        const bool reserved = action == "ToyKit.Melee" && melee;
        const bool fire = action == "ToyKit.FireProjectile" && kind == SkillType::FireProjectile;
        ImGui::BeginDisabled(!character::ValidSkillId(action) || (melee ? !c.combat : c.resources.empty()) ||
            (action.starts_with("ToyKit.") && !reserved && !fire) ||
            (!reserved && registry.actions.contains(action)) ||
            std::ranges::any_of(c.actions, [&](const auto& a) { return ActionId(a) == action; }));
        if (ImGui::Button(Label("Add action")))
        {
            auto& a = c.AddAction<SkillDesc>();
            a.type = kind;
            a.id = action;
            a.name = action;
            if (!melee)
            {
                a.category = SkillCategory::Magic;
            }
            if (kind == SkillType::Heal)
            {
                a.effects.push_back(toy::kit::effect::Definitions().front().Create());
            }
            if (!melee)
            {
                a.resource = c.resources.begin()->first;
            }
            action.clear();
        }
        ImGui::EndDisabled();
        ImGui::PopID();
    }
};
} // namespace character_designer::parameters
