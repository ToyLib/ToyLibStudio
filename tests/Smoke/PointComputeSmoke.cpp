#include <string_view>
#include <cstdlib>
#include "Render/VK/Pipeline/VKComputePipeline.h"
#include "Render/VK/VKUtil.h"
#include "Render/VK/VKSceneRenderTarget.h"
#include "Render/VK/VKPostMidTarget.h"
#include "Asset/Geometry/VK/VKVertexArrayBackend.h"
#include "TestSupport.h"
#if TOY_ENABLE_OPENGL
#include "Render/GL/GLTextureGPU.h"
#endif
#include "ToyGen/ToyGen.h"
#include "Asset/AssetManager.h"
#include "Asset/Geometry/VertexArray.h"
#include "Asset/Material/Material.h"
#include "Asset/Material/Texture.h"
#include "Graphics/Effect/ParticleComponent.h"
#include "Graphics/Sprite/FootSpriteComponent.h"
#include "Render/RenderBackendState.h"
#include "Render/RenderQueue.h"
#include "../../ToyLib/src/Graphics/Effect/VKPointCompute.h"
#include "../../ToyLib/src/Render/VK/Pipeline/VKPipelineLayout.h"
#include <array>
#include <cstring>
#include <iostream>

// Tests alone wait for and inspect GPU output. The game path only shares a vertex buffer.
struct ComputeSmoke final : toygen::App
{
    static constexpr std::array<unsigned, 5> counts{0, 1, 63, 64, 65};
    unsigned frame{};
    toy::ParticleComponent* emitter{};
    unsigned activeDraws{};
    std::vector<toygen::Point> initial;
    toy::PointComputeComponent* probe{};
    toy::PointCloudComponent* display{};
    std::optional<toygen::PointCloud> cloud;
    std::optional<toygen::PointCompute> compute;
    toy::VKRenderer* vk{};

    uint64_t registeredBeforeStress{};

    void CheckOwnership()
    {
        // Set 1 is unused, but the pipeline layout still needs a valid slot.
        const auto device = vk->GetVKDevice();
        VkPipelineLayout layout = VK_NULL_HANDLE;
        std::vector<VkDescriptorSetLayout> sets;
        toy::VKDescriptorSetLayoutDesc output{2, {
            {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT}}};
        CHECK(toy::vkutil::CreatePipelineLayout(device, {output, {}}, 2, {}, layout, sets));
        CHECK(layout && sets.size() == 3 && sets[0] && sets[1] && sets[2]);
        toy::vkutil::DestroyPipelineLayout(device, layout, sets);
        CHECK(!layout && sets.empty());

        auto owner = toy::RenderBackendState::Get().GetVKRetirement().lock();
        CHECK(owner);
        const auto& stats = owner->Stats();
        const auto start = stats.Registered();
        {
            toy::VKVertexArrayBackend geometry(4, 6);
            CHECK(geometry.GetVKVertexBuffer());
            geometry.Unload();
            geometry.Unload();
        }
        CHECK(stats.Registered() == start + 2);
        toy::VKSceneRenderTarget scene;
        toy::VKPostMidTarget post;
        for (auto* target : std::array<toy::IRenderTarget*, 2>{&scene, &post})
        {
            CHECK(target->Create(32, 32));
            auto borrowed = target->GetColorTexture();
            CHECK(borrowed && borrowed->GetWidth() == 32);
            CHECK(target->Resize(64, 64));
            CHECK(borrowed->GetWidth() == 0);
            target->Unload();
            const auto count = stats.Registered();
            target->Unload();
            borrowed.reset();
            CHECK(stats.Registered() == count);
        }
        // Two buffers, two color/depth pairs, two post images and one shared sampler.
        CHECK(stats.Registered() == start + 9);
    }

