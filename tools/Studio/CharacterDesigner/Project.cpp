#include "Project.h"
#include "Utils/StringUtil.h"
#include "Utils/JsonHelper.h"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <cstdio>
#include <iterator>
#include <stdexcept>

namespace character_designer {
namespace {
namespace fs = std::filesystem;
using Json = nlohmann::json;

} // namespace

std::string NPCScriptTemplate(ScriptTemplate type)
{
    if (type == ScriptTemplate::Empty)
        return R"lua(function onStart(self)
    self.state = "Idle"
    print("NPC started")
end

function onUpdate(self, dt)
    -- ここに行動を書く
end
)lua";
    if (type == ScriptTemplate::LookAt)
        return R"lua(function onUpdate(self, dt)
    local distance = self:distanceToTarget()
    if distance and distance < 8 then
        self.state = "Watching"
        self:lookAtTarget()
    else
        self.state = "Idle"
    end
    self:playAnimation(self.idleClip)
end
)lua";

    return R"lua(-- ターゲットを追いかけ、距離 2 で止まります。
function onUpdate(self, dt)
    local distance = self:distanceToTarget()
    if distance and distance > 2 and dt > 0 then
        self.state = "Following"
        self:lookAtTarget()
        self:playAnimation(self.walkClip)
        self:moveForward(math.min(2, (distance - 2) / dt))
    else
        self.state = "Idle"
        self:playAnimation(self.idleClip)
        self:stop()
    end
end
)lua";
}

std::vector<std::string> ListScripts(const fs::path& assets)
{
    std::vector<std::string> result;
    std::error_code ec;
    const auto root = assets / "Scripts";
    if (!fs::is_directory(fs::symlink_status(root, ec))) return result;
    for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
         !ec && it != end; it.increment(ec))
    {
        if (it->path().extension() != ".lua" || !fs::is_regular_file(it->symlink_status(ec))) continue;
        auto relative = Utf8(it->path().lexically_relative(assets));
        if (toy::kit::character::ValidNPCScript(relative)) result.push_back(relative);
    }
    std::sort(result.begin(), result.end());
    return result;
}

std::string ReadScript(const fs::path& assets, const std::string& script)
{
    const auto file = toy::kit::character::NPCScriptPath(assets, script);
    std::ifstream input(file, std::ios::binary);
    if (!input) throw std::runtime_error("Cannot read " + script);
    std::string text{std::istreambuf_iterator<char>(input), {}};
    if (text.find('\0') != std::string::npos) throw std::runtime_error("Expected Lua text.");
    return text;
}

// 新規は排他作成。編集中に外部で変更されたファイルは上書きしない。
void SaveScript(const fs::path& assets, const std::string& script, const std::string& source,
                const std::string* original)
{
    auto file = toy::kit::character::NPCScriptPath(assets, script);
    if (file.empty()) throw std::runtime_error("Invalid script path.");
    if (original && ReadScript(assets, script) != *original)
        throw std::runtime_error("ファイルが変更されました。開き直してください。");
    fs::create_directories(file.parent_path());
    auto output = file;
    if (original) output += ".tmp";
#ifdef _WIN32
    auto* stream = _wfopen(output.c_str(), L"wbx");
#else
    auto* stream = std::fopen(output.c_str(), "wbx");
#endif
    if (!stream) throw std::runtime_error("Cannot create file. Check the name and permissions.");
    const bool written = std::fwrite(source.data(), 1, source.size(), stream) == source.size();
    std::error_code ec;
    if (std::fclose(stream) == 0 && written)
    {
        if (!original) return;
        fs::rename(output, file, ec);
        if (!ec) return;
    }
    fs::remove(output, ec);
    throw std::runtime_error("Cannot save " + script);
}

std::vector<CharacterEntry> ListCharacters(const fs::path& directory)
{
    std::vector<CharacterEntry> entries;
    for (const auto& item : fs::recursive_directory_iterator(directory, fs::directory_options::skip_permission_denied))
    {
        const auto& file = item.path();
        if (file.extension() != ".json" || !item.is_regular_file()) continue;
        auto label = Utf8(file.lexically_relative(directory).replace_extension());
        std::ifstream input(file);
        const auto data = Json::parse(input, nullptr, false);
        if (data.is_object() && data.contains("name") && data["name"].is_string())
        {
            const auto name = data["name"].get<std::string>();
            if (!name.empty() && name != label) label += "    " + name;
        }
        entries.push_back({file, label});
    }
    std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) { return a.file < b.file; });
    return entries;
}

// 選択した実ファイルを、キャラクター定義に保存する Studio/Models または ToyKit/Models の論理パスに戻す。
// ファイルダイアログから直接選んだ場合も、解決後の拡張子と配置先をここで検査する。
std::string ModelPath(const fs::path& game, const fs::path& file)
{
    const toy::kit::StudioPaths paths(game);
    using toy::kit::StudioPaths;
    const auto model = fs::canonical(file);
    const auto ext = StringUtil::ToLower(Utf8(model.extension()));
    if (ext != ".gltf" && ext != ".glb")
        throw std::runtime_error("glTF または GLB 形式のモデルを指定してください。");
    if (fs::is_regular_file(model))
    {
        for (const auto* mount : {StudioPaths::Root, StudioPaths::Standard})
        {
            const auto prefix = fs::path(mount) / StudioPaths::Models;
            const auto root = paths.Resolve(prefix);
            if (!fs::is_directory(root)) continue;
            const auto relative = model.lexically_relative(fs::canonical(root));
            if (!relative.empty() && *relative.begin() != "..") return Utf8(prefix / relative);
        }
    }
    throw std::runtime_error("ゲームまたは ToyKit の Models 内にあるモデルを指定してください。");
}

int FindClip(const std::vector<std::string>& clips, const std::string& name)
{
    auto lower = [](std::string text)
    {
        for (auto& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return text;
    };
    const auto wanted = lower(name);
    for (std::size_t i = 0; i < clips.size(); ++i)
        if (lower(clips[i]) == wanted) return static_cast<int>(i);
    for (std::size_t i = 0; i < clips.size(); ++i)
        if (lower(clips[i].substr(clips[i].rfind('|') + 1)) == wanted) return static_cast<int>(i);
    return -1;
}
} // namespace character_designer
