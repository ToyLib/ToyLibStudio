#include "Launcher/SessionFiles.h"
#include "TestSupport.h"
#include <thread>

using namespace toy;
using namespace toy::launcher;

int main(int argc, char** argv)
{
    using namespace std::chrono_literals;
    if (argc > 1 && std::string_view(argv[1]) == "--tool")
    {
        CHECK(argc == 11 && std::string_view(argv[2]) == "FlowDesigner");
        CHECK(std::string_view(argv[4]) == PathArgument(fs::current_path()));
        CHECK(std::string_view(argv[6]) == "VK");
        CHECK(std::string_view(argv[8]) == "Game/Test Game");
        CHECK(std::string_view(argv[10]) == "KitGear/GameFlow.json");
        std::ofstream("started") << "ok";
        return 0;
    }
    CHECK(argc == 2);
    const fs::path binary(reinterpret_cast<const char8_t*>(argv[1]));
    const auto file = ResolveSession(binary);
    CHECK(!file.empty());
    const auto dir = file.parent_path();
    auto ref = binary;
    ref += ".session";
    const auto saved = FirstLine(ref);
    std::ofstream(ref) << "tools/Sessions/../GameApp";
    CHECK(ResolveSession(binary).empty());
    std::ofstream(ref) << saved;
    CHECK(ResolveSession(binary) == file);
    const auto shader = dir / "ProjectShaders/test.spv";
    fs::rename(shader, dir / "hidden");
    CHECK(ResolveSession(binary).empty());
    fs::rename(dir / "hidden", shader);

    auto old = dir.parent_path() / (std::string(64, 'a') + "-abcdefghijkl");
    fs::create_directory(old);
    std::ofstream(old / ".origin") << FirstLine(dir / ".origin") << '\n'
                                   << fs::relative(old).generic_string() << '\n';
    fs::copy_file(dir / ".ready", old / ".ready");
    fs::last_write_time(old / ".ready", fs::file_time_type::clock::now() - 5min);
    {
        auto lease = old;
        lease += ".lock";
        ProcessLock active(lease, true);
        CHECK(active.Locked());
        CollectSessions(binary);
        CHECK(fs::exists(old));
        ProcessLock tool(ToolLockPath("FlowDesigner"));
        CHECK(tool.Locked() && !ProcessLock(ToolLockPath("FlowDesigner")).Locked());
        CHECK(ProcessLock(ToolLockPath("AssetDesigner")).Locked());
    }
    CollectSessions(binary);
    CHECK(!fs::exists(old) && fs::exists(file));
    StartTool(file, "FlowDesigner", RenderBackendType::Vulkan, {"Game/Test Game", "KitGear/GameFlow.json"});
    for (int i = 0; i < 200 && FirstLine("started") != "ok"; ++i) std::this_thread::sleep_for(25ms);
    CHECK(FirstLine("started") == "ok");
#ifdef __APPLE__
    // An actual spawn failure must still reach the launcher.
    fs::permissions(file, fs::perms::owner_read);
    bool denied = false;
    try { StartTool(file, "FlowDesigner", RenderBackendType::Unknown); }
    catch (const std::system_error& error) { denied = error.code().value() == EACCES; }
    CHECK(denied);
#endif
    fs::remove(file);
    CHECK(ResolveSession(binary).empty());
    bool rejected = false;
    try { StartTool(file, "FlowDesigner", RenderBackendType::Unknown); }
    catch (const std::runtime_error&) { rejected = true; }
    CHECK(rejected);
}
