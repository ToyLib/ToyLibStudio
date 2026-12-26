#pragma once
#include "KitProjectile/ProjectileJson.h"
#include "KitCharacter/Actions/FireProjectileAction.h"
#include "KitCharacter/Actions/HealAction.h"
#include "KitCharacter/Actions/MeleeAction.h"
#include "KitCore/Audio.h"
#include "Asset/AssetManager.h"
#include "KitCore/DefinitionPaths.h"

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
    struct SkillProjectile
    {
        ProjectileAsset asset;
        ProjectileParticles particles;
    };
    std::map<std::string, SkillProjectile> assets;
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

    struct CastContext
    {
        using ShotType = Shot;
        PlayerSkills& player;
        SkillDesc skill;
    };
    friend class CastAction<CastContext>;
    friend class HealAction<CastContext>;
    friend class FireProjectileAction<CastContext>;

    void Bind(runtime::CharacterRegistry& registry, const CharacterDesc& data)
    {
        for (const auto& a : data.actions)
        {
            auto& spec = registry.actions.at(a.id);
            if (a.type == SkillType::Melee)
            {
                spec = runtime::MakePlayerMeleeAction(data, a, body, lights,
                    [this](const SkillSound& sound) { Sound(sound); });
                continue;
            }
            if (!assets.contains(a.projectile))
            {
                const DefinitionPaths paths(*app->GetAssetManager());
                auto asset = LoadProjectile(paths, paths.Resolve(DefinitionPaths::Projectile(a.projectile)));
                auto particles = LoadProjectileParticles(paths, asset.desc);
                assets.emplace(a.projectile, SkillProjectile{std::move(asset), std::move(particles)});
            }
            auto context = std::make_shared<CastContext>(CastContext{*this, a});
            spec.create = [context]() -> std::unique_ptr<runtime::ActionInstance> {
                std::unique_ptr<PlayerAttack<CastContext>> action;
                if (context->skill.type == SkillType::Heal) action = std::make_unique<HealAction<CastContext>>();
                else action = std::make_unique<FireProjectileAction<CastContext>>();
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
