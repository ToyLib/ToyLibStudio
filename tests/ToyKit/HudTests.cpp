#include "TestSupport.h"
#include "Asset/Font/TextFont.h"
#include "KitUI/HUD/HudLayout.h"
#include "../../ToyKit/src/KitUI/HUD/HudWidgetBinding.h"
#include <imgui.h>
#include "../../ToyKitGear/src/GearEditor/HUD/HudEditor.h"
#include "KitStudio/StudioPaths.h"
#include "KitScene/IScene.h"
#include <fstream>
#include <filesystem>
#include "Utils/JsonHelper.h"

namespace tests {
namespace {
using namespace toy::kit;

void HudLayouts()
{
    const auto path = std::filesystem::path(__FILE__).parent_path().parent_path() / "fixtures/HudLayout.json";
    const auto hud = LoadHudLayout(path);
    CHECK(hud.id == "Field");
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

void HudImages()
{
    namespace fs = std::filesystem;
    using Json = nlohmann::json;
    const fs::path assets = fs::temp_directory_path() / ("HudImages_" + std::to_string(SDL_GetTicksNS()));
    const auto path = assets / "Studio/HUDs/Images.json";
    fs::create_directories(path.parent_path());
    auto data = Json::parse(R"({
        "version":1, "id":"Images", "slots":[
          {"id":"frame","type":"Panel","layout":{"offset":[10,20],"size":[300,200]},
           "children":[
              {"id":"icon","type":"Image","texture":"Studio/Textures/UI/lockon.png","drawOrder":120,
               "layout":{"offset":[20,30],"size":[64,64]},"keep":true}
           ]},
          {"id":"bg","type":"Image","texture":"Studio/Textures/Field/tree.png",
           "layout":{"size":[300,200]}},
          {"id":"empty","type":"Image","layout":{"size":[20,20]}}
        ]})");
    std::ofstream(path) << data.dump();
    HudEditor editor(assets, "Images");
    HudBindings bindings;
    const auto root = toy::GetUIRootRect(nullptr);
    editor.Preview(bindings, root);
    const auto& images = bindings.Images();
    CHECK(bindings.ImagesChanged() && images.size() == 2);
    CHECK(images[0].drawOrder == 100 && images[1].drawOrder == 120);
    CHECK(images[1].texture == "Studio/Textures/UI/lockon.png");
    CHECK(images[1].rect.Left() == 30 && images[1].rect.Top() == 50);
    CHECK(images[1].rect.size.x == 64 && images[1].rect.size.y == 64);
    bindings.MarkImagesApplied();
    editor.Preview(bindings, root);
    CHECK(!bindings.ImagesChanged());

    auto& icon = editor.hud.slots.at(0).children.at(0);
    icon.texture = "Studio/Textures/UI/candidate.png";
    icon.drawOrder = 80;
    CHECK(!images[1].nineSlice.enabled);
    icon.nineSlice = {true, 8, 10, 12, 14, .5f};
    editor.Save();
    editor.Reload();
    editor.Preview(bindings, root);
    CHECK(images.size() == 2 && images[0].drawOrder == 80);
    CHECK(images[0].texture == "Studio/Textures/UI/candidate.png");
    const HudNineSlice expected{true, 8, 10, 12, 14, .5f};
    CHECK(images[0].nineSlice == expected);
    CHECK(expected.Fits(21,25) && !expected.Fits(20,25) && !expected.Fits(21,24));
    editor.hud.slots[0].children[0].nineSlice = {};
    editor.Save();
    editor.Reload();
    editor.Preview(bindings, root);
    CHECK(!images[0].nineSlice.enabled);
    CHECK(Json::parse(std::ifstream(path))["slots"][0]["children"][0]["keep"] == true);
    editor.hud.slots[0].children[0].texture.clear();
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
    data["slots"][1]["texture"] = "Studio/Textures/../outside.png";
    CHECK(rejected(data));
    data["slots"][1]["texture"] = "Studio/Textures/UI/lockon.png";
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

void StudioHudWidgets()
{
    namespace fs = std::filesystem;
    const auto game = fs::temp_directory_path() / ("StudioHud_" + std::to_string(SDL_GetTicksNS()));
    fs::create_directories(game / "Studio/HUDs");
    const auto file = game / "Studio/HUDs/Run.json";
    fs::copy_file(fs::path(__FILE__).parent_path().parent_path().parent_path() / "Game/StarRelay/Studio/HUDs/Run.json", file);
    HudEditor editor(game, "Run");
    auto& controls = editor.hud.slots.at(1).children.at(0);
    CHECK(controls.widget && !controls.widget->text);
    controls.widget->fontSize = 28;
    controls.widget->text = "Play";
    editor.Save();
    auto saved = LoadHudLayout(file);
    const auto& style = *saved.slots.at(1).children.at(0).widget;
    CHECK(style.fontSize == 28 && style.text == "Play");
    CHECK(HudLayoutJson(saved) == HudLayoutJson(editor.hud));
    controls.widget->text.reset();
    editor.Save();
    CHECK(!LoadHudLayout(file).slots.at(1).children.at(0).widget->text);
    controls.widget.reset();
    editor.Save();
    CHECK(!LoadHudLayout(file).slots.at(1).children.at(0).widget);
    for (const auto* invalid : {R"({"fontSize":0})", R"({"fontSize":257})", R"({"font":"../x.ttf"})",
                                R"({"color":[0,1,2]})", R"({"alpha":0.5})"})
    {
        auto data = nlohmann::json::parse(HudLayoutJson(saved));
        data["slots"][1]["children"][0]["widget"] = nlohmann::json::parse(invalid);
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
    const auto path = assets / "Studio/HUDs/Hierarchy.json";
    fs::create_directories(path.parent_path());
    std::ofstream(path) << R"({
        "version":1, "id":"Hierarchy", "slots":[
          {"id":"picture","type":"Image","texture":"Studio/Textures/UI/messagebox.png",
           "drawOrder":80,"keep":true,"layout":{"anchor":"Center","size":[760,180]},
           "children":[{"id":"caption","type":"Text","layout":{"size":[80,20]}}]},
          {"id":"dialog","type":"MessageBox","layout":{"anchor":"Bottom","offset":[-110,-24],"size":[720,160]}}
        ]})";
    HudEditor editor(assets, "Hierarchy");
    const toy::UIRect root{Vector2(-160,0),Vector2(1600,720)};
    // 伸縮する子を別の親に移しても、表示矩形と固定サイズの設定は変えない。
    {
        HudEditor nested(assets, "Hierarchy");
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
    CHECK(nlohmann::json::parse(std::ifstream(path))["slots"][0]["children"][0]["keep"] == true);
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
    CHECK(editor.hud.Resolve(root).at("caption").Left() == before.at("caption").Left() + 25);
    fs::remove_all(assets);
}

void HudAssignmentTests()
{
    namespace fs = std::filesystem;
    const auto assets = fs::temp_directory_path() / ("HudShare_" + std::to_string(SDL_GetTicksNS()));
    const auto dir = assets / "Studio/HUDs";
    fs::create_directories(dir);
    std::ofstream(dir / "Snow.json") << R"({"version":1,"id":"Snow","slots":[]})";
    std::ofstream(dir / "Field.json") << R"({"version":1,"id":"Field","slots":[
        {"id":"DialogueBox","type":"MessageBox","layout":{"size":[720,160]},"children":[
          {"id":"MboxPics","type":"Image","texture":"Studio/Textures/UI/messagebox.png",
           "nineSlice":{"border":[24,24,24,24]},"layout":{"size":[760,180]}}]}]})";
    HudEditor snow(assets, "Snow");
    CHECK(snow.AvailableHuds() == std::vector<std::string>{"Field"});
    CHECK(LoadSceneHud(assets, "Snow").id == "Snow");
    const auto mapping = assets / "Studio/Scenes/Snow/HUD.json";
    CHECK(!fs::exists(mapping));
    snow.Assign("Field");
    CHECK(fs::exists(mapping) && !fs::exists(dir / "Snow.json.bak01"));
    CHECK(LoadSceneHud(assets, "Snow").id == "Field");
    HudEditor reopened(assets, "Snow");
    CHECK(reopened.hud.slots.at(0).children.at(0).nineSlice.enabled);
    HudBindings hud;
    const auto root = toy::GetUIRootRect(nullptr);
    reopened.Preview(hud, root);
    CHECK(hud.Images().at(0).visible);
    hud.SetImagePreview(false);
    CHECK(!hud.Images().at(0).visible);
    reopened.hud.slots.at(0).message.start.x = 31;
    reopened.Save();
    CHECK(LoadSceneHud(assets, "Field").slots.at(0).message.start.x == 31);
    CHECK(LoadSceneHud(assets, "Snow").slots.at(0).message.start.x == 31);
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
    CHECK(LoadSceneHud(assets, "Snow").id == "Field");
    reopened.Assign("Snow");
    CHECK(fs::exists(mapping.string() + ".bak01"));
    CHECK(LoadSceneHud(assets, "Snow").slots.empty());
    CHECK(rejects([&] { snow.Save(); }));
    CHECK(rejects([&] { snow.Assign("Snow"); }));
    snow.Reload();
    CHECK(snow.hud.id == "Snow");
    std::ofstream(mapping) << R"({"version":1,"hudID":"Missing"})";
    HudEditor broken(assets, "Snow");
    broken.Assign("Field");
    CHECK(broken.Reparent("MboxPics", "", root));
    CHECK(rejects([&] { broken.Assign("Snow"); }));
    CHECK(LoadSceneHud(assets, "Snow").id == "Field");
    fs::remove_all(assets);
}

