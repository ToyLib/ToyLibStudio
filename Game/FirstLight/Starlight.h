#pragma once
#include "Cosmos.h"
#include <thread>
#include <array>

namespace firstlight {

// Additive point light in three bands, plus a lower-resolution gas halo.
class Starlight {
    struct Light { float red=0,green=0,blue=0; };
    struct Distant { int x, y; float light; };
    static constexpr int Down=4;
public:
    static constexpr int W=1280, H=720;
private:
    static constexpr int w=W/Down,h=H/Down;
    std::vector<Light> points, haze, temp;
    std::vector<Distant> sky;
    std::vector<unsigned char> image;
    unsigned char response[8192]{};

    static void add(Light& dst, Light color, float k)
    {
        dst.red+=color.red*k;
        dst.green+=color.green*k;
        dst.blue+=color.blue*k;
    }

    static void spot(Light* dest,int stride,float x,float y,Light c,float k)
    {
        const int i=int(x),j=int(y);
        float a=x-i,b=y-j;
        dest+=j*stride+i;
        add(dest[0],c,k*(1-a)*(1-b));
        add(dest[1],c,k*a*(1-b));
        add(dest[stride],c,k*(1-a)*b);
        add(dest[stride+1],c,k*a*b);
    }

    static void blur(const Light* src,Light* dst,int stride,int radius)
    {
        const float factor=1.f/(2*radius+1);
        const int dy=stride==1?0:radius,dx=stride==1?radius:0;
        for(int y=dy;y<h-dy;++y)
        {
            for(int x=dx;x<w-dx;++x)
            {
                const int i=y*w+x;
                Light sum;
                for(int j=-radius;j<=radius;++j)
                {
                    add(sum,src[i+j*stride],factor);
                }
                dst[i]=sum;
            }
        }
    }

    unsigned char expose(float v) const { return response[std::clamp(int(v*96),0,8191)]; }

public:
    static std::vector<Distant> background()
    {
        std::vector<Distant> sky;
        std::mt19937 rng(612);
        for(int i=0;i<1750;++i)
        {
            sky.push_back({int(rng()%(W-14))+7,int(rng()%(H-14))+7,.04f+(rng()%100)*.003f});
        }
        return sky;
    }

    Starlight():points(W*H),haze(w*h),temp(w*h),image(W*H*4,255)
    {
        sky=background();
        for(int i=0;i<8192;++i)
        {
            response[i]=static_cast<unsigned char>(255.f*i/(i+96));
        }
    }

    // Both renderers use the same stellar population, heat and spiral modulation.
    template<class Emit>
    static void emitStars(const Cosmos& cosmos, bool arms, Emit emit)
    {
        const float t=cosmos.time();
        const float disk=std::clamp((t-10)*.085f,0.f,1.f);
        const float wave=arms ? std::clamp((t-16)*.11f,0.f,1.f) : 0.f;
        const float flash=std::max(0.f,1-t*.44f);
        const float scale=cosmos.scale()*(276+268*disk);
        for (const Star& star:cosmos.stars)
        {
            Vec p=star.p;
            const float r=std::sqrt(p.x*p.x+p.y*p.y);
            // Two rotating density ridges light up young blue stars. This changes
            // emissivity, never the simulated positions or orbital velocities.
            float ridge=0;
            if(wave>0)
            {
                const float angle=2*std::atan2(p.y,p.x)+5.7f*std::log(r+.06f)-.44f*t;
                const float band=.5f+.5f*std::cos(angle+.29f*std::sin(r*21+t*.2f));
                ridge=band*band*band*band;
            }
            const float heat=std::max(flash,disk*std::clamp(1.34f-5.9f*r,0.f,1.f));
            const float m=star.tint;
            Light c={.23f+.33f*m,.45f+.35f*m,1.1f};
            if(m<.14f)
            {
                c={1.14f,.16f,.42f};
            }
            if(m>.92f)
            {
                c={1,.85f,.56f};
            }
            const float fade=1-heat;
            c={c.red*fade+heat*1.48f,c.green*fade+heat*.78f,c.blue*fade+heat*.32f};
            const float weight=1+wave*fade*(3.5f*ridge-.78f);
            const float k=star.brightness*weight*(.83f+.17f*std::cos(t*(1+m)+128*m));
            emit(star,scale,c,k,heat);
        }
    }

