#include "KitCharacter/Behavior/BehaviorIndex.h"
#include "KitCharacter/Behavior/StateGraphJson.h"
#include "KitCore/Flow/FlowJson.h"
#include "KitWorld/Object/ObjectJson.h"
#include "KitGameplay/Projectile/ProjectileJson.h"
#include "KitWorld/Particle/ParticleJson.h"
#include "KitStudio/Asset/AssetReferences.h"
#include "KitCharacter/Behavior/BehaviorProject.h"
#include "KitGameplay/Projectile/ProjectileDocument.h"
#include "../../Studio/Launcher/SceneSetup.h"
#include "../../ToyKitGear/src/GearEditor/HUD/HudEditor.h"
#include "KitScene/SceneDiagnostics.h"
#include "KitScene/SceneDefinitionResolver.h"
#include "FlowDesigner/Document.h"
#include "KitScenario/ScenarioPlayer.h"
#include "TestSupport.h"
#include "Asset/Font/TextFont.h"
#include "KitUI/HUD/HudJson.h"
#include "TestBody.h"
#include "../../Game/ProjectData.h"
#include "KitCharacter/Definition/CharacterCatalog.h"
#include "KitCharacter/Behavior/StateMachinePresets.h"
#include "KitCharacter/Asset/CharacterResolver.h"
#include "CharacterDesigner/Project.h"
#include "GearConfig/Projects.h"
#include "KitStudio/Asset/StandardAssets.h"
#include "KitScene/IScene.h"
#include "KitCore/Application/GameApplication.h"
#include "FlowDesigner/SceneFolders.h"
#include "FlowDesigner/PhaseEditor.h"
#include "KitWorld/Object/ObjectDesc.h"
#include "../../ToyKitGear/src/GearEditor/Layout/LayoutDraft.h"
#include "KitCharacter/Definition/CharacterFile.h"
#include "KitCharacter/CharacterFactory.h"
#include <fstream>
#include <filesystem>
#include "Utils/JsonHelper.h"

namespace gear = toy::kit::gear;

