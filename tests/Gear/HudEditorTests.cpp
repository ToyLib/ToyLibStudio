#include "../../ToyKitGear/src/GearEditor/DirectionPanel.h"
#include "TestSupport.h"
#include "KitScenario/Phase/PhaseJson.h"
#include "KitScene/Layout/SceneLayoutDocument.h"
#include "Render/VK/VKRenderer.h"
#include "Camera/CameraManager.h"
#include "Asset/Font/TextFont.h"
#include "KitUI/HUD/HudJson.h"
#include "KitUI/Menu/MenuDocument.h"
#include "KitEvent/EventDocument.h"
#include "../../ToyKitGear/src/GearEditor/Menu/MenuEditor.h"
#include "../../ToyKit/src/KitUI/HUD/HudWidgetBinding.h"
#include <imgui.h>
#include "../../ToyKitGear/src/GearEditor/HUD/HudEditor.h"
#include "../../Game/ProjectData.h"
#include "KitScene/IScene.h"
#include <fstream>
#include <filesystem>
#include "Utils/JsonHelper.h"

namespace gear = toy::kit::gear;

namespace tests {
namespace {
using namespace toy::kit;

void MenuFiles()
{
    namespace fs = std::filesystem;
    const auto game = fs::temp_directory_path() / ("MenuFiles_" + std::to_string(SDL_GetTicksNS()));
    fs::create_directories(game / "KitGear");
    const game_entry::ProjectData paths(game);
    MenuDocument doc(paths);
    auto rejects = [](auto call) {
        try { call(); } catch (const std::exception&) { return true; }
        return false;
    };
    CHECK(rejects([&] { doc.Create("../Escape"); }));
    CHECK(rejects([] { ParseHudLayout(R"({"version":1,"id":"Old","pauseItems":[],"slots":[]})"); }));
    CHECK(rejects([] { ParseMenu(R"({"version":1,"id":"Old","items":[{"label":"X","event":"Pick"}]})"); }));
    doc.Create("Details");
    MenuDesc details{.id="Details", .pauseGame=true, .width=520,
                     .dynamic = DynamicMenuDesc{.provider="Bag", .visibleRows=3, .emptyText="Empty", .showIcon=false,
                                                .showStatus=true, .showDisabledReason=true,
                                                .refreshOnSelect=true, .actionLabel="Use", .question="Use {label}?"}};
    doc.Save(details);
    doc.Open("Details");
    CHECK(doc.Baseline() == details);
    std::vector<std::string> providers;
    CHECK(rejects([&] { ValidateMenuTree(doc.Preview(details), ProjectEvents(paths), &providers); }));
    providers.push_back("Bag");
    ValidateMenuTree(doc.Preview(details), ProjectEvents(paths), &providers);
    CHECK(details.dynamic->QuestionFor("Peach") == "Use Peach?");
    gear::MenuPreview sample;
    sample.Start(doc.Preview(details), "Details");
    sample.Move(1);
    sample.sampleDisabled = true;
    sample.Decide();
    CHECK(!sample.asking && sample.events.empty());
    sample.sampleDisabled = false;
    sample.Decide();
    CHECK(sample.asking && sample.events.empty());
    sample.Back();
    CHECK(!sample.asking && sample.Index() == 1);
    sample.Decide();
    sample.Decide();
    CHECK(sample.Active() && !sample.asking && sample.events.size() == 1 && sample.Index() == 1);
    HudLayoutDesc pause;
    pause.id = "Field";
    pause.pauseMenu = "Details";
    CHECK(rejects([&] { SaveHudLayout(paths, pause, {}); }));
    details.items.push_back({"Mix", "Test.Pick"});
    CHECK(rejects([&] { doc.Save(details); }));
    details.items.clear();
    details.dynamic->visibleRows = 0;
    CHECK(rejects([&] { doc.Save(details); }));
    doc.Delete();
    doc.Create("Child");
    auto child = doc.Baseline();
    child.items = {{.label = "Back", .action = MenuActionType::Close}};
    doc.Save(child);
    CHECK(!doc.ChangedOnDisk() && ReadMenu(paths, "Child") == child);
    doc.Create("Root");
    auto root = doc.Baseline();
    root.pauseGame = true;
    root.title = "選択";
    root.width = 420;
    root.items = {{"Next", "Child", true, MenuActionType::OpenMenu, "Proceed?"},
                  {.label = "End", .action = MenuActionType::CloseAll}};
    doc.Save(root);
    doc.Open("Root");
    CHECK(doc.Baseline() == root && doc.Preview(root).size() == 2);
    CHECK(MenuIds(paths).size() == 2);
    gear::MenuPreview preview;
    auto tree = doc.Preview(root);
    tree.at("Child").items.push_back({"Pick", "Test.Pick"});
    preview.Start(std::move(tree), "Root");
    preview.Decide();
    CHECK(preview.asking);
    preview.Back();
    CHECK(!preview.asking && preview.Current().id == "Root");
    preview.Decide();
    preview.Decide();
    CHECK(preview.Current().id == "Child");
    preview.Move(-1);
    preview.Decide();
    CHECK(preview.events.size() == 1 && preview.Current().id == "Root" && preview.Index() == 0);
    preview.Move(1);
    preview.Decide();
    CHECK(!preview.Active());
    doc.Open("Child");
    CHECK(rejects([&] { doc.Delete(); }));
    child.items.push_back({"Next", "Root", true, MenuActionType::OpenMenu});
    CHECK(rejects([&] { doc.Save(child); }));
    doc.Open("Root");
    root.items.front().target = "Missing";
    CHECK(rejects([&] { doc.Save(root); }));
    root = doc.Baseline();
    const auto file = game / "KitGear/Menus/Root.json";
    std::ofstream(file, std::ios::app) << " ";
    CHECK(doc.ChangedOnDisk() && rejects([&] { doc.Save(root); }) && rejects([&] { doc.Delete(); }));
    doc.Open("Root");
    std::ofstream(file.string() + ".tmp") << "busy";
    root.title = "changed";
    CHECK(rejects([&] { doc.Save(root); }) && ReadMenu(paths, "Root") == doc.Baseline());
    fs::remove(file.string() + ".tmp");
    doc.Save(root);
    CHECK(!doc.ChangedOnDisk());
    HudLayoutDesc hud;
    hud.id = "Field";
    hud.pauseMenu = "Missing";
    CHECK(rejects([&] { SaveHudLayout(paths, hud, {}); }));
    hud.pauseMenu = "Root";
    SaveHudLayout(paths, hud, {});
    CHECK(rejects([&] { doc.Delete(); }));
    CHECK(LoadSceneHud(paths, "Field") == hud);
    fs::remove(game / "KitGear/HUDs/Field.json");
    doc.Delete();
    doc.Open("Child");
    doc.Delete();
    CHECK(MenuIds(paths).empty());
    fs::remove_all(game);
}

void OniTaijiHudSettings()
{
    const auto game = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() / "Game/OniTaiji";
    auto title = LoadSceneHud(game_entry::ProjectData(game), "Title");
    CHECK(ParseHudLayout(HudLayoutJson(title)) == title);
    auto directions = title;
    directions.slots.at(0).menu->buttons = {toy::Button::LeftStickUp, toy::Button::RightStickLeft,
                                           toy::Button::DPadRight, toy::Button::L3, toy::Button::R3,
                                           toy::Button::Confirm, toy::Button::Cancel};
    CHECK(ParseHudLayout(HudLayoutJson(directions)) == directions);
    auto& menu = title.slots.at(0).menu.value();
    MenuDocument saved{game_entry::ProjectData(game)};
    saved.Open(menu.id);
    const auto& titleMenu = saved.Baseline();
    CHECK(titleMenu.items.at(0).target == "OniTaiji.Started");
    CHECK(titleMenu.items.at(1).target == "OniTaiji.GoVillage");
    CHECK(titleMenu.items.at(2).target == "OniTaiji.StartActThree");
    CHECK(titleMenu.items.at(3).action == MenuActionType::OpenMenu && titleMenu.items.at(3).target == "LoadEntry");
    CHECK(titleMenu.items.at(4).action == MenuActionType::Close);
    CHECK(saved.Preview(titleMenu).size() == 2);
    CHECK(ParseMenu(MenuJson(titleMenu)) == titleMenu);
    const auto names = saved.EventNames();
    CHECK(std::ranges::find(names, "OniTaiji.Started") != names.end());
    auto* previous = ImGui::GetCurrentContext();
    auto* context = ImGui::CreateContext();
    ImGui::SetCurrentContext(context);
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {600, 800};
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    gear::DirectionPanel direction;
    toy::VKRenderer renderer;
    const auto paths = game_entry::ProjectData(game);
    const DirectionDocument document(paths, "Onigashima");
    CHECK(document.Exists() && document.Baseline().cuts.at("Unfold").shots.size() == 2);
    const auto& calamity = document.Baseline().battles.at("Calamity");
    CHECK(toy::kit::BattleDesc{99}.TransitionHP(2) == 1);
    CHECK(toy::kit::BattleDesc{99}.TransitionHP(100) == 99);
    CHECK(calamity.TransitionHP(100) == calamity.transitionPercent);
    for (int frame = 0; frame < 2; ++frame)
    {
        ImGui::NewFrame();
        ImGui::SetNextWindowSize({520, 720});
        ImGui::Begin("Direction");
        direction.Draw(paths, "Onigashima", {}, renderer);
        ImGui::End();
        ImGui::Render();
        CHECK(ImGui::GetDrawData()->TotalVtxCount > 0 && !direction.Dirty());
    }
    const auto layout = LoadSceneLayout(paths.Source(DefinitionPaths::ScenePath("Village", DefinitionPaths::SceneFile::Layout)).string());
    CHECK(layout);
    gear::DirectionPanel village;
    std::vector<std::string> issues;
    village.Check(paths, "Village", layout->desc, issues);
    CHECK(issues.empty());
    village.Check(paths, "Village", {}, issues);
    CHECK(!issues.empty());
    const auto rejectsCut = [&](const char* scene, const char* id, auto edit)
    {
        auto data = DirectionDocument(paths, scene).Baseline();
        edit(data.cuts.at(id));
        try
        {
            DirectionDocument::Validate(data);
            CHECK(false);
        }
        catch (const std::invalid_argument&)
        {
        }
    };
    const auto& landing = document.Baseline().cuts.at("Landing");
    CHECK(landing.parallel.at("Dog").target == "InumaruCompanion");
    CHECK(landing.Interval("Hero").second == 3.75f);
    auto tide = DirectionDocument(paths, "Coast").Baseline().cuts.at("BlackTide");
    tide.shots.front().duration = 2.f;
    CHECK(tide.Interval("Center").first == 2.f && tide.Interval("Left").second == tide.Duration());
    rejectsCut("Village", "MorningSendoff", [](auto& cut) { cut.cues.at("FlyEnd") = .1f; });
    rejectsCut("Onigashima", "Landing", [](auto& cut) { cut.parallel.at("Bird").target = "Player"; });
    rejectsCut("Village", "MorningSendoff", [](auto& cut) { cut.cues.at("Bark") = cut.cues.at("Stop"); });
    rejectsCut("Village", "MorningSendoff", [](auto& cut) { cut.cues.at("Bark") = cut.cues.at("Leave"); });
    rejectsCut("Village", "MorningSendoff", [](auto& cut) { cut.cues.at("Bark") = 6.f; });
    rejectsCut("Village", "MorningSendoff", [](auto& cut) { cut.cues.at("Bark") = 11.f; });
    rejectsCut("Village", "MorningSendoff", [](auto& cut) { std::swap(cut.parallel.at("Run"), cut.parallel.at("Exit")); });
    rejectsCut("Village", "Peach", [](auto& cut) { std::swap(cut.parallel.at("Walk"), cut.parallel.at("Show")); });
    rejectsCut("Village", "MorningSendoff", [](auto& cut) { cut.parallel.erase("Flight"); });
    rejectsCut("Village", "MorningSendoff", [](auto& cut) { cut.parallel.at("Exit").target = "VillageGuard"; });
    rejectsCut("Village", "Supper", [](auto& cut) { cut.origin.clear(); });
    rejectsCut("Coast", "BlackTide", [](auto& cut) { cut.parallel.erase("Left"); });
    rejectsCut("Onigashima", "Landing", [](auto& cut) { cut.parallel.at("Hero").target = "Other"; });
    auto horns = DirectionDocument(paths, "Village").Baseline().cuts.at("FinalHorns");
    horns.cues.at("Caption1") = 2.f;
    CHECK(horns.CaptionIndex(1.9f) == 0 && horns.CaptionIndex(2.f) == 1);
    rejectsCut("Village", "FinalTeacher", [](auto& cut) { cut.cues.at("Caption2") = 1.f; });
    rejectsCut("River", "Release", [](auto& cut) { cut.rules.npcShots.clear(); });
    rejectsCut("River", "Release", [](auto& cut) { cut.shots.front().tracking.reset(); });
    rejectsCut("River", "Release", [](auto& cut) { cut.shots.back().tracking->destination.clear(); });
    const auto river = LoadSceneLayout(paths.Source(DefinitionPaths::ScenePath("River", DefinitionPaths::SceneFile::Layout)).string());
    CHECK(river);
    const DirectionDocument villageDocument(paths, "Village");
    const auto villageData = villageDocument.Baseline();
    villageDocument.ValidateReferences(villageData, &layout->desc);
    for (const auto* id : {"Hisui2", "Vision", ""})
    {
        auto phases = ReadPhases(paths.Source(DefinitionPaths::ScenePath("Village", DefinitionPaths::SceneFile::Phases)));
        phases.phases.at("FirstWaveCleared").transitions.front().afterCut = id;
        try
        {
            villageDocument.ValidateReferences(villageData, &layout->desc, &phases);
            CHECK(false);
        }
        catch (const std::invalid_argument&)
        {
        }
    }
    rejectsCut("River", "BlackDrift", [](auto& cut) { cut.shots.at(1).blend = .2f; });
    rejectsCut("Village", "FinalSpring", [](auto& cut) { cut.shots.front().blend = .2f; });
    const auto riverData = DirectionDocument(paths, "River").Baseline();
    for (const auto* id : {"BlackDrift", "MorningDrift"})
    {
        const auto& drift = riverData.cuts.at(id);
        CHECK(!gear::DirectionPanel::CanMoveShotUp(drift, 0));
        CHECK(!gear::DirectionPanel::CanMoveShotUp(drift, 1));
        CHECK(gear::DirectionPanel::CanMoveShotUp(drift, 2));
        CHECK(!gear::DirectionPanel::CanMoveShotUp(drift, drift.shots.size()));
    }
    CHECK(gear::DirectionPanel::CanMoveShotUp(villageData.cuts.at("Supper"), 1));
    for (bool npc : {true, false})
    {
        auto phases = ReadPhases(paths.Source(DefinitionPaths::ScenePath("River", DefinitionPaths::SceneFile::Phases)));
        if (npc)
        {
            phases.phases.at("Memory").npcs.clear();
        }
        else
        {
            phases.phases.at("RiverMorningPeach").transitions.clear();
        }
        try
        {
            DirectionDocument::ValidatePhases(riverData, phases);
            CHECK(false);
        }
        catch (const std::invalid_argument&)
        {
        }
    }
    for (bool wrongCount : {true, false})
    {
        auto phases = ReadPhases(paths.Source(DefinitionPaths::ScenePath("River", DefinitionPaths::SceneFile::Phases)));
        auto& route = phases.phases.at("RiverMorningPeach").transitions.front();
        if (wrongCount)
        {
            route.when.count = 2;
        }
        else
        {
            route.next = "RiverMorningDrift";
        }
        try
        {
            DirectionDocument::ValidatePhases(riverData, phases);
            CHECK(false);
        }
        catch (const std::invalid_argument&)
        {
        }
    }
    auto other = riverData;
    other.cuts.at("Release").shots.back().tracking->subject = "RiverPeach";
    try
    {
        DirectionDocument::Validate(other, &river->desc);
        CHECK(false);
    }
    catch (const std::invalid_argument&)
    {
    }
    for (bool wrongKind : {true, false})
    {
        auto data = DirectionDocument(paths, "River").Baseline();
        auto& shots = data.cuts.at("Release").shots;
        if (wrongKind)
        {
            shots.back().tracking->subject = shots.front().tracking->subject;
        }
        else
        {
            const auto frame = cutscene::SampleShot(data.cuts.at("Release"), 0, Vector3::Zero, &river->desc, 0.f, 0.f);
            shots.front().eye = {frame.target.x, frame.target.y, frame.target.z};
        }
        try
        {
            DirectionDocument::Validate(data, &river->desc);
            CHECK(false);
        }
        catch (const std::invalid_argument&)
        {
        }
    }
    rejectsCut("River", "Release", [](auto& cut) { cut.shots.pop_back(); });
    rejectsCut("Village", "Peach", [](auto& cut) { cut.cues.at("ShowEnd") = 4.f; });
    rejectsCut("Onigashima", "ShadowRise", [](auto& cut) { cut.cues.at("RiseEnd") = 2.f; });
    rejectsCut("River", "BlackDrift", [](auto& cut) { cut.cues.at("Mark") = .5f; });
    rejectsCut("Village", "Unseal", [](auto& cut) { cut.cues.at("Risen") = 2.f; });
    rejectsCut("Onigashima", "Rupture", [](auto& cut) { cut.cues.at("Untie") = 1.f; });
    rejectsCut("Village", "Hisui", [](auto& cut) { cut.cues.at("Start") = cut.Duration(); });
    rejectsCut("Coast", "Sailing", [](auto& cut) { cut.shots.resize(1); });
    rejectsCut("Village", "FinalCredits", [](auto& cut) { cut.shots.emplace_back(); });
    rejectsCut("Village", "Peach", [](auto& cut) { cut.cues.at("Caption2") = .5f; });
    rejectsCut("Village", "NightShrine", [](auto& cut) { cut.shots.pop_back(); });
    rejectsCut("Village", "Supper", [](auto& cut) { cut.cues.erase("Steam"); });
    rejectsCut("Onigashima", "FarewellFade", [](auto& cut) { cut.cues.at("Glow") = 2.f; });
    rejectsCut("Village", "Supper", [](auto& cut) { cut.cues.at("Bowl") = cut.cues.at("Seat"); });
    rejectsCut("Village", "Supper", [](auto& cut) { std::swap(cut.cues.at("Smile"), cut.cues.at("Quiet")); });
    auto supper = DirectionDocument(paths, "Village").Baseline().cuts.at("Supper");
    const auto table = std::ranges::find(layout->desc.staticObjects, supper.origin, &PlacementDesc::targetId);
    CHECK(table != layout->desc.staticObjects.end());
    const auto origin = table->position;
    const auto initial = Matrix4::CreateLookAt(Vector3(1, 2, 3), Vector3::Zero, Vector3::UnitY);
    renderer.SetViewMatrix(initial);
    gear::DirectionPreview preview;
    auto night = DirectionDocument(paths, "Village").Baseline().cuts.at("NightShrine");
    CHECK(night.Time("@1") == 9.f && std::abs(night.Duration() - 11.4f) < .001f);
    night.cues.at("Caption1") = 1.f;
    preview.Show(renderer, night, origin, 3.f);
    CHECK((renderer.GetCameraPosition() - Vector3(1, 2, 3)).Length() < .001f);
    preview.Restore(renderer);
    rejectsCut("Village", "Mist", [](auto& cut) { cut.cues.at("Wave") = 2.f; });
    supper.shots.at(1).eye = {1.25f, 1.8f, 4.8f};
    preview.Show(renderer, supper, origin, 5.f);
    CHECK((renderer.GetCameraPosition() - origin - Vector3(1.25f, 1.8f, 4.8f)).Length() < .001f);
    // 逆方向のシークでも、直前のプレビュー画角を補間の開始点にしない。
    preview.Show(renderer, supper, origin, 3.6f);
    CHECK((renderer.GetCameraPosition() - origin - Vector3(0, 6.4f, 10)).Length() < .001f);
    const auto from = renderer.GetViewMatrix();
    preview.Show(renderer, supper, origin, 4.225f);
    const auto halfway = renderer.GetCameraPosition();
    preview.Restore(renderer);
    CHECK((renderer.GetCameraPosition() - Vector3(1, 2, 3)).Length() < .001f);
    toy::CameraManager camera;
    camera.BindOutput(&renderer);
    camera.SetManualView(from);
    CutDesc timing;
    timing.shots.emplace_back();
    timing.cues = {{"UnusedBoundary", .2f}, {"CaptionEffect", .3f}, {"Line", .5f}};
    timing.rules.captions = {"Line"};
    CHECK(CutDesc{}.CaptionAt(0.f).empty());
    rejectsCut("Village", "Supper", [](auto& cut)
    {
        cut.rules.captions.clear();
        cut.captionLines.clear();
    });
    timing.captionLines = {"first", "next"};
    CHECK(timing.CaptionAt(.49f) == "first" && timing.CaptionAt(.5f) == "next");
    rejectsCut("Village", "FinalHorns", [](auto& cut) { cut.captionLines.pop_back(); });
    rejectsCut("River", "MorningDrift", [](auto& cut) { cut.captionLines.push_back("extra"); });
    rejectsCut("Onigashima", "Landing", [](auto& cut) { cut.captionLines.clear(); });
    cutscene::Cutscene playback;
    int effects{};
    cutscene::AppendShots(playback, timing, Vector3::Zero, {{"CaptionEffect", [&]() { ++effects; }}});
    toy::CameraManager::ViewID timingView{};
    CHECK(playback.Update(2.f, camera, timingView) && effects == 1 && timing.CaptionIndex(.5f) == 1);
    playback.Cancel(camera, timingView);
    const auto view = camera.BeginTemporaryView(origin + Vector3(1.25f, 1.8f, 4.8f), origin + Vector3(0, .34f, 2.04f), 1.25f);
    camera.UpdateTemporaryView(view, .625f);
    CHECK((renderer.GetCameraPosition() - halfway).Length() < .001f);
    camera.CancelTemporaryView(view);
    gear::MenuEditor menuEditor{game_entry::ProjectData(game)};
    menuEditor.Open(menu.id);
    auto draw = [&] {
        ImGui::NewFrame();
        ImGui::SetNextWindowSize({520, 720});
        ImGui::Begin("Menu");
        menuEditor.Draw();
        ImGui::End();
        ImGui::Render();
        CHECK(ImGui::GetDrawData()->TotalVtxCount > 0 && !menuEditor.Dirty());
    };
    draw();
    menuEditor.StartTest();
    draw();
    io.AddKeyEvent(ImGuiKey_DownArrow, true);
    draw();
    io.AddKeyEvent(ImGuiKey_DownArrow, false);
    io.AddKeyEvent(ImGuiKey_Enter, true);
    draw();
    io.AddKeyEvent(ImGuiKey_Enter, false);
    menuEditor.Open("Inventory");
    draw();
    menuEditor.StartTest();
    draw();
    ImGui::DestroyContext(context);
    ImGui::SetCurrentContext(previous);
    auto rejects = [](const HudLayoutDesc& hud) {
        try { hud.Validate(); }
        catch (const std::exception&) { return true; }
        return false;
    };
    menu.buttons.push_back(menu.buttons.at(0));
    CHECK(rejects(title));
    for (const auto* scene : {"Field", "Snow"})
    {
        gear::HudEditor editor(game_entry::ProjectData(game), scene);
        const auto resources = editor.PlayerResources();
        CHECK(std::ranges::find(resources, "MP") != resources.end());
        auto hud = LoadSceneHud(game_entry::ProjectData(game), scene);
        CHECK(ParseHudLayout(HudLayoutJson(hud)) == hud);
        CHECK(hud.pauseMenu.empty());
        auto& status = hud.slots.at(0).children;
        CHECK(status.at(2).widget->gauge->ready == "OK");
        using Kind = HudGaugeSource::Kind;
        CHECK(status.at(0).widget->source.value().kind == Kind::PlayerHP);
        CHECK(status.at(1).widget->source.value().kind == Kind::PlayerResource);
        CHECK(status.at(2).widget->source.value().kind == Kind::PlayerCooldown);
        auto& source = status.at(1).widget->source.value();
        CHECK(source.resource == "MP" && status.at(2).widget->source->resource == "MP");
        source.resource.clear();
        CHECK(rejects(hud));
        source.resource = "MP";
        hud.slots.at(0).widget->source = source;
        CHECK(rejects(hud));
        hud.slots.at(0).widget->source.reset();
        status.at(0).widget->gauge->threshold = 1.1f;
        CHECK(rejects(hud));
    }
}

void HudImages()
{
    namespace fs = std::filesystem;
    using Json = nlohmann::json;
    const fs::path assets = fs::temp_directory_path() / ("HudImages_" + std::to_string(SDL_GetTicksNS()));
    const auto path = assets / "KitGear/HUDs/Images.json";
    fs::create_directories(path.parent_path());
    auto data = Json::parse(R"({
        "version":1, "id":"Images", "slots":[
          {"id":"frame","type":"Panel","layout":{"offset":[10,20],"size":[300,200]},
           "children":[
              {"id":"icon","type":"Image","texture":"Definitions/Textures/UI/lockon.png","drawOrder":120,
               "layout":{"offset":[20,30],"size":[64,64]}}
           ]},
          {"id":"bg","type":"Image","texture":"Definitions/Textures/Field/tree.png",
           "layout":{"size":[300,200]}},
          {"id":"empty","type":"Image","layout":{"size":[20,20]}}
        ]})");
    std::ofstream(path) << data.dump();
    gear::HudEditor editor(game_entry::ProjectData(assets), "Images");
    HudBindings bindings;
    const auto root = toy::GetUIRootRect(nullptr);
    editor.Preview(bindings, root);
    const auto& images = bindings.Images();
    CHECK(bindings.ImagesChanged() && images.size() == 2);
    CHECK(images[0].drawOrder == 100 && images[1].drawOrder == 120);
    CHECK(images[1].texture == "Definitions/Textures/UI/lockon.png");
    CHECK(images[1].rect.Left() == 30 && images[1].rect.Top() == 50);
    CHECK(images[1].rect.size.x == 64 && images[1].rect.size.y == 64);
    bindings.MarkImagesApplied();
    editor.Preview(bindings, root);
    CHECK(!bindings.ImagesChanged());

