#include "mammal_mesh.hpp"

#ifdef SKYBOX_RABBIT_ART
#include "packed_art.hpp"

namespace skybox {
namespace {
Frame turnRabbit(double pitch,double yaw=0.) {
    Vec x{cos(yaw),0.,-sin(yaw)};
    Vec z{sin(yaw)*cos(pitch),sin(pitch),cos(yaw)*cos(pitch)};
    return {x,cross(z,x),z};
}

// Keep brush strokes attached to the bind pose through head and ear motion.
uint32_t coatPosition(Vec p) {
    auto channel=[](double x){return uint32_t(std::clamp(x,0.,1.)*255.+.5);};
    return channel(.5+p.x*5.) | (channel(p.y*4.)<<8) | (channel(.5+p.z*2.)<<16);
}
}

void drawRabbit(Mesh& mesh,Vec foot,Vec forward,Vec up,Vec coat,double hop,double speed,
                double idle,bool distant,double size,double earLength,double tailSize,double distance) {
    using wildlifeArt::Skin;
    static const auto models=[] {
        std::istringstream input(packedArt(311),std::ios::binary);
        return std::array<Skin,3>{Skin(input),Skin(input),Skin(input)};
    }();
    const int lod=(distant || distance>12.) ? 2 : distance>4.6 ? 1 : 0;
    const Skin& art=models[lod];
    const Frame world{unit(cross(forward,up)),up,forward};
    const Float3 pigment{5.+std::min(.999,coat.x),coat.y,coat.z};

    // A network move is one bound. Return to the exact same resting pose at
    // either endpoint even if the next server movement hasn't arrived yet.
    const double t=std::clamp(hop,0.,1.);
    const double arc=4.*t*(1.-t)*smooth(0.,.45,speed);
    const double run=smooth(1.,5.5,speed);
    const double airborne=arc*(.4+.6*run), quiet=1.-arc;
    // Short bounds call for a tighter stride so the toes still clear the
    // ground on takeoff and landing as the body follows a lower arc.
    const double push=.62*airborne*(1.-smooth(.18,.65,t));
    const double reach=.62*airborne*smooth(.25,.76,t);
    const double breath=.0024*sin(3.8*idle)*quiet;
    const double graze=quiet*smooth(.46,.93,cos(.92*idle+.85));
    const double perk=quiet*smooth(.54,.95,cos(.92*idle-2.2));
    const double sniff=quiet*sin(19.*idle)*(.0006+.0008*graze);
    const double blink=quiet*smooth(.991,.9998,cos(1.43*idle+.49*sin(.73*idle)));
    const double pitch=.38+.19*perk-.49*graze+.041*sin(1.95*idle)*quiet-.25*airborne;
    const Frame head=turnRabbit(pitch,quiet*(.12*sin(1.27*idle)+.28*perk*sin(.73*idle)));
    const Frame spine=turnRabbit(.21*push-.17*reach);
    const Frame tail=turnRabbit(-.19*perk+.4*push-.26*reach+.073*sin(5.1*idle));
    const Frame shoulder=turnRabbit(.94*reach-.32*push);
    const Frame wrist=turnRabbit(-1.01*reach-.18*push);
    const Frame hip=turnRabbit(-.74*push+.43*reach);
    const Frame knee=turnRabbit(.99*push-.32*reach);
    const Frame hock=turnRabbit(-.97*push-.26*reach);
    const Vec neck{0.,.086,.086}, rump{0.,.08,-.177}, chest{0.,.103,-.021};
    const Vec rise{0.,arc*(.046+.065*run),0.};
    Frame ears[2];
    for(int side=0;side<2;++side) {
        double phase=idle*2.1+side*2.52;
        double flick=quiet*smooth(.57,.95,cos(phase))*sin(phase*5.);
        // Each ear swivels independently when listening, then streams back.
        Frame tilt=turnRabbit(-pitch+.25+.29*graze-.22*perk+.83*airborne+.21*flick);
        double splay=(side ? 1. : -1.)*(.11+.12*graze+.19*flick-.11*airborne);
        ears[side]={tilt.world({cos(splay),-sin(splay),0.}),
                    tilt.world({sin(splay),cos(splay),0.}),tilt.z};
    }
    const auto first=uint32_t(mesh.vertices.size());
    mesh.vertices.resize(first+art.points.size());
    auto* out=mesh.vertices.data()+first;
    for(const auto& v:art.points) {
        Vec p=v.p, n=v.n;
        const double paw=v.leg/255.;
        if (v.head) {
            double cranial=v.head/255.;
            Vec face=p, normal=n;
            double weight=smooth(.13,.171,p.y)*smooth(.108,.135,p.z);
            if (weight>0.) {
                const int side=p.x>0.;
                Vec hinge{side ? .019 : -.019,.134,.158};
                Vec shaft=p-hinge;
                shaft.y*=earLength;
                face=face+(hinge+ears[side].world(shaft)-p)*weight;
                normal=n+(ears[side].world(n)-n)*weight;
            }
            if (lod==0) {
                Vec eye{std::abs(p.x-.001)-.026,p.y-.095,p.z-.202};
                face.y-=eye.y*blink*.88*(1.-smooth(.00011,.00046,eye.length2()));
                face.y+=sniff*smooth(.205,.232,p.z);
            }
            p=p+(neck+head.world(face-neck)-p+Vec{0.,.009+.011*perk-.017*graze,0.})*cranial;
            n=n+(head.world(normal)-n)*cranial;
        }
        if (v.tail) {
            double w=v.tail/255.;
            p=p+(rump+tail.world((p-rump)*tailSize)-p)*w;
            n=n+(tail.world(n)-n)*w;
        }
        // The rear legs drive first, then fold under the belly as the front
        // paws reach for the landing. The toes stay planted during breathing.
        if (v.leg && arc>0.) {
            // Distance from the sole along the mesh, baked by tools/rabbit.py.
            double limb=.2*(1.-paw);
            auto bend=[&](const Frame& rotation,Vec pivot,double start,double end) {
                double w=1.-smooth(start,end,limb);
                p=p+(rotation.world(p-pivot)-(p-pivot))*w;
                n=n+(rotation.world(n)-n)*w;
            };
            if (v.front) {
                bend(wrist,{0.,.021,.040},.034,.071);
                bend(shoulder,{0.,.108,.018},.065,.153);
                p.z+=(p.x>0. ? .007 : -.007)*paw*reach;
            } else {
                bend(hock,{0.,.016,-.147},.019,.064);
                bend(knee,{0.,.052,-.06},.072,.142);
                bend(hip,{0.,.122,-.118},.105,.194);
            }
        }
        p.y+=breath*smooth(.42,.8,1.-paw);
        p=chest+spine.world(p-chest)+rise;
        *out++={foot+world.world(p)*size,world.world(spine.world(unit(n))),pigment,
                {v.u,v.v,-26.},coatPosition(v.p)};
    }
    // The local tangent frame is left-handed.
    const auto base=mesh.indices.size();
    mesh.indices.resize(base+art.triangles.size());
    for(size_t i=0;i<art.triangles.size();i+=3) {
        mesh.indices[base+i]=first+art.triangles[i];
        mesh.indices[base+i+1]=first+art.triangles[i+2];
        mesh.indices[base+i+2]=first+art.triangles[i+1];
    }
}
} // namespace skybox
#else
// A clean source build uses the original procedural rabbit. Both models
// share the server's hop clock, short stride, and biome coat choices.
namespace skybox {
void drawRabbit(Mesh& mesh,Vec foot,Vec forward,Vec up,Vec coat,double hop,double speed,
                       double idle,bool distant,double size,double earLength,double tailSize,double /*distance*/) {
    using critter::Sample;
    using critter::Profile;
    using critter::Joint;
    using critter::Sculpt;
    using critter::dye;
    using critter::circle;
    const double phase=std::clamp(hop,0.,1.);
    const double flight=4.*phase*(1.-phase)*smooth(0.,.36,speed);
    const double run=smooth(.05,3.9,speed)*flight;
    const double push=flight*(1.-smooth(.27,.78,phase)),reach=flight*smooth(.23,.74,phase);
    const double lift=flight*(.046+.065*run);
    const double breath=.0022*sin(idle*3.71)*(1.-run);
    const double stride=flight*(.016+.031*run);
    const double still=(1.-run)*(1.-flight);
    const double nibble=still*smooth(.52,.92,cos(.92*idle+.85));
    const double perk=still*smooth(.61,.94,cos(.92*idle-2.2));
    const double chew=nibble*sin(20.*idle);
    const double nod=breath+.007*sin(idle*1.81)*(1.-run)-.037*run+.009*push-.018*reach
                    +.018*perk-.034*nibble+.002*chew;
    const double scan=.17*sin(1.28*idle)*(1.-run)+.22*perk*sin(.53*idle);
    const double pitch=.094*perk-.31*nibble+.024*chew;
    const Vec sideAxis{cos(scan),0.,-sin(scan)}, gaze{sin(scan)*cos(pitch),sin(pitch),cos(scan)*cos(pitch)};
    const Vec crown=cross(gaze,sideAxis);
    auto turn=[&](Vec p) { return sideAxis*p.x+gaze*p.z+crown*p.y; };
    Sculpt rabbit{mesh,foot+up*(size*lift),unit(cross(forward,up)),up,forward,size};
    const Vec cream=coat*.16+Vec{.765,.712,.635};
    const Vec saddle=coat*.61+Vec{.025,.018,.03};
    const Vec honey=coat*.86+Vec{.131,.084,.044};
    const Vec umber=coat*.28+Vec{.084,.048,.046};
    constexpr Profile shape[]={
      //         dorsal        ventral     half breadth
        {-.188,.106,-.188,.106,0.}, {-.183,.144,-.18,.071,.036},
        {-.17,.175,-.164,.044,.057}, {-.144,.201,-.14,.029,.072},
        {-.113,.215,-.11,.023,.081}, {-.081,.219,-.079,.022,.084},
        {-.051,.217,-.048,.025,.079}, {-.022,.212,-.021,.03,.074},
        {.002,.207,.009,.034,.066}, {.025,.209,.043,.039,.064},
        {.045,.215,.073,.048,.068}, {.059,.225,.099,.064,.066},
        {.076,.247,.119,.094,.062}, {.094,.265,.126,.121,.058},
        {.112,.278,.135,.139,.061}, {.137,.284,.151,.148,.065},
        {.157,.282,.171,.149,.064}, {.176,.275,.19,.152,.061},
        {.193,.261,.204,.156,.053}, {.205,.24,.216,.161,.044},
        {.214,.224,.225,.169,.036}, {.222,.216,.23,.18,.029},
        {.228,.211,.232,.19,.02}, {.232,.206,.233,.197,.012},
        {.234,.202,.234,.202,0.}};
    auto contour=[&](int k,double x,double y) {
        Vec p=shape[k].at(x,y);
        double haunch=smooth(1.,3.,k)*(1.-smooth(6.,9.,k));
        double cheek=smooth(15.,19.,k);
        double ruff=smooth(7.,10.,k)*(1.-smooth(11.,14.,k));
        p.x*=1.-(.22*haunch+.298*cheek)*y+ruff*breath*14.;
        p.y+=.009*haunch*smooth(0.,1.,y)-.009*ruff*smooth(.28,1.,-y);
        // Separate the two whisker pads beneath the nose and let the
        // jaw close under them during each chew.
        p.z+=smooth(19.,22.,k)*(1.-smooth(22.,24.,k))*smooth(.03,.28,-y)*
             (.008*fabs(x)+.002*chew);
        p.y+=.004*x*x*haunch-.006*cheek*x*x;
        p.z+=cheek*(.005*fabs(x)-.0015)*(1.-smooth(21.,24.,k));
        constexpr Vec pivot{0.,.202,.135};
        p=dye(p,pivot+turn(p-pivot),smooth(11.,15.,k));
        double chest=smooth(6.,15.,k);
        p.y+=mix(breath,nod,chest);
        p.z+=mix(-stride,stride+.013*run,chest);
        return p;
    };
    auto trunk=uint32_t(mesh.vertices.size());
    auto skinStart=mesh.indices.size();
    rabbit.loft(distant?8:24,distant?11:23,[&](int j,double x,double y) {
        int k=distant?j*2:j;
        double bib=.46*smooth(8.,11.,k)+.18*smooth(18.,21.,k);
        Vec fur=dye(honey,saddle,smooth(.17,.94,y));
        fur=dye(fur,cream,smooth(.36-bib,.75-bib,-y));
        // A pale circle around the eye, the dark line behind it and a
        // biscuit-coloured blaze sweeping forward into the two whisker pads.
        double orbit=hypot((k-17.)*.69,(y-.23)*2.75);
        fur=dye(fur,cream,.84*(1.-smooth(.80,1.44,orbit)));
        fur=dye(fur,umber,.93*(1.-smooth(.42,.79,orbit)));
        double blaze=smooth(17.,22.,k)*smooth(.61,.93,y);
        fur=dye(fur,cream,.59*blaze);
        double mask=smooth(14.,17.,k)*(1.-smooth(18.,21.,k));
        fur=dye(fur,umber,.36*mask*(1.-smooth(.0,.265,fabs(y-.216))));
        fur=dye(fur,cream,.65*mask*(1.-smooth(.0,.21,fabs(y-.51))));
        fur=fur*(1.-.15*smooth(11.,14.,k)*(1.-smooth(14.,17.,k))*smooth(-.2,.3,-y));
        return Sample{contour(k,x,y),fur,-1.};
    },1.58,3.41);

    // Cut a four-by-four patch at each shoulder and hip in the close mesh.
    // Each perimeter has exactly the sixteen vertices of a leg ring. The
    // lower side of the torso runs in +X on both sides of the UV seam.
    if (!distant) {
        size_t write=skinStart;
        for (size_t i=skinStart;i<mesh.indices.size();i+=3) {
            auto a=mesh.indices[i]-trunk-1,b=mesh.indices[i+1]-trunk-1,c=mesh.indices[i+2]-trunk-1;
            unsigned ring=std::min({a,b,c})/25+1,around=std::min({a%25,b%25,c%25});
            if (((ring>=2 && ring<6) || (ring>=8 && ring<12)) &&
                ((around>=1 && around<5) || (around>=19 && around<23))) continue;
            for (int n=0;n<3;++n) mesh.indices[write++]=mesh.indices[i+n];
        }
        mesh.indices.resize(write);
    }
    auto attach=[&](uint32_t limb,size_t index,int ring,double side) {
        // Walk clockwise from the rear edge. Average each square corner
        // into the oval below it, wrapping the normal but retaining the UV
        // seam down the back of the foot.
        constexpr int row[]={0,0,0,1,2,3,4,4,4,4,4,3,2,1,0,0};
        constexpr int col[]={2,3,4,4,4,4,4,3,2,1,0,0,0,0,0,1};
        auto rim=[&](int i) { return trunk+1+(ring+row[i%16]-1)*25+(side>0?1:19)+col[i%16]; };
        auto& v=mesh.vertices;
        for (int i=0;i<16;++i) {
            auto a=rim(i),p=limb+1+i;
            auto& ankle=v[p];
            auto& body=v[a];
            Vec normal=unit(Vec(ankle.normal)+Vec(body.normal));
            body.normal=unit(critter::dye(body.normal,normal,.63));
            ankle.normal=unit(critter::dye(ankle.normal,normal,.83));
            ankle.material=critter::dye(ankle.material,body.material,.73);
            if (i%4==2) body.pos=critter::dye(body.pos,ankle.pos,.21);
        }
        v[limb+17]=v[limb+1];
        v[limb+17].uv.x=v[limb+34].uv.x;
        // Split just the UV chart at the seam. The connecting collar
        // shares positions and lighting with the torso.
        auto collar=uint32_t(v.size());
        for (int i=0;i<=16;++i) {
            auto base=v[rim(i)];
            base.uv={v[limb+1+i].uv.x,-.085,-1.};
            v.push_back(base);
        }
        for (int i=0;i<16;++i) {
            // Replace the temporary end cap with a continuous skin.
            mesh.indices[index+9*i]=collar+i;
            mesh.indices[index+9*i+2]=collar+i+1;
            mesh.indices.insert(mesh.indices.end(),{collar+i+1,limb+1+i,limb+2+i});
        }
    };

    // Ruff of the cotton tail rises from inside the rump.
    Vec root{0.,.101+breath,-.163-stride};
    double flick=still*smooth(.87,.998,cos(idle*1.76))*sin(idle*17.);
    rabbit.loft(distant?6:12,distant?3:7,[&](int j,double x,double y) {
        int k=distant?j*2:j;
        double r=circle[3*k].y*.036;
        Vec p{-r*x+.013*flick*k/8.,.071*k/8.+y*r*.86+.01*push,-.075*k/8.+r*y*.55};
        return Sample{root+p*tailSize,dye(cream,honey,.87*smooth(.15,.87,y)),-1.};
    },.56,.65);
    for (double side:{-1.,1.}) {
        // Broad bases, cupped blades and tapered dark edges. The pinnae
        // twitch independently and lay back against the nape in a sprint.
        double pulse=sin(idle*3.93+side)*smooth(.48,.96,sin(idle*1.47+side));
        pulse+=still*smooth(.93,.996,cos(idle*2.08+side*.58))*sin(idle*21.);
        double sweep=.274+.084*side+.129*pulse+.81*run+.09*flight-.18*perk+.38*nibble;
        Vec base=contour(15,.45*side,.43);
        Vec axis=turn(unit({side*(.171+.089*pulse),cos(sweep),-sin(sweep)}));
        Vec hollow=unit(cross(axis,sideAxis+gaze*(side*.33)));
        Vec across=cross(hollow,axis);
        constexpr double widths[]={0.,.014,.017,.018,.021,.023,.024,.023,.021,.017,.012,.007,0.};
        rabbit.loft(distant?6:16,distant?5:11,[&](int j,double x,double y) {
            int k=distant?j*2:j;
            double t=k/12.,w=widths[k]*1.08;
            double fold=.036*t*t*push-.029*t*t*reach-.01*pulse*t*t;
            Vec p=base+axis*(.151*t*earLength)+across*(x*w+side*.014*t*t)
                 +hollow*(w*(.297*y-.63*x*x)+.025*t*t-.008*t+fold);
            Vec rim=dye(honey,umber,.89*smooth(.72,.98,t));
            Vec inside=dye(coat*.35+Vec{.397,.175,.156},Vec{.914,.623,.539},.74*t);
            double rose=smooth(.24,.77,-y)*smooth(.13,.33,t)*(1.-smooth(.80,.98,t));
            Vec fur=dye(rim,inside,rose);
            double lip=smooth(.69,.91,fabs(x))*(1.-smooth(.74,.93,t));
            return Sample{p,dye(fur,cream,.47*lip),-1.};
        },.23,.65);

        // The haunch is part of the trunk. Fold the hock underneath it
        // and roll the long hind paw continuously from heel to toes.
        Vec hip{.05*side,.119,-.105-stride};
        Vec heel{.052*side,.021+.02*reach,-.121-.089*push+.057*reach};
        Vec rearToe{.052*side,.012+.017*reach,.001-.198*push+.047*reach};
        Vec shoulder{.034*side,.119+nod*.54,.066+stride};
        Vec wrist{.037*side,.023+.028*push,.089+stride+.084*reach-.025*push};
        Vec paw=wrist+Vec{0.,-.011,.067-.025*push};
        Vec bone{1,0,0};
        if (distant) {
            rabbit.oval(heel-Vec{0.,0.,.016},rearToe,.021,.019,honey,6,3);
            rabbit.oval(shoulder,wrist-Vec{0.,.027,0.},.019,.019,honey,6,3);
            rabbit.oval(wrist-Vec{0.,.009,.013},paw,.015,.014,cream,4,2);
        } else {
            const Joint hock[]={
                {hip,0.,0.},{dye(hip,heel,.63)+Vec{0.,0.,.009},.034,.049},
                {dye(hip,heel,.82)+Vec{0.,0.,.006},.029,.034},
                {heel,.022,.021},{dye(heel,rearToe,.17),.019,.017,.91},
                {dye(heel,rearToe,.52),.018,.015,.9},{dye(heel,rearToe,.78),.021,.014},
                {dye(heel,rearToe,.93),.017,.011},{rearToe,0.,0.}};
            auto limb=uint32_t(mesh.vertices.size());
            auto index=mesh.indices.size();
            rabbit.sweep(hock,bone,coat,dye(cream,honey,.58),16,-1.,.53,1.07);
            attach(limb,index,2,side);
            const Joint arm[]={
                {shoulder,0.,0.},{dye(shoulder,wrist,.58),.022,.025},
                {dye(shoulder,wrist,.74),.018,.02,.94},
                {dye(shoulder,wrist,.9),.016,.017},
                {wrist,.015,.016},{dye(wrist,paw,.16),.016,.016},
                {dye(wrist,paw,.35),.016,.017},
                {dye(wrist,paw,.65),.018,.015},{dye(wrist,paw,.87),.015,.012},{paw,0.,0.}};
            limb=uint32_t(mesh.vertices.size());
            index=mesh.indices.size();
            rabbit.sweep(arm,bone,honey,dye(cream,honey,.29),16,-1.,.47,.88);
            attach(limb,index,8,side);
            for (Vec toe:{rearToe,paw}) for (double sign:{-1.,1.}) {
                Vec a=toe+Vec{sign*.006,.004,-.001};
                rabbit.oval(a,a+Vec{0.,.009,-.014},.0009,.0011,honey*.71,4,2,0.);
            }
        }
        Vec watch=turn(unit({side,.207,.324}));
        Vec pupil=contour(17,side*.981,.194)+watch*.00045;
        double blink=1.-.92*smooth(.993,.9998,cos(idle*1.528));
        critter::eye(rabbit,pupil,watch,.0118,umber,{.48,.278,.147},.96,blink,distant);
        if (!distant) {
            for (int i=0;i<3;++i) {
                Vec cheek=contour(20,side*.98,-.198)+turn({0.,.005*i,-.006*i});
                Vec tip=cheek+turn({side*(.042+.006*i),.014*i-.014,.022-.009*i});
                Vec elbow=dye(cheek,tip,.5)+Vec{0.,.004,0.};
                const Joint strand[]={{cheek,0,0},{dye(cheek,elbow,.21),.0006,.0006},
                                      {elbow,.00045,.00045},{tip,0,0}};
                rabbit.sweep(strand,{0,1,0},umber,cream,4,0.);
            }
            Vec mouth=contour(22,side*.79,-.61);
            rabbit.oval(mouth,contour(21,side*.866,-.5),.0012,.0012,umber,6,2,0.);
        }
    }
    Vec nose=contour(24,0.,0.)+Vec{0.,.00075*sin(idle*22.),0.};
    rabbit.loft(distant?6:12,distant?2:4,[&](int j,double x,double y){
        auto arc=circle[j*24/(distant?3:5)];
        return Sample{nose+turn({x*.0079*arc.y*(1.+.53*y),.0056*y*arc.y,-.0054*arc.x}),
                      dye({.199,.078,.079},{.68,.349,.32},.48+.40*y),0.};
    });
    if (!distant) rabbit.oval(nose,nose+turn({0.,-.008,-.001}),.001,.0011,umber,6,2,0.);
}
} // namespace skybox
#endif
