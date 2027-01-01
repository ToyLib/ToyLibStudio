#include "../../Game/ProjectData.h"
#include "Render/RenderBackendState.h"
#include "TestSupport.h"
#include "ToyKit.h"
#include "KitScript/LuaEngine.h"
#include "KitCharacter/CharacterRuntime.h"
#include "Physics/GravityComponent.h"
#include "Utils/JsonHelper.h"
#include "../../ToyKit/src/CharacterProfile.h"
#include <chrono>
#include <fstream>
#include <iostream>
#ifdef __APPLE__
#include <mach/mach.h>
#endif

namespace {
using namespace toy::kit;
using namespace toy::kit::character;
namespace rt = toy::kit::runtime;
using Clock = std::chrono::steady_clock;
using Json = nlohmann::json;

double us(Clock::time_point begin)
{
    return std::chrono::duration<double, std::micro>(Clock::now() - begin).count();
}

Json memory()
{
    Json result{{"states", LuaEngine::LiveStates()}, {"lua_bytes", profile::LuaBytes()}};
#ifdef __APPLE__
    mach_task_basic_info_data_t info{};
    mach_msg_type_number_t size = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, reinterpret_cast<task_info_t>(&info), &size) == KERN_SUCCESS)
    {
        result["rss_bytes"] = info.resident_size;
    }
#endif
    return result;
}

struct Bench : toy::Application
{
    const std::string scenario;
    const int count;
    const bool battle;
    const std::filesystem::path project = "Game/OniTaiji";
    std::shared_ptr<rt::CharacterDefinitions> definitions = std::make_shared<rt::CharacterDefinitions>();
    std::unique_ptr<Character> target;
    std::vector<std::unique_ptr<rt::CharacterRuntime>> actors;
    Json report;
    static constexpr int warm = 60, frames = 180, detail = 60;
    int frame = 0;
    int patrolCalls = 0, attacks = 0;
    Clock::time_point previous;
    struct Frame { double interval, simulation; toy::DebugStats stats; };
    std::vector<Frame> samples;
    std::vector<profile::Sample> breakdown;
    double lastSimulation = 0;

    Bench(std::string mode, int n) : scenario(mode), count(n), battle(mode == "battle")
    {
        CHECK(count >= 0 && count <= 128);
        CHECK(battle || scenario == "idle" || scenario == "native" || scenario == "lua");
        game_entry::ProjectData::Mount(*GetAssetManager(), project);
        samples.reserve(frames);
        breakdown.resize(detail);
        actors.reserve(count);
    }

    toy::SimulationMode GetSimulationMode() const override { return toy::SimulationMode::Step; }

