#pragma once
#include "net.hpp"
#include "mesh.hpp"
#include "rabbit_mesh.hpp"
#include "fish.hpp"
#include <fstream>

namespace skybox {
namespace wildlifeArt {
// In bind-height units. The source cat is already looking slightly to
// one side, so both eye sockets need independent coordinates.
struct Orbit { Vec left,right,iris; double radius,side,aperture,pupil; };
inline constexpr Orbit orbits[]={
    {{-.049,.705,.502},{.049,.704,.502},{.53,.278,.109},.0144,.35,.81,.97},
    {{-.054,.802,.631},{.056,.802,.631},{.87,.542,.167},.0178,.45,.70,.90},
    {{-.155,.812,.833},{-.038,.814,.874},{.68,.573,.238},.0182,.29,.82,.97},
    {{-.049,.796,.539},{.048,.795,.538},{.88,.461,.108},.0178,.54,.73,.58},
    {{-.102,.604,.436},{.104,.604,.429},{.42,.223,.105},.027,.89,.96,1.},
    {{-.049,.883,.339},{.049,.884,.341},{.54,.307,.146},.0142,.71,.75,1.19},
    {{-.063,.806,.698},{.063,.806,.698},{.59,.355,.155},.0218,.42,.81,.89},
    {{-.059,.722,.341},{.058,.722,.341},{.58,.324,.164},.0152,.91,.78,1.10},
    {{-.067,.908,.442},{.066,.908,.442},{.61,.36,.166},.0162,.81,.79,.98},
    {{-.045,.806,.349},{.045,.806,.349},{.59,.35,.159},.0161,.92,.79,.97},
    {{-.087,.722,.453},{.088,.722,.454},{.65,.39,.163},.0178,.75,.75,.93},
    {{-.059,.852,.398},{.059,.852,.398},{.49,.289,.13},.0175,.91,.78,1.02},
    {{-.083,.836,.754},{.083,.836,.754},{.87,.59,.147},.0248,.35,.78,.83},
    {{-.080,.744,.807},{.080,.744,.808},{.49,.681,.31},.0254,.25,.79,.72},
    {{-.136,.682,.708},{.139,.682,.714},{.49,.269,.13},.0312,.55,.88,.93},
    {{-.068,.681,.555},{.069,.681,.555},{.46,.295,.145},.0166,.66,.79,.99}
};
// Files produced by tools/wildlife.py. The last four bytes of each vertex
// contain leg influence, front/rear blend, neck influence and tail influence.
inline constexpr const char* species[]={
    "bears","wolves","mountain-lions","foxes","squirrels","deer",
    "arctic-fox","moose","bactrian-camel","saiga-antelope","wild-boar",
    "zebra","jaguar","fishing-cat","red-panda","polar-bear"
};
// The wire IDs for reptiles, birds and fish lie between the original
// mammals and the habitat set. Keep texture layers compact.
inline int indexOf(int kind) {
    return aquatic::landMammal(kind) ? kind-aquatic::firstLand+6 : kind-1;
}
struct Motion { double height,neck,chin,cycle,stride,socket,rump,tailEnd; };
inline constexpr Motion presets[]={
    {1.36,.25,.74,6.1,.177,.38,0.,1.},
    {1.01,.34,.709,8.4,.225,.441,.40,.70},
    {.908,.41,.708,8.7,.24,.42,.55,.89},
    {.522,.194,.67,12.6,.247,.374,.33,.61},
    {.295,.051,.49,18.,.17,.115,.12,.88},
    {1.48,.31,.611,7.5,.186,.427,.36,.409},
    {.443,.144,.649,12.8,.222,.391,.395,.723},
    {2.69,.537,.615,5.8,.145,.445,.432,.474},
    {2.26,.458,.612,5.25,.164,.513,.488,.565},
    {1.127,.236,.676,8.9,.229,.552,.388,.46},
    {1.045,.296,.566,8.04,.153,.411,.547,.68},
    {1.975,.338,.621,6.42,.183,.50,.435,.521},
    {.906,.348,.646,8.72,.225,.398,.54,.81},
    {.482,.207,.645,10.36,.221,.374,.525,.835},
    {.446,.163,.563,11.9,.134,.36,.453,.895},
    {1.54,.50,.649,5.8,.161,.368,0.,1.}
};
static_assert(std::size(species)==std::size(presets));
static_assert(std::size(species)==std::size(orbits));
static_assert(std::size(species)==6+aquatic::modelCount-aquatic::firstLand);
struct Point {
    Float3 p, n;
    float u,v;
    uint8_t leg,front,head,tail;
};
static_assert(sizeof(Point)==36);
struct Skin {
    // Derived once per LOD, never serialized into the skypack mesh.
    struct Body {
        float side,chest,upper;
        uint32_t rest;
    };
    std::vector<Point> points;
    std::vector<uint16_t> triangles;
    std::vector<Body> frame;
    Skin(const char* name,int lod) {
        const char* file[]={"body.owm","middle.owm","far.owm"};
        std::ifstream f(home()/"assets"/"wildlife"/name/file[lod],std::ios::binary);
        readMesh(f);
    }
    explicit Skin(std::istream& f) { readMesh(f); }
    void readMesh(std::istream& f) {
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
    static Body weights(Vec p,double tail) {
        auto channel=[](double c){return uint32_t(std::clamp(c,0.,1.)*255.+.5);};
        uint32_t rest=channel(.5+.81*p.x) | (channel(.94*p.y)<<8) | (channel(.5+.326*p.z)<<16);
        return {float(std::clamp(5.*p.x,-1.,1.)),float(smooth(-.24,.21,p.z)),
                float(smooth(.23,.67,p.y)*(1.-tail)),rest};
    }
    void fitWithers(double height) {
        // A row of tiny folded tufts on the imported doe catches light
        // like feathers. Fit one tangent plane across each tuft, weighting
        // by actual triangle area rather than the many split UV vertices.
        struct Patch { Vec center,area; };
        std::vector<Patch> surface;
        auto nearNeck=[](Vec p){
            return p.y>.47 && p.y<.805 && p.z>.012 && p.z<.359;
        };
        for (size_t i=0;i<triangles.size();i+=3) {
            Vec a=Vec(points[triangles[i]].p)/height;
            if (!nearNeck(a)) continue;
            Vec b=Vec(points[triangles[i+1]].p)/height;
            Vec c=Vec(points[triangles[i+2]].p)/height;
            surface.push_back({(a+b+c)/3.,cross(b-a,c-a)});
        }
        for (auto& v:points) {
            Vec p=Vec(v.p)/height;
            if (!nearNeck(p)) continue;
            double amount=smooth(.545,.61,p.y)*(1.-smooth(.74,.782,p.y))
                         *smooth(.05,.138,p.z)*(1.-smooth(.298,.327,p.z));
            if (amount==0.) continue;
            Vec n{},center{};
            double weight=0.;
            for(auto& sample:surface) {
                double k=1.-(p-sample.center).length2()/(.047*.047);
                if (k<=0.) continue;
                double w=sample.area.length()*k*k;
                n=n+sample.area*(k*k);
                center=center+sample.center*w;
                weight+=w;
            }
            if (weight<1.e-9 || n.length2()<1.e-16) continue;
            n=unit(n);
            v.p=(p+n*(amount*.7*dot(center/weight-p,n)))*height;
            v.n=unit(n*amount+Vec(v.n)*(1.-amount));
        }
    }
    void fitBody(int type,double height) {
        if (type==5) fitWithers(height);
        frame.reserve(points.size());
        for (auto& v:points) {
            Vec p=Vec(v.p)/height;
            // Flatten the tiny folded-over patches on the bear's
            // shoulders. Blend both position and slope into the
            // surrounding convex surface, including duplicated UV seams.
            if (type==0 && fabs(p.x)>.303) {
                double y=p.y-.602,z=p.z-.121;
                double k=y>0.?1.76:.99;
                double sign=p.x>0.?1.:-1.;
                double influence=smooth(.303,.328,fabs(p.x))*(1.-smooth(.088,.145,fabs(y)))*
                    (1.-smooth(.024,.062,fabs(z)));
                p.x=mix(p.x,sign*(.354-k*y*y-2.67*z*z),influence);
                v.n=unit(Vec(v.n)*(1.-influence)+unit({sign,2.*k*y,5.34*z})*influence);
                v.p=p*height;
            }
            if (type==5 && p.z<-.357 && p.y>.555) {
                double taper=1.-.39*smooth(.381,.433,-p.z)*smooth(.555,.601,p.y);
                p.x*=taper;
                p.y=.631+(p.y-.631)*taper;
                v.p=p*height;
            }
            frame.push_back(weights(p,v.tail/255.));
        }
    }
};
inline const Skin& skin(int type,int lod) {
    static std::array<std::array<std::unique_ptr<Skin>,3>,std::size(species)> models;
    auto& model=models[type][lod];
    if (!model) {
        model=std::make_unique<Skin>(species[type],lod);
        model->fitBody(type,presets[type].height);
    }
    return *model;
}
} // namespace wildlifeArt

inline void drawMammal(Mesh& mesh,int kind,Vec foot,Vec forward,Vec up,Vec coat,double t,
                       double speed,double idle,bool distant,double size,double distance=0.) {
    if ((kind<1 || kind>6) && !aquatic::landMammal(kind)) return;
    const int index=wildlifeArt::indexOf(kind);
    const auto& m=wildlifeArt::presets[index];
    const int lod=distance>29.*m.height ? 2 : distant || distance>10.*m.height ? 1 : 0;
    const auto& art=wildlifeArt::skin(index,lod);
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
    case 32: // Polar bear tests the wind before nosing the ground.
        pitch+=.176*listen;
        [[fallthrough]];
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
    case 30: // Fishing cat watches the bank and tests it with one paw.
        paw=.69*forage;
        pitch-=.259*forage;
        [[fallthrough]];
    case 29:
    case 3: // Cat compresses its shoulders, then flicks the tip of its tail.
        pitch+=.126*listen-.15*forage;
        yaw+=.28*glance;
        lower=.063*forage;
        lash=.105*twitch;
        break;
    case 23:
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
        tailLift=-1.01+.83*twitch+.95*run;
        break;
    case 24: // Heavy antlers swing in a restrained arc.
        pitch+=.096*listen-.34*forage;
        yaw+=.14*glance;
        lower=.041*forage;
        break;
    case 25: // Counter the swaying pace with a slow nod.
        pitch+=.147*listen-.281*forage+.051*move*sin(step);
        roll=.041*move*cos(step);
        yaw+=.185*glance;
        break;
    case 26: case 28: // Grazers lower the neck and twitch the tail.
        pitch+=.115*listen-forage*(.795+.037*sin(5.4*idle));
        lower=.068*forage;
        yaw+=.179*glance;
        lash=.071*twitch;
        break;
    case 27: // Boar roots along the ground.
        pitch+=.066*listen-forage*(.42+.064*sin(8.5*idle));
        yaw+=.183*forage*sin(3.5*idle);
        lower=.07*forage;
        break;
    case 31: // Red panda tilts its head, sniffs and flicks the brush.
        roll=.18*glance;
        pitch+=.18*listen-.211*forage+.045*forage*sin(11.4*idle);
        yaw+=.176*glance;
        tailLift=.089*listen;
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
        // A camel paces, moving the two legs on the same side together.
        double phase=step+3.14159265*(fore*(kind==25 ? .11+.89*run : 1.)+side*(1.-.79*run));
        double lift=std::max(0.,cos(phase));
        feet[side][fore]={move*sin(phase)*m.stride*(1.+.61*run),move*lift*lift*(.098+.057*run)};
    }
    feet[1][1].rise+=.078*paw;
    feet[1][1].swing-=.049*paw;
    // Transfer weight onto the supporting leg, lifting the shoulder
    // blade opposite it. Let the pelvis lead the rib cage in a gallop.
    const double carriage=move*sin(step+.41)*(1.-.64*run);
    const double heave=move*cos(step+.22)*(kind==3?.042:kind==1?.025:.021);
    const double inhale=breath*(kind==5?5.2:3.1);
    const double noseSway=m.height*.016*carriage;
    const double flagCos=cos(tailLift),flagSin=sin(tailLift);
    auto flag=[&](Vec q){return Vec{q.x,flagCos*q.y-flagSin*q.z,flagSin*q.y+flagCos*q.z};};
    const double tuck=kind==5 ? bound*(.42-.84*t) : 0.;
    // Hocks attach below the sternum. Restrict the drive to that area
    // instead of pulling a wedge out of the abdomen on the return stroke.
    auto torso=[&](Vec& p,Vec& n,const wildlifeArt::Skin::Body& w,double leg,double head) {
        const double upper=w.upper*(1.-leg);
        const double ribs=upper*(1.-head);
        const double side=w.side,chest=w.chest;
        const double arc=heave*ribs*(.74-1.74*chest);
        p.x+=upper*noseSway*(2.*chest-1.)+p.x*ribs*inhale;
        p.y+=side*m.height*arc;
        p.z+=side*m.height*carriage*ribs*(.027-.058*chest);
        n.x-=arc*5.*n.y;
    };
    const Float3 pigment{5.+std::min(.999,coat.x),coat.y,coat.z};
    auto first=uint32_t(mesh.vertices.size());
    mesh.vertices.resize(first+art.points.size());
    auto* out=mesh.vertices.data()+first;
    for (size_t i=0;i<art.points.size();++i) {
        const auto& v=art.points[i];
        Vec p=v.p,n=v.n;
        double h=p.y/m.height;
        if (v.head) {
            if (h>.865 && (kind==2 || kind==4 || kind==5 || kind==6 || kind==23 || kind==28 || kind==31)) {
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
            double tip=smooth(m.rump,m.tailEnd,kind==5 ? h : -v.p.z/m.height);
            if (kind==6) tip*=smooth(.55,.602,h);
            double tail=tip*(v.tail/255.);
            p.x+=m.height*tail*((kind==6?.24:1.)*wave+lash*tip);
            if (kind==6) {
                // Hang the tail from its root, revealing the white
                // underside as the doe flags at the start of a run.
                Vec plume=p-Vec{0.,.631,-.36}*m.height;
                p=p+(flag(plume)-plume)*tail;
                n=n+(flag(n)-n)*tail;
            } else p.y+=m.height*tail*tailLift;
            leg=std::min(1.,leg+(v.tail/255.-tail)*(1.-smooth(.21,.44,h)));
        }
        if (kind==5) {
            // The squirrel mesh is upright with both forepaws folded.
            // Spring from the paired hind feet and let the tail trail.
            // Driving it as a quadruped tears the tail into the hind leg.
            double heel=(1.-smooth(.012,.162,h))*smooth(-.248,-.021,v.p.z/m.height);
            p.z+=m.height*(heel*.22*tuck-.051*bound*(v.tail/255.));
            p.y+=m.height*heel*.025*bound;
            leg=0.;
        } else leg*=1.-smooth(.14,m.socket,h);
        p.y+=(bob+m.height*(breath-.43*lower)*smooth(.1,.83,h))*(1.-leg);
        p.x-=m.height*.031*paw*smooth(.15,.64,h);
        if (lod<2) torso(p,n,art.frame[i],leg,v.head/255.);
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
            p.z+=lever*(a.swing*(1.-1.38*h)+a.rise*bend*mix(.56,-.43,fore));
            p.y+=lever*(a.rise*.79+bound*.048);
            n.y+=leg*a.swing*1.55*n.z;
        }
        // Reuse the otherwise empty paint bytes for a continuous coat
        // coordinate. It follows the bind pose across atlas seams and joints.
        *out++={foot+rotate(p)*size,rotate(n),pigment,{v.u,v.v,-10.-index},art.frame[i].rest};
    }
    // The renderer's animal frame has reversed handedness.
    auto base=mesh.indices.size();
    mesh.indices.resize(base+art.triangles.size());
    for(size_t i=0;i<art.triangles.size();i+=3) {
        mesh.indices[base+i]=first+art.triangles[i];
        mesh.indices[base+i+1]=first+art.triangles[i+2];
        mesh.indices[base+i+2]=first+art.triangles[i+1];
    }
    if (lod==0) {
        const auto& orbit=wildlifeArt::orbits[index];
        const double blink=smooth(.991,.9997,cos(1.61*idle+.45*sin(idle)));
        critter::Sculpt face{mesh,foot,right,up,forward,size};
        for (double side:{-1.,1.}) {
            Vec bind=(side<0 ? orbit.left : orbit.right)*m.height;
            const double h=bind.y/m.height, head=kind==5?.95:1.;
            Vec gaze=unit({side*orbit.side+(kind==3?-.32:0.),.029,sqrt(1.-orbit.side*orbit.side)});
            Vec p=bind+(turn(bind-pivot)-(bind-pivot))*head;
            p.y+=bob+m.height*((breath-.43*lower)*smooth(.1,.83,h)-lower*head);
            p.x-=m.height*.031*paw*smooth(.15,.64,h);
            torso(p,gaze,wildlifeArt::Skin::weights(bind/m.height,0.),0.,head);
            critter::eye(face,p,turn(gaze),m.height*orbit.radius,Vec{.148,.088,.057},orbit.iris,
                         orbit.pupil,orbit.aperture*(1.-.93*blink),false);
        }
    }
}
} // namespace skybox