    CHECK(!editor.Dirty());
    const auto baseline = editor.hud;
    editor.hud.nameBoards.enabled = false;
    editor.Save();
    editor.Reload();
    CHECK(!editor.Dirty() && !editor.hud.nameBoards.enabled);
    editor.hud = baseline;
    editor.Save();
    editor.hud.nameBoards.styles["Label"].font = "Font/missing.ttf";
    editor.hud.nameBoards.defaultStyle = "Label";
    editor.hud.nameBoards.distance = {30, 5};
    editor.Preview(bindings, root);
    CHECK(editor.Dirty() && bindings.Layout().nameBoards == editor.hud.nameBoards);
    bool saveRejected{};
    try
    {
        editor.Save();
    }
    catch (const std::runtime_error&)
    {
        saveRejected = true;
    }
    CHECK(saveRejected);
    CHECK(LoadHudLayout(path) == baseline && editor.Dirty());
    editor.hud.nameBoards.defaultStyle = "Missing";
    editor.Preview(bindings, root);
    CHECK(bindings.Layout().nameBoards.defaultStyle == "Label");
    editor.Revert();
    editor.Preview(bindings, root);
    CHECK(!editor.Dirty() && bindings.Layout() == baseline);
    editor.hud.slots.front().id.clear();
    CHECK(editor.Dirty());
    editor.Preview(bindings, root);
    CHECK(bindings.Layout() == baseline);
    editor.Revert();
    CHECK(!editor.Dirty() && editor.hud == baseline);
    auto& icon = editor.hud.slots.at(0).children.at(0);
    icon.texture = "Definitions/Textures/UI/candidate.png";
    icon.drawOrder = 80;
    CHECK(!images[1].nineSlice.enabled);
    icon.nineSlice = {true, 8, 10, 12, 14, .5f};
    editor.Save();
    editor.Reload();
    editor.Preview(bindings, root);
    CHECK(images.size() == 2 && images[0].drawOrder == 80);
    CHECK(images[0].texture == "Definitions/Textures/UI/candidate.png");
    const HudNineSlice expected{true, 8, 10, 12, 14, .5f};
    CHECK(images[0].nineSlice == expected);
    CHECK(expected.Fits(21,25) && !expected.Fits(20,25) && !expected.Fits(21,24));
    auto& resetImage = editor.hud.slots[0].children[0];
    resetImage.nineSlice = {};
    resetImage.drawOrder = HudSlotDesc{}.drawOrder;
    resetImage.texture.clear();
    resetImage.captureId = "PlayerCamera";
    editor.Save();
    editor.Reload();
    editor.Preview(bindings, root);
    CHECK(!images[0].nineSlice.enabled && images[0].captureId == "PlayerCamera");
    const auto storedIcon = Json::parse(std::ifstream(path))["slots"][0]["children"][0];
    CHECK(!storedIcon.contains("texture") && !storedIcon.contains("drawOrder") && !storedIcon.contains("nineSlice"));
    CHECK(Json::parse(std::ifstream(path)) == Json::parse(HudLayoutJson(editor.hud)));
    editor.hud.slots[0].children[0].captureId.clear();
    editor.hud.slots[1].texture.clear();
    editor.Save();
    editor.Reload();
    editor.Preview(bindings, root);
    CHECK(images.empty() && bindings.ImagesChanged());
    bindings.MarkImagesApplied();
    CHECK(bindings.Empty());

