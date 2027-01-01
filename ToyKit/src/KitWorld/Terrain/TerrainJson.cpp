#include "../../JsonDocument.h"
#include "KitWorld/Terrain/TerrainJson.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "json.hpp"
#include <cstring>
#include <fstream>
#include <bit>

namespace toy::kit {
namespace fs = std::filesystem;
namespace {
using Json = nlohmann::json;
static_assert(sizeof(float) == 4 && std::endian::native == std::endian::little);

std::string Read(const fs::path& file)
{
    const auto size = fs::file_size(file);
    if (size > 1024*1024)
    {
        throw std::runtime_error("Terrain file too large");
    }
    std::ifstream in(file,std::ios::binary);
    std::string bytes(size,'\0');
    if (!in.read(bytes.data(),size))
    {
        throw std::runtime_error("Cannot read " + file.string());
    }
    return bytes;
}

void Write(const fs::path& file, const std::string& data)
{
    std::ofstream out(file,std::ios::binary);
    out.exceptions(std::ios::failbit | std::ios::badbit);
    out.write(data.data(),data.size());
    out.close();
}

} // namespace

std::vector<std::string> ListTerrains(const DefinitionPaths& paths)
{
    auto files = paths.Files(DefinitionPaths::Terrain,{".json"});
    std::erase_if(files,[](const auto& file) { return !DefinitionPaths::ValidTerrainPath(file); });
    return files;
}

TerrainDesc ReadTerrain(const DefinitionPaths& paths, const fs::path& file, TerrainSource* source)
{
    paths.RequireTerrainFile(file);
    TerrainDesc result;
    TerrainSource snapshot;
    const auto name = DefinitionPaths::TerrainId(file);
    const auto height = DefinitionPaths::TerrainHeight(file);
    snapshot.file = file;
    snapshot.json = Read(file);
    const auto doc = Json::parse(snapshot.json);
    const auto& size = doc.at("size");
    const auto& res = doc.at("resolution");
    if (doc.at("version") != 1 || doc.at("name") != name || doc.at("heightMap") != height.filename().string() ||
        size.size() != 2 || res.size() != 2 || res.at(0) != res.at(1) ||
        !res.at(0).is_number_unsigned() || res.at(0) < 2 || res.at(0) > 257)
    {
        throw std::runtime_error("Invalid terrain definition");
    }
    auto& grid = result.grid;
    grid.width = size.at(0);
    grid.depth = size.at(1);
    grid.resolution = res.at(0);
    snapshot.height = Read(height);
    grid.heights.resize(grid.resolution*grid.resolution);
    if (snapshot.height.size() != grid.heights.size()*sizeof(float))
    {
        throw std::runtime_error("Height map length does not match resolution");
    }
    std::memcpy(grid.heights.data(),snapshot.height.data(),snapshot.height.size());
    const auto& mat = doc.at("material");
    mat.at("texture").get_to(result.texture);
    mat.at("color").get_to(result.color);
    mat.at("uvRepeat").get_to(result.repeat);
    mat.at("shininess").get_to(result.shininess);
    result.Validate();
    if (source)
    {
        *source = std::move(snapshot);
    }
    return result;
}

TerrainSource SaveTerrain(const DefinitionPaths& paths, const fs::path& file, const TerrainDesc& desc, const TerrainSource* original)
{
    paths.RequireTerrainFile(file);
    desc.Validate();
    const auto& grid = desc.grid;
    const auto name = DefinitionPaths::TerrainId(file);
    const auto height = DefinitionPaths::TerrainHeight(file);
    Json doc = {{"version",1},{"name",name},{"size",{grid.width,grid.depth}},
                {"resolution",{grid.resolution,grid.resolution}},{"heightMap",height.filename().string()},
                {"material",{{"texture",desc.texture},{"color",desc.color},{"uvRepeat",desc.repeat},{"shininess",desc.shininess}}}};
    auto json = doc.dump(2)+"\n";
    std::string data(reinterpret_cast<const char*>(grid.heights.data()),grid.heights.size()*sizeof(float));
    fs::create_directories(file.parent_path());
    const auto staging = file.parent_path()/("."+name+".saving");
    if (!fs::create_directory(staging))
    {
        throw std::runtime_error("Save already in progress");
    }
    std::error_code ec;
    try
    {
        Write(staging/"data",data);
        if (original)
        {
            if (original->file != file || Read(file) != original->json || Read(height) != original->height)
            {
                throw std::runtime_error("Terrain changed externally. Use Save As.");
            }
            // JSON と高さを同じ番号で退避する。途中で失敗したら高さも巻き戻す。
            auto backup = height;
            for (size_t n = 1; ; ++n)
            {
                const auto suffix = (n < 10 ? ".bak0" : ".bak") + std::to_string(n);
                auto previous = file;
                previous += suffix;
                if (fs::exists(previous))
                {
                    continue;
                }
                backup += suffix;
                fs::copy_file(height, backup);
                break;
            }
            try
            {
                fs::rename(staging/"data",height);
            }
            catch (...)
            {
                fs::remove(backup, ec);
                throw;
            }
            // 高さデータを先に差し替えているため、定義ファイルの公開に失敗したら元の高さに戻す。
            try
            {
                if (!detail::SaveJsonFromText(file, doc, original->json))
                {
                    throw std::runtime_error("Cannot save terrain: " + file.string());
                }
            }
            catch (...)
            {
                fs::rename(backup,height);
                throw;
            }
        }
        else
        {
            fs::create_hard_link(staging/"data",height);
            try
            {
                if (!detail::SaveJson(file, doc))
                {
                    throw std::runtime_error("Cannot create terrain: " + file.string());
                }
            }
            catch (...)
            {
                fs::remove(height,ec);
                throw;
            }
        }
    }
    catch (...)
    {
        fs::remove_all(staging,ec);
        throw;
    }
    fs::remove_all(staging,ec);
    TerrainSource saved;
    saved.file = file;
    saved.json = std::move(json);
    saved.height = std::move(data);
    return saved;
}

} // namespace toy::kit
