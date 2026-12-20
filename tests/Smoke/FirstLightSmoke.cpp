#include "Render/IRenderer.h"
#include "TestSupport.h"
#include "../../Game/FirstLight/GpuCosmos.h"
#if TOY_ENABLE_OPENGL
#include "Render/GL/GLTextureGPU.h"
#include "../../Game/FirstLight/GLStarlight.h"
#endif
#include "Asset/Material/Texture.h"
#include "Asset/AssetManager.h"
#include "Render/RenderBackendState.h"
#include <cmath>
#include <iostream>

namespace {
using namespace firstlight;

struct Stats
{
    double radius{}, thickness{};
    std::array<int, 64> shells{};
    explicit Stats(const Cosmos& c)
    {
        CHECK(c.stars.size() == Cosmos::Count);
        for (const auto& s : c.stars)
        {
            CHECK(std::isfinite(s.p.norm2()) && std::isfinite(s.v.norm2()));
            const float r = std::sqrt(s.p.norm2());
            radius += r;
            thickness += s.p.z*s.p.z;
            ++shells[std::min(63, int(r*64))];
        }
        radius /= Cosmos::Count;
        thickness = std::sqrt(thickness / Cosmos::Count);
    }
};

// FirstLight の描画と更新を自動で進め、動作確認に必要な結果を収集する。
class Smoke final : public toygen::App
{
    Cosmos cpu, snapshot;
    std::optional<GpuCosmos> gpu;
    int step{};
    static constexpr auto Pending=UINT32_MAX;
    std::shared_ptr<uint32_t> visible=std::make_shared<uint32_t>(Pending);
    unsigned expectedVisible{};
    void InitGame() override
    {
        if(!toy::RenderBackendState::Get().IsVK())
        {
            cpu.reset(42);
            return;
        }
        GetAssetManager()->Mount(toy::Mount::Shaders, "Fixtures/FirstLight");
        AddOrbitCamera({}).Aim(Vector3::Zero);
        gpu.emplace(AddComputeProgram("Galaxy.comp", 4, sizeof(GpuCosmos::Params)).value());
        cpu.reset(42);
        snapshot = cpu;
        gpu->upload(snapshot);
    }

    void compare()
    {
        gpu->download(snapshot);
        Stats a(cpu), b(snapshot);
        double distance = 0;
        for (unsigned i=0; i<a.shells.size(); ++i)
        {
            distance += std::abs(a.shells[i] - b.shells[i]);
        }
        distance /= 2*Cosmos::Count;
        float maxError = 0;
        for (int i=0; i<Cosmos::Count; ++i)
        {
            const auto& x = cpu.stars[i];
            const auto& y = snapshot.stars[i];
            maxError = std::max({maxError, std::sqrt((x.p-y.p).norm2()), std::sqrt((x.v-y.v).norm2())});
            CHECK(x.brightness == y.brightness && x.tint == y.tint);
        }
        std::cout << "step " << step << " maxError " << maxError << " radius " << a.radius
                  << "/" << b.radius << " RMS z " << a.thickness << "/" << b.thickness
                  << " histogram TV " << distance << " clouds " << cpu.clouds.size()
                  << "/" << snapshot.clouds.size() << std::endl;
        if (step <= 204)
        {
            CHECK(maxError < .0001f);
        }
        CHECK(std::abs(a.radius-b.radius) < .02 && std::abs(a.thickness-b.thickness) < .01);
        CHECK(distance < .08);
        CHECK(cpu.clouds.size() == snapshot.clouds.size());
    }

#if TOY_ENABLE_OPENGL
    void checkOpenGL()
    {
        GLStarlight renderer;
        Starlight reference;
        toy::Texture frame;
        std::vector<unsigned char> pixels(Starlight::W*Starlight::H*4);
        CHECK(frame.LoadFromMemory(pixels.data(),Starlight::W,Starlight::H));
        for(int target:{0,480,880,881})
        {
            while(step<target && step<880)
            {
                cpu.advance();
                ++step;
            }
            const bool arms=target!=881;
            const float zoom=arms ? 1.f : 1.7f;
            const float pitch=arms ? .82f : .12f;
            const auto* expected=reference.render(cpu,.25f,pitch,zoom,arms);
            const auto count=renderer.render(cpu,.25f,pitch,zoom,arms,toy::GLTextureGPU::NativeID(frame));
            CHECK(count==reference.visibleStars);
            GLint previous{};
            glGetIntegerv(GL_TEXTURE_BINDING_2D,&previous);
            glBindTexture(GL_TEXTURE_2D,toy::GLTextureGPU::NativeID(frame));
            glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
            glBindTexture(GL_TEXTURE_2D,previous);
            CHECK(glGetError()==GL_NO_ERROR);
            double error=0;
            for(size_t i=0;i<pixels.size();++i)
            {
                error+=std::abs(int(expected[i])-pixels[i]);
            }
            error/=Starlight::W*Starlight::H*3;
            std::cout<<"GL step "<<step<<" RGB mean error "<<error<<std::endl;
            CHECK(error<.1);
        }
    }

#endif
    void UpdateGame(float) override
    {
        if (step >= 880)
        {
            return;
        }
        if (step == 0)
        {
            GetRenderer()->SetGpuProfileMode(toy::GpuProfileMode::Passes);
        }
#if TOY_ENABLE_OPENGL
        if(!gpu)
        {
            checkOpenGL();
        }
        else
#endif
        {
            for (int i=0; i<5; ++i)
            {
                cpu.advance();
                gpu->advance(snapshot);
                ++step;
                if (step==201 || step==204 || step==480 || step==880)
                {
                    const auto frame = GetRenderer()->GetGpuProfile().frame;
                    compare();
                    CHECK(GetRenderer()->GetGpuProfile().frame == frame);
                    if (step==204)
                    {
                        gpu->upload(snapshot);
                    }
                }
            }
        }
        if(gpu && (step==480 || step==880))
        {
            const toygen::OrbitView view{.yaw=.25f,.pitch=.82f,.distance=10.f};
            gpu->render(snapshot,true,view,false);
            std::vector<uint32_t> image(Starlight::W*Starlight::H);
            if(step==480)
            {
                gpu->sampleVisible(visible);
            }
            gpu->readImage(image);
            Starlight reference;
            const auto* expected=reference.render(snapshot,view.yaw,view.pitch,1.f);
            const auto* actual=reinterpret_cast<const unsigned char*>(image.data());
            if(step==480)
            {
                expectedVisible=reference.visibleStars;
            }
            else
            {
                std::cout<<"Visible stars at T+12 "<<*visible<<" / "<<expectedVisible<<std::endl;
                CHECK(expectedVisible>0 && expectedVisible<Cosmos::Count);
                CHECK(*visible==expectedVisible);
            }
            double error=0;
            for(size_t i=0;i<image.size()*4;++i)
            {
                error+=std::abs(int(expected[i])-actual[i]);
            }
            error/=image.size()*3;
            std::cout<<"RGB mean error "<<error<<std::endl;
            CHECK(error<.1);
        }
        if (step == 880)
        {
            SDL_Event quit{};
            quit.type = SDL_EVENT_QUIT;
            CHECK(SDL_PushEvent(&quit));
        }
    }
  public:
    bool Complete() const { return step == 880; }
};
}

int main(int argc,char** argv)
{
    toy::RenderBackendState::Get().Set(argc>1 ? toy::ParseRenderBackend(argv[1]) : toy::RenderBackendType::Vulkan);
    Smoke game;
    if (!game.Initialize())
    {
        return 1;
    }
    game.RunLoop();
    game.Shutdown();
    return game.Complete() ? 0 : 1;
}
