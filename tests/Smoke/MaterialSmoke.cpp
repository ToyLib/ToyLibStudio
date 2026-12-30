#include "TestSupport.h"
#include "Asset/Audio/Music.h"
#include <cstring>
#include <string_view>
#include <AL/alc.h>
#include <AL/al.h>
#include "Asset/AssetManager.h"
#include "Asset/Audio/SoundEffect.h"
#include "Audio/AudioSystem.h"
#include "Audio/SoundComponent.h"
#include "Render/IRenderTarget.h"
#include "Render/RenderQueue.h"
#include "ToyLib.h"
#include "Asset/Geometry/VertexArray.h"
#include "Asset/Material/Material.h"
#include "Graphics/Mesh/MeshComponent.h"
#include "Render/RenderBackendState.h"
#if TOY_ENABLE_OPENGL
#include "Render/GL/GLShader.h"
#include "Render/GL/UniformNamesGL.h"
#endif
#include <iostream>
#include <cstdlib>

namespace {
// Exercise missing material and a translucent one-bone mesh without external assets.
struct ProbeMesh final : toy::MeshComponent
{
    using MeshComponent::MeshComponent;
    std::shared_ptr<toy::VertexArray> skin;
    Matrix4 bone{Matrix4::Identity};

    void GatherRenderItems(toy::RenderQueue& queue) override
    {
        const auto first = queue.Items().size();
        MeshComponent::GatherRenderItems(queue);
        CHECK(queue.Items().size() == first + 1);
        auto& item = queue.Items().back();
        if (!skin)
        {
            item.material = {};
            return;
        }
        toy::SkinnedMeshPayload payload{};
        payload.opacity = 0.5f;
        item.payloadIndex = queue.PushSkinnedMeshPayload(payload);
        item.type = toy::RenderItemType::SkinnedMesh;
        item.blend = toy::BlendMode::Alpha;
        item.geometry.ptr = skin.get();
        item.matrixPalette = &bone;
        item.paletteCount = 1;
        item.pipeline = GetOwner()->GetApp()->GetRenderer()->GetDrawPipeline(item);
    }
};

struct MaterialSmoke final : toy::Application
{
    toy::SceneCaptureRequest capture;
    std::shared_ptr<toy::Material> shared;
    toy::MeshComponent* outlined{};
    int frame{};
    toy::SpotLightComponent* spot{};
    unsigned int directionalDraws{};
    void CheckPipelines()
    {
        using namespace toy;
        auto* renderer = GetRenderer();
        RenderItem item{};
        auto expect = [&](const char* gl, const char* vk) {
            const auto handle = renderer->GetDrawPipeline(item);
            const auto registered = renderer->GetPipelineHandle(RenderBackendState::Get().IsVK() ? vk : gl);
            CHECK(handle.IsValid() && registered.IsValid());
            CHECK(handle.ptrGLShader == registered.ptrGLShader);
            CHECK(handle.ptrVKPipeline == registered.ptrVKPipeline);
            CHECK(!registered.vkResolvedName);
            if (handle.IsValidVK())
            {
                CHECK(handle.vkResolvedName && std::string_view(handle.vkResolvedName) == vk);
            }
        };
        item.type = RenderItemType::Mesh;
        expect("Mesh", "Mesh");
        item.frontFace = FrontFace::CW;
        expect("Mesh", "Mesh_CW");
        item.cull = CullMode::None;
        expect("Mesh", "Mesh_NoCull");
        item.pass = RenderPass::Shadow;
        expect("ShadowMesh", "ShadowMesh");
        item.type = RenderItemType::SkinnedMesh;
        expect("ShadowSkinned", "ShadowSkinned");
        item.pass = RenderPass::World;
        item.cull = CullMode::Back;
        expect("Skinned", "SkinnedMesh_CW");
        item.blend = BlendMode::Alpha;
        expect("Skinned", "SkinnedMesh_Alpha_CW");
        item.frontFace = FrontFace::CCW;
        expect("Skinned", "SkinnedMesh_Alpha");
        item.blend = BlendMode::Additive;
        item.depthWrite = true;
        expect("Skinned", "SkinnedMesh");
        item.depthWrite = false;
        expect("Skinned", "SkinnedMesh_Add");

        item.type = RenderItemType::Sprite;
        item.pass = RenderPass::UI;
        expect("Sprite", "Sprite_Add");
        item.blend = BlendMode::Alpha;
        expect("Sprite", "Sprite");
        item.type = RenderItemType::UnlitQuad;
        item.pass = RenderPass::World;
        item.blend = BlendMode::Opaque;
        item.depthWrite = true;
        expect("UnlitQuad", "UnlitQuad_Mask");
        item.depthWrite = false;
        item.blend = BlendMode::Additive;
        expect("UnlitQuad", "UnlitQuad_Add");
        item.type = RenderItemType::Particle;
        item.blend = BlendMode::Alpha;
        expect("Particle", "Particle_Alpha");
        item.type = RenderItemType::UnlitMesh;
        item.cull = CullMode::Back;
        expect("UnlitQuad", "UnlitMesh_CullBack");
        item.type = RenderItemType::Debug;
        expect("UnlitWire", "UnlitWire_NoDepthWrite");
        item.type = RenderItemType::Overlay;
        expect("WeatherOverlay", "WeatherOverlay");
        item.type = RenderItemType::Surface;
        expect("RenderSurface", "RenderSurface");
        item.type = RenderItemType::SkyDome;
        expect("SkyDome", "SkyDome");
        item.type = RenderItemType::Ocean;
        expect("Ocean", "Ocean");
        item.type = RenderItemType::PointCloud;
        expect("PointCloud", "PointCloud");

        item.type = RenderItemType::Sprite;
        if (!RenderBackendState::Get().IsVK())
        {
            const auto custom = renderer->GetDrawPipeline(item, "UnlitQuad");
            CHECK(custom.IsValidGL() && custom.ptrGLShader == renderer->GetPipelineHandle("UnlitQuad").ptrGLShader);
        }
#if TOY_ENABLE_OPENGL
        if (!RenderBackendState::Get().IsVK())
        {
            auto checkUniform = [&](const char* program, const char* name, GLenum type) {
                auto* shader = renderer->GetPipelineHandle(program).ptrGLShader;
                CHECK(shader);
                shader->SetActive();
                GLint id = 0;
                glGetIntegerv(GL_CURRENT_PROGRAM, &id);
                GLuint index = GL_INVALID_INDEX;
                glGetUniformIndices(id, 1, &name, &index);
                CHECK(index != GL_INVALID_INDEX);
                GLint actual = 0;
                glGetActiveUniformsiv(id, 1, &index, GL_UNIFORM_TYPE, &actual);
                CHECK(static_cast<GLenum>(actual) == type);
            };
            for (auto name : {"Sprite", "UnlitQuad", "UnlitWire", "RenderSurface", "Particle"})
            {
                checkUniform(name, glsl::Draw::TintOpacity, GL_FLOAT_VEC4);
            }
            checkUniform("Particle", glsl::Draw::CameraRightSize, GL_FLOAT_VEC4);
            checkUniform("Particle", glsl::Draw::CameraUpLifeMax, GL_FLOAT_VEC4);
            checkUniform("Fade", glsl::Draw::ColorOpacity, GL_FLOAT_VEC4);
            checkUniform("Sprite", glsl::Draw::UVRect, GL_FLOAT_VEC4);
            checkUniform("Mesh", glsl::Draw::MeshOpacity, GL_FLOAT);
        }
#endif
        item.pass = RenderPass::Shadow;
        CHECK(!renderer->GetDrawPipeline(item).IsValid());
    }

