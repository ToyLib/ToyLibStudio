#include "KitCharacter/Definition/CharacterFile.h"
#include "KitCore/Flow/FlowJson.h"
#include "KitScene/SceneDefinitionResolver.h"
#include "KitScenario/ScenarioJson.h"
#include "KitScenario/Phase/PhaseJson.h"
#include <chrono>
#include "TestSupport.h"
#include "Common/EventPanel.h"
#include "KitCore/Flow/FlowProject.h"
#include "KitEvent/EventDocument.h"
#include "FlowDesigner/Document.h"
#include "FlowDesigner/Workspace.h"
#include <imgui_internal.h>
#include "KitScenario/ScenarioPlayer.h"
#include "TestBody.h"
#include "../../ToyKit/src/KitScript/LuaCallback.h"
#include "../../ToyKit/src/KitScript/LuaSignal.h"
#include "KitScenario/Phase/PhaseController.h"
#include "../../Game/ProjectData.h"
#include "KitScene/IScene.h"
#include "KitScene/Layout/SceneLayoutDocument.h"
#include <fstream>
#include <filesystem>
#include "Utils/JsonHelper.h"
#ifdef _WIN32
#include <winerror.h>
#endif

namespace tests {
namespace {
using namespace toy::kit;

EventRegistry ScenarioEventsForTests()
{
    auto events = ProjectEvents(game_entry::ProjectData(std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() / "Game/OniTaiji"));
    events.Register({"Test.Done"});
    return events;
}

int EmitTestSignal(lua_State* state)
{
    auto& bus = *static_cast<EventBus*>(lua_touserdata(state,lua_upvalueindex(1)));
    return toy::kit::detail::EmitLuaSignal(state,[&](EventEmissionDesc emission) {
        bus.EmitSignal(std::move(emission));
    });
}

void EquivalentSignals()
{
    namespace fs = std::filesystem;
    const auto game = fs::temp_directory_path() / ("SignalParity_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto gear = game / "KitGear";
    EventDocument definitions;
    definitions.events.push_back({.name="Test.Result", .defaultScope=EventScope::Phase,
                                  .fields={{"score",EventFieldType::Integer}}});
    const EventPayload payload{{"score",7}};
    ScenarioDesc code{.eventID="Result", .start="start"};
    code.lines["start"] = {.text="Done", .routes={{.emission=EventEmissionDesc{"Test.Result",payload}}}};
    const auto json = ParseScenario(R"({"eventID":"Result","start":"start","nodes":[
        {"id":"start","text":"Done","event":"Test.Result","payload":{"score":7}}]})");
    PhaseDesc phases;
    phases.initial = "Start";
    phases.phases["Start"].transitions.push_back({"End",{"Test.Result",payload}});
    phases.phases["End"] = {};

    // Designer と同じ保存経路で作成し、ディスクから再構築する。
    EventFile events;
    events.Open(gear / "Events.json");
    events.data = definitions;
    events.Save(game_entry::ProjectData(game));
    ScenarioFile draft;
    draft.New(game_entry::ProjectData(game), gear / "Scenarios","Result");
    draft.data.nodes.front().text = "Done";
    draft.data.nodes.front().routes = code.lines.at("start").routes;
    draft.Save(game_entry::ProjectData(game), ProjectEvents(game_entry::ProjectData(game)));
    flow_designer::PhaseDraft phase;
    phase.Open(game_entry::ProjectData(game), gear / "Scenes/Room");
    phase.data = phases;
    phase.Save(game_entry::ProjectData(game), ProjectEvents(game_entry::ProjectData(game)));
    FlowDocument flow;
    flow.AddScene("Room",0,0);
    SaveFlow(game_entry::ProjectData(game),flow,nullptr);
    auto saved = ReadFlowProject(game_entry::ProjectData(game));
    saved.Validate(ProjectEvents(game_entry::ProjectData(game)));
    CHECK(saved.scenarios.at("Result").lines == code.lines && json.lines == code.lines);
    CHECK(saved.scenes.at("Room").phases == phases);

    // Integer に Number を渡すと、どの経路でも送信・保存前に拒否される。
    auto rejects = [](auto action) {
        try { action(); }
        catch (const std::invalid_argument&) { return true; }
        return false;
    };
    CHECK(rejects([&] { definitions.Build().Make("Test.Result",{{"score",7.0}}); }));
    draft.data.nodes.front().routes.front().emission->payload["score"] = 7.0;
    auto invalid = ParseScenario(ScenarioJson(draft.data));
    CHECK(rejects([&] { ValidateEventReferences(ProjectEvents(game_entry::ProjectData(game)),invalid); }));
    CHECK(rejects([&] { draft.Save(game_entry::ProjectData(game), ProjectEvents(game_entry::ProjectData(game))); }));
    CHECK(draft.Dirty() && LoadScenario(draft.file).lines == code.lines);

    auto exercise = [&](EventRegistry registry, PhaseDesc data, auto emit) {
        EventBus bus;
        bus.Registry() = std::move(registry);
        PhaseController controller;
        controller.Start(std::move(data));
        int delivered = 0;
        auto sceneSlot = bus.ConnectSlot("Test.Result",[](const Event&) { CHECK(false); });
        auto phaseSlot = bus.ConnectSlot("Test.Result",[&](const Event& e) {
            CHECK(e.scope == EventScope::Phase && e.payload == payload);
            CHECK(controller.HandleEvent(e));
            ++delivered;
        },EventScope::Phase);
        emit(bus);
        CHECK(delivered == 0);
        bus.Dispatch();
        CHECK(delivered == 1 && controller.Current() == "End");
    };
    auto play = [](const ScenarioDesc& desc) {
        return [&desc](EventBus& bus) {
            ScenarioPlayer player;
            player.Play(bus, [](auto&,auto decide) { decide(0); },desc,{});
        };
    };
    // 既定値のままの台本には scope を書かない。明示指定は既定値を変更しても維持する。
    CHECK(ScenarioJson(ParseScenarioDocument(*draft.source)).find("\"scope\"") == std::string::npos);
    auto overridden = definitions;
    overridden.events.front().defaultScope = EventScope::Target;
    CHECK(rejects([&] { ValidateEventReferences(overridden.Build(),code); }));
    auto choice = ParseScenarioDocument(R"({"eventID":"Result","start":"start","nodes":[
        {"id":"start","text":"Done","choices":[{"text":"OK","event":"Test.Result",
        "scope":"Phase","payload":{"score":7}}]}]})");
    CHECK(ParseScenarioDocument(ScenarioJson(choice)) == choice);
    const auto ref = CollectEventReferences(choice.Build()).front();
    CHECK(ref.scope == EventScope::Phase && ref.Issue(overridden.Build()).empty());
    exercise(overridden.Build(),phases,play(choice.Build()));
    auto& emission = *draft.data.nodes.front().routes.front().emission;
    emission.payload = payload;
    emission.scope = EventScope::Phase;
    draft.Save(game_entry::ProjectData(game), overridden.Build());
    CHECK(LoadScenario(draft.file).lines.at("start").routes.front().emission == emission);
    exercise(overridden.Build(),phases,play(LoadScenario(draft.file)));
    emission.scope = EventScope::Game;
    CHECK(!MatchesReference(ref,draft.data.Build()));
    for (auto scope : {EventScope::Game,EventScope::Scene,EventScope::Phase,EventScope::Broadcast})
    {
        emission.scope = scope;
        auto parsed = ParseScenarioDocument(ScenarioJson(draft.data));
        CHECK(parsed == draft.data);
        ValidateEventReferences(overridden.Build(),parsed.Build());
    }
    for (auto address : {EventScope::Self, EventScope::Target})
    {
        emission.scope = address;
        CHECK(rejects([&] { draft.Save(game_entry::ProjectData(game), definitions.Build()); }));
    }
    CHECK(rejects([] { ParseScenario(R"({"eventID":"X","start":"a","nodes":[
        {"id":"a","text":"Done","scope":"Scene"}]})"); }));
    exercise(definitions.Build(),phases,play(code));
    exercise(ParseEvents(EventsJson(definitions)).Build(),ParsePhases(PhasesJson(phases)),play(json));
    exercise(ProjectEvents(game_entry::ProjectData(game)),*saved.scenes.at("Room").phases,play(saved.scenarios.at("Result")));
    exercise(definitions.Build(),phases,[&](EventBus& bus) {
        bus.EmitSignal("Test.Result",payload);
    });
    auto lua = [](EventBus& bus) {
        std::unique_ptr<lua_State, decltype(&lua_close)> vm(luaL_newstate(),lua_close);
        auto* state = vm.get();
        lua_newtable(state);
        lua_pushlightuserdata(state,&bus);
        lua_pushcclosure(state,toy::kit::detail::LuaCallback<EmitTestSignal>,1);
        lua_setfield(state,-2,"emitSignal");
        lua_setglobal(state,"ctx");
        CHECK(luaL_dostring(state,"ctx:emitSignal('Test.Result','Phase',{score=7.0})") != LUA_OK);
        lua_pop(state,1);
        const bool useDefault = bus.Registry().Get("Test.Result").defaultScope == EventScope::Phase;
        const char* script = useDefault ? "ctx:emitSignal('Test.Result',nil,{score=7})"
                                        : "ctx:emitSignal('Test.Result','Phase',{score=7})";
        CHECK(luaL_dostring(state,script) == LUA_OK);
    };
    exercise(definitions.Build(),phases,lua);
    exercise(overridden.Build(),phases,lua);
    fs::remove_all(game);
}

