#include "weathering.hpp"
#include <iostream>
#include <stdexcept>

using namespace skybox;
namespace {
void check(bool ok,const char* message) {
    if(!ok) throw std::runtime_error(message);
}
void checkFractures() {
    const frost::Bedrock stone(3081991u),other(97013u);
    constexpr double spacing=.8660254037844386;
    int intact=0,upper=0,both=0,changed=0,cracks=0;
    for(int j=-24;j<24;++j) for(int i=-24;i<24;++i) {
        double x=i+.5*j, z=spacing*j;
        double loss=stone.retreat(x,z,0.);
        check(loss==0.,"Dry joints lost material");
        for(double age:{.25,.5,.75,1.}) {
            double next=stone.retreat(x,z,age);
            check(next>=loss && next<=4.06,"Detached rock reappeared or core eroded");
            loss=next;
        }
        if(loss==0.) ++intact;
        else if(loss<2.04) ++upper;
        else ++both;
        if(fabs(loss-other.retreat(x,z,1.))>.1) ++changed;
        // After the initial storms the joint can open before either
        // adjacent shard has lost its connection to the core.
        if(stone.retreat(x,z,.25)==0. && stone.retreat(x+1.,z,.25)==0. &&
           stone.retreat(x+.5,z,.25)>.04) ++cracks;
        // Cross row and column changes in the Voronoi search window.
        for(double t:{.0,.21,.5}) {
            auto at=[&](double u,double v) {return stone.retreat(x+u,z+v,1.);};
            check(fabs(at(.5+1e-6,t)-at(.5-1e-6,t))<.001,"Column seam");
            check(fabs(at(t,.5*spacing+1e-6)-at(t,.5*spacing-1e-6))<.001,"Row seam");
        }
    }
    check(intact>100 && upper>100 && both>50,"Missing intact, detached or deeply fractured rock");
    check(changed>400 && cracks>100,"Missing seeded fractures or early joint opening");
}
void checkClimate() {
    double damp=0.,dry=0.,warm=0.;
    for(int i=0;i<1000;++i) {
        Vec p=unit({45000.,i*.81,39.*sin(i*.031)})*45000.;
        auto depth=[&](double heat,double rain) {
            return frostRetreat(p,3081991u,202.,.7,.93,heat,rain,0.,0.,0.);
        };
        damp+=depth(.23,.66);
        dry+=depth(.23,.0);
        warm+=depth(.92,.66);
        check(frostRetreat(p,3081991u,91.,0.,0.,.3,.6,0.,0.,0.)==0.,"Fractures reached soil");
    }
    check(damp>dry && damp>warm,"Freeze-thaw lost its climate response");
}
void checkPlanet(uint32_t seed) {
    Planet old;
    old.seed=seed;
    old.climate=old.basin=true;
    Planet fresh=old;
    fresh.weathered=true;
    Vec peak{};
    int changed=0;
    double biggest=0.;
    constexpr int count=16384;
    for(int i=0;i<count;++i) {
        const double y=2.*(i+.5)/count-1.,r=sqrt(1.-y*y),a=i*2.399963229728653;
        Vec n{r*cos(a),y,r*sin(a)};
        auto s=sample(old,n),t=sample(fresh,n);
        double delta=s.height-t.height;
        check(delta>=0. && delta<4.63,"Unsafe or additive rock loss");
        if(s.height<=38. || s.river>=.16 || s.dune>=.14 || s.wash>=.52)
            check(delta==0.,"Fractures reached shore, channel or sand");
        if(delta>.1) ++changed;
        if(delta>biggest) {
            peak=n;
            biggest=delta;
        }
    }
    check(changed>10 && biggest>1.,"Weathering missing in terrain sampler");
    auto before=sample(fresh,peak);
    auto edited=fresh;
    check(applyTerrain(edited,{TerrainTool::Raise,surface(fresh,peak),6.}),"Brush rejected");
    check(fabs(sample(edited,peak).height-before.height-.35)<1e-7 &&
          sample(fresh,peak).height==before.height,"Weathering changed a brush edit or snapshot");
    fresh.weather=2;
    fresh.hour=20.;
    check(sample(fresh,peak).height==before.height,"Rock moved with live weather");
    std::cout<<"seed "<<seed<<" changed "<<changed<<"/"<<count<<" by >10 cm, maximum "
             <<biggest<<" m\n";
}
}
int main() {
    checkFractures();
    checkClimate();
    checkPlanet(3081991u);
    checkPlanet(97102u);
}
