#include "TestSupport.h"
#include "../../ToyLib/src/Render/RenderGraph.h"
#include "Render/ResolvedMeshMaterial.h"
#include "Asset/Material/Texture.h"
#include "Render/VK/VKComputeQueue.h"
#include "Render/VK/VKUploadBatch.h"
#include "Render/VK/VKSceneCaptureResources.h"
#include "Asset/AssetManager.h"
#include "Asset/Geometry/Mesh.h"
#include "Animation/AnimationPlayer.h"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstdio>
#include <filesystem>
#include "Environment/OceanHeightMap.h"
#include "Environment/GroundPlaneComponent.h"
#include "Render/IRenderOverlay.h"
#include "Render/LightingManager.h"
#include "Graphics/Light/SpotLightComponent.h"
#include "Engine/Core/Actor.h"
#include "../../ToyLib/src/Render/VK/Pipeline/VKPipelineResolver.h"
#include "Render/VK/Pipeline/VKPipelineLibrary.h"
#include <string_view>
#include <type_traits>
#include "../../ToyLib/src/Render/ShadowCamera.h"
#include "Render/VK/VKRenderer.h"
#include "../../ToyLib/src/Render/FrameQueueBuilder.h"
#include "../../ToyLib/src/Render/BucketTraversal.h"