void EventDefinitions()
{
    using namespace toy::kit::gear;
    namespace fs = std::filesystem;
    const auto sample = fs::path(__FILE__).parent_path().parent_path().parent_path() / "Game/OniTaiji";
    ReadFlowProject(game_entry::ProjectData(sample)).Validate(ProjectEvents(game_entry::ProjectData(sample)));
    EventCatalog catalog{game_entry::ProjectData(sample)};
    catalog.Open();
    catalog.Scan();
    CHECK(catalog.errors.empty());
    const auto& uses = catalog.progressReferences.at("PurifiedRegions");
    CHECK(std::ranges::find(uses, "Field / Revisit → PeachResonance") != uses.end());
    CHECK(std::ranges::any_of(uses, [](const auto& location)
    {
        return location.find("FieldScene.cpp:") != std::string::npos;
    }));
    for (auto name : {"OniTaiji.GoSnow","Cactoro.Arrived"})
        for (bool signal : {true,false})
            CHECK(std::ranges::any_of(catalog.references,[&](const auto& ref) {
                return ref.name == name && ref.IsSignal() == signal && ref.Issue(catalog.Registry()).empty();
            }));

    bool flowFound = false, phaseFound = false;
    for (const auto& ref : catalog.references)
    {
        if (ref.file.filename() == "GameFlow.json" && ref.location.ownerID == "Title" && ref.name == "OniTaiji.Started")
        {
            auto flow = toy::kit::ReadFlow(ref.file);
            CHECK(MatchesReference(ref,flow));
            flow.scenes.at(ref.location.ownerID).routes.at(ref.location.routeIndex).target = "Snow";
            CHECK(!MatchesReference(ref,flow));
            flowFound = true;
        }
        if (ref.file.filename() == "Phases.json" && ref.location.ownerID == "Exploration" && ref.name == "Character.Died")
        {
            auto phases = ReadPhases(ref.file);
            CHECK(MatchesReference(ref,phases));
            ++phases.phases.at(ref.location.ownerID).transitions.at(ref.location.routeIndex).when.count;
            CHECK(!MatchesReference(ref,phases));
            phaseFound = true;
        }
        if (ref.use == EventUse::Signal || ref.use == EventUse::Slot) CHECK(!ref.CanNavigate());
    }
    CHECK(flowFound && phaseFound);

    auto game = fs::temp_directory_path() / ("EventDefinitions_" + std::to_string(SDL_GetTicksNS()));
    fs::create_directories(game/"KitGear/Scenarios");
    catalog = EventCatalog{game_entry::ProjectData(game)};
    catalog.Open();
    CHECK(!catalog.Dirty());
    catalog.ProgressKeys().push_back({"Regions", "地域数"});
    CHECK(catalog.Dirty() && catalog.Registry().ProgressKeys().empty());
    CHECK(catalog.Preview().ProgressKeys().at("Regions") == "地域数");
    catalog.Save();
    catalog.Open();
    CHECK(catalog.Registry().ProgressKeys().at("Regions") == "地域数");
    catalog.ProgressKeys().front() = {"Cleared", "達成数"};
    catalog.Save();
    catalog.Open();
    CHECK(catalog.Registry().ProgressKeys().at("Cleared") == "達成数");
    const auto scene = game / "KitGear/Scenes/Test";
    fs::create_directories(scene);
    PhaseDesc phases;
    phases.initial = "Start";
    phases.phases["Start"].transitions.push_back({"Done", {"Character.Died"}});
    phases.phases["Start"].transitions.front().conditions.push_back({"Cleared"});
    phases.phases["Done"] = {};
    std::ofstream(scene / "Phases.json") << PhasesJson(phases);
    catalog.ProgressKeys().front().label = "完了数";
    catalog.ProgressKeys().front().updates.push_back({{"Character.Died"}, ProgressUpdate::Operation::Add, 2});
    catalog.Save();
    catalog.ProgressKeys().clear();
    bool inUse{};
    try
    {
        catalog.Save();
    }
    catch (const std::invalid_argument& e)
    {
        inUse = std::string(e.what()).find("Cleared") != std::string::npos;
    }
    CHECK(inUse && catalog.Dirty());
    catalog.Open();
    CHECK(catalog.Registry().ProgressKeys().at("Cleared") == "完了数");
    CHECK(catalog.Registry().ProgressUpdates().at("Cleared").front().value == 2);
    fs::remove(scene / "Phases.json");
    catalog.ProgressKeys().clear();
    catalog.Save();
    catalog.Open();
    CHECK(catalog.Registry().ProgressKeys().empty());
    catalog.Definitions().push_back({"Test.Choice",{},EventScope::Scene,
        {{"kind",EventFieldType::String,true,{"A","B"}},{"count",EventFieldType::Integer,false}}});
    CHECK(catalog.Dirty() && !catalog.Registry().Find("Test.Choice"));
    catalog.Save();
    CHECK(!catalog.Dirty());
    studio::Project project{game};
    auto shared = project.Events();
    CHECK(shared->Refresh().Find("Test.Choice"));
    const auto originalTime = fs::last_write_time(game/"KitGear/Events.json");
    auto external = catalog.Definitions().front();
    external.name = "Test.External";
    catalog.Definitions().push_back(external);
    catalog.Save();
    fs::last_write_time(game/"KitGear/Events.json",originalTime);
    CHECK(project.CurrentEvents().Find("Test.External"));
    shared->Definitions().front().description = "Draft";
    catalog.Definitions().pop_back();
    catalog.Save();
    bool conflict = false;
    try { shared->Refresh(); }
    catch (const std::runtime_error&) { conflict = true; }
    CHECK(conflict && shared->Dirty() && shared->Definitions().front().description == "Draft");
    shared->Open();
    CHECK(!shared->Registry().Find("Test.External"));
    auto fields = RequiredFields(catalog.Registry().Get("Test.Choice"));
    CHECK(fields.size() == 1 && std::get<std::string>(fields.at("kind")) == "A");
    std::ofstream(game/"KitGear/Scenarios/Talk.json") << R"({
        "eventID":"Talk","start":"a","nodes":[
          {"id":"a","text":"Hello","event":"Test.Choice","payload":{"kind":"A"}}]})";
    catalog.Scan();
    CHECK(catalog.references.size() == 1);
    CHECK(catalog.references.front().Issue(catalog.Registry()).empty());
    const auto talk = catalog.references.front();
    CHECK(talk.file == game / "KitGear/Scenarios/Talk.json" && talk.location.ownerID == "a" && talk.location.routeIndex == 0);
    auto scenario = LoadScenario(talk.file);
    CHECK(MatchesReference(talk,scenario));
    CHECK(talk.location.scenarioID == "Talk" && talk.CanNavigate());
    auto relabeled = talk;
    relabeled.source = "nested / alias";
    CHECK(relabeled.DisplayLocation() != talk.DisplayLocation());
    CHECK(MatchesReference(relabeled,scenario));
    auto other = scenario;
    other.eventID = "Other";
    CHECK(!MatchesReference(talk,other));
    scenario.lines.at("a").routes.clear();
    CHECK(!MatchesReference(talk,scenario));
    catalog.Definitions().front().fields.front().choices = {"B"};
    bool rejected = false;
    try { catalog.Save(); }
    catch (const std::invalid_argument&) { rejected = true; }
    CHECK(rejected && catalog.Dirty());
    catalog.Open();
    CHECK(catalog.Definitions().front().fields.front().choices.size() == 2);
    catalog.Definitions().clear();
    rejected = false;
    try { catalog.Save(); }
    catch (const std::invalid_argument&) { rejected = true; }
    CHECK(rejected && ProjectEvents(game_entry::ProjectData(game)).Find("Test.Choice"));
    std::ofstream(game/"KitGear/Scenarios/Talk.json") << "{";
    rejected = false;
    try { catalog.Save(); }
    catch (const std::invalid_argument&) { rejected = true; }
    CHECK(rejected && !catalog.errors.empty() && ProjectEvents(game_entry::ProjectData(game)).Find("Test.Choice"));
    fs::remove_all(game);
}

void RenameConfirmation()
{
    auto* context = ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {800,600};
    unsigned char* pixels;
    int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels,&width,&height);
    flow_designer::RenameDialog dialog;
    std::string id = "Original";
    auto draw = [&](bool open = false) {
        ImGui::NewFrame();
        ImGui::Begin("Editor");
        if (open) ImGui::OpenPopup(toy::kit::gear::Label("Rename"));
        dialog.Draw("Phase ID",id,[&](const std::string& next) {
            if (next.empty()) throw std::invalid_argument("Empty ID");
            id = next;
        });
        ImGui::End();
        ImGui::Render();
    };
    auto press = [&](ImGuiKey key) {
        io.AddKeyEvent(key,true);
        draw();
        io.AddKeyEvent(key,false);
        draw();
    };
    dialog.value = "Discarded";
    draw(true);
    draw();
    press(ImGuiKey_Escape);
    CHECK(id == "Original");
    dialog.value = "Updated";
    draw(true);
    draw();
    draw();
    press(ImGuiKey_Enter);
    CHECK(id == "Updated");
    ImGui::DestroyContext(context);
}

