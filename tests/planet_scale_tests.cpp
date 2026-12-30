#include "net.hpp"
#include "client/skew.hpp"
#include "scenery.hpp"
#include <array>
#include <iostream>
#include <sstream>
#include <stdexcept>

using namespace skybox;
static void check(bool value, const char* message) {
    if (!value) { std::cerr<<"Failed: "<<message<<std::endl; throw std::runtime_error(message); }
}

static void checkSkew(const Planet& p) {
    const auto band=orbitBand(p);
    check(band.start>0. && band.end>band.start && band.end<p.cameraFar(),"orbit handoff range");
    auto sys=solarSystem(p,37.);
    for (int i=-1; i<=sys.count; ++i) {
        const auto& body=i<0 ? sys.sun : sys.other(i);
        const double keep=body.radius*(i<0 ? 2.5 : body.kind==2 ? .93 : 1.12);
        const Vec radial=unit(body.center);
        const Vec from=body.center-radial*(body.radius*6.);
        const Vec goal=body.center+radial*(body.radius*6.);
        auto hit=limitSkew(from*p.radius,goal*p.radius,p,37.)/p.radius-body.center;
        check(dot(hit,radial)<-keep*.9999,"fast camera cannot tunnel through celestial body");
        auto pushed=limitSkew(body.center*p.radius,body.center*p.radius,p,37.)/p.radius-body.center;
        check(pushed.length()>keep*.9999,"camera guard after time change");
        const Vec closeEye=body.center-radial*keep;
        check(SkewCamera::cruiseLimit(sys,closeEye,false)<=.201*body.radius &&
              SkewCamera::cruiseLimit(sys,closeEye,true)<=.601*body.radius,"slow close approaches");
    }
    const Vec pole{0.,1.,0.};
    double previous=0.;
    for (int hz:{24,60,144}) {
        SkewCamera camera(pole*(p.radius+1.68),northFrame(pole),0.,0.);
        for (int i=0;i<20*hz;++i) camera.move(p,double(i)/hz,1./hz,0,0,1,true);
        double r=camera.eye.length()/p.radius;
        check(std::isfinite(r) && r>75. && r<150.,"boosted ascent");
        if(previous) check(std::abs(previous-r)<.03,"consistent ascent at different frame rates");
        previous=r;
        const auto original=camera.viewAxes();
        for (int i=0;i<hz;++i) camera.move(p,20.+double(i)/hz,1./hz,0,0,0,false,1);
        const auto rolled=camera.viewAxes();
        check(dot(rolled.y,original.x)>.999999 && dot(rolled.z,original.z)>.999999,"quarter roll");
        const auto eye=camera.eye;
        camera.move(p,22.,.10,0,0,1,false);
        check(dot(unit(camera.eye-eye),rolled.y)>.999999,"camera-relative space ascent");
        camera.look(0,-1611);
        check(dot(rolled.z,camera.viewAxes().z)<-.99999,"free pitch beyond vertical");
        const auto facing=camera.viewAxes();
        const auto from=camera.eye;
        for (int i=0;i<hz;++i) camera.move(p,23.+double(i)/hz,1./hz,0,1,0,false);
        check(dot(unit(camera.eye-from),facing.x)>.999999 &&
              dot(camera.viewAxes().y,facing.y)>.999999,"inertial strafe without horizon drift");
    }
    for(bool boost:{false,true}) {
        const Vec start=pole*(p.radius*sys.limit*.6);
        SkewCamera cruise(start,northFrame(pole),0.,0.);
        for (int j=0;j<60;++j) cruise.move(p,30.+j*tick,tick,1,0,0,boost);
        check(std::abs((cruise.eye-start).length()/p.radius-(boost ? 36. : 12.)*sys.homeScale)<1.e-6,
              "capped speed in open space");
        check(std::abs((limitSkew(start,start*3.,p,31.)/p.radius-solarSystem(p,31.).sun.center).length()-sys.limit)<1.e-6,
              "bounded solar-system travel");
    }
    SkewCamera descent(pole*(p.radius+band.end+2.),northFrame(pole),0.,-1.45);
    descent.move(p,0.,0.,0,0,0,false);
    descent.bank(2.4);
    for(int i=0;i<12*60 && descent.attitude;++i) {
        const auto before=descent.viewAxes();
        descent.move(p,i*tick,tick,1,0,0,true);
        const auto frame=descent.viewAxes();
        check(dot(before.y,frame.y)>.98 && (cross(frame.x,frame.y)-frame.z).length()<1.e-9,
              "smooth descent through orbit handoff");
    }
    check(!descent.attitude,"terrain-aligned camera on return");
}

