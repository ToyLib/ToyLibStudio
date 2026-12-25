#include "GearUI/GearSettings.h"
#include <SDL3/SDL.h>
#include "json.hpp"
#include <fstream>
#include <imgui.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/file.h>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace toy::kit::gear {
namespace {
namespace fs = std::filesystem;
using Json = nlohmann::ordered_json;
fs::path Preferences()
{
    char* path = SDL_GetPrefPath(nullptr, "ToyLibStudio");
    if (!path) return {};
    auto result = fs::path(reinterpret_cast<const char8_t*>(path)) / "Gear_Settings.json";
    SDL_free(path);
    return result;
}

Json Read(const fs::path& path)
{
    if (path.empty()) throw std::runtime_error("No user settings directory");
    if (!fs::exists(path)) return Json::object();
    std::ifstream in(path);
    auto data = Json::parse(in);
    if (!data.is_object() || (data.contains("ui") && !data["ui"].is_object()))
        throw std::runtime_error("Invalid Gear settings");
    return data;
}

struct Lock
{
#ifdef _WIN32
    HANDLE handle;
    explicit Lock(const fs::path& p) : handle(CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, 0, nullptr))
    {
        if (handle == INVALID_HANDLE_VALUE) throw std::runtime_error("Gear settings busy");
    }
    ~Lock() { CloseHandle(handle); }
#else
    int fd;
    explicit Lock(const fs::path& p) : fd(open(p.c_str(), O_CREAT | O_RDWR, 0600))
    {
        if (fd < 0 || flock(fd, LOCK_EX | LOCK_NB))
        {
            if (fd >= 0) close(fd);
            throw std::runtime_error("Gear settings busy");
        }
    }
    ~Lock() { close(fd); }
#endif
};
}

GearSettings::GearSettings(fs::path path) : file(std::move(path)) {}
GearSettings& GearSettings::User()
{
    static GearSettings settings(Preferences());
    return settings;
}

void GearSettings::Refresh()
{
    static auto* previous = SDL_GetKeyboardFocus();
    static Uint64 next = 0;
    auto* focus = SDL_GetKeyboardFocus();
    if (focus && (focus != previous || SDL_GetTicks() >= next))
    {
        next = SDL_GetTicks() + 1500;
        Load();
    }
    previous = focus;
}

void GearSettings::LanguageMenu()
{
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
    if (ImGui::BeginCombo("##GearLanguage", GetLanguage() == Language::English ? "English" : "日本語"))
    {
        for (auto lang : {Language::Japanese, Language::English})
            if (ImGui::Selectable(lang == Language::Japanese ? "日本語" : "English", lang == GetLanguage()))
                Save(lang);
        ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("%s", Tr("Tool language"));
    if (!error.empty()) ImGui::TextWrapped("%s", error.c_str());
}

bool GearSettings::Load() try
{
    auto defaults = Read("ToyKitGear/Settings/Gear_Settings.json");
    defaults.merge_patch(Read(file));
    auto id = defaults.value("ui", Json::object()).value("language", "ja");
    if (id != "en" && id != "ja") throw std::runtime_error("Invalid Gear language");
    SetLanguage(id == "en" ? Language::English : Language::Japanese);
    error.clear();
    return true;
}
catch (const std::exception& e) { error = e.what(); return false; }

bool GearSettings::Save(Language language) try
{
    if (file.empty()) throw std::runtime_error("No user settings directory");
    fs::create_directories(file.parent_path());
    Lock lock(fs::path(file) += ".lock");
    auto data = Read(file);
    data["ui"]["language"] = language == Language::English ? "en" : "ja";
    auto temp = file;
    temp += ".tmp";
    std::ofstream out(temp, std::ios::trunc);
    out << data.dump(2) << '\n';
    out.close();
    if (!out) throw std::runtime_error("Cannot write Gear settings");
    fs::rename(temp, file);
    error.clear();
    SetLanguage(language);
    return true;
}
catch (const std::exception& e) { error = e.what(); return false; }
}