void IntegratedWorkspace()
{
    using namespace flow_designer;
    using View = Workspace::View;
    const auto source = fs::path(__FILE__).parent_path().parent_path().parent_path() / "Game/OniTaiji/KitGear";
    const auto game = fs::temp_directory_path() / ("FlowWorkspace_" + std::to_string(SDL_GetTicksNS()));
    CHECK(fs::create_directory(game));
    struct Cleanup { fs::path path; ~Cleanup() { std::error_code ec; fs::remove_all(path,ec); } } cleanup{game};
    for (const auto& entry : fs::recursive_directory_iterator(source))
    {
        if (entry.path().extension() != ".json" && entry.path().extension() != ".png") continue;
        auto dest = game / "KitGear" / entry.path().lexically_relative(source);
        fs::create_directories(dest.parent_path());
        fs::copy_file(entry.path(), dest);
    }
    // 本編から独立した、会話割り当て用の二人を作業コピーだけに置く。
    const game_entry::ProjectData paths(game);
    const auto fieldDir = game / "KitGear/Scenes/Field";
    const auto fieldLayout = LoadSceneLayout((fieldDir / "Layout.json").string());
    CHECK(fieldLayout);
    auto withGuests = fieldLayout->desc;
    withGuests.npcs.push_back({.type = "Noriko", .position = Vector3(-8, 0, 8), .targetId = "Noriko1"});
    withGuests.npcs.push_back({.type = "Noriko", .position = Vector3(8, 0, 8), .targetId = "Noriko2"});
    CHECK(SaveSceneLayout(paths, *fieldLayout, withGuests));
    PhaseFile guests;
    guests.Open(paths, fieldDir);
    auto& visit = guests.data.phases.at("MasterEvent");
    visit.SetState("Noriko1", NPCState::Present);
    visit.SetState("Noriko2", NPCState::Present);
    guests.Save(paths, ProjectEvents(paths));
    // テスト用の村人にも新規シナリオを結び付けられるようにする。
    const auto actors = game / "KitGear/Characters";
    auto villager = character::ReadCharacter(actors / "Noriko.json");
    const auto original = villager;
    villager.interaction = character::ReadCharacter(actors / "Master.json").interaction;
    villager.sceneSlots = {{{"Attack.Hit", {{"amount", 19}}, 2}, {SourceKind::Self}}, {{"Character.Damaged"}, {SourceKind::Definition, "Momotaro"}}};
    villager.sceneSlots.push_back({{"Item.Collected"}, {SourceKind::Definition, "Object/Peach"}});
    villager.sceneSlots.push_back({{"Item.Collected"}, {SourceKind::Placement, "Noriko1"}});
    character::SaveCharacter(game_entry::ProjectData(game), actors, villager, &original);
    auto invalid = villager;
    invalid.sceneSlots.back().source.id = "MissingSource";
    bool rejected = false;
    try { character::SaveCharacter(game_entry::ProjectData(game), actors, invalid, &villager); }
    catch (const std::invalid_argument&) { rejected = true; }
    CHECK(rejected && character::ReadCharacter(actors / "Noriko.json").sceneSlots == villager.sceneSlots);
    CHECK(character::ReadCharacter(actors / "Noriko.json").interaction == villager.interaction);
    Workspace work(game, "Definitions/GameFlow.json");
    CHECK(!work.error && work.view == View::Flow && !work.FlowDirty());
    CHECK(work.flow.flow.scenes.at("Title").routes.front().target == "Prologue");
    CHECK(work.flow.flow.scenes.at("Prologue").routes.front().target == "Field");
    auto* ctx = ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {1280,800};
    unsigned char* pixels;
    int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    ImFontBaked* font = nullptr;
    auto draw = [&] {
        ImGui::NewFrame();
        font = ImGui::GetFontBaked();
        work.Draw();
        ImGui::Render();
        CHECK(ImGui::GetDrawData()->TotalVtxCount > 0);
    };
    draw();
    // ゲーム終了後は実行中のシーンに依存せず、保存した判定だけで描画する。
    work.history = std::make_shared<PhaseHistory>();
    work.historyProject = game;
    work.showHistory = true;
    PhaseController run;
    run.Start(ReadPhases(game / "KitGear/Scenes/Field/Phases.json"), "Revisit",
              work.project.CurrentEvents().ProgressUpdates());
    auto& record = work.history->Append("Field", {.name = "OniTaiji.RegionPurified"});
    CHECK(!run.HandleEvent(record.event, true, &record.decision));
    draw();
    draw();
    const auto previousLanguage = toy::kit::gear::GetLanguage();
    for (auto language : {toy::kit::gear::Language::English, toy::kit::gear::Language::Japanese})
    {
        toy::kit::gear::SetLanguage(language);
        draw();
        const auto* title = toy::kit::gear::Label("Phase Designer / Last run history");
        CHECK(ImGui::FindWindowByName(title));
    }
    toy::kit::gear::SetLanguage(previousLanguage);
    using Jump = toy::kit::gear::PhaseJump;
    Jump route{Jump::Target::Transition, "Revisit", "Field", 0, record.decision.state.routes.at(0).route};
    work.FollowLive(route);
    CHECK(!work.error && !work.showHistory && work.view == View::Scene);
    CHECK(work.phases.selected == "Revisit" && work.phases.focusRoute == 0);
    draw();
    CHECK(work.phases.focusRoute == -1 && work.phases.markedRoute == 0);
    route.route.conditions.clear();
    work.FollowLive(route);
    CHECK(work.error && work.phases.focusRoute == -1);
    work.ShowFlow();
    work.showHistory = false;
    work.history.reset();
    auto checkDefinition = [&](Jump::Target target, const char* name, std::string_view child)
    {
        work.FollowLive({target, name});
        draw();
        draw();
        draw();
        CHECK(ctx->OpenPopupStack.Size == 1);
        CHECK(std::ranges::any_of(ctx->Windows, [&](const auto* window)
        {
            return window->Active && std::string_view(window->Name).find(child) != std::string_view::npos;
        }));
        ImGui::ClosePopupToLevel(0, false);
    };
    checkDefinition(Jump::Target::Progress, "PurifiedRegions", "/ProgressKeys");
    checkDefinition(Jump::Target::Event, "OniTaiji.RegionPurified", "/Details");
    checkDefinition(Jump::Target::Event, "Scenario.Finished", "/Details");
    draw();
    // 表示領域を超えるグラフは両軸をスクロールでき、保存対象の座標は変わらない。
    draw();
    ImGuiWindow* canvas = nullptr;
    for (auto* window : ctx->Windows)
        if (window->Active && std::string_view(window->Name).find("/Canvas") != std::string_view::npos)
            canvas = window;
    CHECK(canvas && canvas->ScrollMax.x > 0 && canvas->ScrollMax.y == 0);
    io.DisplaySize = {1000,420};
    draw();
    draw();
    CHECK(canvas->ScrollbarX && canvas->ScrollbarY);
    io.AddMousePosEvent(canvas->InnerRect.GetCenter().x,canvas->InnerRect.GetCenter().y);
    draw();
    io.AddMouseWheelEvent(0,-1);
    draw();
    draw();
    CHECK(canvas->Scroll.y > 0 && work.flow.pan.y < 0);
    ImGui::SetScrollX(canvas,canvas->ScrollMax.x);
    draw();
    CHECK(canvas->Scroll.x > 0 && work.flow.pan.x < 0 && !work.FlowDirty());
    const auto& fieldNode = work.flow.flow.scenes.at("Field");
    io.AddMousePosEvent(canvas->InnerRect.Min.x + canvas->WindowPadding.x + fieldNode.x + work.flow.pan.x + 40,
                        canvas->InnerRect.Min.y + canvas->WindowPadding.y + fieldNode.y + work.flow.pan.y + 12);
    draw();
    io.AddMouseButtonEvent(0,true);
    draw();
    io.AddMouseButtonEvent(0,false);
    draw();
    CHECK(work.flow.selected == "Field" && !work.FlowDirty());
    io.DisplaySize = {1800,900};
    draw();
    draw();
    CHECK(!canvas->ScrollbarX && !canvas->ScrollbarY && !work.FlowDirty());
    io.DisplaySize = {1280,800};
    draw();
    // フェーズ未作成のシーンは、表示だけなら別のシーンへそのまま移動できる。
    const auto titleScene = game / "KitGear/Scenes/Title";
    work.VisitScene(titleScene);
    draw();
    CHECK(!work.error && !work.phases.draft.source && !work.phases.draft.Dirty());
    work.VisitScene(game / "KitGear/Scenes/Field");
    CHECK(!work.pending && work.phases.selected == "Exploration");
    CHECK(!fs::exists(titleScene / "Phases.json"));
    work.VisitScene(titleScene);
    work.phases.Add();
    work.VisitScene(game / "KitGear/Scenes/Field");
    CHECK(work.pending && work.phases.draft.Dirty());
    auto discardTitle = std::exchange(work.pending, {});
    discardTitle();
    work.ShowFlow();
    work.flow.flow.scenes.at("Field").x += 25;
    work.flow.selected = work.flow.openScene = "Field";
    work.flow.pan = {87,12};
    draw();
    CHECK(work.view == View::Scene && work.tree.scope == ScenarioScope::Scene);
    draw();
    // 実際に描画された英数字ラベルの先頭を探してツリーをクリックする。
    auto labelPosition = [&](std::string_view text) -> ImVec2 {
        CHECK(font);
        for (auto* list : ImGui::GetDrawData()->CmdLists)
        {
            // 最上部の作品選択にも同じ作品名があるため、左ペインの描画だけを調べる。
            if (list->CmdBuffer.empty() || list->CmdBuffer.front().ClipRect.y < font->Size) continue;
            const auto& vertices = list->VtxBuffer;
            for (int i = 0; i + 4*int(text.size()) <= vertices.Size; ++i)
            {
                if (vertices[i].pos.x >= 275) continue;
                size_t n = 0;
                for (; n < text.size(); ++n)
                {
                    const auto& uv = vertices[i+4*n].uv;
                    const auto* glyph = font->FindGlyph(text[n]);
                    if (uv.x != glyph->U0 || uv.y != glyph->V0) break;
                }
                if (n == text.size()) return vertices[i].pos;
            }
        }
        throw std::runtime_error("Missing tree label: " + std::string(text));
    };
    auto click = [&](ImVec2 position) {
        io.AddMousePosEvent(position.x+3,position.y+3);
        draw();
        io.AddMouseButtonEvent(0,true);
        draw();
        io.AddMouseButtonEvent(0,false);
        draw();
    };
    // 左ツリーの描画位置とグラフ・出現マトリクスの順序を F9 と照合する。
    const auto progression = work.phases.draft.data.ProgressionOrder();
    CHECK(work.phases.Order() == progression);
    for (size_t i = 1; i < progression.size(); ++i)
    {
        CHECK(labelPosition(progression[i - 1]).y < labelPosition(progression[i]).y);
    }
    auto rootLabel = labelPosition("FlowWorkspace");
    auto sceneLabel = labelPosition("Field");
    auto phaseLabel = labelPosition("MasterEvent");
    CHECK(sceneLabel.x > rootLabel.x && phaseLabel.x > sceneLabel.x);
    click(phaseLabel);
    CHECK(work.view == View::Phase && work.phases.selected == "MasterEvent");
    auto talkLabel = labelPosition("MasterTalk");
    CHECK(talkLabel.x >= phaseLabel.x + font->Size);
    click(talkLabel);
    CHECK(work.view == View::Scenario && work.fromPhase && work.doc.data.eventID == "MasterTalk");
    draw();
    work.Nodes().front().text += "!";
    click(phaseLabel);
    CHECK(work.view == View::Phase && work.doc.Dirty());
    click(sceneLabel);
    CHECK(work.view == View::Scene);
    CHECK(work.phases.selected == "MasterEvent");
    work.phases.matrix = true;
    draw();
    work.phases.Add();
    click(rootLabel);
    CHECK(work.view == View::Flow && work.tree.scope == ScenarioScope::All);
    CHECK(work.flow.pan.x == 87 && work.flow.selected == "Field");
    work.flow.openScene = "Snow";
    work.FollowScene();
    CHECK(work.pending && work.view == View::Flow && work.phases.draft.Dirty());
    work.pending = {};
    work.ChangeGame(game / "Other");
    CHECK(work.pending && work.project.game == game);
    work.pending = {};
    CHECK(work.FlowDirty() && work.phases.draft.Dirty() && work.doc.Dirty());
    work.view = View::Scenario;
    work.Save();
    CHECK(!work.error && !work.doc.Dirty() && work.FlowDirty() && work.phases.draft.Dirty());
    Workspace reopened(game, "Definitions/Scenes/Field/Phases.json");
    CHECK(!reopened.error && reopened.view == View::Scene && !reopened.flowOpened);
    CHECK(reopened.phases.Order().size() == 5 && reopened.phases.draft.data.phases.contains("Revisit"));
    reopened.ShowFlow();
    CHECK(reopened.flow.flow == *work.flow.original);
    // ファイル一覧の先頭に依存せず、保存した台本を論理パスから開く。
    Workspace talk(game, "Definitions/Scenarios" / work.doc.file.filename());
    CHECK(talk.view == View::Scenario && talk.doc.data.eventID == "MasterTalk");
    CHECK(talk.Nodes().front().text == work.Nodes().front().text);
    EventCatalog catalog{game_entry::ProjectData(game)};
    catalog.Open();
    catalog.Scan();
    CHECK(std::ranges::any_of(catalog.references, [&](const auto& ref) {
        return ref.use == EventUse::SceneSlot && ref.name == "Attack.Hit" && ref.location.ownerID == "Noriko"
            && ref.count == 2 && MatchesReference(ref, villager);
    }));
    CHECK(std::ranges::any_of(catalog.references, [](const auto& ref) {
        return ref.use == EventUse::Signal && ref.name == "Interaction.Activated" && ref.location.ownerID == "Master";
    }));
    CHECK(std::ranges::count_if(catalog.references, [](const auto& ref) {
        return ref.use == EventUse::SceneSlot && ref.name == "Interaction.Activated"
            && ref.location.ownerID == "MasterEvent" && ref.location.targetID == "Master";
    }) == 3);
    auto jump = [&](const char* name, const char* filename, const char* node) {
        auto it = std::ranges::find_if(catalog.references, [&](const auto& ref) {
            return ref.name == name && ref.file.filename() == filename && (!node || ref.location.ownerID == node);
        });
        CHECK(it != catalog.references.end());
        talk.FollowReference(*it);
        CHECK(!talk.error && !talk.pending);
        return it->location.ownerID;
    };
    jump("OniTaiji.GoSnow", "GameFlow.json", "Field");
    CHECK(talk.view == View::Flow && talk.flow.selected == "Field");
    jump("Item.Collected", "Phases.json", "Exploration");
    CHECK(talk.view == View::Scene && talk.phases.selected == "Exploration");
    auto line = jump("OniTaiji.GoSnow", "MasterTalk.json", nullptr);
    CHECK(talk.view == View::Scenario && talk.Nodes()[talk.selected].id == line);
    // 師匠の選択肢から発行した通知と、分岐後に表示された行の両方から移動できる。
    {
        EventBus bus;
        bus.Registry() = talk.project.CurrentEvents();
        std::shared_ptr<const ScenarioTrace> emitted, shown;
        auto signal = bus.ConnectSlot("OniTaiji.GoSnow", [&](const Event& e) { emitted = e.scenario; });
        auto display = bus.ConnectSlot("Scenario.LineShown", [&](const Event& e) { shown = e.scenario; });
        ScenarioPlayer player;
        for (int choice : {0, 1})
        {
            player.Play(bus, [choice](const ScenarioLine& row, auto decide)
            {
                decide(row.choices.empty() ? 0 : choice);
            }, talk.doc.data.Build(), {});
            bus.Dispatch();
        }
        CHECK(emitted && emitted->lineID == "offer" && emitted->selection->index == 0);
        CHECK(shown && shown->lineID == "later" && shown->selection->index == 1);
        Workspace live(game, "Definitions/Scenarios/SnowMasterTalk.json");
        live.Nodes().front().text += "!";
        Jump node{.target = Jump::Target::Scenario, .scenario = shown};
        live.FollowLive(node);
        CHECK(live.pending && live.doc.Dirty());
        auto confirm = std::exchange(live.pending, {});
        confirm();
        CHECK(!live.error && live.doc.data.eventID == "MasterTalk" && live.Nodes()[live.selected].id == "later");
        CHECK(live.centerScenario && live.focusRoute == -1);
        live.FollowLive({.target = Jump::Target::ScenarioRoute, .scenario = shown});
        CHECK(live.Nodes()[live.selected].id == "offer" && live.focusRoute == 1);
        live.FollowLive({.target = Jump::Target::ScenarioRoute, .scenario = emitted});
        CHECK(live.focusRoute == 0);
        ImGui::NewFrame();
        live.Draw();
        ImGui::Render();
        CHECK(!live.centerScenario && live.focusRoute == -1);
        CHECK(live.scenarioEditor.inspector.highlightedRoute == 0);
        live.Nodes()[live.selected].choices[0] += "!";
        live.FollowLive({.target = Jump::Target::ScenarioRoute, .scenario = emitted});
        CHECK(live.error && live.doc.Dirty() && !live.pending && live.focusRoute == -1);
        live.FollowLive(node);
        CHECK(!live.error && live.doc.Dirty() && live.Nodes()[live.selected].id == "later");
    }
    // 同じフェーズ名でもシーンを区別し、保存前のトリガーも絞り込みに含める。
    const auto field = game / "KitGear/Scenes/Field";
    const auto snow = game / "KitGear/Scenes/Snow";
    auto visible = [&](ScenarioScope scope, const std::string& id) {
        talk.tree.scope = scope;
        return talk.tree.Visible(id,talk.tree.References(talk.phases));
    };
    talk.VisitBranch(field,"Exploration");
    CHECK(talk.view == View::Phase && talk.tree.scope == ScenarioScope::Phase);
    CHECK(!visible(ScenarioScope::Phase,"MasterTalk"));
    CHECK(visible(ScenarioScope::Scene,"MasterTalk"));
    CHECK(!visible(ScenarioScope::Scene,"SnowMasterTalk"));
    CHECK(visible(ScenarioScope::All,"SnowMasterTalk"));
    CHECK(!visible(ScenarioScope::Unreferenced,"SnowMasterTalk"));
    CHECK(!visible(ScenarioScope::Unreferenced,"Prologue"));
    talk.VisitBranch(game / "KitGear/Scenes/Prologue","Opening","Prologue");
    CHECK(!talk.error && talk.fromPhase && talk.doc.data.eventID == "Prologue");
    CHECK(visible(ScenarioScope::Phase,"Prologue"));
    const auto intro = talk.phases.draft.data;
    CHECK(ParsePhases(PhasesJson(intro)) == intro);
    PhaseController opening;
    opening.Start(intro);
    CHECK(!opening.AdvanceScenario(.7f));
    CHECK(opening.AdvanceScenario(.11f) == "Prologue");
    CHECK(!opening.AdvanceScenario(1.f));
    opening.Start(intro);
    CHECK(opening.AdvanceScenario(.8f) == "Prologue");
    talk.VisitBranch(snow,"MasterEvent","SnowMasterTalk");
    CHECK(!talk.error && talk.doc.data.eventID == "SnowMasterTalk" && talk.fromPhase);
    CHECK(talk.phases.draft.file.parent_path() == snow);
    CHECK(visible(ScenarioScope::Phase,"SnowMasterTalk"));
    CHECK(!visible(ScenarioScope::Phase,"MasterTalk"));
    talk.VisitBranch(field,"MasterEvent");
    CHECK(!talk.error && talk.view == View::Phase);
    talk.VisitBranch(field,"MasterEvent","MasterTalk");
    CHECK(talk.view == View::Scenario && talk.fromPhase && talk.doc.data.eventID == "MasterTalk");
    talk.VisitBranch(field,"MasterEvent");
    const auto speakers = ScenarioTree::Speakers(talk.phases);
    CHECK(std::ranges::find(speakers,"Master") == speakers.end());
    CHECK(std::ranges::find(speakers,"Noriko1") != speakers.end());
    talk.CreateScenario("VillageTalk","Noriko1");
    CHECK(!talk.error && talk.fromPhase && talk.doc.Dirty() && talk.phases.draft.Dirty());
    CHECK(visible(ScenarioScope::Phase,"VillageTalk"));
    CHECK(!fs::exists(talk.doc.file));
    talk.VisitBranch(snow,"MasterEvent","SnowMasterTalk");
    CHECK(talk.pending && talk.doc.data.eventID == "VillageTalk" && talk.phases.draft.file.parent_path() == field);
    talk.pending = {};
    talk.Nodes().front().text = "Welcome";
    talk.Save();
    CHECK(!talk.error && !talk.doc.Dirty() && talk.phases.draft.Dirty());
    // 保存済み台本が外部で変更された場合、参照先の不正な発行を検出し、フェーズを書き換えない。
    const auto before = ReadPhases(talk.phases.draft.file);
    auto invalidTalk = talk.doc.data;
    invalidTalk.nodes.front().routes.front().emission = EventEmissionDesc{"Missing.Event"};
    std::ofstream(talk.doc.file) << ScenarioJson(invalidTalk);
    bool refused = false;
    try { talk.phases.draft.Save(talk.project.Paths(), talk.project.CurrentEvents()); }
    catch (const std::invalid_argument& e) {
        refused = std::string(e.what()).find("VillageTalk") != std::string::npos;
    }
    CHECK(refused && talk.phases.draft.Dirty() && ReadPhases(talk.phases.draft.file) == before);
    std::ofstream(talk.doc.file) << ScenarioJson(talk.doc.data);
    talk.phases.draft.Save(talk.project.Paths(), talk.project.CurrentEvents());
    talk.tree.Refresh(talk.phases, talk.project.Paths());
    CHECK(talk.tree.errors.empty() && talk.tree.saved.contains(snow));
    // リンクに差し替わったフェーズ定義は読まず、対象シーンのエラーにする。
    {
        const auto file = snow / "Phases.json", moved = snow / "Phases.moved";
        fs::rename(file, moved);
        std::error_code linkError;
        fs::create_symlink(fs::absolute(moved), file, linkError);
#ifdef _WIN32
        // リンク作成権限がない場合も、通常ファイル以外の拒否と復旧を検証する。
        if (linkError == std::error_code(ERROR_PRIVILEGE_NOT_HELD, std::system_category()))
        {
            CHECK(fs::create_directory(file));
            linkError.clear();
        }
#endif
        if (linkError)
        {
            throw fs::filesystem_error("create_symlink", moved, file, linkError);
        }
        CHECK(!talk.project.Paths().IsSceneDestination(file, DefinitionPaths::SceneFile::Phases));
        talk.tree.Refresh(talk.phases, talk.project.Paths());
        CHECK(talk.tree.errors.contains(snow) && !talk.tree.saved.contains(snow));
        fs::remove(file);
        fs::rename(moved, file);
        talk.tree.Refresh(talk.phases, talk.project.Paths());
        CHECK(talk.tree.errors.empty() && talk.tree.saved.contains(snow));
    }
    talk.VisitBranch(snow,"MasterEvent");
    CHECK(!visible(ScenarioScope::Unreferenced,"VillageTalk"));
    talk.VisitBranch(field,"MasterEvent","VillageTalk");
    CHECK(!talk.error && talk.Nodes().front().text == "Welcome");
    talk.ReloadScenario();
    CHECK(talk.fromPhase && talk.revealBranch && talk.phases.selected == "MasterEvent");
    CHECK(talk.doc.data.eventID == "VillageTalk" && !talk.doc.Dirty());
    talk.VisitBranch(field,"MasterEvent");
    talk.CreateScenario("DraftTalk","Noriko2");
    auto& draftTalk = talk.phases.Phases().at("MasterEvent").events.back();
    draftTalk.playerRole = "Hero";
    CHECK(talk.phases.draft.Dirty());
    talk.VisitBranch(field,"MasterEvent","MasterTalk");
    CHECK(talk.pending);
    auto discard = std::exchange(talk.pending,{});
    discard();
    CHECK(!talk.phases.draft.Dirty() && talk.doc.data.eventID == "MasterTalk");
    CHECK(!fs::exists(game/"KitGear/Scenarios/DraftTalk.json"));
    auto copy = talk.phases.draft;
    copy.LinkDraft("MasterEvent",{"Noriko2","DraftTalk"});
    copy.RenamePhase("MasterEvent","Renamed");
    auto& rows = copy.data.phases.at("Renamed").events;
    copy.data.phases.at("Exploration").events.push_back(rows.back());
    copy.MoveTriggerUp("Renamed",2);
    copy.RemoveTrigger("Renamed",0);
    copy.DiscardDraft();
    CHECK(rows.size() == 1 && rows.front().scenario == "VillageTalk");
    CHECK(copy.data.phases.at("Exploration").events.size() == 1);
    copy.LinkDraft("Renamed",{"Noriko2","DraftTalk"});
    rows.back().scenario = "MasterTalk";
    copy.DiscardDraft();
    CHECK(rows.size() == 2 && rows.back().scenario == "MasterTalk");
    // 実データの複製で、台本だけを変更して Gear と一括検証の診断を照合する。
    const auto snapshot = ReadScenarios(talk.project.Paths());
    auto& offer = talk.doc.data.nodes.at(talk.doc.data.Find("offer"));
    offer.routes.front().emission->scope = EventScope::Phase;
    talk.Save();
    CHECK(!talk.error && !talk.doc.Dirty());
    CHECK(!snapshot.definitions.at("MasterTalk").lines.at("offer").routes.front().emission->scope);
    auto saved = ReadFlowProject(game_entry::ProjectData(game));
    const auto registry = ProjectEvents(game_entry::ProjectData(game));
    saved.Validate(registry);
    catalog.Scan();
    auto warnings = [&](const auto& links) {
        std::vector<std::string> result;
        for (const auto& link : links)
            if (auto message = link.Warning(registry); !message.empty()) result.push_back(message);
        return result;
    };
    auto messages = warnings(saved.ScenarioTransitions());
    CHECK(messages.size() == 1 && messages == warnings(catalog.transitions));
    CHECK(messages.front().find("Field/MasterEvent") != std::string::npos);
    CHECK(messages.front().find("MasterTalk/offer") != std::string::npos);
    CHECK(messages.front().find("OniTaiji.GoSnow") != std::string::npos);
    talk.VisitBranch(field,"MasterEvent","MasterTalk");
    talk.phases.Phases().at("MasterEvent").events.clear();
    talk.ReloadScenario();
    CHECK(!talk.fromPhase && talk.tree.scope == ScenarioScope::All);
    const auto fresh = game / "Other";
    fs::create_directories(fresh / "KitGear/Scenes/Intro");
    Workspace empty(fresh, "Definitions/GameFlow.json");
    CHECK(empty.FlowDirty() && empty.flow.flow.scenes.contains("Intro"));
    empty.flow.openScene = "Intro";
    empty.FollowScene();
    CHECK(empty.view == View::Scene && !empty.phases.draft.Dirty());
    CHECK(!fs::exists(empty.phases.draft.file) && !fs::exists(empty.flow.File()));
    ImGui::DestroyContext(ctx);
}

