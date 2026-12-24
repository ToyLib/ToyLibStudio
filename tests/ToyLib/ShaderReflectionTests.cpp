#include "ShaderReflection.h"
#include "TestSupport.h"
#include "Render/VK/Pipeline/VKPipelinePresets.h"
using namespace toy;
using namespace toy::VKPipelinePresets;
#include <algorithm>
#include <filesystem>
#include <set>
#include <fstream>
#include <iostream>

using namespace toy::reflection;
static std::vector<uint8_t> Read(const std::string& path)
{
    std::ifstream file(path, std::ios::binary);
    if (!file)
    {
        throw std::runtime_error(path);
    }
    return {std::istreambuf_iterator<char>(file), {}};
}

// コンパイル済みシェーダーから読み取ったリソース配置が、描画側の想定を満たすか検証する。
int main(int argc, char** argv)
{
    CHECK(argc == 3);
    Module m;
    std::string error;
    auto bytes = Read("Stripped.spv");
    CHECK(Parse(bytes, m, error));
    CHECK(m.stage == VK_SHADER_STAGE_COMPUTE_BIT && m.local[0] == 64);
    CHECK(m.bindings.size() == 2 && m.bindings[0].block.children.at(0).stride == 32);
    CHECK(m.pushes.at(0).children.at(1).offset == 4 && m.pushes[0].children[1].name.empty());
    CHECK(Dump(m).find("binding=1") != std::string::npos);
    CHECK(!Parse({}, m, error) && !error.empty());
    CHECK(!Parse(std::span(bytes).first(bytes.size()-1), m, error));
    const std::string entry = "main";
    auto it = std::search(bytes.begin(), bytes.end(), entry.begin(), entry.end());
    CHECK(it != bytes.end());
    *it = 'x';
    CHECK(!Parse(bytes, m, error) && error.find("main") != std::string::npos);
    // 正の高さのシャドウ用 viewport で、両方のメッシュが光源側の面を描く。
    for (auto make : {MakeShadowMesh, MakeShadowSkinnedMesh})
    {
        const auto shadow = make(argv[1]);
        CHECK(shadow.fsPath.empty() && shadow.colorAttachmentCount == 0);
        CHECK(shadow.depthTest && shadow.depthWrite);
        CHECK(shadow.frontFace == VK_FRONT_FACE_CLOCKWISE);
        CHECK(shadow.cullMode == VK_CULL_MODE_BACK_BIT);
    }
    std::set<std::string> checked;
    for (auto make : {MakeSprite, MakeUnlitQuad, MakeUnlitWire, MakeSkyDome, MakeOcean, MakeMesh, MakeSkinnedMesh, MakeShadowMesh, MakeShadowSkinnedMesh, MakeWeatherOverlay, MakeWeatherOverlayAdd, MakeFade, MakeRenderSurface, MakePostEffect, MakePointCloud, MakeParticle})
    {
        auto d = make(argv[1]);
        checked.insert(d.vsPath);
        std::vector<VkVertexInputBindingDescription> bindings;
        std::vector<VkVertexInputAttributeDescription> attrs;
        VKPipeline::BuildVertexInput(d.layout, bindings, attrs);
        CHECK(Check(d.vsPath, Read(d.vsPath), VK_SHADER_STAGE_VERTEX_BIT, d.setLayouts, d.pushConstants, 0, attrs));
        CHECK(!d.colorAttachmentCount || !d.fsPath.empty());
        if (!d.fsPath.empty())
        {
            checked.insert(d.fsPath);
            CHECK(Check(d.fsPath, Read(d.fsPath), VK_SHADER_STAGE_FRAGMENT_BIT, d.setLayouts, d.pushConstants));
        }
    }
    CHECK(Parse(Read(MakeMesh(argv[1]).fsPath), m, error));
    auto& scene = m.bindings.at(0).block.children;
    auto mismatch = [&](const char* field) {
        CHECK(ValidateLayout(m, "MeshPhong.frag.spv", {}).find(field) != std::string::npos);
    };
    scene.at(12).stride++;
    mismatch("array stride");
    scene[0].matrixStride++;
    mismatch("matrix stride");
    scene[0].offset++;
    mismatch("offset");
    m = {};
    m.inputs.push_back({1, VK_FORMAT_R32G32B32A32_SFLOAT});
    VkVertexInputAttributeDescription a{0, 0, VK_FORMAT_R32G32B32A32_UINT, 0};
    CHECK(ValidateLayout(m, "", {&a,1}).find("location") != std::string::npos);
    a.location++;
    CHECK(ValidateLayout(m, "", {&a,1}).find("format") != std::string::npos);
    a.format = VK_FORMAT_R8G8B8A8_UNORM;
    CHECK(ValidateLayout(m, "", {&a,1}).empty());
    auto d = MakeParticleUpdateCompute(argv[1]);
    checked.insert(d.csPath);
    const std::filesystem::path spv(argv[1]);
    for (const auto& entry : std::filesystem::directory_iterator(spv.parent_path().parent_path() / "src"))
    {
        const auto ext = entry.path().extension();
        if (ext == ".vert" || ext == ".frag" || ext == ".comp")
        {
            CHECK(checked.contains((spv / entry.path().filename()).string()+".spv"));
        }
    }
    const auto compute = VK_SHADER_STAGE_COMPUTE_BIT;
    CHECK(Check(d.csPath, Read(d.csPath), compute, d.setLayouts, d.pushConstants, d.localSizeX));
    auto fixture = [&](std::string path, unsigned count, unsigned size) {
        VKDescriptorSetLayoutDesc set;
        for (unsigned i = 0; i < count; ++i)
        {
            set.bindings.push_back({i, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, compute});
        }
        CHECK(Check(argv[2]+path, Read(argv[2]+path), compute, {set}, {{compute,0,size}}, 64));
    };
    fixture("FirstLight/Galaxy.comp.spv", 4, 44);
    fixture("PointStep.comp.spv", 2, 8);
    auto projects = std::filesystem::path(argv[2]).parent_path().parent_path() / "ProjectShaders";
    if (std::filesystem::is_directory(projects))
    {
        for (const auto& entry : std::filesystem::recursive_directory_iterator(projects))
        {
            if (entry.path().extension() != ".spv")
            {
                continue;
            }
            if (!Parse(Read(entry.path().string()), m, error))
            {
                throw std::runtime_error(entry.path().string()+" "+error);
            }
            CHECK(m.stage == compute);
        }
    }
    CHECK(Parse(Read(d.csPath), m, error));
    auto expect = [&](const char* field) {
        CHECK(Validate(m, compute, d.setLayouts, d.pushConstants, d.localSizeX).find(field) != std::string::npos);
    };
    auto& b = m.bindings.at(0);
    b.count++;
    expect("count");
    b.count--;
    const auto saved = b.type;
    b.type = VK_DESCRIPTOR_TYPE_SAMPLER;
    expect("type");
    b.type = saved;
    m.local[0]++;
    expect("local");
    m.local[0]--;
    d.pushConstants[0].size--;
    expect("push");
    d.setLayouts[0].bindings[0].stages = 0;
    expect("stages");
    d.setLayouts.clear();
    expect("missing");
    bytes[0] = 0;
    CHECK(!Parse(bytes, m, error));
}