namespace tests {
namespace {
using namespace toy::kit;

// 文字列リテラル2個はマウント名とパス。以前の (path, bool) は受け付けない。
template<class T>
concept LegacyMeshGetter = requires(T& assets) { assets.GetMesh("hero.glb", true); };
template<class T>
concept LegacyTextureGetter = requires(T& assets) { assets.GetTexture("hero.png"); };
static_assert(!LegacyMeshGetter<toy::AssetManager>);
static_assert(!LegacyTextureGetter<toy::AssetManager>);

void AssetMounts()
{
    namespace fs = std::filesystem;
    CHECK(TTF_Init());
    {
        toy::AssetManager assets;
        const auto kit = fs::path(__FILE__).parent_path().parent_path().parent_path() / "ToyKit/Assets";
        const auto fonts = kit / "Font";
        assets.Mount(toy::Mount::Assets, fonts);
        assets.Mount(toy::Mount::ToyKit, kit);
        CHECK(assets.ResolvePath(toy::Mount::ToyKit, {}) == kit);
        CHECK(assets.GetFont(toy::Mount::ToyKit, "Font/rounded-mplus-1c-bold.ttf", 16));
        CHECK(assets.ResolvePath(toy::Mount::Assets, "ToyKitExtra/file") == fonts / "ToyKitExtra/file");
        auto common = assets.GetFont(toy::Mount::ToyKit, "Font/Hermit-Bold.otf", 16);
        auto local = assets.GetFont(toy::Mount::Assets, "Hermit-Bold.otf", 16);
        CHECK(common && local);
        auto larger = assets.GetFont(toy::Mount::Assets, "Hermit-Bold.otf", 24);
        CHECK(larger && larger != local);
        assets.Mount(toy::Mount::ToyKit, kit);
        CHECK(assets.GetFont(toy::Mount::ToyKit, "./Font//Hermit-Bold.otf", 16) == common);
        CHECK(assets.GetFont(toy::Mount::ToyKit, "Font\\Hermit-Bold.otf", 16) == common);
        assets.Mount("Alias", kit, {{"UI", "Font"}});
        CHECK(assets.ResolvePath("Alias", "./UI/icon.png") == fonts / "icon.png");
        auto previous = assets.GetFont("Alias", "UI/Hermit-Bold.otf", 16);
        CHECK(previous);
        {
            auto first = assets.PinMounts();
            auto second = assets.PinMounts();
            first.reset();
            assets.Mount("Alias", kit, {{"UI", "Font"}});
            assets.Unmount("Absent");
            try { assets.Mount("Alias", kit, {{"UI", "Models"}}); CHECK(false); }
            catch (const std::logic_error&) {}
            try { assets.Mount("New", fonts); CHECK(false); }
            catch (const std::logic_error&) {}
            CHECK(!assets.FindMount("New"));
            CHECK(second->ResolvePath("Alias", "UI/icon.png") == fonts / "icon.png");
            CHECK(assets.GetFont("Alias", "UI/Hermit-Bold.otf", 16) == previous);
        }
        assets.Mount("Alias", kit, {{"UI", "Font"}, {"Other", "Models"}});
        auto replacement = assets.GetFont("Alias", "UI/Hermit-Bold.otf", 16);
        CHECK(replacement && previous != replacement);
        assets.Mount("Custom", fonts);
        auto custom = assets.GetFont("Custom", "Hermit-Bold.otf", 16);
        CHECK(custom && custom != local);
        CHECK(assets.ResolvePath("Custom", "icon.png") == fonts / "icon.png");
        CHECK(assets.ResolvePath(toy::Mount::Assets, "Custom/icon.png") == fonts / "Custom/icon.png");
        CHECK(assets.ResolveLogicalPath("Custom/icon.png") == fonts / "icon.png");
        CHECK(assets.ResolveLogicalPath("icon.png") == fonts / "icon.png");
        assets.Unmount("Custom");
        CHECK(assets.GetFont(toy::Mount::Assets, "Hermit-Bold.otf", 16) == local);
        const auto rejects = [](auto call) {
            try
            {
                call();
            }
            catch (const std::invalid_argument&)
            {
                return true;
            }
            return false;
        };
        CHECK(rejects([&] { assets.GetFont("Custom", "Hermit-Bold.otf", 16); }));
        CHECK(rejects([&] { assets.GetMesh("Missing", "model.glb"); }));
        CHECK(rejects([&] { assets.ResolvePath("", "icon.png"); }));
        CHECK(rejects([&] { assets.ResolvePath(toy::Mount::Assets, fs::absolute(fonts)); }));
        CHECK(rejects([&] { assets.Unmount(toy::Mount::Assets); }));
        assets.UnloadData(toy::Mount::Assets);
        CHECK(assets.GetFont(toy::Mount::ToyKit, "Font/Hermit-Bold.otf", 16) == common);
        CHECK(assets.GetFont(toy::Mount::Assets, "Hermit-Bold.otf", 16) != local);
        assets.Mount(toy::Mount::Assets, "Other");
        CHECK(assets.ResolvePath(toy::Mount::Assets, "hero.png") == fs::path("Other/hero.png"));
        CHECK(assets.GetFont(toy::Mount::ToyKit, "Font/Hermit-Bold.otf", 16) == common);
        assets.Mount(toy::Mount::Definitions, "One/KitGear");
        assets.Mount(toy::Mount::Definitions, "Two/KitGear");
        CHECK(assets.ResolvePath(toy::Mount::Definitions, "file") == fs::path("Two/KitGear/file"));
        assets.Unmount(toy::Mount::Definitions);
        CHECK(assets.ResolveLogicalPath("Definitions/file").empty());
        assets.UnloadData(toy::Mount::ToyKit);
        CHECK(assets.GetFont(toy::Mount::ToyKit, "Font/Hermit-Bold.otf", 16) != common);
    }
    TTF_Quit();
}

// SDL 初期化前は時刻が 0 になる場合がある。以前の失敗や並列実行の作業先を再利用しない。
std::filesystem::path NewTestDirectory(const std::string& name)
{
    namespace fs = std::filesystem;
    const auto temp = fs::temp_directory_path();
    for (unsigned index = 0; ; ++index)
    {
        const auto path = temp / (name + "_" + std::to_string(index));
        if (fs::create_directory(path)) return path;
    }
}

void StudioProjectInitialization()
{
    namespace fs = std::filesystem;
    const auto root = NewTestDirectory("StudioInit");
    fs::create_directories(root / "Settings/System");
    fs::create_directories(root / "Managed/KitGear");
    fs::create_directories(root / "Runtime/Assets");
    const auto game = root / "Example";
    // 旧フォルダだけの作品は未導入として扱う。
    fs::create_directories(game / "Studio");
    CHECK(!game_entry::ProjectData(game).Enabled());
    std::ofstream(game / "Entry.h") << "original";
    const auto list = studio::config::Projects(root);
    CHECK(list.size() == 3 && list.front() == root / "Managed");
    studio::Projects projects;
    CHECK(projects.FindGames(root) == std::vector<fs::path>{root / "Managed"});
    CHECK(!fs::exists(game / "KitGear"));
    studio::config::Initialize(game);
    CHECK((projects.FindGames(root) == std::vector<fs::path>{game, root / "Managed"}));
    CHECK(projects.Get(game).Paths().Enabled());
    CHECK(fs::is_regular_file(game / "KitGear/Settings.json"));
    for (auto folder : game_entry::ProjectData::Folders)
    {
        CHECK(fs::is_directory(game / "KitGear" / DefinitionPaths::DefaultDirectory(folder)));
    }
    toy::kit::DirectorySettingsDocument config(game_entry::SettingsFile(game));
    config.settings.Set(game_entry::ProjectData::Models, "Art");
    config.Save();
    bool rejected = false;
    try
    {
        studio::config::Initialize(game);
    }
    catch (const std::exception&)
    {
        rejected = true;
    }
    CHECK(rejected && toy::kit::LoadDirectorySettings(game_entry::SettingsFile(game)).Value(game_entry::ProjectData::Models) == "Art");
    CHECK(fs::file_size(game / "Entry.h") == 8);
    CHECK(!fs::exists(root / "Runtime/KitGear"));
    const auto settings = game_entry::SettingsFile(game);
    studio::Projects session;
    CHECK(session.FindGames(root).size() == 2);
    // 一覧から開いた後に設定が壊れても、既存タブと同じ設定で編集を継続する。
    std::ofstream(settings) << "{";
    const auto& selected = session.Get(game);
    const auto tab = session.Get(game / ".");
    CHECK(&selected.Paths().GameRoot() == &tab.Paths().GameRoot());
    CHECK(selected.Events() == tab.Events());
    CHECK(selected.Events() != session.Get(root / "Managed").Events());
    CHECK(session.FindGames(root).size() == 2);
    CHECK(tab.Paths().Directory(DefinitionPaths::Models) == game / "KitGear/Art");
    CHECK(projects.Get(game).Paths().Directory(DefinitionPaths::Models) == game / "KitGear/Models");
    toy::AssetManager mounted;
    tab.Mount(mounted);
    CHECK(mounted.ResolveLogicalPath("Definitions/Models/Dog.glb") == game / "KitGear/Art/Dog.glb");
    tab.CurrentEvents();
    tab.Events()->Scan();
    CHECK(tab.Events()->errors.empty());
    studio::Projects reopened;
    CHECK(reopened.FindGames(root) == std::vector<fs::path>{root / "Managed"});
    const auto repairable = studio::config::Projects(root);
    CHECK(std::ranges::find(repairable, game) != repairable.end());
    CHECK(fs::file_size(settings) == 1);
    toy::kit::ResetInvalidDirectorySettings(settings);
    CHECK(fs::file_size(game / "KitGear/Settings.json.bak02") == 1);
    CHECK(reopened.FindGames(root).size() == 2);
    rejected = false;
    try { toy::kit::ResetInvalidDirectorySettings(settings); }
    catch (const std::runtime_error&) { rejected = true; }
    CHECK(rejected);
    fs::remove_all(root);
}

void GearConfigSaving()
{
    namespace fs = std::filesystem;
    const auto game = NewTestDirectory("GearConfig");
    fs::create_directories(game / "KitGear");
    toy::kit::DirectorySettingsDocument config(game_entry::SettingsFile(game));
    const auto file = game / "KitGear/Settings.json";
    CHECK(config.File() == file && !fs::exists(file) && !config.Dirty());
    CHECK(config.settings.Value(game_entry::ProjectData::SE) == "SE");
    toy::kit::DirectorySettings values;
    values.Set(game_entry::ProjectData::Models, "Art/Meshes");
    CHECK(values.Directories(file.parent_path()).at(game_entry::ProjectData::Models) == "Art/Meshes");
    config.settings = values;
    CHECK(config.Dirty());
    config.settings.Reset();
    CHECK(!config.Dirty());
    config.Save();
    CHECK(!fs::exists(file));
    config.settings = values;
    CHECK(config.Dirty());
    config.Save();
    CHECK(!config.Dirty() && game_entry::ProjectData(game).Directory(game_entry::ProjectData::Models) == game / "KitGear/Art/Meshes");
    CHECK(!fs::exists(game / "KitGear/Art"));
    config.settings.Set(game_entry::ProjectData::Models, "../outside");
    bool rejected = false;
    try
    {
        config.Save();
    }
    catch (const std::invalid_argument&)
    {
        rejected = true;
    }
    CHECK(rejected && toy::kit::LoadDirectorySettings(game_entry::SettingsFile(game)).Value(game_entry::ProjectData::Models) == "Art/Meshes");
    config.settings.Reset();
    std::ofstream(file) << R"({"other":42,"directories":{"se":"SFX","future":"Extra"}})";
    rejected = false;
    try
    {
        config.Save();
    }
    catch (const std::runtime_error&)
    {
        rejected = true;
    }
    CHECK(rejected);
    toy::kit::DirectorySettingsDocument reload(game_entry::SettingsFile(game));
    reload.settings.Reset();
    reload.Save();
    CHECK(fs::exists(game / "KitGear/Settings.json.bak01"));
    const auto saved = nlohmann::json::parse(std::ifstream(file));
    CHECK(saved.at("other") == 42 && saved.at("directories").at("future") == "Extra");
    CHECK(!saved.at("directories").contains("se"));
    fs::remove_all(game);
}

// 標準アセットの配置と参照先を検証し、プロジェクト側のファイルとの競合も確認する。
void StandardAssets()
{
    using namespace toy::kit::standard;
    namespace fs = std::filesystem;
    using namespace studio::config;
    const auto root = NewTestDirectory("StandardAssets");
    const auto game = root / "Game/Example";
    const auto standard = root / "ToyKit/Assets";
    fs::create_directories(game / "KitGear");
    fs::create_directories(standard);
    fs::copy(fs::path(__FILE__).parent_path().parent_path().parent_path() / "ToyKit/Assets",
             standard, fs::copy_options::recursive);
    std::ofstream(game / "KitGear/Settings.json") << R"({"directories":{"models":"Art/Models"}})";
    const game_entry::ProjectData paths(game);
    toy::AssetManager assets;
    game_entry::ProjectData::Mount(assets, game);
    const std::string hero = "ToyKit/Models/Hero/hero_f.gltf";
    const auto mesh = standard / "Models/Hero/hero_f.gltf";
    CHECK(paths.Resolve(hero) == mesh && assets.ResolveLogicalPath(hero) == mesh);
    CHECK(character_designer::ModelPath(paths, mesh) == hero);
    const auto standardModels = paths.Meshes(game_entry::ProjectData::Models);
    for (const auto* animal : {"ToyKit/Models/Animals/cat.glb", "ToyKit/Models/Animals/wolf.glb",
                               "ToyKit/Models/Animals/noriko.glb", "ToyKit/Models/Animals/NorikoNew.glb"})
    {
        CHECK(std::ranges::find(standardModels, animal) != standardModels.end());
        CHECK(character_designer::ModelPath(paths, assets.ResolveLogicalPath(animal)) == animal);
    }
    CHECK(paths.Resolve("ToyKit/../escape").empty());
    std::ofstream(standard / "Terrain/legacy.obj") << "mesh";
    std::ofstream(standard / "Terrain/legacy.dae") << "mesh";
    CHECK(paths.Meshes(game_entry::ProjectData::Terrain) == std::vector<std::string>{"ToyKit/Terrain/Field.glb"});
    const auto sounds = paths.AssetFiles(game_entry::ProjectData::SE, {".wav"});
    for (const auto* sound : {StandardUI::DecideSound.c_str(), StandardUI::CancelSound.c_str(), "ToyKit/SE/Walk.wav",
                              "ToyKit/SE/Cast.wav", "ToyKit/SE/FireCast.wav", "ToyKit/SE/Hit.wav"})
    {
        CHECK(std::ranges::find(sounds, sound) != sounds.end());
    }
    const std::string font = "ToyKit/Font/rounded-mplus-1c-bold.ttf";
    CHECK(paths.AssetFiles(game_entry::ProjectData::Font, {".ttf"}) == std::vector<std::string>{font});
    CHECK(assets.ResolveLogicalPath(font) == standard / "Font/rounded-mplus-1c-bold.ttf");
    CHECK(fs::is_regular_file(assets.ResolveLogicalPath(font)));
    CHECK(character::ScanCharacters(game_entry::ProjectData(game)).empty());
    SceneLayoutDocument blank;
    blank.path = (game / "KitGear/Scenes/Run/Layout.json").string();
    blank.isNew = true;
    fs::create_directories(fs::path(blank.path).parent_path());
    gear::LayoutDraft draft(blank);
    draft.Add(gear::LayoutDraft::Player, "Player");
    CHECK(draft.Save(paths, blank));
    auto loaded = LoadSceneLayout(blank.path);
    CHECK(loaded && loaded->desc.player && loaded->desc.player->type == "Player");
    CHECK(gear::LayoutDraft(*loaded).desc.player->type == "Player");

    for (size_t i = 0; i < std::size(StandardGroups); ++i)
    {
        CopyStandardGroup(paths, i);
    }
    CHECK(fs::is_regular_file(game / "KitGear/Art/Models/Animals/cat.glb"));
    CHECK(fs::is_regular_file(game / "KitGear/Art/Models/Animals/wolf.glb"));
    CHECK(fs::is_regular_file(game / "KitGear/Art/Models/Animals/noriko.glb"));
    CHECK(fs::is_regular_file(game / "KitGear/Art/Models/Animals/NorikoNew.glb"));
    CHECK(character::ScanCharacters(game_entry::ProjectData(game)).size() == 4);
    for (const std::string id : {"Player", "NPC", "Enemy", "Companion"})
    {
        const auto data = character::ReadCharacterAsset(game_entry::ProjectData(game), game_entry::ProjectData::Character(id));
        CHECK(data.id == id && data.stateGraph == id);
        const auto graph = nlohmann::json::parse(std::ifstream(game / "KitGear/StateGraphs" / (id + ".json")));
        CHECK(graph.at("id") == id);
        CHECK(fs::is_regular_file(paths.Resolve(data.model)));
        if (id == "Enemy" || id == "Companion")
        {
            CHECK(data.role == (id == "Enemy" ? CharacterRole::Enemy : CharacterRole::Companion));
            CHECK(data.combat.has_value());
            const auto expected = id == "Enemy" ? EnemyStateMachine{}.Build(id) : CompanionStateMachine{}.Build(id);
            const auto definition = runtime::ParseDefinition(graph.dump(), id);
            CHECK(runtime::DefinitionJson(definition) == runtime::DefinitionJson(expected));
            ValidateCharacterGraph(runtime::CharacterResolver::ForProject(game_entry::ProjectData(game), data).registry, data, definition);
        }
    }
    const auto images = paths.AssetFiles(game_entry::ProjectData::Textures, {".png"});
    const std::string tree = "ToyKit/Textures/Field/tree.png";
    CHECK(std::ranges::find(images, tree) != images.end());
    CHECK(std::ranges::find(images, "Definitions/Textures/Field/tree.png") != images.end());
    CHECK(fs::equivalent(assets.ResolveLogicalPath(tree), standard / "Textures/Field/tree.png"));
    const auto objects = fs::path(__FILE__).parent_path().parent_path().parent_path() / "Game/OniTaiji/KitGear/Objects";
    for (const auto& entry : fs::directory_iterator(objects))
    {
        if (entry.path().extension() != ".json")
        {
            continue;
        }
        const auto object = ReadObject(entry.path());
        CHECK(object.useSceneRendering == !object.IsBillboard());
        CHECK(nlohmann::json::parse(std::ifstream(entry.path())) ==
              nlohmann::json::parse(ObjectJson(object)));
    }
    ObjectDesc board;
    board.id = "Tree";
    board.texture = tree;
    board.scale = .01f;
    const auto treeFile = game / "KitGear/Objects/Tree.json";
    fs::create_directories(treeFile.parent_path());
    SaveObject(paths, treeFile, board, {});
    CHECK(ObjectJson(ReadObject(treeFile)) == ObjectJson(board));
    const auto box = board.BillboardBounds(512, 256);
    CHECK(box.min == Vector3(-256, 0, -256) && box.max == Vector3(256, 256, 256));
    const auto previous = board;
    SaveObject(paths, treeFile, board, &previous);
    CHECK(!fs::exists(treeFile.string() + ".bak01"));
    board.texture = "Definitions/Textures/Field/tree.png";
    board.facing = toy::BillboardFacing::ScreenAligned;
    board.pivot = toy::BillboardPivot::Center;
    board.shading = toy::BillboardShading::Unlit;
    board.fog = board.alphaMask = false;
    board.simpleShadow = true;
    board.shadowScale = .85f;
    board.shadowAlpha = .45f;
    board.shadowMode = SimpleShadowMode::Directional;
    board.maxStretch = 4.5f;
    SaveObject(paths, treeFile, board, &previous);
    CHECK(ObjectJson(ReadObject(treeFile)) == ObjectJson(board));
    const auto savedBoard = board;
    const auto updated = ObjectJson(board);
    for (const auto* key : {"mode", "maxStretch"})
    {
        auto incomplete = nlohmann::json::parse(updated);
        incomplete["simpleShadow"].erase(key);
        std::ofstream(treeFile) << incomplete;
        bool rejected = false;
        try
        {
            ReadObject(treeFile);
        }
        catch (const nlohmann::json::out_of_range&)
        {
            rejected = true;
        }
        CHECK(rejected);
    }
    std::ofstream(treeFile) << updated;
    auto invalidShadow = board;
    invalidShadow.maxStretch = .5f;
    bool invalidStretch = false;
    try
    {
        SaveObject(paths, treeFile, invalidShadow, &savedBoard);
    }
    catch (const std::invalid_argument&)
    {
        invalidStretch = true;
    }
    CHECK(invalidStretch);
    for (const auto& bad : {"Definitions/Textures/../bad.png", "ToyKit/Models/bad.png"})
    {
        board.texture = bad;
        bool invalid = false;
        try
        {
            SaveObject(paths, treeFile, board, &savedBoard);
        }
        catch (const std::invalid_argument&)
        {
            invalid = true;
        }
        CHECK(invalid);
    }
    CHECK(ObjectJson(ReadObject(treeFile)) == updated);

    // 空のプロジェクトに標準のプレイヤー、NPC、地形、ゲージを追加する。
    gear::LayoutDraft example(*loaded);
    example.Add(gear::LayoutDraft::Static, "Object/Tree");
    example.Add(gear::LayoutDraft::NPC, "NPC");
    example.Current().Move(Vector3(3,0,0));
    example.AddGround({.model="ToyKit/Terrain/Field.glb"});
    CHECK(example.Save(paths, *loaded));
    loaded = LoadSceneLayout(blank.path);
    CHECK(loaded && loaded->desc.grounds.size() == 1 && loaded->desc.npcs.size() == 1);
    CHECK(loaded->desc.staticObjects.size() == 1 && loaded->desc.staticObjects.front().type == "Object/Tree");
    fs::create_directories(game / "KitGear/HUDs");
    gear::HudEditor editor(game_entry::ProjectData(game), "Run");
    editor.hud = ParseHudLayout(R"({"version":1,"id":"Run","slots":[
        {"id":"Energy","type":"Gauge","widget":{},"layout":{"size":[200,24]}}]})");
    editor.Save();
    const auto hud = LoadSceneHud(game_entry::ProjectData(game), "Run");
    SceneLayoutReferences references;
    for (const auto& [id, entry] : character::ScanCharacters(paths))
        references.AddCharacter(entry.path.generic_string(), entry.data);
    SceneDiagnostics check{paths, loaded->path, "HUDs/Run.json"};
    check.CheckLayout(loaded->desc, references);
    check.CheckHud(hud, {});
    check.RequireWidget(hud, "Energy", HudSlotType::Gauge);
    CHECK(check.issues.empty());
    fs::rename(mesh, standard / "Models/Hero/temp.gltf");
    check.CheckLayout(loaded->desc, references);
    CHECK(check.issues.size() == 1 && check.issues[0].find("Player.json [Player]") != std::string::npos &&
          check.issues[0].find(hero) != std::string::npos);
    fs::rename(standard / "Models/Hero/temp.gltf", mesh);
    CHECK(paths.AssetFiles(game_entry::ProjectData::Font, {".ttf"}).size() == 2);
    CHECK(character::ReadCharacterAsset(game_entry::ProjectData(game), game_entry::ProjectData::Character("Player")).model == hero);
    CHECK(character::ReadCharacterAsset(game_entry::ProjectData(game), game_entry::ProjectData::Character("Player")).scale == 1.0f);
    const auto local = game / "KitGear/Art/Models/Hero/hero_f.gltf";
    CHECK(character_designer::ModelPath(paths, local) == "Definitions/Models/Hero/hero_f.gltf");
    CHECK(paths.Resolve(hero) == mesh && fs::exists(local.parent_path() / "hero_f.bin"));
    // Player のモーション ID はモデルや配色を替えても同じ動作を指す。
    const std::vector<std::string> heroClips{
        "dead", "guard", "hit1", "hit2", "jump", "jumpSS", "Kick", "kickSS", "PoseLib.000", "pump",
        "pumpSS", "run", "runSS", "slash", "spin", "stab", "standing", "standSS", "walk", "walkSS"};
    for (const std::string base : {"hero_f", "hero_m"})
    {
        for (const std::string suffix : {"", "_blue", "_green", "_dark", "_red", "_yellow",
                                         base == "hero_f" ? "_original" : "_white"})
        {
            const auto file = local.parent_path() / (base + suffix + ".gltf");
            CHECK(fs::is_regular_file(file));
            const auto model = nlohmann::json::parse(std::ifstream(file));
            const auto& clips = model.at("animations");
            CHECK(clips.size() == heroClips.size());
            for (size_t id = 0; id < heroClips.size(); ++id)
            {
                CHECK(clips.at(id).at("name") == "Armature_RPG|" + heroClips[id]);
            }
            // 描画時はルート変換が相殺される。正面を揃えた体の頂点範囲を確認する。
            const auto rootIndex = model.at("scenes").at(0).at("nodes").at(0).get<size_t>();
            const auto& rootNode = model.at("nodes").at(rootIndex);
            CHECK(!rootNode.contains("matrix") && !rootNode.contains("rotation"));
            const auto position = model.at("meshes").at(0).at("primitives").at(0)
                                      .at("attributes").at("POSITION").get<size_t>();
            const auto& bounds = model.at("accessors").at(position);
            const float height = bounds.at("max").at(1).get<float>() - bounds.at("min").at(1).get<float>();
            CHECK(height > 2.7f && height < 2.8f);
            CHECK(bounds.at("min").at(2).get<float>() < -0.6f);
            CHECK(bounds.at("max").at(2).get<float>() < 0.3f);
            CHECK(model.at("buffers").at(0).at("uri") == base + ".bin");
            CHECK(fs::is_regular_file(file.parent_path() / (base + ".bin")));
            for (const auto& image : model.at("images"))
            {
                CHECK(fs::is_regular_file(file.parent_path() / image.at("uri").get<std::string>()));
            }
        }
    }
    CHECK(paths.Meshes(game_entry::ProjectData::Terrain).size() == 2);
    std::ofstream(local) << "edited";
    fs::remove(local.parent_path() / "hero_f.bin");
    bool rejected = false;
    try
    {
        for (size_t i = 0; i < std::size(StandardGroups); ++i)
        {
            if (StandardGroups[i].files.front() == "Hero/hero_f.gltf")
            {
                CopyStandardGroup(paths, i);
            }
        }
    }
    catch (const std::runtime_error&)
    {
        rejected = true;
    }
    CHECK(rejected && fs::file_size(local) == 6 && fs::file_size(mesh) > 6);
    CHECK(!fs::exists(local.parent_path() / "hero_f.bin"));