// HUD の編集操作を適用し、配置や階層が意図した状態で保持されるかを確認する。
void HudEditing()
{
    namespace fs = std::filesystem;
    const auto assets = fs::temp_directory_path() / ("HudDraft_" + std::to_string(SDL_GetTicksNS()));
    const auto dir = assets / "Studio/HUDs";
    const auto file = dir / "Field.json";
    const auto source = fs::path(__FILE__).parent_path().parent_path() / "fixtures/HudLayout.json";
    auto json = nlohmann::json::parse(std::ifstream(source));
    json["slots"][0]["children"][0]["style"] = "custom";
    fs::create_directories(dir);
    std::ofstream(file) << json.dump();
    HudEditor editor(assets, "Field");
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
    HudDrag move{before, root, before.pos};
    move.Apply(panel.layout, Vector2(820, 552));
    auto rects = editor.hud.Resolve(root);
    CHECK(rects.at("PlayerHP").Left() == 832 && rects.at("PlayerMP").Top() == 589);
    CHECK(panel.layout.offset.x == -120 && panel.layout.offset.y == -70);

    const auto moved = rects.at("PlayerStatus");
    HudDrag corner{moved, root, moved.pos, -1, -1};
    corner.Apply(panel.layout, Vector2(800, 540));
    const auto resized = panel.layout.Resolve(root);
    CHECK(resized.size.x == 360 && resized.size.y == 110);
    CHECK(resized.Right() == moved.Right() && resized.Bottom() == moved.Bottom());
    CHECK(corner.Bounds(Vector2(1500, 900)).size.x == 1);
    auto& hp = panel.children.at(0).layout;
    HudDrag right{hp.Resolve(resized), resized, Vector2::Zero, 1, 0};
    right.Apply(hp, Vector2(12, 40));
    CHECK(hp.size.x == 328 && hp.size.y == 26 && hp.offset.x == 12);

    editor.Save();
    CHECK(fs::exists(file.string() + ".bak01"));
    auto saved = nlohmann::json::parse(std::ifstream(file));
    CHECK(saved["slots"][0]["children"][0]["style"] == "custom");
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

    HudEditor fresh(assets, "Snow");
    CHECK(fresh.hud.id == "Snow" && fresh.hud.slots.empty());
    fresh.hud.slots.push_back(editor.hud.slots.front());
    fresh.Save();
    CHECK(LoadHudLayout(dir / "Snow.json").slots.at(0).id == "PlayerStatus");
    fs::remove_all(assets);

    toy::UILayout stretch;
    stretch.anchor = toy::UIAnchor::BottomRight;
    stretch.stretch = toy::UIStretch::Horizontal;
    stretch.size = Vector2(100, 24);
    HudDrag left{stretch.Resolve(root), root, Vector2::Zero, -1, 0};
    left.Apply(stretch, Vector2(50, 0));
    CHECK(stretch.Resolve(root).Left() == 50 && stretch.Resolve(root).Right() == 1280);
}
} // namespace

void RunHudTests()
{
    HudLayouts();
    HudImages();
    HudWidgets();
    StudioHudWidgets();
    HudHierarchy();
    HudAssignmentTests();
    HudEditing();
}
} // namespace tests
