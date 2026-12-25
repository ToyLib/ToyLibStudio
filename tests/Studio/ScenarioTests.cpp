#include "TestSupport.h"
#include "ScenarioDesigner/Document.h"
#include "ScenarioDesigner/PhaseEditor.h"
#include "KitScenario/ScenarioPlayer.h"
#include "TestBody.h"
#include "KitStudio/GearPaths.h"
#include "KitScene/IScene.h"
#include <fstream>
#include <filesystem>
#include "Utils/JsonHelper.h"

namespace tests {
namespace {
using namespace toy::kit;

void PhaseEditing()
{
    using namespace scenario_designer;
    const auto root = fs::path(__FILE__).parent_path().parent_path().parent_path() / "Game/OniTaiji/KitGear";
    const auto entries = Scan(root / "Scenarios");
    PhaseEditor editor;
    editor.ScanScenes(root / "Scenes");
    editor.Open(root / "Scenes/Field");
    CHECK(editor.Order().size() == 2 && editor.selected == "Exploration");
    auto* context = ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {1100, 800};
    unsigned char* pixels;
    int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    for (const auto& id : editor.Order())
    {
        editor.Select(id);
        ImGui::NewFrame();
        ImGui::SetNextWindowSize({1000, 700});
        ImGui::Begin("Phase editor");
        ImGui::BeginChild("Graph",{550,0});
        if (id == "Exploration") editor.Graph();
        else editor.Matrix();
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("Inspector",{0,0});
        editor.Inspector(entries);
        ImGui::EndChild();
        ImGui::End();
        ImGui::Render();
        CHECK(ImGui::GetDrawData()->TotalVtxCount > 0);
        CHECK(!editor.draft.Dirty());
    }
    ImGui::DestroyContext(context);
    editor.Add();
    CHECK(editor.Order().size() == 3 && editor.draft.Dirty());

    const auto scene = fs::temp_directory_path() / ("PhaseEditing_" + std::to_string(SDL_GetTicksNS()));
    fs::create_directories(scene);
    fs::copy_file(root / "Scenes/Field/Layout.json",scene / "Layout.json");
    PhaseDraft draft;
    draft.Open(scene);
    CHECK(draft.Dirty() && draft.data.at("initial") == "Start");
    draft.Save(entries);
    CHECK(!draft.Dirty());
    auto rejects = [](auto action) {
        try { action(); }
        catch (const std::exception&) { return true; }
        return false;
    };
    fs::copy_file(root / "Scenes/Field/Phases.json",draft.file,fs::copy_options::overwrite_existing);
    CHECK(rejects([&] { draft.Save(entries); }));
    draft.Open(scene);
    CHECK(rejects([&] { draft.Remove("MasterEvent"); }));
    CHECK(rejects([&] { draft.Remove("Exploration"); }));
    CHECK(rejects([&] { draft.Rename("MasterEvent","Exploration"); }));
    draft.Rename("Exploration","Field");
    draft.Rename("MasterEvent","Talk");
    CHECK(draft.data.at("initial") == "Field");
    auto& route = draft.data.at("phases").at("Field").at("transitions").at(0);
    CHECK(route.at("next") == "Talk");
    route["enemyDefeats"] = 0;
    CHECK(rejects([&] { draft.Save(entries); }));
    route["enemyDefeats"] = 3;
    auto& talk = draft.data.at("phases").at("Talk");
    PhaseDraft::SetState(talk,true,"OldCamp","Active");
    CHECK(draft.UnknownTargets(talk,true) == std::vector<std::string>{"OldCamp"});
    CHECK(rejects([&] { draft.Save(entries); }));
    PhaseDraft::SetState(talk,true,"OldCamp","Inactive");
    CHECK(draft.UnknownTargets(talk,true).empty());
    PhaseDraft::SetState(talk,false,"Master","Absent");
    CHECK(rejects([&] { draft.Save(entries); }));
    PhaseDraft::SetState(talk,false,"Master","Present");
    PhaseDraft::SetState(talk,false,"Noriko1","Absent");
    PhaseDraft::SetState(talk,true,"BunnyCamp","Once");
    CHECK(rejects([&] { draft.Save({}); }));
    draft.Save(entries);
    CHECK(fs::exists(scene / "Phases.json.bak01"));
    draft.Open(scene);
    CHECK(draft.data.at("phases").at("Field").at("transitions")[0].at("enemyDefeats") == 3);
    CHECK(draft.data.at("phases").at("Talk").at("spawners").at("BunnyCamp") == "Once");
    CHECK(!draft.data.at("phases").at("Talk").at("npcs").contains("Noriko1"));
    CHECK(draft.data.at("phases").at("Talk").at("npcs").at("Noriko2") == "Present");
    draft.data.at("phases").at("Field").erase("transitions");
    draft.Remove("Talk");
    draft.Save(entries);
    fs::remove_all(scene);
}

void Scenarios()
{
    const auto dir = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path()
        / "Game/OniTaiji/KitGear/Scenarios";
    ScenarioCatalog catalog;
    catalog.Load(dir.parent_path().parent_path());
    const auto& intro = catalog.Get("Prologue");
    const auto& opening = intro.lines.at(intro.start);
    CHECK(opening.speaker.empty() && opening.camera && opening.environment == "Narration");
    CHECK(opening.camera->position == "MasterCloseUp" && opening.camera->actor == "Master");
    CHECK(opening.camera->marker == "Camera" && opening.camera->duration == 0.f);
    const auto& conversation = intro.lines.at("bundle");
    CHECK(conversation.camera && conversation.camera->position == "Departure");
    CHECK(conversation.environment == "Default");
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
    const auto& greeting = talk.lines.at(talk.start);
    CHECK(greeting.Message().starts_with("師匠「"));
    const auto& reply = talk.lines.at(greeting.routes.front().next);
    CHECK(reply.speaker == "桃太郎");
    const auto& offer = talk.lines.at(reply.routes.front().next);
    CHECK(offer.choices.size() == 2);
    CHECK(offer.defaultChoice == 1 && offer.choices.at(offer.defaultChoice) == "まだ行かない");
    CHECK(offer.routes.at(0).signal == "GoSnow");
    const auto& later = talk.lines.at(offer.routes.at(1).next);
    CHECK(later.routes.front().next.empty() && later.routes.front().signal.empty());

    const auto& snow = catalog.Get("SnowMasterTalk");
    const auto& back = snow.lines.at(snow.start);
    CHECK(back.speaker == "師匠" && back.choices.size() == 2);
    CHECK(back.defaultChoice == 0);
    CHECK(back.routes.at(0).signal == "GoField");
    const auto& stay = snow.lines.at(back.routes.at(1).next);
    CHECK(stay.routes.front().signal.empty() && stay.routes.front().next.empty());

    const auto& story = catalog.Get("Story");
    const auto& narration = story.lines.at(story.start);
    CHECK(narration.Message() == narration.text);
    CHECK(narration.routes.at(0).signal == "GoField");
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

    ScenarioCatalog catalog;
    catalog.Load(assets);
    toy::Application app;
    Body npc(app);
    auto* trigger = npc.CreateEventTrigger({.eventID = "Talk"});
    std::string message;
    trigger->OnTriggered().Connect([&](const EventTriggeredEvent& event)
    {
        const auto& scenario = catalog.Get(event.eventID);
        message = scenario.lines.at(scenario.start).Message();
    });
    CHECK(trigger->Fire() && message == "Hello");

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
    catalog.Load(assets);
    CHECK(unavailable("Talk"));
    fs::remove_all(assets);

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
    using namespace scenario_designer;
    const auto assets = fs::path(__FILE__).parent_path().parent_path().parent_path() / "Game/OniTaiji";
    auto options = CameraOptions::Scan(assets);
    const auto& markers = options.scenes.at("Prologue");
    CHECK(std::find(markers.begin(), markers.end(), "HeroCloseUp") != markers.end());
    CHECK(options.actors.at("Momotaro").markers.front() == "Camera");
    CHECK(options.actors.at("Master").markers.front() == "Camera");

    const auto dir = fs::temp_directory_path() / ("CameraEdit_" + std::to_string(SDL_GetTicksNS()));
    fs::create_directories(dir);
    const auto file = dir / "Prologue.json";
    fs::copy_file(assets / "KitGear/Scenarios/Prologue.json", file);
    Document draft;
    draft.Open(file);
    CHECK(!draft.Dirty());
    auto& node = draft.data["nodes"][draft.Find("dumplings")];
    auto& camera = node["camera"];
    camera["position"] = "MasterCloseUp";
    auto& look = camera["lookAt"];
    options.ChangeActor(look, "Master");
    CHECK(look.at("marker") == "Camera");
    camera["duration"] = 0.25;
    look["offset"] = {0, .2, 0};
    draft.Save();
    const auto saved = LoadScenario(file);
    const auto& cue = saved.lines.at("dumplings").camera;
    CHECK(cue && cue->actor == "Master" && cue->position == "MasterCloseUp");
    CHECK(cue->marker == "Camera" && cue->duration == .25f && cue->offset[1] == .2f);
    CHECK(saved.lines.at("farewell").camera->actor == "Momotaro");
    options.actors["Other"] = {};
    options.ChangeActor(look, "Other");
    CHECK(!look.contains("marker"));
    node.erase("camera");
    draft.Save();
    CHECK(!LoadScenario(file).lines.at("dumplings").camera);
    fs::remove_all(dir);
}

void ScenarioEditing()
{
    namespace fs = std::filesystem;
    using namespace scenario_designer;
    const auto dir = fs::temp_directory_path() / ("ScenarioEdit_" + std::to_string(SDL_GetTicksNS()));
    fs::create_directories(dir / "Field");
    const auto file = dir / "Field/renamed.json";
    const auto source = fs::path(__FILE__).parent_path().parent_path().parent_path() /
        "Game/OniTaiji/KitGear/Scenarios/MasterTalk.json";
    fs::copy_file(source, file);
    auto entries = Scan(dir);
    CHECK(entries.size() == 1 && entries[0].id == "MasterTalk" && entries[0].error.empty());
    Document draft;
    draft.Open(entries.front().file);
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
    CHECK(rejects([&] { draft.Remove(draft.Find("later")); }));
    CHECK(rejects([&] { draft.Rename(draft.Find("ask"), "tracks"); }));
    draft.Rename(draft.Find("tracks"), "opening");
    draft.Rename(draft.Find("later"), "return");
    draft.Rename(draft.Find("ask"), "reply");
    int i = draft.Add();
    CHECK(rejects([&] { draft.Save(); }));
    auto& nodes = draft.data["nodes"];
    nodes[i]["text"] = "また会おう。";
    nodes[i]["editorPos"] = {10, 25};
    nodes[draft.Find("return")]["next"] = nodes[i]["id"];
    draft.AddChoice(i);
    nodes[i]["choices"][0] = {{"text", "戻る"}, {"next", "opening"}};
    draft.AddChoice(i);
    nodes[i]["choices"][1] = {{"text", "終わる"}, {"signal", "Done"}};
    nodes[i]["defaultChoice"] = 1;
    draft.Save();
    CHECK(!draft.Dirty() && fs::exists(file.string() + ".bak01"));
    const auto saved = LoadScenario(file);
    CHECK(saved.start == "opening" && saved.lines.at("opening").routes.front().next == "reply");
    CHECK(saved.lines.at("offer").routes.at(1).next == "return");
    CHECK(saved.lines.at("node1").defaultChoice == 1);
    CHECK(saved.lines.at("node1").routes.at(1).signal == "Done");
    draft.Open(file);
    CHECK(draft.data.at("nodes").at(i).at("editorPos").at(1) == 25);
    auto& node = draft.data["nodes"][i];
    draft.MoveChoiceUp(i, 1);
    CHECK(node.at("defaultChoice") == 0 && node.at("choices")[0]["signal"] == "Done");
    draft.MoveChoiceUp(i, 1);
    CHECK(node.at("defaultChoice") == 1);
    draft.AddChoice(i);
    node["defaultChoice"] = 2;
    draft.RemoveChoice(i, 1);
    CHECK(node.at("defaultChoice") == 1);
    draft.RemoveChoice(i, 1);
    CHECK(node.value("defaultChoice", 0) == 0);
    node["defaultChoice"] = 0;
    draft.RemoveChoice(i, 0);
    CHECK(!node.contains("defaultChoice"));
    CHECK(draft.data["nodes"][i]["next"] == "opening");
    draft.Remove(draft.Add());
    fs::copy_file(source, dir / "duplicate.json");
    for (const auto& e : Scan(dir))
    {
        CHECK(!e.error.empty());
    }
    fs::copy_file(source, file, fs::copy_options::overwrite_existing);
    CHECK(rejects([&] { draft.Save(); }));
    CHECK(LoadScenario(file).start == "tracks");
    fs::remove_all(dir);
}

void NewScenarioAndPreview()
{
    namespace fs = std::filesystem;
    using namespace scenario_designer;
    const auto assets = fs::temp_directory_path() / ("ScenarioNew_" + std::to_string(SDL_GetTicksNS()));
    const auto dir = assets / "KitGear/Scenarios";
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

    Document draft;
    CHECK(rejects([&] { draft.New(dir, "../bad"); }));
    draft.New(dir, "VillageTalk");
    CHECK(draft.Dirty() && !fs::exists(draft.file));
    CHECK(rejects([&] { draft.Save(); }));
    CHECK(!fs::exists(draft.file));
    auto& opening = draft.data["nodes"].at(0);
    opening["text"] = "旅立ちの朝。";
    draft.Save();
    CHECK(!draft.Dirty() && fs::exists(dir / "VillageTalk.json"));
    CHECK(LoadScenario(draft.file).eventID == "VillageTalk");

    opening["text"] = "準備はいいか？";
    opening["speaker"] = "師匠";
    opening["choices"] = Json::array({
        {{"text","行く"}, {"signal","GoSnow"}},
        {{"text","もう一度"}, {"next","start"}},
        {{"text","やめる"}}
    });
    Preview preview;
    preview.Start(draft.data);
    CHECK(preview.Line().Message() == "師匠「準備はいいか？」");
    CHECK(!preview.CanBack() && preview.Line().choices.size() == 3);
    preview.Advance(1);
    CHECK(preview.CanBack() && preview.Node() == "start");
    preview.Advance(0);
    CHECK(preview.Finished() && preview.Signal() == "GoSnow");
    preview.Back();
    CHECK(!preview.Finished() && preview.Signal().empty());
    preview.Advance(2);
    CHECK(preview.Finished() && preview.Signal().empty());
    preview.Restart();
    CHECK(!preview.CanBack() && !preview.Finished());
    CHECK(LoadScenario(draft.file).lines.at("start").text == "旅立ちの朝。");
    CHECK(draft.Dirty());

    Document other;
    CHECK(rejects([&] { other.New(dir, "VillageTalk"); }));
    other.New(dir, "Camp");
    other.data["nodes"][0]["text"] = "hello";
    fs::create_directories(dir / "Field");
    fs::rename(draft.file, dir / "Field/renamed.json");
    CHECK(rejects([&] { draft.New(dir, "VillageTalk"); }));
    Document first;
    first.New(dir / "Field", "Camp");
    first.data["nodes"][0]["text"] = "first";
    first.Save();
    CHECK(rejects([&] { other.Save(); }));
    CHECK(!fs::exists(other.file));
    fs::remove_all(assets);

    draft.Open(fs::path(__FILE__).parent_path().parent_path().parent_path() /
        "Game/OniTaiji/KitGear/Scenarios/MasterTalk.json");
    preview.Start(draft.data, "offer");
    preview.Advance(1);
    CHECK(preview.Node() == "later");
    preview.Back();
    CHECK(preview.Node() == "offer");
    preview.Advance(0);
    CHECK(preview.Signal() == "GoSnow");
    preview.Restart();
    CHECK(preview.Node() == "offer");
    preview.Start(draft.data);
    preview.Advance();
    CHECK(preview.Node() == "ask");
    CHECK(rejects([&] { preview.Start(draft.data, "missing"); }));
}
} // namespace

void RunScenarioTests()
{
    PhaseEditing();
    Scenarios();
    ScenarioEvents();
    ScenarioCameraEditing();
    ScenarioEditing();
    NewScenarioAndPreview();
}
} // namespace tests
