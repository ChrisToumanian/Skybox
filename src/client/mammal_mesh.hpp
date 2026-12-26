#pragma once
#include "net.hpp"
#include "mesh.hpp"
#include <fstream>

namespace skybox {
namespace wildlifeArt {
// Files produced by tools/wildlife.py. The last four bytes of each vertex
// contain leg influence, front/rear blend, neck influence and tail influence.
inline constexpr const char* species[]={"bears","wolves","mountain-lions","foxes","squirrels","deer"};
struct Point {
    Float3 p, n;
    float u,v;
    uint8_t leg,front,head,tail;
};
static_assert(sizeof(Point)==36);
struct Skin {
    std::vector<Point> points;
    std::vector<uint16_t> triangles;
    Skin(const char* name,int lod) {
        const char* file[]={"body.owm","middle.owm","far.owm"};
        std::ifstream f(home()/"assets"/"wildlife"/name/file[lod],std::ios::binary);
        uint32_t header[3]{};
        auto read=[&](void* ptr,size_t bytes){return bool(f.read(static_cast<char*>(ptr),bytes));};
        if (!read(header,sizeof header) || header[0]!=0x314d574f || !header[1] ||
            header[1]>32768 || header[2]>65535 || header[2]%3)
            throw std::runtime_error("Invalid wildlife mesh header");
        points.resize(header[1]);
        triangles.resize(header[2]);
        if (!read(points.data(),sizeof(Point)*points.size()) ||
            !read(triangles.data(),sizeof(uint16_t)*triangles.size()) ||
            std::any_of(triangles.begin(),triangles.end(),[&](uint16_t i){return i>=points.size();}))
            throw std::runtime_error("Invalid wildlife mesh data");
    }
};
inline const Skin& skin(int type,int lod) {
    static std::array<std::array<std::unique_ptr<Skin>,3>,6> models;
    auto& model=models[type][lod];
    if (!model) model=std::make_unique<Skin>(species[type],lod);
    return *model;
}
} // namespace wildlifeArt

inline void drawMammal(Mesh& mesh,int kind,Vec foot,Vec forward,Vec up,Vec coat,double t,
                       double speed,double idle,bool distant,double size,double distance=0.) {
    if (kind<1 || kind>6) return;
    const int index=kind-1;
    struct Motion { double height,neck,chin,cycle,stride; };
    static constexpr Motion presets[]={
        {1.36,.25,.74,6.1,.177}, {1.01,.34,.709,8.4,.225}, {.908,.41,.708,8.7,.24},
        {.522,.194,.67,12.6,.247},{.295,.051,.49,18.,.17},{1.48,.31,.611,7.5,.186}
    };
    const auto& m=presets[index];
    const auto& art=wildlifeArt::skin(index,distance>29.*m.height ? 2 : distant || distance>10.*m.height ? 1 : 0);
    const double move=smooth(.01,.68,speed), run=smooth(1.65,4.2,speed);
    const double step=idle*m.cycle;
    double bound=kind==5 ? move*4.*t*(1.-t) : run*smooth(-.3,1.,sin(step));
    double breath=.0065*sin(idle*2.18)*(1.-move);
    double bob=m.height*(move*.012*cos(step*2.)+.074*bound);
    // Compute gestures just once per animal. The clock already includes its
    // network ID, so neighbours don't all look up at once. Keep the short
    // walking segments from interrupting the longer gestures abruptly.
    double quiet=(1.-run)*(1.-move*smooth(0.,.22,t)*(1.-smooth(.73,1.,t)));
    double listen=quiet*smooth(.64,.94,cos(idle*.73-1.18));
    double forage=quiet*smooth(.38,.91,cos(idle*.73+1.86));
    double glance=listen*sin(.397*idle+.54);
    double twitch=quiet*smooth(.936,.997,cos(1.58*idle+.87));
    double pitch=-.065*run+.025*sin(2.*idle+step*.35);
    double yaw=(.103*sin(.97*idle)+.082*sin(.34*idle))*(1.-.84*move);
    double roll=0., lower=0., paw=0., lash=0., tailLift=0.;
    switch (kind) {
    case 1: // Bear noses along a scent, shifting weight onto the far paw.
        pitch+=.19*listen-forage*(.32+.04*sin(8.*idle));
        yaw+=.16*forage*sin(3.1*idle)+.17*glance;
        lower=.033*forage;
        paw=.54*forage*smooth(.1,.96,cos(idle*2.9));
        break;
    case 2: // Wolf lifts its muzzle into the breeze.
        pitch+=listen*(.326+.027*sin(idle*9.6))-.26*forage;
        yaw+=.25*glance;
        roll=.092*glance;
        tailLift=.089*listen;
        break;
    case 3: // Cat compresses its shoulders, then flicks the tip of its tail.
        pitch+=.126*listen-.15*forage;
        yaw+=.28*glance;
        lower=.063*forage;
        lash=.105*twitch;
        break;
    case 4: // Fox cocks its head and holds up a front paw.
        pitch+=.091*listen-.28*forage;
        yaw+=.28*glance;
        roll=.226*glance;
        paw=.8*listen;
        tailLift=.072*listen;
        break;
    case 5: // Squirrel samples a seed with quick, paired nibbles.
        pitch+=.21*listen+forage*(.056*sin(22.*idle)-.22);
        yaw+=.29*glance;
        lash=.133*twitch*sin(idle*14.);
        break;
    case 6: // Doe browses below her shoulders, then raises her head to scan.
        pitch+=.102*listen-forage*(.87+.043*sin(6.2*idle));
        lower=.066*forage;
        yaw+=.28*glance;
        tailLift=.061*twitch;
        break;
    }
    double ears[2]={twitch,quiet*smooth(.937,.997,cos(1.32*idle-.52))};
    double wave=sin(idle*(kind==3?1.52:2.8))*(kind==5?.135:.091);
    const Vec sideAxis{cos(yaw),0.,-sin(yaw)},hz{sin(yaw)*cos(pitch),sin(pitch),cos(yaw)*cos(pitch)};
    const Vec hx=sideAxis*cos(roll)+cross(hz,sideAxis)*sin(roll);
    const Vec hy=cross(hz,hx),pivot{0.,m.height*m.chin,m.neck};
    auto turn=[&](Vec p){return hx*p.x+hy*p.y+hz*p.z;};
    Vec right=unit(cross(forward,up));
    auto rotate=[&](Vec p){return right*p.x+up*p.y+forward*p.z;};
    struct Paw {double swing,rise;};
    Paw feet[2][2];
    for(int side=0;side<2;++side) for(int fore=0;fore<2;++fore) {
        double phase=step+3.14159265*(fore+side*(1.-.79*run));
        double lift=std::max(0.,cos(phase));
        feet[side][fore]={move*sin(phase)*m.stride*(1.+.61*run),move*lift*lift*(.098+.057*run)};
    }
    feet[1][1].rise+=.078*paw;
    feet[1][1].swing-=.049*paw;
    const Float3 pigment{5.+std::min(.999,coat.x),coat.y,coat.z};
    auto first=uint32_t(mesh.vertices.size());
    mesh.vertices.resize(first+art.points.size());
    auto* out=mesh.vertices.data()+first;
    for (auto& v:art.points) {
        Vec p=v.p,n=v.n;
        double h=p.y/m.height;
        if (v.head) {
            if (h>.865 && (kind==2 || kind==4 || kind==5 || kind==6)) {
                double ear=ears[p.x>0]*smooth(.865,.997,h)*smooth(.036,.114,fabs(p.x)/m.height);
                p.z-=m.height*.034*ear;
                p.x+=p.x*.13*ear;
            }
            Vec r=p-pivot;
            p=p+(turn(r)-r)*(v.head/255.);
            n=n+(turn(n)-n)*(v.head/255.);
            p.y-=m.height*lower*(v.head/255.);
        }
        double leg=v.leg/255.;
        if (v.tail) {
            // The imported tail envelope includes some hind feet. Isolate
            // the plume from the hocks before applying the tip gesture.
            constexpr double rump[]={0.,.40,.55,.33,.12,.36};
            constexpr double end[]={1.,.70,.89,.61,.88,.43};
            double tip=smooth(rump[index],end[index],kind==5 ? h : -v.p.z/m.height);
            if (kind==6) tip*=smooth(.41,.55,h);
            double tail=tip*(v.tail/255.);
            p.x+=m.height*tail*(wave+lash*tip);
            p.y+=m.height*tail*tailLift;
            leg=std::min(1.,leg+(v.tail/255.-tail)*(1.-smooth(.21,.44,h)));
        }
        p.y+=(bob+m.height*(breath-.43*lower)*smooth(.1,.83,h))*(1.-leg);
        p.x-=m.height*.031*paw*smooth(.15,.64,h);
        if (leg>0. && (move>0. || paw>0.)) {
            // Blended skin weights keep the inside of each leg contiguous
            // as the fore and hind paws pass one another.
            const double side=smooth(-.055,.055,v.p.x/m.height), fore=v.front/255.;
            auto blend=[](Paw l,Paw r,double w) {
                return Paw{mix(l.swing,r.swing,w),mix(l.rise,r.rise,w)};
            };
            const Paw a=blend(blend(feet[0][0],feet[0][1],fore),
                              blend(feet[1][0],feet[1][1],fore),side);
            double lever=leg*m.height;
            double bend=sin(3.14159*std::clamp(h*2.35,0.,1.));
            p.z+=lever*(a.swing*(1.-1.38*h)+a.rise*bend*mix(.74,-.6,fore));
            p.y+=lever*(a.rise+bound*.048);
            n.y+=leg*a.swing*1.55*n.z;
        }
        // Reuse the otherwise empty paint bytes for a continuous coat
        // coordinate. It follows the bind pose across atlas seams and joints.
        auto channel=[](double c){return uint32_t(std::clamp(c,0.,1.)*255.+.5);};
        uint32_t rest=channel(.5+.81*v.p.x/m.height) |
                     (channel(.94*v.p.y/m.height)<<8) |
                     (channel(.5+.326*v.p.z/m.height)<<16);
        *out++={foot+rotate(p)*size,rotate(n),pigment,{v.u,v.v,-10.-index},rest};
    }
    // The renderer's animal frame has reversed handedness.
    auto base=mesh.indices.size();
    mesh.indices.resize(base+art.triangles.size());
    for(size_t i=0;i<art.triangles.size();i+=3) {
        mesh.indices[base+i]=first+art.triangles[i];
        mesh.indices[base+i+1]=first+art.triangles[i+2];
        mesh.indices[base+i+2]=first+art.triangles[i+1];
    }
}
} // namespace skybox
