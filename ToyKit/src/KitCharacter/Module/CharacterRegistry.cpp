#include "KitCharacter/Definition/CharacterFile.h"
#include "../Actions/RegisterActions.h"
#include "KitCharacter/Module/CharacterRegistry.h"
#include "KitCharacter/Behavior/StateMachinePresets.h"
#include <algorithm>
#include <sstream>
#include "Input/InputSystem.h"

namespace toy::kit::runtime {
namespace {
struct ProjectModules
{
    void (*load)(){};
    bool loading{};
    std::vector<CharacterRegistry::Module> modules;
};

auto& Projects()
{
    static std::map<std::string, ProjectModules> projects;
    return projects;
}

bool InstallModules(const std::string& game, CharacterRegistry& registry)
{
    const auto it = Projects().find(game);
    if (it == Projects().end())
    {
        return false;
    }
    auto& project = it->second;
    if (project.loading)
    {
        throw std::logic_error("Recursive character registration: " + game);
    }
    if (project.modules.empty() && project.load)
    {
        // Designer がゲームより先に開く場合。失敗したコンストラクタの途中結果は残さない。
        project.loading = true;
        try
        {
            project.load();
        }
        catch (...)
        {
            project.modules.clear();
            project.loading = false;
            throw;
        }
        project.loading = false;
        project.load = nullptr;
    }
    // モジュールのないゲームは標準機能と生成済み一覧だけで編集できる。
    if (project.modules.empty())
    {
        return false;
    }
    for (auto install : project.modules)
    {
        install(registry);
    }
    return true;
}

}

CharacterRegistry::BehaviorSpec& CharacterRegistry::RegisterDefinition(const std::string& id, BehaviorSpec spec)
{
    if (id.empty() || behaviors.contains(id))
    {
        throw std::invalid_argument("Invalid or duplicate Behavior " + id);
    }
    for (const auto& [name, slot] : spec.actionSlots)
    {
        if (name.empty() || !slot.Valid())
        {
            throw std::invalid_argument(id + ": invalid Action slot " + name);
        }
    }
    return behaviors.emplace(id, std::move(spec)).first->second;
}

void CharacterRegistry::RegisterStandard(ActionSpec spec)
{
    spec.preset = spec.id;
    spec.id = "ToyKit." + spec.preset;
    spec.source = ActionSource::Standard;
    RegisterAction(std::move(spec));
}

void CharacterRegistry::RegisterBinding(const std::string& id, const std::string& preset)
{
    const auto source = presets.find(preset);
    if (source == presets.end())
    {
        throw std::invalid_argument("Unavailable Action preset " + preset + " for " + id);
    }
    auto spec = actions.at(source->second);
    if (spec.source == ActionSource::Character && preset != "Melee")
    {
        throw std::invalid_argument("Explicit settings required for " + preset);
    }
    spec.id = id;
    spec.source = ActionSource::Character;
    RegisterAction(std::move(spec));
}

void CharacterRegistry::RegisterAction(ActionSpec spec)
{
    if (spec.preset.empty())
    {
        spec.preset = spec.id;
    }
    if (spec.requiresInput)
    {
        spec.argument = ActionArgument::Input;
    }
    else if (spec.walkOffset || spec.preset == "Strafe" || spec.preset == "FollowLeader" ||
             spec.preset == "RunToTarget" || spec.preset == "AdjustDistance" || spec.preset == "Glide")
    {
        spec.argument = ActionArgument::Offset;
    }
    const auto preset = spec.preset;
    const bool definition = spec.source != ActionSource::Character;
    if (definition && presets.contains(preset))
    {
        throw std::invalid_argument("Duplicate Action preset " + preset);
    }
    const auto id = spec.id;
    if (id.find('.') == std::string::npos || id.starts_with('.') || id.ends_with('.') ||
        spec.description.empty() || (!spec.Executable() && !spec.catalogOngoing && spec.service.empty()) ||
        (spec.Ongoing() && (spec.handler || !spec.service.empty())) ||
        spec.policy.channels.contains("") || !std::isfinite(spec.policy.duration) || spec.policy.duration < 0 ||
        !actions.emplace(id, std::move(spec)).second)
    {
        throw std::invalid_argument("Invalid or duplicate Action " + id);
    }
    if (definition || id == "ToyKit." + preset)
    {
        presets.emplace(preset, id);
    }
}

// 役割に応じて標準のアクションと遷移条件を登録し、グラフから ID で参照できるようにする。
void CharacterRegistry::Standard(const CharacterDesc& data)
{
    if (standardInstalled)
    {
        return;
    }
    standardInstalled = true;
    RegisterCommonActions(*this, data);
    if (data.role == CharacterRole::Enemy || data.role == CharacterRole::Companion)
    {
        CombatActions(data);
    }
    if (data.role == CharacterRole::Player)
    {
        RegisterPlayerActions(*this, data);
        conditions.emplace("ToyKit.TargetLocked", PlayerStateMachine::TargetLocked);
        conditions.emplace("ToyKit.TargetReleased", PlayerStateMachine::TargetReleased);
        // プレイヤーの入力を移動やジャンプなどの標準アクション要求に変換する。
        struct PlayerControl final : Behavior
        {
            void Input(BehaviorContext& ctx, const InputState& input) override
            {
                ctx.Request("ToyKit.Move", &input);
                // 既定では South がジャンプとキャンセルを兼ねる。ロック中は解除を優先する。
                if (input.Pressed(InputAction::Cancel) && ctx.body.IsTargetLocked())
                {
                    ctx.Request("ToyKit.ReleaseTarget");
                    return;
                }
                if (input.Pressed(Button::South))
                {
                    ctx.Request("ToyKit.Jump");
                }
                if (input.Pressed(Button::L2))
                {
                    ctx.Request("ToyKit.LockTarget");
                }
                else if (input.Pressed(Button::L1) || input.Pressed(Button::R1))
                {
                    ctx.Request("ToyKit.SelectTarget", &input);
                }
            }
        };
        BehaviorSpec control{{"ToyKit.Move", "ToyKit.Jump", "ToyKit.SelectTarget", "ToyKit.LockTarget", "ToyKit.ReleaseTarget"},
                             [](const auto&) { return std::make_unique<PlayerControl>(); }};
        control.preset = true;
        RegisterDefinition("ToyKit.PlayerControl", std::move(control));
    }
    conditions.emplace("ToyKit.Defeated", [](const Observation& o) { return o.body.IsDefeated(); });
    conditions.emplace("ToyKit.Dialogue", [](const Observation& o) { return o.dialogue; });
    conditions.emplace("ToyKit.DialogueEnded", [](const Observation& o) { return !o.dialogue; });
    RegisterDefinition("ToyKit.Inactive", BehaviorSpec{{}, [](const auto&) { return std::make_unique<Behavior>(); }});
    conditions.emplace("ToyKit.AfterDelay", [](const Observation& info) { return info.elapsed >= info.delay; });
    RegisterBindings(data);
    // 待機状態への入場時と、中断していた待機状態への復帰時に Idle を要求する。
    struct IdleBehavior final : Behavior
    {
        void Lifecycle(BehaviorContext& ctx, Phase phase) override
        {
            if (phase == Phase::Enter || phase == Phase::Resume)
            {
                ctx.Request("ToyKit.Idle");
            }
        }
    };
    RegisterDefinition("ToyKit.Idle", CharacterRegistry::BehaviorSpec{{"ToyKit.Idle"}, [](const auto&) {
        return std::make_unique<IdleBehavior>();
    }, {}, {{"delay", 3.f}}});
    for (const auto* id : {"ToyKit.Idle", "ToyKit.Inactive"})
    {
        behaviors.at(id).preset = true;
    }
}

bool CharacterRegistry::Link(const std::string& game, void (*load)())
{
    auto& project = Projects()[game];
    if (project.load && project.load != load)
    {
        throw std::logic_error("Duplicate project: " + game);
    }
    project.load = load;
    return true;
}

void CharacterRegistry::AddModule(const std::string& game, Module module)
{
    auto& modules = Projects()[game].modules;
    if (std::find(modules.begin(), modules.end(), module) != modules.end())
    {
        return;
    }
    modules.push_back(module);
}

bool CharacterRegistry::RegisterProject(const std::string& game, const CharacterDesc& data)
{
    const bool linked = InstallModules(game, *this);
    Standard(data);
    return linked;
}

std::string CharacterRegistry::GraphId(const CharacterDesc& data) const
{
    if (const auto it = assignments.find(data.id); it != assignments.end())
    {
        return it->second;
    }
    if (!character::ValidId(data.stateGraph))
    {
        throw std::invalid_argument(data.id + ": State Machine が未設定です。C++ の AssignTo と Character の設定を確認してください。");
    }
    return data.stateGraph;
}

const std::map<std::string, CharacterRegistry::BehaviorSpec>& CharacterRegistry::StandardSchemas()
{
    static const auto schemas = [] {
        std::map<std::string, BehaviorSpec> result;
        auto& battle = result["ToyKit.Battle"];
        battle.parameterSchema = "ToyKit.Battle";
        const character::CombatPersonality style;
        for (const auto& p : character::CombatParameters)
        {
            battle.defaults[p.key] = style.*p.member;
            battle.fields[p.key] = {p.label, "", p.min, p.max, .01f};
        }
        battle.defaults["disengageDistance"] = character::StateTuning{}.disengageDistance;
        battle.fields["disengageDistance"] = {"戦闘終了距離", "m", 1, 100, .1f};
        battle.defaults["approachOnAttack"] = style.approachOnAttack;
        battle.fields["approachOnAttack"] = {"攻撃時に踏み込む", "", 0, 1, 1};
        battle.defaults["maxApproach"] = style.maxApproach;
        battle.fields["maxApproach"] = {"最大踏み込み距離", "m", 0, 20, .1f};
        auto& flee = result["ToyKit.Flee"];
        flee.parameterSchema = "ToyKit.Flee";
        const character::FleeSettings defaults;
        for (const auto& p : character::FleeParameters)
        {
            flee.defaults[p.key] = defaults.*p.member;
            flee.fields[p.key] = {p.label, "", p.min, p.max, .01f};
        }
        return result;
    }();
    return schemas;
}

const CharacterRegistry::BehaviorSpec& CharacterRegistry::StateParameters(const character::StateDefinition& row) const
{
    if (row.parameterSchema.empty())
    {
        return behaviors.at(row.behavior);
    }
    if (auto it = StandardSchemas().find(row.parameterSchema); it != StandardSchemas().end())
    {
        return it->second;
    }
    const auto it = behaviors.find(row.parameterSchema);
    if (it == behaviors.end() || !it->second.preset || it->second.defaults.empty())
    {
        throw std::invalid_argument(row.id + "：不明なステートパラメーター定義 " + row.parameterSchema);
    }
    return it->second;
}

character::BehaviorArgs CharacterRegistry::ResolveParameters(const character::StateDefinition& row) const
{
    const auto& schema = StateParameters(row);
    auto args = schema.Resolve(row.parameters);
    // Behavior-specific fallbacks must not overwrite the state's values.
    if (row.behavior != row.parameterSchema && !row.parameterSchema.empty())
    {
        const auto& defaults = behaviors.at(row.behavior).defaults;
        args.insert(defaults.begin(), defaults.end());
    }
    return args;
}

bool CharacterRegistry::BehaviorSpec::UsesLeaderDistances() const
{
    return parameterSchema == "ToyKit.Preset.FollowLeader" || parameterSchema == "ToyKit.Preset.AerialFollow";
}

character::StateTuning CharacterRegistry::BehaviorSpec::ResolveTuning(
    const character::BehaviorArgs& args, float detectionDistance) const
{
    character::StateTuning tuning;
    tuning.disengageDistance = detectionDistance;
    if (parameterSchema == "ToyKit.Battle")
    {
        for (const auto& p : character::CombatParameters)
        {
            tuning.combat.*p.member = args.at(p.key);
        }
        tuning.combat.approachOnAttack = args.at("approachOnAttack") != 0;
        tuning.combat.maxApproach = args.at("maxApproach");
        tuning.disengageDistance = args.at("disengageDistance");
    }
    else if (parameterSchema == "ToyKit.ExitStage")
    {
        for (const auto& p : character::ExitStageParameters)
        {
            tuning.exitStage.*p.member = args.at(p.key);
        }
    }
    else if (parameterSchema == "ToyKit.Flee" || parameterSchema == "ToyKit.Preset.TimedFlee" ||
        parameterSchema == "ToyKit.Preset.ThreatenAndFlee" || parameterSchema == "ToyKit.Preset.WanderAndFlee")
    {
        tuning.fleeSpeed = args.at("moveSpeed");
    }
    else if (UsesLeaderDistances())
    {
        tuning.followSpeed = args.at("followSpeed");
    }
    return tuning;
}

character::BehaviorArgs CharacterRegistry::BehaviorSpec::Resolve(const character::BehaviorArgs& overrides) const
{
    auto args = defaults;
    for (const auto& [key, value] : overrides)
    {
        args[key] = value;
    }
    return args;
}

std::optional<CharacterRegistry::BehaviorSpec::Issue>
CharacterRegistry::BehaviorSpec::ParameterIssue(const character::BehaviorArgs& overrides) const
{
    for (const auto& [key, value] : overrides)
    {
        if (!defaults.contains(key))
        {
            return Issue{key, "未定義のパラメーター " + key};
        }
        if (!std::isfinite(value) || value < 0)
        {
            return Issue{key, key + " は 0 以上の数値にしてください。"};
        }
        if (auto it = fields.find(key); it != fields.end())
        {
            const auto& f = it->second;
            if (value < f.min || value > f.max)
            {
                std::ostringstream text;
                text << f.label << " は " << f.min << "〜" << f.max << " " << f.unit << " の範囲で設定してください。";
                return Issue{key, text.str()};
            }
        }
    }
    if (parameterSchema == "ToyKit.Flee" || parameterSchema == "ToyKit.Preset.TimedFlee" ||
        parameterSchema == "ToyKit.Preset.ThreatenAndFlee" || parameterSchema == "ToyKit.Preset.WanderAndFlee")
    {
        const auto args = Resolve(overrides);
        if (args.at("fleeDurationMin") > args.at("fleeDurationMax"))
        {
            return Issue{"fleeDurationMin", "逃走時間の下限は上限以下にしてください。"};
        }
        if (args.at("observeDurationMin") > args.at("observeDurationMax"))
        {
            return Issue{"observeDurationMin", "観察時間の下限は上限以下にしてください。"};
        }
    }
    if (parameterSchema == "ToyKit.Battle" && overrides.contains("approachOnAttack") &&
        overrides.at("approachOnAttack") != 0 && overrides.at("approachOnAttack") != 1)
    {
        return Issue{"approachOnAttack", "踏み込みは 0 または 1 を指定してください。"};
    }
    // プリセットをゲーム側へ複製した後も、State の上書きと既定値を合わせて判定する。
    const auto checkDistances = [&](const char* nearKey, const char* farKey) -> std::optional<Issue>
    {
        const auto args = Resolve(overrides);
        if (!args.contains(nearKey) || !args.contains(farKey))
        {
            return Issue{nearKey, "距離パラメーターが不足しています。"};
        }
        if (args.at(nearKey) >= args.at(farKey))
        {
            return Issue{nearKey, std::string(nearKey) + " は " + farKey + " より小さくしてください。"};
        }
        return {};
    };
    for (const auto* key : {"combo", "keepRange"})
    {
        if (defaults.contains(key) && overrides.contains(key) && overrides.at(key) != 0 && overrides.at(key) != 1 &&
            (parameterSchema == "ToyKit.Preset.RangedAndMelee" || parameterSchema == "ToyKit.Preset.RushAndMelee"))
        {
            return Issue{key, std::string(key) + " は 0 または 1 を指定してください。"};
        }
    }
    if (parameterSchema == "ToyKit.Preset.RangedAndMelee")
    {
        for (const auto* key : {"closeResponse", "repositionMode"})
        {
            if (overrides.contains(key) && std::floor(overrides.at(key)) != overrides.at(key))
            {
                return Issue{key, "整数で指定してください。"};
            }
        }
        if (auto issue = checkDistances("shotNear", "shotFar"))
        {
            return issue;
        }
    }
    if (parameterSchema == "ToyKit.Preset.Follow")
    {
        for (const auto* key : {"startDistance", "resumeDistance"})
        {
            if (auto issue = checkDistances("stopDistance", key))
            {
                return issue;
            }
            if (auto issue = checkDistances(key, "catchUpDistance"))
            {
                return issue;
            }
        }
    }
    if (parameterSchema == "ToyKit.Preset.Chase" || parameterSchema == "ToyKit.Preset.Guard")
    {
        if (auto issue = checkDistances("stopDistance", "loseDistance"))
        {
            return issue;
        }
        if (parameterSchema == "ToyKit.Preset.Guard")
        {
            return checkDistances("stopDistance", "guardRadius");
        }
    }
    if (parameterSchema == "ToyKit.Preset.TimedFlee")
    {
        if (auto issue = checkDistances("stopRange", "resumeFleeDistance"))
        {
            return issue;
        }
        return checkDistances("resumeFleeDistance", "loseDistance");
    }
    if (parameterSchema == "ToyKit.Preset.Friendly")
    {
        return checkDistances("greetDistance", "noticeDistance");
    }
    if (parameterSchema == "ToyKit.Preset.Timid")
    {
        return checkDistances("noticeDistance", "safeDistance");
    }
    if (parameterSchema == "ToyKit.Preset.Territorial")
    {
        return checkDistances("stopDistance", "guardRadius");
    }
    if (parameterSchema == "ToyKit.Preset.Flee")
    {
        return checkDistances("escapeDistance", "safeDistance");
    }
    if (parameterSchema == "ToyKit.Preset.Shy")
    {
        return checkDistances("escapeDistance", "followDistance");
    }
    if (parameterSchema == "ToyKit.Preset.Curious")
    {
        return checkDistances("stopDistance", "noticeDistance");
    }
    if (parameterSchema == "ToyKit.Preset.KeepDistance")
    {
        return checkDistances("minDistance", "maxDistance");
    }
    if (UsesLeaderDistances())
    {
        const auto args = Resolve(overrides);
        for (const auto* key : {"followSpeed", "followDistance", "stopDistance", "returnDistance", "maxLeaderDistance"})
        {
            if (!args.contains(key))
            {
                return Issue{key, std::string("追従パラメーターがありません。") + key};
            }
        }
        if (args.at("stopDistance") >= args.at("followDistance"))
        {
            return Issue{"stopDistance", "停止距離を追従開始距離より小さくしてください。"};
        }
        if (args.at("followDistance") > args.at("returnDistance"))
        {
            std::ostringstream text;
            text << "合流距離を追従開始距離（" << args.at("followDistance") << " m）以上にしてください。";
            return Issue{"returnDistance", text.str()};
        }
        if (args.at("returnDistance") >= args.at("maxLeaderDistance") || args.at("maxLeaderDistance") > 100.f)
        {
            return Issue{"maxLeaderDistance", "離脱距離を合流距離より大きく、100 m 以下にしてください。"};
        }
    }
    if (parameterSchema == "ToyKit.Preset.DodgeAndCounter" && overrides.contains("dodgeDirection") &&
        std::floor(overrides.at("dodgeDirection")) != overrides.at("dodgeDirection"))
    {
        return Issue{"dodgeDirection", "回避方向は整数で指定してください。"};
    }
    if (parameterSchema == "ToyKit.Preset.PhasedMelee" ||
        parameterSchema == "ToyKit.Preset.Caster" || parameterSchema == "ToyKit.Preset.StrafeAndAttack")
    {
        for (const auto& [key, value] : overrides)
        {
            if (fields.contains(key) && fields.at(key).step == 1 && std::floor(value) != value)
            {
                return Issue{key, "整数で指定してください。"};
            }
        }
    }
    if (parameterSchema == "ToyKit.Preset.ThreatenAndFlee")
    {
        if (auto issue = checkDistances("threatenRange", "rearmRange"))
        {
            return issue;
        }
        if (auto issue = checkDistances("stopRange", "resumeFleeDistance"))
        {
            return issue;
        }
        if (auto issue = checkDistances("resumeFleeDistance", "loseDistance"))
        {
            return issue;
        }
    }
    if (parameterSchema == "ToyKit.Preset.IdleVariation" || parameterSchema == "ToyKit.Preset.ThreatenAndFlee")
    {
        const auto values = Resolve(overrides);
        if (values.at("waitMin") > values.at("waitMax"))
        {
            return Issue{"waitMax", "待機時間の上限を下限以上にしてください。"};
        }
        for (const auto* key : {"selectionMode", "randomFirst", "avoidRepeat", "watchTarget"})
        {
            if (values.contains(key) && std::floor(values.at(key)) != values.at(key))
            {
                return Issue{key, "整数で指定してください。"};
            }
        }
    }
    if (parameterSchema == "ToyKit.Preset.WanderAndFlee")
    {
        if (auto issue = checkDistances("stopRange", "resumeFleeDistance"))
        {
            return issue;
        }
        if (auto issue = checkDistances("resumeFleeDistance", "safeDistance"))
        {
            return issue;
        }
        if (auto issue = checkDistances("safeDistance", "loseDistance"))
        {
            return issue;
        }
        const auto values = Resolve(overrides);
        if (values.at("alertMin") > values.at("alertMax"))
        {
            return Issue{"alertMax", "警戒時間の上限を下限以上にしてください。"};
        }
    }
    if (parameterSchema == "ToyKit.Preset.Wander" || parameterSchema == "ToyKit.Preset.WanderAndFlee")
    {
        const auto args = Resolve(overrides);
        for (const auto* key : {"waitMin", "waitMax", "walkMin", "walkMax"})
        {
            if (!args.contains(key))
            {
                return Issue{key, std::string("徘徊パラメーターがありません。") + key};
            }
        }
        if (args.at("waitMin") > args.at("waitMax"))
        {
            return Issue{"waitMax", "待機の最長時間を最短時間以上にしてください。"};
        }
        if (args.at("walkMin") > args.at("walkMax"))
        {
            return Issue{"walkMax", "歩行の最長時間を最短時間以上にしてください。"};
        }
    }
    return {};
}

std::vector<std::string> CharacterRegistry::BehaviorSpec::DefaultActionIds() const
{
    auto ids = requiredActions;
    for (const auto& [name, slot] : actionSlots)
    {
        if (!slot.defaultId.empty() && std::ranges::find(ids, slot.defaultId) == ids.end())
        {
            ids.push_back(slot.defaultId);
        }
    }
    return ids;
}

CharacterRegistry::ResolvedActions CharacterRegistry::BehaviorSpec::ResolveActions(
    const character::ActionBindings& overrides) const
{
    ResolvedActions result;
    const auto add = [&](const std::string& id)
    {
        if (std::ranges::find(result.ids, id) == result.ids.end())
        {
            result.ids.push_back(id);
        }
    };
    for (const auto& id : requiredActions)
    {
        add(id);
    }
    for (const auto& [name, id] : overrides)
    {
        if (!actionSlots.contains(name))
        {
            throw std::invalid_argument("Unknown Action slot: " + name);
        }
    }
    for (const auto& [name, slot] : actionSlots)
    {
        const auto it = overrides.find(name);
        const auto& id = it == overrides.end() ? slot.defaultId : it->second;
        if (id.empty())
        {
            if (slot.required)
            {
                throw std::invalid_argument("Missing required Action slot: " + name);
            }
            continue;
        }
        result.slots.emplace(name, id);
        add(id);
    }
    return result;
}

CharacterRegistry::ActionUsers CharacterRegistry::CollectActionUsers(const StateGraph& d) const
{
    ActionUsers result;
    for (const auto& row : d.states)
    {
        const auto it = behaviors.find(row.behavior);
        if (it == behaviors.end())
        {
            continue; // Incomplete drafts are diagnosed by ValidateCharacterGraph.
        }
        for (const auto& id : it->second.ResolveActions(row.actionBindings).ids)
        {
            auto& users = result[id];
            if (users.empty() || users.back() != row.id)
            {
                users.push_back(row.id);
            }
        }
    }
    return result;
}

std::string CharacterRegistry::UnlinkedDependency(const StateGraph& d) const
{
    if (!offline)
    {
        return {};
    }
    const auto reason = [](const std::string& item) {
        return "プレビュー不可  " + item + " の C++ 実装が未リンクです。ゲームをリンクしたビルドで確認してください。";
    };
    for (const auto& row : d.states)
    {
        auto it = behaviors.find(row.behavior);
        if (row.implementation == "C++" && it != behaviors.end() && it->second.catalogOnly)
        {
            return reason(row.id + " / Behavior " + row.behavior);
        }
    }
    for (const auto& rule : d.transitions)
    {
        if (rule.IsEvent())
        {
            continue;
        }
        auto it = conditions.find(rule.name);
        if (it != conditions.end() && !it->second)
        {
            return reason(rule.from + " / Condition " + rule.name);
        }
    }
    // ランタイム構築時に、非アクティブな状態も含めて装備中の全アクションを関連付ける。
    for (const auto& [id, users] : CollectActionUsers(d))
    {
        if (actions.contains(id) && (actions.at(id).catalogOnly ||
            (actions.at(id).source == ActionSource::Character && !actions.at(id).Executable() && actions.at(id).service.empty())))
        {
            return reason("Action " + id);
        }
    }
    return {};
}

// 戦闘中も索敵するため、すべての FollowLeader 状態で再集合のしきい値を共有する。
character::CompanionDesc CharacterRegistry::CompanionDistances(const StateGraph& graph) const
{
    std::optional<character::CompanionDesc> resolved;
    for (const auto& row : graph.states)
    {
        const auto& spec = StateParameters(row);
        if (!spec.UsesLeaderDistances())
        {
            continue;
        }
        const auto args = spec.Resolve(row.parameters);
        character::CompanionDesc f;
        f.followDistance = args.at("followDistance");
        f.stopDistance = args.at("stopDistance");
        f.returnDistance = args.at("returnDistance");
        f.maxLeaderDistance = args.at("maxLeaderDistance");
        if (resolved && (resolved->returnDistance != f.returnDistance || resolved->maxLeaderDistance != f.maxLeaderDistance))
        {
            throw std::invalid_argument(row.id + "：すべての追従ステートで合流・離脱距離を揃えてください。");
        }
        if (!resolved || row.id == graph.initial)
        {
            resolved = f;
        }
    }
    return resolved.value_or(character::CompanionDesc{});
}

CharacterRegistry CharacterRegistry::Catalog(const std::string& game)
{
    auto catalog = TryCatalog(game);
    if (!catalog)
    {
        throw std::invalid_argument("No character modules: " + game);
    }
    return std::move(*catalog);
}

std::optional<CharacterRegistry> CharacterRegistry::TryCatalog(const std::string& game)
{
    if (!Projects().contains(game))
    {
        throw std::invalid_argument("Unknown game: " + game);
    }
    CharacterRegistry catalog;
    if (!InstallModules(game, catalog))
    {
        return std::nullopt;
    }
    CharacterDesc player;
    player.role = CharacterRole::Player;
    catalog.Standard(player);
    player.role = CharacterRole::Companion;
    // カタログには任意の飛行アクションも掲載する。
    player.flight.emplace();
    player.AddAction<RushDesc>();
    player.AddAction<ProjectileAttackDesc>();
    player.motions.takeOff = player.motions.hover = player.motions.glide = player.motions.land = 0;
    catalog.CombatActions(player);
    catalog.RegisterBindings(player);
    return catalog;
}

} // namespace toy::kit::runtime
