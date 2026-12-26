#pragma once
#include "KitCore/DefinitionPaths.h"

#include "Utils/MathUtil.h"
#include "Environment/TerrainData.h"
#include "json.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <vector>

namespace toy::kit::gear {

// Studio の単一プリミティブ地形。元の BIN 内の位置と法線以外はそのまま残す。
class TerrainMesh
{
    using Json = nlohmann::json;
    using Path = std::filesystem::path;
    Json doc;
    std::string original;
    size_t bin{}, positions{}, normals{};
    std::vector<std::vector<unsigned>> neighbors;
    std::vector<float> initial;
    std::vector<std::vector<float>> history, redo;
    int positionId{};

    static void Require(bool ok)
    {
        if (!ok)
        {
            throw std::runtime_error("Unsupported or invalid terrain GLB");
        }
    }

    static std::string Read(const Path& path)
    {
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        file.exceptions(std::ios::failbit | std::ios::badbit);
        const auto size = file.tellg();
        Require(size >= 28 && size <= 256 * 1024 * 1024);
        std::string bytes(size, '\0');
        file.seekg(0);
        file.read(bytes.data(), size);
        return bytes;
    }

    template<class T> T Get(size_t offset) const
    {
        Require(offset <= original.size() - sizeof(T));
        T v;
        std::memcpy(&v, original.data() + offset, sizeof v);
        return v;
    }

    size_t Stream(int id, int type, size_t count, size_t width) const
    {
        const auto& a = doc.at("accessors").at(id);
        const auto& view = doc.at("bufferViews").at(a.at("bufferView").get<size_t>());
        Require(a.at("componentType") == type && a.at("count") == count &&
                a.at("type") == (width == 12 ? "VEC3" : "SCALAR") && !a.contains("sparse") &&
                view.at("buffer") == 0 && !view.contains("extensions") &&
                view.value("byteStride", width) == width);
        const size_t start = view.value("byteOffset", size_t{});
        const size_t length = view.at("byteLength").get<size_t>();
        const size_t offset = a.value("byteOffset", size_t{});
        // BIN、ビュー、アクセサの順に残りの長さを確かめ、範囲外のオフセットを減算に使わない。
        Require(start <= original.size() - bin && length <= original.size() - bin - start &&
                offset <= length && count * width <= length - offset);
        return start + offset;
    }

    // 位置と法線を元の BIN に直接書き戻せる構成か検証してから、頂点と三角形を取り出す。
    void Parse()
    {
        Require(Get<unsigned>(0) == 0x46546c67 && Get<unsigned>(4) == 2 &&
                Get<unsigned>(8) == original.size() && Get<unsigned>(16) == 0x4e4f534a);
        bin = 28ull + Get<unsigned>(12);
        Require(bin <= original.size() && Get<unsigned>(bin-4) == 0x004e4942 &&
                Get<unsigned>(bin-8) == original.size() - bin);
        doc = Json::parse(original.substr(20, bin-28));
        Require(doc.at("asset").at("version") == "2.0" &&
                (!doc.at("asset").contains("extras") || doc.at("asset").at("extras").is_object()));
        Require(doc.at("buffers").size() == 1 && !doc.at("buffers").at(0).contains("uri") &&
                doc.at("nodes").size() == 1 && doc.at("meshes").size() == 1 &&
                !doc.contains("animations") && !doc.contains("skins"));
        if (doc.contains("images"))
        {
            for (const auto& image : doc.at("images"))
            {
                Require(!image.contains("uri"));
            }
        }
        const auto& node = doc.at("nodes").at(0);
        Require(node.at("mesh") == 0 && !node.contains("matrix") && !node.contains("rotation") &&
                !node.contains("translation") && !node.contains("scale"));
        const auto& parts = doc.at("meshes").at(0).at("primitives");
        const auto& part = parts.at(0);
        const auto& attr = part.at("attributes");
        Require(parts.size() == 1 && part.value("mode", 4) == 4 && !part.contains("targets") &&
                !part.contains("extensions") && !attr.contains("TANGENT"));
        positionId = attr.at("POSITION").get<int>();
        const auto& accessors = doc.at("accessors");
        const size_t count = accessors.at(positionId).at("count").get<size_t>();
        Require(count >= 3 && count <= 100000);
        positions = Stream(positionId, 5126, count, 12);
        normals = Stream(attr.at("NORMAL").get<int>(), 5126, count, 12);
        const int id = part.at("indices").get<int>();
        const size_t n = accessors.at(id).at("count").get<size_t>();
        const int type = accessors.at(id).at("componentType").get<int>();
        Require(n && n <= 600000 && n%3 == 0 && (type == 5123 || type == 5125));
        const size_t width = type == 5123 ? 2 : 4;
        const size_t indices = Stream(id, type, n, width);
        Require(positions + count*12 <= normals || normals + count*12 <= positions);
        for (auto start : {positions, normals})
        {
            Require(indices + n*width <= start || start + count*12 <= indices);
        }
        for (size_t i = 0; i < count; ++i)
        {
            const size_t p = bin + positions + 12*i;
            Vector3 v(Get<float>(p), Get<float>(p+4), Get<float>(p+8));
            Require(std::abs(v.x) < 1e8f && std::abs(v.y) < 1e8f && std::abs(v.z) < 1e8f);
            vertices.push_back(v);
            initial.push_back(v.y);
            if (!i)
            {
                low = high = v;
            }
            low.x = std::min(low.x, v.x);
            low.z = std::min(low.z, v.z);
            high.x = std::max(high.x, v.x);
            high.z = std::max(high.z, v.z);
        }
        Require(high.x-low.x > .001f && high.z-low.z > .001f);

        for (size_t i = 0; i < n; ++i)
        {
            const auto p = bin + indices + i*width;
            unsigned index = width == 2 ? Get<uint16_t>(p) : Get<uint32_t>(p);
            Require(index < count);
            triangles.push_back(index);
        }
        Connect();
    }