    auto rejected = [](const Json& value) {
        try
        {
            ParseHudLayout(value.dump());
        }
        catch (const std::exception&)
        {
            return true;
        }
        return false;
    };
    auto capture = data;
    auto& image = capture["slots"][1];
    image["captureId"] = "PlayerCamera";
    CHECK(rejected(capture));
    image.erase("texture");
    auto layout = ParseHudLayout(capture.dump());
    auto roundTrip = ParseHudLayout(HudLayoutJson(layout));
    bindings.SetLayout(roundTrip, root);
    CHECK(images.size() == 2 && images[0].captureId == "PlayerCamera" && images[0].texture.empty());
    image["capturePreset"] = "MiniMap";
    CHECK(rejected(capture));
    image.erase("captureId");
    bindings.SetLayout(ParseHudLayout(HudLayoutJson(ParseHudLayout(capture.dump()))), root);
    CHECK(images.at(0).capturePreset == "MiniMap" && images[0].captureId.empty());
    image["capturePreset"] = "../bad";
    CHECK(rejected(capture));
    image.erase("capturePreset");
    image["captureId"] = "../camera";
    CHECK(rejected(capture));
    data["slots"][1]["texture"] = "Definitions/Textures/../outside.png";
    CHECK(rejected(data));
    data["slots"][1]["texture"] = "Definitions/Textures/UI/lockon.png";
    auto& bg = data["slots"][1];
    bg["nineSlice"] = {{"border", {4,4,-1,4}}};
    CHECK(rejected(data));
    bg["nineSlice"] = {{"border", {4,4,4,4}}, {"cornerScale", 0}};
    CHECK(rejected(data));
    bg.erase("nineSlice");
    data["slots"][1]["drawOrder"] = 1.25;
    CHECK(rejected(data));
    fs::remove_all(assets);
}

void StudioHudWidgets()
{
    namespace fs = std::filesystem;
    const auto game = fs::temp_directory_path() / ("StudioHud_" + std::to_string(SDL_GetTicksNS()));
    fs::create_directories(game / "KitGear/HUDs");
    const auto file = game / "KitGear/HUDs/Run.json";
    std::ofstream(file) << R"({
        "version":1, "id":"Run", "slots":[
          {"id":"Footer","type":"Panel","layout":{"size":[640,60]},
           "children":[{"id":"Controls","type":"Text","layout":{"size":[600,30]},"widget":{}}]}
        ]})";
    gear::HudEditor editor(game_entry::ProjectData(game), "Run");
    editor.hud.nameBoards.styles["Label"].font = "Font/test.ttf";
    editor.hud.nameBoards.defaultStyle = "Label";
    editor.hud.nameBoards.scenes["Run"] = {30, 5};
    CHECK(editor.Dirty());
    const auto font = game_entry::ProjectData(game).Resolve("Font/test.ttf");
    fs::create_directories(font.parent_path());
    const auto assets = fs::path(__FILE__).parent_path().parent_path().parent_path() / "ToyKit/Assets";
    const auto source = assets / "Font/rounded-mplus-1c-bold.ttf";
    fs::copy_file(source, font);
    CHECK(TTF_Init());
    const auto initCount = TTF_WasInit();
    editor.Save();
    const auto beforeMarkers = editor.hud;
    editor.hud.lockOnMarkers.locked = "Definitions/Textures/UI/lockon.png";
    const auto image = game_entry::ProjectData(game).Resolve(editor.hud.lockOnMarkers.locked);
    fs::create_directories(image.parent_path());
    std::ofstream(image) << "broken";
    bool invalidImage{};
    try
    {
        editor.Save();
    }
    catch (const std::runtime_error&)
    {
        invalidImage = true;
    }
    CHECK(invalidImage && editor.Dirty() && LoadHudLayout(file) == beforeMarkers);
    fs::copy_file(assets.parent_path().parent_path() / "Game/OniTaiji/KitGear/Textures/UI/lockon.png",
                  image, fs::copy_options::overwrite_existing);
    editor.Save();
    editor.Reload();
    CHECK(editor.hud.lockOnMarkers.locked == "Definitions/Textures/UI/lockon.png");
    const auto savedHud = editor.hud;
    // 一度読み込めたフォントが編集中に壊れた場合も、保存済み HUD と編集内容を保持する。
    std::ofstream(font) << "invalid font";
    editor.hud.nameBoards.styles.at("Label").fontSize = 32;
    bool rejectedFont{};
    try
    {
        editor.Save();
    }
    catch (const std::runtime_error& error)
    {
        rejectedFont = std::string(error.what()).find("Font/test.ttf") != std::string::npos;
    }
    CHECK(rejectedFont && editor.Dirty() && LoadHudLayout(file) == savedHud);
    CHECK(editor.hud.nameBoards.styles.at("Label").fontSize == 32);
    CHECK(TTF_WasInit() == initCount);
    TTF_Quit();
    fs::copy_file(source, font, fs::copy_options::overwrite_existing);
    editor.Save();
    CHECK(LoadHudLayout(file) == editor.hud);
    editor.hud.nameBoards.Rename("Label", "Other");
    editor.Revert();
    CHECK(!editor.Dirty() && editor.hud.nameBoards.defaultStyle == "Label");
    editor.Reload();
    CHECK(editor.hud.nameBoards.Distance("Run").maxDistance == 30);
    auto& controls = editor.hud.slots.front().children.at(0);
    CHECK(!editor.hud.slots.front().widget);
    CHECK(controls.widget && !controls.widget->text);
    CHECK(controls.widget->font == HudWidgetStyle{}.font);
    CHECK(controls.widget->fontSize == HudWidgetStyle{}.fontSize);
    const auto copy = ParseHudLayout(HudLayoutJson(editor.hud));
    CHECK(!copy.slots.at(0).widget && copy.slots.at(0).children.at(0).widget);
    using Json = nlohmann::json;
    auto stored = [&] { return Json::parse(std::ifstream(file)).at("slots").at(0); };
    editor.Save();
    const auto minimal = stored();
    CHECK(!minimal.contains("widget") && minimal.at("layout").size() == 1);
    CHECK(minimal.at("children").at(0).at("widget") == Json::object());
    auto& footer = editor.hud.slots.front();
    footer.widget.emplace().alpha = 0;
    controls.layout.pivot = controls.layout.anchor;
    controls.widget->text = "";
    editor.Save();
    const auto fixed = LoadHudLayout(file);
    CHECK(fixed.slots.front().widget->alpha == 0);
    CHECK(fixed.slots.front().children.front().widget->text == "");
    CHECK(fixed.slots.front().children.front().layout.pivot == controls.layout.anchor);
    footer.widget.reset();
    controls.layout.pivot.reset();
    controls.widget->fontSize = 28;
    controls.widget->text = "Play";
    controls.widget->shadow = {.enabled = true, .opacity = 0.45f, .offset = Vector2(-3.5f, 1.5f)};
    editor.Save();
    auto saved = LoadHudLayout(file);
    const auto& style = *saved.slots.front().children.at(0).widget;
    CHECK(style.fontSize == 28 && style.text == "Play");
    CHECK(style.shadow == controls.widget->shadow);
    CHECK(HudLayoutJson(saved) == HudLayoutJson(editor.hud));
    controls.widget->shadow.enabled = false;
    editor.Save();
    CHECK(LoadHudLayout(file).Find(controls.id)->widget->shadow == controls.widget->shadow);
    controls.widget.emplace();
    editor.Save();
    CHECK(stored() == minimal);
    CHECK(!LoadHudLayout(file).slots.front().children.at(0).widget->text);
    controls.widget.reset();
    editor.Save();
    CHECK(!LoadHudLayout(file).slots.front().children.at(0).widget);
    for (const auto* invalid : {R"({"fontSize":0})", R"({"fontSize":257})", R"({"font":"../x.ttf"})",
                                R"({"shadow":{"enabled":true,"opacity":1.1,"offset":[0,1]}})",
                                R"({"shadow":{"enabled":false,"opacity":0.5,"offset":[2]}})",
                                R"({"color":[0,1,2]})", R"({"alpha":0.5})"})
    {
        auto data = nlohmann::json::parse(HudLayoutJson(saved));
        data["slots"][0]["children"][0]["widget"] = nlohmann::json::parse(invalid);
        bool rejected = false;
        try
        {
            ParseHudLayout(data.dump());
        }
        catch (const std::exception&)
        {
            rejected = true;
        }
        CHECK(rejected);
    }
    fs::remove_all(game);
}

