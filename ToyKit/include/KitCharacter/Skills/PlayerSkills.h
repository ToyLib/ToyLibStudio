#pragma once
#include "KitCharacter/Definition/CharacterFile.h"
#include "KitGameplay/Projectile/ProjectileShots.h"
#include "KitCharacter/Skills/SkillProjectiles.h"
#include "KitCharacter/Actions/Combat/FireProjectileAction.h"
#include "KitCharacter/Actions/Combat/HealAction.h"
#include "KitCharacter/Actions/Combat/MeleeAction.h"
#include "KitCore/Application/Audio.h"
#include <functional>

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
    Application* app;
    Character& body;
    ResolvedMotions mMotions{};
    std::map<std::string, Pool> pools;
    std::map<std::string, Cooldown> lights;
    SkillProjectiles assets;
    ProjectileShots<Shot> shots;
    std::vector<Volley> groups;
    TargetEffects mEffects;
    std::function<SkillSound(const SkillSound&)> mMeleeSoundSelector;

    void Sound(const SkillSound& sound)
    {
        if (sound.path.empty())
        {
            return;
        }
        const auto slash = sound.path.find('/');
        PlaySE(app, sound.path.substr(0, slash), sound.path.substr(slash + 1), {.volume = sound.volume});
    }

    Vector3 Center(float height) const { return body.GetPosition() + Vector3(0, height, 0); }

    struct CastContext
    {
        using ShotType = Shot;
        PlayerSkills& player;
        SkillDesc skill;
        int clip{};
    };
    friend class CastAction<CastContext>;
    friend class HealAction<CastContext>;
    friend class FireProjectileAction<CastContext>;

    void Bind(runtime::CharacterRegistry& registry, const CharacterDesc& data)
    {
        assets = std::move(registry.skillProjectiles.value());
        const auto clips = character::ResolveMotionClips(data);
        for (const auto& a : data.ActionsOf<toy::kit::SkillDesc>())
        {
            auto& spec = registry.actions.at(a.id);
            if (a.type == SkillType::Melee)
            {
                spec.create = runtime::MakePlayerMeleeAction(data, a, body, lights,
                    [this](const SkillSound& sound)
                    {
                        Sound(mMeleeSoundSelector ? mMeleeSoundSelector(sound) : sound);
                    }).create;
                continue;
            }
            auto context = std::make_shared<CastContext>(CastContext{*this, a, clips.at(a.motion)});
            spec.create = [context]() -> std::unique_ptr<runtime::ActionInstance> {
                std::unique_ptr<PlayerAttack<CastContext>> action;
                if (context->skill.type == SkillType::Heal)
                {
                    action = std::make_unique<HealAction<CastContext>>();
                }
                else
                {
                    action = std::make_unique<FireProjectileAction<CastContext>>();
                }
                action->Bind(*context);
                return action;
            };
        }
    }

public:
    // 読み込み済みの技の飛翔体を、攻撃判定や消費を伴わない演出として生成する。
    std::unique_ptr<ProjectileEffect> CreateEffect(const std::string& id, const Vector3& center) const
    {
        const auto it = assets.find(id);
        if (it == assets.end())
        {
            return {};
        }
        const auto& [asset, particles] = it->second;
        return std::make_unique<ProjectileEffect>(*app, asset, particles.flight, center);
    }

    // 近接技の開始・命中時に個体ごとの音を選ぶ。未設定時は技の定義をそのまま使う。
    void SetMeleeSoundSelector(std::function<SkillSound(const SkillSound&)> selector)
    {
        mMeleeSoundSelector = std::move(selector);
    }

    Character& Body() const { return body; }

    PlayerSkills(Application* application, Character& actor, const CharacterDesc& data)
        : app(application), body(actor), mMotions(data.ResolveMotions())
    {
        for (const auto& [id, r] : data.resources)
        {
            pools.emplace(id, Pool{{ResourcePool(r.maximum), {}}, r.regenPerSecond});
        }
    }

    static std::shared_ptr<PlayerSkills> Create(Application* app, Character& actor, const CharacterDesc& data)
    {
        if (data.role != CharacterRole::Player || (data.resources.empty() && data.actions.empty()))
        {
            return {};
        }
        return std::make_shared<PlayerSkills>(app, actor, data);
    }

    static void Install(runtime::CharacterRegistry& registry)
    {
        if (registry.skillProjectiles)
        {
            throw std::invalid_argument("PlayerSkills already installed");
        }
        registry.skillProjectiles.emplace();
        runtime::ResidentActions<PlayerSkills>::OnBind(registry, [](auto& bound, const auto& data, auto state) {
            state->Bind(bound, data);
            bound.requestEffect = [weak = std::weak_ptr(state)](const std::string& id, TargetHandle target)
            {
                if (auto player = weak.lock())
                {
                    player->mEffects.Request(id, target);
                }
            };
            for (auto& [id, pool] : state->pools)
            {
                bound.resources.emplace(id, std::shared_ptr<runtime::AbilityResource>(state, &pool.resource));
            }
        });
    }

    void Update(float dt)
    {
        for (auto& [id, pool] : pools)
        {
            pool.resource.cooldown.Update(dt);
            if (!body.IsDefeated())
            {
                pool.resource.pool.Restore(pool.regen * dt);
            }
        }
        for (auto& [name, timer] : lights)
        {
            timer.Update(dt);
            if (timer.IsReady())
            {
                body.SetLightEnabled(name, false);
            }
        }
        std::erase_if(lights, [](const auto& entry) { return entry.second.IsReady(); });
        mEffects.Update(dt, [this](const auto& id, const auto& center)
        {
            return CreateEffect(id, center);
        });
        for (auto& v : groups)
        {
            v.group->Update(dt, Center(v.height));
        }
        std::erase_if(groups, [](const auto& v) { return v.group->Empty(); });
        shots.Update(dt, body.GetLockedTarget());
    }
};
} // namespace toy::kit