void PhaseEditing()
{
    using namespace flow_designer;
    const auto root = fs::path(__FILE__).parent_path().parent_path().parent_path() / "Game/OniTaiji/KitGear";
    const auto entries = ReadScenarios(game_entry::ProjectData(root.parent_path())).files;
    PhaseEditor editor;
    editor.ScanScenes(game_entry::ProjectData(root.parent_path()));
    editor.Open(game_entry::ProjectData(root.parent_path()), root / "Scenes/Field");
    CHECK(editor.Order().size() == 5 && editor.selected == "Exploration");
    CHECK(editor.draft.source && ParsePhases(*editor.draft.source) == editor.draft.data);
    CHECK(LoadPhases(editor.draft.file) == editor.draft.data);
    auto* context = ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {1100, 800};
    unsigned char* pixels;
    int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    gear::EventPanel panel;
    studio::Project project{root.parent_path()};
    for (const auto& id : editor.Order())
    {
        editor.Select(id);
        ImGui::NewFrame();
        ImGui::SetNextWindowSize({1000, 700});
        ImGui::Begin("Phase editor");
        ImGui::OpenPopup(gear::Label("Event definitions"));
        panel.Draw(project);
        CHECK(panel.Registry().Find("OniTaiji.GoSnow"));
        ImGui::BeginChild("Graph",{550,0});
        if (id == "Exploration")
        {
            editor.Graph();
        }
        else
        {
            PhaseStateTable{editor.draft}.Matrix();
        }
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("Inspector",{0,0});
        editor.Transitions(ScenarioEventsForTests(), project.Paths());
        editor.ScenarioTriggers(entries);
        ImGui::EndChild();
        ImGui::End();
        ImGui::Render();
        CHECK(ImGui::GetDrawData()->TotalVtxCount > 0);
        CHECK(!editor.draft.Dirty());
    }
    ImGui::DestroyContext(context);
    const auto beforeAdd = editor.Order().size();
    editor.Add();
    CHECK(editor.Order().size() == beforeAdd + 1 && editor.draft.Dirty());

    const auto temp = fs::temp_directory_path() / ("PhaseEditing_" + std::to_string(SDL_GetTicksNS()));
    const toy::kit::DefinitionPaths phasePaths(temp, {temp, {}});
    const auto scene = temp / "Scenes/Field";
    fs::create_directories(temp);
    fs::copy(root / "Scenarios", temp / "Scenarios", fs::copy_options::recursive);
    fs::create_directories(temp / "Characters");
    const auto master = character::ReadCharacter(root / "Characters/Master.json");
    character::SaveCharacter(phasePaths, temp / "Characters", master);
    CHECK(character::ReadCharacter(temp / "Characters/Master.json") == master);
    fs::create_directories(scene);
    fs::create_directories(temp / "Objects");
    fs::copy(root / "Items", temp / "Items", fs::copy_options::recursive);
    fs::create_directories(temp / "Textures/Items");
    fs::copy_file(root / "Textures/Items/Peach.png", temp / "Textures/Items/Peach.png");
    fs::copy_file(root / "Objects/Peach.json", temp / "Objects/Peach.json");
    fs::copy_file(root / "Scenes/Field/Layout.json",scene / "Layout.json");
    auto source = LoadSceneLayout((scene / "Layout.json").string());
    CHECK(source);
    auto layout = source->desc;
    layout.npcs.push_back({.type = "Noriko", .position = Vector3(-8, 0, 8), .targetId = "Noriko1"});
    layout.npcs.push_back({.type = "Noriko", .position = Vector3(8, 0, 8), .targetId = "Noriko2"});
    layout.dropPools.front().object = "Object/Missing";
    CHECK(!SaveSceneLayout(phasePaths, *source, layout));
    layout.dropPools.front().object = "Object/Peach";
    layout.spawners.front().sampleCount = 4;
    CHECK(SaveSceneLayout(phasePaths, *source, layout));
    const auto saved = LoadSceneLayout(source->path);
    CHECK(saved && saved->desc == layout);
    CHECK(!SaveSceneLayout(phasePaths, *source, source->desc));
    CHECK(LoadSceneLayout(source->path)->desc == layout);
    PhaseDraft draft;
    draft.Open(phasePaths, scene);
    CHECK(!draft.Dirty() && !draft.source && draft.data.initial == "Start");
    // 初期値をそのまま保存しても、初回はファイルを作成する。
    const auto intro = temp / "Scenes/Intro";
    fs::create_directories(intro);
    PhaseDraft initial;
    initial.Open(phasePaths, intro);
    initial.Save(phasePaths, ScenarioEventsForTests());
    CHECK(initial.source && !initial.Dirty());
    initial.Open(phasePaths, intro);
    CHECK(initial.source && initial.data == draft.data && !initial.Dirty());
    const SceneAudioDesc music{BGMMode::Play, "Definitions/BGM/Boss.ogg", .65f, 1.5f};
    auto& start = draft.data.phases.at("Start");
    CHECK(start.type == PhaseType::Gameplay);
    start.type = PhaseType::Story;
    CHECK(draft.Dirty());
    start.bgm = music;
    CHECK(draft.Dirty());
    start.spawners = {{"BunnyCamp", SpawnerState::Once}, {"CactoroCamp", SpawnerState::Once}};
    start.interactions["Object/Peach"] = true;
    draft.Save(phasePaths, ScenarioEventsForTests());
    draft.Open(phasePaths, scene);
    CHECK(draft.data.phases.at("Start").type == PhaseType::Story);
    CHECK(draft.data.phases.at("Start").bgm == music);
    CHECK(!draft.Dirty());
    draft.data.Rename("Start", "Temp");
    CHECK(draft.Dirty());
    draft.data.Rename("Temp", "Start");
    CHECK(!draft.Dirty());
    draft.Save(phasePaths, ScenarioEventsForTests());
    CHECK(!fs::exists(scene / "Phases.json.bak01"));
    auto rejects = [](auto action) {
        try { action(); }
        catch (const std::exception&) { return true; }
        return false;
    };
    fs::copy_file(root / "Scenes/Field/Phases.json",draft.file,fs::copy_options::overwrite_existing);
    CHECK(rejects([&] { draft.Save(phasePaths, ScenarioEventsForTests()); }));
    draft.Open(phasePaths, scene);
    CHECK(rejects([&] { draft.data.Remove("MasterEvent"); }));
    CHECK(rejects([&] { draft.data.Remove("Exploration"); }));
    CHECK(rejects([&] { draft.data.Rename("MasterEvent","Exploration"); }));
    draft.data.Rename("Exploration","Field");
    draft.data.Rename("MasterEvent","Talk");
    CHECK(draft.data.initial == "Field");
    auto& route = draft.data.phases.at("Field").transitions.at(0);
    CHECK(route.next == "MidBoss");
    CHECK(draft.data.phases.at("MidBoss").transitions.at(0).next == "Talk");
    route.when.count = 0;
    CHECK(rejects([&] { draft.Save(phasePaths, ScenarioEventsForTests()); }));
    route.when.count = 1;
    auto& talk = draft.data.phases.at("Talk");
    talk.SetState("OldCamp",SpawnerState::Active);
    CHECK(draft.UnknownTargets(talk,true) == std::vector<std::string>{"OldCamp"});
    CHECK(rejects([&] { draft.Save(phasePaths, ScenarioEventsForTests()); }));
    talk.SetState("OldCamp",SpawnerState::Inactive);
    CHECK(draft.UnknownTargets(talk,true).empty());
    talk.SetState("Master",NPCState::Absent);
    CHECK(rejects([&] { draft.Save(phasePaths, ScenarioEventsForTests()); }));
    talk.SetState("Master",NPCState::Present);
    talk.SetState("Noriko1", NPCState::Present);
    talk.SetState("Noriko2", NPCState::Present);
    talk.SetState("Noriko1",NPCState::Absent);
    talk.SetState("BunnyCamp",SpawnerState::Once);
    CHECK(rejects([&] { draft.Save(phasePaths, ScenarioEventsForTests()); }));
    talk.SetState("BunnyCamp",SpawnerState::Inactive);
    auto& condition = draft.data.phases.at("Revisit").transitions.at(0).conditions.at(0);
    condition.key.clear();
    CHECK(rejects([&] { draft.Save(phasePaths, ScenarioEventsForTests()); }));
    condition.key = "UnknownRegions";
    CHECK(rejects([&] { draft.Save(phasePaths, ScenarioEventsForTests()); }));
    const auto events = ScenarioEventsForTests();
    CHECK(events.ProgressKeys().at("PurifiedRegions") == "浄化済み地域数");
    condition.key = events.ProgressKeys().find("PurifiedRegions")->first;
    condition.value = 2;
    auto& fieldRoutes = draft.data.phases.at("Field").transitions;
    PhaseTransition checkGoal{"MidBoss", {"Test.Done"}};
    checkGoal.conditions.push_back({"Peaches", ProgressCondition::Comparison::Unset, 0,
                                    ProgressCondition::Source::Objective});
    fieldRoutes.push_back(checkGoal);
    fieldRoutes.front().objective = "Other";
    CHECK(rejects([&] { draft.Save(phasePaths, ScenarioEventsForTests()); }));
    fieldRoutes.front().objective = "Peaches";
    CHECK(rejects([&] { draft.Save(toy::kit::DefinitionPaths(temp, {temp, {{"Scenarios", "Missing"}}}), ScenarioEventsForTests()); }));
    draft.Save(phasePaths, ScenarioEventsForTests());
    CHECK(fs::exists(scene / "Phases.json.bak01"));
    draft.Open(phasePaths, scene);
    CHECK(draft.data.phases.at("Field").transitions[0].when.count == 1);
    CHECK(draft.data.phases.at("Field").transitions.back() == checkGoal);
    const auto& savedCondition = draft.data.phases.at("Revisit").transitions.at(0).conditions.at(0);
    CHECK(savedCondition.key == "PurifiedRegions" && savedCondition.value == 2);
    CHECK(savedCondition.comparison == ProgressCondition::Comparison::AtLeast);
    CHECK(draft.data.phases.at("Field").spawners.at("BunnyCamp") == SpawnerState::Once);
    CHECK(!draft.data.phases.at("Talk").npcs.contains("Noriko1"));
    CHECK(draft.data.phases.at("Talk").npcs.at("Noriko2") == NPCState::Present);
    draft.data.phases.at("MidBoss").transitions.clear();
    draft.data.Remove("Talk");
    draft.Save(phasePaths, ScenarioEventsForTests());
    fs::remove_all(temp);
}

