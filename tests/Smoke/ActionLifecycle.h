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
        if (time < .5f) return Status::Running;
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

inline void Check(toy::Application& app, character::CharacterData npc)
{
    Character body(&app, character::MakeNPCDesc(npc));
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
}
