#include "KitStudio/WriteLock.h"
#include "../JsonDocument.h"
#include "KitStudio/TerrainAsset.h"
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

std::string Base(const fs::path& file)
{
    if (!file.filename().string().ends_with(".terrain.json") ||
        !GearPaths::ValidId(file.stem().stem().string()))
    {
        throw std::runtime_error("Expected Name.terrain.json");
    }
    return file.stem().stem().string();
}
} // namespace

std::vector<std::string> TerrainAsset::List(const GearPaths& paths)
{
    auto files = paths.Files(GearPaths::Terrain,{".json"});
    std::erase_if(files,[](const auto& file) { return !file.ends_with(".terrain.json"); });
    return files;
}

void TerrainAsset::Validate() const
{
    grid.Validate();
    const fs::path path(texture);
    if (texture.empty() || path.has_root_path() || texture.find_first_of("\\:") != std::string::npos ||
        texture.find('\0') != std::string::npos || std::find(path.begin(),path.end(),"..") != path.end() ||
        !std::all_of(color.begin(),color.end(),[](float v){ return v >= 0 && v <= 1; }) ||
        !std::all_of(repeat.begin(),repeat.end(),[](float v){ return v > 0 && v <= 1024; }) ||
        !(shininess >= 1 && shininess <= 256))
    {
        throw std::runtime_error("Invalid terrain material");
    }
}

TerrainAsset TerrainAsset::Load(const fs::path& file)
{
    TerrainAsset result;
    const auto name = Base(file);
    result.source = file;
    result.originalJson = Read(file);
    const auto doc = Json::parse(result.originalJson);
    const auto& size = doc.at("size");
    const auto& res = doc.at("resolution");
    if (doc.at("version") != 1 || doc.at("name") != name || doc.at("heightMap") != name+".height" ||
        size.size() != 2 || res.size() != 2 || res.at(0) != res.at(1) ||
        !res.at(0).is_number_unsigned() || res.at(0) < 2 || res.at(0) > 257)
    {
        throw std::runtime_error("Invalid terrain definition");
    }
    auto& grid = result.grid;
    grid.width = size.at(0);
    grid.depth = size.at(1);
    grid.resolution = res.at(0);
    result.originalHeight = Read(file.parent_path()/(name+".height"));
    grid.heights.resize(grid.resolution*grid.resolution);
    if (result.originalHeight.size() != grid.heights.size()*sizeof(float))
    {
        throw std::runtime_error("Height map length does not match resolution");
    }
    std::memcpy(grid.heights.data(),result.originalHeight.data(),result.originalHeight.size());
    const auto& mat = doc.at("material");
    mat.at("texture").get_to(result.texture);
    mat.at("color").get_to(result.color);
    mat.at("uvRepeat").get_to(result.repeat);
    mat.at("shininess").get_to(result.shininess);
    result.Validate();
    return result;
}

void TerrainAsset::Save(const fs::path& file, bool overwrite)
{
    const auto writeLock = toy::kit::WriteLock::Acquire();
    Validate();
    const auto name = Base(file);
    const auto height = file.parent_path()/(name+".height");
    Json doc = {{"version",1},{"name",name},{"size",{grid.width,grid.depth}},
                {"resolution",{grid.resolution,grid.resolution}},{"heightMap",height.filename().string()},
                {"material",{{"texture",texture},{"color",color},{"uvRepeat",repeat},{"shininess",shininess}}}};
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
        if (overwrite)
        {
            if (source != file || Read(file) != originalJson || Read(height) != originalHeight)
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
                if (fs::exists(previous)) continue;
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
                if (!detail::SaveJsonFromText(file, doc, originalJson))
                    throw std::runtime_error("Cannot save terrain: " + file.string());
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
                    throw std::runtime_error("Cannot create terrain: " + file.string());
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
    source = file;
    originalJson = std::move(json);
    originalHeight = std::move(data);
}

std::shared_ptr<Material> TerrainAsset::Surface(AssetManager& assets) const
{
    const auto [mount,path] = assets.SplitPath(texture);
    auto diffuse = assets.GetTexture(mount,path);
    if (!diffuse)
    {
        throw std::runtime_error("Cannot load texture " + texture);
    }
    auto material = std::make_shared<Material>();
    material->SetDiffuseMap(diffuse);
    material->SetRepeatUV(true);
    material->SetDiffuseColor(Vector3(color[0],color[1],color[2]));
    material->SetSpecPower(shininess);
    return material;
}
} // namespace toy::kit
