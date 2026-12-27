#pragma once
#include "mesh.hpp"
#include <array>
#include <cmath>

namespace skybox {
namespace critter {
// Local +Z points toward the nose. Share the section table between animals
// and generate one vertex at each pole, avoiding pinched, zero-area triangles.
inline const auto circle = [] {
    std::array<Vec,48> ring;
    for (int i=0; i<48; ++i) {
        double a=i*6.283185307179586/48.;
        ring[i]={cos(a),sin(a),0.};
    }
    return ring;
}();
struct Sample {
    Vec point, color;
    double material=1.;
};
inline Vec dye(Vec a,Vec b,double t) { return a+(b-a)*t; }

// Independent dorsal and ventral landmarks let the same skin turn from
// the back into the neck, skull and jaw, without a separate head sphere.
struct Profile {
    double backZ,backY,bellyZ,bellyY,width;
    Vec at(double x,double y) const {
        return {width*x,mix(bellyY,backY,.5+.5*y),mix(bellyZ,backZ,.5+.5*y)};
    }
};
struct Joint {
    Vec p;
    double width,depth,shade=1.;
};

struct Sculpt {
    Mesh& mesh;
    Vec origin,right,up,forward;
    double size;
    Vec world(Vec p) const { return right*p.x+up*p.y+forward*p.z; }

    template<class Shape>
    void loft(int sides,int rings,Shape shape,double circumference=0.,double length=0.) const {
        const auto start=uint32_t(mesh.vertices.size());
        // For fur, scales and plumage, put the UV seam underneath. Duplicate
        // the last vertex with the first normal, never the wrapping UV.
        const bool skin=circumference>0.;
        const int pitch=sides+int(skin);
        const auto last=start+1+pitch*rings;
        mesh.vertices.resize(last+1);
        auto* out=mesh.vertices.data()+start;
        for (int j=0; j<=rings+1; ++j) {
            const bool pole=j==0 || j==rings+1;
            for (int i=0; i<(pole?1:pitch); ++i) {
                auto a=circle[(i*48/sides+(skin?36:0))%48];
                auto sample=shape(j,a.x,a.y);
                auto p=sample.point, c=sample.color;
                Vec uv=skin ? Vec{(pole?.5:double(i)/sides)*circumference,length*j/(rings+1.),sample.material}
                            : Vec{p.x+p.z*.48,p.y*.43+p.z*.24,sample.material};
                *out++={p,{}, {5.+std::clamp(c.x,0.,.999),std::clamp(c.y,0.,1.),std::clamp(c.z,0.,1.)},
                        uv};
            }
        }
        auto index=mesh.indices.size();
        mesh.indices.resize(index+6*rings*sides);
        auto* triangles=mesh.indices.data()+index;
        auto at=[&](uint32_t k){ return Vec(mesh.vertices[k].pos); };
        for (int j=0; j<rings; ++j) {
            auto row=start+1+j*pitch;
            for (int i=0; i<sides; ++i) {
                auto a=row+i, b=row+(i+1)%pitch;
                Vec across=at(b)-at(row+(i+sides-1)%sides);
                Vec along=at(j+1==rings?last:a+pitch)-at(j?a-pitch:start);
                mesh.vertices[a].normal=unit(cross(across,along));
                // The local basis becomes left-handed in the chart.
                if (!j) {
                    *triangles++=start; *triangles++=a; *triangles++=b;
                }
                if (j+1==rings) {
                    *triangles++=a; *triangles++=last; *triangles++=b;
                } else {
                    *triangles++=a; *triangles++=a+pitch; *triangles++=b;
                    *triangles++=b; *triangles++=a+pitch; *triangles++=b+pitch;
                }
            }
            if (skin) mesh.vertices[row+sides].normal=mesh.vertices[row].normal;
        }
        for (auto k : {start,last}) {
            auto row=k==start?start+1:last-pitch;
            Vec sum{};
            for (int i=0; i<sides; ++i) sum=sum+(at(k)-at(row+i));
            mesh.vertices[k].normal=unit(sum);
        }
        for (auto i=start; i<=last; ++i) {
            auto& v=mesh.vertices[i];
            v.pos=origin+world(v.pos)*size;
            v.normal=world(v.normal);
        }
    }