    ObjectDesc object;
    object.id = "Shared";
    object.model = hero;
    object.sound = "ToyKit/SE/Hit.wav";
    const auto file = game / "KitGear/Objects/Shared.json";
    SaveObject(game_entry::ProjectData(game), file, object, {});
    CHECK(ReadObject(file).model == hero && ReadObject(file).sound == object.sound);
    fs::remove_all(root);
}

void FlowSceneFolders()
{
    namespace fs = std::filesystem;
    struct Stage : IScene
    {
        using IScene::IScene;
    };
    struct App : GameApplication
    {
        bool automatic = false;
        explicit App(const fs::path& game) : GameApplication(game.string(), {}, game_entry::ProjectData::Mount) {}
        using GameApplication::InitGame;
        using GameApplication::ShutdownGame;
        std::string ConfigureGame(GameFlow& flow) override
        {
            CHECK(flow.RegisterScene<IScene>("Title"));
            CHECK(flow.RegisterScene<IScene>("Ending"));
            CHECK(!flow.RegisterScene<IScene>("../Outside"));
            if (automatic) SetDefaultFlowScene<Stage>();
            return "Title";
        }
    };
    const auto game = NewTestDirectory("FlowDirs");
    const auto studio = game / "KitGear";
    const auto maps = studio / "Maps";
    auto run = [&](bool developer, bool editor) {
        App app(game);
        CHECK(app.GetAssetManager()->ResolvePath(toy::Mount::Definitions, {}) == studio);
        if (editor)
        {
            toy::launcher::AttachSceneEditor(app);
        }
        app.SetDeveloperMode(developer);
        app.InitGame();
        app.ShutdownGame();
    };
    fs::create_directories(game / "Assets");
    run(true, true);
    CHECK(!fs::exists(studio) && !fs::exists(game / "Scenes"));
    fs::create_directories(studio);
    std::ofstream(studio / "Settings.json") << R"({"directories":{"scenes":"Maps"}})";
    std::ofstream(studio / "Events.json") << R"({"events":[{"name":"Test.Retry"}]})";
    FlowDocument flow;
    flow.initial = "Title";
    flow.scenes["Title"].routes.push_back({{"Test.Retry"}, "Title"});
    toy::kit::SaveFlow(game_entry::ProjectData(game), flow, nullptr);
    run(false, true);
    CHECK(!fs::exists(maps));
    run(true, false);
    CHECK(!fs::exists(maps));
    run(true, true);
    CHECK(!fs::exists(maps));
    CHECK((toy::kit::SceneCatalog(game_entry::ProjectData(game), {"Ending"}).ids == std::vector<std::string>{"Ending","Title"}));
    CHECK(!fs::exists(maps));
    fs::create_directories(maps / "Title");
    fs::create_directories(maps / "Ending");
    CHECK(!fs::exists(studio / "Outside") && !fs::exists(studio / "Scenes"));
    std::ofstream(maps / "Title/Keep.txt") << "keep";
    run(true, true);
    CHECK(fs::file_size(maps / "Title/Keep.txt") == 4);
    fs::create_directories(maps / "Invalid ID");
    std::ofstream(maps / "File") << "ignore";
    const game_entry::ProjectData paths(game);
    flow_designer::SceneFolders folders;
    folders.Refresh(paths);
    flow_designer::PhaseEditor phases;
    phases.ScanScenes(paths);
    CHECK(std::ranges::equal(phases.scenes,folders.ids,{},[](const auto& path) { return path.filename().string(); }));
    CHECK(std::ranges::equal(folders.Candidates(flow), std::array{"Ending"}));
    flow.scenes["Ending"] = {};
    CHECK(folders.Candidates(flow).empty());
    fs::create_directories(maps / "Bonus");
    folders.Refresh(paths);
    CHECK(std::ranges::equal(folders.Candidates(flow), std::array{"Bonus"}));
    flow.scenes.erase("Ending");
    CHECK(std::ranges::equal(folders.Candidates(flow), std::array{"Bonus", "Ending"}));
    auto saved = toy::kit::ReadFlowDocument(studio / "GameFlow.json");
    CHECK(saved.scenes.size() == 1 && saved.scenes.at("Title").routes.front().when.event == "Test.Retry");
    flow.scenes["Bonus"] = {};
    SaveFlow(game_entry::ProjectData(game), flow, &saved);
    {
        App app(game);
        bool rejected = false;
        try { app.InitGame(); }
        catch (const std::runtime_error& e) { rejected = std::string(e.what()).find("Bonus") != std::string::npos; }
        CHECK(rejected);
        app.ShutdownGame();
    }
    {
        App app(game);
        app.automatic = true;
        app.SetInitialSceneSelector([](const GameFlow& scenes) {
            CHECK(scenes.HasScene("Bonus"));
            return std::string("Bonus");
        });
        app.InitGame();
        auto* stage = dynamic_cast<Stage*>(app.GetGameFlow().CurrentScene());
        CHECK(stage && std::string(stage->GetSceneID()) == "Bonus" && stage->CanReloadScene());
        app.ShutdownGame();
    }
    fs::remove_all(game);
}