    void Connect()
    {
        neighbors.resize(vertices.size());
        for (size_t i = 0; i < triangles.size(); i += 3)
        {
            for (unsigned j = 0; j < 3; ++j)
            {
                auto a = triangles[i+j], b = triangles[i+(j+1)%3];
                neighbors[a].push_back(b);
                neighbors[b].push_back(a);
            }
        }
        for (auto& row : neighbors)
        {
            // 共有辺は隣り合う三角形から二度登録される。平滑化で同じ頂点に二重の重みが付かないようにする。
            std::sort(row.begin(), row.end());
            row.erase(std::unique(row.begin(), row.end()), row.end());
        }
    }

    // 変形後の三角形から法線を再計算し、頂点範囲とチャンク長を更新した GLB を返す。
    std::string Encode() const
    {
        auto json = doc;
        json["asset"]["extras"]["toyTerrainEdit"] = 1;
        auto bytes = original.substr(bin);
        std::vector<Vector3> sums(vertices.size(), Vector3(0,0,0));
        for (size_t i = 0; i < triangles.size(); i += 3)
        {
            auto a = triangles[i], b = triangles[i+1], c = triangles[i+2];
            auto normal = Vector3::Cross(vertices[b]-vertices[a], vertices[c]-vertices[a]);
            for (auto index : {a,b,c})
            {
                sums[index] += normal;
            }
        }
        float bottom = vertices.front().y, top = bottom;
        for (size_t i = 0; i < vertices.size(); ++i)
        {
            float y = vertices[i].y;
            bottom = std::min(bottom, y);
            top = std::max(top, y);
            std::memcpy(bytes.data()+positions+i*12+4, &y, 4);
            auto normal = sums[i];
            if (normal.Length() <= 1e-8f)
            {
                continue;
            }
            normal.Normalize();
            const float xyz[] = {normal.x,normal.y,normal.z};
            std::memcpy(bytes.data()+normals+i*12, xyz, 12);
        }
        auto& a = json["accessors"][positionId];
        a["min"] = {low.x,bottom,low.z};
        a["max"] = {high.x,top,high.z};
        auto& normalAccessor = json["accessors"][json["meshes"][0]["primitives"][0]["attributes"]["NORMAL"].get<size_t>()];
        normalAccessor.erase("min");
        normalAccessor.erase("max");
        auto header = json.dump();
        while (header.size()%4)
        {
            header += ' ';
        }
        std::string output = original.substr(0,20) + header + original.substr(bin-8,8) + bytes;
        Require(output.size() <= UINT32_MAX); // GLB の全体長には JSON ヘッダーも含まれる
        const auto total = static_cast<uint32_t>(output.size());
        const auto length = static_cast<uint32_t>(header.size());
        std::memcpy(output.data()+8, &total, 4);
        std::memcpy(output.data()+12, &length, 4);
        return output;
    }

public:
    enum Tool { RaiseLower, Smooth, Flatten, Restore };
    std::vector<Vector3> vertices;
    std::vector<unsigned> triangles;
    Vector3 low, high;

