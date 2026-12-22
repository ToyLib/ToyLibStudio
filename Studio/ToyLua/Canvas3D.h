#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

namespace toylua
{
struct Vec3
{
    double x, y, z;
    Vec3 operator+(Vec3 b) const { return {x+b.x,y+b.y,z+b.z}; }
    Vec3 operator-(Vec3 b) const { return {x-b.x,y-b.y,z-b.z}; }
    Vec3 operator*(double s) const { return {x*s,y*s,z*s}; }
    double dot(Vec3 b) const { return x*b.x+y*b.y+z*b.z; }
    Vec3 cross(Vec3 b) const { return {y*b.z-z*b.y,z*b.x-x*b.z,x*b.y-y*b.x}; }
    Vec3 unit() const { return *this * (1/std::sqrt(dot(*this))); }
};

struct Scene3D
{
    Vec3 eye{0,3,8}, target{};
    double yaw = 0;
    std::vector<double> depth;
    std::vector<uint8_t> floorMask;
    void clearDepth() { depth.clear(); floorMask.clear(); }
    void clear() { clearDepth(); yaw = 0; }
};

// Draw directly into the 2D canvas. Projected z is reciprocal view depth.
class Canvas3D
{
    static constexpr double nearZ = 0.05;
    Scene3D& scene;
    std::vector<uint32_t>& pixels;
    int w, h;
    Vec3 right, up, forward;
    double cs, sn;
    enum class Pass { Solid, Floor, Shadow } pass = Pass::Solid;
    double spacing = 0, radius = 0, opacity = 0;
    Vec3 contact{};
    bool square = false;
    const std::array<uint32_t,16>& palette;

    // Reconstruct local XZ from pixel center and reciprocal depth, including yaw.
    Vec3 local(int x, int y, double z) const
    {
        double scale = 2/(h*std::sqrt(3.0));
        Vec3 p = scene.eye + (forward + right*((x+0.5-w*0.5)*scale)
                              + up*((h*0.5-y-0.5)*scale))*(1/z);
        return {cs*p.x-sn*p.z,0,sn*p.x+cs*p.z};
    }
    uint32_t tint(uint32_t color, double factor) const
    {
        uint32_t rgb = color<16 ? palette[color] : color;
        uint32_t result = 0xff000000;
        for (int shift : {0,8,16})
            result |= uint32_t(((rgb>>shift)&255)*factor)<<shift;
        return result;
    }

