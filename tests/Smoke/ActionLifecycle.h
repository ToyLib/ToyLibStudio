#pragma once
#include "KitCharacter/CharacterRuntime.h"
#include "TestSupport.h"

namespace action_tests {
using namespace toy::kit;
namespace rt = toy::kit::runtime;
using Status = rt::ActionStatus;

struct Counters
{
    int starts = 0, updates = 0, shots = 0, ends = 0;
};

struct Cast final : rt::ActionInstance
{
    Counters& counts;
    float time = 0;
    explicit Cast(Counters& c) : counts(c) {}
    void Start(Character&, const rt::ActionRequest&) override { ++counts.starts; }
    Status Update(Character&, float dt) override
    {
        ++counts.updates;
        time += dt;
        if (time < .5f)
        {
            return Status::Running;
        }
        ++counts.shots;
        return Status::Completed;
    }
    std::string Finish(Character&, const rt::ActionRun&) noexcept override { ++counts.ends; return {}; }
};

inline rt::ActionSpec Spell(Counters& counts, std::string id = "Test.Cast")
{
    rt::ActionSpec spec{std::move(id), "Test spell", {}};
    spec.policy.channels = {"UpperBody"};
    spec.policy.duration = .5f;
    spec.create = [&counts] { return std::make_unique<Cast>(counts); };
    return spec;
}

inline void Check(toy::Application& app, CharacterDesc npc)
{
    Character body(&app, character::MakeNPCCreateInfo(npc));
    Counters counts;
    rt::CharacterRegistry registry;
    registry.RegisterAction(Spell(counts));
    rt::ActionController actions;
    actions.actions = registry.actions;
    rt::BehaviorContext ctx{body, {}, actions, "Battle"};
    ctx.allowed = {"Test.Cast"};
    const auto first = ctx.Start("Test.Cast");
    CHECK(first.result == rt::ActionResult::Started && first.handle);
    const auto duplicate = ctx.Start("Test.Cast");
    CHECK(duplicate.result == rt::ActionResult::Rejected && !duplicate.handle);
    CHECK(ctx.Inspect(first.handle).status == Status::Running);
    actions.Update(body, 0);
    actions.Update(body, .25f);
    CHECK(counts.starts == 1 && counts.updates == 1 && counts.shots == 0);
    actions.Update(body, .25f);
    actions.Update(body, .25f);
    CHECK(counts.shots == 1 && counts.ends == 1 && actions.Active().empty());
    CHECK(actions.History().back().status == Status::Completed);
    auto second = ctx.Start("Test.Cast");
    CHECK(second.handle && second.handle != first.handle);
    CHECK(!ctx.Cancel(first.handle) && ctx.Inspect(first.handle).status == Status::Completed);
    ctx.owner = "Other";
    CHECK(!ctx.Cancel(second.handle) && ctx.Inspect(second.handle).status == Status::Unknown);
    ctx.owner = "Battle";
    CHECK(ctx.Cancel(second.handle) && !ctx.Cancel(second.handle));
    CHECK(ctx.Inspect(second.handle).reason == "Requested");
    actions.Stop(body, "Stop");
    actions.Stop(body, "Stop");
    CHECK(counts.starts == 2 && counts.ends == 2 && counts.shots == 1);

    auto add = [&](rt::ActionSpec spec) {
        ctx.allowed.push_back(spec.id);
        actions.actions[spec.id] = spec;
    };
    auto stride = Spell(counts, "Test.Stride");
    stride.policy = {{"Movement"}, 1, false};
    add(stride);
    auto slash = Spell(counts, "Test.Slash");
    slash.policy.priority = 1;
    add(slash);
    auto heavy = Spell(counts, "Test.Heavy");
    heavy.policy = {{"Movement", "UpperBody"}, 2};
    add(heavy);
    const auto cast = ctx.Start("Test.Cast").handle;
    const auto moving = ctx.Start("Test.Stride").handle;
    CHECK(cast && moving);
    CHECK(!ctx.Start("Test.Heavy").handle);
    CHECK(ctx.Inspect(cast).status == Status::Running && ctx.Inspect(moving).status == Status::Running);
    CHECK(counts.starts == 4 && counts.ends == 2);
    const auto attack = ctx.Start("Test.Slash").handle;
    CHECK(attack && ctx.Inspect(cast).reason == "Preempted");
    CHECK(ctx.Cancel(moving));
    heavy.canStart = [](auto&, auto&) { return false; };
    add(heavy);
    CHECK(!ctx.Start("Test.Heavy").handle && ctx.Inspect(attack).status == Status::Running);
    int consumed = 0;
    rt::ActionSpec equal{"Test.Equal", "Equal", [&](auto&, auto&) { ++consumed; return true; }};
    equal.policy = {{"UpperBody"}, 1};
    add(equal);
    CHECK(ctx.Request("Test.Equal") == rt::ActionResult::Rejected && consumed == 0);
    actions.Stop(body, "Stop");

    struct Combo final : rt::ActionInstance
    {
        Status Update(Character&, float) override { return Status::Completed; }
        std::string Finish(Character&, const rt::ActionRun&) noexcept override { return "Test.Equal"; }
    };
    auto combo = Spell(counts, "Test.Combo");
    combo.create = [] { return std::make_unique<Combo>(); };
    add(combo);
    CHECK(ctx.Start("Test.Combo").handle);
    actions.Update(body, .25f);
    CHECK(consumed == 0);
    actions.Flush(ctx);
    actions.Flush(ctx);
    CHECK(consumed == 1);
}

struct Caster final : rt::Behavior
{
    void Lifecycle(rt::BehaviorContext& ctx, rt::Phase phase) override
    {
        if (phase == rt::Phase::Enter)
        {
            ctx.Request("Test.Cast");
        }
    }
};

inline void CheckStates(toy::Application& app, CharacterDesc data,
                        const std::filesystem::path& gameRoot, const std::string& language)
{
    data.parameters = {{"life", 10}};
    Counters counts;
    rt::CharacterRegistry registry;
    registry.gameRoot = gameRoot;
    auto spec = Spell(counts);
    spec.policy.cancelOnDamage = true;
    spec.policy.resumeOnPop = true;
    registry.RegisterAction(spec);
    registry.behaviors["Test.Caster"] = {{"Test.Cast"}, [](const auto&) {
        return std::make_unique<Caster>();
    }, "Channel.lua"};
    data.stateGraph = "ActionLifecycle";
    rt::StateGraph graph{data.stateGraph, "Cast",
        {{"Cast", "Test.Caster", {}, {}, language}, {"Event", "ToyKit.Idle", {}, {}}}, {}};
    graph.transitions.push_back({"*", "Event", "Test.Defeated", rt::Operation::Reset});
    registry.conditions["Test.Defeated"] = [](const rt::Observation& info) { return info.body.IsDefeated(); };
    rt::CharacterRuntime actor(&app, data, {}, nullptr, registry, &graph);
    actor.GetBody().ReceiveHit({{"damage", 2}});
    CHECK(!actor.GetBody().GetStatus() && !actor.GetBody().IsDefeated());
    CHECK(actor.GetBody().GetInt("life") == 10);
    actor.GetBody().BindStatus({[](const toy::IntParameters& values) -> std::optional<CharacterStatus> {
        const int life = values.GetInt("life").value();
        return CharacterStatus{life, 10, life == 0, false};
    }});
    actor.GetBody().SetHitReceiver([](Character& body, const toy::IntParameters& hit) {
        body.SetInt("life", std::max(0, body.GetStatus()->hp - hit.GetInt("damage").value_or(0)));
    });
    auto& actions = actor.Actions();
    auto transition = [&](rt::Operation op, const char* state) {
        actor.Request({op, state, "Test"});
        actor.Update(.125f);
    };
    actor.Update(.125f);
    transition(rt::Operation::Push, "Event");
    actor.Update(1);
    CHECK(actions.Active().size() == 1);
    auto& run = actions.Active().begin()->second.run;
    CHECK(run.status == Status::Suspended && run.elapsed == .125f);
    transition(rt::Operation::Pop, "");
    CHECK(run.status == Status::Running && run.elapsed == .25f);
    actor.GetBody().ReceiveHit({{"damage", 1}});
    CHECK(actions.Active().empty() && actions.History().back().reason == "Damage");
    CHECK(counts.shots == 0);
    transition(rt::Operation::Reset, "Cast");
    transition(rt::Operation::Push, "Event");
    transition(rt::Operation::Reset, "Cast");
    CHECK(actions.History().back().reason == "Reset" && counts.ends == 2);
    if (language == "Lua")
    {
        const auto id = actions.Active().begin()->first;
        auto broken = registry;
        broken.behaviors.at("Test.Caster").script = "Absent.lua";
        try
        {
            actor.ReloadScripts(broken, graph);
            CHECK(false);
        }
        catch (const std::runtime_error& e)
        {
            CHECK(std::string(e.what()).find("Absent.lua") != std::string::npos);
        }
        CHECK(actions.Active().contains(id));
        actor.ReloadScripts(registry, graph);
        CHECK(actions.History().back().reason == "Reload" && !actions.Active().contains(id));
    }
    actor.Update(.5f);
    CHECK(counts.shots == 1 && actions.Active().empty());
    transition(rt::Operation::Reset, "Cast");
    actor.GetBody().ReceiveHit({{"damage", 10}});
    CHECK(actions.Active().empty() && actions.History().back().reason == "Death");
    actor.Update(1);
    CHECK(actor.Machine().Current() == "Event" && actor.Machine().Depth() == 1);
    CHECK(counts.shots == 1 && counts.ends == counts.starts);

    registry.actions.at("Test.Cast").policy.resumeOnPop = false;
    rt::CharacterRuntime normal(&app, data, {}, nullptr, registry, &graph);
    normal.Request({rt::Operation::Push, "Event"});
    normal.Update(.25f);
    CHECK(normal.Actions().Active().empty() && normal.Actions().History().back().reason == "Suspend");
    normal.Request({rt::Operation::Reset, "Cast"});
    normal.Update(.125f);
    normal.Request({rt::Operation::Change, "Event"});
    normal.Update(.125f);
    CHECK(normal.Actions().History().back().reason == "Exit");
    CHECK(counts.ends == counts.starts);
}

inline void CheckCombo(toy::Application& app, CharacterDesc data,
                       const std::filesystem::path& gameRoot, const std::string& language)
{
    struct Combat final : rt::Behavior
    {
        void Lifecycle(rt::BehaviorContext& ctx, rt::Phase phase) override
        {
            if (phase != rt::Phase::Enter)
            {
                return;
            }
            for (auto id : {"Test.Cast","Test.Stride","Test.Slash","Test.Cast"})
            {
                ctx.Request(id);
            }
        }
    };
    struct Failure final : rt::ActionInstance
    {
        Status Update(Character&, float) override { throw std::runtime_error("probe"); }
    };
    Counters cast, stride, slash;
    rt::CharacterRegistry registry;
    registry.gameRoot = gameRoot;
    registry.RegisterAction(Spell(cast));
    auto moving = Spell(stride, "Test.Stride");
    moving.policy.channels = {"Movement"};
    registry.RegisterAction(moving);
    auto attack = Spell(slash, "Test.Slash");
    attack.policy.priority = 2;
    registry.RegisterAction(attack);
    std::vector<rt::ActionResult> results;
    registry.onResult = [&](const auto&, auto result, const char*) { results.push_back(result); };
    registry.behaviors["Test.Combat"] = {{"Test.Cast","Test.Stride","Test.Slash"}, [](const auto&) {
        return std::make_unique<Combat>();
    }, "Combo.lua"};
    data.stateGraph = "ActionCombo";
    rt::StateGraph graph{data.stateGraph, "Battle", {{"Battle","Test.Combat",{}, {},language}}, {}};
    rt::CharacterRuntime actor(&app, data, {}, nullptr, registry, &graph);
    CHECK(results.size() == 4 && results.back() == rt::ActionResult::Rejected);
    CHECK(actor.Actions().Active().size() == 2 && actor.Actions().History().size() == 1);
    CHECK(actor.Actions().History().back().reason == "Preempted");
    actor.Update(.25f);
    actor.Update(.25f);
    actor.Update(.5f);
    CHECK(cast.starts == 1 && cast.shots == 0 && cast.ends == 1);
    CHECK(stride.shots == 1 && slash.shots == 1 && actor.Actions().Active().empty());
    CHECK(actor.GetBehavior()->Diagnostic().empty());
    registry.actions.at("Test.Slash").create = [] { return std::make_unique<Failure>(); };
    rt::CharacterRuntime failed(&app, data, {}, nullptr, registry, &graph);
    failed.Update(.125f);
    CHECK(failed.Actions().History().back().status == Status::Failed);
    failed.Stop();
    CHECK(failed.Actions().History().back().reason == "Stop");
}
}