void Scenarios()
{
    const auto dir = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path()
        / "Game/OniTaiji/KitGear/Scenarios";
    const auto catalog = SceneDefinitionResolver(game_entry::ProjectData(dir.parent_path().parent_path()), "Field").Scenarios();
    const auto& intro = catalog.Get("Prologue");
    const auto& opening = intro.lines.at(intro.start);
    CHECK(opening.speaker.empty() && opening.camera && opening.environment == "Default");
    CHECK(opening.camera->position == "OpeningEye" && opening.camera->actor == "Master");
    CHECK(opening.camera->marker.empty() && opening.camera->duration == 0.f);
    CHECK(intro.lines.at("peach").camera.value().position == "RiverEye");
    CHECK(intro.lines.at("gift").camera.value().position == "HomeEye");
    CHECK(intro.lines.at("departure").environment == "TrailRain");
    CHECK(intro.lines.at("growth").routes.at(0).next == "curse");
    CHECK(intro.lines.at("farewell").environment == "Clear");
    CHECK(intro.lines.at("farewell").environmentDuration == 2.5f);
    CHECK(intro.lines.at("farewell").routes.at(0).next == "keep");
    CHECK(intro.lines.at("keep").speaker == "師匠");
    const auto& victory = catalog.Get("OniVictory");
    const auto& lastWords = victory.lines.at(victory.start);
    CHECK(lastWords.speaker == "羅刹丸");
    const auto& clear = victory.lines.at(lastWords.routes.at(0).next);
    CHECK(clear.speaker == "師匠" && clear.routes.at(0).next == "home");
    const auto& ending = catalog.Get("Homecoming");
    auto currentLine = ending.start;
    for (const auto* speaker : {"翡翠", "犬丸", "師匠", "桃太郎", "猿吉", "桃太郎", ""})
    {
        const auto& line = ending.lines.at(currentLine);
        CHECK(line.speaker == speaker && line.choices.empty() && line.routes.size() == 1);
        currentLine = line.routes.front().next;
    }
    CHECK(ending.lines.at(currentLine).text == "めでたし、めでたし。");
    CHECK(ending.lines.at(currentLine).routes.at(0).next.empty());
    const auto& solo = catalog.Get("MasterNight");
    const auto& night = solo.lines.at(solo.start);
    CHECK(night.camera && night.camera->actor == "Master");
    const auto& mark = solo.lines.at(night.routes.at(0).next);
    CHECK(mark.text.find("黒い印") != std::string::npos);
    const auto& fading = solo.lines.at(mark.routes.at(0).next);
    const auto& freedom = solo.lines.at(fading.routes.at(0).next);
    CHECK(freedom.speaker == "師匠" && freedom.camera && freedom.camera->position == "MasterMoonlight");
    const auto& apology = solo.lines.at(freedom.routes.at(0).next);
    CHECK(apology.environment == "Apology" && apology.environmentDuration == 0.4f);
    const auto lighting = ParseScenarioDocument(R"({"eventID":"Light","start":"a","nodes":[
        {"id":"a","text":"x","environment":{"id":"Evening","duration":0.4}}]})");
    CHECK(ParseScenarioDocument(ScenarioJson(lighting)) == lighting);
    CHECK(apology.speaker == "師匠" && apology.routes.at(0).next.empty());
    CHECK(ending.lines.at("bundle").text.find("帰りの分") != std::string::npos);
    const auto& conversation = intro.lines.at("bundle");
    CHECK(conversation.camera && conversation.camera->position == "Departure");
    CHECK(!conversation.environment);
    const auto& camera = intro.lines.at("dumplings").camera;
    CHECK(camera && camera->position == "HeroCloseUp" && camera->actor == "Momotaro");
    CHECK(camera->marker == "Camera" && camera->offset[1] == 0.f && camera->duration == .65f);
    const auto& master = intro.lines.at("share").camera;
    CHECK(master && master->actor == "Master" && master->marker == "Camera");
    CHECK(intro.lines.at("farewell").camera->offset[1] == -.55f);
    const auto atOrigin = ParseScenario(R"({"eventID":"Old","start":"a","nodes":[
        {"id":"a","text":"x","camera":{"position":"Cam","lookAt":{"actor":"A"}}}]})");
    CHECK(atOrigin.lines.at("a").camera->offset[1] == 0.f);
    const auto& talk = catalog.Get("MasterTalk");
    const auto checkRecruitment = [](const auto& scenario, const std::string& name, const std::string& travel)
    {
        auto id = scenario.start;
        bool freed{}, offered{}, pledged{}, joined{};
        for (size_t i = 0; i < scenario.lines.size() && id != travel; ++i)
        {
            const auto& line = scenario.lines.at(id);
            CHECK(line.choices.empty() && line.routes.size() == 1);
            if (line.text.find("呪い") != std::string::npos)
            {
                freed = true;
            }
            if (line.speaker == "桃太郎" && line.text.find("きびだんご") != std::string::npos)
            {
                CHECK(freed);
                offered = true;
            }
            if (offered && line.speaker == name)
            {
                pledged = true;
            }
            if (line.text == name + "が仲間になった！")
            {
                CHECK(pledged && !joined);
                joined = true;
            }
            id = line.routes.front().next;
        }
        CHECK(joined && id == travel);
    };
    checkRecruitment(talk, "犬丸", "offer");
    const auto& offer = talk.lines.at("offer");
    CHECK(offer.choices.size() == 2);
    CHECK(offer.defaultChoice == 1 && offer.choices.at(offer.defaultChoice) == "まだ行かない");
    CHECK(offer.routes.at(0).emission->event == "OniTaiji.GoSnow");
    const auto& later = talk.lines.at(offer.routes.at(1).next);
    CHECK(later.routes.front().next.empty() && !later.routes.front().emission);

    const auto& snow = catalog.Get("SnowMasterTalk");
    checkRecruitment(snow, "翡翠", "return");
    const auto& back = snow.lines.at("return");
    const auto& mountain = catalog.Get("MountainMasterTalk");
    checkRecruitment(mountain, "猿吉", "summit");
    const auto& summit = mountain.lines.at("summit");
    for (const auto* line : {&back, &summit})
    {
        CHECK(line->speaker == "師匠" && line->choices.size() == 2);
        CHECK(line->defaultChoice == 1 && line->choices.at(1) == "まだ行かない");
        CHECK(!line->routes.at(1).emission && line->routes.at(1).next == "stay");
    }
    CHECK(back.routes.at(0).emission->event == "OniTaiji.GoMountain");
    CHECK(summit.routes.at(0).emission->event == "OniTaiji.GoOnigashima");
    for (const auto* scenario : {&snow, &mountain})
    {
        const auto& stay = scenario->lines.at("stay");
        CHECK(!stay.routes.front().emission && stay.routes.front().next.empty());
    }

    CHECK(intro.start == "story" && opening.routes.front().next == "chores");
    // 読み直しの自己ループは廃止したシーンに依存せず検査する。
    const auto story = ParseScenario(R"({"eventID":"Retry","start":"a","nodes":[
        {"id":"a","text":"text","choices":[{"text":"continue"},{"text":"again","next":"a"}]}]})");
    const auto& narration = story.lines.at(story.start);
    CHECK(narration.Message() == narration.text);
    CHECK(!narration.routes.at(0).emission);
    CHECK(narration.routes.at(1).next == story.start);

    for (auto nodes : {
             R"([{"id":"a","text":"x","camera":{"position":"Cam","lookAt":{"actor":"A"},"duration":-1}}])",
        R"([{"id":"a","text":"x","camera":{"position":"Cam","lookAt":{"actor":"A","offset":[1,2]}}}])",
        R"([{"id":"a","text":"x","camera":{"position":"Cam","lookAt":{"actor":""}}}])",
        R"([{"id":"a","text":"x","environment":{"id":"../Night"}}])",
        R"([{"id":"a","text":"x","environment":{"id":""}}])",
        R"([{"id":"a","text":"x","next":"missing"}])",
        R"([{"id":"a","text":"x"},{"id":"a","text":"y"}])",
        R"([{"id":"a","text":"x","choices":[]}])",
        R"([{"id":"a","text":"x","defaultChoice":0}])",
        R"([{"id":"a","text":"x","choices":[{"text":"yes"}],"defaultChoice":-1}])",
        R"([{"id":"a","text":"x","choices":[{"text":"yes"}],"defaultChoice":1}])",
        R"([{"id":"a","text":"x","choices":[{"text":"yes"}],"defaultChoice":0.5}])",
        R"([{"id":"a","text":"x","next":"a","signal":"done"}])",
        R"([{"id":"a","text":"x","speker":"A"}])",
        R"([{"id":"a","text":"x","camera":{"position":"Cam","lookAt":{"actor":"A"},"durration":1}}])",
        R"([{"id":"a","text":"x","camera":{"position":"Cam","lookAt":{"actor":"A","offest":[1,2,3]}}}])",
        R"([{"id":"a","text":"x","environment":{"id":"Night","blend":1}}])",
        R"([{"id":"a","text":"x","choices":[{"text":"yes","nxt":"a"}]}])"})
    {
        bool rejected = false;
        try
        {
            ParseScenario(std::string(R"({"eventID":"Test","start":"a","nodes":)") + nodes + "}");
        }
        catch (const std::exception&)
        {
            rejected = true;
        }
        CHECK(rejected);
    }
}