    void InitGame() override
    {
        GetAssetManager()->Mount(toy::Mount::Shaders, "Fixtures");
        AddOrbitCamera({}).Aim(Vector3::Zero);
        vk = dynamic_cast<toy::VKRenderer*>(GetRenderer());
        if (vk)
        {
            vk->SetGpuProfileMode(toy::GpuProfileMode::Passes);
        }
        if (vk)
        {
            CheckOwnership();
        }
#ifdef TOY_TEST_REFLECTION
        if (vk && std::getenv("TOY_TEST_BAD_LOCAL_SIZE"))
        {
            toy::VKComputePipeline bad;
            CHECK(!bad.CreateStorage(vk->GetVKDevice(), "Fixtures/PointStep.comp.spv", 2, 8, 32));
            CHECK(!bad.IsValid());
        }
#endif
        auto texture = std::make_shared<toy::Texture>();
        CHECK(!texture->GetGPU());
        toy::Material material;
        material.SetDiffuseMap(texture);
        CHECK(material.GetDiffuseTextureHandle().ptr == texture.get());
        const toy::Rgba8 pixel{255, 255, 255, 255};
        CHECK(texture->CreateFromPixels(pixel.data(), 1, 1, true));
        auto* gpu = texture->GetGPU();
        CHECK(gpu);
#if TOY_ENABLE_OPENGL
        CHECK((toy::GLTextureGPU::NativeID(*texture) != 0) == (vk == nullptr));
#endif
        texture->Unload();
        CHECK(texture->CreateFromPixels(pixel.data(), 1, 1, true));
        CHECK(texture->GetGPU() == gpu);
        toy::VertexArray stream(8u, true);
        CHECK(stream.GetBackend());
        stream.SetMaterialIndex(3);
        CHECK(stream.GetMaterialIndex() == 3);
        auto* foot = AddObject().CreateComponent<toy::FootSpriteComponent>();
        toy::VisualComponent* visual = foot;
        foot->SetTexture(texture);
        CHECK(visual->GetTexture() == texture);
        visual->SetTexture(nullptr);
        CHECK(!foot->GetTexture());

        for (int i=0; i<2; ++i)
        {
            auto* p = AddObject().CreateComponent<toy::ParticleComponent>();
            if (i == 0)
            {
                emitter = p;
            }
            p->SetTexture(material.GetDiffuseMap());
            CHECK(p->Configure({.particle = {.size = .05f}}));
            p->Play();
        }
        cloud = AddPointCloud(64);
        compute = AddPointCompute("PointStep.comp", {});
        CHECK(compute.has_value() == (vk != nullptr));
        if (vk)
        {
            cloud->SetSource(*compute);
            display = AddObject().CreateComponent<toy::PointCloudComponent>(65);
            probe = AddObject().CreateComponent<toy::PointComputeComponent>(
                ComputeShaderPath("PointStep.comp"), std::span<const toygen::Point>{});
            display->SetSource(probe->Output());
        }
    }

    void CheckResult(float elapsed)
    {
        auto state = std::dynamic_pointer_cast<const toy::VKPointCompute>(probe->Output().lock());
        CHECK(state && state->Count() == initial.size());
        toy::RenderQueue items;
        display->GatherRenderItems(items);
        if (initial.empty())
        {
            CHECK(items.Items().empty());
            return;
        }
        CHECK(items.Items().size() == 1);
        CHECK(items.Items()[0].gpuInstanceVB == state->InstanceBuffer());
        CHECK(!items.Items()[0].geometry.ptr);
        vk->WaitIdle();
        void* data{};
        const auto memory = state->Current().memory;
        const auto bytes = initial.size() * sizeof(toygen::Point);
        CHECK(vkMapMemory(vk->GetVKDevice(), memory, 0, bytes, 0, &data) == VK_SUCCESS);
        auto expected = initial;
        for (unsigned i = 0; i < expected.size(); ++i)
        {
            expected[i].position.x += elapsed * (i+1);
        }
        const bool equal = std::memcmp(expected.data(), data, bytes) == 0;
        vkUnmapMemory(vk->GetVKDevice(), memory);
        CHECK(equal);
    }