    unsigned resolution{};
    explicit TerrainMesh(const TerrainData& grid)
    {
        grid.Validate();
        resolution = grid.resolution;
        low = Vector3(-grid.width*.5f,0,-grid.depth*.5f);
        high = Vector3(grid.width*.5f,0,grid.depth*.5f);
        initial = grid.heights;
        for (unsigned i = 0; i < initial.size(); ++i)
        {
            auto p = grid.Point(i);
            p.z = -p.z; // Canvas coordinates increase downwards.
            vertices.push_back(p);
        }
        triangles = grid.Indices();
        Connect();
    }

    std::vector<float> Heights() const
    {
        std::vector<float> values;
        values.reserve(vertices.size());
        for (const auto& v : vertices)
        {
            values.push_back(v.y);
        }
        return values;
    }

    explicit TerrainMesh(const Path& path) : original(Read(path)) { Parse(); }
    bool EditedCopy() const
    {
        if (resolution)
        {
            return false;
        }
        const auto& asset = doc.at("asset");
        return asset.contains("extras") && asset.at("extras").is_object() &&
               asset.at("extras").contains("toyTerrainEdit") && asset.at("extras").at("toyTerrainEdit") == 1;
    }

    void Save(const toy::kit::DefinitionPaths& paths, const Path& path, bool replace = false) const
    {
        paths.RequireTerrainDestination(path, true);
        namespace fs = std::filesystem;
        if (resolution)
        {
            throw std::logic_error("Grid terrain must be saved through TerrainDocument");
        }
        const auto data = Encode();
        fs::create_directories(path.parent_path());
        const Path staging = path.string() + ".saving";
        if (!fs::create_directory(staging))
        {
            throw std::runtime_error("Save already in progress");
        }
        const auto file = staging / "terrain.glb";
        std::error_code ec;
        try
        {
            std::ofstream out(file, std::ios::binary);
            out.exceptions(std::ios::badbit | std::ios::failbit);
            out.write(data.data(), data.size());
            out.close();
            if (replace)
            {
                if (!EditedCopy() || Read(path) != original)
                {
                    throw std::runtime_error("File changed externally. Use Save As.");
                }
                fs::rename(file, path);
            }
            else
            {
                fs::create_hard_link(file, path); // 既存ファイルには上書きしない
            }
        }
        catch (...)
        {
            fs::remove(file, ec);
            fs::remove(staging, ec);
            throw;
        }
        fs::remove(file, ec);
        fs::remove(staging, ec);
    }

    void BeginStroke()
    {
        if (history.size() == 32)
        {
            history.erase(history.begin());
        }
        redo.clear();
        history.push_back(Heights());
    }
    bool CanUndo() const { return !history.empty(); }
    void Undo()
    {
        if (!CanUndo())
        {
            return;
        }
        redo.push_back(Heights());
        for (size_t i = 0; i < vertices.size(); ++i)
        {
            vertices[i].y = history.back()[i];
        }
        history.pop_back();
    }
    bool CanRedo() const { return !redo.empty(); }
    void Redo()
    {
        if (!CanRedo())
        {
            return;
        }
        history.push_back(Heights());
        for (size_t i = 0; i < vertices.size(); ++i)
        {
            vertices[i].y = redo.back()[i];
        }
        redo.pop_back();
    }
    void Reset()
    {
        BeginStroke();
        for (size_t i = 0; i < vertices.size(); ++i)
        {
            vertices[i].y = initial[i];
        }
    }

    void Brush(Tool tool, float x, float z, float radius, float amount, float level, float falloff = 2)
    {
        const auto before = tool == Smooth ? Heights() : std::vector<float>{};
        for (size_t i = 0; i < vertices.size(); ++i)
        {
            auto& v = vertices[i];
            float dx = v.x-x, dz = v.z-z;
            float t = 1 - (dx*dx + dz*dz)/(radius*radius);
            if (t <= 0)
            {
                continue;
            }
            float target = level;
            if (tool == RaiseLower)
            {
                target = v.y + 1;
            }
            if (tool == Restore)
            {
                target = initial[i];
            }
            if (tool == Smooth)
            {
                if (neighbors[i].empty())
                {
                    continue;
                }
                target = 0;
                for (auto j : neighbors[i])
                {
                    target += before[j];
                }
                target /= neighbors[i].size();
            }
            v.y += (target-v.y)*amount*std::pow(t,falloff);
        }
    }
};
} // namespace toy::kit::gear
