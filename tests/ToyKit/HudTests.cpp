#include "KitUI/HUD/StandardHud.h"
#include "TestSupport.h"
#include "Asset/Font/TextFont.h"
#include "KitUI/HUD/HudJson.h"
#include "../../ToyKit/src/KitUI/HUD/HudWidgetBinding.h"
#include "../../Game/ProjectData.h"
#include "KitUI/HUD/HudDocument.h"
#include "KitScene/IScene.h"
#include <fstream>
#include <filesystem>
#include "Utils/JsonHelper.h"

namespace tests {
namespace {
using namespace toy::kit;

void HudDocuments()
{
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / ("HudDocument_" + std::to_string(SDL_GetTicksNS()));
    fs::create_directories(root / "KitGear/Scenes/Field");
    struct Cleanup { fs::path path; ~Cleanup() { std::error_code ec; fs::remove_all(path, ec); } } cleanup{root};
    auto rejects = [](auto save) {
        try { save(); }
        catch (const std::runtime_error&) { return true; }
        return false;
    };
    for (const auto& entry : StandardHud::Catalog())
    {
        CHECK(*entry.displayName);
        CHECK(*StandardHud::Find(entry.preset.id) == entry.preset);
    }
    HudBindings bindings;
    for (const auto& slot : StandardHud::Slots())
    {
        bool reserved = false;
        try { bindings.BindText(slot.id, [] { return "override"; }); }
        catch (const std::invalid_argument&) { reserved = true; }
        CHECK(reserved);
    }
    HudLayoutDesc probe{"Field"};
    auto& markers = probe.lockOnMarkers;
    auto input = nlohmann::json::parse(HudLayoutJson(probe));
    input["lockOnMarkers"] = nlohmann::json::object();
    CHECK(ParseHudLayout(input.dump()) == probe);
    CHECK(markers.Includes("Orc"));
    input["lockOnMarkers"]["locked"] = "Definitions/Textures/UI/lockon.png";
    input["lockOnMarkers"]["characters"] = {"Orc"};
    const auto lockedOnly = ParseHudLayout(input.dump());
    CHECK(lockedOnly.lockOnMarkers.candidate.empty());
    CHECK(lockedOnly.lockOnMarkers.Includes("Orc") && !lockedOnly.lockOnMarkers.Includes("Master"));
    CHECK(ParseHudLayout(HudLayoutJson(lockedOnly)) == lockedOnly);
    input["lockOnMarkers"]["characters"] = {"Orc", "Orc"};
    CHECK(rejects([&] { ParseHudLayout(input.dump()); }));
    markers.candidate = "Definitions/Textures/UI/candidate.png";
    markers.characters.emplace();
    CHECK(!markers.Includes("Orc"));
    CHECK(ParseHudLayout(HudLayoutJson(probe)) == probe);
    markers.characters->insert("Orc");
    markers.enabled = false;
    markers.fitToGroundPlane = false;
    markers.size = Vector2(3, 4);
    markers.groundLift = .1f;
    CHECK(ParseHudLayout(HudLayoutJson(probe)) == probe);
    markers.size.x = 0;
    CHECK(rejects([&] { probe.Validate(); }));
    markers.size.x = 5;
    markers.locked = "Definitions/Textures/../test.png";
    CHECK(rejects([&] { probe.Validate(); }));
    markers = {};
    auto& boards = probe.nameBoards;
    boards.styles["Name"] = {};
    boards.styles["Health"].showHp = true;
    boards.defaultStyle = "Name";
    boards.characters = {{"Orc", "Health"}, {"Cast", ""}};
    boards.distance = {30, 5};
    boards.scenes["River"] = {};
    CHECK(ParseHudLayout(HudLayoutJson(probe)) == probe);
    CHECK(boards.Find("Orc")->showHp && !boards.Find("NPC")->showHp && !boards.Find("Cast"));
    CHECK(boards.Distance("Field").maxDistance == 30 && boards.Distance("River").maxDistance == 0);
    CHECK(boards.enabled);
    boards.enabled = false;
    CHECK(ParseHudLayout(HudLayoutJson(probe)) == probe);
    boards.Rename("Health", "HP");
    CHECK(boards.characters.at("Orc") == "HP" && !boards.Remove("HP"));
    boards.characters.erase("Orc");
    CHECK(boards.Remove("HP"));
    boards.characters["Orc"] = "Missing";
    CHECK(rejects([&] { probe.Validate(); }));
    boards.characters.clear();
    boards.distance.fadeDistance = -1;
    CHECK(rejects([&] { probe.Validate(); }));
    HudLayoutDesc standard{"Field", StandardHud::Slots()};
    CHECK(ParseHudLayout(HudLayoutJson(standard)) == standard);
    auto limits = standard;
    auto& shadow = limits.slots.front().widget->shadow;
    shadow.offset = Vector2(HudTextShadow::kMinOffset, HudTextShadow::kMaxOffset);
    CHECK(ParseHudLayout(HudLayoutJson(limits)) == limits);
    shadow.offset.x = HudTextShadow::kMinOffset - 1.0f;
    CHECK(rejects([&] { limits.Validate(); }));
    shadow.enabled = false;
    shadow.offset = Vector2(0, HudTextShadow::kMaxOffset + 1.0f);
    CHECK(rejects([&] { HudLayoutJson(limits); }));
    auto invalid = standard;
    invalid.slots.front().widget->text = "fixed";
    CHECK(rejects([&] { invalid.Validate(); }));
    invalid.slots.front().widget.reset();
    CHECK(rejects([&] { invalid.Validate(); }));
    invalid = standard;
    invalid.slots.back().type = HudSlotType::Panel;
    CHECK(rejects([&] { invalid.Validate(); }));
    invalid = standard;
    invalid.slots.back().children.push_back(standard.slots.front());
    CHECK(rejects([&] { invalid.Validate(); }));
    HudDocument doc(game_entry::ProjectData(root), "Field");
    doc.Reload();
    CHECK(doc.IsNew() && doc.Baseline().id == "Field");
    auto layout = doc.Baseline();
    layout.nameBoards.styles["Label"].font = "Font/test.ttf";
    layout.nameBoards.defaultStyle = "Label";
    CHECK(rejects([&] { doc.Save(layout); }));
    const auto font = doc.Paths().Resolve("Font/test.ttf");
    fs::create_directories(font.parent_path());
    const auto initCount = TTF_WasInit();
    std::ofstream(font) << "invalid font";
    CHECK(rejects([&] { doc.Save(layout); }));
    CHECK(doc.IsNew() && !fs::exists(doc.File()) && TTF_WasInit() == initCount);
    const auto assets = fs::path(__FILE__).parent_path().parent_path().parent_path() / "ToyKit/Assets";
    fs::copy_file(assets / "Font/rounded-mplus-1c-bold.ttf", font, fs::copy_options::overwrite_existing);
    doc.Save(layout);
    CHECK(TTF_WasInit() == initCount);
    CHECK(!doc.IsNew() && LoadSceneHud(game_entry::ProjectData(root), "Field") == layout);
    doc.Save(layout);
    std::ofstream(doc.File(), std::ios::app) << " ";
    CHECK(rejects([&] { doc.Save(layout); }));
    doc.Reload();
    doc.Save(layout);

    SaveHudLayout(game_entry::ProjectData(root), {"Shared", {}}, {});
    CHECK(doc.AvailableHuds() == std::vector<std::string>{"Shared"});
    auto original = LoadHudAssignment(game_entry::ProjectData(root), "Field");
    SaveHudAssignment(game_entry::ProjectData(root), "Field", original, "Shared");
    CHECK(rejects([&] { doc.Save(layout); }));
    doc.Reload();
    CHECK(doc.Id() == "Shared" && doc.Baseline().id == "Shared");
    fs::remove(doc.File());
    CHECK(rejects([&] { doc.Reload(); }));
    CHECK(doc.Baseline().id == "Shared");
    HudDocument recover(game_entry::ProjectData(root), "Field");
    CHECK(rejects([&] { recover.Reload(); }));
    recover.Assign("Field");
    recover.Reload();
    CHECK(recover.Baseline() == layout);

    const game_entry::ProjectData paths(root);
    const auto outside = root / "Outside";
    fs::create_directory(outside);
    const auto link = paths.Directory(DefinitionPaths::Scenes) / "Linked";
    const auto linked = LoadHudAssignment(paths, "Linked");
    std::error_code ec;
    fs::create_directory_symlink(outside, link, ec);
    if (!ec)
    {
        using Kind = DefinitionPaths::SceneFile;
        for (auto kind : {Kind::Layout, Kind::Audio, Kind::Environment, Kind::Phases, Kind::HudAssignment})
        {
            const auto logical = DefinitionPaths::ScenePath("Linked", kind);
            CHECK(paths.SceneDestination(logical, kind).empty());
            CHECK(!paths.IsSceneDestination(paths.Resolve(logical), kind));
        }
        CHECK(rejects([&] { LoadHudAssignment(paths, "Linked"); }));
        CHECK(rejects([&] { SaveHudAssignment(paths, "Linked", linked, "Field"); }));
        CHECK(fs::is_empty(outside));
        fs::rename(root / "KitGear/HUDs", root / "KitGear/OriginalHUDs");
        fs::create_directory_symlink(outside, root / "KitGear/HUDs");
        CHECK(rejects([&] { SaveHudLayout(paths, layout, {}); }));
        CHECK(fs::is_empty(outside));
    }
}

void HudReload()
{
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / ("HudReload_" + std::to_string(SDL_GetTicksNS()));
    struct Cleanup { fs::path path; ~Cleanup() { std::error_code ec; fs::remove_all(path, ec); } } cleanup{root};
    DefinitionPaths paths(root, {root / "Data", {{"Scenes", "Maps"}, {"HUDs", "UI"}}});
    fs::create_directories(paths.Directory(DefinitionPaths::HUDs));
    toy::Application app;
    paths.Mount(*app.GetAssetManager());
    struct Room : IScene { Room() : IScene("Room") {} } scene;
    scene.Init({&app});
    CHECK(scene.Hud().Layout().slots.empty());
    const HudLayoutDesc shared{"Shared", {{.id="Header", .layout={.size=Vector2(120, 40)}}}};
    const auto file = paths.Resolve(DefinitionPaths::HUD("Shared"));
    SaveHudLayout(paths, shared, {});
    auto assignment = LoadHudAssignment(paths, "Room");
    SaveHudAssignment(paths, "Room", assignment, "Shared");
    CHECK(scene.ReloadDefinitions(toy::kit::SceneReloadScope::Hud) && scene.Hud().Layout() == shared);
    const auto before = scene.CheckScene();
    std::ofstream(file) << "{";
    CHECK(scene.CheckScene() == before);
    CHECK(!scene.ReloadDefinitions(toy::kit::SceneReloadScope::Hud) && scene.Hud().Layout() == shared);
    CHECK(!scene.CheckScene().empty());
    fs::remove(file);
    CHECK(!scene.ReloadDefinitions(toy::kit::SceneReloadScope::Hud) && scene.Hud().Layout() == shared);
    std::ofstream(assignment.path) << R"({"version":1,"hudID":"../Bad"})";
    CHECK(!scene.ReloadDefinitions(toy::kit::SceneReloadScope::Hud) && scene.Hud().Layout() == shared);
    fs::remove(assignment.path);
    CHECK(scene.ReloadDefinitions(toy::kit::SceneReloadScope::Hud) && scene.Hud().Layout().slots.empty());
    scene.Unload();
}

void HudLayouts()
{
    const auto path = std::filesystem::path(__FILE__).parent_path().parent_path() / "fixtures/HudLayout.json";
    const auto hud = LoadHudLayout(path);
    CHECK(hud.id == "Field");
    struct CodeHud : IScene { using IScene::SetHudLayout; };
    CodeHud scene;
    scene.SetHudLayout(hud);
    auto duplicate = hud;
    duplicate.slots.push_back(hud.slots.front());
    bool duplicateRejected = false;
    try
    {
        scene.SetHudLayout(std::move(duplicate));
    }
    catch (const std::runtime_error&)
    {
        duplicateRejected = true;
    }
    CHECK(duplicateRejected);
    const auto& panel = hud.slots.front();
    CHECK(panel.type == HudSlotType::Panel && panel.children.size() == 3);
    CHECK(panel.children[2].type == HudSlotType::Gauge && panel.children[2].label == "魔法");
    const auto json = HudLayoutJson(hud);
    auto loaded = ParseHudLayout(json);
    CHECK(HudLayoutJson(loaded) == json);

    const auto boxes = loaded.Resolve(toy::GetUIRootRect(nullptr));
    CHECK(boxes.size() == 7);
    CHECK(boxes.at("PlayerStatus").Left() == 920 && boxes.at("PlayerStatus").Top() == 602);
    CHECK(boxes.at("PlayerHP").Left() == 932 && boxes.at("PlayerHP").Top() == 611);
    CHECK(boxes.at("PlayerMP").Top() == 639 && boxes.at("MagicCooldown").Top() == 667);
    CHECK(boxes.at("Clock").Left() == 1100 && boxes.at("InteractionHint").Top() == 590);
    CHECK(boxes.at("DialogueBox").Left() == 280 && boxes.at("DialogueBox").Bottom() == 696);
    const auto wide = loaded.Resolve({Vector2(-160, 0), Vector2(1600, 720)});
    CHECK(wide.at("PlayerStatus").Right() == 1420 && wide.at("PlayerHP").Left() == 1092);
    CHECK(wide.at("DialogueBox").Left() == 280);

    auto& layout = loaded.slots.back().layout;
    layout.stretch = toy::UIStretch::Horizontal;
    layout.stretchMargin = Vector2(30, 0);
    layout.pivot = toy::UIAnchor::BottomLeft;
    const auto stretched = ParseHudLayout(HudLayoutJson(loaded));
    CHECK(stretched.slots.back().layout.pivot == toy::UIAnchor::BottomLeft);
    CHECK(stretched.Resolve(toy::GetUIRootRect(nullptr)).at("DialogueBox").size.x == 1220);

    auto rejected = [](const nlohmann::json& value) {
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
    auto data = nlohmann::json::parse(json);
    data["slots"][0]["children"][0]["id"] = "Clock";
    CHECK(rejected(data));
    for (auto change : {R"({"type":"Unknown"})", R"({"layout":{"size":[0,10]}})",
                        R"({"layout":{"anchor":"Wrong"}})", R"({"children":[]})"})
    {
        data = nlohmann::json::parse(json);
        data["slots"][1].merge_patch(nlohmann::json::parse(change));
        CHECK(rejected(data));
    }
}

void HudWidgets()
{
    toy::Application app;
    HudBindings hud;
    const toy::UIRect root{Vector2::Zero, Vector2(1280, 720)};
    const toy::UIRect fallback{Vector2(10, 20), Vector2(316, 26)};
    auto layout = LoadHudLayout(std::filesystem::path(__FILE__).parent_path().parent_path() / "fixtures/HudLayout.json");
    int checks = 0;
    for (int visit = 0; visit < 2; ++visit)
    {
        bool visible = true;
        toy::Actor owner(&app);
        toy::kit::detail::GaugeState hp;
        float panelX = 0;
        toy::kit::detail::BindWidget(owner, hud, "PlayerStatus", HudSlotType::Panel, fallback,
            [&](const toy::UIRect& rect, const std::string&) { panelX = rect.Left(); },
            [&] { ++checks; return visible; }, [](bool) {});
        toy::kit::detail::BindWidget(owner, hud, "PlayerHP", HudSlotType::Gauge, fallback,
            [&](const toy::UIRect& rect, const std::string&) { hp.Resize(rect); },
            {}, [&](bool show) { hp.visible = show; });
        hp.SetValue(5, 10);
        hud.SetLayout(layout, root);
        CHECK(panelX == 920);
        CHECK(hp.IsFillVisible() && hp.FillWidth() == 90);
        hp.SetValue(5, 0);
        CHECK(!hp.IsFillVisible() && hp.ratio == 0);
        hp.SetRatio(-1);
        CHECK(!hp.IsFillVisible() && hp.ratio == 0);
        visible = false;
        hud.UpdateVisibility();
        hp.SetValue(20, 10);
        CHECK(!hp.IsFillVisible());
        CHECK(hp.ratio == 1);
        auto edited = layout;
        edited.slots.front().children.front().layout.size.x = 416;
        hud.SetLayout(edited, root);
        CHECK(!hp.IsFillVisible() && hp.FillWidth() == 280);
        visible = true;
        hud.UpdateVisibility();
        CHECK(hp.IsFillVisible());
        hud.SetLayout({}, root);
        CHECK(panelX == 10 && hp.FillWidth() == 180);
        const int before = checks;
        owner.DestroyActor();
        hud.SetLayout(layout, root);
        CHECK(checks == before);
    }
    hud.UpdateVisibility();
}

} // namespace

void RunHudTests()
{
    HudBindings bindings;
    ActorHud hud(bindings);
    const CharacterStatus hp{12, 20, false, true};
    CHECK(ActorHud::NameText("A", hp) == "A  HP 12/20");
    CHECK(ActorHud::HealthText("Boss", hp) == "Boss  12 / 20");
    CHECK(ActorHud::NameText("A", {}) == "A");
    auto read = [hp] { return hp; };
    const auto first = hud.BindHealth("Boss", read, {});
    const auto second = hud.BindHealth("Party", read, {});
    hud.SetVisible(first, false);
    hud.SetAllVisible(false);
    CHECK(!hud.IsVisible(second));
    hud.SetAllVisible(true);
    CHECK(!hud.IsVisible(first) && hud.IsVisible(second));
    const auto next = hud.BindHealth("Boss", read, {});
    int checks{};
    hud.ShowNameBoardsWhen([&checks]
    {
        ++checks;
        return checks == 1;
    });
    hud.Collect();
    CHECK(checks == 2 && hud.IsVisible(next));
    hud.Remove(first);
    CHECK(hud.IsVisible(next));
    hud.Remove(second);
    CHECK(!hud.IsVisible(second) && hud.IsVisible(next));
    hud.Clear();
    CHECK(!hud.IsVisible(next));
    hud.Update();
    CHECK(checks == 2);

    // HUD を先に破棄しても、値と表示条件が Scene の参照を保持しない。
    auto capture = std::make_shared<int>(10);
    {
        ActorHud transient(bindings);
        transient.BindHealth("Boss", [capture]
        {
            return CharacterStatus{*capture, 20, false, true};
        }, [capture] { return *capture > 0; });
        CHECK(capture.use_count() == 3);
    }
    CHECK(capture.use_count() == 1);

    // 別の所有者が値を登録し直した後、旧所有者の破棄で新しい登録を外さない。
    HudBindings::GaugeId current{};
    {
        ActorHud previous(bindings);
        previous.BindHealth("Boss", read, {});
        current = bindings.BindGauge("Boss", [capture] { return *capture / 20.f; });
    }
    CHECK(capture.use_count() == 2);
    CHECK(bindings.UnbindGauge("Boss", current));
    CHECK(!bindings.UnbindGauge("Boss", current));
    CHECK(capture.use_count() == 1);

    HudDocuments();
    HudReload();
    HudLayouts();
    HudWidgets();
}
} // namespace tests