// 親の位置やサイズを変更したときに、子スロットの画面上の配置が追従することを確かめる。
void HudHierarchy()
{
    namespace fs = std::filesystem;
    const auto assets = fs::temp_directory_path() / ("HudParents_" + std::to_string(SDL_GetTicksNS()));
    const auto path = assets / "KitGear/HUDs/Hierarchy.json";
    fs::create_directories(path.parent_path());
    std::ofstream(path) << R"({
        "version":1, "id":"Hierarchy", "slots":[
          {"id":"picture","type":"Image","texture":"Definitions/Textures/UI/messagebox.png",
           "drawOrder":80,"layout":{"anchor":"Center","size":[760,180]},
           "children":[{"id":"caption","type":"Text","layout":{"size":[80,20]}}]},
          {"id":"dialog","type":"MessageBox","layout":{"anchor":"Bottom","offset":[-110,-24],"size":[720,160]}}
        ]})";
    gear::HudEditor editor(game_entry::ProjectData(assets), "Hierarchy");
    const toy::UIRect root{Vector2(-160,0),Vector2(1600,720)};
    {
        gear::HudEditor removal(game_entry::ProjectData(assets), "Hierarchy");
        CHECK(!removal.DeleteSelected());
        CHECK(removal.Reparent("picture", "dialog", root));
        CHECK(removal.DeleteSelected() && removal.Dirty());
        CHECK(removal.hud.slots.size() == 1 && removal.hud.slots.front().id == "dialog");
        CHECK(removal.hud.slots.front().children.empty());
        CHECK(removal.DeleteSelected() && removal.hud.slots.empty());
        CHECK(!removal.DeleteSelected());
        removal.Revert();
        CHECK(!removal.Dirty() && removal.hud == editor.hud);
    }
    // 伸縮する子を別の親に移しても、表示矩形と固定サイズの設定は変えない。
    {
        gear::HudEditor nested(game_entry::ProjectData(assets), "Hierarchy");
        auto& caption = nested.hud.slots.front().children.front().layout;
        caption.stretch = toy::UIStretch::Both;
        caption.stretchMargin = Vector2(20, 15);
        caption.offset = Vector2(5, -3);
        const auto fixedSize = caption.size;
        const auto initial = nested.hud.Resolve(root).at("caption");
        CHECK(nested.Reparent("caption", "dialog", root));
        const auto moved = nested.hud.Resolve(root).at("caption");
        CHECK(moved.pos.x == initial.pos.x && moved.pos.y == initial.pos.y);
        CHECK(moved.size.x == initial.size.x && moved.size.y == initial.size.y);
        const auto size = nested.hud.slots.back().children.at(0).layout.size;
        CHECK(size.x == fixedSize.x && size.y == fixedSize.y);
    }
    const auto before = editor.hud.Resolve(root);
    CHECK(editor.Reparent("picture", "dialog", root));
    CHECK(!editor.Reparent("dialog", "picture", root));
    CHECK(!editor.Reparent("dialog", "dialog", root));
    CHECK(!editor.Reparent("picture", "missing", root));
    CHECK(editor.hud.slots.at(0).message.showBackground && editor.hud.slots.at(0).message.showBorder);
    auto legacy = nlohmann::json::parse(std::ifstream(path));
    legacy["slots"][1]["showFrame"] = false;
    bool rejected = false;
    try
    {
        ParseHudLayout(legacy.dump());
    }
    catch (const std::exception&)
    {
        rejected = true;
    }
    CHECK(rejected);
    for (bool background : {false, true})
    {
        for (bool border : {false, true})
        {
            auto& message = editor.hud.slots.at(0).message;
            message.showBackground = background;
            message.showBorder = border;
            const auto loaded = ParseHudLayout(HudLayoutJson(editor.hud)).slots.at(0).message;
            CHECK(loaded.showBackground == background && loaded.showBorder == border);
        }
    }
    auto& style = editor.hud.slots.at(0).message;
    CHECK(style.start.x == 16 && style.end.y == 16);
    style.showBackground = false;
    style.showBorder = true;
    style.start = Vector2(32, 12);
    style.end = Vector2(28, 20);
    style.textOffset = Vector2(-4, 3);
    editor.Save();
    editor.Reload();
    const auto after = editor.hud.Resolve(root);
    bool open = false, captionAllowed = true, captionVisible = true;
    HudBindings hud;
    auto place = [](const toy::UIRect&, const std::string&) {};
    HudMessageStyle applied;
    hud.BindMessageBox("dialog", root, [&](const toy::UIRect&, const HudMessageStyle& style) {
        applied = style;
    }, [&] { return open; });
    hud.Bind("caption", HudSlotType::Text, root, place, [&] { return captionAllowed; },
             [&](bool visible) { captionVisible = visible; });
    hud.SetLayout(editor.hud, root);
    CHECK(!applied.showBackground && applied.showBorder && !hud.Images().at(0).visible && !captionVisible);
    CHECK(applied.start.x == 32 && applied.start.y == 12 && applied.end.x == 28 && applied.end.y == 20);
    CHECK(applied.textOffset.x == -4 && applied.textOffset.y == 3);
    hud.MarkImagesApplied();
    editor.Preview(hud, root);
    CHECK(hud.ImagesChanged() && hud.Images().at(0).visible && !captionVisible);
    hud.MarkImagesApplied();
    editor.Preview(hud, root);
    CHECK(!hud.ImagesChanged());
    hud.SetImagePreview(false);
    CHECK(hud.ImagesChanged() && !hud.Images().at(0).visible && !captionVisible);
    hud.MarkImagesApplied();
    open = true;
    hud.UpdateVisibility();
    CHECK(!applied.showBackground && applied.showBorder && hud.ImagesChanged() && hud.Images().at(0).visible && captionVisible);
    hud.MarkImagesApplied();
    captionAllowed = false;
    hud.UpdateVisibility();
    CHECK(!hud.ImagesChanged() && !captionVisible && hud.Images().at(0).visible);
    open = false;
    captionAllowed = true;
    hud.UpdateVisibility();
    CHECK(hud.ImagesChanged() && !hud.Images().at(0).visible && !captionVisible);
    CHECK(editor.hud.slots.size() == 1);
    CHECK(after.at("caption").Left() == before.at("caption").Left());
    CHECK(after.at("picture").Top() == before.at("picture").Top());
    CHECK(after.at("picture").size.x == 760);
    CHECK(nlohmann::json::parse(std::ifstream(path)) == nlohmann::json::parse(HudLayoutJson(editor.hud)));
    editor.hud.slots.at(0).layout.offset.x += 25;
    CHECK(editor.hud.Resolve(root).at("caption").Left() == before.at("caption").Left() + 25);
    CHECK(editor.Reparent("picture", "", root));
    hud.SetLayout(editor.hud, root);
    CHECK(!applied.showBackground && applied.showBorder && hud.Images().at(0).visible && captionVisible);
    hud.SetLayout({}, root);
    CHECK(applied.showBackground && applied.showBorder && applied.start.x == 16 && applied.textOffset.y == 0);
    editor.hud.slots.at(0).message.showBackground = true;
    editor.hud.slots.at(0).message.showBorder = false;
    CHECK(!editor.Reparent("dialog", "caption", root));
    CHECK(editor.Reparent("dialog", "picture", root));
    editor.Save();
    editor.Reload();
    CHECK(editor.hud.slots.at(0).children.size() == 2);
    CHECK(editor.hud.slots.at(0).children.at(1).message.showBackground);
    CHECK(!editor.hud.slots.at(0).children.at(1).message.showBorder);
    CHECK(editor.hud.slots.at(0).drawOrder == 80);
    editor.hud.slots.at(0).children.at(1).message = {};
    editor.Save();
    const auto reset = nlohmann::json::parse(std::ifstream(path))["slots"][0]["children"][1];
    CHECK(!reset.contains("padding") && !reset.contains("textOffset"));
    CHECK(!reset.contains("showBackground") && !reset.contains("showBorder"));
    CHECK(editor.hud.Resolve(root).at("caption").Left() == before.at("caption").Left() + 25);
    fs::remove_all(assets);
}

