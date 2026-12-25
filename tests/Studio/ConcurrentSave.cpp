#include "KitStudio/JsonDocument.h"
#include "KitStudio/WriteLock.h"
#include <SDL3/SDL_process.h>
#include <chrono>
#include <fstream>

namespace fs = std::filesystem;
using namespace toy::kit;

int main(int argc, char** argv)
{
    if (argc == 2)
    {
        std::optional<std::string> original = "[1]";
        try { SaveJsonDocument(fs::path(reinterpret_cast<const char8_t*>(argv[1])), original, "[2]", true); }
        catch (const std::runtime_error&) { return original == "[1]" ? 2 : 3; }
        return 0;
    }

    const auto dir = fs::temp_directory_path() / ("Gear save " +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directory(dir);
    struct Cleanup { fs::path path; ~Cleanup() { std::error_code ec; fs::remove_all(path, ec); } } cleanup{dir};
    auto file = dir / "document.json";
    auto otherWriter = [&] {
        const auto path = file.u8string();
        const char* args[] = {argv[0], reinterpret_cast<const char*>(path.c_str()), nullptr};
        auto* child = SDL_CreateProcess(args, false);
        if (!child) return -1;
        int code = -1;
        const bool done = SDL_WaitProcess(child, true, &code);
        SDL_DestroyProcess(child);
        return done ? code : -1;
    };
    std::optional<std::string> baseline;
    {
        auto lock = WriteLock::Acquire();
        SaveJsonDocument(file, baseline, "[1]", true);
        if (otherWriter() != 2) return 1;
    }
    if (otherWriter() != 0) return 2;
    auto rejected = [&] {
        try { SaveJsonDocument(file, baseline, "[3]", true); }
        catch (const std::runtime_error&) { return baseline == "[1]"; }
        return false;
    };
    if (!rejected()) return 3;
    std::string contents;
    std::ifstream input(file);
    std::getline(input, contents, '\0');
    input.close();
    if (contents.find('2') == std::string::npos) return 4;
    fs::remove(file);
    if (!rejected() || fs::exists(file)) return 5;
}