void ExplicitDefinitionPaths()
{
    namespace fs = std::filesystem;
    using namespace toy::kit::character;
    const auto root = NewTestDirectory("DefinitionPaths");
    const auto game = root / "Game/Example";
    const auto data = root / "Content";
    fs::create_directories(data / "Art");
    fs::create_directories(data / "Actors/Enemies");
    std::ofstream(data / "Art/Dog.gltf") << "mesh";
    CharacterDesc dog;
    dog.id = "Dog";
    dog.stateGraph = "Idle";
    dog.model = DefinitionPaths::Model("Dog.gltf");

    toy::AssetManager assets;
    DefinitionPaths(game, {data, {{"Characters", "Actors"}, {"Models", "Art"},
                                 {"Scenes", "Maps"}, {"HUDs", "UI"}}}).Mount(assets);
    const DefinitionPaths paths(assets);
    SaveCharacter(paths, data / "Actors/Enemies", dog);
    CHECK(paths.GameRoot() == game && paths.DataRoot() == data);
    const auto rejected = [](auto action) {
        try { action(); }
        catch (const std::exception&) { return true; }
        return false;
    };
    CHECK(rejected([&] { SaveCharacter(paths, data / "Characters", dog); }));
    CHECK(rejected([&] { SaveCharacter(paths, data / "Actors/../Art", dog); }));
    CHECK(rejected([&] { SaveCharacter(paths, root, dog); }));
    CHECK(!fs::exists(data / "Characters") && !fs::exists(data / "Art/Dog.json") && !fs::exists(root / "Dog.json"));

    // マウント後の差し替えは、保存の直前にも検出する。
    std::error_code linkError;
    fs::create_directory_symlink(root, data / "Actors/Link", linkError);
    if (!linkError)
    {
        CHECK(rejected([&] { SaveCharacter(paths, data / "Actors/Link", dog); }));
        CHECK(!fs::exists(root / "Dog.json"));
        fs::remove(data / "Actors/Link");
        fs::create_directory_symlink(root, data / "Particles");
        CHECK(rejected([&] { DirectorySettings{}.Directories(data); }));
        CHECK(!paths.EnsureDirectories(linkError));
        fs::remove(data / "Particles");
    }
    CHECK(dog.model == "Definitions/Models/Dog.gltf");
    CHECK(assets.ResolveLogicalPath(dog.model) == data / "Art/Dog.gltf");
    CHECK(!assets.FindMount("KitGear"));
    CHECK(!DefinitionPaths::ValidSEPath("KitGear/SE/Hit.wav"));
    CHECK(DefinitionPaths::ValidSEPath("Definitions/SE/Hit.wav"));
    CHECK(paths.Enabled() && !fs::exists(game / "KitGear"));
    const auto entry = ScanCharacters(paths).at("Dog");
    CHECK(ReadCharacterAsset(paths, entry.path).id == "Dog");
    const auto dogFile = data / "Actors/Enemies/Dog.json";
    fs::copy_file(dogFile, data / "Art/Dog.json");
    CHECK(rejected([&] { ReadCharacterAsset(paths, "Definitions/Models/Dog.json"); }));
    CHECK(rejected([&] { ReadCharacterAsset(paths, "Definitions/Characters/Enemies/../Enemies/Dog.json"); }));
    CHECK(rejected([&] { ReadCharacterAsset(paths, dogFile); }));
    CHECK(rejected([&] { ReadCharacterAsset(paths, ""); }));
    fs::create_directory_symlink(data / "Art", data / "Actors/Linked", linkError);
    if (!linkError)
    {
        CHECK(rejected([&] { ReadCharacterAsset(paths, "Definitions/Characters/Linked/Dog.json"); }));
        fs::remove(data / "Actors/Linked");
        fs::create_symlink(dogFile, data / "Actors/Dog.json");
        CHECK(rejected([&] { ReadCharacterAsset(paths, "Definitions/Characters/Dog.json"); }));
        fs::remove(data / "Actors/Dog.json");
        fs::create_directory_symlink(data / "Art", data / "Scenarios");
        CHECK(rejected([&] { paths.SourceDirectory(DefinitionPaths::Scenarios); }));
        fs::remove(data / "Scenarios");
    }
    fs::remove(data / "Art/Dog.json");
    CHECK(paths.Logical(data / "Actors/Enemies/Dog.json") == entry.path);
    CHECK(paths.LogicalModel(data / "Art/Dog.gltf") == dog.model);
    CHECK(paths.Logical(data / "Models/Dog.gltf").empty());
    CHECK(paths.Logical(root / "External.json").empty());
    CHECK(assets.ResolveLogicalPath(entry.path) == data / "Actors/Enemies/Dog.json");
    CHECK(LoadHudAssignment(paths, "Field").path == data / "Maps/Field/HUD.json");
    CHECK(paths.Resolve(DefinitionPaths::HUD("Battle")) == data / "UI/Battle.json");
    CHECK(paths.BehaviorScript("Dog.lua") == data / "Scripts/Behaviors/Dog.lua");
    DefinitionPaths(game, {}).Mount(assets);
    const DefinitionPaths bare(assets);
    CHECK(!bare.Enabled() && bare.Resolve(DefinitionPaths::ScenePath("Field", DefinitionPaths::SceneFile::Layout)).empty());
    CHECK(DefinitionFiles(bare, DefinitionPaths::Objects).Destination(bare, "Tree", {}).empty());
    CHECK(bare.Directory(DefinitionPaths::Scenes).empty());
    CHECK(bare.Resolve(DefinitionPaths::Scene("Field")).empty());
    CHECK(bare.Resolve("Assets/Hero.gltf") == assets.ResolveLogicalPath("Assets/Hero.gltf"));
    CHECK(bare.Resolve("BGM/Song.ogg") == assets.ResolveLogicalPath("BGM/Song.ogg"));
    CHECK(assets.ResolveLogicalPath(DefinitionPaths::Scene("Field")).empty());
    const auto shared = root / "Shared";
    const auto local = root / "Game/Example/Resources";
    fs::create_directories(shared / "Art/Models");
    fs::create_directories(shared / "Logic/Presets");
    std::ofstream(shared / "Art/Models/Dog.glb") << "mesh";
    std::ofstream(shared / "Logic/Presets/Probe.json")
        << R"({"version":1,"id":"ToyKit.Preset.Probe","actionSlots":{}})";
    std::ofstream(shared / "Logic/Presets/Probe.lua") << "return {}";
    auto cache = std::make_shared<runtime::CharacterDefinitions>();
    CHECK(!runtime::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(assets), {}, cache).registry.behaviors.contains("ToyKit.Preset.Probe"));
    assets.Mount(toy::Mount::Assets, local, {{"BGM","Music"}});
    assets.Mount(toy::Mount::ToyKit, shared, {{"Models","Art/Models"},{"Behaviors","Logic/Presets"}});
    assets.Mount(toy::Mount::Definitions, data, {{"BGM","Audio"},{"Models","Art"}});
    const DefinitionPaths moved(assets);
    for (const auto* key : {"ToyKit/Models/Dog.glb", "Assets/BGM/Song.ogg", "Definitions/BGM/Song.ogg"})
    {
        CHECK(moved.Resolve(key) == assets.ResolveLogicalPath(key));
        CHECK(moved.Logical(moved.Resolve(key)) == key);
    }
    CHECK(moved.Resolve("BGM/Song.ogg") == local / "Music/Song.ogg");
    CHECK(moved.Resolve("Definitions/BGM/Song.ogg") == data / "Audio/Song.ogg");
    CHECK(moved.Resolve("ToyKit/Models/Dog.glb") == shared / "Art/Models/Dog.glb");
    CHECK(moved.LogicalModel(shared / "Art/Models/Dog.glb") == "ToyKit/Models/Dog.glb");
    CHECK(std::ranges::count(moved.Meshes(DefinitionPaths::Models), "ToyKit/Models/Dog.glb") == 1);
    CHECK(runtime::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(assets), {}, cache).registry.behaviors.contains("ToyKit.Preset.Probe"));
    assets.Unmount(toy::Mount::ToyKit);
    CHECK(DefinitionPaths(assets).Resolve(DefinitionPaths::Standard).empty());
    runtime::CharacterRegistry::BehaviorSpec presetScript;
    presetScript.preset = true;
    presetScript.script = "Probe.lua";
    CHECK(runtime::ResolveScriptPath(DefinitionPaths(assets), presetScript).empty());
    CHECK(runtime::ResolveScriptPath(moved, presetScript) == shared / "Logic/Presets/Probe.lua");
    CHECK(!runtime::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(assets), {}, cache).registry.behaviors.contains("ToyKit.Preset.Probe"));
    moved.Mount(assets);
    CHECK(assets.ResolveLogicalPath("ToyKit/Models/Dog.glb") == shared / "Art/Models/Dog.glb");
    CHECK(assets.ResolveLogicalPath("BGM/Song.ogg") == local / "Music/Song.ogg");
    fs::remove_all(root);
}