void ScenarioEvents()
{
    namespace fs = std::filesystem;
    const auto assets = fs::temp_directory_path() / ("ScenarioEvents_" + std::to_string(SDL_GetTicksNS()));
    const auto dir = assets / "KitGear/Scenarios/Field";
    fs::create_directories(dir);
    const auto file = dir / "renamed.json";
    std::ofstream(file) << R"({"eventID":"Talk","start":"a","nodes":[{"id":"a","text":"Hello"}]})";

    // 編集で保持する原文は解析に使った内容と一致し、読み込み失敗時は更新しない。
    std::optional<std::string> source;
    auto document = ReadScenarioDocument(file, source);
    CHECK(source && ParseScenarioDocument(*source) == document);
    const auto original = source;
    const auto bad = assets / "Invalid.json";
    std::ofstream(bad) << "{";
    const auto fails = [](auto read) {
        try { read(); }
        catch (const std::exception&) { return true; }
        return false;
    };
    CHECK(fails([&] { ReadScenarioDocument(bad, source); }));
    CHECK(source == original);
    CHECK(fails([&] { LoadPhases(bad, &source); }));
    CHECK(source == original);
    CHECK(fails([&] { LoadFlow(bad); }));
    CHECK(!LoadFlow(assets / "GameFlow.json"));
    CHECK(!LoadPhases(assets / "Phases.json", &source) && !source);
    const SceneDefinitionResolver resolver(game_entry::ProjectData(assets), "Field");
    auto catalog = resolver.Scenarios();
    toy::Application app;
    Body npc(app);
    EventBus bus;
    bus.Registry().Register({"Test.Talk"});
    auto* trigger = npc.CreateEventTrigger(bus, {.event = bus.Registry().Make("Test.Talk")});
    std::string message;
    auto connection = bus.ConnectSlot("Test.Talk", [&](const Event&)
    {
        const auto& scenario = catalog.Get("Talk");
        message = scenario.lines.at(scenario.start).Message();
    });
    CHECK(trigger->Fire() && message.empty());
    bus.Dispatch();
    CHECK(message == "Hello");

    auto unavailable = [&](const char* id)
    {
        try
        {
            catalog.Get(id);
        }
        catch (const std::runtime_error&)
        {
            return true;
        }
        return false;
    };
    CHECK(unavailable("renamed"));
    fs::copy_file(file, dir.parent_path() / "other.json");
    std::ofstream(dir / "bad.json") << "{";
    std::ofstream(dir / "valid.json") << R"({"eventID":"Other","start":"a","nodes":[{"id":"a","text":"Valid"}]})";
    const auto resolved = ReadScenarios(resolver.Paths());
    CHECK(resolved.files.size() == 4 && resolved.definitions.size() == 1);
    CHECK(resolved.definitions.contains("Other"));
    CHECK(!resolved.files.front().error.empty() && resolved.files.front().id.empty());
    CHECK(resolved.files[1].id == "Other" && resolved.files[1].error.empty());
    CHECK(resolved.files[2].error == "Duplicate eventID" && resolved.files[3].error == "Duplicate eventID");
    CHECK(catalog.Contains("Talk") && !catalog.Contains("Other"));
    catalog = resolver.Scenarios();
    CHECK(unavailable("Talk") && catalog.Contains("Other"));
    fs::remove_all(assets);
    ScenarioCatalog code;
    code.Register(catalog.Get("Other"));
    bool duplicate = false;
    try { code.Register(catalog.Get("Other")); }
    catch (const std::invalid_argument&) { duplicate = true; }
    CHECK(duplicate && code.Get("Other").lines.at("a").text == "Valid");
    CHECK(!resolver.Scenarios().Contains("Other"));

    for (auto json : {
             R"({"start":"a","nodes":[{"id":"a","text":"Hello"}]})",
        R"({"eventID":"","start":"a","nodes":[{"id":"a","text":"Hello"}]})",
        R"({"eventID":"Talk","start":"a","nodes":[{"id":"a","text":"Hello"}],"extra":1})"})
    {
        bool rejected = false;
        try
        {
            ParseScenario(json);
        }
        catch (const std::exception&)
        {
            rejected = true;
        }
        CHECK(rejected);
    }
}

