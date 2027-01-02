#include "../../Game/ProjectData.h"
#include "KitStudio/Asset/AssetReferences.h"
#include "TestSupport.h"
#include "AssetDesigner/Document.h"
#include "AssetDesigner/NavigationHistory.h"
#include "AssetBrowser/Library.h"
#include <fstream>
#include <chrono>

namespace tests {
void RunAssetBrowserTests()
{
    using namespace studio::assets;
    namespace fs = std::filesystem;
    CHECK(Folder("Definitions/Objects/Props/Box.json") == "Objects");
    CHECK(Folder("Definitions/Terrain/Box.json").empty());
    CHECK(Folder("Definitions/Objects/Sub/../Box.json").empty());
    CHECK(Folder("Definitions/Projectiles/Sub/Box.json").empty());
    CHECK(Folder("Definitions/Particles/Fx/Box.json") == "Particles");
    CHECK(Folder("Definitions/Characters/Nested/Box.json").empty());
    CHECK(!NeedsSave(false, false, false));
    CHECK(NeedsSave(false, true, false));
    CHECK(!NeedsSave(true, true, false));
    CHECK(NeedsSave(true, true, true));
    {
        using Action = NavigationHistory::Action;
        NavigationHistory navigation;
        const Key draft{"Game", "Particles", {}, 1};
        const Key saved{"Game", "Particles", "Definitions/Particles/Fire.json"};
        const Key shot{"Game", "Projectiles", "Definitions/Projectiles/Arrow.json"};
        navigation.Commit(Action::Select, {}, false);
        CHECK(!navigation.Target(Action::Back));
        navigation.Commit(Action::Select, draft, true);
        navigation.Replace(draft, saved);
        CHECK(navigation.Target(Action::Back) && *navigation.Target(Action::Back) == saved);
        navigation.Commit(Action::Back, shot, true);
        navigation.Commit(Action::Reload, saved, true);
        CHECK(navigation.Target(Action::Forward) && *navigation.Target(Action::Forward) == shot);
        navigation.Commit(Action::Forward, saved, true);
        navigation.Commit(Action::Back, shot, true);
        navigation.Commit(Action::Select, saved, true);
        CHECK(!navigation.Target(Action::Forward));
        navigation.Commit(Action::Close, saved, true);
        CHECK(!navigation.Target(Action::Back));
    }
    History<int> history;
    history.Record(1);
    history.Record(2);
    CHECK(*history.Step(-1) == 1);
    CHECK(*history.Step(1) == 2);
    history.Step(-1);
    history.Record(3);
    CHECK(!history.Step(1));
    history.Reset(4);
    CHECK(!history.Step(-1) && !history.Step(1));
    history.Record(5);
    CHECK(*history.Step(-1) == 4);
    // Undo 後の変更なしのフレームでは Redo を維持する。
    history.Record(4);
    CHECK(*history.Step(1) == 5);
    History<int> other;
    other.Reset(9);
    for (int value = 6; value <= 68; ++value)
    {
        history.Record(value);
    }
    for (int value = 67; value >= 5; --value)
    {
        const auto* previous = history.Step(-1);
        CHECK(previous && *previous == value);
    }
    CHECK(!history.Step(-1));
    CHECK(!other.Step(-1) && !other.Step(1));
    const auto base = fs::temp_directory_path() / ("StudioBrowser-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    CHECK(fs::create_directory(base));
    struct Cleanup { Path path; ~Cleanup() { std::error_code ec; fs::remove_all(path, ec); } } cleanup{base};
    const auto game = base / "Game/Example";
    const auto root = game / "KitGear";
    fs::create_directories(root / "Art/Images");
    std::ofstream(root / "Settings.json") << R"({"directories":{"textures":"Art/Images"}})";
    fs::create_directories(base / "ToyKit/Assets");
    const auto source = base / "ToyKit/Assets/Grass.PNG";
    std::ofstream(source) << "image";
    Library lib(studio::Project{game});
    CHECK(lib.entries.size() == 4);
    CHECK(!lib.hasAssets);
    const auto model = game / "Assets/Inumaru/Inumaru.gltf";
    fs::create_directories(model.parent_path());
    std::ofstream(model) << "{}";
    lib.Refresh();
    CHECK(lib.hasAssets);
    CHECK(lib.Logical(lib.assets) == "Assets");
    CHECK(lib.Logical(model) == "Assets/Inumaru/Inumaru.gltf");
    CHECK(!lib.Writable(model));
    CHECK(std::any_of(lib.entries.begin(),lib.entries.end(),[&](const auto& e) {
        return e.file == model && e.kind == Kind::Model;
    }));
    CHECK(lib.Designer(root / "Scenes/Room/Phases.json") == "FlowDesigner");
    CHECK(lib.Designer(root / "Scenarios/Intro.json") == "FlowDesigner");
    CHECK(lib.Designer(root / "Scenarios/Chapter1/Intro.json") == "FlowDesigner");
    CHECK(lib.Designer(root / "Scenes/Room/Layout.json") == "Example");
    CHECK(lib.Designer(root / "Terrain/Test.terrain.json") == "AssetDesigner");
    CHECK(lib.Designer(root / "Characters/Guide.json") == "AssetDesigner");
    CHECK(lib.Designer(root / "Objects/Props/Box.json") == "AssetDesigner");
    CHECK(lib.Designer(root / "Particles/Flame.json") == "AssetDesigner");
    CHECK(lib.Designer(root / "Projectiles/Orb.json") == "AssetDesigner");
    CHECK(lib.Designer(root / "GameFlow.json") == "FlowDesigner");
    CHECK(lib.Designer(source).empty());
    CHECK(!lib.CanModify(root / "Art/Images"));
    auto dir = lib.Create(root / "Art/Images","Terrain");
    auto file = lib.Create(dir,"Grass.PNG",source);
    CHECK(lib.Logical(file) == "Definitions/Textures/Terrain/Grass.PNG");
    CHECK(lib.Logical(source) == "ToyKit/Grass.PNG");
    CHECK(lib.Logical(root / "Textures/Grass.PNG").empty());
    CHECK(lib.Logical(root) == "Definitions");
    auto rejects = [](auto fn) {
        try
        {
            fn();
        }
        catch (const std::exception&)
        {
            return true;
        }
        return false;
    };
    CHECK(rejects([&] { lib.Create(dir,"Grass.PNG",source); }));
    CHECK(rejects([&] { lib.Create(dir,"../escape"); }));
    CHECK(rejects([&] { lib.Create(dir,".."); }));
    CHECK(rejects([&] { lib.Remove(dir); }));
    CHECK(rejects([&] { lib.Remove(source); }));
    CHECK(rejects([&] { lib.Rename(root,"Other"); }));
    CHECK(rejects([&] { lib.Create(lib.kit,"Folder"); }));
    std::error_code ec;
    fs::create_directory_symlink(lib.kit,root/"Link",ec);
    if (!ec)
    {
        CHECK(rejects([&] { lib.Create(root/"Link","Forbidden"); }));
    }
    CHECK(rejects([&] { lib.Create(dir,"Fake.JsOn",source); }));
    CHECK(rejects([&] { lib.Rename(file,"Fake.json"); }));
    CHECK(rejects([&] { lib.Rename(dir,"Moved"); }));
    auto copy = lib.Create(dir,"Copy.PNG",file);
    CHECK(rejects([&] { lib.Rename(copy,"Grass.PNG"); }));
    file = lib.Rename(file,"Renamed.PNG");
    lib.Refresh();
    CHECK(std::any_of(lib.entries.begin(),lib.entries.end(),[&](const auto& e) {
        return e.file == file && e.kind == Kind::Image && e.search == "renamed.png";
    }));
    lib.Remove(copy);
    lib.Remove(file);
    lib.Remove(dir);
    fs::create_directories(root / "Particles/Fire");
    std::ofstream(root / "Particles/Fire/Trail.json") << "{}";
    const game_entry::ProjectData paths(game);
    const auto definition = root / "Particles/Fire/Trail.json";
    CHECK(rejects([&] { lib.Remove(definition); }));
    CHECK(rejects([&] { lib.Rename(definition, "Trail.txt"); }));
    CHECK(rejects([&] { lib.Create(root, "Trail.txt", definition); }));
    const toy::kit::DefinitionFiles particles(paths, "Particles");
    CHECK(particles.Require("Trail") == "Definitions/Particles/Fire/Trail.json");
    CHECK(rejects([&] { particles.Require("Missing"); }));
    std::ofstream(root / "Particles/Trail.json") << "{}";
    CHECK(rejects([&] { toy::kit::DefinitionFiles(paths, "Particles").Require("Trail"); }));
    CHECK(fs::exists(source) && !fs::exists(dir));
}
}
