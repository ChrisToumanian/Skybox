#pragma once
#include "xr.hpp"
#include <array>

namespace skybox {
// Origins are double-precision planet positions. Only subtract to an
// eye-relative vector immediately before passing values to OpenGL.
enum class Pane : int {
    None, Bar, Bag, Gear, Pause, Settings, Map, World, Lobby, Chat, Help,
    Keyboard, Handles, Measurements, Palette, Count
};
constexpr int paneCount=int(Pane::Count);
struct WorldPanel {
    Vec center{};
    Frame axes{};
    int x=0, y=0, w=0, h=0; // crop in desktop layout coordinates
    double pixel=0., title=0.;
    int rail=0; // height in pixels of the transparent band above the body
    static constexpr int railHeight=48, gripY=22, gripRadius=20;
    bool open=false;
    double railScale() const { return double(rail)/railHeight; }
    double gripHalfWidth() const { return std::min(92.,.5*w/railScale()-2.); }
    bool onRail(double mx,double my) const {
        if (!rail) return false;
        const double dx=std::max(0.,fabs(mx-x-.5*w)/railScale()-gripHalfWidth()+gripRadius);
        const double dy=(my-y)/railScale()-gripY;
        return dx*dx+dy*dy<=gripRadius*gripRadius;
    }
    Vec local(double mx,double my) const {
        return {(mx-x-.5*w)*pixel,(y+.5*h-my)*pixel,0};
    }
    Vec point(double mx,double my) const { return center+axes.world(local(mx,my)); }
    double distance(Vec source,Vec dir,double& mx,double& my,bool captured=false) const {
        double denom=dot(dir,axes.z);
        if (!open || denom>=-.025 || !(pixel>0)) return 0;
        const double d=dot(center-source,axes.z)/denom;
        if (d<=.015 || d>200.) return 0;
        const Vec v=axes.local(source+dir*d-center);
        mx=x+.5*w+v.x/pixel;
        my=y+.5*h-v.y/pixel;
        if (captured) return d;
        if (mx<x || mx>=x+w || my<y || my>=y+h || (my<y+rail && !onRail(mx,my))) return 0;
        return d;
    }
};
struct VrWorkspace {
    std::array<WorldPanel,paneCount> panels{};
    bool active=false,hidden=false,canGrab=false;
    Pane target=Pane::None,drag=Pane::None;
    Vec source{},direction{},cursor{};
    double grabDistance=0.;
    Vec grabbed{};
    WorldPanel& operator[](Pane id) { return panels[int(id)]; }
    const WorldPanel& operator[](Pane id) const { return panels[int(id)]; }
    // Project open windows onto the new window's plane once at spawn.
    // The nearest gap keeps even a manually dragged window accessible.
    Vec freeCenter(Pane id,Vec eye,Frame axes,double distance,double x,double y) const {
        const auto& p=(*this)[id];
        const double hx=.5*p.w*p.pixel+.022, hy=.5*p.h*p.pixel+.022;
        struct Bounds { double l=1e6,r=-1e6,b=1e6,t=-1e6; };
        constexpr Pane neighbors[]={Pane::Bag,Pane::Gear,Pane::Map,Pane::Settings,Pane::Bar,
                                    Pane::Chat,Pane::Measurements,Pane::Palette};
        Bounds occupied[std::size(neighbors)];
        double xs[2*std::size(neighbors)+1]={x},ys[2*std::size(neighbors)+1]={y};
        int count=0;
        for (Pane other : neighbors) {
            const auto& q=(*this)[other];
            if (other==id || !q.open) continue;
            Bounds bounds;
            for (double u : {-.5,.5}) for (double v : {-.5,.5}) {
                const auto d=axes.local(q.center-eye+q.axes.x*(u*q.w*q.pixel)+q.axes.y*(v*q.h*q.pixel));
                if (d.z>=-.08) continue;
                const double sx=-distance*d.x/d.z,sy=-distance*d.y/d.z;
                bounds.l=std::min(bounds.l,sx-hx);
                bounds.r=std::max(bounds.r,sx+hx);
                bounds.b=std::min(bounds.b,sy-hy);
                bounds.t=std::max(bounds.t,sy+hy);
            }
            if (bounds.r<bounds.l) continue;
            occupied[count]=bounds;
            xs[2*count+1]=bounds.l; xs[2*count+2]=bounds.r;
            ys[2*count+1]=bounds.b; ys[2*count+2]=bounds.t;
            ++count;
        }
        double best=1e9;
        Vec center{x,y,-distance};
        for (int i=0;i<=2*count;++i) for (int j=0;j<=2*count;++j) {
            const double u=xs[i],v=ys[j];
            bool free=true;
            for (int k=0;k<count;++k) {
                const auto& b=occupied[k];
                if (u>b.l && u<b.r && v>b.b && v<b.t) { free=false; break; }
            }
            if (!free) continue;
            const double edgeX=std::max(0.,fabs(u)+hx-.96*distance);
            const double edgeY=std::max(0.,fabs(v)+hy-.88*distance);
            const double score=(u-x)*(u-x)+(v-y)*(v-y)+6*(edgeX*edgeX+edgeY*edgeY);
            if (score<best) { best=score; center={u,v,-distance}; }
        }
        return eye+axes.world(center);
    }
    void beginDrag(double mx,double my) {
        drag=target;
        grabbed=(*this)[drag].local(mx,my);
        grabDistance=std::clamp((cursor-source).length(),.45,4.);
    }
    void pull(Vec eye,Vec up) {
        auto& panel=(*this)[drag];
        cursor=source+direction*grabDistance;
        Vec normal=eye-cursor;
        auto side=cross(up,normal);
        if (side.length2()>.0001) {
            normal=unit(normal);
            panel.axes={unit(side),unit(cross(normal,side)),normal};
        }
        panel.center=cursor-panel.axes.world(grabbed);
        target=drag;
        canGrab=true;
    }
};
}
