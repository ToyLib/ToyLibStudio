#pragma once
#include "Starlight.h"
#include <bit>
#include "ToyGen/ToyGen.h"
#include <stdexcept>

namespace firstlight {

// Cosmos keeps the fixed-step clock in both modes. Its particle arrays are
// snapshots only while GPU execution is active.
class GpuCosmos
{
    enum Pass : uint32_t { Clear, Histogram, Gravity, MoveStars, MoveClouds,
                           ClearLight, Illuminate, BlurX, BlurY, BlurWideX, BlurWideY, Compose };
    struct Field
    {
        Cloud clouds[9];
        uint32_t count;
        float nucleus;
        float gravity[Cosmos::Shells];
        uint32_t counts[Cosmos::Shells];
        uint32_t visibleStars;
    };
    static_assert(sizeof(Star)==32 && sizeof(Cloud)==28 && offsetof(Field,gravity)==260);
    static_assert(sizeof(Field)==2312 && Cosmos::Count%4==0);
    static constexpr uint32_t Groups=(Cosmos::Count+63)/64;
    toygen::ComputeProgram program;
public:
    struct Params
    {
        Pass pass{};
        uint32_t count=Cosmos::Count;
        float dt=Cosmos::Step, time{}, scale{}, zoom{}, wave{}, sy{}, cy{}, sp{}, cp{};
    };
    static_assert(sizeof(Params)==44);

    explicit GpuCosmos(toygen::ComputeProgram kernel) : program(kernel) {}

    void upload(const Cosmos& cpu)
    {
        Field field{};
        field.count=static_cast<uint32_t>(cpu.clouds.size());
        std::copy(cpu.clouds.begin(),cpu.clouds.end(),field.clouds);
        field.nucleus=cpu.nucleus;
        std::copy_n(cpu.gravity,Cosmos::Shells,field.gravity);
        using Buffer=toygen::ComputeStorage;
        std::vector<uint32_t> energy(3*(Pixels+2*GasPixels));
        for(const auto& star:Starlight::background())
        {
            energy.push_back(star.y*Starlight::W+star.x);
            energy.push_back(std::bit_cast<uint32_t>(star.light*1.42f));
        }
        std::vector<uint32_t> rgba(Pixels);
        program.Reset({Buffer::Input<Star>(cpu.stars),Buffer::Input<Field>({&field,1}),
                       Buffer::Input<uint32_t>(energy),Buffer::Input<uint32_t>(rgba)});
        // On a mode change, preserve the field from the last fourth step.
        if (!cpu.steps)
        {
            rebuild();
        }
    }

    void download(Cosmos& cpu)
    {
        Field field{};
        program.Download({std::as_writable_bytes(std::span{cpu.stars}),
                          std::as_writable_bytes(std::span{&field,1})});
        if (field.count>9)
        {
            throw std::runtime_error("Invalid GPU cloud count");
        }
        cpu.clouds.assign(field.clouds,field.clouds+field.count);
        cpu.nucleus=field.nucleus;
        std::copy_n(field.gravity,Cosmos::Shells,cpu.gravity);
    }

    void advance(Cosmos& clock)
    {
        ++clock.steps;
        if (clock.time()<=Cosmos::Expansion)
        {
            return;
        }
        if (clock.steps%4==0)
        {
            rebuild();
        }
        program.Dispatch(Groups,Params{.pass=MoveStars,.time=clock.time()});
        program.Dispatch(1,Params{.pass=MoveClouds});
    }

    void render(const Cosmos& clock, bool arms, const toygen::OrbitView& view, bool cpuStars)
    {
        if(cpuStars)
        {
            program.Update(0,std::as_bytes(std::span{clock.stars}));
        }
        const float t=clock.time();
        const float disk=std::clamp((t-10)*.085f,0.f,1.f);
        program.Dispatch((Pixels+2*GasPixels)/64,Params{.pass=ClearLight});
        program.Dispatch(Groups,Params{.pass=Illuminate,.time=t,
            .scale=clock.scale()*(276+268*disk),.zoom=10.f/view.distance,
            .wave=arms ? std::clamp((t-16)*.11f,0.f,1.f) : 0.f,
            .sy=std::sin(view.yaw),.cy=std::cos(view.yaw),
            .sp=std::sin(view.pitch),.cp=std::cos(view.pitch)});
        for(auto pass:{BlurX,BlurY,BlurWideX,BlurWideY})
        {
            program.Dispatch(GasPixels/64,Params{.pass=pass});
        }
        program.Dispatch(Pixels/64,Params{.pass=Compose});
    }

    void sampleVisible(const std::shared_ptr<uint32_t>& result)
    {
        program.SampleCounter(1,offsetof(Field,visibleStars),result);
    }

    void present(const std::shared_ptr<toy::Texture>& frame) { program.CopyRGBA8(3,frame); }
    void readImage(std::span<uint32_t> pixels)
    {
        program.Download({{},{},{},std::as_writable_bytes(pixels)});
    }

private:
    static constexpr unsigned Pixels=Starlight::W*Starlight::H, GasPixels=Pixels/16;
    static_assert(Pixels==1280*720 && GasPixels%64==0);
    void rebuild()
    {
        program.Dispatch(Cosmos::Shells/64,Params{.pass=Clear});
        program.Dispatch(Groups,Params{.pass=Histogram});
        program.Dispatch(1,Params{.pass=Gravity});
    }
};

} // namespace firstlight
