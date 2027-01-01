#include "KitCore/Project/ProjectPaths.h"
#include "TestSupport.h"
#include "ToyGen/ToyGen.h"
#include "Launcher/ActiveGames.h"
#include "Launcher/Launcher.h"
#include "../../Game/ProjectData.h"
#include <chrono>

namespace tests {
void RunActiveGamesTests()
{
    namespace fs = std::filesystem;
    const auto workspace = fs::temp_directory_path() / ("ActiveGames_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto root = workspace / "Game";
    CHECK(fs::create_directories(root));
    const auto addGame = [&](const char* id) {
        fs::create_directory(root / id);
        std::ofstream(root / id / "Entry.h").put('\n');
    };
    toy::launcher::ActiveGames selection;
    CHECK(!selection.HasSource(root / "Missing"));
    fs::create_directories(root / "First" / "Assets");
    CHECK(!selection.HasSource(root));
    CHECK(!selection.Load(root));
    std::ofstream(root / "RegisterGame.cpp").put('\n');
    CHECK(!selection.HasSource(root));
    fs::remove(root / "RegisterGame.cpp");
    fs::create_directory(root / "Settings");
    addGame("First");
    CHECK(selection.HasSource(root));
    addGame("Second");
    CHECK(selection.Load(root));
    CHECK(selection.games.size() == 2);
    CHECK(!selection.games.at("First") && !selection.games.at("Second"));
    CHECK(!fs::exists(selection.file));

    selection.games.at("Second") = true;
    CHECK(selection.Save());
    addGame("Third");
    CHECK(selection.Load(root));
    CHECK(!selection.games.at("First") && selection.games.at("Second"));
    CHECK(!selection.games.at("Third"));

    const toy::launcher::LaunchRow current[] = {{"First", "First Game"}};
    using Rows = std::vector<toy::launcher::ActiveGames::Row>;
    CHECK((selection.Rows({}) == Rows{{"First",-1},{"Second",-1},{"Third",-1}}));
    const Rows expected{{"First",0},{"Second",-1},{"Third",-1}};
    CHECK(selection.Rows(current) == expected);
    selection.games.at("First") = true;
    CHECK(selection.Rows(current) == expected);
    selection.games.at("First") = false;
    selection.games.at("Second") = false;
    CHECK(selection.Rows(current) == expected);
    CHECK(selection.Save());
    CHECK(fs::file_size(selection.file) == 0);
    CHECK(selection.Load(root));
    for (const auto& game : selection.games)
    {
        CHECK(!game.second);
    }

    fs::remove(selection.file);
    CHECK(selection.Load(root));
    for (const auto& game : selection.games)
    {
        CHECK(!game.second);
    }
    const auto sandbox = workspace / "Sandbox";
    fs::create_directories(sandbox / "Trial");
    std::ofstream(sandbox / "Trial/Entry.h") << "inline constexpr int ListPriority = 1;";
    std::ofstream(root / "First/Entry.h") << "// inline constexpr int ListPriority = 0;";
    std::ofstream(root / "Second/Entry.h") << "inline constexpr int ListPriority = 10;";
    std::ofstream(root / "Third/Entry.h") << "inline constexpr int ListPriority=10;";
    CHECK(selection.Load(root));
    CHECK(selection.sandbox.contains("Trial"));
    CHECK((selection.displayOrder == std::vector<std::string>{"Second","Third","First","Trial"}));
    CHECK(!selection.games.at("Trial"));
    selection.games.at("Trial") = true;
    CHECK(selection.Save());
    CHECK(selection.file == root / "ActiveGames.txt");
    CHECK(selection.Load(root));
    const toy::launcher::LaunchRow built[] = {{"First","First Game"},{"Third","Third"},{"Missing","Missing"}};
    CHECK((selection.Rows(built) == Rows{{"Second",-1},{"Third",1},{"First",0},{"Trial",-1},{"Missing",2}}));
    addGame("Trial");
    CHECK(!selection.Load(root));
    CHECK(selection.duplicate == "Trial");
    fs::remove_all(root / "Trial");
    fs::rename(sandbox / "Trial", root / "Trial");
    CHECK(selection.Load(root));
    CHECK(selection.sandbox.empty() && selection.games.at("Trial"));
    CHECK((selection.displayOrder == std::vector<std::string>{"Trial","Second","Third","First"}));

    toy::GameRegistration trial{.id = "Trial", .label = "Trial", .create = nullptr,
                                .priority = {}, .sandbox = true};
    using Backend = toy::RenderBackendType;
    constexpr auto expectedGL = TOY_ENABLE_OPENGL ? Backend::OpenGL : Backend::Vulkan;
    CHECK(toy::ParseRenderBackend("GL") == expectedGL);
    CHECK(trial.ResolveBackend(Backend::OpenGL) == expectedGL);
    CHECK(trial.ResolveBackend(Backend::Vulkan) == Backend::Vulkan);
    CHECK(trial.ResolveBackend(Backend::Vulkan, Backend::OpenGL) == expectedGL);
    CHECK(trial.ResolveBackend(Backend::OpenGL, Backend::Vulkan) == Backend::Vulkan);
    trial.vulkanOnly = true;
    CHECK(trial.ResolveBackend(Backend::OpenGL) == Backend::Vulkan);
    CHECK(trial.ResolveBackend(Backend::OpenGL, Backend::OpenGL) == Backend::Vulkan);

    struct ShaderApp : toygen::App { using App::ComputeShaderPath; } app;
    auto& assets = *app.GetAssetManager();
    game_entry::ProjectData::Mount(assets, workspace / trial.ProjectDirectory());
    CHECK(assets.ResolvePath(toy::Mount::Definitions, "Settings.json") == sandbox / "Trial/KitGear/Settings.json");
    const auto shaderRoot = fs::path(SDL_GetBasePath()) / "ProjectShaders";
    const auto binary = shaderRoot / "Trial/sim/Move.comp.spv";
    const auto project = sandbox / "Trial";
    auto checkProject = [&] {
        CHECK(toy::kit::ProjectPaths::Base(assets) == project);
        CHECK(assets.ResolvePath(toy::Mount::Assets, "clip.wav") == project / "Assets/clip.wav");
        CHECK(assets.ResolvePath(toy::Mount::ToyKit, {}) == workspace / "ToyKit/Assets");
        CHECK(app.ComputeShaderPath("sim/Move.comp") == binary);
    };
    checkProject();
    assets.Unmount(toy::Mount::Definitions);
    checkProject();
    assets.Mount(toy::Mount::Definitions, root / "First/KitGear");
    checkProject();
    for (const auto& name : {"../other/Move.comp", "sim/../Move.comp", "Move.vert", "/Move.comp"})
    {
        bool rejected = false;
        try
        {
            app.ComputeShaderPath(name);
        }
        catch (const std::invalid_argument&)
        {
            rejected = true;
        }
        CHECK(rejected);
    }
    trial.sandbox = false;
    game_entry::ProjectData::Mount(assets, workspace / trial.ProjectDirectory());
    CHECK(assets.ResolvePath(toy::Mount::Assets, "clip.wav") == root / "Trial/Assets/clip.wav");
    CHECK(app.ComputeShaderPath("sim/Move.comp") == binary);
    game_entry::ProjectData::Mount(assets, root / "First");
    CHECK(app.ComputeShaderPath("sim/Move.comp") == shaderRoot / "First/sim/Move.comp.spv");
    fs::remove_all(workspace);
}
} // namespace tests