    void Spawn(bool split = false)
    {
        double read = 0, registryTime = 0, build = 0;
        for (int i = 0; i < count; ++i)
        {
            const auto start = split ? Clock::now() : Clock::time_point{};
            auto data = ReadCharacter(project / "KitGear/Characters" / (battle ? "Cactoro.json" : "Master.json"));
            if (!battle)
            {
                data.stateGraph = "Benchmark";
            }
            const auto loaded = split ? Clock::now() : Clock::time_point{};
            auto resolver = rt::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(*GetAssetManager()), data, definitions);
            auto& registry = resolver.registry;
            CHECK(!registry.offline && registry.catalogStatus.empty());
            if (!battle && scenario != "idle")
            {
                registry.services["Patrol"] = [this, clip=data.ResolveMotions().wander, direction=1.f]
                    (Character& body, const rt::ActionRequest& r) mutable {
                    if (body.WalkToward(r.home + Vector3(direction,0,0), 2.f, r.dt))
                    {
                        direction *= -1;
                    }
                    body.PlayAnimation(clip);
                    ++patrolCalls;
                    return true;
                };
            }
            // Same prefix of a fixed grid for every population.
            Vector3 pos(((i % 16) - 7.5f) * 3, 0, ((i / 16) - 3.5f) * 3);
            if (battle)
            {
                const float angle = i * 2.399963f;
                const float radius = 2.f + std::sqrt(float(i)) * 1.5f;
                pos = Vector3(std::sin(angle)*radius, 0, std::cos(angle)*radius);
            }
            const auto registered = split ? Clock::now() : Clock::time_point{};
            auto actor = std::make_unique<rt::CharacterRuntime>(this, ResolveCharacter(std::move(resolver), data), AgentPlacement{pos}, target.get());
            if (auto* gravity = actor->GetBody().GetActorHandle().Resolve()->GetComponent<toy::GravityComponent>())
            {
                gravity->SetGravityAccel(0);
            }
            if (battle)
            {
                actor->Request({rt::Operation::Change, "Battle", "Benchmark"});
            }
            actors.push_back(std::move(actor));
            if (split)
            {
                read += std::chrono::duration<double, std::micro>(loaded-start).count();
                registryTime += std::chrono::duration<double, std::micro>(registered-loaded).count();
                build += us(registered);
            }
        }
        if (split)
        {
            report["character_json_us"] = read;
            report["registry_us"] = registryTime;
            report["runtime_us"] = build;
        }
        GetActorManager()->Finalize();
    }

    void Clear()
    {
        actors.clear();
        GetActorManager()->Finalize();
        CHECK(LuaEngine::LiveStates() == 0 && profile::LuaBytes() == 0);
    }

    void InitGame() override
    {
#if TOY_ENABLE_OPENGL
        if (SDL_GL_GetCurrentContext())
        {
            GetRenderer()->SetVSync(false);
        }
#endif
        CHECK(!IsDeveloperMode());
        auto hero = ReadCharacter(project / "KitGear/Characters/Momotaro.json");
        hero.parameters.SetInt("maxHp", 1000000);
        auto desc = MakePlayerCreateInfo(hero);
        desc.control = toy::kit::CharacterCreateInfo::Control::None;
        desc.enableLockOnCombat = desc.useGravity = false;
        target = std::make_unique<Character>(this, desc);
        target->BindStatus(rt::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(*GetAssetManager()), hero).registry.status);
        GetRenderer()->SetViewMatrix(Matrix4::CreateLookAt(Vector3(0, 35, -45), Vector3::Zero, Vector3::UnitY));
        report["baseline"] = memory();
        const auto begin = Clock::now();
        profile::Sample load;
        profile::active = &load;
        Spawn(true);
        profile::active = nullptr;
        report["first_spawn_us"] = us(begin);
        CHECK(load.catalog.calls == 0); // ForRuntime は生成済み API を読まない。
        CHECK(load.declarations.calls == (count > 0));
        CHECK(load.graph.calls == (count > 0));
        report["catalog_us"] = load.catalog.us;
        report["declarations_us"] = load.declarations.us;
        report["graph_us"] = load.graph.us;
        report["spawned"] = memory();
        CHECK(LuaEngine::LiveStates() == count * (battle ? 3 : scenario == "native" ? 0 : 1));
    }

    void UpdateGame(float) override
    {
        if (frame > warm + frames + detail)
        {
            return;
        }
        const auto now = Clock::now();
        if (frame > warm && frame <= warm + frames)
        {
            samples.push_back({std::chrono::duration<double, std::micro>(now-previous).count(),
                               lastSimulation, GetDebugStats()});
        }
        previous = now;
        if (frame == warm + frames + detail)
        {
            SDL_Event quit{};
            quit.type = SDL_EVENT_QUIT;
            CHECK(SDL_PushEvent(&quit));
            ++frame;
            return;
        }
        if (frame == warm / 2 && count && (scenario == "native" || scenario == "lua"))
        {
            CHECK(actors.front()->GetBody().GetPosition().x > -22.2f);
        }
        const int index = frame - warm - frames;
        if (index >= 0)
        {
            profile::active = &breakdown[index];
            // Measure a simultaneous transition separately from the steady-state pass.
            if (index == 0)
            {
                for (auto& a : actors)
                {
                    a->Request({rt::Operation::Reset, a->Machine().Current(), "Benchmark"});
                }
            }
        }
        const auto begin = Clock::now();
        for (auto& a : actors)
        {
            a->Update(toy::SimulationStepSeconds);
        }
        lastSimulation = us(begin);
        profile::active = nullptr;
        if (battle)
        {
            for (auto& a : actors)
            {
                attacks += a->GetBody().IsAttackColliderActive();
            }
        }
        ++frame;
    }

    void Finish()
    {
        GetRenderer()->WaitIdle();
        CHECK(samples.size() == frames && !target->IsDefeated());
        for (auto& actor : actors)
        {
            CHECK(actor->GetBehavior()->Diagnostic().empty());
            if (battle)
            {
                CHECK(actor->Machine().Current() == "Battle");
            }
        }
        if (battle && count)
        {
            CHECK(attacks > 0);
        }
        if (scenario == "native" || scenario == "lua")
        {
            CHECK(patrolCalls == (warm + frames + detail) * count);
        }
        report["active_attack_frames"] = attacks;
        report["patrol_calls"] = patrolCalls;
        report["after_run"] = memory();
        const auto gc = Clock::now();
        profile::CollectLua();
        report["full_gc_us"] = us(gc);
        report["collected"] = memory();
        for (const auto& f : samples)
        {
            auto& s = f.stats;
            report["frame_us"].push_back(f.interval);
            report["simulation_us"].push_back(f.simulation);
            report["update_us"].push_back(s.UpdateTotalTimeMs * 1000);
            report["physics_us"].push_back(s.PhysicsTimeMs * 1000);
            report["actor_us"].push_back(s.ActorUpdateTimeMs * 1000);
            report["draw_us"].push_back(s.RenderTimeMs * 1000);
            report["draw_calls"].push_back(s.DrawCallCount);
        }
        for (auto& s : breakdown)
        {
            auto record = [&](const char* name, auto counter) {
                report[std::string(name)+"_us"].push_back(counter.us);
                report[std::string(name)+"_calls"].push_back(counter.calls);
            };
            record("sense", s.sense);
            record("decide", s.decide);
            record("transition", s.transition);
            record("behavior", s.behavior);
            record("request", s.request);
            record("ongoing", s.actionUpdate);
        }
        for (int i = 0; i < 20; ++i)
        {
            const auto start = Clock::now();
            Clear();
            const auto cleared = Clock::now();
            Spawn();
            const auto done = Clock::now();
            report["destroy_us"].push_back(std::chrono::duration<double, std::micro>(cleared-start).count());
            report["respawn_us"].push_back(std::chrono::duration<double, std::micro>(done-cleared).count());
            CHECK(LuaEngine::LiveStates() == report["spawned"]["states"].get<int>());
            report["cycle_memory"].push_back(memory());
        }
        Clear();
        report["released"] = memory();
        target.reset();
        std::ofstream out("bench.json");
        out << report.dump() << '\n';
        out.close();
        CHECK(out.good());
    }
};
}

int main(int argc, char** argv)
{
    CHECK(argc == 4 && std::filesystem::is_regular_file(".bench-scratch"));
    toy::RenderBackendState::Get().Set(toy::ParseRenderBackend(argv[1]));
    Bench app(argv[2], std::stoi(argv[3]));
    CHECK(app.Initialize());
    app.RunLoop();
    app.Finish();
    app.Shutdown();
}