    template<class Emit>
    static void project(const Cosmos& cosmos,float yaw,float pitch,float zoom,bool arms,Emit emit)
    {
        const float sy=std::sin(yaw),cy=std::cos(yaw),sp=std::sin(pitch),cp=std::cos(pitch);
        emitStars(cosmos,arms,[&](const Star& star,float scale,Light c,float k,float heat) {
            const Vec p=star.p;
            const float depth=p.x*sy+p.y*cy;
            const float size=zoom*scale/std::max(.6f,1.f+.17f*(depth*cp+p.z*sp));
            const float x=W*.5f+size*(p.x*cy-p.y*sy);
            const float y=H*.5f-size*(depth*sp-p.z*cp);
            if(x<8 || y<8 || x>=W-8 || y>=H-8)
            {
                return;
            }
            emit(x,y,c,k,heat,star.brightness>5);
        });
    }

    unsigned visibleStars{};
    const unsigned char* render(const Cosmos& cosmos,float yaw,float pitch,float zoom,bool arms=true)
    {
        visibleStars=0;
        std::fill(points.begin(),points.end(),Light{});
        std::fill(haze.begin(),haze.end(),Light{});
        for(const auto& star:sky)
        {
            const float v=star.light*1.42f;
            add(points[star.y*W+star.x],{.68f,.83f,1.f},v);
        }
        project(cosmos,yaw,pitch,zoom,arms,[&](float x,float y,Light c,float k,float heat,bool bright) {
            ++visibleStars;
            spot(points.data(),W,x,y,c,k*2.05f);
            spot(haze.data(),w,x/Down,y/Down,c,k*(.57f-.19f*heat));
            if(bright)
            {
                Light* center=points.data()+int(y)*W+int(x);
                for(int d=1;d<=6;++d)
                {
                    const float v=.09f*k/(d*d);
                    add(center[d],c,v); add(center[-d],c,v);
                    add(center[d*W],c,v); add(center[-d*W],c,v);
                }
            }
        });
        blur(haze.data(),temp.data(),1,2);
        blur(temp.data(),haze.data(),w,2);
        blur(haze.data(),temp.data(),1,3);
        blur(temp.data(),haze.data(),w,3);
        // Tone map independent strips of the exposure in parallel.
        auto compose=[&](int first,int end) {
            for(int y=first;y<end;++y)
            {
                auto* dst=image.data()+y*W*4;
                const Light* row=haze.data()+std::min(h-2,y/Down)*w;
                const float b=float(y%Down)/Down;
                const auto* src=points.data()+y*W;
                for(int x=0;x<W;++x,dst+=4)
                {
                    const Light* fog=row+std::min(w-2,x/Down);
                    const float a=float(x%Down)/Down;
                    Light light=src[x];
                    add(light,fog[0],(1-a)*(1-b));
                    add(light,fog[1],a*(1-b));
                    add(light,fog[w],(1-a)*b);
                    add(light,fog[w+1],a*b);
                    dst[0]=expose(.019f+light.red);
                    dst[1]=expose(.028f+light.green);
                    dst[2]=expose(.061f+light.blue);
                }
            }
        };
        std::array<std::thread,3> workers;
        for(int i=0;i<3;++i)
        {
            workers[i]=std::thread(compose,i*H/4,(i+1)*H/4);
        }
        compose(3*H/4,H);
        for(auto& worker:workers)
        {
            worker.join();
        }
        return image.data();
    }
};
} // namespace firstlight
