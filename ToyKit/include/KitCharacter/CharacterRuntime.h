#pragma once
#include "KitCharacter/Skills/SkillUse.h"
#include "KitCharacter/Asset/CharacterAsset.h"

namespace toy::kit::runtime {

// キャラクターごとに状態遷移、振る舞い、実行中のアクションをまとめて進める。
class CharacterRuntime final : public TypedAgent<Character>
{
public:
    CharacterRuntime(Application* app, CharacterAsset asset, const AgentPlacement& placement,
                     Prefab* target,
                     character::EnemyTargeting targeting = character::EnemyTargeting::Fixed);
    ~CharacterRuntime() override { Stop(); }
    void Update(float dt) override { Advance(dt, true); }
    void Advance(float dt, bool runAgent);
    void ProcessInput(const InputState&) override;
    void Stop() override;
    // 攻撃モーション中など Behavior の Tick が休止中でも、現ステートの要求だけを解除できる。
    bool CancelAction(ActionHandle handle) { return context.Cancel(handle); }
    const ActionController& Actions() const { return controller; }
    Character& GetBody() override { return body; }
    const Character& GetBody() const override { return body; }
    Behavior* GetBehavior() override;
    const Behavior* GetBehavior() const override;
    void ReloadScripts(PreparedBehaviors prepared);
    void SetDialogue(bool playing);
    const std::string& DefinitionId() const { return actorId; }
    void AttachEventBus(const std::shared_ptr<EventBus>& router);
    void SetLeader(Prefab* leader) { context.leader = leader ? leader->GetTargetHandle() : TargetHandle{}; }
    void SetTarget(Prefab* target) { context.target = target ? target->GetTargetHandle() : TargetHandle{}; }
    void Request(Transition t) { pending = std::move(t); }
    const std::string& Reason() const { return reason; }
    // 型が一致する個体固有の状態だけを読み取り専用で公開する。
    template<class T>
    std::shared_ptr<const T> ResidentState() const
    {
        for (const auto& resident : residents)
        {
            if (auto state = std::any_cast<std::shared_ptr<T>>(&resident.state))
            {
                return *state;
            }
        }
        return {};
    }
    // HUD からは作品固有の技や弾の型を意識せず、現在の個体のリソースを参照できる。
    std::weak_ptr<const AbilityResource> Resource(const std::string& id) const
    {
        return body.Resource(id);
    }
    const std::vector<SkillDesc>& Skills() const { return skills; }
    void RequestEffect(const std::string& id, TargetHandle target)
    {
        if (mRequestEffect && !id.empty())
        {
            mRequestEffect(id, target);
        }
    }
    float AttackRange() const { return context.tuning.combat.attackRange; }
    const CharacterStateMachine& Machine() const { return machine; }
private:
    friend SkillUseReport skill_use::UseFromMenu(CharacterRuntime&, const std::string&, Character&);
    std::weak_ptr<AbilityResource> SkillResource(const std::string& id) { return body.mResources.at(id); }
    std::vector<SkillDesc> skills;
    std::function<void(const std::string&, TargetHandle)> mRequestEffect;
    const char* exitReason{"Exit"};
    std::string actorId;
    character::AgentSettings settings;
    struct Binding
    {
        std::vector<std::string> actions;
        character::BehaviorArgs args;
        character::StateTuning tuning{};
        character::ActionBindings slots{};
        std::map<std::string, std::string> signals{};
    };
    std::map<std::string, Binding> bindings;
    void Select(const std::string& id);
    Character body;
    std::vector<CharacterRegistry::Resident> residents;
    void UpdateResidents(float dt);
    void ConfigureCombat(const CharacterDesc& data, character::EnemyTargeting targeting,
                         Prefab* player, character::CompanionDesc distances);
    std::function<void(float)> sense;
    std::shared_ptr<class GroundFollow> mGroundFollow;
    bool mFlyingCompanion{};
    bool regrouping{};
    bool attacked{};
    bool dialogue{};
    ActionController controller;
    BehaviorContext context;
    bool starting{true};
    Connection actorSlot;
    std::vector<SceneSlotDesc> subscriptions;
    std::vector<Connection> sceneSlots;
    void Receive(const Event& event);
    std::weak_ptr<EventBus> sceneEvents;
    struct PendingSignal
    {
        EventEmissionDesc emission;
        EventSource source;
        uint64_t target;
        std::source_location location{};
    };
    std::vector<PendingSignal> initialEvents;
    static void Send(EventBus& bus, PendingSignal signal);
    std::vector<std::string> eventReferences;
    void EmitSignal(EventEmissionDesc emission, std::source_location location);
    RuleBasedAgent agent;
    std::map<std::string, std::unique_ptr<Behavior>> behaviors;
    CharacterStateMachine machine;
    std::optional<Transition> pending;
    std::string reason{"Initial"};
};
} // namespace toy::kit::runtime