void HudAssignmentTests()
{
    namespace fs = std::filesystem;
    const auto assets = fs::temp_directory_path() / ("HudShare_" + std::to_string(SDL_GetTicksNS()));
    const auto dir = assets / "KitGear/HUDs";
    fs::create_directories(dir);
    std::ofstream(dir / "Snow.json") << R"({"version":1,"id":"Snow","slots":[]})";
    std::ofstream(dir / "Field.json") << R"({"version":1,"id":"Field","slots":[
        {"id":"DialogueBox","type":"MessageBox","layout":{"size":[720,160]},"children":[
          {"id":"MboxPics","type":"Image","texture":"Definitions/Textures/UI/messagebox.png",
           "nineSlice":{"border":[24,24,24,24]},"layout":{"size":[760,180]}}]}]})";
    gear::HudEditor snow(game_entry::ProjectData(assets), "Snow");
    CHECK(snow.AvailableHuds() == std::vector<std::string>{"Field"});
    CHECK(LoadSceneHud(game_entry::ProjectData(assets), "Snow").id == "Snow");
    const auto mapping = assets / "KitGear/Scenes/Snow/HUD.json";
    CHECK(!fs::exists(mapping));
    snow.Assign("Field");
    CHECK(fs::exists(mapping) && !fs::exists(dir / "Snow.json.bak01"));
    CHECK(LoadSceneHud(game_entry::ProjectData(assets), "Snow").id == "Field");
    gear::HudEditor reopened(game_entry::ProjectData(assets), "Snow");
    CHECK(reopened.hud.slots.at(0).children.at(0).nineSlice.enabled);
    HudBindings hud;
    const auto root = toy::GetUIRootRect(nullptr);
    reopened.Preview(hud, root);
    CHECK(hud.Images().at(0).visible);
    hud.SetImagePreview(false);
    CHECK(!hud.Images().at(0).visible);
    {
        toy::Application app;
        game_entry::ProjectData::Mount(*app.GetAssetManager(), assets);
        // 描画デバイスを使わず、保存済みの枠とプレビューの切り替えを確認する。
        struct Room : IScene { Room() : IScene("Room") {} } scene;
        gear::HudEditor editor(game_entry::ProjectData(assets), "Room");
        editor.hud.slots.push_back({.id="Header", .layout={.size=Vector2(80, 30)}});
        editor.Save();
        scene.Init({&app});
        const auto saved = scene.Hud().Layout();
        editor.hud.slots.front().layout.size.x = 99;
        editor.Preview(scene.Hud(), root);
        CHECK(scene.Hud().Layout() != saved);
        std::ofstream(dir / "Room.json") << "{";
        editor.EndPreview(scene, root);
        CHECK(scene.Hud().Layout() == saved);
        fs::remove(dir / "Room.json");
        scene.Unload();
    }
    reopened.hud.slots.at(0).message.start.x = 31;
    reopened.Save();
    CHECK(LoadSceneHud(game_entry::ProjectData(assets), "Field").slots.at(0).message.start.x == 31);
    CHECK(LoadSceneHud(game_entry::ProjectData(assets), "Snow").slots.at(0).message.start.x == 31);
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
    CHECK(rejects([&] { reopened.Assign("../Field"); }));
    CHECK(rejects([&] { reopened.Assign("Missing"); }));
    CHECK(LoadSceneHud(game_entry::ProjectData(assets), "Snow").id == "Field");
    reopened.Assign("Snow");
    CHECK(fs::exists(mapping.string() + ".bak01"));
    CHECK(LoadSceneHud(game_entry::ProjectData(assets), "Snow").slots.empty());
    CHECK(rejects([&] { snow.Save(); }));
    CHECK(rejects([&] { snow.Assign("Snow"); }));
    snow.Reload();
    CHECK(snow.hud.id == "Snow");
    std::ofstream(mapping) << R"({"version":1,"hudID":"Missing"})";
    gear::HudEditor broken(game_entry::ProjectData(assets), "Snow");
    broken.Assign("Field");
    CHECK(broken.Reparent("MboxPics", "", root));
    CHECK(rejects([&] { broken.Assign("Snow"); }));
    CHECK(LoadSceneHud(game_entry::ProjectData(assets), "Snow").id == "Field");
    fs::remove_all(assets);
}

