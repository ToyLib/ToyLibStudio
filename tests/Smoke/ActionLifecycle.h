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
    void Finish(Character&, const rt::ActionRun&) noexcept override { ++counts.ends; }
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
}
}