    // Transport an elliptical section down a bent limb or toe. The axes
    // follow the bisector at each joint so the elbow and heel stay closed.
    template<size_t N>
    void sweep(const Joint (&path)[N],Vec across,Vec base,Vec tip,int sides,double mat,
               double circumference=0.,double length=0.) const {
        std::array<Vec,N> rightAxis{},depthAxis{};
        for (size_t k=1;k<N-1;++k) {
            Vec axis=unit(unit(path[k].p-path[k-1].p)+unit(path[k+1].p-path[k].p));
            depthAxis[k]=unit(cross(axis,across));
            across=rightAxis[k]=cross(depthAxis[k],axis);
        }
        loft(sides,int(N)-2,[&](int j,double x,double y) {
            auto a=path[j];
            Vec normal=rightAxis[j]*x+depthAxis[j]*y;
            Vec point=a.p+rightAxis[j]*(x*a.width)+depthAxis[j]*(y*a.depth);
            return Sample{point,dye(base,tip,smooth(.16,.89,j/double(N-1)))*(a.shade+.068*normal.y),mat};
        },circumference,length);
    }

    // The poles follow the long bone. Blend into the shadow where the
    // limb joins the body, with a lighter guard-hair edge on the outside.
    void oval(Vec a,Vec b,double width,double depth,Vec rgb,int sides,int rings,
              double material=1.) const {
        Vec axis=unit(b-a);
        Vec v=unit(cross(axis,fabs(axis.x)<.95?Vec{1,0,0}:Vec{0,1,0}));
        Vec u=cross(v,axis);
        loft(sides,rings,[&](int j,double x,double y) {
            Vec arc=circle[(j*24+(rings+1)/2)/(rings+1)];
            Vec normal=u*x+v*y;
            Vec p=a+(b-a)*(.5-.5*arc.x)+(u*(x*width)+v*(y*depth))*arc.y;
            double light=material==1.? .962+.094*normal.y*arc.y : 1.;
            return Sample{p,rgb*light,material};
        });
    }
};

// Concentric elliptical contours describe a lid, iris and cornea. Shape
// the pupil separately so the reptiles can have narrow vertical slits.
inline void eye(const Sculpt& s,Vec center,Vec gaze,double r,Vec rim,Vec iris,
                double pupil,double aperture,bool distant) {
    Vec across=unit(cross({0.,1.,0.},gaze)),vertical=cross(gaze,across);
    Vec ink{.036,.024,.031};
    if (distant) {
        s.oval(center-gaze*(r*.44),center+gaze*(r*.32),r,r,ink,6,2,0.);
        return;
    }
    constexpr double width[]={0.,.99,1.21,1.07,.95,.89,.78,.65,.57,.32,0.};
    constexpr double height[]={-.73,-.37,-.07,.086,.12,.14,.235,.29,.326,.37,.396};
    s.loft(16,9,[&](int j,double x,double y) {
        double k=smooth(5.,8.,j);
        Vec at=across*(x*width[j]*mix(1.,pupil,k))
              +vertical*(y*width[j]*aperture*(.923-.08*x*x))+gaze*height[j];
        Vec pigment=j<4 ? rim*(1.-.32*y) : j<6 ? ink : j<8 ? iris*(.84-.44*y) : ink;
        return Sample{center+at*r,pigment,0.};
    });
    if (aperture>.51) {
        Vec spot=center+(gaze*.363+vertical*(.33*aperture)+across*.222)*r;
        s.oval(spot-gaze*(.06*r),spot+gaze*(.07*r),.147*r,.147*r,{.99,.985,.932},6,2,0.);
    }
}
} // namespace critter

// A pack-defined ellipsoid in a caller-supplied animated bone frame.
inline void drawCritterPart(Mesh& mesh,Vec center,Vec right,Vec up,Vec forward,Vec halfSize,
                            Vec rgb,bool distant) {
    critter::Sculpt part{mesh,center,right,up,forward,1.};
    part.oval({0,0,-halfSize.z},{0,0,halfSize.z},halfSize.x,halfSize.y,rgb,
              distant?4:8,distant?2:5);
}

inline void drawRabbit(Mesh& mesh,Vec foot,Vec forward,Vec up,Vec coat,double hop,double speed,
                       double idle,bool distant,double size,double earLength=1.,double tailSize=1.) {
    using critter::Sample;
    using critter::Profile;
    using critter::Joint;
    using critter::Sculpt;
    using critter::dye;
    using critter::circle;
    const double run=smooth(.05,3.9,speed), phase=std::clamp(hop,0.,1.);
    const double flight=4.*phase*(1.-phase)*smooth(0.,.36,speed);
    const double push=flight*(1.-smooth(.27,.78,phase)),reach=flight*smooth(.23,.74,phase);
    const double lift=flight*(.065+.111*run);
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
