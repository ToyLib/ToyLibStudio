#include "ShaderReflection.h"
#if TOY_REFLECT_ENABLED
#include "Utils/Log.h"
#include "Render/VK/VKShaderTypes.h"
#include "Render/VK/VKPushConstants.h"
#include <algorithm>
#include <cstddef>
#include <type_traits>
#include <cstdlib>
#include <filesystem>

namespace toy::reflection
{
using std::to_string;

static std::string Difference(const std::string& field, uint64_t shader, uint64_t host)
{
    return field + " shader=" + to_string(shader) + " host=" + to_string(host);
}

// 各ステージが実際に使う binding を共通レイアウトと照合する。
// 他のステージや別の描画でも共有できるよう、未使用の binding や余分な可視範囲は許容する。
std::string Validate(const Module& m, VkShaderStageFlagBits stage,
                     const std::vector<VKDescriptorSetLayoutDesc>& sets,
                     const std::vector<VKPushConstantDesc>& ranges, uint32_t localX)
{
    if (stage != m.stage)
    {
        return Difference("stage", m.stage, stage);
    }
    for (const auto& b : m.bindings)
    {
        const auto key = "set=" + to_string(b.set) + " binding=" + to_string(b.binding);
        const VKDescriptorBindingDesc* host = nullptr;
        for (const auto& set : sets)
        {
            if (set.set == b.set)
            {
                for (const auto& entry : set.bindings)
                {
                    if (entry.binding == b.binding)
                    {
                        host = &entry;
                    }
                }
            }
        }
        if (!host)
        {
            return key + " missing in host";
        }
        if (!b.count)
        {
            return key + " unsupported runtime descriptor array";
        }
        // 動的オフセットの有無はバインド時の違いなので、シェーダーから見える型に揃える。
        auto type = host->type;
        if (type == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC)
        {
            type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        }
        if (type == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC)
        {
            type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        }
        if (type != b.type)
        {
            return Difference(key+" type", b.type, host->type);
        }
        if (host->count < b.count)
        {
            return Difference(key+" count", b.count, host->count);
        }
        if (!(host->stages & stage))
        {
            return Difference(key+" stages", stage, host->stages);
        }
    }
    // 末尾のパディングやメンバー間の隙間を使用範囲に含めず、各メンバーの範囲を調べる。
    for (const auto& push : m.pushes)
    {
        for (const auto& c : push.children)
        {
            const uint64_t end = uint64_t(c.offset) + c.size;
            std::string available;
            bool covered = false;
            for (const auto& r : ranges)
            {
                if (!(r.stages & stage))
                {
                    continue;
                }
                available += " " + to_string(r.offset) + "+" + to_string(r.size);
                covered |= r.offset <= c.offset && end <= uint64_t(r.offset) + r.size;
            }
            if (!covered)
            {
                return "push " + c.name + " shader=" + to_string(c.offset) + "+" +
                       to_string(c.size) + " host=" + (available.empty() ? "none" : available);
            }
        }
    }
    if (stage == VK_SHADER_STAGE_COMPUTE_BIT)
    {
        const uint32_t expected[] = {localX, 1, 1};
        for (int i = 0; i < 3; ++i)
        {
            if (m.local[i] == UINT32_MAX)
            {
                return "unsupported specialized local size";
            }
            if (!m.local[i] || (localX && m.local[i] != expected[i]))
            {
                return Difference("local size axis " + to_string(i), m.local[i], expected[i]);
            }
        }
    }
    return {};
}

namespace
{
struct Field
{
    const char* name;
    uint32_t offset, size, stride{}, matrixStride{};
    bool row{};
};

template<class T>
std::string Compare(const Member& block, std::initializer_list<Field> fields, bool prefix = false)
{
    static_assert(std::is_standard_layout_v<T>);
    if (block.children.size() > fields.size() || (!prefix && block.children.size() != fields.size()))
    {
        return Difference("member count", block.children.size(), fields.size());
    }
    auto field = fields.begin();
    for (const auto& c : block.children)
    {
        std::string key = field->name;
        if (c.offset != field->offset)
        {
            return Difference(key+" offset", c.offset, field->offset);
        }
        if (c.size != field->size)
        {
            return Difference(key+" size", c.size, field->size);
        }
        if (uint64_t(c.offset)+c.size > sizeof(T))
        {
            return Difference(key+" range", c.offset+c.size, sizeof(T));
        }
        if (c.stride != field->stride)
        {
            return Difference(key+" array stride", c.stride, field->stride);
        }
        if (c.matrixStride != field->matrixStride)
        {
            return Difference(key+" matrix stride", c.matrixStride, field->matrixStride);
        }
        if (c.rowMajor != field->row)
        {
            return Difference(key+" row major", c.rowMajor, field->row);
        }
        ++field;
    }
    return {};
}

#define FIELD(x) {#x, offsetof(T,x), sizeof(T::x)}
#define MATRIX(x,r) {#x, offsetof(T,x), sizeof(T::x), 0, sizeof(float)*4, r}

std::string Scene(const Member& block, std::string_view file)
{
    using T = VKSceneUBO;
    const bool row = file == "Mesh.vert.spv" || file == "SkinnedMesh.vert.spv" ||
        file == "Sprite.vert.spv" || file == "Ocean.vert.spv" ||
        file == "PointCloud.vert.spv" || file == "Particle.vert.spv";
    // WeatherDome はライト数と後続のパディング 3 個を 1 つのベクトルとして宣言する。
    // C++ 側の 4 個の整数と同じ 16 バイトとして照合する。
    const bool packed = file == "WeatherDome.vert.spv";
    const Field lights{"pointLights", offsetof(T,pointLights), sizeof(T::pointLights), sizeof(VKPointLight)};
    auto error = packed ?
        Compare<T>(block, {MATRIX(viewProj,row), FIELD(cameraPos), FIELD(ambient), FIELD(dirDir),
            FIELD(dirDiffuse), FIELD(dirSpecular), FIELD(fogColor), FIELD(fogParams),
            {"numPointLights", offsetof(T,numPointLights), 4*sizeof(int)}, lights,
            MATRIX(shadowVP0,false), MATRIX(shadowVP1,false), FIELD(shadowParams)}, true) :
        Compare<T>(block, {MATRIX(viewProj,row), FIELD(cameraPos), FIELD(ambient), FIELD(dirDir),
            FIELD(dirDiffuse), FIELD(dirSpecular), FIELD(fogColor), FIELD(fogParams),
            FIELD(numPointLights), FIELD(_plPad0), FIELD(_plPad1), FIELD(_plPad2), lights,
            MATRIX(shadowVP0,false), MATRIX(shadowVP1,false), FIELD(shadowParams), FIELD(shadowFlags),
            {"spotDirectionInner", offsetof(T,spotDirectionInner), sizeof(T::spotDirectionInner), 16},
            MATRIX(spotVP0,false), MATRIX(spotVP1,false)}, true);
    if (!error.empty())
    {
        return error;
    }
    for (const auto& c : block.children)
    {
        if (c.offset == lights.offset)
        {
            using T = VKPointLight;
            return Compare<T>(c, {FIELD(position_radius), FIELD(color_intensity), FIELD(atten)});
        }
    }
    return {};
}

std::string Buffer(const Binding& b, std::string_view file)
{
    if (b.type == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER && b.binding == 0)
    {
        if (b.set == 0 && file.starts_with("Shadow_"))
        {
            using T = VKShadowSceneUBO;
            return Compare<T>(b.block, {MATRIX(lightVP,true)});
        }
        if (b.set == 0)
        {
            return Scene(b.block, file);
        }
        if (b.set == 1 && file.starts_with("WeatherDome."))
        {
            using T = VKSkyUBO;
            return Compare<T>(b.block, {MATRIX(world,false), FIELD(timeParams), FIELD(sunDir),
                FIELD(moonDir), FIELD(gradient), FIELD(cloud), FIELD(coverage),
                FIELD(visibility), FIELD(spaceParams)});
        }
        if (b.set == 1 && file.starts_with("WeatherScreen."))
        {
            using T = VKOverlayUBO;
            return Compare<T>(b.block, {FIELD(time), FIELD(resolution), FIELD(weather),
                FIELD(sunPos), FIELD(flare), FIELD(flareColor)});
        }
    }
    return {};
}

std::string Particle(const Module& m)
{
    for (const auto& b : m.bindings)
    {
        using T = VKParticleGPU;
        if (b.block.children.size() != 1)
        {
            return "particle buffer needs one array";
        }
        const auto& a = b.block.children.front();
        if (a.offset)
        {
            return Difference("particle offset", a.offset, 0);
        }
        if (a.stride != sizeof(T))
        {
            return Difference("particle stride", a.stride, sizeof(T));
        }
        auto error = Compare<T>(a, {{"posLife", offsetof(T,px), 4*sizeof(float)},
                                    {"velPad", offsetof(T,vx), 4*sizeof(float)}});
        if (!error.empty())
        {
            return error;
        }
    }
    using T = VKParticleUpdatePC;
    if (m.pushes.size() != 1)
    {
        return "missing particle push constants";
    }
    return Compare<T>(m.pushes.front(), {FIELD(deltaTime), FIELD(time), FIELD(lifeMax), FIELD(mode),
        FIELD(emitterPos), FIELD(misc0), FIELD(misc1), FIELD(fieldCenter), FIELD(fieldExtent), FIELD(wind)});
}
#undef FIELD
#undef MATRIX

// 正規化された 8 ビット属性は、頂点シェーダーが受け取る浮動小数点形式に揃えて比較する。
VkFormat ShaderFormat(VkFormat host)
{
    switch (host)
    {
        case VK_FORMAT_R8_UNORM: case VK_FORMAT_R8_SNORM: return VK_FORMAT_R32_SFLOAT;
        case VK_FORMAT_R8G8_UNORM: case VK_FORMAT_R8G8_SNORM: return VK_FORMAT_R32G32_SFLOAT;
        case VK_FORMAT_R8G8B8_UNORM: case VK_FORMAT_R8G8B8_SNORM: return VK_FORMAT_R32G32B32_SFLOAT;
        case VK_FORMAT_R8G8B8A8_UNORM: case VK_FORMAT_R8G8B8A8_SNORM: return VK_FORMAT_R32G32B32A32_SFLOAT;
        default: return host;
    }
}
}

std::string ValidateLayout(const Module& m, std::string_view file, Attributes attrs)
{
    for (const auto& a : m.inputs)
    {
        auto it = std::find_if(attrs.begin(), attrs.end(), [&](auto& v){ return v.location == a.location; });
        auto key = "location=" + to_string(a.location);
        if (it == attrs.end())
        {
            return key + " missing in host";
        }
        if (ShaderFormat(it->format) != a.format)
        {
            return Difference(key+" format", a.format, it->format);
        }
    }
    for (const auto& b : m.bindings)
    {
        if (auto error = Buffer(b, file); !error.empty())
        {
            return "set=" + to_string(b.set) + " binding=" + to_string(b.binding) + " " + error;
        }
    }
    if (file == "ParticleUpdate.comp.spv" && m.stage == VK_SHADER_STAGE_COMPUTE_BIT)
    {
        return Particle(m);
    }
    return {};
}

bool Check(const std::string& path, std::span<const uint8_t> bytes, VkShaderStageFlagBits stage,
           const std::vector<VKDescriptorSetLayoutDesc>& sets,
           const std::vector<VKPushConstantDesc>& ranges, uint32_t localX, Attributes attrs)
{
    Module m;
    std::string error;
    const auto source = std::filesystem::path(path);
    const auto file = source.filename().string();
    const auto relative = source.generic_string();
    const auto projectRoot = relative.rfind("ProjectShaders/");
    const auto label = projectRoot == std::string::npos ? file : relative.substr(projectRoot);
    if (Parse(bytes, m, error))
    {
        if (const char* flag = std::getenv("TOY_DUMP_SHADER_REFLECTION"); flag && std::string_view(flag) == "1")
        {
            std::fprintf(stderr, "[ShaderReflection] %s %s\n", label.c_str(), Dump(m).c_str());
        }
        error = Validate(m, stage, sets, ranges, localX);
        // グループ数を直接指定する作品用 Compute では、同名の組み込みシェーダーがあっても
        // エンジン固有の C++ 構造体との照合は行わない。
        const bool project = stage == VK_SHADER_STAGE_COMPUTE_BIT && !localX;
        if (error.empty() && !project)
        {
            error = ValidateLayout(m, file, attrs);
        }
    }
    if (error.empty())
    {
        return true;
    }
    const char* kind = stage == VK_SHADER_STAGE_VERTEX_BIT ? "vertex" :
                       stage == VK_SHADER_STAGE_FRAGMENT_BIT ? "fragment" : "compute";
    toy::LogError("[ShaderReflection] %s %s %s", label.c_str(), kind, error.c_str());
    return false;
}
}
#endif
