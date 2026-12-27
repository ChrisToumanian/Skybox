#pragma once
#include "world.hpp"
#include <string_view>

namespace skybox::motion {
// This is cosmetic data only. No root position, movement, interactions or
// collision authority. A fully tracked player uses 92 hex chars per update.
inline std::string encode(const AvatarMotion& pose) {
    std::string out;
    out.reserve(92);
    auto byte=[&](int value) {
        constexpr char hex[]="0123456789abcdef";
        out+=hex[(value>>4)&15]; out+=hex[value&15];
    };
    auto offset=[&](Vec p) {
        for (double v:{p.x,p.y,p.z}) {
            int m=int(std::round(std::clamp(v,-2.,2.)*1000.))+32768;
            byte(m>>8); byte(m);
        }
    };
    auto axis=[&](Vec v) {
        for (double k:{v.x,v.y,v.z}) byte(128+int(std::round(127*std::clamp(k,-1.,1.))));
    };
    auto nib=[](double v){return int(std::round(15*std::clamp(v,0.,1.)));};
    byte(int(pose.hands[0].valid)+2*int(pose.hands[1].valid));
    offset(pose.offset); axis(pose.head.x); axis(pose.head.y); axis(pose.waistRight);
    for (const auto& h:pose.hands) if (h.valid) {
        offset(h.wrist); axis(h.axes.x); axis(h.axes.y);
        byte(nib(h.curl[0])*16+nib(h.spread));
        for (int k:{1,3}) byte(nib(h.curl[k])*16+nib(h.curl[k+1]));
    }
    return out;
}
inline bool decode(std::string_view s,AvatarMotion& result) {
    if (s.size()<32 || s.size()>92) return false;
    auto digit=[](char c) {return c>='0' && c<='9' ? int(c-'0') : c>='a' && c<='f' ? 10+int(c-'a') : -1;};
    for (auto c:s) if (digit(c)<0) return false;
    size_t i=0;
    auto byte=[&](){int b=digit(s[i])*16+digit(s[i+1]);i+=2;return b;};
    auto mm=[&](){int hi=byte(); return (hi*256+byte()-32768)*.001;};
    auto offset=[&](){return Vec{mm(),mm(),mm()};};
    auto axis=[&](){return Vec{double(byte()-128),double(byte()-128),double(byte()-128)}/127.;};
    auto frame=[&](Frame& f) {
        Vec x=axis(),y=axis();
        if (fabs(x.length2()-1.)>.025 || fabs(y.length2()-1.)>.025 || fabs(dot(x,y))>.025) return false;
        f.x=unit(x); f.z=unit(cross(x,y)); f.y=cross(f.z,f.x);
        return true;
    };
    int mask=byte();
    if (mask>3 || s.size()!=32u+30u*((mask&1)+(mask>>1))) return false;
    AvatarMotion pose;
    pose.active=true;
    pose.offset=offset();
    if (pose.offset.length2()>4.01 || !frame(pose.head)) return false;
    pose.waistRight=axis();
    if (fabs(pose.waistRight.length2()-1.)>.025) return false;
    pose.waistRight=unit(pose.waistRight);
    for (auto& h:pose.hands) {
        h.valid=(mask&1)!=0;
        mask>>=1;
        if (!h.valid) continue;
        h.wrist=offset();
        if (h.wrist.length2()>2.56 || !frame(h.axes)) return false;
        int b=byte();
        h.curl[0]=(b>>4)/15.; h.spread=(b&15)/15.;
        for (int k:{1,3}) {b=byte(); h.curl[k]=(b>>4)/15.; h.curl[k+1]=(b&15)/15.;}
    }
    result=pose;
    return true;
}
inline void interpolate(AvatarMotion& a,const AvatarMotion& b,double dt) {
    if (!a.active || !b.active) {a=b;return;}
    double t=1.-std::exp(-28.*std::max(0.,dt));
    auto blend=[&](Vec x,Vec y){return x+(y-x)*t;};
    auto frame=[&](Frame& x,const Frame& y) {
        Vec a1=blend(x.x,y.x), z=cross(a1,blend(x.y,y.y));
        if (z.length2()<.04) {x=y;return;}
        x.x=unit(a1); x.z=unit(z); x.y=cross(x.z,x.x);
    };
    a.offset=blend(a.offset,b.offset);
    Vec right=blend(a.waistRight,b.waistRight);
    a.waistRight=right.length2()<.01 ? b.waistRight : unit(right);
    frame(a.head,b.head);
    for (int i:{0,1}) {
        auto& h=a.hands[i]; const auto& k=b.hands[i];
        if (!h.valid || !k.valid) {h=k;continue;}
        h.wrist=blend(h.wrist,k.wrist); frame(h.axes,k.axes);
        for (int j=0;j<5;++j) h.curl[j]=mix(h.curl[j],k.curl[j],t);
        h.spread=mix(h.spread,k.spread,t);
    }
}
} // namespace skybox::motion