void RemappedDefinitions()
{
    namespace fs = std::filesystem;
    using D = DefinitionPaths;
    const auto game = NewTestDirectory("RemappedDefinitions");
    const auto data = game / "KitGear";
    fs::create_directory(data);
    toy::kit::DirectorySettingsDocument document(game_entry::SettingsFile(game));
    document.settings.Set(D::StateGraphs, "AI/States");
    document.settings.Set(D::BehaviorOverrides, "AI/Overrides");
    document.settings.Set(D::BehaviorScripts, "Code/AI");
    document.settings.Set(D::GameBehaviorScripts, "Code/Registered");
    document.settings.Set(D::Projectiles, "Magic/Spells");
    document.settings.Set(D::ProjectileScripts, "Code/Flight");
    document.Save();

    const game_entry::ProjectData editor(game);
    toy::AssetManager assets;
    game_entry::ProjectData::Mount(assets, game);
    const D runtimePaths(assets);
    runtime::BehaviorProject project(editor);
    runtime::StateGraph graph{"Dog", "Idle", {{"Idle", "Test.Idle"}}, {}};
    runtime::BehaviorIndex index;
    index.Save(editor, ProjectEvents(editor), graph, false);
    CHECK(project.Scan().definitions.contains("Dog"));
    CHECK(runtimePaths.Resolve(D::Graph("Dog")) == data / "AI/States/Dog.json");
    CHECK(runtime::ReadDefinition(runtimePaths.Resolve(D::Graph("Dog"))) == graph);
    CHECK(runtimePaths.Resolve(D::Override("Dog")) == data / "AI/Overrides/Dog.json");
    runtime::SaveScript(editor, "Dog.lua", "return {}", nullptr);
    CHECK(fs::exists(data / "Code/AI/Dog.lua"));
    CHECK(runtime::ReadScript(runtimePaths, "Dog.lua") == "return {}");
    fs::create_directories(data / "Code/Registered");
    std::ofstream(data / "Code/Registered/Dog.lua") << "return 42";
    CHECK(runtime::ReadScript(editor, "GameBehaviorScripts/Dog.lua") == "return 42");
    CHECK(runtime::ReadScript(runtimePaths, "GameBehaviorScripts/Dog.lua") == "return 42");
    CHECK(editor.BehaviorScript("Behaviors/Dog.lua").empty());
    CHECK(!project.NameAvailable("Dog"));
    std::ofstream(data / "Code/AI/Dog.json") << R"({"version":1,"id":"Test.Dog","requiredActions":[]})";
    const auto cache = std::make_shared<runtime::CharacterDefinitions>();
    const auto registry = runtime::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(assets), {}, cache).registry;
    CHECK(runtime::ResolveScriptPath(runtimePaths, registry.behaviors.at("Test.Dog")) == data / "Code/AI/Dog.lua");
    CHECK(ProjectileDocument::Destination(editor, "Ice") == data / "Magic/Spells/Ice.json");
    CHECK(runtimePaths.ProjectileScript("Ice.lua") == data / "Code/Flight/Ice.lua");
    CHECK(assets.ResolveLogicalPath(D::Projectile("Ice")) == data / "Magic/Spells/Ice.json");
    CHECK(!fs::exists(data / "StateGraphs") && !fs::exists(data / "Scripts"));
    document.settings.Reset();
    document.Save();
    CHECK(game_entry::ProjectData(game).Directory(D::BehaviorScripts) == data / "Scripts/Behaviors");
    game_entry::ProjectData::Mount(assets, game);
    CHECK(!runtime::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(assets), {}, cache).registry.behaviors.contains("Test.Dog"));
    CHECK(runtime::ReadScript(runtimePaths, "Dog.lua") == "return {}");
    fs::remove_all(game);
}

