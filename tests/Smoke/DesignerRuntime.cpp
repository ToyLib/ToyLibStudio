#include "KitCharacter/Behavior/BehaviorJson.h"
#include "../../Game/ProjectData.h"
#include <imgui_internal.h>
#include "Render/RenderBackendState.h"
#include "DesignerFixture.h"
#include "CharacterRendering.h"
#include "CharacterDesigner/AppearancePanel.h"
#include "Common/InteractionEditor.h"
#include "ActionLifecycle.h"
#include "ToyLib.h"
#include "ToyKit.h"
#include "TestSupport.h"
#include "CharacterDesigner/RuntimePreview.h"
#include "CharacterDesigner/BehaviorDesigner.h"
#include <chrono>
#include <fstream>

namespace
{
struct PreviewProject
{
    std::filesystem::path dir = std::filesystem::temp_directory_path() /
        ("ToyPreview-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));

    PreviewProject()
    {
        namespace fs = std::filesystem;
        CHECK(fs::create_directory(dir));
        fs::create_directories(dir / "ToyKit/Assets/Scripts");
        fs::copy("ToyKit/Assets/Scripts", dir / "ToyKit/Assets/Scripts", fs::copy_options::recursive);
        fs::copy("ToyKit/Assets/Behaviors", dir / "ToyKit/Assets/Behaviors", fs::copy_options::recursive);
        CreateDesignerFixture(dir / "Game/StarRelay");
    }

    ~PreviewProject()
    {
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
};
}

// Designer で指定できる設定を実際のシーンに適用し、実行時の状態に反映されることを確認する。
void CheckDesignerRuntime(toy::Application& app)
{
    using namespace character_designer;
    namespace fs = std::filesystem;
    PreviewProject fixture;
    const auto& dir = fixture.dir;
    Project game{dir / "Game/StarRelay"};
    BehaviorIndex index;
    index.Refresh(game.Paths(), game.CurrentEvents());
    CHECK(index.issues.empty());
    auto guide = index.characters.at("Guide");
    {
        using namespace toy::kit;
        struct Scene : IScene { using IScene::OnNPCSpawned; } scene;
        auto& assets = *app.GetAssetManager();
        const DefinitionPaths original(assets);
        const auto root = game.game / "KitGear";
        DefinitionPaths(original.GameRoot(), {root, {}}).Mount(assets);
        scene.Init({&app});
        int spawned = 0;
        scene.OnNPCSpawned("Guide", [&](Prefab&) { ++spawned; });
        const auto offline = game.game / "Offline";
        fs::rename(root, offline);
        PlacementDesc item;
        item.type = "Guide";
        scene.NPCs().at(item.type)(item);
        scene.NPCs().at(item.type)(item);
        CHECK(spawned == 2);
        scene.ReloadDefinitions(toy::kit::SceneReloadScope::SpawnAssets);
        CHECK(!scene.NPCs().contains(item.type));
        fs::rename(offline, root);
        scene.ReloadDefinitions(toy::kit::SceneReloadScope::SpawnAssets);
        scene.NPCs().at(item.type)(item);
        CHECK(spawned == 3);
        scene.Unload();
        original.Mount(assets);
    }
    {
        auto draft = guide;
        draft.id = "Unassigned";
        draft.role = CharacterRole::None;
        draft.stateGraph.clear();
        toy::kit::character::SaveCharacter(game.Paths(), game.Characters(), draft);
        BehaviorIndex check;
        check.Refresh(game.Paths(), game.CurrentEvents());
        CHECK(check.issues.empty() && check.characters.contains(draft.id) && !check.users.contains(""));
        draft.role = CharacterRole::NPC;
        toy::kit::character::SaveCharacter(game.Paths(), game.Characters(), draft, &check.characters.at(draft.id));
        check.Refresh(game.Paths(), game.CurrentEvents());
        CHECK(check.issues.size() == 1 && check.issues.front().find("missing State Machine") != std::string::npos);
        draft.role = CharacterRole::None;
        toy::kit::character::SaveCharacter(game.Paths(), game.Characters(), draft, &check.characters.at(draft.id));
    }
    action_tests::Check(app, guide);
    {
        // Exercise the native-only path with no scripts, manifests or preset directory.
        const int before = toy::kit::LuaEngine::LiveStates();
        auto data = guide;
        auto offline = dir / "NativeOnly";
        fs::create_directories(offline / "KitGear/Generated");
        std::ofstream(offline / "KitGear/Generated/CharacterAPI.json") <<
            CharacterAPIJson(rt::CharacterRegistry::Catalog("StarRelay"), "NativeOnly");
        auto nativeResolver = rt::CharacterResolver::ForProject(game_entry::ProjectData(offline), data);
        auto& native = nativeResolver.registry;
        CHECK(native.offline && native.behaviors.at("StarRelay.Welcome").catalogOnly);
        CHECK(native.behaviors.at("ToyKit.Preset.Patrol").preset);
        CHECK(native.behaviors.at("ToyKit.Idle").preset && native.behaviors.at("ToyKit.Inactive").preset);
        int visits = 0;
        native.services["Patrol"] = [&](auto&, const auto&) { ++visits; return true; };
        rt::StateGraph graph{data.stateGraph, "Waiting",
            {{"Waiting", "ToyKit.Idle", {}, {{"delay", .1f}}}, {"Route", "ToyKit.Preset.Patrol", {}, {}}},
            {{"Waiting", "Route", "ToyKit.AfterDelay"}}};
        rt::CharacterRuntime actor(&app, ResolveCharacter(nativeResolver, data, &graph), {}, nullptr);
        for (int i = 0; i < 6; ++i)
        {
            actor.Update(.05f);
        }
        CHECK(actor.Machine().Current() == "Route" && visits > 0);
        CHECK(actor.Actions().actions.contains("ToyKit.Idle"));
        CHECK(!actor.Actions().actions.contains("ToyKit.FaceTarget"));
        CHECK(toy::kit::LuaEngine::LiveStates() == before);
    }
    {
        const auto root = game.game;
        SaveScript(game_entry::ProjectData(root), "Cast.lua", R"(
            local M = {}
            function M:onEnter(ctx)
                local result, first = ctx:request("Test.Cast")
                assert(result == "Started" and ctx:status(first) == "Running")
                local rejected, none = ctx:request("Test.Cast")
                assert(rejected == "Rejected" and none == nil)
                assert(ctx:cancel(first) and ctx:status(first) == "Cancelled")
                local result, second = ctx:request("Test.Cast")
                assert(second ~= first and not ctx:cancel(first))
                self.handle = second
            end
            function M:onTick(ctx, dt)
                local status, elapsed = ctx:status(self.handle)
                if ctx:elapsed() >= 0.5 then
                    assert(status == "Completed" and elapsed == 0.5)
                else
                    assert(status == "Running")
                end
            end
            return M
        )", nullptr);
        auto data = guide;
        action_tests::Counters counts;
        auto resolver = rt::CharacterResolver::ForProject(game_entry::ProjectData(game.game), data);
        auto& registry = resolver.registry;
        registry.RegisterAction(action_tests::Spell(counts));
        registry.behaviors["Test.Caster"] = {{"Test.Cast"}, {}, "Cast.lua"};
        rt::StateGraph graph{data.stateGraph, "Test", {{"Test", "Test.Caster", {}, {}, "Lua"}}, {}};
        const auto resolved = ResolveCharacterTemplate(resolver, data, &graph);
        const auto file = rt::ResolveScriptPath(resolver.paths, registry.behaviors.at("Test.Caster"));
        auto moved = file;
        moved += ".offline";
        std::filesystem::rename(file, moved);
        auto prepared = resolved.Instantiate();
        const auto other = resolved.Instantiate();
        CHECK(prepared.behaviors.at("Test").instance != other.behaviors.at("Test").instance);
        rt::CharacterRuntime caster(&app, std::move(prepared), {}, nullptr);
        for (int i = 0; i < 3; ++i)
        {
            caster.Update(.25f);
        }
        CHECK(caster.GetBehavior()->Diagnostic().empty());
        std::filesystem::rename(moved, file);
        registry.behaviors.at("Test.Caster").requiredActions.push_back("ToyKit.Idle");
        try
        {
            caster.ReloadScripts(ResolveScripts(resolver, graph, caster.DefinitionId()));
            CHECK(false);
        }
        catch (const std::runtime_error& e)
        {
            CHECK(std::string(e.what()).find("Stop and Play") != std::string::npos);
        }
        CHECK(caster.Actions().actions.size() == 1);
        CHECK(counts.shots == 1 && counts.ends == 2);
    }
    const auto toby = index.characters.at("Toby");
    SaveScript(game_entry::ProjectData(game.game), "Channel.lua",
        R"(return {onEnter=function(self,ctx) self.handle=select(2,ctx:request("Test.Cast")) end})", nullptr);
    for (auto language : {"C++","Lua"})
    {
        action_tests::CheckStates(app, toby, game.game, language);
    }
    SaveScript(game_entry::ProjectData(game.game), "Combo.lua", R"(
        return {onEnter=function(self, ctx)
            ctx:request("Test.Cast")
            ctx:request("Test.Stride")
            ctx:request("Test.Slash")
            ctx:request("Test.Cast")
        end}
    )", nullptr);
    for (auto language : {"C++","Lua"})
    {
        action_tests::CheckCombo(app, toby, game.game, language);
    }
    const auto d = index.definitions.at("TestGreeting");
    {
        RuntimePreview lab(app, game, guide, d, toby, Vector3(8,0,0), {}, true);
        lab.SetPaused(true);
        lab.QueueSample("Preview.Cast");
        lab.QueueSample("Preview.Stride");
        lab.Update(1);
        CHECK(lab.Actions().Active().empty());
        lab.Step();
        lab.Update(1);
        CHECK(lab.Actions().Active().size() == 2);
        CHECK(lab.Actions().Active().begin()->second.run.elapsed == toy::SimulationStepSeconds);
        lab.QueueSample("Preview.Slash");
        lab.Step();
        lab.Update(1);
        CHECK(lab.Actions().Active().size() == 2);
        CHECK(lab.Actions().History().back().reason == "Preempted");
        lab.SetPaused(false);
        for (int i = 0; i < 250; ++i)
        {
            lab.Update(.02f);
        }
        CHECK(lab.Actions().Active().empty() && lab.Actions().History().size() == 3);
    }
    {
        auto npc = guide;
        npc.stateGraph = "TestPatrol";
        const auto& patrol = index.definitions.at(npc.stateGraph);
        index.Validate(game.Paths(), game.CurrentEvents(), npc, patrol);
        RuntimePreview view(app, game, npc, patrol, toby, Vector3(10,0,0));
        const auto& machine = view.Machine();
        auto advance = [&](int steps) {
            while (steps--)
            {
                view.Update(.125f);
            }
        };
        for (int round = 0; round < 2; ++round)
        {
            advance(round == 0 ? 24 : 23);
            CHECK(machine.Current() == "Waiting");
            advance(10);
            CHECK(machine.Current() == "Patrol" && view.Body().GetPosition().x > 1.9f);
            CHECK(!view.Console().empty() && view.Console().back() == "Patrol started");
            advance(23);
            CHECK(machine.Current() == "Waiting" && std::abs(view.Body().GetPosition().x) < .06f);
        }
        advance(24);
        CHECK(machine.Current() == "Patrol");
        view.MoveTarget(Vector3(1,0,0));
        advance(1);
        CHECK(machine.Current() == "Greeting");
        view.MoveTarget(Vector3(10,0,0));
        advance(1);
        CHECK(machine.Current() == "Waiting");
        advance(23);
        view.MoveTarget(Vector3(1,0,0));
        advance(1);
        CHECK(machine.Current() == "Greeting");
    }
    {
        RuntimePreview debug(app, game, guide, d, toby, Vector3(2,0,0));
        debug.SetAgent(false);
        debug.Update(.01f);
        CHECK(debug.Machine().Current() == "Waiting");
        debug.Request(rt::Operation::Push, "Greeting");
        debug.Update(.01f);
        CHECK(debug.Machine().Stack().size() == 2 && !debug.InspectSelf().empty());
        debug.MoveTarget(Vector3(9,0,0));
        debug.SetAgent(true);
        debug.Pin("Greeting");
        debug.Update(.1f);
        CHECK(debug.Machine().Current() == "Greeting" && debug.Machine().Elapsed() > .1f);
        debug.Pin({});
        debug.Request(rt::Operation::Pop, "");
        debug.Update(.1f);
        CHECK(debug.Machine().Current() == "Waiting");
    }
    const auto gameRoot = game.game;
    const std::string file = "GameBehaviorScripts/Welcome.lua";
    {
        // Recreate the sample with the same creation/save operations as the editor.
        auto npc = guide;
        const auto root = game.game;
        BehaviorDraft route;
        BehaviorDraft::Spec spec;
        spec.defaults = {{"delay",4},{"distance",2},{"speed",2}};
        route.Add(game.Paths(), "Route", spec, ReadScript(game_entry::ProjectData(root), "GameBehaviorScripts/Patrol.lua"));
        auto graph = d;
        graph.id = npc.stateGraph = "RouteTest";
        graph.states.push_back({"Patrol","StarRelay.Route",{},{}, "Lua"});
        CHECK(ConnectStates(graph, "Patrol", "Greeting", "StarRelay.InDeliveryRange"));
        CHECK(ConnectStates(graph, "Waiting", "Patrol", "ToyKit.AfterDelay"));
        CHECK(ConnectStates(graph, "Patrol", "Waiting", "ToyKit.AfterDelay"));
        route.Save(game.Paths(), game.CurrentEvents(), npc, graph, {}, graph.id);
        index.Refresh(game.Paths(), game.CurrentEvents());
        CHECK(index.definitions.at(graph.id).states.back().behavior == "StarRelay.Route");
        RuntimePreview view(app, game, npc, index.definitions.at(graph.id), toby, Vector3(10,0,0));
        for (int i = 0; i < 28; ++i)
        {
            view.Update(.125f);
        }
        CHECK(view.Machine().Current() == "Patrol" && view.Body().GetPosition().x > .9f);
    }
    auto linked = d;
    linked.transitions.clear();
    CHECK(ConnectStates(linked, "Waiting", "Greeting", d.transitions.front().name));
    CHECK(!ConnectStates(linked, "Waiting", "Greeting", d.transitions.front().name));
    CHECK(!ConnectStates(linked, "Waiting", "Waiting", "invalid"));
    auto original = ReadScript(game_entry::ProjectData(gameRoot), file);
    for (auto language : {"C++", "Lua"})
    {
        auto graph = d;
        graph.states.back().implementation = language;
        RuntimePreview preview(app, game, guide, graph, toby, Vector3(2,0,0));
        preview.Update(.016f);
        CHECK(preview.Machine().Current() == "Greeting");
        app.GetActorManager()->Update(.016f, false);
        CHECK(preview.Body().GetForward().x > 0 && preview.Body().GetForward().x < .99f);
        app.GetActorManager()->Update(.12f, false);
        CHECK(preview.Body().GetForward().x > .99f);
        for (int i = 0; i < 100; ++i)
        {
            preview.Update(.016f);
        }
        preview.MoveTarget(Vector3(-2,0,0));
        preview.Update(.016f);
        CHECK(preview.Body().GetForward().x > .99f);
        preview.SetTargetPresent(false);
        preview.Update(.016f);
        CHECK(preview.Machine().Current() == "Waiting");
    }
    {
        const std::string probe = "Probe.lua";
        SaveScript(game_entry::ProjectData(gameRoot), probe, R"(
            local M = {}
            function M:onEnter(ctx)
                assert(#ctx:actions() == 1 and ctx:describe("Test.Probe").description == "probe")
                assert(ctx:request("ToyKit.Idle") == "Unavailable")
                print("probe")
                self.saved = ctx
                self.n = 0
            end
            function M:onTick(ctx, dt)
                self.n = self.n + 1
                if self.n == 1 then assert(ctx:request("Test.Probe") == "Started") end
                if self.n == 2 then self.saved:request("Test.Probe") end
                if self.n == 3 then ctx:request("Test.Probe") end
            end
            return M
        )", nullptr);
        int calls = 0;
        auto resolver = rt::CharacterResolver::ForProject(game_entry::ProjectData(game.game), guide);
        auto& registry = resolver.registry;
        toy::kit::LuaLog console;
        registry.console = &console;
        registry.RegisterAction({"Test.Probe", "probe", [&](auto&, const auto&) { ++calls; return true; }});
        registry.behaviors["Test.State"] = {{"Test.Probe"}, {}, probe};
        auto data = guide;
        rt::StateGraph graph{data.stateGraph, "Test", {{"Test", "Test.State", {}, {}, "Lua"}}, {}};
        rt::CharacterRuntime a(&app, ResolveCharacter(resolver, data, &graph), {}, nullptr);
        rt::CharacterRuntime b(&app, ResolveCharacter(resolver, data, &graph), {}, nullptr);
        CHECK(console.Lines().size() == 2 && console.Lines().front() == "probe");
        a.Update(.1f);
        b.Update(.1f);
        CHECK(calls == 2);
        a.Update(.1f);
        a.Update(.1f);
        CHECK(calls == 2);
        CHECK(a.GetBehavior()->Diagnostic().find("Expired ToyKit.Context") != std::string::npos);
        CHECK(b.GetBehavior()->Diagnostic().empty());
    }
    {
        RuntimePreview preview(app, game, guide, d, toby, Vector3(8,0,0));
        preview.SetPaused(true);
        preview.MoveTarget(Vector3(2,0,0));
        preview.Update(.1f);
        CHECK(preview.Machine().Current() == "Waiting" && preview.Machine().Elapsed() == 0);
        preview.Request(rt::Operation::Push, "Greeting");
        preview.Step();
        preview.Update(.1f);
        CHECK(preview.Machine().ReturnTo() == "Waiting");
        CHECK(preview.Machine().Elapsed() == toy::SimulationStepSeconds);
        app.GetActorManager()->Update(toy::SimulationStepSeconds, false);
        CHECK(preview.Body().GetForward().x > 0 && preview.Body().GetForward().x < .99f);
        CHECK(!preview.Reload());
        preview.Request(rt::Operation::Pop, "");
        preview.Step();
        preview.Update(.1f);
        CHECK(preview.Machine().Current() == "Waiting");
        preview.SetPaused(false);
        preview.Update(.016f);
        CHECK(preview.lastAction.find("FaceTarget") != std::string::npos);
        const std::string broken = "return require('Missing13')";
        SaveScript(game_entry::ProjectData(gameRoot), file, broken, &original);
        CHECK(!preview.Reload());
        preview.MoveTarget(Vector3(-2,0,0));
        preview.Update(.016f);
        app.GetActorManager()->Update(.25f, false);
        CHECK(preview.Body().GetForward().x < -.99f);
        auto fixed = original;
        fixed.replace(fixed.find("1.5 *"), 3, "0.1");
        SaveScript(game_entry::ProjectData(gameRoot), file, fixed, &broken);
        CHECK(preview.Reload());
        preview.Update(.2f);
        preview.MoveTarget(Vector3(2,0,0));
        preview.Update(.016f);
        CHECK(preview.Body().GetForward().x < -.99f);
        preview.SetTargetPresent(false);
        preview.Update(.016f);
        CHECK(preview.Machine().Current() == "Waiting");

        auto* old = ImGui::GetCurrentContext();
        auto* ui = ImGui::CreateContext();
        ImGui::SetCurrentContext(ui);
        auto& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = {900, 1100};
        unsigned char* pixels;
        int w, h;
        io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
        for (auto kind : {toy::kit::InteractionKind::Talk, toy::kit::InteractionKind::Collect})
        {
            std::optional<toy::kit::InteractionSpec> spec;
            auto draw = [&](const char* activate = nullptr) {
                ImGui::NewFrame();
                ImGui::SetNextWindowSize({450, 600});
                ImGui::Begin("Interaction editor");
                toy::kit::gear::EditInteraction(spec, kind);
                if (activate)
                {
                    ImGui::PushID("Interaction");
                    ImGui::ActivateItemByID(ImGui::GetID(toy::kit::gear::Label(activate)));
                    ImGui::PopID();
                }
                ImGui::End();
                ImGui::Render();
            };
            draw("Configure interaction");
            draw("Enabled by default");
            CHECK(spec && !spec->enabled && !spec->prompt.empty());
            CHECK(spec->IsCollect() == (kind == toy::kit::InteractionKind::Collect));
            if (spec->IsCollect()) spec->itemId = "Peach";
            spec->prompt = "Custom";
            draw("Configure interaction");
            CHECK(spec && spec->enabled && spec->prompt == "Custom");
            spec->Validate();
            draw();
            CHECK(!spec);
        }
        BehaviorDesigner designer;
        auto preset = d;
        preset.states.front().implementation = "Lua";
        preset.states.front().behavior = "ToyKit.Preset.Idle";
        index.Validate(game.Paths(), game.CurrentEvents(), guide, preset);
        {
            BehaviorDraft edits;
            auto resolver = rt::CharacterResolver::ForProject(game_entry::ProjectData(game.game), guide);
            auto graph = preset;
            auto& row = graph.states.front();
            row.behavior = edits.Copy(game.Paths(), "ProbeIdle", resolver, row.behavior);
            CHECK(!edits.scripts.at(row.behavior).preset);
            edits.scripts.at(row.behavior).draftSource =
                "return {onTick=function(self,ctx) ctx:request('ToyKit.Idle') end}";
            RuntimePreview trial(app, game, guide, graph, toby, Vector3(9,0,0), {}, false, &edits);
            trial.Update(.1f);
            CHECK(trial.lastAction.find("ToyKit.Idle") != std::string::npos);
            CHECK(!fs::exists(game.game / "KitGear/Scripts/Behaviors/ProbeIdle.lua"));
            CHECK(!fs::exists(game.game / "KitGear/Scripts/Behaviors/ProbeIdle.json"));
        }
        {
            auto spec = LoadLuaTemplate(game, 1);
            spec.defaults.at("intervalSec") = .05f;
            BehaviorDraft edits;
            auto graph = preset;
            graph.states.front().behavior = edits.Add(game.Paths(), "Look", spec, *spec.draftSource);
            RuntimePreview trial(app, game, guide, graph, toby, Vector3(9,0,0), {}, false, &edits);
            trial.Update(.1f);
            app.GetActorManager()->Update(.15f, false);
            CHECK(trial.Body().GetForward().x > .99f);
            CHECK(!fs::exists(game.game / "KitGear/Scripts/Behaviors/Look.lua"));
        }
        designer.Open(preset);
        bool visible = true, top = true, requested = false;
        for (int frame = 0; frame < 4; ++frame)
        {
            if (frame == 2)
            {
                designer.Open(d);
            }
            ImGui::NewFrame();
            ImGui::SetNextWindowSize({800,1000});
            ImGui::Begin("Behavior Designer");
            designer.Draw(game, index, guide, &visible,
                [&](const auto& c, const auto& draft) { requested = c.id == "Guide" && draft.id == d.id; });
            if (frame == 0)
            {
                ImGui::ActivateItemByID(ImGui::GetID("Play"));
            }
            if (frame == 2)
            {
                ImGui::ActivateItemByID(ImGui::GetID("Close"));
            }
            preview.Controls(top);
            ImGui::End();
            ImGui::Render();
            CHECK(ImGui::GetDrawData()->TotalVtxCount > 0);
        }
        CHECK(requested && !visible);

        // Convert a preset, close the tool, then test the draft in a fresh ImGui context.
        designer.Open(preset);
        visible = true;
        requested = false;
        for (int frame = 0; frame < 5; ++frame)
        {
            if (frame == 3)
            {
                CHECK(!visible && designer.Dirty() && designer.Edits().scripts.size() == 1);
                ImGui::DestroyContext(ui);
                ui = ImGui::CreateContext();
                ImGui::SetCurrentContext(ui);
                auto& fresh = ImGui::GetIO();
                fresh.IniFilename = nullptr;
                fresh.DisplaySize = {1050, 720};
                fresh.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
                visible = true;
            }
            ImGui::NewFrame();
            ImGui::SetNextWindowSize({1050,720});
            ImGui::Begin("Tool");
            designer.Draw(game, index, guide, frame < 3 ? &visible : nullptr, [&](const auto& actor, const auto& draft) {
                CHECK(actor.id == guide.id && actor.stateGraph == draft.id);
                requested = designer.Edits().scripts.contains(draft.states.front().behavior);
            });
            if (frame == 0)
            {
                auto& children = ImGui::GetCurrentWindow()->DC.ChildWindows;
                CHECK(!children.empty());
                auto* settings = children.back();
                settings->StateStorage.SetInt(settings->GetID("Preset options"), 1);
                ImGui::ActivateItemByID(settings->GetID("Convert to Lua"));
            }
            if (frame == 1)
            {
                ImGui::ActivateItemByID(ImGui::GetID("Close"));
            }
            if (frame == 3)
            {
                ImGui::ActivateItemByID(ImGui::GetID("Play"));
            }
            ImGui::End();
            ImGui::Render();
        }
        CHECK(requested && designer.Dirty());
        {
            RuntimePreview lab(app, game, guide, d, toby, Vector3(8,0,0), {}, true);
            for (int frame = 0; frame < 5; ++frame)
            {
                ImGui::NewFrame();
                ImGui::SetNextWindowSize({800,1000});
                ImGui::Begin("Channel inspector");
                lab.Controls(top);
                if (frame == 0)
                {
                    ImGui::ActivateItemByID(ImGui::GetID("Cast"));
                }
                if (frame == 2)
                {
                    ImGui::ActivateItemByID(ImGui::GetID("Slash"));
                }
                ImGui::End();
                ImGui::Render();
                lab.Update(.1f);
            }
            CHECK(lab.Actions().History().size() == 1 && lab.Actions().History().back().id == "Preview.Cast");
            CHECK(lab.Actions().Active().begin()->second.run.id == "Preview.Slash");
        }
        ImGui::DestroyContext(ui);
        ImGui::SetCurrentContext(old);
    }
    // Restart from disk, then run the exact same definition through gameplay.
    index.Refresh(game.Paths(), game.CurrentEvents());
    auto resolver = rt::CharacterResolver::ForProject(game_entry::ProjectData(game.game), guide);
    auto& registry = resolver.registry;
    toy::kit::Character target(&app, toy::kit::character::MakeNPCCreateInfo(guide));
    target.SetPosition(Vector3(2,0,0));
    rt::CharacterRuntime actor(&app, ResolveCharacter(resolver, guide, &index.definitions.at("TestGreeting")), {}, &target);
    actor.Update(.2f);
    app.GetActorManager()->Update(.2f, false);
    CHECK(actor.GetBody().GetForward().x > .99f);
    target.SetPosition(Vector3(-2,0,0));
    actor.Update(.016f);
    CHECK(actor.GetBody().GetForward().x > .99f);
    CHECK(!rt::CharacterResolver::ForProject(game_entry::ProjectData(dir / "Other"), guide).registry.behaviors.contains("StarRelay.Welcome"));
}

void CompareCourier(toy::Application& app, const toy::InputState& input)
{
    using namespace character_designer;
    CHECK(input.Pressed(toy::Button::Confirm) && input.Pressed(toy::Button::North));
    PreviewProject fixture;
    Project game{fixture.dir / "Game/StarRelay"};
    BehaviorIndex index;
    index.Refresh(game.Paths(), game.CurrentEvents());
    auto& graph = index.definitions.at("Courier");
    auto& toby = index.characters.at("Toby");
    {
        namespace fs = std::filesystem;
        const auto scenes = fixture.dir / "Game/StarRelay/KitGear/Scenes";
        const auto run = scenes / "Run/Environment.json";
        const auto other = scenes / "Another/Environment.json";
        fs::create_directories(other.parent_path());
        std::ofstream(other) << "{";
        AppearancePanel panel(app, game.Paths());
        CHECK(panel.PreviewRendering().Resolve("Toby").toon);
        // 選択中の環境が消えても別のシーンに切り替えず、再走査後も既定値を保つ。
        fs::rename(run, other);
        panel.Scan();
        CHECK(panel.PreviewRendering() == toy::kit::MeshRendering{});
        fs::rename(other, run);
        panel.Scan();
        CHECK(panel.PreviewRendering() == toy::kit::MeshRendering{});
        panel.RemoveActors();
    }
    for (auto language : {"C++", "Lua"})
    {
        graph.states.front().implementation = language;
        AppearancePanel panel(app, game.Paths());
        RuntimePreview view(app, game, toby, graph, index.characters.at("Guide"), Vector3(5,0,0),
                            {}, false, nullptr, {}, {2.f, 0.f}, {1.f, 0.f}, {}, panel.PreviewRendering());
        tests::CheckCharacterRendering(view.Body(), true, 1.01f);
        tests::CheckCharacterRendering(view.TargetBody(), false, 1.f);
        panel.RemoveActors();
        view.ProcessInput(input);
        CHECK(!view.Body().IsGrounded() && view.Body().GetVerticalVelocity() == 0);
        CHECK(view.lastAction.find(std::string("StarRelay.Magnet  /  ") + toy::kit::gear::Tr("Rejected")) != std::string::npos);
        CHECK(view.lastAction.find("StarRelay.Pulse") != std::string::npos);
        auto resolver = rt::CharacterResolver::ForProject(game_entry::ProjectData(game.game), toby);
        auto& registry = resolver.registry;
        int count = 0;
        registry.services.emplace("StarRelay.Pulse", [&](auto&, const auto&) { return ++count == 1; });
        using Result = rt::ActionResult;
        std::vector<std::pair<std::string, Result>> actual;
        registry.onResult = [&](auto id, auto result, const char*) { actual.emplace_back(id, result); };
        rt::CharacterRuntime actor(&app, ResolveCharacter(resolver, toby, &graph), {}, nullptr);
        actor.ProcessInput(input);
        const decltype(actual) expected{{"ToyKit.Move", Result::Started}, {"ToyKit.Jump", Result::Rejected},
                                        {"StarRelay.Magnet", Result::Started}};
        CHECK(actual == expected && count == 1);
    }
}

namespace
{
struct PreviewSmoke final : toy::Application
{
    void InitGame() override
    {
        if (toy::RenderBackendState::Get().IsGL())
        {
            GetRenderer()->SetVSync(false);
        }
        CheckDesignerRuntime(*this);
        GetActorManager()->Finalize();
        CompareCourier(*this, toy::InputState::FromPressed({toy::Button::Confirm, toy::Button::North}));
        GetActorManager()->Finalize();
        SDL_Event quit{};
        quit.type = SDL_EVENT_QUIT;
        CHECK(SDL_PushEvent(&quit));
    }
};
}

int main(int argc, char** argv)
{
    if (argc > 1)
    {
        toy::RenderBackendState::Get().Set(toy::ParseRenderBackend(argv[1]));
    }
    PreviewSmoke app;
    game_entry::ProjectData::Mount(*app.GetAssetManager(), "Game/StarRelay");
    CHECK(app.Initialize());
    app.RunLoop();
    app.Shutdown();
}
