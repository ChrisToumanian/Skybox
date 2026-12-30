#pragma once
#include "scenery.hpp"

namespace skybox {
constexpr double solarRad = 3.141592653589793 / 12.;
inline double wrapHour(double h) { return h - 24.*floor(h/24.); }
// A common gust envelope for wind audio, foliage and airborne sand.
inline double dustGust(double t) {
    return .50 + .28*sin(t*1.21+.7*sin(t*.39)) + .15*sin(t*2.83) + .07*sin(t*5.47);
}
// +Y is the north pole. The map's increasing longitude points west.
inline double localHour(const Planet& p, double seconds, Vec at) {
    return wrapHour(hourAt(p,seconds) - atan2(at.z,at.x)/solarRad);
}
inline Vec sunlight(double referenceHour) {
    double angle = (referenceHour-12.)*solarRad;
    return unit({cos(angle),.146,sin(angle)});
}
// Drifting slowly against the stars, visible near opposition. Neither
// the camera nor the local cloud bank controls its direction.
inline Vec eveningPlanet(double hour,double seconds) {
    double a=hour*solarRad-.74-seconds*.0000087;
    return unit({cos(a),.114+.12*sin(seconds*.000013),sin(a)});
}
struct Meteor {
    Vec head{},trail{};
    double energy=0.;
};
inline Meteor meteorAt(const Planet& p,Vec up,double seconds) {
    if (p.lunar) return {};
    // One shared, sub-second event in each 26 s window. Neighboring
    // observers see the same streak, even if they turn during its flight.
    auto window=uint32_t(std::max(0.,floor(seconds/26.)));
    scenery::Random rng{hash32(p.seed+window*64937u)};
    double age=seconds-(26.*window+3.+17.*rng.get());
    if (age<0. || age>=.86) return {};
    Frame sky=northFrame(up);
    double angle=rng.get()*6.283185307;
    Vec start=sky.forward(angle,.54+.78*rng.get());
    Vec horizontal=unit(cross(start,up));
    Vec flight=unit(horizontal*(rng.get()>.5?1.:-1.)+cross(start,horizontal)*(.36+1.3*rng.get()));
    Vec head=unit(start+flight*(age*.83));
    return {head,unit(head*dot(head,flight)-flight),smooth(0.,.12,age)*(1.-smooth(.47,.86,age))};
}
struct Forecast {
    Vec center;
    int kind;
    double started = -1;
    bool moving() const { return started >= 0 && (kind == 2 || kind == 3); }
    bool timed() const { return moving() || (started >= 0 && kind == 1); }
};
using Forecasts = std::vector<Forecast>;
constexpr size_t forecastLimit = 10;
inline double forecastRadius(const Planet& p) { return std::min(1800.,p.radius*.16); }
// Local clearings and showers expire on the server clock, independently
// of solar time. Clearings stay over their original footprint as they fade.
constexpr double showerLifetime = 300.;
inline double frontStrength(const Forecast& f, double seconds) {
    if (!f.timed()) return 1.;
    double age = seconds - f.started;
    return age < 0. ? 0. : 1. - smooth(.34,1.,age/showerLifetime);
}
inline Vec frontCenter(const Planet& p, const Forecast& f, double seconds) {
    if (!f.moving()) return f.center;
    auto axes = northFrame(f.center);
    double drift = std::clamp((seconds-f.started)/showerLifetime,0.,1.)*forecastRadius(p)/p.radius;
    return unit(f.center - (axes.x*.69 + axes.z*.29)*drift);
}
inline double frontWeight(const Planet& p, const Forecast& f, Vec at, double seconds) {
    double strength = frontStrength(f,seconds);
    if (!strength) return 0.;
    auto n = unit(at);
    Vec offset=(n-frontCenter(p,f,seconds))*(p.radius/forecastRadius(p));
    double d=offset.length();
    if (d >= 1.) return 0.;
    if (!f.moving()) return strength*(1.-smooth(.78,1.,d));
    // A bow of heavy rain advances ahead of a longer, fading wake.
    // Keep a solid core and preserve the forecast's outer radius.
    auto axes=northFrame(f.center);
    double forward=dot(offset,axes.x*(-.922)+axes.z*(-.388));
    double eddy = noise(n*(4.2*p.radius/forecastRadius(p))+Vec{seconds*.009,0,seconds*.004},p.seed+347);
    double edge=d+.13*eddy+.13*(1.-strength);
    double head=smooth(-.15,.37,forward);
    return strength*(1.-smooth(.32+.18*head,.94-.23*head,edge))*(1.-smooth(.91,1.,d));
}
inline void pruneForecasts(Forecasts& fronts, double seconds) {
    fronts.erase(std::remove_if(fronts.begin(), fronts.end(), [&](const Forecast& f) {
        return f.timed() && seconds >= f.started + showerLifetime;
    }),fronts.end());
}
inline int regionAt(const Planet& p, const Forecasts& fronts, Vec at, double seconds) {
    for (int i=int(fronts.size())-1; i>=0; --i)
        if (frontWeight(p,fronts[i],at,seconds) > .03) return i;
    return -1;
}
inline int weatherChoice(const Planet& p, const Forecasts& fronts, Vec at, double seconds) {
    if (p.lunar) return 1;
    int i = regionAt(p,fronts,at,seconds);
    return i<0 ? p.weather : fronts[i].kind;
}
inline void setWeather(const Planet& p, Forecasts& fronts, Vec at, int kind, double seconds = 0.) {
    pruneForecasts(fronts,seconds);
    auto i = regionAt(p,fronts,at,seconds);
    if (i>=0) fronts.erase(fronts.begin()+i);
    if (kind==p.weather && regionAt(p,fronts,at,seconds)<0) return;
    if (fronts.size()>=forecastLimit) fronts.erase(fronts.begin());
    fronts.push_back({unit(at),kind,seconds});
}
// Weather ordinals match the ENV protocol. The mask controls both
// automatic fronts and the weather buttons a visitor sees on this body.
struct Atmosphere {
    int modes=63;
    double humidity=0., speed=1., wind=0.;
    bool allows(int mode) const { return mode>=0 && mode<6 && (modes&(1<<mode)); }
    Vec clouds() const {return {humidity,speed,wind};}
};
inline Atmosphere climateProfile(uint32_t seed,int biomes,bool lunar) {
    if(lunar) return {2,0.,0.,0.};
    if(!biomes) return {};
    auto has=[&](Habitat h){return (biomes&(1<<int(h)))!=0;};
    auto roll=[&](unsigned salt){return hash32(seed+salt*0x9e3779b9u)/4294967296.;};
    using H=Habitat;
    const bool desert=has(H::Desert)||has(H::ColdDesert)||has(H::Dunes);
    const bool wet=has(H::Rainforest)||has(H::Jungle)||has(H::CloudForest)||has(H::Mangrove);
    const bool damp=wet||has(H::Island)||has(H::Forest)||has(H::Taiga)||has(H::Coast);
    const bool cold=has(H::Snow)||has(H::Polar)||has(H::Tundra)||has(H::Alpine);
    const bool rain=damp||cold||has(H::Meadow)||roll(29)>(desert?.77:.22);
    const bool thunder=rain && (wet || roll(30)>(cold?.71:.33));
    const bool fog=damp || cold || roll(31)>.66;
    int modes=3|(rain?4:0)|(thunder?8:0)|(fog?16:0)|(desert?32:0);
    const double humidity=(wet?.13:damp?.05:!rain?-.26:desert?-.12:-.04)+.09*(roll(32)-.5);
    return {modes,humidity,.59+1.07*roll(33),6.283185307*roll(34)};
}
inline Atmosphere climateProfile(const Planet& p) {return climateProfile(p.seed,p.biomeMask,p.lunar);}
inline double pressure(const Planet& p,Vec at,double seconds) {
    double span=std::clamp(p.radius*.15,2100.,16000.);
    const auto climate=climateProfile(p);
    Vec drift{.0011,0,.0016};
    if(p.biomeMask) {
        span=std::min(span,p.radius*.21);
        drift={.0019*cos(climate.wind),.0003,.0019*sin(climate.wind)};
    }
    Vec field=unit(at)*(p.radius/span)+drift*(seconds*climate.speed);
    return climate.humidity+.84*noise(field,p.seed+1029)+.25*noise(field*2.8,p.seed+432);
}
// Dry grass and exposed alpine rock can both have low moisture. Only
// lift dust where a desert actually dominates the blended ground cover.
inline double dustSupply(const Sample& s) {
    if (s.height<=4. || s.river>=.24 || s.moisture>=.36) return 0.;
    double desert=0.;
    visitHabitats(s,[&](Habitat h,double share) {
        if (h==Habitat::Desert || h==Habitat::ColdDesert || h==Habitat::Dunes)
            desert+=share;
    });
    const double dry=1.-smooth(.24,.31,s.moisture);
    const double sand=smooth(.42,.75,s.dune)*(1.-smooth(.29,.36,s.moisture));
    const double land=smooth(4.,12.,s.height)*(1.-smooth(.025,.24,s.river));
    return smooth(.50,.87,desert)*std::max(dry,sand)*land;
}
// Sample a forecast cell's ground at most once, only when there is
// enough wind to lift dust. Both forecast times share the same terrain.
struct DustSource {
    double supply=-1., height=35.;
    double at(const Planet& p,Vec point) {
        if (supply<0.) {
            const auto ground=sample(p,unit(point));
            supply=dustSupply(ground);
            height=ground.height;
        }
        return supply;
    }
    double weight(const Planet& p,const Forecast& f,Vec point,double seconds) {
        const double w=frontWeight(p,f,point,seconds);
        // Local Dust leaves the underlying rain and clouds in wet regions.
        // The explicit whole-world weather preset remains a preview override.
        return f.kind==5 && w>0. ? w*at(p,point) : w;
    }
};
inline double cloudCover(const Planet& p,const Forecasts& fronts,Vec at,double seconds) {
    if (p.lunar) return 0.;
    double field=pressure(p,at,seconds);
    double cirrus=noise(unit(at)*(p.radius/3900)+Vec{0,seconds*.0015,0},p.seed+237);
    auto cover=[&](int mode) {
        if (mode==0) return smooth(-.29,.44,field+.45*cirrus);
        return mode==1 ? .17 : mode==5 ? .12 : .96;
    };
    double result=cover(p.weather);
    DustSource dust;
    for (const auto& f:fronts) {
        result=mix(result,cover(f.kind),dust.weight(p,f,at,seconds));
    }
    return result;
}
inline Vec weatherAt(const Planet& p,const Forecasts& fronts,Vec at,double seconds,DustSource& dust) {
    if (p.lunar) return {};
    const auto climate=climateProfile(p);
    auto conditions = [&](int kind) -> Vec {
        if(!climate.allows(kind)) kind=0;
        if (kind) return {kind==2 ? .65 : kind==3 ? 1. : 0.,kind==4 ? 1. : 0.,kind==5 ? 1. : 0.};
        double field = pressure(p,at,seconds);
        // Wind carries a distinct rain edge along the pressure boundary,
        // with thunder confined to the cores behind it. The radar, local
        // rain, lightning and the projected cloud shelf use this same field.
        double storm = smooth(.25,.435,field)*(.59+.41*smooth(.37,.63,field));
        double dry=storm>0. && climate.allows(5) ? dust.at(p,at) : 0.;
        // Sand lifts gradually. A sharp rain boundary would make even a
        // weak passing front obscure the entire desert.
        const double rain=climate.allows(3) ? storm : climate.allows(2) ? std::min(.72,storm) : 0.;
        return {rain*(1.-dry),climate.allows(4) ? smooth(.37,.69,-field) : 0.,dry*smooth(.25,.63,field)};
    };
    Vec result = conditions(p.weather);
    for (const auto& front : fronts) {
        double weight = dust.weight(p,front,at,seconds);
        if (weight>0.) result = result + (conditions(front.kind)-result)*weight;
    }
    return result;
}
inline Vec weatherAt(const Planet& p,const Forecasts& fronts,Vec at,double seconds,
                     double* dustAltitude=nullptr) {
    DustSource source;
    auto weather=weatherAt(p,fronts,at,seconds,source);
    if (dustAltitude && weather.z>0.) *dustAltitude=source.height;
    return weather;
}
struct Strike {
    Vec ground;
    double time = 0;
    uint32_t seed = 0;
    double distance(Vec ear) const { return (ground-ear).length(); }
    double arrival(Vec ear) const { return time + distance(ear)/343.; }
    double energy(double seconds) const {
        double t = seconds-time;
        if (t<0 || t>.6) return 0.;
        return .93*exp(-12*t)+.64*exp(-fabs(t-.157)*32)+.25*exp(-fabs(t-.26)*38);
    }
};
// All clients sample the same planet-fixed cells using server time. Each
// cell has a new location and onset in each 42 second storm interval.
inline std::vector<Strike> strikes(const Planet& p, const Forecasts& fronts, Vec listener, double now) {
    std::vector<Strike> result;
    if(!climateProfile(p).allows(3)) return result;
    int epoch = int(now/42.);
    for (int period = std::max(0,epoch-1); period<=epoch+1; ++period) {
        scenery::scatterCells(p,unit(listener),580.,1300.,period+500,
            [&](Vec n,double d,double,double r,scenery::Random rand) {
                double when = (period+r)*42.;
                if (d>1220 || when<now-5 || when>now+7) return;
                Vec ground = surface(p,n);
                if (p.ocean && ground.length() < p.radius) ground=n*p.radius;
                auto local=weatherAt(p,fronts,ground,when);
                // Only a deep, cloud-backed natural dust front can carry
                // dry lightning. Thin by a shared cell roll, independent
                // of the listener, without advancing the bolt's own seed.
                bool chargedDust=local.z>.75 && (hash32(rand.n+0x9e3779b9u)&7u)==0 &&
                    weatherChoice(p,fronts,ground,when)==0 && cloudCover(p,fronts,ground,when)>.85;
                if (local.x>.83 || chargedDust)
                    result.push_back({ground,when,rand.n});
            });
    }
    return result;
}
} // namespace skybox