// HUD の編集操作を適用し、配置や階層が意図した状態で保持されるかを確認する。
void HudEditing()
{
    namespace fs = std::filesystem;
    const auto assets = fs::temp_directory_path() / ("HudDraft_" + std::to_string(SDL_GetTicksNS()));
    const auto dir = assets / "KitGear/HUDs";
    const auto file = dir / "Field.json";
    const auto source = fs::path(__FILE__).parent_path().parent_path() / "fixtures/HudLayout.json";
    auto json = nlohmann::json::parse(std::ifstream(source));
    fs::create_directories(dir);
    auto invalid = json;
    invalid["slots"][0]["children"][0]["style"] = "custom";
    std::ofstream(file) << invalid.dump();
    std::string reason;
    try
    {
        ParseHudLayout(invalid.dump());
    }
    catch (const std::invalid_argument& e)
    {
        reason = e.what();
    }
    CHECK(reason.find("style") != std::string::npos);
    gear::HudEditor rejected(game_entry::ProjectData(assets), "Field");
    CHECK(nlohmann::json::parse(std::ifstream(file)) == invalid);
    CHECK(!fs::exists(file.string() + ".bak01"));
    std::ofstream(file) << json.dump();
    gear::HudEditor editor(game_entry::ProjectData(assets), "Field");
    HudBindings bindings;
    toy::UIRect live;
    int updates = 0;
    bindings.Bind("PlayerHP", HudSlotType::Gauge, {Vector2(1,2), Vector2(3,4)},
        [&](const toy::UIRect& rect, const std::string& label) {
            ++updates;
            live = rect;
            if (!label.empty())
            {
                CHECK(label == "HP");
            }
        });
    const auto viewport = toy::GetUIRootRect(nullptr);
    editor.Preview(bindings, viewport);
    CHECK(live.Left() == 932 && live.Top() == 611);
    editor.Preview(bindings, viewport);
    CHECK(updates == 1);
    // ゲーム側と操作パネルは別の ImGui コンテキストを使用する。
    auto* previous = ImGui::GetCurrentContext();
    auto context = [](float w, float h) {
        auto* ctx = ImGui::CreateContext();
        ImGui::SetCurrentContext(ctx);
        auto& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = {w,h};
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        return ctx;
    };
    // ツールの座標系とゲームの座標系が異なる状態で選択・移動・リサイズを検証する。
    constexpr float toolScale = 0.5f;
    auto* canvas = context(1280 * toolScale, 720 * toolScale);
    auto* controls = context(520,660);
    auto frame = [&](float x, float y, bool down) {
        ImGui::SetCurrentContext(controls);
        ImGui::NewFrame();
        ImGui::SetNextWindowSize({510,650});
        ImGui::Begin("Scene Editor");
        editor.DrawPanel(viewport);
        ImGui::End();
        ImGui::Render();
        ImGui::SetCurrentContext(canvas);
        auto& io = ImGui::GetIO();
        io.AddMousePosEvent(x * toolScale, y * toolScale);
        io.AddMouseButtonEvent(ImGuiMouseButton_Left,down);
        ImGui::NewFrame();
        editor.DrawCanvas(viewport, Vector2(x,y) * toolScale, true);
        editor.Preview(bindings, viewport);
        ImGui::Render();
        CHECK(ImGui::GetDrawData()->TotalVtxCount > 0);
    };
    // 会話ボックスにも重なる HP 行を選択し、右下ハンドルを操作する。
    frame(950,620,false);
    frame(950,620,true);
    frame(940,618,true);
    frame(940,618,false);
    CHECK(editor.Dirty());
    const auto hpBox = editor.hud.Resolve(toy::GetUIRootRect(nullptr)).at("PlayerHP");
    CHECK(hpBox.Left() == 922 && hpBox.Top() == 609);
    CHECK(live.Left() == 922 && live.Top() == 609);
    frame(hpBox.Right(),hpBox.Bottom(),true);
    frame(hpBox.Right()+3,hpBox.Bottom()+1,true);
    frame(hpBox.Right()+3,hpBox.Bottom()+1,false);
    auto resizedHP = editor.hud.Resolve(toy::GetUIRootRect(nullptr)).at("PlayerHP");
    CHECK(resizedHP.size.x == 319 && resizedHP.size.y == 27);
    CHECK(live.size.x == 319 && live.size.y == 27);
    frame(500,570,false);
    frame(500,570,true);
    frame(500,570,false);
    CHECK(bindings.preview.id == "DialogueBox" && !bindings.preview.text.empty());
    CHECK(bindings.preview.rect.Left() == 280 && bindings.preview.style.start.x == 16);
    bindings.SetMessagePreview("DialogueBox", "プレビュー専用の文章");
    CHECK(bindings.preview.changed && bindings.preview.rect.Left() == 280);
    CHECK(HudLayoutJson(editor.hud).find("プレビュー専用の文章") == std::string::npos);
    bindings.SetImagePreview(false);
    CHECK(bindings.preview.id.empty());
    frame(500,570,false);
    CHECK(bindings.preview.id == "DialogueBox");
    frame(500,220,true);
    frame(500,220,false);
    CHECK(bindings.preview.id.empty());
    ImGui::DestroyContext(canvas);
    ImGui::DestroyContext(controls);
    ImGui::SetCurrentContext(previous);
    editor.Reload();
    CHECK(!editor.Dirty());
    editor.Preview(bindings, viewport);
    CHECK(live.Left() == 932 && live.size.x == 316);
    bindings.Resize({Vector2(-160, 0), Vector2(1600, 720)});
    CHECK(live.Left() == 1092);
    auto mismatch = editor.hud;
    mismatch.slots.front().children.front().type = HudSlotType::Text;
    bindings.SetLayout(mismatch, viewport);
    CHECK(live.Left() == 1 && live.size.x == 3);
    bindings.SetLayout({}, viewport);
    CHECK(live.Top() == 2 && live.size.y == 4);
    auto& panel = editor.hud.slots.at(0);
    const auto root = toy::GetUIRootRect(nullptr);
    const auto before = panel.layout.Resolve(root);
    gear::HudDrag move{before, root, before.pos};
    move.Apply(panel.layout, Vector2(820, 552));
    auto rects = editor.hud.Resolve(root);
    CHECK(rects.at("PlayerHP").Left() == 832 && rects.at("PlayerMP").Top() == 589);
    CHECK(panel.layout.offset.x == -120 && panel.layout.offset.y == -70);

    const auto moved = rects.at("PlayerStatus");
    gear::HudDrag corner{moved, root, moved.pos, -1, -1};
    corner.Apply(panel.layout, Vector2(800, 540));
    const auto resized = panel.layout.Resolve(root);
    CHECK(resized.size.x == 360 && resized.size.y == 110);
    CHECK(resized.Right() == moved.Right() && resized.Bottom() == moved.Bottom());
    CHECK(corner.Bounds(Vector2(1500, 900)).size.x == 1);
    auto& hp = panel.children.at(0).layout;
    gear::HudDrag right{hp.Resolve(resized), resized, Vector2::Zero, 1, 0};
    right.Apply(hp, Vector2(12, 40));
    CHECK(hp.size.x == 328 && hp.size.y == 26 && hp.offset.x == 12);

    editor.Save();
    CHECK(fs::exists(file.string() + ".bak01"));
    auto saved = nlohmann::json::parse(std::ifstream(file));
    CHECK(saved == nlohmann::json::parse(HudLayoutJson(editor.hud)));
    editor.Reload();
    CHECK(editor.hud.Resolve(root).at("PlayerHP").size.x == 328);
    editor.Preview(bindings, viewport);
    CHECK(live.size.x == 328);
    std::ofstream(file) << json.dump();
    bool conflict = false;
    try
    {
        editor.Save();
    }
    catch (const std::exception&)
    {
        conflict = true;
    }
    CHECK(conflict && LoadHudLayout(file).Resolve(root).at("PlayerHP").size.x == 316);

    gear::HudEditor fresh(game_entry::ProjectData(assets), "Snow");
    CHECK(fresh.hud.id == "Snow" && fresh.hud.slots.empty());
    fresh.hud.slots.push_back(editor.hud.slots.front());
    CHECK(fresh.AddStandardSlot(StandardHud::InteractionHint));
    CHECK(fresh.AddStandardSlot(StandardHud::DialogueBox));
    CHECK(!fresh.AddStandardSlot(StandardHud::DialogueBox));
    CHECK(!fresh.AddStandardSlot("Unknown"));
    fresh.Save();
    gear::HudEditor reopened(game_entry::ProjectData(assets), "Snow");
    CHECK(reopened.hud == fresh.hud);
    CHECK(reopened.hud.Find(StandardHud::InteractionHint)->widget.has_value());
    CHECK(reopened.hud.Find(StandardHud::InteractionHint)->widget->shadow.enabled);
    CHECK(reopened.hud.Find(StandardHud::DialogueBox)->type == HudSlotType::MessageBox);
    CHECK(LoadHudLayout(dir / "Snow.json").slots.at(0).id == "PlayerStatus");
    fs::remove_all(assets);

    toy::UILayout stretch;
    stretch.anchor = toy::UIAnchor::BottomRight;
    stretch.stretch = toy::UIStretch::Horizontal;
    stretch.size = Vector2(100, 24);
    gear::HudDrag left{stretch.Resolve(root), root, Vector2::Zero, -1, 0};
    left.Apply(stretch, Vector2(50, 0));
    CHECK(stretch.Resolve(root).Left() == 50 && stretch.Resolve(root).Right() == 1280);
}
} // namespace

void RunHudEditorTests()
{
    MenuFiles();
    OniTaijiHudSettings();
    HudImages();
    StudioHudWidgets();
    HudHierarchy();
    HudAssignmentTests();
    HudEditing();
}
} // namespace tests
