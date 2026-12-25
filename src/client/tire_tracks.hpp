#pragma once
#include "gl.hpp"
#include <deque>
#include <map>

namespace skybox {
// A single local pigment mask for the terrain pass. World-space tyre samples
// survive tangent-frame changes and require no network or persistence traffic.
class TireTracks {
    struct Contact {
        Vec wheel[2];
        bool earth[2]{};
        double time, distance;
    };
    struct Trail {
        Vec center{};
        double seen=0, distance=0, size=0;
        std::deque<Contact> path;
    };
    static constexpr int side=512;
    static constexpr double span=64., scale=side/span;
    std::map<uint32_t,Trail> trails;
    std::vector<uint8_t> pixels;
    Vec origin{}, window{};
    GLuint mask=0;
    double nextDraw=0;
    bool active=false;

    static bool earth(Vec point, const Planet& planet, const Blocks& blocks) {
        // Resting on even a thin layer of paving must leave the soil intact.
        for (const auto& slab : blocks) {
            if (slab.prop()) continue;
            Vec delta=point-slab.center, h=slab.halfExtents();
            if (delta.length2()>2.*h.length2()+.12) continue;
            Vec p=slab.axes.local(delta);
            if (fabs(p.x)<=h.x+.03 && fabs(p.z)<=h.z+.03 && fabs(p.y-h.y)<.20)
                return false;
        }
        const double height=sample(planet,unit(point)).height;
        return (!planet.ocean || height>.03) && fabs(point.length()-planet.radius-height)<.15;
    }
    void stamp(Vec a, Vec b, double width, double strength, double distance) {
        a=(a-window)*scale+Vec{side/2.-.5,0,side/2.-.5};
        b=(b-window)*scale+Vec{side/2.-.5,0,side/2.-.5};
        a.y=b.y=0;
        Vec axis=b-a;
        const double length=axis.length();
        if (length<.001) return;
        axis=axis/length;
        const double radius=width*scale, edge=radius+.65;
        int left=std::max(1,int(std::floor(std::min(a.x,b.x)-edge)));
        int right=std::min(side-2,int(std::ceil(std::max(a.x,b.x)+edge)));
        int low=std::max(1,int(std::floor(std::min(a.z,b.z)-edge)));
        int high=std::min(side-2,int(std::ceil(std::max(a.z,b.z)+edge)));
        for (int z=low;z<=high;++z) for (int x=left;x<=right;++x) {
            Vec v{double(x)-a.x,0,double(z)-a.z};
            double along=std::clamp(dot(v,axis),0.,length);
            double d=(v-axis*along).length();
            if (d>edge) continue;
            // Rounded shoulders and broken tread. Maximum coverage prevents
            // dark knots on tight turns and repeated passes over one spot.
            double tread=.89+.11*cos(18.*(distance+along/scale)+d*1.3);
            double weight=(1.-smooth(radius-.62,edge,d))*strength*tread;
            auto& pixel=pixels[z*side+x];
            pixel=std::max(pixel,uint8_t(255.*weight));
        }
    }
public:
    ~TireTracks() { if (mask) glDeleteTextures(1,&mask); }
    void reset() { trails.clear(); active=false; nextDraw=0; }
    void follow(const Block& car,const Planet& planet,const Blocks& blocks,Vec player,double now) {
        if ((car.center-player).length2()>44.*44.) return;
        if (trails.size()>=8 && !trails.count(car.id)) return;
        auto& t=trails[car.id];
        double travel=(car.center-t.center).length();
        if (now<t.seen || now-t.seen>.50 || travel>4. || car.size!=t.size) {
            t.path.clear();
            t.distance=0;
            t.size=car.size;
        }
        t.seen=now;
        if (!t.path.empty() && travel<.21) return;
        if (!t.path.empty()) t.distance+=travel;
        t.center=car.center;
        Vec h=car.halfExtents();
        // Track a single axle in either direction. Changing gears does not
        // jump the line between axles or draw a chord through the chassis.
        Contact pair{};
        pair.time=now;
        pair.distance=t.distance;
        Vec axle=car.center-car.axes.y*h.y-car.axes.z*(.64*h.z);
        for (int i=0;i<2;++i) {
            Vec point=axle+car.axes.x*((i?1.:-1.)*(h.x-.19*car.size));
            pair.wheel[i]=point;
            pair.earth[i]=earth(point,planet,blocks);
        }
        t.path.push_back(pair);
        while (t.path.size()>1 && t.distance-t.path.front().distance>33.) t.path.pop_front();
    }
    void bind(const gl::Program& scene,const Chart& chart,Vec player,double now) {
        scene.set("tireMap",13);
        if (!trails.empty() && (now>=nextDraw || (chart.origin-origin).length2()>.01)) {
            nextDraw=now+1./30.;
            origin=chart.origin;
            Vec center=chart.toLocal(player);
            // Snap the texture to the ground so it stays fixed as the player moves.
            window={round(center.x*scale)/scale,0,round(center.z*scale)/scale};
            active=false;
            for (auto it=trails.begin();it!=trails.end();) {
                auto& t=it->second;
                if (now-t.seen>7. || now<t.seen) { it=trails.erase(it); continue; }
                ++it;
                while (t.path.size()>1 && now-t.path.front().time>7.) t.path.pop_front();
                for (size_t j=1;j<t.path.size();++j) {
                    const auto& a=t.path[j-1];
                    const auto& b=t.path[j];
                    double strength=(1.-smooth(17.,33.,t.distance-a.distance))*
                                    (1.-smooth(2.,7.,now-a.time));
                    for (int wheel=0;wheel<2;++wheel) {
                        if (!a.earth[wheel] || !b.earth[wheel]) continue;
                        if (!active) pixels.assign(side*side,0);
                        active=true;
                        stamp(chart.toLocal(a.wheel[wheel]),chart.toLocal(b.wheel[wheel]),
                              std::max(.067,t.size*.145),strength,a.distance);
                    }
                }
            }
            if (active) {
                gl::ActiveTexture(gl::texture0+13);
                if (!mask) {
                    glGenTextures(1,&mask);
                    glBindTexture(GL_TEXTURE_2D,mask);
                    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
                    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
                    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,gl::clampEdge);
                    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,gl::clampEdge);
                    glTexImage2D(GL_TEXTURE_2D,0,0x8229,side,side,0,GL_RED,GL_UNSIGNED_BYTE,nullptr);
                }
                glBindTexture(GL_TEXTURE_2D,mask);
                glTexSubImage2D(GL_TEXTURE_2D,0,0,0,side,side,GL_RED,GL_UNSIGNED_BYTE,pixels.data());
            }
        }
        if (active) {
            gl::ActiveTexture(gl::texture0+13);
            glBindTexture(GL_TEXTURE_2D,mask);
        }
        scene.set("tireRegion",Vec{window.x,window.z,active ? 1./span : 0.});
    }
};
} // namespace skybox