    void UpdateGame(float) override
    {
        const unsigned group = frame / 4, phase = frame++ % 4;
        if (group >= counts.size())
        {
            if (group == counts.size() && phase == 0)
            {
                if (vk)
                {
                    probe->Dispatch(.25f);
                    probe->GetOwner()->DestroyActor();
                }
                return;
            }
            if (vk)
            {
                CHECK(display->Count() == 0);
            }
            // Keep replacing the previous submission's buffers without a readback or WaitIdle.
            if (vk && frame < 54)
            {
                auto owner = toy::RenderBackendState::Get().GetVKRetirement().lock();
                CHECK(owner);
                if (frame == 22)
                {
                    registeredBeforeStress = owner->Stats().Registered();
                }
                if (frame == 53)
                {
                    CHECK(owner->Stats().Released() > registeredBeforeStress);
                    const auto& profile = vk->GetGpuProfile();
                    if (profile.mode == toy::GpuProfileMode::Passes)
                    {
                        CHECK(profile.latest.count > 0);
                        const bool compute = std::string_view(profile.latest.passes[0].name) == "Compute";
                        CHECK(compute == !profile.graphicsPassesOnly);
                    }
                }
                compute->Dispatch(.25f); // This queued job must be cancelled by Reset.
                compute->Reset(initial);
                compute->Dispatch(.125f);
                emitter->Restart();
                return;
            }
            SDL_Event quit{};
            quit.type = SDL_EVENT_QUIT;
            CHECK(SDL_PushEvent(&quit));
            return;
        }
        if (phase == 0)
        {
            initial.assign(counts[group], {});
            if (vk)
            {
                probe->Dispatch(1.f); // Must be cancelled by reset.
                probe->Reset(initial);
                compute->Reset(initial);
            }
            else
            {
                cloud->SetPoints(initial);
            }
            CHECK(cloud->Count() == std::min<std::size_t>(64, initial.size()));
        }
        // Counts 64 and 65 have the same draw topology. Only one emitter changes.
        const auto draws = GetRenderer()->GetDrawCallCount();
        switch (frame)
        {
            case 10: emitter->Pause(); break;
            case 11:
                CHECK(emitter->Emitter().State() == toy::ParticleState::Paused);
                emitter->Resume();
                break;
            case 12:
                emitter->Stop();
                CHECK(emitter->Emitter().State() == toy::ParticleState::Draining);
                break;
            case 14:
                activeDraws = draws;
                emitter->Clear();
                break;
            case 15:
                CHECK(draws + 1 == activeDraws);
                emitter->Play();
                break;
            case 16:
                CHECK(draws == activeDraws);
                emitter->Clear();
                break;
            case 17:
                CHECK(draws + 1 == activeDraws);
                emitter->Play();
                break;
            case 20:
                CHECK(draws == activeDraws);
                break;
        }
        if (group > 0 && phase != 0 && frame != 15 && frame != 18 && frame != 19)
        {
            // The two emitters keep rendering even when no simulation step is queued.
            CHECK(GetRenderer()->GetDrawCallCount() >= (vk ? 4u : 3u));
        }
        if (!vk)
        {
            return;
        }
        if (phase == 1 || phase == 2)
        {
            CheckResult(.375f);
        }
        if (phase == 3)
        {
            CheckResult(.5f);
        }
        if (phase == 0 || phase == 2)
        {
            if (phase == 0)
            {
                probe->Dispatch(.25f);
            }
            probe->Dispatch(.125f);
            compute->Dispatch(.125f);
            vk->ComputeQueue().Enqueue(this, [](VkCommandBuffer cmd) {
                toy::vkutil::CmdMemoryBarrier(cmd,
                    VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT,
                    VK_PIPELINE_STAGE_2_HOST_BIT, VK_ACCESS_2_HOST_READ_BIT);
            });
        }
    }
};

int main(int argc, char** argv)
{
    for (int run = 0; run < 2; ++run)
    {
        toy::RenderBackendState::Get().Set(toy::ParseRenderBackend(argc > 1 ? argv[1] : "VK"));
        ComputeSmoke app;
        if (!app.Initialize())
        {
            return 1;
        }
        auto generation = toy::RenderBackendState::Get().GetVKRetirement();
        app.RunLoop();
        app.Shutdown();
        CHECK(generation.expired());
        CHECK(app.frame >= (app.vk ? 54u : 22u));
    }
    std::cout << "Point compute smoke passed\n";
}
