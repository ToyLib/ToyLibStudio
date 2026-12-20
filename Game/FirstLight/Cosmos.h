#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

namespace firstlight {

struct Vec {
    float x=0, y=0, z=0;
    Vec operator+(Vec b) const { return {x+b.x,y+b.y,z+b.z}; }
    Vec operator-(Vec b) const { return {x-b.x,y-b.y,z-b.z}; }
    Vec operator*(float f) const { return {x*f,y*f,z*f}; }
    float norm2() const { return x*x+y*y+z*z; }
};
struct Star { Vec p,v; float brightness, tint; };
struct Cloud { Vec p,v; float mass; };

// Dimensionless toy model. The 3-D particle field supplies a spherical mean
// field; gas overdensities are separate softened masses, not per-star pairs.
class Cosmos {
    friend class GpuCosmos;
    static constexpr int Shells = 256;
    static constexpr float G = .021f;
    static constexpr float Core = .095f;
    float gravity[Shells]{};
    int steps = 0;
    float nucleus = .05f;

    int shell(float r) const { return std::min(Shells-1, int(r*128)); }
    static float softened(float r2) { return G/(r2*std::sqrt(r2)); }

    void field()
    {
        int counts[Shells]{};
        for (const auto& s : stars)
        {
            ++counts[shell(std::sqrt(s.p.norm2()))];
        }
        float enclosed = 0;
        for (int i=0; i<Shells; ++i)
        {
            const float r = (i+.5f)/128;
            // A diffuse halo plus the gas interior to this shell and captured clouds.
            enclosed += counts[i]*(.38f/Count);
            gravity[i] = (nucleus+enclosed)*softened(r*r+Core*Core)
                       + .56f*softened(r*r+.25f);
        }
    }

    Vec force(Vec p, float central) const
    {
        Vec a = p*(-central);
        for (const Cloud& c : clouds)
        {
            const Vec d = c.p-p;
            a = a + d*(c.mass*softened(d.norm2()+.0064f));
        }
        return a;
    }

public:
    static constexpr int Count = 36000;
    static constexpr float Step = 1.f/40;
    static constexpr float Expansion = 5;
    std::vector<Star> stars;
    std::vector<Cloud> clouds;
    float time() const { return steps*Step; }
    float scale() const
    {
        const float t = std::max(0.f,1-time()/Expansion);
        return 1-.975f*t*t*t;
    }

    void reset(unsigned seed)
    {
        steps=0;
        nucleus=.05f;
        std::mt19937 rng(seed);
        std::uniform_real_distribution<float> uniform(0,1);
        std::normal_distribution<float> normal(0,1);
        auto u=[&]{return uniform(rng);};
        auto noise=[&]{return Vec{normal(rng),normal(rng),normal(rng)};};
        clouds.clear();
        stars.clear();
        stars.reserve(Count);
        for (int i=0;i<9;++i)
        {
            float a = (i+.7f*u())*6.283185f/9;
            float r = .34f+.63f*u();
            Vec p{r*std::cos(a),r*std::sin(a),.33f*normal(rng)};
            Vec v=Vec{-p.y,p.x,0}*(.10f+.048f*u())+noise()*.018f;
            clouds.push_back({p,v,.019f+.026f*u()});
        }
        for (int i=0;i<Count;++i)
        {
            const auto& c=clouds[i%clouds.size()];
            Vec p=c.p+noise()*(.065f+.16f*u());
            Vec v=c.v+noise()*.027f;
            if (i%3==0)
            {
                p=noise()*.52f;
                v=Vec{-p.y,p.x,0}*.122f+noise()*.038f;
            }
            float light=u();
            stars.push_back({p,v,.26f+light*light*light*1.65f+(u()<.008f?6.f:0.f),u()});
        }
        field();
    }

    void advance()
    {
        ++steps;
        if (time()<=Expansion)
        {
            return;
        }
        if (steps%4==0)
        {
            field();
        }
        // Kick all clouds before drifting, so pair forces see the same positions.
        for (Cloud& c : clouds)
        {
            float g=gravity[shell(std::sqrt(c.p.norm2()))];
            c.v=c.v+(force(c.p,g)-c.v*.155f)*Step;
        }
        const float settling=std::clamp((time()-12)*.1f,0.f,1.f);
        for (auto& s:stars)
        {
            Vec& p=s.p;
            Vec& v=s.v;
            const float r=std::sqrt(p.norm2());
            const float g=gravity[shell(r)];
            Vec a=force(p,g);
            // Radiative cooling and collisions dissipate radial and vertical
            // motion. Gas mixes towards the local circular velocity.
            const float inv=1/std::sqrt(p.x*p.x+p.y*p.y+.0004f);
            const float radial=(p.x*v.x+p.y*v.y)*inv;
            const float mixing=.031f+.12f*settling;
            const float omega=std::sqrt(g);
            a.x-=.24f*radial*p.x*inv+mixing*(v.x+p.y*omega);
            a.y-=.24f*radial*p.y*inv+mixing*(v.y-p.x*omega);
            a.z-=(.32f-.30f*settling)*v.z+.042f*p.z;
            v=v+a*Step;
            p=p+v*Step;
        }
        for (auto& c:clouds)
        {
            c.p=c.p+c.v*Step;
        }
        std::erase_if(clouds,[&](const Cloud& c){
            if (c.p.norm2()>.011f)
            {
                return false;
            }
            nucleus+=c.mass;
            return true;
        });
    }
};
} // namespace firstlight
