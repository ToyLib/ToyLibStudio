#include "TestSupport.h"
#include "ToyLib.h"
#include "Render/VK/VKRenderer.h"
#include "Render/IRenderTarget.h"
#include "Graphics/Billboard/TextBillboardComponent.h"
#include "Graphics/Sprite/TextSpriteComponent.h"
#include "Asset/Material/Texture.h"
#include "Render/RenderBackendState.h"
#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string_view>

namespace
{
struct UploadSmoke final : toy::Application
{
    static constexpr int Counts[] = {0, 1, 10, 100};
    static constexpr int Frames = 30;
    std::shared_ptr<toy::TextFont> font;
    std::array<std::shared_ptr<toy::Texture>, 100> textures;
    int frame{};
    bool profile{};
    bool sawUpload{};
    toy::SceneCaptureRequest capture;

    toy::VKRetiredBuffer readback{};
    toy::VKRetiredImage image{};
    static constexpr uint32_t Pixel = 0xaabbccdd;
    static constexpr uint32_t Word = 0x12345678;

    void QueueProbe()
    {
        auto& renderer = dynamic_cast<toy::VKRenderer&>(*GetRenderer());
        auto queue = toy::RenderBackendState::Get().GetVKUploads().lock();
        CHECK(queue);
        const auto device = renderer.GetVKDevice();
        const auto physical = renderer.GetVKPhysicalDevice();
        CHECK(toy::vkutil::CreateBuffer_HostVisible(physical, device, 8,
            VK_BUFFER_USAGE_TRANSFER_DST_BIT, readback.buffer, readback.memory));
        CHECK(toy::vkutil::CreateImage2D(physical, device, 1, 1, VK_FORMAT_R8G8B8A8_UNORM,
            VK_IMAGE_TILING_OPTIMAL, VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
            VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, image.image, image.memory, VK_IMAGE_LAYOUT_UNDEFINED));

        uint32_t data = Word;
        CHECK(queue->Buffer(std::as_bytes(std::span(&data, 1)), readback.buffer, 8, 4,
                            VK_PIPELINE_STAGE_2_HOST_BIT, VK_ACCESS_2_HOST_READ_BIT));
        data = Pixel;
        auto obsolete = queue->Image(&data, image.image, 1, 1);
        CHECK(obsolete);
        queue->Cancel(obsolete);
        CHECK(queue->Image(&data, image.image, 1, 1));
        renderer.ComputeQueue().Enqueue(this, [this](VkCommandBuffer cmd) {
            toy::vkutil::CmdTransitionImageLayout(cmd, image.image, VK_IMAGE_ASPECT_COLOR_BIT,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                VK_ACCESS_2_MEMORY_WRITE_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
            VkBufferImageCopy region{};
            region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            region.imageExtent = {1, 1, 1};
            vkCmdCopyImageToBuffer(cmd, image.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                   readback.buffer, 1, &region);
            toy::vkutil::CmdMemoryBarrier(cmd, VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_HOST_BIT, VK_ACCESS_2_HOST_READ_BIT);
        });
    }

    void VerifyProbe()
    {
        GetRenderer()->WaitIdle(); // Test-only readback, before the measurement window.
        auto device = dynamic_cast<toy::VKRenderer&>(*GetRenderer()).GetVKDevice();
        void* mapped{};
        CHECK(vkMapMemory(device, readback.memory, 0, 8, 0, &mapped) == VK_SUCCESS);
        uint32_t words[2];
        std::memcpy(words, mapped, sizeof(words));
        vkUnmapMemory(device, readback.memory);
        CHECK(words[0] == Pixel && words[1] == Word);
        image.Destroy(device);
        readback.Destroy(device);
    }

    void CheckImmediateReadback()
    {
        auto uploads = toy::RenderBackendState::Get().GetVKUploads().lock();
        auto& renderer = dynamic_cast<toy::VKRenderer&>(*GetRenderer());
        const auto before = uploads->Stats();
        auto texture = std::make_shared<toy::Texture>();
        CHECK(texture->CreateFromPixels(&Pixel, 1, 1, true));
        CHECK(uploads->Pending());
        texture.reset();
        CHECK(uploads->Stats().cancelled == before.cancelled + 1);
        texture = std::make_shared<toy::Texture>();
        CHECK(texture->CreateFromPixels(&Pixel, 1, 1, true));
        renderer.FinishComputeForReadback();
        CHECK(!uploads->Pending());
        CHECK(uploads->Stats().immediate == before.immediate + 1);
    }

    toy::TextBillboardComponent* board{};
    toy::TextSpriteComponent* label{};
    toy::VKUploadQueue::Counters baseline{};
    void InitGame() override
    {
        font = GetAssetManager()->GetFont(toy::Mount::ToyKit, "Font/rounded-mplus-1c-bold.ttf", 26);
        CHECK(font);
        GetRenderer()->SetVSync(true);
        if (profile)
        {
            GetRenderer()->SetGpuProfileMode(toy::GpuProfileMode::Passes);
        }
        capture.rt = GetRenderer()->CreateRenderTarget();
        CHECK(capture.rt && capture.rt->Create(128, 128));
        capture.view = Matrix4::CreateLookAt(Vector3(0, 4, -9), Vector3(0, 1, 0), Vector3(0,1,0));
        capture.proj = GetRenderer()->GetProjectionMatrix();
    }

    void UpdateGame(float) override
    {
        using Clock = std::chrono::steady_clock;
        if (frame >= 4 * Frames)
        {
            SDL_Event quit{};
            quit.type = SDL_EVENT_QUIT;
            CHECK(SDL_PushEvent(&quit));
            return;
        }
        if (frame == 0)
        {
            QueueProbe();
        }
        if (frame == 1)
        {
            auto* actor = GetActorManager()->Create<toy::Actor>();
            label = actor->CreateComponent<toy::TextSpriteComponent>();
            board = actor->CreateComponent<toy::TextBillboardComponent>();
            board->SetFont(font);
            board->SetBlackOutline(true);
            label->SetFont(font);
            GetRenderer()->RequestSceneCapture(capture);
            board->SetText("first");
            board->SetText("茸坊主  HP 30/30");
            label->SetText("first");
            label->SetText("茸坊主  HP 30/30");
            baseline = toy::RenderBackendState::Get().GetVKUploads().lock()->Stats();
        }
        if (frame == 2)
        {
            auto queue = toy::RenderBackendState::Get().GetVKUploads().lock();
            CHECK(GetRenderer()->GetRenderStats().captureCount == 1);
            CHECK(board->GetTexture() && label->GetTexture());
            // 同じフォントと文字列を共有しても、縁取りはボードだけに付く。
            CHECK(board->GetTexture()->GetWidth() == label->GetTexture()->GetWidth() + 4);
            CHECK(board->GetTexture()->GetHeight() == label->GetTexture()->GetHeight() + 4);
            CHECK(queue->Stats().recorded == baseline.recorded + 2);
            CHECK(queue->Stats().outsideUpdate == baseline.outsideUpdate);
            board->SetText("");
            label->SetText("");
        }
        if (frame == 5)
        {
            VerifyProbe();
        }
        if (frame == 6)
        {
            CheckImmediateReadback();
        }
        if (frame == 10)
        {
            baseline = toy::RenderBackendState::Get().GetVKUploads().lock()->Stats();
        }
        if (profile)
        {
            const auto& gpu = GetRenderer()->GetGpuProfile();
            const auto& result = gpu.latest;
            if (result.count && std::string_view(result.passes[0].name) == "Upload")
            {
                sawUpload = true;
                std::fprintf(stderr, "gpu-upload %llu %.6f\n",
                    static_cast<unsigned long long>(result.frame), result.passes[0].ms);
            }
        }
        const int count = Counts[frame / Frames];
        const auto start = Clock::now();
        size_t bytes = 0;
        for (int i = 0; i < count; ++i)
        {
            char text[32];
            std::snprintf(text, sizeof(text), "FPS %03d %02d", frame, i);
            auto& texture = textures[i];
            texture = GetRenderer()->CreateTextTexture(text, Vector3(1,1,1), font);
            CHECK(texture);
            bytes += size_t(texture->GetWidth()) * texture->GetHeight() * 4;
        }
        const auto ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        std::fprintf(stderr, "upload %d %d %zu %.6f\n", frame++, count, bytes, ms);
    }

    void ShutdownGame() override
    {
        auto uploads = toy::RenderBackendState::Get().GetVKUploads().lock();
        CHECK(uploads && !uploads->Pending());
        const auto stats = uploads->Stats();
        CHECK(stats.recorded - baseline.recorded == 3330);
        CHECK(stats.batches - baseline.batches == 90);
        CHECK(stats.exhausted == baseline.exhausted);
        CHECK(stats.outsideUpdate == baseline.outsideUpdate);
        CHECK(stats.immediate == baseline.immediate);
        CHECK(stats.peak <= toy::VKUploadQueue::Budget);
        std::fprintf(stderr, "pages %llu peak %zu bytes %llu\n",
                     static_cast<unsigned long long>(stats.allocations), stats.peak,
                     static_cast<unsigned long long>(stats.bytes - baseline.bytes));
        if (profile && GetRenderer()->GetGpuProfile().mode == toy::GpuProfileMode::Passes)
        {
            const auto& gpu = GetRenderer()->GetGpuProfile();
            CHECK(gpu.latest.count > 0);
            CHECK(sawUpload == !gpu.graphicsPassesOnly);
        }
        capture.rt.reset();
        textures = {};
        font.reset();
    }
};
}

int main(int argc, char** argv)
{
    toy::RenderBackendState::Get().Set(toy::ParseRenderBackend("VK"));
    UploadSmoke app;
    app.GetAssetManager()->Mount(toy::Mount::ToyKit, "ToyKit/Assets");
    app.profile = argc > 1 && std::string_view(argv[1]) == "--profile";
    CHECK(app.Initialize());
    app.RunLoop();
    app.Shutdown();
    CHECK(app.frame == 120);
}
