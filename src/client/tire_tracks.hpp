#pragma once
#include "gl.hpp"
#include <deque>
#include <map>

namespace skybox {
// A single local texture for the terrain pass. The red channel covers a
// 64 m driving area. Green zooms in 5x to resolve individual boot soles.
// World-space contacts survive tangent-frame changes without network traffic.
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
    struct Walker {
        Vec foot;
        double phase=0, seen=0;
    };
    struct Print {
        Vec heel, toe;
        double time, side;
    };
    static constexpr int side=512;
    static constexpr double span=64., scale=side/span;
    static constexpr double bootScale=5.*scale;
    std::map<uint32_t,Trail> trails;
    std::map<uint32_t,Walker> walkers;
    std::deque<Print> prints;
    std::vector<uint8_t> pixels;
    Vec origin{}, window{};
    GLuint mask=0;
    double nextDraw=0;
    bool active=false, boots=false;

    static bool earth(Vec point, const Planet& planet, const Blocks& blocks, bool onFoot=false) {
        const double height=sample(planet,unit(point)).height;
        if ((planet.ocean && height<=.03) ||
            fabs(point.length()-planet.radius-height)>=(onFoot ? .07 : .15)) return false;
        // Resting on even a thin layer of paving must leave the soil intact.
        for (const auto& slab : blocks) {
            if (slab.prop() && (!onFoot || foliage(slab.finish/2))) continue;
            Vec delta=point-slab.center, h=slab.halfExtents();
            if (delta.length2()>2.*h.length2()+.12) continue;
            Vec p=slab.axes.local(delta);
            if (fabs(p.x)<=h.x+.03 && fabs(p.z)<=h.z+.03 && fabs(p.y-h.y)<.20)
                return false;
        }
        return true;
    }
    void shoe(const Print& mark, const Chart& chart, double age) {
        Vec center=(chart.toLocal(mark.heel)-window)*bootScale+Vec{side/2.-.5,0,side/2.-.5};
        Vec toe=chart.axes.local(mark.toe);
        toe.y=0;
        toe=unit(toe);
        Vec outside=cross(toe,Vec{0,1,0})*mark.side;
        const double strength=1.-smooth(2.,7.,age);
        // Two pressure pads, a lighter outside arch and shallow tread bars.
        // Mirror the arch for the other shoe. Coverage is soft over one texel.
        for (int z=std::max(1,int(center.z)-9);z<=std::min(side-2,int(center.z)+9);++z)
            for (int x=std::max(1,int(center.x)-9);x<=std::min(side-2,int(center.x)+9);++x) {
                Vec v=(Vec{double(x),0,double(z)}-center)/bootScale;
                double u=dot(v,outside), f=dot(v,toe);
                auto pad=[](double x,double y,double rx,double ry) {
                    double r=x*x/(rx*rx)+y*y/(ry*ry);
                    return 1.-smooth(.58,1.48,r);
                };
                double heel=pad(u,f+.046,.053,.06);
                double fore=pad(u+.005,f-.107,.064,.092);
                double arch=.41*pad(u-.027,f-.022,.025,.058);
                double tread=.9+.1*cos(101.*(f-.39*fabs(u)));
                double weight=std::max({heel,fore,arch})*tread*strength;
                auto& pixel=pixels[2*(z*side+x)+1];
                pixel=std::max(pixel,uint8_t(255.*weight));
            }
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
            auto& pixel=pixels[2*(z*side+x)];
            pixel=std::max(pixel,uint8_t(255.*weight));
        }
    }
public:
    ~TireTracks() { if (mask) glDeleteTextures(1,&mask); }
    void reset() {
        trails.clear(); walkers.clear(); prints.clear();
        active=boots=false;
        nextDraw=0;
    }
    void walk(const Visitor& who, const Planet& planet, const Blocks& blocks, Vec player, double now) {
        if ((who.foot-player).length2()>8.*8. || who.seatId || who.driving || who.posture ||
            who.swim>.1 || who.air>.15) {
            walkers.erase(who.id);
            return;
        }
        if (who.id && walkers.size()>=16 && !walkers.count(who.id)) return;
        Walker& last=walkers[who.id];
        const Walker prev=last;
        last={who.foot,who.stride,now};
        const Vec travel=who.foot-prev.foot;
        if (now<=prev.seen || now-prev.seen>.35 || travel.length2()>1.8*1.8 || travel.length2()<1.e-10)
            return;
        // In dressTraveler the left and right shoes are planted at 0 and
        // pi respectively. Interpolate the crossing across the stride wrap
        // so the print stays fixed under a foot at any render rate.
        constexpr double pi=3.141592653589793;
        const double step=std::remainder(who.stride-prev.phase,2.*pi);
        const double contact=std::ceil(prev.phase/pi)*pi;
        const double until=contact-prev.phase;
        if (step<=until || step<=0. || who.movement<.03) return;
        Vec foot=prev.foot+travel*(until/step);
        if (!earth(foot,planet,blocks,true)) return;
        const double s=cos(contact)>0. ? -1. : 1.;
        Vec up=unit(foot), right=unit(cross(who.forward,up));
        Vec toe=unit(cross(up,right)+right*(.146*s+.156*who.strafe));
        Vec heel=foot+right*(s*(.085+.19*fabs(who.strafe)));
        prints.push_back({heel,toe,now,s});
        if (prints.size()>96) prints.pop_front();
        nextDraw=now;
    }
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
        for (auto it=walkers.begin();it!=walkers.end();) {
            if (now-it->second.seen>.35 || now<it->second.seen) it=walkers.erase(it);
            else ++it;
        }
        if ((!trails.empty() || !prints.empty()) && (now>=nextDraw || (chart.origin-origin).length2()>.01)) {
            nextDraw=now+(trails.empty() ? 1./12. : 1./30.);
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
                        if (!active) pixels.assign(2*side*side,0);
                        active=true;
                        stamp(chart.toLocal(a.wheel[wheel]),chart.toLocal(b.wheel[wheel]),
                              std::max(.067,t.size*.145),strength,a.distance);
                    }
                }
            }
            boots=false;
            while (!prints.empty() && (now-prints.front().time>7. || now<prints.front().time))
                prints.pop_front();
            for (const auto& mark : prints) {
                if ((mark.heel-player).length2()>7.*7.) continue;
                if (!active && !boots) pixels.assign(2*side*side,0);
                boots=true;
                shoe(mark,chart,now-mark.time);
            }
            if (active || boots) {
                gl::ActiveTexture(gl::texture0+13);
                if (!mask) {
                    glGenTextures(1,&mask);
                    glBindTexture(GL_TEXTURE_2D,mask);
                    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
                    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
                    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,gl::clampEdge);
                    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,gl::clampEdge);
                    glTexImage2D(GL_TEXTURE_2D,0,0x822B,side,side,0,0x8227,GL_UNSIGNED_BYTE,nullptr);
                }
                glBindTexture(GL_TEXTURE_2D,mask);
                glTexSubImage2D(GL_TEXTURE_2D,0,0,0,side,side,0x8227,GL_UNSIGNED_BYTE,pixels.data());
            }
        }
        if (active || boots) {
            gl::ActiveTexture(gl::texture0+13);
            glBindTexture(GL_TEXTURE_2D,mask);
        }
        scene.set("tireRegion",Vec{window.x,window.z,active ? 1./span : 0.});
        scene.set("bootRegion",Vec{window.x,window.z,boots ? bootScale/side : 0.});
    }
};
} // namespace skybox