static void checkSystems() {
    int moons=0, companions=0, barren=0, wet=0, partial=0;
    for(int r:{minPlanetRadius,defaultPlanetRadius,maxNewRadius}) for(uint32_t s=0;s<128;++s) {
        Planet home;
        home.seed=s;
        home.radius=r;
        home.allBiomes=(s%2)==0;
        home=bodyPlanet(home,0);
        const auto spec=systemSpec(home);
        check(spec.count>=4 && spec.count<=7 && spec.sunRadius<=maxNewRadius,"bounded system");
        check(home.allBiomes==(!home.biomeMask),"home profile");
        if(home.lunar) ++barren;
        if(spec.bodies[1].kind==1) ++moons;
        else ++companions;
        bool inner=false, outer=false;
        int gas=0;
        for(int j=0;j<spec.count;j++) {
            auto b=spec.bodies[j];
            check(b.radius>=minPlanetRadius && b.radius<=maxNewRadius,"bounded body");
            if(j>=2) {
                inner|=b.orbit<600.;
                outer|=b.orbit>600.;
            }
            if(b.kind==2) {++gas; continue;}
            auto p=bodyPlanet(home,j);
            auto copy=systemSpec(p);
            check(copy.count==spec.count && copy.bodies[j].seed==b.seed &&
                  copy.bodies[j].radius==b.radius && p.radius==b.radius,"body frame retains system");
            const auto climate=climateProfile(p);
            if(p.lunar) {
                check(climate.modes==2 && !cloudCover(p,{},Vec{1,0,0},190.),"airless");
            } else if(j) {
                if(climate.allows(3)) ++wet;
                if(!climate.allows(3)) ++partial;
            }
            for(int i=0;i<6;++i) {
                Vec n=unit({cos(i*1.87),sin(i*2.1),.49});
                auto at=sample(p,n);
                check(std::isfinite(at.height) && (!p.lunar || at.height>0.),"safe airless height");
                check(!p.biomeMask || (p.biomeMask & biomeMask(at)),"restricted habitats");
                auto weather=weatherAt(p,{},n,i*137.);
                check((climate.allows(2)||!weather.x) && (climate.allows(3)||weather.x<.83) &&
                      (climate.allows(4)||!weather.y) && (climate.allows(5)||!weather.z),"climate selection");
            }
            if(j) for(double time:{0.,633.,14500.}) {
                const auto here=solarSystem(home,time), there=solarSystem(p,time);
                const auto& target=here.other(j-1);
                const Vec ray=unit({-.4,.7,.21});
                check((here.celestial.local(ray)-there.celestial.local(target.axes.local(ray))).length()<1.e-10,
                      "fixed stars across the camera frame change");
                if(j!=1) continue;
                check(dot(unit(there.moon.center),{0,0,1})>.999999999,"locked compass");
                const Vec toHome=here.moon.axes.world(there.moon.center)*p.radius;
                check((here.moon.center*r+toHome).length()<1.e-5,"reciprocal frame origin");
                check((here.sun.center*r-here.moon.center*r-here.moon.axes.world(there.sun.center)*p.radius).length()<1.e-4,
                      "reciprocal sun position");
            }
        }
        check(inner && outer && gas==1,"inner and outer worlds");
    }
    check(moons && companions && barren && wet && partial,"system diversity");
}

