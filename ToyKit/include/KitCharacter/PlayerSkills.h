#pragma once
#include "KitCharacter/Health.h"
#include "KitCore/Audio.h"
#include "KitProjectile/FireProjectileAction.h"
#include "KitProjectile/ProjectileEffect.h"
#include "KitProjectile/ProjectileShot.h"
#include "KitProjectile/ProjectileGroup.h"
#include "Asset/AssetManager.h"

namespace toy::kit {

// Shot は標準の攻撃弾から作品独自の実装に差し替えられる。MP、詠唱、生成済みの弾と演出は状態遷移をまたいで保持する。
template<class Shot = ProjectileShot>
class PlayerSkills
{
    struct Pool
    {
        runtime::AbilityResource resource;
        float regen;
    };
    struct Volley
    {
        std::unique_ptr<ProjectileGroup> group;
        float height;
    };
    struct Bullet
    {
        std::unique_ptr<Shot> shot;
        SkillSound hit;
    };
    Application* app;
    Character& body;
    int idle;
    std::map<std::string, Pool> pools;
    std::map<std::string, Cooldown> lights;
    std::map<std::string, ProjectileAsset> assets;
    std::vector<Bullet> shots;
    std::vector<Volley> groups;
    std::vector<std::unique_ptr<ProjectileEffect>> effects;

    void Sound(const SkillSound& sound)
    {
        if (sound.path.empty()) return;
        const auto slash = sound.path.find('/');
        PlaySE(app, sound.path.substr(0, slash), sound.path.substr(slash + 1), {.volume = sound.volume});
    }

    Vector3 Center(float height) const { return body.GetPosition() + Vector3(0, height, 0); }

    void Shoot(const SkillDesc& a, Vector3 origin, Vector3 direction, const ColliderComponent* target)
    {
        const auto& flight = assets.at(a.projectile);
        IntParameters overrides;
        if (a.damage) overrides.SetInt("damage", *a.damage);
        const auto info = Shot::MakeCreateInfo(*app, flight.desc, body, overrides);
        auto spawn = [&](Vector3 position) -> Shot& {
            auto shot = std::make_unique<Shot>(app, position, direction, target, body, flight, info);
            if constexpr (std::is_same_v<Shot, ProjectileShot>)
            {
                if (!a.hit.path.empty()) shot->OverrideSound(a.hit.path, a.hit.volume);
                shots.push_back({std::move(shot), {}});
            }
            else shots.push_back({std::move(shot), a.hit});
            return *shots.back().shot;
        };
        if (!flight.desc.orbit)
        {
            spawn(origin);
            return;
        }
        auto pattern = MakeGroupBehavior(flight);
        auto group = std::make_unique<ProjectileGroup>(pattern);
        for (int i = 0; i < pattern.Count(); ++i)
            group->Attach(i, spawn(Center(a.height) + pattern.Slot(i).offset).Body());
        groups.push_back({std::move(group), a.height});
    }

    // Action ごとに設定を固定し、同じ resource を指定した技だけが待ち時間を共有する。
    struct CastContext
    {
        PlayerSkills& player;
        SkillDesc skill;
    };
    template<class Base>
    class CastAction : public Base
    {
        std::string Id() const final { return this->State().skill.id; }
        runtime::AbilityResource& Resource() const final
        {
            return this->State().player.pools.at(this->State().skill.resource).resource;
        }
        float Cost() const final { return this->State().skill.cost; }
        float CooldownSeconds() const final { return this->State().skill.cooldown; }
        runtime::AttackSpec Motion() const final
        {
            const auto& a = this->State().skill;
            return {a.motion, this->State().player.idle, {a.start, a.end, 0, 0, 1, false},
                    a.requireTarget, a.trail ? AnimFlags::Trail : AnimFlags::None};
        }
    };
    class Heal : public CastAction<MagicAction<CastContext>>
    {
        std::string Description() const override { return "回復"; }
        void OnStarted(Character&) override { this->State().player.Sound(this->State().skill.cast); }
        void OnActivate(Character& actor) override
        {
            auto& [p, a] = this->State();
            health::Heal(actor, a.amount);
            p.effects.push_back(std::make_unique<ProjectileEffect>(*p.app, p.assets.at(a.projectile), actor.GetPosition()));
        }
    };
    class Fire : public CastAction<FireProjectileAction<CastContext>>
    {
        void Cast() override { this->State().player.Sound(this->State().skill.cast); }
        Vector3 Origin(Character& actor) const override
        {
            const auto& [p, a] = this->State();
            return p.Center(a.height) + actor.GetForward() * a.forward;
        }
        void Launch(Character&, Vector3 origin, Vector3 direction, const ColliderComponent* target) override
        {
            auto& [p, a] = this->State();
            p.Shoot(a, origin, direction, target);
        }
    };