void ScenarioCameraEditing()
{
    using namespace flow_designer;
    const auto assets = fs::path(__FILE__).parent_path().parent_path().parent_path() / "Game/OniTaiji";
    auto options = CameraOptions::Scan(game_entry::ProjectData(assets));
    const auto& markers = options.scenes.at("Prologue");
    CHECK(std::find(markers.begin(), markers.end(), "HeroCloseUp") != markers.end());
    CHECK(options.actors.at("Momotaro").markers.front() == "Camera");
    CHECK(options.actors.at("Master").markers.front() == "Camera");
    CHECK(options.ActorsFor("Prologue").size() == 2);
    CHECK(options.ActorsFor("Prologue").at("Momotaro").markers.front() == "Camera");
    CHECK(options.ActorsFor("Field").size() == options.actors.size());

    const auto dir = fs::temp_directory_path() / ("CameraEdit_" + std::to_string(SDL_GetTicksNS()));
    const toy::kit::DefinitionPaths scenarioPaths(dir.parent_path(), {dir.parent_path(), {{"Scenarios", dir.filename()}}});
    fs::create_directories(dir);
    const auto file = dir / "Prologue.json";
    fs::copy_file(assets / "KitGear/Scenarios/Prologue.json", file);
    toy::kit::ScenarioFile draft;
    draft.Open(scenarioPaths, file);
    CHECK(!draft.Dirty());
    auto& node = draft.data.nodes[draft.data.Find("dumplings")];
    auto& camera = *node.camera;
    camera.position = "MasterCloseUp";
    options.ChangeActor(camera, "Master");
    CHECK(camera.marker == "Camera");
    camera.duration = 0.25;
    camera.offset = {0, .2f, 0};
    draft.Save(scenarioPaths, ScenarioEventsForTests());
    const auto saved = LoadScenario(file);
    const auto& cue = saved.lines.at("dumplings").camera;
    CHECK(cue && cue->actor == "Master" && cue->position == "MasterCloseUp");
    CHECK(cue->marker == "Camera" && cue->duration == .25f && cue->offset[1] == .2f);
    CHECK(saved.lines.at("farewell").camera->actor == "Momotaro");
    options.casts["Prologue"]["Master"] = {"Other", {"Head"}};
    options.ChangeActor(camera, "Master", "Prologue");
    CHECK(camera.actor == "Master" && camera.marker.empty());
    camera.marker = "Camera";
    options.actors["Other"] = {};
    options.ChangeActor(camera, "Other");
    CHECK(camera.marker.empty());
    node.camera.reset();
    draft.Save(scenarioPaths, ScenarioEventsForTests());
    CHECK(!LoadScenario(file).lines.at("dumplings").camera);
    fs::remove_all(dir);
}