void StudioDirectorySettings()
{
    namespace fs = std::filesystem;
    using namespace toy::kit::character;
    const auto game = NewTestDirectory("StudioDirs");
    const auto studio = game / "KitGear";
    fs::create_directories(studio);
    const auto file = studio / "Settings.json";
    std::ofstream(file) << R"({"directories":{
        "characters":"Actors","models":"Art/Models","textures":"Art/Images","scenes":"Maps",
        "scenarios":"Story","huds":"UI","particles":"FX","bgm":"Audio/Music","se":"Audio/Effects"
    }})";
    const character_designer::Project project{game};
    const auto& paths = project.Paths();
    std::error_code ec;
    CHECK(paths.EnsureDirectories(ec));
    CHECK(!fs::exists(studio / "Models") && fs::is_directory(studio / "Terrain"));
    CHECK(paths.Directory(game_entry::ProjectData::BGM) == studio / "Audio/Music");
    CHECK(paths.Directory(game_entry::ProjectData::SE) == studio / "Audio/Effects");
    CHECK(project.Characters() == studio / "Actors");
    CHECK(project.Scenarios() == studio / "Story");
    toy::AssetManager assets;
    project.Mount(assets);
    CHECK(assets.ResolvePath(toy::Mount::Definitions, "Textures/UI/a.png") == studio / "Art/Images/UI/a.png");
    CHECK(assets.ResolvePath(toy::Mount::Definitions, "Particles/Fire.json") == studio / "FX/Fire.json");
    CHECK(assets.ResolvePath(toy::Mount::Assets, "Font/main.ttf") == game / "Assets/Font/main.ttf");

    CharacterDesc hero;
    hero.stateGraph = "Idle";
    hero.id = "Hero";
    hero.model = "Definitions/Models/Hero.gltf";
    const auto mesh = studio / "Art/Models/Hero.gltf";
    std::ofstream(mesh) << "mesh";
    CHECK(assets.ResolveLogicalPath(hero.model) == mesh);
    CHECK(character_designer::ModelPath(paths, mesh) == hero.model);
    for (const auto* name : {"legacy.obj", "legacy.DAE", "legacy.fbx"})
    {
        const auto legacy = mesh.parent_path() / name;
        std::ofstream(legacy) << "mesh";
        bool rejected = false;
        try
        {
            character_designer::ModelPath(paths, legacy);
        }
        catch (const std::runtime_error&)
        {
            rejected = true;
        }
        CHECK(rejected);
    }
    CHECK(paths.Meshes(game_entry::ProjectData::Models) == std::vector<std::string>{hero.model});
    SaveCharacter(project.Paths(), project.Characters(), hero);
    const auto savedHero = character::ReadCharacter(project.Characters() / "Hero.json");
    auto renamed = savedHero;
    renamed.name = "External edit";
    SaveCharacter(project.Paths(), project.Characters(), renamed, &savedHero);
    bool staleCharacter = false;
    try { SaveCharacter(project.Paths(), project.Characters(), savedHero, &savedHero); }
    catch (const std::runtime_error&) { staleCharacter = true; }
    CHECK(staleCharacter);
    CHECK(character::ReadCharacter(project.Characters() / "Hero.json").name == renamed.name);
    CHECK(ScanCharacters(game_entry::ProjectData(game)).at("Hero").path == game_entry::ProjectData::Character("Hero"));
    CHECK(flow_designer::CameraOptions::Scan(paths).actors.contains("Hero"));

    std::ofstream(studio / "Story/Talk.json") << R"({"eventID":"Talk","start":"a","nodes":[{"id":"a","text":"Hello"}]})";
    const auto catalog = SceneDefinitionResolver(paths, "Snow").Scenarios();
    CHECK(catalog.Get("Talk").start == "a");
    std::ofstream(studio / "UI/Field.json") << R"({"version":1,"id":"Field","slots":[]})";
    gear::HudEditor editor(game_entry::ProjectData(game), "Snow");
    editor.Assign("Field");
    CHECK(fs::is_regular_file(studio / "Maps/Snow/HUD.json"));
    CHECK(LoadSceneHud(game_entry::ProjectData(game), "Snow").id == "Field");

    const auto other = game / "Other";
    fs::create_directories(other / "KitGear/Models");
    // 同じ論理名を持つ別作品に切り替える。旧モデルの外部参照があっても新規取得する。
    const auto fixture = fs::path(__FILE__).parent_path().parent_path() / "fixtures/GltfVertices.gltf";
    fs::copy_file(fixture, mesh, fs::copy_options::overwrite_existing);
    fs::copy_file(fixture, game_entry::ProjectData(other).Resolve(hero.model));
    const auto oldModel = assets.GetMesh(toy::Mount::Definitions, "Models/Hero.gltf");
    CHECK(oldModel && assets.GetStats().meshes == 1);
    game_entry::ProjectData::Mount(assets, other);
    CHECK(assets.GetStats().meshes == 0);
    const auto newModel = assets.GetMesh(toy::Mount::Definitions, "Models/Hero.gltf");
    CHECK(newModel && newModel != oldModel);
    CHECK(assets.GetStats().meshes == 1);
    CHECK(assets.ResolveLogicalPath(hero.model) == game_entry::ProjectData(other).Resolve(hero.model));
    for (const char* bad : {"../escape", "/absolute", "bad/../path", "C:/outside", ""})
    {
        std::ofstream(file) << R"({"directories":{"models":")" << bad << R"("}})";
        bool rejected = false;
        try { game_entry::ProjectData::Mount(assets, game); }
        catch (const std::exception&) { rejected = true; }
        CHECK(rejected);
        CHECK(assets.ResolveLogicalPath(hero.model) == game_entry::ProjectData(other).Resolve(hero.model));
    }
    fs::remove_all(game);
}