    void Bind(runtime::CharacterRegistry& registry, const CharacterDesc& data)
    {
        for (const auto& a : data.actions)
        {
            auto& spec = registry.actions.at(a.id);
            if (a.type == SkillType::Melee)
            {
                runtime::PlayerMeleeOptions sword;
                sword.timing = {a.start, a.end, a.range, a.approach};
                sword.flags = a.trail ? AnimFlags::Trail : AnimFlags::None;
                sword.onStart = [this, sound = a.cast] { Sound(sound); };
                sword.onHit = [this, a] {
                    body.StartHitStop(a.hitStop);
                    if (!a.light.empty() && body.SetLightEnabled(a.light, true))
                        lights[a.light].Start(a.flashSeconds);
                    Sound(a.hit);
                };
                spec = runtime::MakeMeleeAction(data, std::move(sword));
                spec.id = a.id;
                continue;
            }
            if (!assets.contains(a.projectile))
                assets.emplace(a.projectile, LoadProjectile(app->GetAssetManager()->ResolvePath(
                    Mount::KitGear, "Projectiles/" + a.projectile + ".json")));
            auto context = std::make_shared<CastContext>(CastContext{*this, a});
            spec.create = [context]() -> std::unique_ptr<runtime::ActionInstance> {
                std::unique_ptr<PlayerAttack<CastContext>> action;
                if (context->skill.type == SkillType::Heal) action = std::make_unique<Heal>();
                else action = std::make_unique<Fire>();
                action->Bind(*context);
                return action;
            };
        }
    }

public:
    Character& Body() const { return body; }

    PlayerSkills(Application* application, Character& actor, const CharacterDesc& data)
        : app(application), body(actor), idle(data.ResolvePlayerMotions().idle)
    {
        for (const auto& [id, r] : data.resources)
            pools.emplace(id, Pool{{ResourcePool(r.maximum), {}}, r.regenPerSecond});
    }

    static std::shared_ptr<PlayerSkills> Create(Application* app, Character& actor, const CharacterDesc& data)
    {
        if (data.role != CharacterRole::Player || (data.resources.empty() && data.actions.empty())) return {};
        return std::make_shared<PlayerSkills>(app, actor, data);
    }

    static void Install(runtime::CharacterRegistry& registry)
    {
        if (registry.readResource) throw std::invalid_argument("PlayerSkills already installed");
        registry.readResource = Resource;
        runtime::ResidentActions<PlayerSkills>::OnBind(registry, [](auto& bound, const auto& data, auto state) {
            state->Bind(bound, data);
        });
    }

    static std::weak_ptr<const runtime::AbilityResource> Resource(const runtime::CharacterRuntime& player,
                                                                const std::string& id)
    {
        auto state = player.ResidentState<PlayerSkills>();
        if (!state || !state->pools.contains(id)) return {};
        return std::shared_ptr<const runtime::AbilityResource>(state, &state->pools.at(id).resource);
    }

    void Update(float dt)
    {
        for (auto& [id, pool] : pools)
        {
            pool.resource.cooldown.Update(dt);
            if (!body.IsDefeated()) pool.resource.pool.Restore(pool.regen * dt);
        }
        for (auto& [name, timer] : lights)
        {
            timer.Update(dt);
            if (timer.IsReady()) body.SetLightEnabled(name, false);
        }
        std::erase_if(lights, [](const auto& entry) { return entry.second.IsReady(); });
        for (auto& effect : effects) effect->Update(dt, body.GetPosition());
        std::erase_if(effects, [](const auto& e) { return e->IsExpired(); });
        for (auto& v : groups) v.group->Update(dt, Center(v.height));
        std::erase_if(groups, [](const auto& v) { return v.group->Empty(); });
        for (auto& b : shots)
            if (b.shot->Update(dt, body.GetLockedTarget())) Sound(b.hit);
        std::erase_if(shots, [](const auto& b) { return b.shot->IsFinished(); });
    }
};

} // namespace toy::kit