    // 音声デバイスを使える環境でのみ実行する。再生音量はどちらもゼロ。
    void CheckSoundLifetime()
    {
        CHECK(alcGetCurrentContext());
        auto* assets = GetAssetManager();
        auto* actor = GetActorManager()->Create<toy::Actor>();
        auto* audioSystem = GetAudioSystem();
        assets->Mount("AudioTest", std::filesystem::path(__FILE__).parent_path().parent_path()
            .parent_path() / "Game/OniTaiji/KitGear");
        const char* song = "BGM/MusMus-BGM-112.ogg";
        auto track = assets->GetMusic("AudioTest", "BGM/MusMus-BGM-112.ogg");
        CHECK(track);
        toy::MusicDecoder first, second;
        CHECK(first.Open(track->GetFilePath()) && second.Open(track->GetFilePath()));
        alignas(short) unsigned char head[4096], next[4096];
        CHECK(first.ReadChunk(head, sizeof(head)) == sizeof(head));
        CHECK(first.ReadChunk(next, sizeof(next)) == sizeof(next));
        CHECK(second.ReadChunk(next, sizeof(next)) == sizeof(next));
        CHECK(std::memcmp(head, next, sizeof(head)) == 0);
        first.Rewind();
        CHECK(first.ReadChunk(next, sizeof(next)) == sizeof(next));
        CHECK(std::memcmp(head, next, sizeof(head)) == 0);
        CHECK(audioSystem->PlayMusic(toy::MusicLayer::Scene, "AudioTest", song, {.volume = 0, .fadeInSec = 1}));
        CHECK(audioSystem->PlayMusic(toy::MusicLayer::Scene, "AudioTest", song, {.volume = 0}));
        CHECK(audioSystem->PlayMusic(toy::MusicLayer::Override, "AudioTest", song, {.volume = 0}));
        CHECK(audioSystem->PlayMusic(toy::MusicLayer::Preview, "AudioTest", song, {.volume = 0}));
        CHECK(audioSystem->IsPlaying(toy::MusicLayer::Preview));
        const auto nested = audioSystem->GetStats();
        CHECK(nested.ready && nested.preview.playing);
        CHECK(nested.scene.paused && nested.overrideTrack.paused);
        CHECK(nested.scene.file == "MusMus-BGM-112.ogg");
        CHECK(!audioSystem->PlayMusic(toy::MusicLayer::Preview, "AudioTest", "BGM/missing.ogg", {.volume = 0}));
        CHECK(audioSystem->GetStats().preview.playing);
        audioSystem->StopMusic(toy::MusicLayer::Preview);
        CHECK(!audioSystem->IsPlaying(toy::MusicLayer::Preview));
        CHECK(audioSystem->GetStats().overrideTrack.playing);
        audioSystem->StopMusic(toy::MusicLayer::Override);
        CHECK(audioSystem->GetStats().scene.playing);
        audioSystem->StopMusic(toy::MusicLayer::Scene);
        CHECK(audioSystem->GetStats().scene.file.empty());
        assets->Unmount("AudioTest");
        audioSystem->PlaySE3D(toy::Mount::ToyKit, "SE/Cast.wav", Vector3(1, 2, 3), {.volume = 0});
        auto sound = actor->CreateComponent<toy::SoundComponent>();
        sound->SetVolume(0);
        sound->SetSound(toy::Mount::ToyKit, "SE/Walk.wav");
        sound->SetLoop(true);
        audioSystem->SetSEEnabled(false);
        sound->Play();
        CHECK(!sound->IsPlaying());
        audioSystem->SetSEEnabled(true);
        sound->Play();
        audioSystem->SetSEEnabled(false);
        CHECK(sound->IsPlaying());
        audioSystem->SetSEEnabled(true);
        sound->Play();
        CHECK(sound->IsPlaying());
        CHECK(audioSystem->GetStats().components == 1);
        sound->Enable3DSound(true);
        actor->SetPosition(Vector3(2, 0, 1));
        sound->OnUpdate(0);
        sound->Enable3DSound(false);
        CHECK(alGetError() == AL_NO_ERROR);
        auto effect = assets->GetSoundEffect(toy::Mount::ToyKit, "SE/Walk.wav");
        CHECK(effect);
        std::weak_ptr<toy::SoundEffect> bound = effect;
        effect.reset();
        assets->CollectUnused();
        CHECK(!bound.expired() && sound->IsPlaying());
        sound->Stop();
        CHECK(audioSystem->GetStats().components == 0);
        assets->CollectUnused();
        CHECK(bound.expired() && alGetError() == AL_NO_ERROR);

        GetAudioSystem()->PlaySE(toy::Mount::ToyKit, "SE/Cast.wav", {.volume = 0});
        bound = assets->GetSoundEffect(toy::Mount::ToyKit, "SE/Cast.wav");
        assets->UnloadData(toy::Mount::ToyKit);
        CHECK(!bound.expired());
    }

