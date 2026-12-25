#include "CharacterDesigner/PreviewActions.h"
#include "GearUI/GearSettings.h"
#include "TestSupport.h"
#include <chrono>
#include <fstream>

namespace tests {
void RunStandaloneTests()
{
    using namespace character_designer;
    using namespace toy::kit::gear;
    namespace fs = std::filesystem;
    const auto dir = fs::temp_directory_path() / ("Standalone-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    struct Cleanup { fs::path path; ~Cleanup() { std::error_code ec; fs::remove_all(path,ec); } } cleanup{dir};
    const auto source = fs::path(__FILE__).parent_path().parent_path().parent_path();
    const auto game = dir / "OniTaiji";
    fs::create_directories(game / "KitGear/Generated");
    const auto file = rt::CharacterRegistry::CatalogPath(game);
    CHECK(!rt::CharacterRegistry::ForProject(game, {}).offline);
    fs::copy_file(source / "Game/OniTaiji/KitGear/Generated/CharacterAPI.json", file);
    auto registry = rt::CharacterRegistry::ForProject(game, {});
    const std::string heal = "OniTaiji.Momotaro.Heal";
    CHECK(registry.offline && registry.catalogActions.contains(heal));
    CHECK(!registry.actions.at(heal).Executable());
    CHECK(registry.nativeGraphs.contains("Momotaro"));
    CHECK(registry.conditions.contains("OniTaiji.Momotaro.TargetLocked"));
    CHECK(!registry.UnlinkedDependency(registry.nativeGraphs.at("Momotaro")).empty());
    BindPreviewActions(registry);
    CHECK(registry.actions.at(heal).Executable());
    CHECK(registry.actions.at(heal).playerOnly);
    CHECK(!registry.actions.contains("Unknown"));
    CHECK(!rt::CharacterRegistry::ForProject(game, {}).actions.at(heal).Executable());
    std::ofstream(file) << "{";
    auto stale = rt::CharacterRegistry::ForProject(game, {});
    CHECK(stale.catalogStale && stale.catalogActions.contains(heal));
    fs::copy_file(source / "Game/OniTaiji/KitGear/Generated/CharacterAPI.json", file, fs::copy_options::overwrite_existing);
    CHECK(!rt::CharacterRegistry::ForProject(game, {}).catalogStale);

    PreviewLog log;
    log.Record(heal, PreviewLog::Kind::Simulated, heal);
    log.Record(heal, PreviewLog::Kind::Simulated, heal);
    CHECK(log.bubble == "Heal x2" && log.rows.size() == 1);
    log.time += 2;
    CHECK(log.time > log.until);
    for (int i = 0; i < 90; ++i) log.Record(std::to_string(i), PreviewLog::Kind::Started);
    CHECK(log.rows.size() == 64);
    const auto original = GetLanguage();
    GearSettings first(dir / "preferences.json"), second(dir / "preferences.json");
    CHECK(first.Load());
    std::ofstream(dir / "preferences.json") << R"({"ui":{"language":"invalid"}})";
    CHECK(!first.Load());
    GearSettings blocked(dir / "preferences.json" / "settings.json");
    CHECK(!blocked.Save(Language::Japanese));
    CHECK(first.Save(Language::English));
    SetLanguage(Language::Japanese);
    CHECK(second.Load() && GetLanguage() == Language::English);
    std::ofstream(dir / "preferences.json") << "{";
    CHECK(!second.Load() && !first.Save(Language::Japanese));
    CHECK(fs::file_size(dir / "preferences.json") == 1);
    SetLanguage(original);
}
}
