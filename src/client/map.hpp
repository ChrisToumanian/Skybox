#pragma once
#include "environment.hpp"
#include "ground_cover.hpp"
#include <atomic>
#include <future>
#include <thread>

namespace skybox::cartography {
namespace radar {
struct Band {
    const char* name;
    uint32_t color;
};
constexpr Band clear{"Clear",0xffffdf94}, clouds{"Clouds",0xffe6effb}, light{"Light rain",0xff6be4e9},
    rain{"Rain",0xff2bacf4}, storm{"Storm",0xffa391ff}, fog{"Fog",0xffa9c0cf}, dust{"Dust",0xffefa553};
struct Reading {
    Band band;
    double opacity;
    uint32_t pixel() const { return (uint32_t(opacity)<<24) | (band.color&0xffffff); }
};
// The local readout, raster and small-front markers all use the same thresholds.
inline Reading at(const Planet& planet,const Forecasts& fronts,Vec n,double seconds) {
    const Vec weather=weatherAt(planet,fronts,n,seconds);
    const double haze=std::max(weather.y,weather.z);
    if (haze>.05 && haze>weather.x)
        return {weather.y>weather.z ? fog : dust, 62+96*haze};
    if (weather.x>.035)
        return {weather.x>.83 ? storm : weather.x>.48 ? rain : light,
                118+60*smooth(.035,.69,weather.x)};
    const double cover=cloudCover(planet,fronts,n,seconds);
    if (cover>.28) return {clouds, 122*smooth(.22,.88,cover)};
    return {clear,0};
}
// Smooth the smaller radar used while moving. Interpolate premultiplied
// colours so a transparent clearing cannot bleed yellow into a cloud.
inline std::vector<uint32_t> preview(std::vector<uint32_t>& pixels,int w,int h) {
    for (auto& c : pixels) {
        const unsigned alpha=c>>24;
        c=(alpha<<24) | (((c>>16&255)*alpha/255)<<16) |
          (((c>>8&255)*alpha/255)<<8) | ((c&255)*alpha/255);
    }
    auto third=[](uint32_t a,uint32_t b) {
        uint32_t c=0;
        for (int s=0; s<32; s+=8)
            c|=((2*(a>>s&255)+(b>>s&255))/3)<<s;
        return c;
    };
    std::vector<uint32_t> result(9*w*h);
    for (int y=0; y<h; ++y) {
        auto row=pixels.data()+y*w;
        auto out=result.data()+(3*y+1)*3*w;
        for (int x=0; x<w; ++x) {
            out[3*x]=third(row[x],row[std::max(0,x-1)]);
            out[3*x+1]=row[x];
            out[3*x+2]=third(row[x],row[std::min(w-1,x+1)]);
        }
    }
    for (int y=0; y<h; ++y) {
        auto row=result.data()+(3*y+1)*3*w;
        for (int x=0; x<3*w; ++x) {
            row[x-3*w]=third(row[x],row[y ? x-9*w : x]);
            row[x+3*w]=third(row[x],row[y+1<h ? x+9*w : x]);
        }
    }
    return result;
}
} // namespace radar

constexpr int width = 1024, height = 512;
struct RegionImage {
    double x = .5, y = .5, zoom = 1.;
    std::vector<uint32_t> pixels;
    bool covers(double cx,double cy,double requestedZoom) const {
        return fabs(requestedZoom-zoom)<=.01 && fabs(remainder(cx-x,1.))*zoom<=.105 &&
               fabs(cy-y)*zoom<=.105;
    }
};
// Equal angles in longitude and latitude. The two columns at the date
// line are neighbors for both relief and panning.
inline RegionImage make(const Planet& planet, double cx, double cy, double zoom,
                        const std::atomic_bool* cancel=nullptr) {
    constexpr double pi = 3.141592653589793;
    auto obsolete=[&] { return cancel && cancel->load(std::memory_order_relaxed); };
    if (obsolete()) return {};
    std::array<Vec,width> directions;
    for (int x=0; x<width; ++x) {
        const double lon=(cx-.5+((x+.5)/width-.5)/zoom)*2*pi;
        directions[x]={cos(lon),0,sin(lon)};
    }
    std::vector<Sample> data(width * height);
    // The globe and a local tile may be in flight together. Leave cores
    // for the game and stop superseded zoom requests at a row boundary.
    const int workers=std::clamp(int(std::thread::hardware_concurrency()/4),1,3);
    auto survey=[&](int stripe) {
        for (int y=stripe; y<height && !obsolete(); y+=workers) {
            const double theta=(cy+((y+.5)/height-.5)/zoom)*pi;
            const double radial=sin(theta),up=cos(theta);
            for (int x=0; x<width; ++x)
                data[y*width+x]=sample(planet,directions[x]*radial+Vec{0,up,0});
        }
    };
    std::array<std::future<void>,2> extra;
    for (int i=1; i<workers; ++i) extra[i-1]=std::async(std::launch::async,survey,i);
    survey(0);
    for (auto& job : extra) if (job.valid()) job.get();
    if (obsolete()) return {};
    auto at = [&](int x, int y) {
        int column = zoom == 1 ? (x + width) % width : std::clamp(x, 0, width - 1);
        return data[std::clamp(y, 0, height - 1) * width + column].height;
    };
    auto blend = [](Vec a, Vec b, double f) { return a + (b - a) * f; };
    const double northStep=planet.radius*pi/(height*zoom);
    std::vector<uint32_t> pixels(width * height);
    for (int y = 0; y < height; ++y) {
        if (obsolete()) return {};
        const double eastStep=northStep*std::max(.12,std::abs(sin((cy+((y+.5)/height-.5)/zoom)*pi)));
        for (int x = 0; x < width; ++x) {
            auto s = data[y * width + x];
            double h = s.height;
            Vec color;
            if (planet.lunar) {
                const double dx=(at(x+1,y)-at(x-1,y))/(2.*eastStep);
                const double dy=(at(x,y+1)-at(x,y-1))/(2.*northStep);
                color=groundCover::lunarTint(s)*(1.+.27*tanh((.8*dx+dy)*3.2));
            } else if (planet.ocean && h <= 0.) {
                color = blend({66, 137, 146}, {30, 64, 91}, smooth(.5, 64., -h));
                color = blend(color, {137, 196, 189}, .78 * smooth(-6., 0., h));
                if (s.river>0) color=blend(color,{44,134,166},s.river);
                if (s.latitude>=0.)
                    color=blend(color,{77,119,157},.56*(1.-smooth(.11,.33,s.heat)));
            } else if (s.latitude>=0.) {
                // Use the canopy of the same habitat mix as the ground. Hill
                // shading uses metres per pixel to stay visible when zoomed in.
                const auto land=groundCover::surfaceAt<true>(s);
                const double dx=(at(x+1,y)-at(x-1,y))/(2.*eastStep);
                const double dy=(at(x,y+1)-at(x,y-1))/(2.*northStep);
                const double cliffs=smooth(.25,.96,dx*dx+dy*dy);
                color=blend(land.color,{136,132,128},.45*cliffs);
                color=blend(color,{231,241,245},land.snow*(1.-.63*cliffs));
                const double relief=tanh((.8*dx+dy)*2.3);
                color=color*(1.+.21*relief);
                if (relief<0.) color.z-=7.*relief;
            } else {
                color = blend({213, 159, 106}, {231, 198, 147}, .88 - .56 * s.rock);
                color = blend(color, {161, 177, 107}, smooth(.29, .52, s.moisture));
                color = blend(color, {61, 120, 96}, smooth(.52, .76, s.moisture));
                color = blend(color, {104, 135, 132}, 1. - smooth(.19, .41, s.heat));
                color =
                    blend(color, {233, 234, 221}, (1. - smooth(.18, .38, s.heat)) * smooth(40, 110, h));
                color = blend(color, {248, 206, 133}, s.dune);
                if (planet.ocean)
                    color = blend({243, 221, 172}, color, smooth(0., 5., h));
                double slope = (at(x + 1, y) - at(x - 1, y)) * .8 + (at(x, y + 1) - at(x, y - 1));
                color = color * (1. + .205 * tanh(slope * .021));
            }
            auto channel = [](double c) { return uint32_t(std::clamp(c, 0., 255.)); };
            pixels[y * width + x] =
                0xff000000u | (channel(color.x) << 16) | (channel(color.y) << 8) | channel(color.z);
        }
    }
    // A world texel can span 39 km. Average the regional palette
    // without blending across coasts or adding more terrain samples.
    // At street and valley zooms the underlying colours stay exact.
    if (planet.groupedRanges() && northStep>900.) {
        const double amount=.86*smooth(900.,9500.,northStep);
        const auto raw=pixels;
        auto unpack=[](uint32_t c) { return Vec{double((c>>16)&255),double((c>>8)&255),double(c&255)}; };
        for (int y=0; y<height; ++y) {
            if (obsolete()) return {};
            for (int x=0; x<width; ++x) {
                const int i=y*width+x;
                Vec sum{};
                double total=0.;
                for (int dy=-1;dy<=1;++dy) for (int dx=-1;dx<=1;++dx) {
                    const int column=zoom==1 ? (x+dx+width)%width : std::clamp(x+dx,0,width-1);
                    const int j=std::clamp(y+dy,0,height-1)*width+column;
                    if ((data[i].height>0.)!=(data[j].height>0.)) continue;
                    double weight=(dx==0 ? 2. : 1.)*(dy==0 ? 2. : 1.);
                    sum=sum+unpack(raw[j])*weight;
                    total+=weight;
                }
                Vec c=blend(unpack(raw[i]),sum/total,amount);
                pixels[i]=0xff000000u | (uint32_t(c.x+.5)<<16) | (uint32_t(c.y+.5)<<8) | uint32_t(c.z+.5);
            }
        }
    }
    return {cx, cy, zoom, std::move(pixels)};
}
} // namespace skybox::cartography