    void InitGame() override
    {
        CheckPipelines();
        if (std::getenv("TOY_TEST_AUDIO_LIFETIME"))
        {
            CheckSoundLifetime();
        }
        // 外部参照が残る間は回収せず、最後の参照を外した次の回収でのみ破棄する。
        toy::AssetManager images;
        auto rounded = images.GetRoundedRectTexture(4, 6);
        CHECK(rounded && rounded == images.GetRoundedRectTexture(4, 4));
        CHECK(images.GetWhite1x1Texture() && images.GetSoftShadowTexture());
        const auto stats = images.GetStats();
        CHECK(stats.textures == 3 && stats.unused == 2);
        CHECK(stats.hits == 1 && stats.misses == 3 && stats.failures == 0);
        CHECK(images.CollectUnused() == 2);
        std::weak_ptr<toy::Texture> held = rounded;
        rounded.reset();
        CHECK(images.CollectUnused() == 1 && held.expired());
        CHECK(images.GetStats().textures == 0 && images.GetStats().hits == 1);

        capture.rt = GetRenderer()->CreateRenderTarget();
        CHECK(capture.rt && capture.rt->Create(256, 256));
        capture.view = Matrix4::CreateLookAt(Vector3(0, 4, -9), Vector3(0, 1, 0), Vector3(0,1,0));
        capture.proj = GetRenderer()->GetProjectionMatrix();
        GetRenderer()->SetViewMatrix(capture.view);
        const float positions[] = {-1,0,0, 1,0,0, 0,2,0};
        const float normals[] = {0,0,-1, 0,0,-1, 0,0,-1};
        const float uv[] = {0,0, 1,0, 0,1};
        const unsigned indices[] = {0,2,1, 0,1,2};
        auto geo = std::make_shared<toy::VertexArray>(3, positions, normals, uv, 6, indices);
        shared = std::make_shared<toy::Material>();
        shared->SetOverrideColor(true, Vector3(1,0,0));
        for (int i = 0; i < 3; ++i)
        {
            auto* actor = GetActorManager()->Create<toy::Actor>();
            actor->SetPosition(Vector3(2*i-2, 1, 0));
            auto* mesh = actor->CreateComponent<toy::MeshComponent>(100+i);
            CHECK(mesh->SetGeometry(geo, shared));
            if (i == 1)
            {
                // Separate the two faces so the inflated outline does not fight the front for depth.
                const float faces[] = {-1,0,-0.1f, 1,0,-0.1f, 0,2,-0.1f,
                                       -1,0, 0.1f, 1,0, 0.1f, 0,2, 0.1f};
                const float faceNormals[] = {0,0,-1, 0,0,-1, 0,0,-1, 0,0,1, 0,0,1, 0,0,1};
                const float faceUV[] = {0,0, 1,0, 0,1, 0,0, 1,0, 0,1};
                const unsigned faceIndices[] = {0,1,2, 3,5,4};
                auto shell = std::make_shared<toy::VertexArray>(6, faces, faceNormals, faceUV, 6, faceIndices);
                CHECK(mesh->SetGeometry(shell, shared));
                outlined = mesh;
                mesh->SetContourColor(Vector3(0,1,0));
                mesh->SetContourFactor(1.1f);
            }
        }
        const unsigned ids[12]{};
        const float weights[] = {1,0,0,0, 1,0,0,0, 1,0,0,0};
        for (int i : {-1, 1})
        {
            auto* actor = GetActorManager()->Create<toy::Actor>();
            actor->SetPosition(Vector3(4*i, 1, 0));
            auto* probe = actor->CreateComponent<ProbeMesh>(110);
            CHECK(probe->SetGeometry(geo, shared));
            probe->SetEnableShadow(false);
            if (i > 0)
            {
                probe->skin = std::make_shared<toy::VertexArray>(3, positions, normals, uv, ids, weights, 6, indices);
            }
        }
    }
    void UpdateGame(float) override
    {
        GetRenderer()->RequestSceneCapture(capture);
        ++frame;
        using toy::GpuProfileMode;
        auto* renderer = GetRenderer();
        if (frame == 1)
        {
            CHECK(renderer->GetGpuProfile().mode == GpuProfileMode::Off);
            renderer->SetGpuProfileMode(GpuProfileMode::Passes);
        }
        // Reuse a target while keeping both capture labels distinct.
        if (frame < 8)
        {
            renderer->RequestSceneCapture(capture);
        }
        if (frame == 8)
        {
            const auto& profile = renderer->GetGpuProfile();
            if (profile.capability != GpuProfileMode::Off)
            {
                const auto& sample = profile.latest;
                CHECK(sample.frame && sample.frame <= profile.frame);
                CHECK(sample.ms >= 0 && sample.ms < 60000);
                CHECK((sample.count > 0) == (profile.mode == GpuProfileMode::Passes));
                if (profile.mode == GpuProfileMode::Passes)
                {
                    CHECK(sample.count >= 2);
                    CHECK(sample.passes[0].index == 0 && sample.passes[1].index == 1);
                }
                std::cout << "GPU " << sample.ms << " ms, missed " << profile.missed << std::endl;
                for (unsigned i = 0; i < sample.count; ++i)
                {
                    std::cout << sample.passes[i].name << " " << sample.passes[i].ms << std::endl;
                }
            }
            renderer->SetGpuProfileMode(GpuProfileMode::Off);
            CHECK(!profile.latest.frame);
        }
        if (frame == 9)
        {
            renderer->SetGpuProfileMode(GpuProfileMode::Frame);
        }
        if (frame == 16)
        {
            const auto& profile = renderer->GetGpuProfile();
            if (profile.mode != GpuProfileMode::Off)
            {
                CHECK(profile.latest.frame && !profile.latest.count);
            }
            renderer->SetGpuProfileMode(GpuProfileMode::Passes);
        }
        if (frame == 4)
        {
            CHECK(shared->GetOverrideColor());
            outlined->SetDrawOrder(120);
        }
        if (frame == 8)
        {
            CHECK(GetRenderer()->GetDrawCallCount() >= 6);
            CHECK(GetRenderer()->GetRTTDrawCallCount() >= 6);
            std::cout << "persistent override " << shared->GetOverrideColor() << std::endl;
            CHECK(shared->GetOverrideColor() && shared->GetUniformColor().x == 1);
            CHECK(GetRenderer()->GetRenderStats().captureCount == 2);
            if (toy::RenderBackendState::Get().IsVK())
            {
                const auto& vk = renderer->GetRenderStats().vk;
                std::cout << "VK pipeline binds=" << vk.pipelineBindCount << " skipped=" << vk.pipelineBindSkips
                          << " descriptor binds=" << vk.descriptorBindCount << " descriptor skips=" << vk.descriptorBindSkips
                          << " vertex binds=" << vk.vertexBindCount << " vertex skips=" << vk.vertexBindSkips
                          << " index binds=" << vk.indexBindCount << " index skips=" << vk.indexBindSkips
                          << " palette uploads=" << vk.paletteUploads
                          << " bytes=" << vk.paletteUploadBytes << " hits=" << vk.paletteCacheHits << std::endl;
                CHECK(vk.pipelineBindCount && vk.pipelineBindSkips && vk.descriptorBindCount);
                CHECK(vk.descriptorBindSkips && vk.vertexBindSkips && vk.indexBindSkips);
                CHECK(vk.paletteUploads == 1 && vk.paletteUploadBytes == sizeof(Matrix4));
                CHECK(vk.paletteCacheHits >= 1);
            }
            shared->SetOverrideColor(false, Vector3(0,0,0));
            directionalDraws = renderer->GetRenderStats().shadowDrawCallCount;
            auto* lamp = GetActorManager()->Create<toy::Actor>();
            lamp->SetPosition(Vector3(0, 5, 0));
            spot = lamp->CreateComponent<toy::SpotLightComponent>();
            spot->SetLocalDirection(Vector3(0, -1, 0));
            spot->SetCastShadow(true);
        }
        if (frame == 9 && renderer->IsShadowEnabled())
        {
            CHECK(renderer->GetRenderStats().shadowDrawCallCount > directionalDraws);
            spot->SetCastShadow(false);
        }
        if (frame == 10 && renderer->IsShadowEnabled())
        {
            CHECK(renderer->GetRenderStats().shadowDrawCallCount == directionalDraws);
            spot->SetCastShadow(true);
        }
        if (frame == 12)
        {
            auto map = std::make_shared<toy::Texture>();
            const unsigned char pixel[] = {255, 127, 0, 255};
            CHECK(map->CreateFromPixels(pixel, 1, 1, true));
            shared->SetDiffuseMap(map);
            shared->SetUseTexture(false);
        }
        // Keep the capture alive through both post targets and swapchain changes.
        using toy::PostEffectType;
        if (frame == 10)
        {
            GetRenderer()->SetPostEffect({{}, {PostEffectType::Sepia}});
        }
        if (frame == 13)
        {
            GetRenderer()->SetPostEffect({{PostEffectType::CRT}});
        }
        if (frame == 15)
        {
            GetRenderer()->SetPostEffect({});
        }
        if (frame == 16)
        {
            shared->SetUseTexture(true);
        }
        if (frame == 17)
        {
            GetRenderer()->SetPostEffect({{PostEffectType::Sepia}, {PostEffectType::CRT}});
        }
        if (frame == 18)
        {
            CHECK(SDL_SetWindowSize(GetSDLWindow(), 1024, 576));
        }
        if (frame == 20)
        {
            CHECK(SDL_SetWindowSize(GetSDLWindow(), 960, 540));
        }
        if (frame == 22)
        {
            GetRenderer()->SetVSync(!GetRenderer()->IsVSyncEnabled());
        }
        if (frame == 24)
        {
            GetRenderer()->SetPostEffect({});
        }
        if (frame == 25)
        {
            CheckPipelines();
        }
        if (frame == 26)
        {
            SDL_Event quit{};
            quit.type = SDL_EVENT_QUIT;
            CHECK(SDL_PushEvent(&quit));
        }
    }
    void ShutdownGame() override { capture.rt.reset(); shared.reset(); }
};
}

int main(int argc, char** argv)
{
    if (argc > 1)
    {
        toy::RenderBackendState::Get().Set(toy::ParseRenderBackend(argv[1]));
    }
    MaterialSmoke app;
    const auto shared = std::filesystem::absolute("ToyKit/Assets");
    app.GetAssetManager()->Mount(toy::Mount::ToyKit, shared);
    CHECK(app.Initialize());
    CHECK(app.GetAssetManager()->ResolvePath(toy::Mount::ToyKit, {}) == shared);
    app.RunLoop();
    app.Shutdown();
    CHECK(app.frame >= 26);
}
