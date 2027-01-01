#include "JsonDocument.h"
#include "../../JsonDocument.h"

namespace toy::kit {
std::string ReadJsonSource(const std::filesystem::path& file)
{
    std::ifstream input(file, std::ios::binary);
    if (!input)
    {
        throw std::runtime_error("Cannot open file: " + file.string());
    }
    return std::string(std::istreambuf_iterator<char>(input), {});
}

void SaveJsonDocument(const std::filesystem::path& file, std::optional<std::string>& source,
                      std::string output, bool changed)
{
    using Json = nlohmann::json;
    if (!detail::SaveJson(file, Json::parse(output), !source, [&] {
            std::ifstream input(file, std::ios::binary);
            return input && detail::SameJson(Json::parse(input), Json::parse(*source));
        }, changed))
    {
        throw std::runtime_error("Cannot save. Check for external changes: " + file.string());
    }
    if (changed)
    {
        source = std::move(output);
    }
}
}