    Vec3 view(Vec3 p) const
    {
        Vec3 v = Vec3{cs*p.x+sn*p.z,p.y,cs*p.z-sn*p.x} - scene.eye;
        return {v.dot(right),v.dot(up),v.dot(forward)};
    }
    Vec3 project(Vec3 v) const
    {
        double scale = h * std::sqrt(3.0) * 0.5 / v.z;
        return {w*0.5+v.x*scale,h*0.5-v.y*scale,1/v.z};
    }
    static Vec3 cut(Vec3 a, Vec3 b)
    {
        return a + (b-a)*((nearZ-a.z)/(b.z-a.z));
    }
    void plot(int x, int y, double z, uint32_t color)
    {
        int i = y*w+x;
        if (pass==Pass::Shadow)
        {
            // Only darken visible floor pixels once, without writing depth.
            if (!scene.floorMask[i]) return;
            Vec3 d = local(x,y,z)-contact;
            double dist = square ? std::max(std::abs(d.x),std::abs(d.z)) : std::hypot(d.x,d.z);
            double fade = std::clamp((1-dist/radius)*(square ? 3.0 : 1.35),0.0,1.0);
            if (fade>0)
            {
                pixels[i] = tint(pixels[i],1-opacity*fade);
                scene.floorMask[i] = 0;
            }
            return;
        }
        if (z < scene.depth[i]) return;
        if (!scene.floorMask.empty()) scene.floorMask[i] = pass==Pass::Floor;
        if (pass==Pass::Floor && spacing>0)
        {
            Vec3 p = local(x,y,z);
            double width = 2/(h*std::sqrt(3.0)*z);
            double dz = width*std::max(1.0,1/(z*std::max(0.001,std::abs(scene.eye.y))));
            double dist = std::min(std::abs(std::remainder(p.x,spacing))/width,
                                   std::abs(std::remainder(p.z,spacing))/dz);
            if (dist<1 && dz<spacing*0.5) color = tint(color,0.55+0.45*dist);
        }
        scene.depth[i] = z;
        pixels[i] = color;
    }
    void triangle(Vec3 a, Vec3 b, Vec3 c, uint32_t color)
    {
        Vec3 u = b-a, v = c-a;
        double area = u.x*v.y-u.y*v.x;
        if (std::abs(area)<1e-10) return;
        int x0 = std::max(0,int(std::floor(std::min({a.x,b.x,c.x}))));
        int x1 = std::min(w-1,int(std::ceil(std::max({a.x,b.x,c.x}))));
        int y0 = std::max(0,int(std::floor(std::min({a.y,b.y,c.y}))));
        int y1 = std::min(h-1,int(std::ceil(std::max({a.y,b.y,c.y}))));
        for (int y=y0; y<=y1; ++y)
            for (int x=x0; x<=x1; ++x)
            {
                double dx=x+0.5-a.x, dy=y+0.5-a.y;
                double s=(dx*v.y-dy*v.x)/area, t=(dy*u.x-dx*u.y)/area;
                if (s>=-1e-9 && t>=-1e-9 && s+t<=1.000000001)
                    plot(x,y,a.z+s*u.z+t*v.z,color);
            }
    }
public:
    Canvas3D(Scene3D& state, std::vector<uint32_t>& buffer, int width, int height, const std::array<uint32_t,16>& colors)
        : scene(state), pixels(buffer), w(width), h(height),
          cs(std::cos(state.yaw)), sn(std::sin(state.yaw)), palette(colors)
    {
        Vec3 dir = scene.target-scene.eye;
        forward = dir.dot(dir)>1e-20 ? dir.unit() : Vec3{0,0,-1};
        right = forward.cross({0,1,0});
        right = right.dot(right)>1e-20 ? right.unit() : Vec3{1,0,0};
        up = right.cross(forward).unit();
        scene.depth.resize(pixels.size());
    }
    void floor(double half, uint32_t color, double grid)
    {
        scene.floorMask.resize(pixels.size());
        pass = Pass::Floor;
        spacing = grid;
        face({-half,0,-half},{half,0,-half},{half,0,half},{-half,0,half},color);
        pass = Pass::Solid;
    }
    void shadow(Vec3 center, double extent, bool cube)
    {
        if (scene.floorMask.empty() || center.y<0 || center.y>=extent*3) return;
        pass = Pass::Shadow;
        square = cube;
        contact = {center.x,0,center.z};
        radius = extent*(cube ? 1.36 : 1.15);
        opacity = 0.7*(1-std::max(0.0,center.y-extent)/(2*extent));
        Vec3 x{radius,0,0}, z{0,0,radius};
        face(contact-x-z,contact+x-z,contact+x+z,contact-x+z,0);
        pass = Pass::Solid;
    }
    void line(Vec3 a, Vec3 b, uint32_t color)
    {
        a=view(a); b=view(b);
        if (a.z<nearZ && b.z<nearZ) return;
        if (a.z<nearZ) a=cut(a,b);
        if (b.z<nearZ) b=cut(b,a);
        a=project(a);
        Vec3 d=project(b)-a;
        // Clip in screen space to bound work even for very long lines.
        double lo=0, hi=1;
        auto clip = [&](double p,double delta,int limit) {
            if (delta==0) return p>=0 && p<limit;
            double l=-p/delta, r=(limit-p)/delta;
            lo=std::max(lo,std::min(l,r));
            hi=std::min(hi,std::max(l,r));
            return lo<=hi;
        };
        if (!clip(a.x,d.x,w) || !clip(a.y,d.y,h)) return;
        int steps=std::max(1,int(std::ceil((hi-lo)*std::max(std::abs(d.x),std::abs(d.y)))));
        for (int i=0; i<=steps; ++i)
        {
            Vec3 p=a+d*(lo+(hi-lo)*i/steps);
            if (p.x>=0 && p.x<w && p.y>=0 && p.y<h)
                plot(int(p.x),int(p.y),p.z,color);
        }
    }
    void face(Vec3 a, Vec3 b, Vec3 c, Vec3 d, uint32_t color)
    {
        Vec3 poly[6];
        int n=0;
        Vec3 prev=view(d);
        for (Vec3 p : {view(a),view(b),view(c),view(d)})
        {
            if ((prev.z<nearZ)!=(p.z<nearZ)) poly[n++]=project(cut(prev,p));
            if (p.z>=nearZ) poly[n++]=project(p);
            prev=p;
        }
        for (int i=2;i<n;++i) triangle(poly[0],poly[i-1],poly[i],color);
    }
};
}