// Studio で指定するアセットのパスを、設定の保存と再読み込みを通して検証する。
void StudioAssetPaths()
{
    namespace fs = std::filesystem;

    using namespace toy::kit::character;
    const auto root = NewTestDirectory("ToyKitStudio");
    const auto assets = root / "Assets";
    fs::create_directories(assets / "Terrain");
    std::ofstream(assets / "Terrain" / "old.glb") << "legacy";
    CHECK(game_entry::ProjectData::ValidId("Rock_2") && ValidId("Rock_2"));
    for (const auto* id : {"", "_Rock", "2Rock", "Rock__2", "Rock/2", "Rock-2"})
    {
        CHECK(!game_entry::ProjectData::ValidId(id) && !ValidId(id));
    }
    CHECK(!game_entry::ProjectData(assets).Enabled());
    CHECK(game_entry::ProjectData(assets).Directory(game_entry::ProjectData::Particles) == assets / "KitGear/Particles");
    CHECK(game_entry::ProjectData::Character("Master").generic_string() == "Definitions/Characters/Master.json");
    CHECK(game_entry::ProjectData::HUD("Field").generic_string() == "Definitions/HUDs/Field.json");
    CHECK(game_entry::ProjectData::Scene("Town").generic_string() == "Definitions/Scenes/Town");
    CHECK(game_entry::ProjectData::Texture("UI/frame.png") == "Definitions/Textures/UI/frame.png");
    CHECK(game_entry::ProjectData::Model("Hero/model.glb") == "Definitions/Models/Hero/model.glb");
    CHECK(game_entry::ProjectData::SEPath("Hit.wav") == "Definitions/SE/Hit.wav");
    CHECK(game_entry::ProjectData(assets).Resolve(DefinitionPaths::Scene("Town")) == assets / "KitGear/Scenes/Town");
    CHECK(!fs::exists(assets / "KitGear"));

    fs::create_directory(assets / "KitGear");
    CHECK(!character_designer::Project{root}.Paths().Enabled());
    fs::remove(assets / "KitGear");
    const auto& project = root;
    fs::create_directory(project / "KitGear");
    const game_entry::ProjectData paths(project);
    std::error_code ec;
    CHECK(paths.Enabled() && paths.EnsureDirectories(ec));
    for (const auto* folder : {"Characters","Scenes","Terrain","Objects","Particles","Textures","Models","SE","BGM","HUDs","Scenarios"})
    {
        CHECK(fs::is_directory(project / "KitGear" / folder));
    }
    CHECK(paths.Resolve(DefinitionPaths::Scene("Town")) == paths.Directory(DefinitionPaths::Scenes) / "Town");
    CHECK(DefinitionPaths::Scene("../bad").empty());
    CHECK(paths.Meshes(game_entry::ProjectData::Terrain).empty());
    fs::create_directory(paths.Directory(game_entry::ProjectData::Terrain) / "Maps");
    std::ofstream(paths.Directory(game_entry::ProjectData::Terrain) / "Maps" / "town.GLB") << "mesh";
    std::ofstream(paths.Directory(game_entry::ProjectData::Terrain) / "Maps" / "town.bin") << "data";
    CHECK(paths.Meshes(game_entry::ProjectData::Terrain) == std::vector<std::string>{"Definitions/Terrain/Maps/town.GLB"});

    CharacterDesc hero;
    hero.stateGraph = "Idle";
    hero.id = "Hero";
    hero.model = "Definitions/Models/Hero.gltf";
    std::ofstream(game_entry::ProjectData(project).Resolve(hero.model)) << "model";
    SaveCharacter(paths, paths.Directory(game_entry::ProjectData::Characters) / "Party", hero);
    CHECK(paths.EnsureDirectories(ec));
    const auto entries = ScanCharacters(game_entry::ProjectData(project));
    CHECK(entries.size() == 1);
    CHECK(character_designer::ModelPath(paths, paths.Resolve(hero.model)) == hero.model);
    CHECK(entries.at("Hero").path.generic_string() == "Definitions/Characters/Party/Hero.json");
    CHECK(character_designer::ListCharacters(character_designer::Project{root}.Paths()).size() == 1);

    struct Town : IScene { Town() : IScene("Town") {} };
    toy::Application app;
    game_entry::ProjectData::Mount(*app.GetAssetManager(), project);
    CHECK(app.GetAssetManager()->ResolvePath(toy::Mount::Assets, "Font/a.ttf") == assets / "Font/a.ttf");
    CHECK(app.GetAssetManager()->ResolveLogicalPath(hero.model) == game_entry::ProjectData(project).Resolve(hero.model));
    auto saveRole = [&](const char* id, CharacterRole role) {
        auto c = hero;
        c.id = id;
        c.name = std::string("表示名") + id;
        c.role = role;
        if (role != CharacterRole::NPC)
        {
            c.combat.emplace();
        }
        SaveCharacter(paths, paths.Directory(game_entry::ProjectData::Characters), c);
    };
    saveRole("Guide", CharacterRole::NPC);
    saveRole("Ally", CharacterRole::Companion);
    saveRole("Scout", CharacterRole::Enemy);
    saveRole("Player", CharacterRole::Player);
    {
        SceneDefinitionResolver resolver(paths, "Town");
        SceneLayoutReferences references;
        auto particles = std::make_shared<ParticleCatalog>();
        auto failed = resolver.Characters(particles, references, {},
            [](const auto& id) { return id == "Scout"; },
            [](auto&) {});
        CHECK(failed.catalog.contains("Scout") && !failed.automaticNames.contains("Scout"));
        CHECK(!failed.templates.contains("Scout"));
        CHECK(failed.automaticNames.contains("Guide") && !failed.templates.contains("Guide"));
        CHECK(!references.characters.at("Guide").error.empty());
        runtime::WriteDefinition(paths,
                                 {"Idle", "Idle", {{"Idle", "ToyKit.Idle"}}, {}});
        auto restored = resolver.Characters(particles, references, {},
            [](const auto&) { return false; }, [](auto&) {});
        CHECK(restored.templates.contains("Guide") && restored.automaticNames.contains("Scout"));
        CHECK(references.characters.at("Guide").error.empty());
    }
    Town town;
    town.Init({&app});
    CHECK(town.Editing().Layout() && town.Editing().Layout()->isNew);
    CHECK(town.NPCs().contains("Guide") && town.Enemies().contains("Scout"));
    CHECK(town.Companions().contains("Ally") && !town.NPCs().contains("Ally"));
    CHECK(town.CharacterNames().size() == 3);
    CHECK(town.Players().size() == 1 && town.Players().contains("Player"));
    CHECK(!town.Players().contains("Guide"));
    auto peaceful = hero;
    peaceful.id = "Peaceful";
    peaceful.role = CharacterRole::Player;
    SaveCharacter(paths, paths.Directory(game_entry::ProjectData::Characters), peaceful);
    town.ReloadDefinitions(toy::kit::SceneReloadScope::SpawnAssets);
    CHECK(town.Players().contains("Peaceful") && !town.PlayerIssue("Peaceful"));
    struct CodePlayerTown : Town {
        void DefineWorld() override
        {
            CharacterDesc data;
            data.id = "Player";
            data.name = "Local";
            data.role = CharacterRole::Player;
            RegisterPlayer(std::move(data));
        }
    } local;
    local.Init({&app});
    CHECK(local.Players().at("Player").name == "Local");
    local.ReloadDefinitions(toy::kit::SceneReloadScope::SpawnAssets);
    CHECK(local.Players().at("Player").path.empty() && !local.Players().at("Player").hasCombat);
    CHECK(local.Players().contains("Peaceful") && !local.PlayerIssue("Player"));
    local.Unload();
    struct Battle : Town {
        void SpawnCharacters() override
        {
            CHECK(!SpawnLayoutPlayer("Peaceful", {.requiresCombat = true}));
        }
    } battle;
    battle.Init({&app});
    CHECK(battle.PlayerIssue("Peaceful") && !battle.PlayerIssue("Player"));
    CHECK(battle.PlayerIssue("Guide"));
    const auto issues = battle.CheckScene();
    CHECK(std::any_of(issues.begin(), issues.end(), [](const auto& issue) {
        return issue.find("Peaceful") != std::string::npos && issue.find("requires combat") != std::string::npos;
    }));
    const auto validPlayer = ParseSceneLayout(R"({"player":{"position":[0,0,0],"type":"Player"}})");
    const auto validIssues = battle.CheckScene({.layout=&validPlayer});
    CHECK(std::none_of(validIssues.begin(), validIssues.end(), [](const auto& issue) {
        return issue.find("requires combat") != std::string::npos;
    }));
    battle.Unload();
    struct CustomTown : IScene {
        int calls = 0;
        void DefineWorld() override
        {
            RegisterNPC("Guide", [this](const PlacementDesc&) { ++calls; });
        }
    } custom;
    custom.Init({&app});
    fs::remove(paths.Directory(game_entry::ProjectData::Characters) / "Scout.json");
    custom.ReloadDefinitions(toy::kit::SceneReloadScope::SpawnAssets);
    CHECK(!custom.Enemies().contains("Scout"));
    CHECK(!custom.CharacterNames().contains("Guide"));
    CHECK(custom.CharacterDisplayName("Guide") == "表示名Guide");
    CHECK(custom.CharacterDisplayName("Ally") == "表示名Ally");
    CHECK(custom.CharacterDisplayName("Unknown") == "Unknown");
    custom.NPCs().at("Guide")(PlacementDesc{});
    CHECK(custom.calls == 1);
    custom.Unload();
    town.ReloadDefinitions(toy::kit::SceneReloadScope::SpawnAssets);
    CHECK(!town.Enemies().contains("Scout"));
    CHECK(SaveSceneLayout(paths, *town.Editing().Layout(), {}));
    CHECK(fs::is_regular_file(project / "KitGear/Scenes/Town/Layout.json"));
    toy::kit::ParticleEffectDesc fx;
    fx.id = "Fire";
    fx.texture = "Definitions/Textures/Fire.png";
    auto badParticle = fx;
    badParticle.id = "../Fire";
    bool invalidId = false;
    try { badParticle.Validate(); } catch (const std::invalid_argument&) { invalidId = true; }
    CHECK(invalidId);
    // 明示した値はどのモードでも保存・復元時にプリセットで上書きしない。
    for (auto mode : {toy::ParticleMode::Spark, toy::ParticleMode::Water,
                      toy::ParticleMode::Smoke, toy::ParticleMode::SnowField})
    {
        auto sample = fx;
        sample.id = ParticleModes[int(mode)];
        sample.desc.mode = mode;
        sample.light = LocalLightDesc{.type = LocalLightType::Spot};
        sample.desc.emission.warmStart = false;
        sample.desc.emission.duration = 1.25f;
        sample.desc.emission.ramp = .3f;
        sample.desc.motion.wind = Vector3(-1, 2, 3);
        sample.desc.emission.offset = Vector3(4, 5, 6);
        const auto path = paths.Directory(game_entry::ProjectData::Particles) / (sample.id + ".json");
        CHECK(ParseParticle(ParticleJson(sample)) == sample);
        SaveParticle(paths, path, sample, {});
        CHECK(ParticleJson(ReadParticle(path)) == ParticleJson(sample));
        auto misspelled = nlohmann::json::parse(ParticleJson(sample));
        misspelled["ligth"] = misspelled.at("light");
        std::ofstream(path) << misspelled;
        bool rejected = false;
        try { ReadParticle(path); } catch (const std::invalid_argument&) { rejected = true; }
        CHECK(rejected);
        fs::remove(path);
    }
    fx.desc.mode = toy::ParticleMode::Smoke;
    fx.desc.render.tint = Vector3(1,.5f,.25f);
    fx.desc.render.opacity = .7f;
    const auto file = paths.Directory(game_entry::ProjectData::Particles) / "Fire.json";
    SaveParticle(paths, file,fx,{});
    const auto initial = fx;
    CHECK(toy::kit::LoadParticle(paths,"Fire") == initial);
    {
        ProjectileDesc shot;
        shot.particle = "Fire";
        shot.impact.emplace().particle = "Fire";
        const auto projectile = paths.Resolve(DefinitionPaths::Projectile("Bolt"));
        SaveProjectile(paths, projectile, shot);
        // 一度の更新で粒子の配置候補とプレイヤーの飛翔体の参照を一緒に更新する。
        struct SkillScene : IScene
        {
            CharacterDesc player;
            void DefineWorld() override { RegisterPlayer(player); }
            void ConfigureRuntime(runtime::CharacterRegistry& registry) override
            {
                registry.skillProjectiles.emplace();
            }
        } skills;
        skills.player = town.Players().at("Player").data;
        skills.player.actions.push_back(toy::kit::SkillDesc{.id="ToyKit.FireProjectile", .type=SkillType::FireProjectile, .projectile="Bolt", .motion="idle"});
        skills.Init({&app});
        SceneLayoutDesc check;
        check.player.emplace().type = "Player";
        const auto missingFlight = [&] {
            const auto issues = skills.CheckScene({.layout=&check});
            return std::ranges::any_of(issues, [](const auto& issue) {
                return issue.find("Missing particle: Fire") != std::string::npos;
            });
        };
        CHECK(skills.Particles().contains("Fire") && !missingFlight());
        fs::rename(file, file.string() + ".saved");
        CHECK(skills.Particles().contains("Fire") && !missingFlight());
        skills.ReloadDefinitions(toy::kit::SceneReloadScope::SpawnAssets);
        CHECK(!skills.Particles().contains("Fire") && missingFlight());
        fs::rename(file.string() + ".saved", file);
        skills.ReloadDefinitions(toy::kit::SceneReloadScope::SpawnAssets);
        CHECK(skills.Particles().contains("Fire") && !missingFlight());
        skills.Unload();
        auto catalog = std::make_shared<ParticleCatalog>(ReadParticleCatalog(paths));
        runtime::CharacterDefinitions definitions(paths, catalog);
        // 飛行・命中とも、同じ粒子のファイルを再参照しない。
        fs::remove(file);
        const auto& first = definitions.Projectile(paths, "Bolt");
        CHECK(first.particles.flight == fx && first.particles.impact == fx);
        fs::remove(projectile);
        CHECK(&definitions.Projectile(paths, "Bolt") == &first);
        DefinitionPaths other(project, {paths.DataRoot(), {{DefinitionPaths::Projectiles, "OtherShots"}}});
        shot.flightSec = 4;
        SaveProjectile(other, other.Resolve(DefinitionPaths::Projectile("Bolt")), shot);
        CHECK(definitions.Projectile(other, "Bolt").asset.desc.flightSec == 4);
        CHECK(definitions.Projectile(paths, "Bolt").asset.desc.flightSec != 4);
        SaveProjectile(paths, projectile, shot);
        definitions.Clear();
        bool missing = false;
        try { definitions.Projectile(paths, "Bolt"); }
        catch (const std::runtime_error&) { missing = true; }
        CHECK(missing);
        SaveParticle(paths, file, fx);
        definitions.Clear();
        CHECK(definitions.Projectile(paths, "Bolt").asset.desc == shot);
        fs::remove(projectile);
        fs::remove(other.Resolve(DefinitionPaths::Projectile("Bolt")));
    }
    const auto duplicate = file.parent_path() / "Sub" / "Fire.json";
    fs::create_directories(duplicate.parent_path());
    fs::copy_file(file, duplicate);
    CHECK(ListParticleIds(paths).empty());
    CHECK(LoadParticle(paths, "Fire").id.empty());
    fs::remove(duplicate);
    CHECK(LoadParticle(paths, "Fire") == fx);
    ObjectDesc linked;
    linked.particles.push_back({.type = "Fire"});
    std::ofstream(paths.Resolve(fx.texture)) << "texture";
    ValidateReferences(paths, linked);
    linked.particles.front().type = "MissingEffect";
    bool missingEffect = false;
    try { ValidateReferences(paths, linked); }
    catch (const std::runtime_error&) { missingEffect = true; }
    CHECK(missingEffect);
    fx.desc.particle.size = 3;
    SaveParticle(paths, file,fx,&initial);
    CHECK(fs::exists(file.string()+".bak01"));
    auto invalid = [&](const ParticleEffectDesc& before) {
        try
        {
            SaveParticle(paths, file,fx,&before);
        }
        catch (const std::exception&)
        {
            return true;
        }
        return false;
    };
    CHECK(invalid(initial));
    auto savedFx = fx;
    fx.desc.emission.capacity = 0;
    CHECK(invalid(savedFx));
    fx.desc.emission.capacity = 20;
    fx.texture = "Definitions/Textures/../../escape.png";
    CHECK(invalid(savedFx));
    town.ReloadDefinitions(toy::kit::SceneReloadScope::SpawnAssets);
    CHECK(town.Particles().contains("Fire"));
    gear::LayoutDraft placement(*town.Editing().Layout());
    placement.Add(gear::LayoutDraft::Companion,"Ally");
    CHECK(placement.desc.companions[0].type == "Ally");
    placement.Add(gear::LayoutDraft::Particle,"Fire");
    placement.Current().Move(Vector3(1,2,3));
    placement.Duplicate();
    CHECK(placement.desc.particles.size() == 2);
    placement.Delete();
    CHECK(placement.desc.particles[0].type == "Fire");
    const auto layoutFile = project / "KitGear/Scenes/Town/Layout.json";
    const auto layout = LoadSceneLayout(layoutFile.string());
    CHECK(layout && placement.Save(paths, *layout));
    const auto roundTrip = LoadSceneLayout(layoutFile.string());
    CHECK(roundTrip && roundTrip->desc.particles.size() == 1 && roundTrip->desc.particles[0].position == Vector3(1,2,3));
    CHECK(SceneLayoutJson(gear::LayoutDraft(*roundTrip).desc) == SceneLayoutJson(ParseSceneLayout(roundTrip->sourceJson)));
    CHECK(SceneLayoutJson(roundTrip->desc) == SceneLayoutJson(placement.desc));
    const auto rock = project / "KitGear/Objects/Rock.glb";
    std::ofstream(rock) << "mesh";
    town.ReloadDefinitions(toy::kit::SceneReloadScope::SpawnAssets);
    CHECK(town.StaticObjects().contains("Definitions/Objects/Rock.glb"));
    const auto definition = project / "KitGear/Objects/Props/Rock.json";
    ObjectDesc prop;
    prop.id = "Rock";
    prop.model = "Definitions/Objects/Rock.glb";
    prop.scale = 2;
    prop.wall = true;
    prop.gravity = true;
    prop.boxScale = Vector3(2, 1, 1);
    prop.sound = "Definitions/SE/Rock.wav";
    prop.particles.push_back({"Fire",Vector3(0,-1,0),2});
    auto repeated = prop;
    repeated.particles.push_back({.type = "Fire"});
    const auto resolved = ResolveObject(ReadParticleCatalog(paths), repeated);
    CHECK(resolved.desc == repeated && resolved.particles.size() == 1);
    CHECK(resolved.particles.at("Fire") == savedFx);
    SaveObject(paths, definition, prop, {});
    const auto objectJson = nlohmann::json::parse(ObjectJson(prop));
    CHECK(objectJson.at("format") == "ToyKit.Object.1" && objectJson.at("simpleShadow").at("enabled") == false);
    CHECK(ObjectJson(ReadObject(definition)) == ObjectJson(prop));
    CHECK(prop.Bounds({Vector3(1, 0, 0), Vector3(3, 2, 2)}).min == Vector3(0, 0, 0));
    town.ReloadDefinitions(toy::kit::SceneReloadScope::SpawnAssets);
    CHECK(town.StaticObjects().contains("Object/Rock"));
    {
        SceneLayoutDesc draft;
        draft.staticObjects.push_back({.type="Object/Rock"});
        draft.particles.push_back({.type="Fire"});
        draft.npcs.push_back({.type="Guide"});
        const auto inspect = [&] { return town.CheckScene({.layout=&draft}); };
        const auto before = inspect();
        // 検査は登録時の参照と失敗理由を使い、素材の存在だけを再確認する。
        const auto guide = paths.Resolve(DefinitionPaths::Character("Guide"));
        for (const auto& json : {definition, file, guide}) fs::rename(json, json.string() + ".saved");
        CHECK(inspect() == before);
        fs::rename(rock, rock.string() + ".saved");
        const auto missing = inspect();
        CHECK(std::ranges::any_of(missing, [](const auto& issue) {
            return issue.find("Rock.json [Rock]") != std::string::npos && issue.find("Rock.glb") != std::string::npos;
        }));
        fs::rename(rock.string() + ".saved", rock);
        for (const auto& json : {definition, file, guide}) fs::rename(json.string() + ".saved", json);
        fs::copy_file(file, duplicate);
        town.ReloadDefinitions(toy::kit::SceneReloadScope::SpawnAssets);
        const auto errors = inspect();
        CHECK(std::ranges::any_of(errors, [](const auto& issue) {
            return issue.find("Duplicate Particles ID: Fire") != std::string::npos;
        }));
        fs::remove(duplicate);
        town.ReloadDefinitions(toy::kit::SceneReloadScope::SpawnAssets);
        CHECK(inspect() == before);
    }
    const auto original = prop;
    prop.scale = 3;
    SaveObject(paths, definition, prop, &original);
    CHECK(fs::exists(definition.string() + ".bak01"));
    auto rejected = [&](const ObjectDesc* previous) {
        try
        {
            SaveObject(paths, definition, prop, previous);
        }
        catch (const std::exception&)
        {
            return true;
        }
        return false;
    };
    CHECK(rejected(nullptr) && rejected(&original));
    const auto saved = prop;
    prop.model = "Definitions/Objects/../../outside.glb";
    CHECK(rejected(&saved));
    CHECK(ReadObject(definition) == saved);
    fs::remove(definition);
    fs::remove(rock);
    town.ReloadDefinitions(toy::kit::SceneReloadScope::SpawnAssets);
    CHECK(town.StaticObjects().empty());
    town.Unload();
    fs::remove_all(root);
}
} // namespace

void RunGearConfigTests()
{
    AssetMounts();
    StudioProjectInitialization();
    GearConfigSaving();
    StandardAssets();
    ExplicitDefinitionPaths();
    RemappedDefinitions();
    StudioDirectorySettings();
    FlowSceneFolders();
    StudioAssetPaths();
}
} // namespace tests
