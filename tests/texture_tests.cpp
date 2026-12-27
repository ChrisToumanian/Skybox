#include "client/textures.hpp"
#include "client/model_shade.hpp"
#include "client/wheels.hpp"
#include "client/suspension.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace skybox::textures;

// All maps repeat. The value change where the edges meet should be
// comparable to the change between adjacent pixels inside the tile.
static void check(const std::vector<uint8_t>& map, int channels) {
    if (map.size() != size * size * channels)
        throw std::runtime_error("incorrect texture layout");
    for (int c = 0; c < channels; c++) {
        auto value = [&](int x, int y) { return int(map[(y * size + x) * channels + c]); };
        long long interior = 0, wrap = 0;
        for (int y = 0; y < size; ++y) {
            wrap +=
                std::abs(value(0, y) - value(size - 1, y)) + std::abs(value(y, 0) - value(y, size - 1));
            for (int x = 1; x < size; ++x) {
                interior +=
                    std::abs(value(x, y) - value(x - 1, y)) + std::abs(value(y, x) - value(y, x - 1));
            }
        }
        if (!interior || (size - 1) * wrap > 2 * interior)
            throw std::runtime_error("flat channel or seam in repeating texture");
    }
}
static void checkModelShade() {
    using namespace skybox;
    Mesh m;
    auto tile=[&](float h,float part) {
        const auto base=uint32_t(m.vertices.size());
        for (int z:{-1,1}) for (int x:{-1,1})
            m.vertices.push_back({{x*.48,h,z*.48},{0,1,0},{4.6,part,0},{}});
        for (int index:{0,2,1,1,2,3}) m.indices.push_back(base+index);
    };
    tile(0,6);
    tile(.07f,10);
    shadeModel(m);
    if (m.vertices[0].material.z<=0 || m.vertices[4].material.z>0)
        throw std::runtime_error("model occlusion did not distinguish shelf and top");
    for (auto& v:m.vertices) v.material.z=0;
    for (int i=4;i<8;++i) m.vertices[i].material.y=0;
    shadeModel(m);
    if (m.vertices[0].material.z!=0) throw std::runtime_error("glass blocked ambient light");
}
static void checkSuspension() {
    using namespace skybox;
    Planet p;
    for (double turn:{-1.55,0.,1.55}) for(double tilt:{-1.52,-.235,0.,.55,1.52}) {
        Frame frame;
        auto aim=driverLook(frame.forward(turn,tilt),frame.forward(0.),frame.y);
        if (aim.rise<0. || aim.rise>.275 || (aim.rise>0.)!=(tilt>0.) ||
            fabs(aim.yaw)>.256 || (turn && aim.yaw*turn<=0.))
            throw std::runtime_error("driver gaze followed camera below windshield or turned too far");
    }
    const double road=p.radius+2000.; // Elevated road isolates the four tyre probes from terrain.
    assets[25].kind=24;
    assets[25].half={1.1495,1.05125,2.522};
    Block car{1,{0.,road+assets[25].half.y,0.},{},1.,50};
    Block deck{2,{0.,road-.5,0.}};
    deck.stretch={40.,1.,40.};
    Block step{3,{.96,road-.442,1.5}};
    const Blocks flat{deck};
    auto patch=tyreSupport(p,car,{deck,step},.96,-1.493,1.493);
    for (int i=0;i<4;++i)
        if (fabs(patch[i]-(i==3?.058:0.))>1.e-5)
            throw std::runtime_error("raised road joint lifted the wrong tyre");
    for (auto paint : {0x20232B,0x79AA74,0xFFB01C,0x203653}) for (int hz : {30,120}) {
        assets[25].color=paint;
        Body driver;
        Suspension ride;
        double t=0.;
        auto frame=[&] {
            t+=1./hz;
            ride.step(car,p,flat,&car,&driver,t,1./hz,true);
            for (double offset : ride.travel)
                if (!(offset>-(paint==0x79AA74?.166:.151) && offset<(paint==0x79AA74?.131:.111))) throw std::runtime_error("suspension overtravel");
        };
        frame();
        for (int i=0;i<hz/2;++i) {driver.velocity.z+=9./hz; frame();}
        if (ride.chassis.axes.z.y<.013) throw std::runtime_error("no squat under acceleration");
        for (int i=0;i<hz/2;++i) {driver.velocity.z-=9./hz; frame();}
        if (ride.chassis.axes.z.y>-.013) throw std::runtime_error("no dive under braking");
        driver.carMotion.airTicks=1;
        driver.velocity.y=-6.;
        for (int i=0;i<hz;++i) frame();
        if (ride.travel[2]>-.08) throw std::runtime_error("no airborne droop");
        driver={};
        double low=0., high=0.;
        for (int i=0;i<hz*2;++i) {
            frame();
            low=std::min(low,ride.chassis.center.y-car.center.y);
            high=std::max(high,ride.chassis.center.y-car.center.y);
        }
        if (low>-.03 || high<.001 || fabs(ride.travel[2])>.001)
            throw std::runtime_error("missing landing compression, rebound or settling");
    }
    assets[25]={};
}
int main() {
    try {
        checkModelShade();
        checkSuspension();
        for (int input : {-1,1}) for (double travel : {-.1,.1}) {
            using namespace skybox;
            Frame before, after;
            after.z=unit(Vec{-input*travel*.18,0,1});
            for (double lock : {frontLock(input,0.),frontLock(input,travel*60.),
                                rollingLock(before,after,travel,2.8)}) {
                const Vec nose=tyreRotation({0,0,1},0.,lock);
                if (nose.x*input>=0. || nose.z<=0.) throw std::runtime_error("reversed steering");
            }
            if (tyreRotation({0,-1,0},travel,0.).z*travel>=0.)
                throw std::runtime_error("backwards tread rotation");
        }
        auto cloud = clouds(), soil = ground(), cliffs = strata();
        check(cloud, 2);
        check(soil, 4);
        check(cliffs, 4);
        if (cloud != clouds() || soil != ground() || cliffs != strata())
            throw std::runtime_error("procedural texture changed between runs");
        std::cout << "Cloud, ground and strata texture tests passed.\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