void ScenarioEditing()
{
    namespace fs = std::filesystem;
    using namespace flow_designer;
    const auto dir = fs::temp_directory_path() / ("ScenarioEdit_" + std::to_string(SDL_GetTicksNS()));
    const toy::kit::DefinitionPaths scenarioPaths(dir.parent_path(), {dir.parent_path(), {{"Scenarios", dir.filename()}}});
    fs::create_directories(dir / "Field");
    const auto file = dir / "Field/renamed.json";
    const auto source = fs::path(__FILE__).parent_path().parent_path().parent_path() /
        "Game/OniTaiji/KitGear/Scenarios/MasterTalk.json";
    fs::copy_file(source, file);
    auto entries = ReadScenarios(scenarioPaths).files;
    CHECK(entries.size() == 1 && entries[0].id == "MasterTalk" && entries[0].error.empty());
    toy::kit::ScenarioFile draft;
    draft.Open(scenarioPaths, entries.front().file);
    CHECK(ParseScenarioDocument(ScenarioJson(draft.data)) == draft.data);
    auto rejects = [](auto action) {
        try
        {
            action();
        }
        catch (const std::exception&)
        {
            return true;
        }
        return false;
    };
    CHECK(!draft.Dirty());
    const toy::kit::DefinitionPaths otherPaths(dir, {dir, {}});
    CHECK(rejects([&] { draft.Save(otherPaths, ScenarioEventsForTests()); }));
    CHECK(rejects([&] { draft.data.Remove(draft.data.Find("later")); }));
    CHECK(rejects([&] { draft.data.Rename(draft.data.Find("ask"), "tracks"); }));
    draft.data.Rename(draft.data.Find("tracks"), "opening");
    draft.data.Rename(draft.data.Find("later"), "return");
    draft.data.Rename(draft.data.Find("ask"), "reply");
    int i = draft.data.Add();
    CHECK(rejects([&] { draft.Save(scenarioPaths, ScenarioEventsForTests()); }));
    auto& nodes = draft.data.nodes;
    nodes[i].text = "また会おう。";
    nodes[i].editorPos = {10, 25};
    nodes[draft.data.Find("return")].routes.front().next = nodes[i].id;
    draft.data.AddChoice(i);
    nodes[i].choices[0] = "戻る";
    nodes[i].routes[0].next = "opening";
    draft.data.AddChoice(i);
    nodes[i].choices[1] = "終わる";
    nodes[i].routes[1].emission = EventEmissionDesc{"Test.Done"};
    nodes[i].defaultChoice = 1;
    draft.Save(scenarioPaths, ScenarioEventsForTests());
    CHECK(!draft.Dirty() && fs::exists(file.string() + ".bak01"));
    const auto saved = LoadScenario(file);
    CHECK(saved.start == "opening" && saved.lines.at("opening").routes.front().next == "reply");
    CHECK(saved.lines.at("offer").routes.at(1).next == "return");
    CHECK(saved.lines.at("node1").defaultChoice == 1);
    CHECK(saved.lines.at("node1").routes.at(1).emission->event == "Test.Done");
    draft.Open(scenarioPaths, file);
    CHECK(ParseScenarioDocument(ScenarioJson(draft.data)) == draft.data);
    CHECK(draft.data.nodes.at(i).editorPos->at(1) == 25);
    auto& node = draft.data.nodes[i];
    draft.data.MoveChoiceUp(i, 1);
    CHECK(node.defaultChoice == 0 && node.routes[0].emission->event == "Test.Done");
    draft.data.MoveChoiceUp(i, 1);
    CHECK(node.defaultChoice == 1);
    draft.data.AddChoice(i);
    node.defaultChoice = 2;
    draft.data.RemoveChoice(i, 1);
    CHECK(node.defaultChoice == 1);
    draft.data.RemoveChoice(i, 1);
    CHECK(node.defaultChoice == 0);
    node.defaultChoice = 0;
    draft.data.RemoveChoice(i, 0);
    CHECK(node.choices.empty() && node.defaultChoice == 0);
    CHECK(draft.data.nodes[i].routes.front().next == "opening");
    draft.data.Remove(draft.data.Add());
    fs::copy_file(source, dir / "duplicate.json");
    for (const auto& e : ReadScenarios(scenarioPaths).files)
    {
        CHECK(!e.error.empty());
    }
    fs::copy_file(source, file, fs::copy_options::overwrite_existing);
    CHECK(rejects([&] { draft.Save(scenarioPaths, ScenarioEventsForTests()); }));
    CHECK(LoadScenario(file).start == "tracks");
    for (const std::string id : {"GrasslandGuardian", "SnowGuardian", "MountainGuardian", "PeachResonance",
                                 "HisuiArrives", "SarukichiArrives", "FindGrandmother", "GrandmotherAwakens",
                                 "BlackPetals", "BrokenStaff", "ScorchedLantern", "VillageWelcome",
                                 "FriendsAtHome", "FinalLesson", "UntilNextTime", "SpiritFarewell"})
    {
        const auto copy = dir / (id + ".json");
        fs::copy_file(source.parent_path() / copy.filename(), copy);
        ScenarioFile script;
        script.Open(scenarioPaths, copy);
        CHECK(script.data.staging);
        auto& stage = *script.data.staging;
        stage.shot.duration = -1.f;
        CHECK(rejects([&] { script.Save(scenarioPaths, ScenarioEventsForTests()); }));
        stage.shot.duration = .5f;
        if (id.ends_with("Guardian"))
        {
            CHECK(stage.shot.sideDistance == (id == "SnowGuardian" ? 6.8f : 6.f));
            CHECK(stage.shot.targetHeight == (id == "SnowGuardian" ? 2.f : 1.4f));
            CHECK(stage.firstXZ && stage.light && stage.message && stage.sound && stage.particles);
            (*stage.firstXZ)[0] = -4.f;
            stage.light->intensity = 2.f;
            stage.message->text = "浄化完了";
        }
        else if (id == "PeachResonance")
        {
            CHECK(stage.glow && stage.sound && !stage.firstXZ && stage.secondXZ);
            stage.glow->seconds = 0.f;
            CHECK(rejects([&] { script.data.Build(); }));
            stage.glow->seconds = .75f;
            stage.glow->colors[2][0] = .55f;
        }
        else if (id == "FindGrandmother" || id == "GrandmotherAwakens")
        {
            CHECK(stage.returnView && stage.firstXZ && stage.secondXZ);
            CHECK(stage.motion.has_value() == (id == "GrandmotherAwakens"));
            if (stage.motion)
            {
                stage.motion->duration = 1.5f;
            }
        }
        else
        {
            CHECK(!stage.firstXZ && !stage.secondXZ && !stage.light && !stage.glow && !stage.sound);
        }
        CHECK(script.Dirty());
        const auto expected = script.data;
        script.Save(scenarioPaths, ScenarioEventsForTests());
        script.Open(scenarioPaths, copy);
        CHECK(script.data == expected);
        CHECK(LoadScenario(copy).staging == expected.staging);
    }
    CHECK(rejects([&] {
        ParseScenarioDocument(R"({"eventID":"Old","start":"a","staging":{"sideDistance":6},"nodes":[{"id":"a","text":"x"}]})");
    }));
    fs::remove_all(dir);
}

void NewScenarioAndPreview()
{
    namespace fs = std::filesystem;
    using namespace flow_designer;
    const auto assets = fs::temp_directory_path() / ("ScenarioNew_" + std::to_string(SDL_GetTicksNS()));
    const auto dir = assets / "KitGear/Scenarios";
    const toy::kit::DefinitionPaths scenarioPaths(dir.parent_path(), {dir.parent_path(), {{"Scenarios", dir.filename()}}});
    auto rejects = [](auto action) {
        try
        {
            action();
        }
        catch (const std::exception&)
        {
            return true;
        }
        return false;
    };

    toy::kit::ScenarioFile draft;
    CHECK(rejects([&] { draft.New(scenarioPaths, dir, "../bad"); }));
    draft.New(scenarioPaths, dir, "VillageTalk");
    CHECK(draft.Dirty() && !fs::exists(draft.file));
    CHECK(rejects([&] { draft.Save(scenarioPaths, ScenarioEventsForTests()); }));
    CHECK(!fs::exists(draft.file));
    auto& opening = draft.data.nodes.at(0);
    opening.text = "旅立ちの朝。";
    draft.Save(scenarioPaths, ScenarioEventsForTests());
    CHECK(!draft.Dirty() && fs::exists(dir / "VillageTalk.json"));
    CHECK(LoadScenario(draft.file).eventID == "VillageTalk");

    opening.text = "準備はいいか？";
    opening.speaker = "師匠";
    opening.choices = {"行く", "もう一度", "やめる"};
    opening.routes = {{.emission=EventEmissionDesc{"OniTaiji.GoSnow"}}, {.next="start"}, {}};
    Preview preview;
    preview.Start(draft.data, ScenarioEventsForTests());
    CHECK(preview.Line().Message() == "師匠「準備はいいか？」");
    CHECK(!preview.CanBack() && preview.Line().choices.size() == 3);
    preview.Advance(1);
    CHECK(preview.CanBack() && preview.Node() == "start");
    preview.Advance(0);
    CHECK(preview.Finished() && preview.Event() == "OniTaiji.GoSnow");
    preview.Back();
    CHECK(!preview.Finished() && preview.Event().empty());
    preview.Advance(2);
    CHECK(preview.Finished() && preview.Event().empty());
    preview.Restart();
    CHECK(!preview.CanBack() && !preview.Finished());
    CHECK(LoadScenario(draft.file).lines.at("start").text == "旅立ちの朝。");
    CHECK(draft.Dirty());

    toy::kit::ScenarioFile other;
    CHECK(rejects([&] { other.New(scenarioPaths, dir, "VillageTalk"); }));
    other.New(scenarioPaths, dir, "Camp");
    other.data.nodes[0].text = "hello";
    fs::create_directories(dir / "Field");
    fs::rename(draft.file, dir / "Field/renamed.json");
    CHECK(rejects([&] { draft.New(scenarioPaths, dir, "VillageTalk"); }));
    toy::kit::ScenarioFile first;
    first.New(scenarioPaths, dir / "Field", "Camp");
    first.data.nodes[0].text = "first";
    first.Save(scenarioPaths, ScenarioEventsForTests());
    CHECK(rejects([&] { other.Save(scenarioPaths, ScenarioEventsForTests()); }));
    CHECK(!fs::exists(other.file));
    fs::remove_all(assets);

    const auto game = fs::path(__FILE__).parent_path().parent_path().parent_path() / "Game/OniTaiji";
    draft.Open(game_entry::ProjectData(game), game / "KitGear/Scenarios/MasterTalk.json");
    preview.Start(draft.data, ScenarioEventsForTests(), "offer");
    preview.Advance(1);
    CHECK(preview.Node() == "later");
    preview.Back();
    CHECK(preview.Node() == "offer");
    preview.Advance(0);
    CHECK(preview.Event() == "OniTaiji.GoSnow");
    preview.Restart();
    CHECK(preview.Node() == "offer");
    preview.Start(draft.data, ScenarioEventsForTests());
    preview.Advance();
    CHECK(preview.Node() == "ask");
    CHECK(rejects([&] { preview.Start(draft.data, ScenarioEventsForTests(), "missing"); }));
}
} // namespace

void RunScenarioTests()
{
    EquivalentSignals();
    EventDefinitions();
    RenameConfirmation();
    PhaseEditing();
    IntegratedWorkspace();
    Scenarios();
    ScenarioEvents();
    ScenarioCameraEditing();
    ScenarioEditing();
    NewScenarioAndPreview();
}
} // namespace tests