int main() {
    checkSystems();
    check(gasCloudDepth(1.03)==0. && gasCloudDepth(1.)==1. && gasCloudDepth(.96)==1.,
          "gas clouds stay close to the visible disc");
    check(gasDiveRange(5.)>gasCloudTop && gasDiveRange(7.)<1. &&
          gasDiveRange(7.)>gasRespawn && gasDiveRange(8.2)<gasRespawn,
          "automatic descent passes through the cloud tops before respawn");
    for (double radius:{500.,45000.,637813.}) for(bool boost:{false,true}) {
        const Vec at{0.,radius,0.}, strafe{radius*.003,0.,0.};
        const Vec inward{0.,-radius*.003,0.};
        const Vec move=SkewCamera::gasApproach(at,strafe+inward,radius,tick,boost);
        check(move.x==strafe.x && move.y<0. && -move.y<radius*.061*tick,
              "only inward speed eases on gas entry");
        check((SkewCamera::gasApproach(at,strafe-inward,radius,tick,boost)-(strafe-inward)).length2()==0.,
              "gas entry permits immediate retreat");
    }
    for (int r : {500,850,1200,2000}) {
        Planet tiny;
        tiny.radius=r;
        const auto band=orbitBand(tiny);
        check(band.start>.12*r && band.start<.14*r && band.end<.24*r,
              "cloud handoff follows small-world relief");
    }
    for (double radius:{double(minPlanetRadius),45000.,maxPlanetRadius}) {
        Planet world;
        world.radius=radius;
        checkSkew(world);
    }
    Planet p;
    p.climate = p.basin = p.weathered = true;
    check(!p.largeWorld() && p.flightLimit()==440. && p.altitudeLimit()==500., "classic limits");
    check(scenery::layerShift(p)==46, "legacy saved plant keys");
    check(p.radius==45000. && minPlanetRadius==500, "planet size defaults");
    for (int r:{minPlanetRadius,1000,4000}) {
        Planet small=p;
        small.radius=r;
        Body walker=spawn(small,372,{});
        const Vec start=walker.foot;
        check(start.length()>r,"dry small-world spawn");
        Motion walk{};
        walk.forward=1.;
        for (int i=0;i<40;i++) move(walker,walk,small,{});
        check((walker.foot-start).length()>1.,"small-world walking");
        Block cube{1,walker.foot+walker.axes.y*.5,walker.axes,1.,0};
        check(canBuildAt(cube,{},small),"small-world cube placement");
        double level=sample(small,unit(start)).height;
        check(applyTerrain(small,{TerrainTool::Raise,start,8.,0.}),"small-world brush");
        check(fabs(sample(small,unit(start)).height-level-.35)<1.e-5,"brush uses physical metres");
    }
    p.radius=maxPlanetRadius;
    check(scenery::layerShift(p)==54, "worldwide plant keys");
    Vec peak{};
    double highest=0.;
    std::array<int,habitatCount> counts{};
    int land=0, adjacent=0, mountains=0, regional=0, connected=0;
    // Equal-area Fibonacci samples cover both polar caps and the date line.
    constexpr int count=180000;
    for(int i=0;i<count;++i) {
        const double y=1.-(2.*i+1.)/count, a=i*2.399963229728653, r=sqrt(1.-y*y);
        Vec n{r*cos(a), y, r*sin(a)};
        auto s=sample(p,n);
        check(s.height>=-500. && s.height<9500. && s.heat>=0. && s.heat<=1., "invalid sample");
        if(s.height<0.) continue;
        ++land;
        if(s.height>2000.) ++mountains;
        if(s.height>highest) { highest=s.height; peak=n; }
        Habitat zone=habitatOf(s);
        ++counts[int(zone)];
        if(habitatOf(sample(p,unit(n+northFrame(n).x*(10000./p.radius))))==zone) ++adjacent;
        auto neighbor=sample(p,unit(n+northFrame(n).x*(75000./p.radius)));
        if(habitatOf(neighbor)==zone) ++regional;
        if(s.height>2000. && neighbor.height>2000.) ++connected;
    }
    check(mountains>0 && land>0,"missing land or mountains");
    std::cout<<"Land "<<land<<" above 2 km "<<mountains<<" peak "<<highest
             <<" m, same biome at 10 km "<<100.*adjacent/land
             <<"%, at 75 km "<<100.*regional/land<<"%, mountain continuity at 75 km "<<100.*connected/mountains<<"%\n";
    for(int i=0;i<habitatCount;i++) std::cout<<habitatNames[i]<<" "<<counts[i]<<"\n";
    check(highest>5500. && highest<9000., "summit range");
    check(mountains>land/100 && mountains<land/3, "mountain coverage");
    check(adjacent>.89*land && regional>.67*land,"regional biome continuity");
    check(connected>.65*mountains,"mountain chains");
    Planet desert=p;
    desert.seed=3081992;
    const auto dunes=destination(desert,Region::Dunes);
    check(sample(desert,dunes.axes.y).dune>.80,"dune arrival on open sand");
    double grade=0.;
    for(double distance:{1750.,3500.,7100.}) {
        auto ridge=unit(dunes.foot+dunes.axes.forward(0.)*distance);
        grade=std::max(grade,(surface(desert,ridge).length()-dunes.foot.length())/distance);
    }
    check(grade>.12,"dunes face rising mountain walls");
    Planet previous=p;
    previous.legacyRanges=true;
    const Vec crown=unit(Vec{-2117044.5897137811,6008577.7832163349,450479.44322374969});
    check(std::abs(sample(previous,crown).height-8396.997)<.02,"legacy summit height");
    for (int i=0;i<habitatCount;i++) check(counts[i]>0,habitatNames[i]);
    Vec pos=peak*(p.radius+highest);
    check(applyTerrain(p,{TerrainTool::Raise,pos,8.,0.}),"edit above old altitude limit");
    check(fabs(sample(p,peak).height-highest-.35)<1.e-5,"summit brush displacement");
    check(applyTerrain(p,{TerrainTool::Flatten,pos,8.,highest}),"flatten above old altitude limit");
    check(fabs(sample(p,peak).height-highest)<1.e-5,"flatten height");
    Body b{northFrame(peak),peak*walkRadius(p,peak)};
    const double start=b.foot.length();
    Motion fly{}; fly.flying=true; fly.vertical=1;
    for(int i=0;i<60;++i) move(b,fly,p,{});
    check(fabs(b.foot.length()-start-8.)<.01,"high-altitude flight");
    std::stringstream stream;
    stream.precision(17);
    Block first{1,pos,b.axes,1.,0},second{};
    stream<<first;
    check(bool(stream>>second) && (second.center-pos).length()<1.e-6, "high-altitude block roundtrip");
    return 0;
}
