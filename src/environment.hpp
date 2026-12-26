#pragma once
#include "scenery.hpp"

namespace skybox {
constexpr double solarRad = 3.141592653589793 / 12.;
inline double wrapHour(double h) { return h - 24.*floor(h/24.); }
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
    double d = (n-frontCenter(p,f,seconds)).length()*p.radius/forecastRadius(p);
    if (d >= 1.) return 0.;
    if (!f.moving()) return strength*(1.-smooth(.78,1.,d));
    // Advect uneven lobes around the edge, retaining a dense centre.
    double eddy = noise(n*(4.2*p.radius/forecastRadius(p))+Vec{seconds*.009,0,seconds*.004},p.seed+347);
    return strength*(1.-smooth(.32,.94,d + .13*eddy + .13*(1.-strength)));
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
inline double pressure(const Planet& p,Vec at,double seconds) {
    double span=std::clamp(p.radius*.15,2100.,16000.);
    Vec field=unit(at)*(p.radius/span)+Vec{seconds*.0011,0,seconds*.0016};
    return .84*noise(field,p.seed+1029)+.25*noise(field*2.8,p.seed+432);
}
inline double cloudCover(const Planet& p,const Forecasts& fronts,Vec at,double seconds) {
    double field=pressure(p,at,seconds);
    double cirrus=noise(unit(at)*(p.radius/3900)+Vec{0,seconds*.0015,0},p.seed+237);
    auto cover=[&](int mode) {
        if (mode==0) return smooth(-.29,.44,field+.45*cirrus);
        return mode==1 ? .17 : mode==5 ? .12 : .96;
    };
    double result=cover(p.weather);
    for (const auto& f:fronts) {
        result=mix(result,cover(f.kind),frontWeight(p,f,at,seconds));
    }
    return result;
}
inline Vec weatherAt(const Planet& p, const Forecasts& fronts, Vec at, double seconds) {
    auto conditions = [&](int kind) -> Vec {
        if (kind) return {kind==2 ? .65 : kind==3 ? 1. : 0.,kind==4 ? 1. : 0.,kind==5 ? 1. : 0.};
        double field = pressure(p,at,seconds);
        double storm = smooth(.25,.63,field);
        bool dry = false;
        if (storm>0) {
            auto ground=sample(p,unit(at));
            dry=ground.moisture<.31 && ground.height>5.;
        }
        return {dry ? 0. : storm,smooth(.37,.69,-field),dry ? storm : 0.};
    };
    Vec result = conditions(p.weather);
    for (const auto& front : fronts) {
        double weight = frontWeight(p,front,at,seconds);
        if (weight>0.) result = result + (conditions(front.kind)-result)*weight;
    }
    return result;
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
    int epoch = int(now/42.);
    for (int period = std::max(0,epoch-1); period<=epoch+1; ++period) {
        scenery::scatterCells(p,unit(listener),580.,1300.,period+500,
            [&](Vec n,double d,double,double r,scenery::Random rand) {
                double when = (period+r)*42.;
                if (d>1220 || when<now-5 || when>now+7) return;
                Vec ground = surface(p,n);
                if (p.ocean && ground.length() < p.radius) ground=n*p.radius;
                if (weatherAt(p,fronts,ground,when).x>.83)
                    result.push_back({ground,when,rand.n});
            });
    }
    return result;
}
} // namespace skybox