namespace tests {

static void TestMeshMaterial()
{
    using namespace toy;
    const auto missing = ResolveMeshMaterial(nullptr);
    CHECK(!missing.map && !missing.useTexture && !missing.overrideEnabled);
    CHECK(missing.baseColor.x == 1 && missing.specPower == 64 && missing.opacity == 1);
    Material material;
    CHECK(!ResolveMeshMaterial(&material).useTexture);
    auto map = std::make_shared<Texture>();
    material.SetDiffuseMap(map);
    material.SetDiffuseColor(Vector3{0.25f, 0.5f, 1});
    CHECK(material.GetSpecularStrength() == 1.0f);
    material.SetSpecularStrength(0.0f);
    material.SetSpecPower(17);
    const auto owners = map.use_count();
    auto regular = ResolveMeshMaterial(&material);
    CHECK(regular.useTexture && regular.map == map.get());
    CHECK(regular.specularStrength == 0.0f);
    CHECK(regular.baseColor.x == 0.25f && regular.specPower == 17);
    material.SetUseTexture(false);
    CHECK(!ResolveMeshMaterial(&material).useTexture);
    material.SetUseTexture(true);
    material.SetOverrideColor(true, Vector3{1,0,0});
    MeshPayload mesh{};
    mesh.groundTileSize = 4;
    mesh.groundFog = false;
    const auto base = ResolveMeshMaterial(&material, &mesh);
    CHECK(base.overrideEnabled && !base.useTexture && base.overrideColor.x == 1 && base.groundParam == -4);
    mesh.overrideColor = true;
    mesh.overrideColorValue = Vector3{0,1,0};
    CHECK(ResolveMeshMaterial(&material, &mesh).overrideColor.y == 1);
    SkinnedMeshPayload skin{};
    skin.opacity = 0.5f;
    skin.toon = true;
    skin.overrideColor = true;
    skin.overrideColorValue = Vector3{0,0,1};
    const auto draw = ResolveMeshMaterial(&material, &skin);
    CHECK(draw.toon && draw.opacity == 0.5f && draw.overrideColor.z == 1 && !draw.useTexture);
    CHECK(ResolveMeshMaterial(nullptr, &skin).overrideEnabled);
    CHECK(ResolveMeshMaterial(&material).overrideColor.x == 1 && material.GetOverrideColor());
    CHECK(map.use_count() == owners);
}

static void TestCaptureSlots()
{
    toy::VKSceneCaptureResources capture;
    using Slot = toy::VKSceneCaptureResources::Slot;
    for (int count : {0, 1, 8, 9, 8})
    {
        capture.BeginFrame();
        CHECK(!capture.Active());
        for (int i = 0; i < count; ++i)
        {
            Slot slot(capture);
            CHECK(bool(slot) == (i < 8));
            { Slot nested(capture); CHECK(!nested); }
            CHECK(capture.Active() == bool(slot));
        }
        CHECK(!capture.Active() && !capture.Set(0));
    }
}

static void TestImageFences()
{
    toy::VKImageFences images;
    images.Reset(3);
    const auto a = reinterpret_cast<VkFence>(1);
    const auto b = reinterpret_cast<VkFence>(2);
    images.At(2) = a;
    images.At(0) = b;
    images.Forget(a);
    images.Forget(a); // Acquire timed out, same slot again.
    images.At(1) = a;
    CHECK(!images.At(2) && images.At(0) == b);
    images.Forget(b);
    CHECK(!images.At(0) && images.At(1) == a);
    images.Reset(2);
    CHECK(!images.At(0) && !images.At(1));
}

static void TestRetirementQueue()
{
    for (unsigned slots : {1u, 2u, 3u})
    {
        toy::VKRetirementQueue<std::unique_ptr<int>> queue;
        std::vector<uint64_t> fences(slots);
        std::vector<int> released;
        auto collect = [&] {
            queue.Collect([&](std::unique_ptr<int> item) {
                released.push_back(*item);
                if (*item == 99)
                {
                    queue.Retire(std::make_unique<int>(100));
                }
            });
        };
        for (unsigned i = 0; i < 9; ++i)
        {
            auto& serial = fences[i % slots];
            queue.Completed(serial);
            collect();
            queue.Completed(serial); // Acquire failed, waited on the same fence.
            collect();
            CHECK(released.size() == (i < slots ? 0 : i + 1 - slots));
            queue.BeginRecording();
            queue.Retire(std::make_unique<int>(i));
            serial = queue.Submitted(); // Present may fail after this point.
            collect(); // Timeout without a completion notification.
            CHECK(released.size() == (i < slots ? 0 : i + 1 - slots));
        }
        queue.Retire(std::make_unique<int>(9));
        queue.BeginRecording();
        queue.Retire(std::make_unique<int>(99));
        queue.DeviceIdle(); // Does not cover the unsubmitted recording.
        collect();
        CHECK(released.size() == 10);
        for (int i = 0; i < 10; ++i)
        {
            CHECK(released[i] == i);
        }
        queue.DiscardRecording();
        collect();
        CHECK(released.size() == 12 && released.back() == 100);
        queue.DeviceIdle();
        collect();
        CHECK(queue.Pending() == 0 && queue.Registered() == queue.Released());
        CHECK(queue.Peak() == slots + 2);

        queue.BeginRecording();
        queue.Retire(std::make_unique<int>(101));
        queue.DiscardRecording(); // Submit failed. The next serial must still be 10.
        queue.BeginRecording();
        CHECK(queue.Submitted() == 10);
        queue.Retire(std::make_unique<int>(102));
        collect();
        CHECK(released.back() == 101);
        queue.DrainForShutdown([&](auto item) { released.push_back(*item); });
        queue.DrainForShutdown([](auto) { CHECK(false); });
        CHECK(released.back() == 102 && queue.Registered() == queue.Released());
    }
}

static void TestOceanHeightMap()
{
    toy::OceanHeightMap map;
    std::vector<toy::Rgba8> pixels;
    CHECK(!toy::OceanHeightMap::Rasterize({}, map, pixels));
    const toy::Polygon triangles[] = {
        {Vector3{10, -2, 20}, Vector3{14, 2, 20}, Vector3{10, -2, 24}},
        {Vector3{10, -2, 20}, Vector3{10, -2, 24}, Vector3{14, -2, 20}}
    };
    CHECK(toy::OceanHeightMap::Rasterize(triangles, map, pixels));
    CHECK(map.origin.x == 10 && map.origin.y == 20 && map.extent.x == 4);
    CHECK(map.minHeight == -2 && map.heightRange == 4);
    const auto p = pixels[map.Resolution / 2];
    CHECK(p[2] == 255 && pixels.back()[2] == 0);
    CHECK(std::abs((p[0]*256 + p[1])/65535.f - (.5f + .5f/map.Resolution)) < .00002f);
}

static void TestGroundPlane()
{
    toy::GroundPlanePlacement plane;
    const Vector3 owner(3, 4, 5);
    const Vector3 camera(-10, 50, 20);
    CHECK(plane.followCamera);
    CHECK(plane.WorldMatrix(camera, owner).GetTranslation().y == 0);
    plane.height = -2;
    plane.size = 80;
    const auto world = plane.WorldMatrix(camera, owner);
    const auto center = world.GetTranslation();
    CHECK(center.x == -10 && center.y == -2 && center.z == 20);
    CHECK(world.GetScale().x == 80 && world.GetScale().z == 80);
    CHECK(plane.WorldMatrix(Vector3(1, 90, 2), owner).GetTranslation().y == -2);

    plane.followCamera = false;
    for (const auto& eye : {camera, Vector3::Zero})
    {
        const auto fixed = plane.WorldMatrix(eye, owner).GetTranslation();
        CHECK(fixed.x == 3 && fixed.y == 2 && fixed.z == 5);
    }

    toy::MeshPayload payload{};
    CHECK(payload.GroundShaderParam() == 0);
    payload.groundTileSize = 8;
    CHECK(payload.GroundShaderParam() == 8);
    payload.groundFog = false;
    CHECK(payload.GroundShaderParam() == -8);
}

static void TestRendererSettings()
{
    toy::VKRenderer renderer;
    static_assert(std::is_same_v<decltype(renderer.IsShadowEnabled()), bool>);
    static_assert(std::is_same_v<decltype(renderer.IsVSyncEnabled()), bool>);
    for (bool enabled : {false, true})
    {
        renderer.SetShadowEnabled(enabled);
        CHECK(renderer.IsShadowEnabled() == enabled);
        // GPU 初期化なしで基底の設定値だけを確認する。
        renderer.IRenderer::SetVSync(enabled);
        CHECK(renderer.IsVSyncEnabled() == enabled);
    }

    const Vector3 point[] = {Vector3(0, 0, 0)};
    CHECK(renderer.UploadPolyline({}, false) == nullptr);
    CHECK(renderer.UploadPolyline(point, true) == nullptr);
}

static void TestVKPipelineResolver()
{
    using namespace toy;
    RenderItem item;
    auto expect = [&](std::string_view name, RenderPass pass = RenderPass::World) {
        const char* selected = VKPipelineResolver::SelectName(item, pass);
        CHECK(selected && name == selected);
    };

    item.type = RenderItemType::Ocean;
    expect("Ocean");
    CHECK(!VKPipelineResolver::SelectName(item, RenderPass::Shadow));
    item.type = RenderItemType::Sprite;
    item.blend = BlendMode::Alpha;
    expect("Sprite", RenderPass::UI);
    item.blend = BlendMode::Additive;
    expect("Sprite_Add", RenderPass::UI);
    CHECK(!VKPipelineResolver::SelectName(item, RenderPass::Shadow));
    item.blend = BlendMode::Opaque;
    item.type = RenderItemType::Mesh;
    expect("Mesh");
    item.frontFace = FrontFace::CW;
    expect("Mesh_CW");
    item.cull = CullMode::None;
    expect("Mesh_NoCull");
    item.cull = CullMode::Back;
    expect("ShadowMesh", RenderPass::Shadow);

    item.type = RenderItemType::SkinnedMesh;
    item.blend = BlendMode::Alpha;
    expect("SkinnedMesh_Alpha_CW");
    item.frontFace = FrontFace::CCW;
    expect("SkinnedMesh_Alpha");
    item.frontFace = FrontFace::CW;
    item.blend = BlendMode::Additive;
    expect("SkinnedMesh_CW");
    item.depthWrite = false;
    expect("SkinnedMesh_Add");
    expect("ShadowSkinned", RenderPass::Shadow);
    const VKPipelineLibrary empty;
    const auto missing = VKPipelineResolver::Resolve(empty, item, RenderPass::World);
    CHECK(!missing.name && !missing.pipe);

    item.type = RenderItemType::UnlitMesh;
    expect("UnlitMesh_CullBack");
    item.depthWrite = true;
    expect("UnlitMesh_CullBack_DepthWrite");
    item.cull = CullMode::None;
    expect("UnlitMesh_DepthWrite");
    item.depthWrite = false;
    expect("UnlitQuad");
    item.type = RenderItemType::UnlitQuad;
    expect("UnlitQuad_Add");
    item.blend = BlendMode::Opaque;
    item.depthWrite = true;
    expect("UnlitQuad_Mask");
    item.depthWrite = false;
    item.blend = BlendMode::Additive;
    item.type = RenderItemType::PointCloud;
    expect("PointCloud");
    item.type = RenderItemType::Particle;
    expect("Particle");
    item.blend = BlendMode::Alpha;
    expect("Particle_Alpha");
    item.type = RenderItemType::Debug;
    expect("UnlitWire_NoDepthWrite");
    item.type = RenderItemType::Overlay;
    expect("WeatherOverlay");
    item.type = RenderItemType::Surface;
    expect("RenderSurface");
    item.type = RenderItemType::SkyDome;
    expect("SkyDome");
}

static void TestShadowCamera()
{
    using namespace toy;
    const Vector3 position(1.25f, -1.75f, 0.0f);
    const Vector3 forward(0, 0, 1);
    ShadowCamera camera{16, 8, 4, 36, 50};

    // ライトとカメラが +Z を向くと、ビューは平行移動だけになる。
    const auto raw = camera.Build(position, forward, forward);
    CHECK(raw[0].mat[3][0] == -1.25f / 8);
    CHECK(raw[0].mat[3][1] == 1.75f / 4);
    CHECK(raw[0].mat[3][2] == (50.0f - 30.0f - 4.0f) / 32);
    CHECK(raw[1].mat[0][0] == raw[0].mat[0][0] / 4);
    CHECK(raw[1].mat[1][1] == raw[0].mat[1][1] / 4);
    CHECK(raw[1].mat[3][2] == raw[0].mat[3][2]);

    // X は 1、Y は 0.5 単位で負の方向へ丸め、遠方にも同じビューを使う。
    camera.snapWidth = 16;
    camera.snapHeight = 16;
    const auto snapped = camera.Build(position, forward, forward);
    CHECK(snapped[0].mat[3][0] == -2.0f / 8);
    CHECK(snapped[0].mat[3][1] == 1.5f / 4);
    CHECK(snapped[1].mat[3][0] == -2.0f / 32);
    CHECK(snapped[1].mat[3][1] == 1.5f / 16);
    CHECK(snapped[0].mat[3][2] == raw[0].mat[3][2]);
}

// 共通の描画パスは種類別の処理を決めず、アイテムをそのままレンダラーに渡す。
static void TestBucketDrawItems()
{
    using namespace toy;
    struct Probe : VKRenderer
    {
        using IRenderer::DrawBucket_World;
        using IRenderer::DrawBucket_Shadow;
        using IRenderer::mFrameQueue;
        int calls = 0;
        void DrawItem(const RenderItem& item, RenderPass pass, int cascade) override
        {
            if (calls == 0)
            {
                CHECK(item.type == RenderItemType::PointCloud);
                CHECK(pass == RenderPass::World && cascade == -1);
            }
            else
            {
                CHECK(item.type == RenderItemType::Mesh);
                CHECK(pass == RenderPass::Shadow && cascade == 1);
            }
            ++calls;
        }
    } renderer;

    auto& queue = renderer.mFrameQueue.queue;
    RenderItem item;
    item.type = RenderItemType::PointCloud;
    renderer.DrawBucket_World({queue.Push(item)});
    item.type = RenderItemType::Mesh;
    renderer.DrawBucket_Shadow({queue.Push(item)}, 1);
    CHECK(renderer.calls == 2);
}

// GPU の初期化なしで、キャプチャ中の状態と連続キャプチャ後の復元を検証する。
static void TestSceneCaptureScope()
{
    using namespace toy;
    struct TestRenderer : VKRenderer
    {
        using IRenderer::SceneCaptureScope;
        using IRenderer::BuildFrameQueue;
        using IRenderer::DrawCaptureItems;
        Matrix4 GetLightSpaceMatrix(int) const override { return Matrix4::Identity; }
        void UpdateShadowLightMatrices() override { throw std::runtime_error("capture updated shadows"); }
        void DrawItem(const RenderItem&, RenderPass pass, int cascade) override
        {
            CHECK(pass == RenderPass::World && cascade == -1);
            AddDrawCall();
        }
        using IRenderer::mFrameQueue;
        using IRenderer::mIsDrawingCapture;
    } renderer;

    renderer.SetProjectionMatrix(Matrix4::Identity);
    renderer.SetViewMatrix(Matrix4::CreateTranslation(Vector3(2, 0, 0)));
    auto& frame = renderer.mFrameQueue;
    frame.buckets.sky.push_back(frame.queue.Push(RenderItem{}));
    const auto* original = frame.queue.Items().data();

    SceneCaptureRequest request;
    request.view = Matrix4::CreateTranslation(Vector3(5, 0, 0));
    request.proj = Matrix4::CreateScale(3.0f);
    auto capture = [&] {
        TestRenderer::SceneCaptureScope scope(renderer, request);
        CHECK(renderer.mIsDrawingCapture);
        CHECK(renderer.GetViewMatrix().GetTranslation().x == 5.0f);
        CHECK(renderer.GetCameraPosition().x == -5.0f);
        CHECK(renderer.GetProjectionMatrix().mat[0][0] == 3.0f);
        renderer.BuildFrameQueue();
        CHECK(frame.queue.Items().empty() && frame.buckets.sky.empty());
        RenderItem item;
        item.type = RenderItemType::Mesh;
        frame.buckets.worldOpaque.push_back(frame.queue.Push(item));
        renderer.DrawCaptureItems(request);
    };

    capture();
    capture();
    renderer.AddDrawCall();
    CHECK(!renderer.mIsDrawingCapture);
    CHECK(renderer.GetRenderStats().captureCount == 2);
    CHECK(renderer.GetViewMatrix().GetTranslation().x == 2.0f);
    CHECK(renderer.GetCameraPosition().x == -2.0f);
    CHECK(renderer.GetProjectionMatrix().mat[0][0] == 1.0f);
    CHECK(frame.queue.Items().data() == original);
    CHECK(frame.buckets.sky == std::vector<uint32_t>{0});
    CHECK(renderer.GetRTTDrawCallCount() == 2 && renderer.GetDrawCallCount() == 1);
}

static void TestFrameQueueBuilder()
{
    using namespace toy;
    FrameQueue frame;
    FrameQueueBuilder builder{frame, [](const PipelineHandle& pipeline) -> uint64_t {
        return pipeline.ptrVKPipeline ? 1 : 2;
    }};
    auto submit = [&](RenderItem item) {
        const auto index = frame.queue.Push(item);
        builder.Classify(index);
        return index;
    };

    RenderItem item;
    item.type = RenderItemType::Mesh;
    item.drawOrder = 9;
    const auto last = submit(item);
    item.drawOrder = 1;
    const auto first = submit(item);
    const auto second = submit(item);
    item.blend = BlendMode::Alpha;
    const auto transparent = submit(item);
    item.layer = VisualLayer::Effect3D;
    item.type = RenderItemType::Debug;
    const auto pre = submit(item);
    item.type = RenderItemType::Particle;
    const auto overlay = submit(item);
    item.pass = RenderPass::UI;
    const auto ui = submit(item);
    item.type = RenderItemType::Sprite;
    item.layer = VisualLayer::Background2D;
    item.drawOrder = 10;
    const auto foreground = submit(item);
    item.drawOrder = 0;
    const auto base = submit(item);
    item.blend = BlendMode::Additive;
    const auto glow = submit(item);

    item = {};
    item.pass = RenderPass::Shadow;
    item.type = RenderItemType::Mesh;
    const auto shadow = submit(item);
    item.pipeline.ptrVKPipeline = &frame;
    const auto priority = submit(item);
    builder.Sort();

    const auto& buckets = frame.buckets;
    CHECK(buckets.worldOpaque == std::vector<uint32_t>({first, second, last}));
    CHECK(buckets.worldTransparent == std::vector<uint32_t>{transparent});
    CHECK(buckets.effectPre == std::vector<uint32_t>{pre});
    CHECK(buckets.effectOverlay == std::vector<uint32_t>{overlay});
    CHECK(buckets.background2D == std::vector<uint32_t>({base, glow, foreground}));
    CHECK(buckets.ui == std::vector<uint32_t>{ui});
    for (const auto& cascade : buckets.shadowCaster)
    {
        CHECK(cascade == std::vector<uint32_t>({priority, shadow}));
    }

    frame.Clear();
    int pipelines[2] {};
    item = {};
    item.type = RenderItemType::Mesh;
    item.pipeline.backend = PipelineBackend::VK;
    item.pipeline.ptrVKPipeline = &pipelines[1];
    const auto high = submit(item);
    item.pipeline.ptrVKPipeline = &pipelines[0];
    const auto low = submit(item);
    const auto same = submit(item);
    item.depthWrite = false;
    const auto outline = submit(item);
    item.depthWrite = true;
    const auto afterOutline = submit(item);
    item.drawOrder += 1;
    const auto later = submit(item);
    builder.Sort();
    CHECK(buckets.worldOpaque == std::vector<uint32_t>({low, same, high, outline, afterOutline, later}));

    std::array<Matrix4, kShadowCascadeCountMax> lights;
    lights.fill(Matrix4::Identity);
    builder.Build({}, Matrix4::Identity, lights);
    CHECK(frame.queue.Items().empty() && buckets.worldOpaque.empty());
    CHECK(buckets.background2D.empty());
    for (const auto& cascade : buckets.shadowCaster)
    {
        CHECK(cascade.empty());
    }
}

static void TestRenderGraph()
{
    using namespace toy;
    using namespace toy::render;
    RenderGraph graph;
    SceneCaptureRequest requests[2];
    auto events = [&]() {
        std::string result;
        for (auto id : graph.Order())
        {
            auto pass = graph.Get(id).pass;
            if (pass != Pass::Queue)
            {
                result += "C-HRBSWAPUFOE"[static_cast<int>(pass)];
            }
        }
        return result;
    };
    CHECK(graph.Build({}, true, true, {}, false));
    CHECK(events() == "HRBSWAUFE");
    CHECK(!graph.Has(Image::Scene) && !graph.Has(Image::Mid));
    CHECK(graph.Get(graph.Order().front()).pass == Pass::Queue);
    CHECK(graph.Build(requests, false, true, {{}, {PostEffectType::Sepia}}, true));
    CHECK(events() == "CCRBSWAPUFOE");
    CHECK(graph.Dump().find("Overlay[0] Screen[0]=preserve end:present") != std::string::npos);
    CHECK(graph.Dump().find("Post[1] begin Scene[0]=sample Screen[0]=clear") != std::string::npos);
    CHECK(graph.Build(requests, true, false, {{PostEffectType::CRT}, {PostEffectType::Sepia}}, false));
    CHECK(events() == "CCHRBWAPPUFE");
    std::vector<render::Image> opened, closed;
    for (auto id : graph.Order())
    {
        const auto& node = graph.Get(id);
        if (node.begin != Image::Invalid)
        {
            opened.push_back(node.begin);
        }
        if (node.end != Image::Invalid)
        {
            closed.push_back(node.end);
        }
    }
    CHECK((opened == std::vector<Image>{Image::Scene, Image::Mid, Image::Screen}));
    CHECK(opened == closed);
    auto dump = graph.Dump();
    CHECK(dump.find("Capture[0] -> Capture[1] Capture[0]") != std::string::npos);
    CHECK(dump.find("Capture[0] -> Shadow[0] Shadow[1]") != std::string::npos);
    CHECK(dump.find("Post[0] -> Post[1] Mid[0]") != std::string::npos);
    graph.Reset();
    auto a = graph.Add(Pass::Queue);
    auto b = graph.Add(Pass::Restore);
    graph.After(a, b);
    CHECK(graph.Compile());
    CHECK(graph.Order().front() == b);
    graph.After(b, a);
    CHECK(!graph.Compile());
    CHECK(graph.Error().find("cycle") != std::string::npos);
    graph.Reset();
    auto screen = graph.Register(Image::Screen);
    graph.Add(Pass::UI);
    graph.UseImage(screen, Access::Preserve);
    CHECK(!graph.Compile());
    CHECK(graph.Error() == "UI[0] Screen[0] undefined read");
    graph.Reset();
    screen = graph.Register(Image::Screen);
    graph.Add(Pass::World);
    graph.UseImage(screen, Access::Clear);
    graph.Add(Pass::Present);
    graph.UseImage(screen, Access::Present);
    graph.Add(Pass::UI);
    graph.UseImage(screen, Access::Clear);
    CHECK(!graph.Compile());
    CHECK(graph.Error().find("after present") != std::string::npos);
    graph.Reset();
    graph.Add(Pass::Post);
    graph.UseImage(graph.Register(Image::Scene), Access::Clear);
    graph.UseImage(0, Access::Sample);
    CHECK(!graph.Compile());
    CHECK(graph.Error().find("conflicting") != std::string::npos);
}

struct MockGpuProfiler final : toy::GpuProfiler
{
    toy::GpuSample sample;
    unsigned writes{};
    void Stamp(unsigned query) override { CHECK(query == writes++); }
};

static void TestUploadBatch()
{
    using Batch = toy::VKUploadBatch;
    std::array<std::byte, 16> memory{};
    Batch batch(memory);
    auto image = reinterpret_cast<VkImage>(uintptr_t(1));
    auto buffer = reinterpret_cast<VkBuffer>(uintptr_t(2));
    unsigned char pixel[4] = {17, 2, 3, 4};
    CHECK(!batch.AddImage(1, pixel, image, UINT32_MAX, UINT32_MAX));
    CHECK(!batch.AddImage(1, pixel, image, 0, 1));
    CHECK(batch.AddImage(1, pixel, image, 1, 1));
    pixel[0] = 8;
    CHECK(memory[0] == std::byte{17});
    CHECK(batch.Cancel(1));
    CHECK(batch.AddImage(2, pixel, image, 1, 1));
    CHECK(!batch.Cancel(1));
    std::array<std::byte, 12> bytes{};
    auto add = [&](VkDeviceSize offset) {
        return batch.AddBuffer(3, bytes, buffer, 16, offset,
            VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT, VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT);
    };
    CHECK(!add(2) && !add(8) && !add(UINT64_MAX));
    CHECK(add(4));
    CHECK(batch.Copies()[1].offset == 4 && !batch.Fits(4));
    batch.Completed(1); // skipped acquisition leaves the pending copies intact
    CHECK(batch.Copies().size() == 2);
    batch.Recorded();
    CHECK(!batch.Cancel(2));
    batch.Submitted(3);
    batch.Completed(2);
    CHECK(batch.Status() == Batch::State::Submitted);
    batch.Completed(3);
    CHECK(batch.Fits(16) && batch.Copies().empty());
    CHECK(batch.AddImage(4, pixel, image, 1, 1));
    batch.Recorded();
    batch.DiscardRecording();
    CHECK(batch.Status() == Batch::State::Free);
}

static void TestGpuProfile()
{
    using namespace toy;
    MockGpuProfiler timer;
    timer.SetMode(GpuProfileMode::Passes);
    CHECK(timer.Profile().mode == GpuProfileMode::Off);
    timer.Configure(GpuProfileMode::Frame);
    timer.SetMode(GpuProfileMode::Passes);
    CHECK(timer.Profile().mode == GpuProfileMode::Frame);
    timer.Miss();
    CHECK(timer.Profile().missed == 1);
    timer.SetMode(GpuProfileMode::Off);
    CHECK(timer.Profile().missed == 0);
    timer.Configure(GpuProfileMode::Passes);
    timer.Start(timer.sample);
    CHECK(!timer.BeginPass("Off"));
    timer.Finish();
    CHECK(timer.writes == 0);
    timer.SetMode(GpuProfileMode::Passes);
    timer.Advance();
    timer.Start(timer.sample);
    for (unsigned i = 0; i < 40; ++i)
    {
        if (timer.BeginPass("Capture", i))
        {
            timer.EndPass();
        }
    }
    timer.Finish();
    CHECK(timer.writes == GpuSample::MaxQueries && timer.sample.omitted == 8);
    GpuProfiler::Ticks ticks{};
    ticks[0] = 254;
    ticks.back() = 2;
    timer.Publish(timer.sample, ticks, 8, 1e6);
    CHECK(timer.Profile().latest.ms == 4);
    auto old = timer.sample;
    timer.Advance();
    timer.sample.frame++;
    // A backwards pass or frame timestamp must not overwrite the previous result.
    ticks.fill(10);
    ticks[2] = 9;
    timer.Publish(timer.sample, ticks, 64, 1);
    CHECK(timer.Profile().latest.frame == 1 && timer.Profile().missed == 1);
    ticks[2] = 10;
    ticks.back() = 9;
    timer.Publish(timer.sample, ticks, 64, 1);
    CHECK(timer.Profile().latest.frame == 1 && timer.Profile().missed == 2);
    ticks.back() = 12;
    timer.Publish(timer.sample, ticks, 64, 1);
    timer.Publish(old, ticks, 8, 1);
    CHECK(timer.Profile().latest.frame == 2);
    timer.SetMode(GpuProfileMode::Off);
    timer.SetMode(GpuProfileMode::Frame);
    timer.Publish(old, ticks, 8, 1);
    CHECK(!timer.Profile().latest.frame);
    timer.writes = 0;
    timer.Start(timer.sample);
    CHECK(!timer.BeginPass("World"));
    timer.Finish();
    CHECK(timer.writes == 2);
}

static void TestFinalOverlay()
{
    using namespace toy;
    struct Renderer : IRenderer
    {
        bool ready = true;
        std::string events;
        void QueueCapture(bool valid = true) { mSceneCaptureQueue.emplace_back().drawWorld = valid; }
        bool AcceptCapture(const SceneCaptureRequest& req, size_t slot) const override
        {
            return req.drawWorld && slot < VKSceneCaptureResources::Capacity;
        }
        PipelineHandle GetPipelineHandle(const std::string&) override { return {}; }
        MockGpuProfiler* EnableTimer()
        {
            auto timer = std::make_unique<MockGpuProfiler>();
            auto* result = timer.get();
            mProfiler = std::move(timer);
            result->Configure(GpuProfileMode::Passes);
            SetGpuProfileMode(GpuProfileMode::Passes);
            return result;
        }
        bool BeginFrame() override
        {
            if (ready && mProfiler)
            {
                auto& timer = static_cast<MockGpuProfiler&>(*mProfiler);
                timer.writes = 0;
                timer.Advance();
                timer.Start(timer.sample);
            }
            return ready;
        }
        void DrawToRenderTarget(const SceneCaptureRequest&) override { events += 'C'; }
        void DrawShadowPass() override { events += 'H'; }
        void RestoreAfterShadowPass() override { events += 'R'; }
        void DrawBackgroundPass() override { events += 'B'; }
        void DrawSkyPass() override { events += 'S'; }
        void DrawWorldPass() override { events += 'W'; }
        void DrawOverlayScreenPass() override { events += 'A'; }
        void DrawPostEffectPass(const PostEffectStage&, render::Image, render::Image) override { events += 'P'; }
        void DrawUIPass() override { events += 'U'; }
        void DrawFadePass() override { events += 'F'; }
        void EndFrame() override { events += 'E'; }
    } renderer;
    struct Overlay : IRenderOverlay
    {
        explicit Overlay(std::string& events) : log(events) {}
        std::string& log;
        void Submit() override { log += 'O'; }
    } overlay(renderer.events);

    renderer.Draw();
    CHECK(renderer.events == "HRBSWAUFE");
    renderer.events.clear();
    renderer.QueueCapture();
    renderer.Draw(&overlay);
    CHECK(renderer.events == "CHRBSWAUFOE");
    renderer.events.clear();
    renderer.ready = false;
    renderer.QueueCapture();
    renderer.Draw(&overlay);
    CHECK(renderer.events.empty());
    renderer.ready = true;
    renderer.Draw(&overlay);
    CHECK(renderer.events == "HRBSWAUFOE");
    renderer.events.clear();
    renderer.SetShadowEnabled(false);
    renderer.SetPostEffect({{}, {PostEffectType::Sepia}});
    renderer.QueueCapture();
    renderer.QueueCapture();
    renderer.Draw(&overlay);
    CHECK(renderer.events == "CCRBSWAPUFOE");

    renderer.events.clear();
    renderer.QueueCapture(false);
    for (int i = 0; i < 9; ++i)
    {
        renderer.QueueCapture();
    }
    renderer.Draw();
    CHECK(renderer.events == "CCCCCCCCRBSWAPUFE");
    renderer.events.clear();
    renderer.Draw();
    CHECK(renderer.events == "RBSWAPUFE");

    renderer.events.clear();
    renderer.SetPostEffect({{PostEffectType::CRT}, {PostEffectType::Sepia}});
    renderer.Draw(&overlay);
    CHECK(renderer.events == "RBSWAPPUFOE");

    auto* timer = renderer.EnableTimer();
    renderer.events.clear();
    renderer.ready = false;
    renderer.Draw(&overlay);
    CHECK(timer->writes == 0);
    renderer.ready = true;
    renderer.QueueCapture();
    renderer.QueueCapture();
    renderer.Draw(&overlay);
    CHECK(renderer.events == "CCRBSWAPPUFOE");
    CHECK(timer->sample.count == 11 && timer->writes == 24);
    CHECK(timer->sample.passes[1].index == 1);
    CHECK(timer->sample.passes[7].index == 1);
    CHECK(std::string_view(timer->sample.passes[10].name) == "Overlay");
    timer->Configure(GpuProfileMode::Passes, true);
    renderer.SetGpuProfileMode(GpuProfileMode::Passes);
    renderer.Draw(&overlay);
    CHECK(timer->sample.count == 3 && timer->writes == 8);
    CHECK(std::string_view(timer->sample.passes[2].name) == "Post + UI");
    renderer.SetGpuProfileMode(GpuProfileMode::Off);

    if (std::getenv("TOY_BENCH_DRAW"))
    {
        renderer.SetShadowEnabled(true);
        renderer.SetPostEffect({});
        auto run = [&] {
            renderer.events.clear();
            renderer.QueueCapture();
            renderer.QueueCapture();
            renderer.Draw(&overlay);
        };
        for (int i = 0; i < 100; ++i)
        {
            run();
        }
        for (int trial = 0; trial < 5; ++trial)
        {
            const auto start = std::chrono::steady_clock::now();
            for (int i = 0; i < 10000; ++i)
            {
                run();
            }
            const auto elapsed = std::chrono::steady_clock::now() - start;
            std::fprintf(stderr, "mock draw %.1f ns\n",
                         std::chrono::duration<double, std::nano>(elapsed).count() / 10000);
        }
    }
}

// Wizard のスキン付き本体と固定パーツ 5 個を同じ姿勢パレットで描けることを確認する。
static void TestRigidAttachments()
{
    toy::AssetManager assets;
    const auto root = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
    assets.Mount(toy::Mount::ToyKit, root / "ToyKit/Assets");
    auto mesh = assets.GetMesh(toy::Mount::ToyKit, "Models/RPGCharacters/Wizard.gltf");
    CHECK(mesh);
    std::vector<Matrix4> bind;
    mesh->ComputeBindPose(bind);
    CHECK(bind.size() == mesh->BoneIndices().size() + 5);
    CHECK(mesh->SkinParts().size() == 6);
    // Wizard.gltf の移行前の基準値。行ベクトル規約で X/Y/Z 軸と原点を記録。
    struct Attachment
    {
        const char* name;
        const char* parent;
        unsigned meshIndex;
        Vector3 local[4];
        Vector3 world[4];
    };
    const Attachment attachments[] = {
        {"Face", "Head", 1,
         {Vector3(1.000000f, 0.0f, 0.000550f), Vector3(0.0f, 1.000000f, 0.0f),
          Vector3(-0.000550f, 0.0f, 1.000000f), Vector3(0.000611f, 0.406938f, 0.050233f)},
         {Vector3(1.000000f, 0.0f, 0.0f), Vector3(0.0f, 0.993699f, -0.112086f),
          Vector3(0.0f, 0.112086f, 0.993698f), Vector3(0.0f, 2.509579f, -0.076622f)}},
        {"ShoulderPad.L", "UpperArm.L", 2,
         {Vector3(0.037773f, 0.653908f, 0.002358f), Vector3(0.040811f, 0.0f, -0.653730f),
          Vector3(-0.652638f, 0.037847f, -0.040743f), Vector3(-0.004767f, 0.186583f, -0.125479f)},
         {Vector3(0.314500f, -0.569728f, 0.074354f), Vector3(0.479596f, 0.306990f, 0.323686f),
          Vector3(-0.316394f, -0.100976f, 0.564559f), Vector3(0.488834f, 1.736901f, 0.059914f)}},
        {"ShoulderPad.R", "UpperArm.R", 4,
         {Vector3(0.037773f, -0.653908f, -0.002358f), Vector3(-0.040811f, 0.0f, -0.653730f),
          Vector3(0.652638f, 0.037847f, -0.040743f), Vector3(0.004767f, 0.186583f, -0.125479f)},
         {Vector3(0.322763f, 0.566623f, -0.061568f), Vector3(-0.501093f, 0.315820f, 0.279629f),
          Vector3(0.271584f, -0.090690f, 0.589106f), Vector3(-0.496872f, 1.739832f, 0.048763f)}},
        {"Wizard_Staff", "Weapon.R", 3,
         {Vector3(0.0f, -0.994002f, 0.109364f), Vector3(0.0f, -0.109364f, -0.994002f),
          Vector3(1.000000f, 0.0f, 0.0f), Vector3(-0.062722f, 0.041233f, 0.046066f)},
         {Vector3(0.128674f, 0.920596f, 0.368709f), Vector3(-0.991048f, 0.132719f, 0.014487f),
          Vector3(-0.035598f, -0.367273f, 0.929432f), Vector3(-0.522054f, 0.958760f, -0.237259f)}},
        {"Pouch", "Abdomen", 5,
         {Vector3(1.000000f, 0.0f, -0.000001f), Vector3(0.0f, 0.971965f, 0.235124f),
          Vector3(0.000001f, -0.235124f, 0.971965f), Vector3(0.331268f, 0.078621f, -0.169994f)},
         {Vector3(1.000000f, 0.0f, 0.0f), Vector3(0.0f, 1.000000f, 0.0f),
          Vector3(0.0f, 0.0f, 1.000000f), Vector3(0.330630f, 1.257722f, -0.092731f)}},
    };
    CHECK(!mesh->HasNode("MissingWizardNode"));
    // 初期姿勢では記録済みの基準値と比較する。再生中は親ボーンの現在の変換から期待値を求める。
    // 行列の先頭 3 行は方向、最後の行は位置なので、親の平行移動は最後の行だけに適用する。
    const auto checkPose = [&](const std::vector<Matrix4>& pose, bool rest) {
        for (const auto& attachment : attachments)
        {
            CHECK(mesh->HasNode(attachment.name));
            CHECK(mesh->HasNode(attachment.parent));
            const auto& parts = mesh->SkinParts();
            auto part = std::find_if(parts.begin(), parts.end(), [&](const auto& p) {
                return p.meshIndex == attachment.meshIndex;
            });
            CHECK(part != parts.end() && part->paletteCount == 1);
            const auto& actual = pose.at(part->paletteOffset);
            Matrix4 parent;
            CHECK(mesh->BoneTransform(attachment.parent, pose, parent));
            for (int row = 0; row < 4; ++row)
            {
                const auto expected = rest ? attachment.world[row]
                    : Vector3::Transform(attachment.local[row], parent, row == 3 ? 1.0f : 0.0f);
                const Vector3 value(actual.mat[row][0], actual.mat[row][1], actual.mat[row][2]);
                CHECK((value - expected).LengthSq() < 1.e-6f);
            }
        }
    };
    checkPose(bind, true);
    toy::AnimationPlayer idle(mesh), moving(mesh);
    idle.Play(1);
    idle.Update(.1f);
    idle.Pause();
    moving.Play(1);
    moving.CrossFade(9, 1.f);
    moving.Update(.4f);
    moving.Update(.1f);
    checkPose(moving.Palette(), false);
    idle.Update(.4f);
    checkPose(idle.Palette(), false);
    checkPose(bind, true);

    // 通常のスキンと静的な地形には固定パーツ用の行列を追加しない。
    for (const char* path : {"Models/Hero/hero_m.gltf", "Models/Monsters/Big/Orc.gltf"})
    {
        auto character = assets.GetMesh(toy::Mount::ToyKit, path);
        CHECK(character && !character->BoneIndices().empty());
        character->ComputeBindPose(bind);
        CHECK(bind.size() == character->BoneIndices().size());
        CHECK(character->SkinParts().size() == character->GetVertexArray().size());
        for (const auto& part : character->SkinParts())
        {
            CHECK(part.paletteOffset == 0 && part.paletteCount == bind.size());
        }
    }
    auto terrain = assets.GetMesh(toy::Mount::ToyKit, "Terrain/Field.glb");
    CHECK(terrain && terrain->SkinParts().empty() && terrain->Rig().mInverseBindMatrices.empty());

    // 同じ Mesh に別モデルを読み込んでも以前のノードやクリップが残らない。
    toy::Mesh reloaded;
    CHECK(reloaded.Load("ToyKit/Models/RPGCharacters/Wizard.gltf", &assets));
    CHECK(reloaded.HasNode("Wizard_Staff") && reloaded.HasAnimation());
    CHECK(reloaded.Load("ToyKit/Terrain/Field.glb", &assets));
    CHECK(!reloaded.HasNode("Wizard_Staff") && !reloaded.HasAnimation());
    reloaded.ComputeBindPose(bind);
    CHECK(bind.empty());
}

static void TestComputeQueue()
{
    toy::VKComputeQueue queue;
    int a{}, b{};
    auto cmd = reinterpret_cast<VkCommandBuffer>(&a);
    std::vector<int> order;
    auto enqueue = [&](int* owner, int value) {
        queue.Enqueue(owner, [&, value](VkCommandBuffer recorded) {
            CHECK(recorded == cmd);
            order.push_back(value);
        });
    };
    enqueue(&a, 1);
    enqueue(&b, 2);
    enqueue(&a, 3);
    queue.RecordAll(VK_NULL_HANDLE);
    CHECK(order.empty());
    queue.Cancel(&a);
    enqueue(&a, 4);
    enqueue(&b, 5);
    queue.RecordAll(cmd);
    queue.RecordAll(cmd);
    CHECK(order == std::vector<int>({2, 4, 5}));
}

static void TestSpotShadows()
{
    using namespace toy;
    Actor actor(nullptr);
    LightingManager manager;
    manager.RegisterPointLight(actor.CreateComponent<PointLightComponent>());
    std::array<int, kSpotShadowCount> indices{};
    std::array<Matrix4, kSpotShadowCount> matrices{};
    for (int i = 1; i <= 4; ++i)
    {
        auto* spot = actor.CreateComponent<SpotLightComponent>();
        spot->SetCastShadow(i != 1);
        spot->SetLocalOffset(Vector3(i, 5, 0));
        spot->SetLocalDirection(Vector3(0, -1, 0));
        spot->SetConeAngles(20, 45);
        spot->SetRadius(10);
        manager.RegisterPointLight(spot);
    }
    CHECK(BuildSpotShadows(manager.BuildLightData(Matrix4::Identity), indices, matrices) == 2);
    CHECK(indices[0] == 3 && indices[1] == 4);
    const auto center = Vector3::TransformWithPerspDiv(Vector3(2, 0, 0), matrices[0]);
    CHECK(std::abs(center.x) < .001f && std::abs(center.y) < .001f && center.z > 0 && center.z < 1);
    const auto edge = Vector3::TransformWithPerspDiv(Vector3(7, 0, 0), matrices[0]);
    CHECK(std::abs(std::abs(edge.x) - 1) < .001f);
    CHECK(Vector3::TransformWithPerspDiv(Vector3(2, -6, 0), matrices[0]).z > 1);
    CHECK(BuildSpotShadows({}, indices, matrices) == 0 && !indices[0] && !indices[1]);
}

static void TestLocalLightSelection()
{
    toy::Actor owner(nullptr);
    toy::LightingManager manager;
    auto add = [&](auto* light, float x, float radius) {
        light->SetLocalOffset(Vector3(x, 0, 0));
        light->SetRadius(radius);
        manager.RegisterPointLight(light);
        return light;
    };
    // 先に登録した遠方のライトで全枠を埋める。同点では登録順を保持する。
    for (int i = 0; i < 100; ++i)
        add(owner.CreateComponent<toy::PointLightComponent>(), 100.f, 10.f);
    auto* near = add(owner.CreateComponent<toy::PointLightComponent>(), 2.f, 1.f);
    auto* wide = add(owner.CreateComponent<toy::SpotLightComponent>(), 10.f, 20.f);
    auto* disabled = add(owner.CreateComponent<toy::PointLightComponent>(), 0.f, 10.f);
    disabled->SetEnabled(false);
    add(owner.CreateComponent<toy::PointLightComponent>(), 0.f, 0.f);
    add(owner.CreateComponent<toy::PointLightComponent>(), 0.f, 5.f)->SetIntensity(0.f);

    const auto& all = manager.GetPointLights();
    CHECK(all.size() == 105);
    const auto selected = manager.SelectLocalLights(Vector3::Zero);
    CHECK(selected.size() == 16 && selected[0] == wide && selected[1] == near);
    CHECK(selected.back() == all[13]);
    const auto data = manager.BuildLightData(Matrix4::Identity);
    CHECK(data.numPointLights == 16 && data.pointLights[0].outerCos >= 0);
    CHECK(data.pointLights[1].position.x == 2 && data.pointLights[1].outerCos < 0);

    const auto moved = manager.BuildLightData(Matrix4::CreateTranslation(Vector3(-100, 0, 0)));
    CHECK(moved.numPointLights == 16);
    for (const auto& light : moved.pointLights) CHECK(light.position.x == 100);
    CHECK(manager.GetPointLights().size() == 105);
}

void RunRenderTests()
{
    TestSpotShadows();
    TestLocalLightSelection();
    TestComputeQueue();
    TestRigidAttachments();
    toy::LightingManager lights;
    lights.SetFogMinDist(10);
    lights.SetFogMaxDist(200);
    CHECK(lights.IsAtmosphereEnabled());
    lights.SetAtmosphereEnabled(false);
    const auto clear = lights.BuildLightData(Matrix4::Identity);
    CHECK(clear.fogMinDist > 10000 && clear.fogMaxDist > clear.fogMinDist);
    CHECK(lights.GetFogMaxDist() == 200);
    lights.SetAtmosphereEnabled(true);
    const auto restored = lights.BuildLightData(Matrix4::Identity);
    CHECK(restored.fogMinDist == 10 && restored.fogMaxDist == 200);
    TestMeshMaterial();
    TestCaptureSlots();
    TestImageFences();
    TestRetirementQueue();
    TestOceanHeightMap();
    TestGroundPlane();
    TestRendererSettings();
    TestVKPipelineResolver();
    TestShadowCamera();
    TestBucketDrawItems();
    TestSceneCaptureScope();
    TestRenderGraph();
    TestUploadBatch();
    TestGpuProfile();
    TestFinalOverlay();
    TestFrameQueueBuilder();
    using namespace toy;
    RenderStats stats;
    stats.RecordQueue(true, 3);
    stats.AddDrawCall(true);
    stats.RecordQueue(true, 5);
    stats.AddDrawCall(true);
    stats.RecordQueue(false, 7);
    stats.AddDrawCall(false);
    CHECK(stats.captureCount == 2);
    CHECK(stats.capture.queuedItemCount == 8 && stats.capture.drawCallCount == 2);
    CHECK(stats.main.queuedItemCount == 7 && stats.main.drawCallCount == 1);
    stats = {};
    CHECK(stats.captureCount == 0 && stats.capture.queuedItemCount == 0);
    CHECK(stats.main.drawCallCount == 0 && stats.capture.drawCallCount == 0);

    FrameQueue frame;
    auto& queue = frame.queue;
    auto& buckets = frame.buckets;
    auto add = [&](RenderItemType type, int id, RenderPass pass = RenderPass::World,
                   VisualLayer layer = VisualLayer::Object3D) {
        RenderItem item;
        item.type = type;
        item.drawOrder = id;
        item.pass = pass;
        item.layer = layer;
        return queue.Push(item);
    };
    buckets.sky = {add(RenderItemType::SkyDome, 1)};
    buckets.worldOpaque = {add(RenderItemType::Mesh, 3), UINT32_MAX, add(RenderItemType::SkinnedMesh, 2)};
    buckets.effectPre = {add(RenderItemType::Particle, 4)};
    buckets.worldTransparent = {add(RenderItemType::UnlitMesh, 5)};
    buckets.effectOverlay = {add(RenderItemType::UnlitQuad, 6), add(RenderItemType::PointCloud, 10)};
    // 別の分類に混入しても UI やキャプチャ自身の描画は除外する。
    buckets.worldOpaque.push_back(add(RenderItemType::Mesh, 7, RenderPass::UI));
    buckets.worldOpaque.push_back(add(RenderItemType::Mesh, 8, RenderPass::World, VisualLayer::UI));
    for (auto type : {RenderItemType::Surface, RenderItemType::Overlay, RenderItemType::Sprite, RenderItemType::Debug})
    {
        buckets.worldOpaque.push_back(add(type, 9));
    }

    SceneCaptureRequest request;
    auto capture = [&] {
        std::vector<int> order;
        render::ForEachCaptureItem(frame, request,
            [&](const RenderItem& item) { order.push_back(item.drawOrder); });
        return order;
    };
    CHECK(capture() == std::vector<int>({1, 3, 2, 4, 5, 6, 10}));
    request.drawSky = false;
    CHECK(capture() == std::vector<int>({3, 2, 4, 5, 6, 10}));
    request.drawWorld = false;
    CHECK(capture().empty());
    request.drawSky = true;
    CHECK(capture() == std::vector<int>{1});

    buckets.ui = {0};
    buckets.overlayScreen = {0};
    for (auto& cascade : buckets.shadowCaster)
    {
        cascade.push_back(0);
    }
    SpritePayload sprite;
    sprite.opacity = 0.5f;
    const auto payload = queue.PushSpritePayload(sprite);

    auto savedFrame = std::move(frame);
    frame.Clear();
    buckets.sky = {add(RenderItemType::SkyDome, 10)};
    CHECK(capture() == std::vector<int>{10});
    frame = std::move(savedFrame);
    CHECK(capture() == std::vector<int>{1});
    CHECK(queue.GetSpritePayload(payload).opacity == 0.5f);

    frame.Clear();
    CHECK(queue.Items().empty());
    CHECK(buckets.sky.empty() && buckets.ui.empty() && buckets.overlayScreen.empty());
    CHECK(buckets.worldOpaque.empty() && buckets.worldTransparent.empty());
    CHECK(buckets.effectPre.empty() && buckets.effectOverlay.empty());
    for (const auto& cascade : buckets.shadowCaster)
    {
        CHECK(cascade.empty());
    }
    CHECK(queue.PushSpritePayload(sprite) == 0);
    CHECK(add(RenderItemType::Mesh, 11) == 0);
}

} // namespace tests
