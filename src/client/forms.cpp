#include "forms.hpp"
#include "avatar_rig.hpp"
#include "wardrobe.hpp"
#include "wheels.hpp"
#include <map>
#include <array>
#include <mutex>
#include <type_traits>
namespace skybox {
namespace {
constexpr double tau = 6.283185307179586;
Vec pigment(Vec rgb) {
    return {5 + std::clamp(rgb.x, .0, .999), rgb.y, rgb.z};
}
// Keep the warm tint on blond highlights. The red channel also stores
// the material ID, so roll off all three channels together near white.
Vec hairPigment(Vec rgb) {
    if (rgb.x>.84) {
        double over=rgb.x-.84;
        rgb=rgb*((.84+.159*over/(.159+over))/rgb.x);
    }
    return pigment(rgb);
}
// Swatches are stored as the same display RGB used by the portrait.
// Index zero retains the original high-precision dyes for every layer.
Vec fabric(uint32_t colors,cloth::Slot slot,Vec original) {
    int index=wardrobeIndex(colors,slot);
    if (!index) return original;
    auto rgb=wardrobeColor(slot,index);
    return {((rgb>>16)&255)/255.,((rgb>>8)&255)/255.,(rgb&255)/255.};
}
Vec radial(double a) {
    return {cos(a), 0, sin(a)};
}
void taper(Mesh& m, Vec bottom, Vec top, double low, double high, Vec color, int cuts = 8,
           bool cap = false) {
    Vec axis = unit(top - bottom);
    Vec ex = unit(cross(axis, fabs(axis.z) > .88 ? Vec{1, 0, 0} : Vec{0, 0, 1})), ez = cross(ex, axis);
    Vec last = ex;
    for (int i = 1; i <= cuts; i++) {
        double a = tau * i / cuts;
        Vec r = ex * cos(a) + ez * sin(a);
        Vec p = bottom + last * low, q = bottom + r * low, u = top + last * high, v = top + r * high;
        m.triangle(p, u, q, color);
        m.triangle(q, u, v, color);
        if (cap) {
            m.triangle(top, v, u, color);
            m.triangle(bottom, p, q, color);
        }
        last = r;
    }
}
// Cross sections are in the traveler's local frame. A sweep can follow a
// jointed center line (sleeves, boots) or a trail of changing tangents
// (buckles, straps, hair). Share vertices and derive smooth normals from
// the finished silhouette, including the folds and the curl of the brim.
struct Basis {
    Vec origin, right, vertical, front;
    Vec at(double x, double y, double z) const {
        return origin + right*x + vertical*y + front*z;
    }
    Basis shifted(double x, double y, double z) const {
        return {at(x,y,z),right,vertical,front};
    }
};

struct Slice {
    double y, width, depth, z = 0, x = 0, light = 1;
};
struct Knot {
    Vec center;
    double width, depth = 0, light = 1;
};
struct Plain {
    void operator()(Vec&, double&, int, double, double) const {}
};

// All profile counts divide 96. Share one table across the different
// procedural surfaces and both detail levels.
const auto sectionsOfCircle=[] {
    std::array<Vec,96> points;
    for(int i=0;i<96;++i) points[i]=radial(tau*i/96.);
    return points;
}();

struct Tailoring {
    Mesh& mesh;
    bool detail;
    // Fractional tags distinguish jersey and fleece within cloth. They
    // share the seam and distance coordinates used by the shell.
    double material = 1;
    // In the offline studio, retain only the requested pieces of the
    // normal animated model. Each sweep owns its vertices and indices.
    int isolate = -1, current = -1;
    size_t vertexStart = 0, indexStart = 0;
    void section(int slot) {
        if (isolate<0) return;
        if (current!=isolate) {
            mesh.vertices.resize(vertexStart);
            mesh.indices.resize(indexStart);
        }
        current=slot;
        vertexStart=mesh.vertices.size();
        indexStart=mesh.indices.size();
    }
    // Follow any finished fabric or leather ring, including the
    // duplicated UV seam. Retrieve by index across mesh reallocations.
    Vec fabricPoint(size_t first,int sides,int row,int i) const {
        return Vec(mesh.vertices[first+(sides+1)*row+(i+sides)%sides].pos);
    }

    // Material tags in uv.z belong only to travelers. Cloth and leather
    // carry approximate distances in metres in the rest pose, so the
    // grain follows a joint as it bends. Duplicate the vertex at the UV
    // seam, keeping its normal continuous with the rest of the section.
    template<class Ring>
    void sweep(Vec tint, int sides, int rows, double span, Ring ring) {
        const auto first = uint32_t(mesh.vertices.size());
        const bool seam=(material>=1 && material<=3) || material==5;
        const int pitch=sides+int(seam);
        double length=0.;
        for (int j=0; j<rows; ++j) {
            auto sampleRing = ring(j,length);
            for (int i=0; i<sides; ++i) {
                auto s = sectionsOfCircle[(i*96+sides/2)/sides];
                double light = 1;
                Vec dye=tint;
                auto point = sampleRing(s.x,s.z,light,dye);
                auto color=material==5 ? hairPigment(dye*light) : pigment(dye*light);
                mesh.vertices.push_back({point,{},color,{span*i/sides,length,double(material)}});
            }
            if (seam) {
                auto end=mesh.vertices[first+j*pitch];
                end.uv.x=float(span);
                mesh.vertices.push_back(end);
            }
        }
        auto firstIndex=mesh.indices.size();
        mesh.indices.resize(firstIndex+6*sides*(rows-1));
        auto index=mesh.indices.data()+firstIndex;
        for (int j=0; j<rows; ++j) {
            auto start=first+j*pitch;
            for (int i=0; i<sides; ++i) {
                auto a=start+i, next=i+1<sides ? a+1 : start, prev=i ? a-1 : start+sides-1;
                auto at=[&](uint32_t k){return Vec(mesh.vertices[k].pos);};
                auto along=at(j+1<rows ? a+pitch : a)-at(j ? a-pitch : a);
                mesh.vertices[a].normal=unit(cross(at(next)-at(prev),along));
                if (seam) next=a+1;
                if (j+1<rows) {
                    *index++=a; *index++=next; *index++=a+pitch;
                    *index++=a+pitch; *index++=next; *index++=next+pitch;
                }
            }
            if (seam) mesh.vertices[start+sides].normal=mesh.vertices[start].normal;
        }
    }

    template<class Sculpt>
    static void cut(Sculpt& fn,Vec& p,double& light,int j,double a,double b,Vec& dye) {
        if constexpr (std::is_invocable_v<Sculpt,Vec&,double&,int,double,double,Vec&>)
            fn(p,light,j,a,b,dye);
        else
            fn(p,light,j,a,b);
    }

    template<class Sculpt = Plain>
    void form(const Basis& axes, Vec tint, std::initializer_list<Slice> sections,
              int sides=16, double square=0, Sculpt sculpt={}) {
        if (!detail) sides=std::max(6,sides/2);
        double span=0;
        for (auto s:sections) span=std::max(span,.5*tau*(s.width+s.depth));
        sweep(tint,sides,int(sections.size()),span,[&](int j,double& length) {
            auto s=sections.begin()[j];
            // Advance across a folded edge or turned cuff even when
            // two sections lie at nearly the same height. Otherwise
            // the last row of fabric smears across the entire cap.
            if(j>0 && material>=1 && material<=3) {
                const auto& previous=sections.begin()[j-1];
                double rise=s.y-previous.y;
                double radius=.5*(s.width+s.depth-previous.width-previous.depth);
                length+=sqrt(rise*rise+radius*radius);
            } else length=s.y;
            return [&,s,j](double x,double z,double& light,Vec& dye) {
                double a=x*(1.+square*z*z), b=z*(1.+square*x*x);
                Vec local{s.x+s.width*a,s.y,s.z+s.depth*b};
                light=s.light;
                cut(sculpt,local,light,j,x,z,dye);
                return axes.at(local.x,local.y,local.z);
            };
        });
    }

    template<class Sculpt = Plain>
    void cord(Vec tint, Vec guide, std::initializer_list<Knot> path, int sides=6, Sculpt sculpt={}) {
        if (!detail) sides=sides>=12 ? 8 : 4;
        double span=0;
        for (auto k:path) span=std::max(span,.5*tau*(k.width+(k.depth>0?k.depth:k.width)));
        sweep(tint,sides,int(path.size()),span,[&](int j,double& length) {
            auto p=path.begin()+j;
            const auto& a=p==path.begin()? *p : p[-1];
            const auto& b=p+1==path.end()? *p : p[1];
            length+=(p->center-a.center).length();
            Vec direction=unit(b.center-a.center);
            Vec normal=unit(cross(direction,guide));
            Vec right=cross(normal,direction);
            return [=](double x,double z,double& light,Vec& dye) {
                light=p->light;
                Vec local{x*p->width,0,z*(p->depth>0 ? p->depth : p->width)};
                cut(sculpt,local,light,j,x,z,dye);
                return p->center+right*local.x+direction*local.y+normal*local.z;
            };
        });
    }
};

// Both the rigid pack and the moving harness use the same leather finishes.
struct PackTrim { Vec leather, webbing, lining; };
PackTrim packTrim(Vec canvas) {
    return {canvas*.66+Vec{.044,.03,.024}, canvas*.78+Vec{.184,.122,.088},
            canvas*.34+Vec{.06,.047,.041}};
}

// The pack is a rigid load with a small amount of lag on its shoulder
// straps. Generate it once per dye and detail level in the same frame as
// the traveler. Only the shoulder harness needs to be cut for each pose.
Mesh makeRucksack(bool detail,uint32_t colors) {
    Mesh parts;
    Tailoring bag{parts,detail};
    const Basis sack{{},{1,0,0},{0,1,0},{0,0,-1}};
    const bool dyed=wardrobeIndex(colors,cloth::Back)!=0;
    const Vec canvas=fabric(colors,cloth::Back,{.55,.341,.208});
    const PackTrim trim=dyed ? packTrim(canvas) :
        PackTrim{{.33,.181,.118},{.646,.386,.214},{.256,.155,.12}};
    const Vec leather=trim.leather, boot=trim.lining, saddle=trim.webbing;
    const Vec binding=dyed ? saddle*.81+Vec{.172,.13,.098} : Vec{.766,.524,.325};
    const Vec dark=dyed ? boot*.68 : Vec{.185,.102,.087};
    const Vec brass{.974,.744,.368}, jade{.185,.378,.378}, flax{.869,.772,.57};
    auto at=[&](double x,double y,double z){return sack.at(x,y,z);};
    // The base bulges slightly above its padded leather boot. Break up
    // the canvas where the drawcord and compression straps pull it in.
    bag.material=2;
    bag.form(sack,canvas,{{-.19,.075,.036,.009,0,.51},{-.178,.116,.066},
        {-.156,.134,.081},{-.136,.138,.089,-.006,0,.84},{-.106,.143,.092,-.007},
        {-.081,.148,.097,-.008},{-.04,.145,.099,-.006,0,.86},
        {-.022,.146,.097,-.003,0,1.1},{.011,.142,.087,0,0,.72},
        {.055,.136,.085,.001},{.093,.14,.091},{.136,.122,.077,.004},
        {.162,.094,.067,.008},{.173,.055,.043,.016,0,.7}},24,.285,
        [](Vec& p,double& shade,int j,double a,double b) {
            double crimp=sin(9.*a+6.*b+.71*j)*cos(.84*j-2.3*a);
            p.x+=.004*crimp;
            p.y+=.006*a+.008*b*crimp;
            p.z+=.005*crimp;
            shade*=.91+.168*crimp-.28*smooth(-.068,.013,p.y);
        });
    bag.material=3;
    bag.form(sack,boot,{{-.196,.046,.034,.003,0,.5},{-.188,.103,.063},
        {-.171,.132,.081,-.004},{-.15,.141,.091,-.005,0,1.22},
        {-.132,.144,.093,-.005},{-.125,.145,.095,-.005,0,1.17},
        {-.122,.139,.091,-.005}},24,.311,
        [](Vec& p,double&,int j,double a,double b){if(j>3)p.y+=.023*a*a+.004*b;});
    // Supple leather storm flap with a bowed lip, sunlight catching
    // the edge of its turned seam. The top rolls under the hood.
    const auto flapStart=parts.vertices.size();
    bag.form(sack,leather,{{.006,.112,.057,-.049,0,.5},
        {.014,.139,.077,-.041,0,.68},{.022,.15,.088,-.034,0,.9},
        {.028,.15,.09,-.034,0,1.42},{.034,.149,.088,-.033,0,1.04},
        {.063,.144,.094,-.022,0,1.22},{.122,.142,.096,-.005,0,1.27},
        {.151,.134,.087,.004,0,1.43},{.169,.112,.071,.005,0,1.19},
        {.18,.063,.046,.008},{.183,.012,.015,.012}},24,.351,
        [](Vec& p,double& shade,int j,double a,double b){
            double dip=(1.-smooth(3.,8.,j));
            p.y+=dip*(.047*a*a+.014*b-.006*a);
            p.z+=.005*a-.003*cos(6.*a);
            shade*=.97-.22*smooth(.106,.17,p.y)+.073*cos(7.*a+2.*b);
        });
    if (detail) {
        // Follow the scalloped leather, including the lift under each
        // strap. This piping stays flush for every canvas dye.
        auto bindingAt=[&](int i) {
            return Knot{bag.fabricPoint(flapStart,24,4,i),.0018};
        };
        bag.cord(binding*.81,sack.vertical,{bindingAt(13),bindingAt(14),bindingAt(15),
            bindingAt(16),bindingAt(17),bindingAt(18),bindingAt(19),bindingAt(20),
            bindingAt(21),bindingAt(22),bindingAt(23)},4);
        // Double-sided leather lash tab with a pair of punch slots.
        Basis tab=sack.shifted(.003,.072,-.118);
        bag.form(tab,dark,{{-.035,.006,.005},{-.003,.039,.008},
            {.031,.008,.005}},12,.28);
        bag.form(tab.shifted(0,0,-.006),saddle,{{-.031,.005,.004},
            {-.004,.035,.005},{.027,.006,.004}},12,.36);
        for(double side : {-1.,1.})
            bag.cord(boot,sack.right,{{tab.at(side*.009,-.015,-.011),.0027},
                {tab.at(side*.009,.009,-.011),.0027}},4);
        // Front bellows pocket opens along a curved brass zip.
        bag.material=2;
        bag.form(sack.shifted(0,-.082,-.102),canvas,{{-.061,.069,.013,0,0,.58},
            {-.051,.102,.024},{-.042,.112,.029,0,0,1.26},{-.013,.112,.031},
            {.012,.111,.032,0,0,.93},{.028,.109,.026,0,0,.72},
            {.039,.094,.019},{.051,.055,.009}},16,.39,
            [](Vec& p,double& shade,int j,double a,double b){
                double crease=sin(6.*a+1.6*j);
                p.y+=.007*a-.008*a*a;
                p.z+=.013*a*a+.003*crease;
                shade+=.105*crease*b;
            });
        bag.material=3;
        bag.cord(dark,sack.vertical,{{at(-.107,-.078,-.109),.005},
            {at(-.076,-.069,-.126),.006},{at(-.037,-.065,-.135),.006},
            {at(.021,-.059,-.135),.006},{at(.072,-.06,-.13),.006},
            {at(.11,-.066,-.111),.004}});
        bag.material=6;
        bag.cord(brass,sack.vertical,{{at(-.073,-.067,-.129),.0018},
            {at(-.037,-.063,-.141),.0018},{at(.021,-.057,-.141),.0018},
            {at(.068,-.058,-.134),.0018}},4);
        bag.cord(brass,sack.right,{{at(.036,-.057,-.141),.005},
            {at(.039,-.071,-.145),.006},{at(.048,-.088,-.143),.003}},6);
    }
    for (double side:{-1.,1.}) {
        // Retainers bend under the buckle, then come back up through
        // the lip of the lid. Cast shadow under each strap is baked in.
        auto point=[&](double x,double y,double z){return at(x*side,y-side*.004,z);};
        bag.material=3;
        bag.cord(dark,sack.right,{{point(.093,-.142,-.102),.017,.008},
            {point(.092,-.107,-.123),.019,.009},{point(.089,-.064,-.122),.02,.01},
            {point(.083,-.018,-.119),.019,.009},{point(.079,.061,-.115),.019,.009},
            {point(.076,.112,-.105),.018,.008},{point(.076,.15,-.082),.018,.008},
            {point(.079,.174,-.044),.017,.008},{point(.078,.164,.026),.017,.009}},8);
        bag.cord(saddle,sack.right,{{point(.09,-.108,-.137),.009,.004,.64},
            {point(.091,-.10,-.139),.014,.005},{point(.089,-.063,-.136),.014,.004},
            {point(.083,-.013,-.13),.014,.005},{point(.08,.036,-.126),.014,.005},
            {point(.078,.095,-.119),.014,.006},{point(.076,.133,-.102),.014,.006},
            {point(.078,.167,-.077),.014,.005},{point(.077,.18,-.03),.014,.006},
            {point(.079,.147,.028),.014,.004}},8,
            [](Vec&,double& light,int,double a,double){light*=.82+.34*a*a;});
        if (!detail) continue;
        // Turned keeper trapping the free end below the adjuster.
        bag.cord(leather,sack.vertical,{{point(.067,-.055,-.124),.005,.003},
            {point(.071,-.055,-.141),.006,.004},{point(.089,-.055,-.144),.006,.004},
            {point(.105,-.055,-.141),.006,.004},{point(.109,-.055,-.122),.005,.003}});
        for(double bias:{-.011,.011}) {
            bag.cord(binding*.89,sack.vertical,{{point(.089+bias,-.091,-.142),.001},
                {point(.089+bias,-.067,-.1395),.001},{point(.083+bias,-.013,-.1335),.001},
                {point(.08+bias,.036,-.1295),.001},{point(.078+bias,.095,-.123),.001},
                {point(.076+bias,.133,-.106),.001},{point(.078+bias,.167,-.081),.001},
                {point(.077+bias,.183,-.03),.001}},4);
        }
        // Pressed metal frame, separate tongue and rivet.
        Basis buckle=sack.shifted(.084*side,-.013-.004*side,-.136);
        bag.material=6;
        bag.cord(brass,sack.front,{{buckle.at(-.018,-.019,0),.0033},
            {buckle.at(.017,-.019,0),.0037},{buckle.at(.021,-.014,0),.0037},
            {buckle.at(.021,.014,0),.0037},{buckle.at(.017,.018,0),.0037},
            {buckle.at(-.017,.018,0),.0037},{buckle.at(-.021,.014,0),.0037},
            {buckle.at(-.021,-.014,0),.0037},{buckle.at(-.017,-.019,0),.0033}});
        bag.cord(brass,sack.right,{{buckle.at(0,.014,-.001),.0026},
            {buckle.at(0,-.011,-.006),.0026},{buckle.at(0,-.021,-.005),.0028}},4);
        bag.form(buckle.shifted(.007*side,-.073,-.006),brass,
            {{-.004,.002,.002},{0,.005,.004},{.004,.002,.002}},8);
    }

    // Carry the folded wool layer on one side and balance it with a
    // bottle on the other. Compression straps draw in the rolled ends.
    Vec rollUp=unit({.037,1.,-.092}), rollSide=unit({1.,-.037,0});
    Basis roll{at(-.148,-.013,-.061),rollSide,rollUp,cross(rollUp,rollSide)};
    bag.material=1;
    bag.form(roll,jade,{{-.163,.007,.007,0,0,.44},{-.166,.035,.035,0,0,.74},
        {-.162,.043,.045},{-.145,.046,.046,0,0,1.15},{-.108,.044,.046},
        {-.087,.04,.041,0,0,.81},{-.065,.046,.047},{.004,.045,.048},
        {.061,.045,.047},{.077,.039,.041,0,0,.81},{.093,.049,.047},
        {.115,.047,.04},{.13,.047,.046,0,0,1.15},{.131,.036,.038,0,0,.71},
        {.126,.03,.028},{.131,.019,.019,0,0,.83},{.127,.002,.002,0,0,.49}},16,.093,
        [](Vec& p,double& shade,int,double a,double b){
            double fold=cos(5.6*b-3.1*a+p.y*4.);
            p.z+=.0027*fold;
            p.y+=.005*b;
            shade*=1.+.155*fold;
        });
    bag.material=3;
    for (double y:{-.088,.079}) {
        bag.form(roll.shifted(0,y,0),leather,{{-.012,.044,.045},{-.009,.047,.047,0,0,1.45},
            {.008,.047,.047},{.012,.044,.044,0,0,1.32}},12);
        bag.cord(leather,sack.vertical,{{at(-.156,y-.013,-.108),.011,.004},
            {at(-.132,y-.014,-.103),.011,.004},{at(-.101,y-.019,-.086),.011,.004}});
    }
    if (detail) {
        bag.material=1;
        bag.form(roll.shifted(0,.107,0),flax*.84,{{-.003,.049,.046},{.003,.049,.046}},16);
        bag.form(roll.shifted(0,-.13,0),flax*.84,{{-.003,.047,.047},{.003,.047,.047}},16);
        // Exposed rolled edge of the blanket.
        bag.cord(jade*1.29,rollUp,{{roll.at(.023,.129,.023),.002},
            {roll.at(.035,.133,.003),.003},{roll.at(.023,.131,-.024),.003},
            {roll.at(0,.13,-.031),.003},{roll.at(-.021,.132,-.018),.003},
            {roll.at(-.023,.134,.004),.003},{roll.at(-.009,.134,.017),.003},
            {roll.at(.009,.133,.015),.003},{roll.at(.014,.133,.002),.003},
            {roll.at(.004,.13,-.008),.002}});
    }
    Basis flask=sack.shifted(.149,-.064,-.024);
    bag.material=2;
    bag.form(flask,canvas,{{-.094,.016,.029},{-.081,.042,.052},
        {-.056,.046,.054,0,0,1.19},{-.012,.042,.056},{.014,.043,.053,0,0,.74},
        {.021,.048,.053,0,0,1.22},{.03,.046,.05}},16,.17,
        [](Vec& p,double& light,int j,double a,double b){
            p.y+=.009*a+.01*b-.007*a*b;
            light+=.172*sin(7.*a+5.*b+1.54*j);
        });
    bag.material=6;
    bag.form(flask,jade,{{-.042,.036,.04},{.037,.037,.041},{.041,.036,.04},
        {.044,.037,.041},{.084,.037,.041},{.089,.036,.04},{.092,.037,.041},
        {.103,.035,.036},{.113,.026,.027},{.118,.018,.019}},16);
    bag.form(flask,brass,{{.115,.018,.018},{.12,.024,.024},
        {.123,.024,.024},{.124,.022,.022},{.126,.024,.024},
        {.137,.024,.024},{.139,.019,.019},{.14,.003,.003}},16);
    if (detail) {
        bag.cord(leather,sack.front,{{flask.at(-.02,.13,0),.004},
            {flask.at(-.01,.15,0),.005},{flask.at(.018,.153,0),.005},
            {flask.at(.031,.139,0),.005},{flask.at(.021,.126,0),.004}});
        bag.material=3;
        bag.cord(binding,sack.vertical,{{flask.at(-.026,.025,-.044),.005},
            {flask.at(.002,.016,-.055),.005},{flask.at(.036,.022,-.04),.005},
            {flask.at(.047,.033,.002),.005},{flask.at(.03,.042,.045),.005}});
    }
    return parts;
}

void addRucksack(Tailoring& model,const Basis& frame,uint32_t colors) {
    // Build only the finishes actually worn by players. Both the dressing
    // room and nearby travelers reuse this geometry on subsequent frames.
    struct Entry {std::once_flag ready; Mesh mesh;};
    static Entry packs[2][8];
    auto& entry=packs[model.detail][wardrobeIndex(colors,cloth::Back)];
    std::call_once(entry.ready,[&]{entry.mesh=makeRucksack(model.detail,colors);});
    const auto& pack=entry.mesh;
    auto& mesh=model.mesh;
    auto first=uint32_t(mesh.vertices.size());
    for(auto v:pack.vertices) {
        auto p=v.pos,n=v.normal;
        v.pos=frame.at(p.x,p.y,-p.z);
        v.normal=frame.right*n.x+frame.vertical*n.y-frame.front*n.z;
        mesh.vertices.push_back(v);
    }
    auto offset=mesh.indices.size();
    mesh.indices.resize(offset+pack.indices.size());
    for(auto k:pack.indices) mesh.indices[offset++]=first+k;
}
constexpr Vec explorerSkin=skinPalette[0];
Vec skinOf(const Visitor& peer) {
    return skinPalette[std::clamp(peer.look.skinTone,0,7)];
}
double shoulderSpan(const Visitor& peer) {
    return peer.look.bodyType==1 ? .194 : .166;
}
#include "explorer_head.inl"
#include "explorer_posture.inl"

// Aim the wrist at the support plane and solve both arm segments together.
// The opposite foot leads. During the loaded beat the palm sweeps back by
// the distance traveled, then lifts clear of the bank to find a new hold.
double scrambleGrip(double amount,double side,double stride,double time,Vec origin,Vec ground,
                    Vec front,Vec shoulder,Vec& elbow,Vec& wrist) {
    Vec across=unit(cross(front,ground))*side;
    Vec along=cross(ground,across)*side;
    double variation=sin(.89*time+side*1.81+.61*sin(1.58*time));
    double phase=stride+(side<0. ? tau*.5 : 0.)+.12*variation;
    double grip=smooth(-.35,.51,cos(phase))*(1.-.67*smooth(.72,1.,variation));
    double raise=.042+.191*(1.-grip);
    double swing=.105+.035*variation-.304*sin(phase)-.226*(1.-grip);
    Vec planted=along*swing+across*(.079+.028*variation)
               +ground*(raise-dot(shoulder-origin,ground));
    Vec delta=GroundPose::blend(wrist-shoulder,planted,amount);
    Vec line=unit(delta);
    double span=std::clamp(delta.length(),.164,.536);
    double reach=.5*(span+(.29*.29-.251*.251)/span);
    Vec pole=GroundPose::blend(elbow-shoulder,across*.24-along*.15+ground*.13,amount);
    elbow=shoulder+line*reach+unit(pole-line*dot(line,pole))*sqrt(std::max(0.,.29*.29-reach*reach));
    wrist=shoulder+line*span;
    return amount*grip;
}

// Match the inclined .175 m rim in manhattan_trail._cockpit. Both contacts
// are seat-relative so tilting a car on a grade also tilts the driver's grip.
Basis steeringGrip(const Basis& seat,double side,Vec shoulder,Vec& elbow,Vec& wrist,double steeringLock,
                   Vec hub={0.,.35,.47},double wheelRadius=.175,Vec rake={0.,.958,.287}) {
    const Vec up=unit(seat.vertical*rake.y+seat.front*rake.z);
    const Vec ahead=unit(seat.front*rake.y-seat.vertical*rake.z);
    const Vec out=seat.right*side;
    const double angle=tau/18.+side*steeringAngle(steeringLock);
    const Vec radius=out*cos(angle)+up*sin(angle);
    const Vec along=up*cos(angle)-out*sin(angle);
    Basis rim{seat.at(hub.x,hub.y,hub.z)+radius*wheelRadius,radius,along,ahead};
    // Let the wrist drop below the contact, including at full lock.
    wrist=rim.at(.005,-.014,-.088)-seat.vertical*.017;
    // Two fixed-length bones meet at the elbow. Bend down and a little
    // outward to keep the sleeves inside the doors and clear of the knees.
    const Vec line=unit(wrist-shoulder);
    const double span=std::max(.01,(wrist-shoulder).length());
    const double reach=.5*(span+(.29*.29-.251*.251)/span);
    const Vec pole=out*.36-seat.vertical;
    elbow=shoulder+line*reach+unit(pole-line*dot(line,pole))*
          sqrt(std::max(0.,.29*.29-reach*reach));
    return rim;
}

void drivingHand(Tailoring& model,const Basis& rim,Vec wrist,Vec tint) {
    model.cord(tint,rim.vertical,{{wrist-rim.front*.018,.028,.026},
        {wrist,.033,.022},{rim.at(.019,-.01,-.053),.042,.022},
        {rim.at(.032,0,-.023),.043,.019},{rim.at(.034,0,.006),.04,.015}},12);
    // Curl the fingers independently around the rim, with the thumb
    // resting on the near side of the wheel.
    for(int k=0;k<4;k++) {
        double h=.03-.02*k, r=.0115-.0007*k;
        model.cord(tint,rim.vertical,{{rim.at(.033,h,-.007),r*1.07},
            {rim.at(.029,h,.018),r},{rim.at(.013,h,.031),r},
            {rim.at(-.008,h,.031),r},{rim.at(-.023,h,.018+.002*k),r*.89},
            {rim.at(-.024,h,.007+.003*k),r*.31}},8);
    }
    model.cord(tint,rim.vertical,{{rim.at(.018,.014,-.062),.017},
        {rim.at(-.001,.027,-.043),.016},{rim.at(-.019,.039,-.025),.014},
        {rim.at(-.022,.047,-.009),.011},{rim.at(-.022,.05,-.006),.005}},8);
}
#include "explorer_swim.inl"
#include "hand_light.inl"
} // namespace
void addLight(Mesh& m, const Chart& chart, const Block& b) {
    Vec axis = chart.axes.local(b.axes.y), base = chart.toLocal(b.center) - axis * (.5 * b.size);
    Vec x = chart.axes.local(b.axes.x), z = chart.axes.local(b.axes.z);
    // Revolve the brass and enamel profile. Keep separate normals at the
    // rolled edges so a thin line of reflected sky catches each one.
    constexpr int cuts = 28;
    auto ring = [&](double y, double top, double lo, double hi, Vec c) {
        uint32_t first = uint32_t(m.vertices.size());
        for (int i = 0; i <= cuts; i++) {
            double turn = double(i) / cuts;
            Vec out = x * cos(turn * tau) + z * sin(turn * tau);
            Vec n = unit(out * (top - y) + axis * (lo - hi));
            m.vertices.push_back({base + (out * lo + axis * y) * b.size, n, c, {turn, y, 0}});
            m.vertices.push_back({base + (out * hi + axis * top) * b.size, n, c, {turn, top, 0}});
            if (i) {
                auto j = first + 2 * (i - 1);
                m.indices.insert(m.indices.end(), {j, j + 1, j + 2, j + 2, j + 1, j + 3});
            }
        }
    };
    Vec enamel{6.088, .195, .197}, bronze{6.504, .286, .127}, brass{6.915, .627, .28},
        rim{6.132, .115, .127};
    Vec glass = b.finish % 2 ? Vec{7.594, .896, .984} : Vec{7.998, .784, .414};
    ring(0, 0, 0, .223, rim);
    ring(0, .042, .223, .222, rim);
    ring(.042, .065, .222, .2, brass);
    ring(.065, .066, .2, .159, bronze);
    ring(.066, .123, .159, .131, enamel);
    ring(.123, .14, .131, .129, brass);
    ring(.14, .154, .129, .122, bronze);
    ring(.154, .176, .122, .117, rim);
    ring(.176, .18, .117, .117, brass);
    // Turned rings inset into the cast housing, with narrow brass reveals.
    ring(.18, .203, .117, .115, enamel);
    ring(.203, .207, .115, .12, bronze);
    ring(.207, .215, .12, .12, brass);
    ring(.215, .219, .12, .114, rim);
    ring(.219, .42, .114, .097, enamel);
    ring(.42, .424, .097, .103, bronze);
    ring(.424, .431, .103, .103, brass);
    ring(.431, .437, .103, .096, rim);
    ring(.437, .455, .096, .094, enamel);
    ring(.455, .466, .094, .101, bronze);
    ring(.466, .484, .101, .101, brass);
    ring(.484, .5, .101, .099, rim);
    ring(.5, .544, .099, .104, bronze);
    ring(.544, .571, .104, .124, brass);
    ring(.571, .613, .124, .188, enamel);
    ring(.613, .628, .188, .188, brass);
    ring(.628, .653, .188, .146, rim);
    ring(.653, .69, .146, .135, bronze);
    ring(.69, .706, .135, .144, glass);
    ring(.706, .835, .144, .146, glass);
    ring(.835, .858, .146, .141, glass);
    ring(.712, .718, .147, .147, bronze);
    ring(.825, .831, .149, .149, bronze);
    ring(.858, .882, .141, .181, bronze);
    ring(.882, .885, .181, .218, rim);
    ring(.885, .904, .218, .218, brass);
    ring(.904, .909, .218, .216, brass);
    ring(.909, .913, .216, .211, bronze);
    ring(.913, .92, .211, .175, enamel);
    ring(.92, .932, .175, .153, enamel);
    ring(.932, .947, .153, .128, enamel);
    ring(.947, .958, .128, .097, enamel);
    ring(.958, .962, .097, .072, enamel);
    ring(.962, .969, .072, .065, rim);
    ring(.969, .992, .065, .046, brass);
    ring(.992, 1, .046, 0, bronze);
    for (int i = 0; i < 4; i++) {
        Vec out = chart.axes.local(b.axes.world(radial(i * tau / 4.)));
        auto point = [&](double offset, double height) {
            return base + (out * offset + axis * height) * b.size;
        };
        taper(m, point(.15, .65), point(.161, .878), .009 * b.size, .01 * b.size, bronze, 8);
        taper(m, point(.15, .659), point(.152, .696), .015 * b.size, .013 * b.size, brass, 8, true);
        taper(m, point(.16, .85), point(.161, .879), .012 * b.size, .016 * b.size, brass, 8, true);
        taper(m, point(.104, .193), point(.081, .445), .015 * b.size, .014 * b.size, bronze, 8);
        taper(m, point(.184, .065), point(.184, .077), .013 * b.size, .01 * b.size, brass, 6, true);
    }
}
// Smooth the imported glaze while keeping sharp edges at the rim and foot.
// Cache in model space, so repeated items share the same work.
std::vector<Vec> smoothModel(const std::vector<Vec>& model) {
    using Key = std::array<double, 3>;
    std::map<Key, std::vector<Vec>> normals;
    auto key = [](Vec v) -> Key { return {v.x, v.y, v.z}; };
    std::vector<Vec> result(model.size());
    for (size_t i = 0; i + 2 < model.size(); i += 3) {
        Vec n = unit(cross(model[i + 1] - model[i], model[i + 2] - model[i]));
        for (int k = 0; k < 3; k++) {
            normals[key(model[i + k])].push_back(n);
            result[i + k] = n;
        }
    }
    for (size_t i = 0; i < model.size(); i++) {
        Vec n{};
        for (auto v : normals.at(key(model[i])))
            if (dot(v, result[i]) > .69)
                n = n + v;
        result[i] = unit(n);
    }
    return result;
}
void addImported(Mesh& m, const Chart& chart, const Block& b, const std::vector<Vec>& model,
                 const std::vector<Vec>& normals) {
    auto point = [&](Vec v) { return chart.toLocal(b.center + b.axes.world(v) * b.size); };
    for (size_t i = 2; i < model.size(); i += 3) {
        Vec tint = b.finish % 2 ? Vec{.138, .367, .382} : Vec{.729, .345, .206};
        Vec color = pigment(tint);
        color.x += 3;
        for (size_t j = i - 2; j <= i; ++j) {
            Vec n = chart.axes.local(b.axes.world(normals[j]));
            m.indices.push_back(uint32_t(m.vertices.size()));
            m.vertices.push_back({point(model[j]), n, color, model[j]});
        }
    }
}
// Share the bare wrist, forearm and elbow between first-person views
// and the full rig. The upper arm disappears inside the tee's sleeve.
static void bareArm(Tailoring& model,const Visitor& peer,Vec guide,Vec wrist,Vec elbow,Vec upper) {
    Vec axis=elbow-wrist;
    Vec above=upper-elbow;
    const double extra=peer.look.bodyType==1 ? .005 : 0.;
    auto section=[&](double t,double width,double depth,double light=1.) {
        Vec center=t<1. ? wrist+axis*t : elbow+above*(t-1.);
        // Round the inside of the elbow even at full flexion.
        if (t>.76 && t<1.24) {
            double s=(t-.76)/.48;
            center=elbow+(above*(s*s)-axis*((1.-s)*(1.-s)))*.24;
        }
        double size=extra*smooth(.01,.8,t);
        return Knot{center,width+size,depth+size,light};
    };
    if (fabs(dot(unit(axis),guide))>.94)
        guide=unit(cross(axis,fabs(unit(axis).z)>.87 ? Vec{0,1,0} : Vec{0,0,1}));
    model.material=4;
    model.cord(skinOf(peer),guide,{
        section(-.036,.017,.022,.91),section(.025,.021,.029),
        section(.15,.023,.031),section(.31,.027,.033),section(.47,.033,.038),
        section(.62,.037,.042),section(.74,.038,.043),section(.86,.035,.039),
        section(.94,.034,.036),section(1.,.035,.036),section(1.08,.036,.038),
        section(1.22,.04,.042),section(1.36,.044,.047),
        section(1.52,.046,.049,.91),section(1.67,.046,.048,.69)},24);
}

HandLight firstPersonLight(Mesh& m,const Visitor& peer,Vec eye,Vec right,Vec front) {
    if (peer.drawLight<=.24) return {};
    Tailoring model{m,true};
    const double lift=smooth(.24,.96,peer.drawLight);
    Vec up=cross(right,front);
    // Keep the same glove and torch in the peripheral view. Its position
    // follows the look direction, so the sleeve never goes behind the eye.
    double sway=peer.movement*sin(peer.stride);
    Vec wrist=eye+right*(.201+.008*sway+.089*(1.-lift))
                 +up*(-.177-.31*(1.-lift)+.004*cos(peer.clock*2.2)+.006*sway)
                 +front*(.356-.132*(1.-lift));
    Vec aim=unit(front-right*.031+up*(.024-.45*(1.-lift)));
    Vec forearm=unit(front-right*.41+up*.33);
    if (!(peer.outfit&4))
        bareArm(model,peer,right,wrist,wrist-forearm*.25,wrist-forearm*.54);
    else model.cord(fabric(peer.wardrobe,cloth::Jacket,{.773,.293,.159}),right,
        {{wrist-forearm*.224,.065},{wrist-forearm*.146,.058},
         {wrist-forearm*.079,.055},{wrist-forearm*.065,.059},{wrist-forearm*.04,.049},
         {wrist-forearm*.026,.047},{wrist-forearm*.022,.04},{wrist,.036}},16);
    return torchGrip(model,peer,wrist,right,aim);
}

void firstPersonDriver(Mesh& m,const Chart& chart,const Visitor& peer,const Block& car,double steeringLock) {
    // No head or torso in the near plane. Use the same IK and curled
    // fingers as the outside pose, in the car's banked coordinate frame.
    const auto first=m.vertices.size();
    Tailoring model{m,true};
    const int slot=car.finish/2;
    const auto wheel=steeringColumn(slot);
    const auto seat=seatOffset(car,0)/car.size;
    const Vec hub=wheel.hub-Vec{0.,assets[slot].half.y,0.}-seat;
    const Basis floor{chart.toLocal(car.center+car.axes.world(seat*car.size)),
                      chart.axes.local(car.axes.x*(-1.)),chart.axes.local(car.axes.y),chart.axes.local(car.axes.z)};
    bool jacket=peer.outfit&4, gloves=peer.outfit&8;
    Vec sleeve=fabric(peer.wardrobe,cloth::Jacket,{.797,.319,.179});
    Vec tint=gloves ? fabric(peer.wardrobe,cloth::Gloves,{.2,.174,.181}) : skinOf(peer);
    for(double side:{-1.,1.}) {
        Vec elbow,wrist;
        Vec shoulder=floor.at(side*shoulderSpan(peer),.457,-.05);
        auto rim=steeringGrip(floor,side,shoulder,elbow,wrist,steeringLock,hub,wheel.radius,wheel.up);
        if (!jacket) {
            bareArm(model,peer,floor.right,wrist,elbow,shoulder);
            model.material=gloves?3:4;
            drivingHand(model,rim,wrist,tint);
            continue;
        }
        const Vec line=unit(wrist-elbow);
        model.material=1;
        model.cord(sleeve,floor.right,{{elbow-line*.11,.064},{elbow,.061},
            {elbow+line*.071,.058},{wrist-line*.119,.049,.052,.94},{wrist-line*.093,.054},
            {wrist-line*.075,.048,.049,.88},{wrist-line*.058,.052,.05,1.06},
            {wrist-line*.047,.05},{wrist-line*.039,.045,.044,.82},
            {wrist-line*.035,.036,.034,.69}},24,
            [side](Vec& p,double& light,int row,double x,double z) {
                if(row<2) return;
                double fold=.47*row+side*(x-.48*z);
                p.y+=.007*sin(2.*fold);
                p.x+=.004*sin(3.*fold);
                light*=1.+.047*cos(4.*fold);
            });
        model.cord(sleeve*.62,floor.right,{{wrist-line*.052,.041},
            {wrist-line*.039,.044},{wrist-line*.008,.039},{wrist,.037},
            {wrist+line*.003,.028,.028,.63},{wrist+line*.004,.018}},24);
        model.cord(sleeve*.85,floor.right,{{wrist-line*.013,.04},
            {wrist-line*.011,.0405},{wrist-line*.009,.0395}},24);
        model.material=gloves?3:4;
        drivingHand(model,rim,wrist,tint);
    }
    if(car.size!=1.) for(auto i=first;i<m.vertices.size();++i)
        m.vertices[i].pos=floor.origin+(Vec(m.vertices[i].pos)-floor.origin)*car.size;
}

// Change the half-width in the standing pattern, before posing. The
// garments and harness follow the same curve without moving the joints.
static double fittedWidthOffset(double y) {
    const double hip=smooth(.735,.875,y)*(1.-smooth(.875,.985,y));
    const double waist=smooth(.947,1.09,y)*(1.-smooth(1.09,1.265,y));
    return .007*hip-.0125*waist;
}

// The jersey runs from the hem into a narrow bound crew neck.
// Under a zipped jacket only the panel inside the V needs to be drawn.
static void tShirt(Tailoring& model,const Basis& body,const Visitor& peer,Vec shirt,double breath) {
    const bool layered=peer.outfit&4;
    const bool male=peer.look.bodyType==1;
    model.material=1.125;
    const std::initializer_list<Slice> pattern={
        {.921,.185,.137,-.004,0,.84},{.925,.189,.139,-.004},
        {.936,.188,.138,-.004},{.974,.174,.126,-.003},
        {1.023,.155,.113,-.001},{1.076,.146,.108},
        {1.119,.144,.108,.003},{1.162,.151,.116,.008},
        {1.207,.164,.126,.014},{1.246,.171,.131,.016},
        {1.279,.173,.129,.015},{1.303,.173,.124,.013},
        {1.328,.174,.117,.009},{1.354,.171,.109,.004},
        {1.375,.165,.098,.001},{1.394,.136,.086,.001},
        {1.404,.098,.077,.002},{1.409,.078,.071,.003},
        {1.41,.074,.069,.003,0,.91},{1.412,.071,.067,.003,0,.95},
        {1.414,.063,.061,.004,0,.94},{1.412,.057,.055,.004,0,.79},
        {1.403,.048,.047,.004,0,.65}
    };
    const int begin=layered?11:0;
    const int sides=model.detail?48:24;
    model.sweep(shirt,sides,int(pattern.size())-begin,.98,[&](int j,double& length){
        const auto& row=pattern.begin()[j+begin];
        length=row.y+std::max(0,j+begin-15)*.012;
        double chest=smooth(1.1,1.27,row.y);
        double neck=smooth(1.354,1.413,row.y);
        double grade=male ? .017+.019*chest-.029*smooth(1.383,1.411,row.y) : fittedWidthOffset(row.y);
        if (layered) grade=male ? .007*neck : 0.;
        return [&,chest,neck,grade](double a,double b,double& light,Vec&) {
            double front=std::max(0.,b);
            double width=row.width+grade;
            double z=row.z+b*row.depth;
            double y=row.y-.022*front*front*neck;
            if (layered) {
                width=std::min(width,.037+.053*smooth(1.32,1.405,row.y));
                // Lay the inset just behind the folded edge of the hood.
                z+=.008*front*(1.-neck)-.034*(1.-smooth(1.305,1.342,row.y));
            } else {
                y+=.013*a*a*chest*(1.-.7*neck);
                z+=.003*breath*front*chest*(1.-neck);
                if (male) z+=b*.005-.021*front*chest*(1.-neck);
            }
            light=row.light*(1.-.044*a*a);
            return body.at(a*width,y,z);
        };
    });
}

// The point, back panel, rolled edge and inside of the hood share one
// continuous pattern. The top rings lean down to meet the jacket zip.
static void openHood(Tailoring& model,const Basis& body,const Visitor& peer,Vec lining) {
    const auto first=model.mesh.vertices.size();
    const Vec fleece=lining*.18+Vec{.791,.748,.685};
    const bool pack=(peer.outfit&64)!=0;
    model.material=1.25;
    model.form(body,fleece,{
        {1.222,.002,.002,-.137,0,.69},{1.231,.014,.011,-.138,0,.82},
        {1.25,.036,.022,-.139,0,.91},{1.28,.062,.034,-.137},
        {1.312,.085,.043,-.131},{1.334,.096,.049,-.124,0,.97},
        {1.346,.103,.052,-.116,0,.91},{1.359,.108,.062,-.112,0,1.01},
        {1.387,.113,.103,-.081},{1.414,.116,.14,-.049},
        {1.438,.119,.164,-.034,0,.97},{1.45,.117,.166,-.03,0,1.02},
        {1.463,.109,.16,-.022,0,1.04},{1.47,.101,.151,-.015},
        {1.471,.094,.143,-.01,0,.97},{1.465,.085,.135,-.006,0,.94},
        {1.452,.078,.127,-.004,0,.86},{1.432,.071,.114,-.003,0,.72},
        {1.409,.064,.093,-.004,0,.61},{1.383,.04,.062,-.006,0,.54}
    },96,.066,[&](Vec& p,double& shade,int j,double a,double b) {
        double edge=smooth(7.,12.,j);
        double front=std::max(0.,b);
        double back=smooth(.12,.93,-b);
        // Two diagonal tension folds die out at the centre seam.
        double fold=sin(72.*p.y-3.8*fabs(a)+.65*a)*smooth(1.248,1.329,p.y)*(1.-edge);
        p.z-=.005*fold*back;
        p.y+=.012*fabs(a)*back+.004*a*edge-.003*fold;
        // Spread the outer and inner layers across the shoulder. Keep
        // the centre of the V over the slightly offset storm flap.
        if (j>=8 && front>0.) {
            // Offsets from the zip in millimetres. Wrap from inside
            // the shell, over the lip, then tuck under the shirt.
            static constexpr double depth[]={-69,-38,-17,-6,-1,0,-2,-6,-13,-23,-36,-52};
            static constexpr double rise[]={-27,-23,-18,-12,-6,0,4,6,5,2,-6,-18};
            double v=smooth(0.,.85,front);
            double h=1.319+.142*fabs(a)+.003*a+.001*rise[j-8];
            double z=.143-.04*fabs(a)-.11*(1.-b)+.001*depth[j-8];
            p.y=mix(p.y,h,v);
            p.z=mix(p.z,z,v);
            p.x+=.009*v*(1.-fabs(a));
        }
        shade*=1.+.041*fold-.034*back*exp(-240.*a*a);
        // The pack lifts the point onto the flap. In first person keep
        // the back of the collar below the camera during a deep lean.
        if (pack) p.y+=.088*std::max(0.,(1.44-p.y)/.22)*(1.-edge)*back;
        if (peer.ownEyes) p.y-=.055*smooth(1.39,1.47,p.y);
    });
    if (peer.ownEyes || !model.detail) return;
    // Anchor the piping and cords on the actual rolled edge. The right
    // cord hangs a little lower than the left and both clear the harness.
    for (int side:{-1,1}) {
        auto rim=[&](int i) {
            return model.fabricPoint(first,96,13,24-side*i)+body.front*.003;
        };
        const auto eyelet=rim(7);
        model.material=6;
        model.cord({.53,.525,.529},body.right,{{rim(0),.0021},{rim(1),.0023},
            {rim(2),.0024},{rim(3),.0024},{rim(4),.0024},{rim(5),.0024},
            {rim(6),.0022}});
        const Basis ring{eyelet,body.right,body.vertical,body.front};
        model.form(ring,{.516,.486,.461},{{-.004,.001,.001},{-.003,.004,.002},
            {0,.0045,.003},{.003,.004,.002},{.004,.001,.001}},12);
        auto at=[&](double x,double y,double z){return body.at(side*x,y,z);};
        Vec tip=at(.086,1.28+.007*side,.172);
        Vec launch=eyelet+body.right*(.042*side)+body.front*.044-body.vertical*.025;
        Vec bow=at(.101,1.336,.176);
        auto string=[&](double t) {
            double s=1.-t;
            return Knot{eyelet*(s*s*s)+launch*(3.*s*s*t)+bow*(3.*s*t*t)+tip*(t*t*t),.00167};
        };
        model.material=1;
        model.cord({.759,.153,.119},body.right,{string(0.),string(.1),string(.2),string(.3),
            string(.4),string(.5),string(.6),string(.7),string(.8),string(.9),string(1.)},8);
        model.material=6;
        model.cord({.63,.593,.552},body.right,{{tip+body.vertical*.004,.0022},
            {tip+body.vertical*.003,.0035},{tip-body.vertical*.004,.0035},
            {tip-body.vertical*.006,.0019}},8);
    }
}

static HandLight dressTraveler(Mesh& m, const Chart& chart, const Visitor& peer, bool lowDetail, int isolate,
                               BreathSource* exhale = nullptr,double steeringLock=0.) {
    HandLight light;
    Tailoring model{m,!lowDetail};
    model.isolate=isolate;
    const size_t firstVertex=m.vertices.size();
    const auto& tracked=peer.tracking;
    const bool vr=tracked.active;
    const Vec root=chart.toLocal(peer.foot);
    Vec origin=root;
    const bool belted=peer.driving && peer.bench && peer.posture==1;
    const Vec u=chart.axes.local(belted ? peer.seatUp : unit(peer.foot));
    const Vec look=chart.axes.local(belted ? peer.seatFront : peer.forward);
    Vec x=unit(cross(look,u)), f=cross(u,x);
    bool atBench=peer.bench && peer.posture==1;
    const bool standingVR=vr && !atBench && peer.restAmount<.001 && peer.swim<.001;
    Vec lean{};
    double squat=0.;
    if (standingVR) {
        Vec right=chart.axes.local(tracked.waistRight);
        right=right-u*dot(u,right);
        if (right.length2()>.25) {
            x=unit(right);
            f=cross(u,x);
        }
        Vec shift=chart.axes.local(tracked.offset);
        double height=dot(shift,u);
        squat=std::clamp(-height,-.07,.56);
        shift=shift-u*height;
        lean=shift*(.165/std::max(.165,shift.length()));
        // The HMD sits in front of the body. Plant feet for small leans,
        // bring the stance along for longer physical steps.
        origin=root+shift-lean-f*(peer.ownEyes?.252:.154);
    }
    const bool steering=peer.driving && peer.vehicleSeat==0;
    if (atBench) {
        Vec outward=chart.axes.local(peer.seatFront);
        double turn=atan2(dot(outward,x),dot(outward,f))*smooth(0.,.66,peer.restAmount);
        f=f*cos(turn)+x*sin(turn);
        x=unit(cross(f,u));
    }
    const bool coat=peer.outfit&4, boots=peer.outfit&32, gloves=peer.outfit&8;
    const Vec leather{.352,.205,.144}, saddle{.543,.319,.193}, welt{.714,.454,.242};
    const Vec brass{.958,.723,.345}, rubber{.153,.133,.138}, lining{.224,.126,.106};
    const bool male=peer.look.bodyType==1;
    const Vec skin=skinOf(peer), flax{.881,.797,.652};
    const auto colors=peer.wardrobe;
    const bool dyedCoat=coat && wardrobeIndex(colors,cloth::Jacket);
    const Vec plain=(peer.outfit&2) ? Vec{.873,.797,.677} : Vec{.484,.463,.439};
    const Vec shirt=(peer.outfit&2) ? fabric(colors,cloth::Shirt,plain) : plain;
    const Vec shell=coat ? fabric(colors,cloth::Jacket,{.797,.319,.179}) : shirt;
    const Vec storm=dyedCoat ? shell*.63 : coat ? Vec{.519,.168,.114} : shirt*.71;
    const Vec hood=dyedCoat ? shell*.36+flax*.64 : flax;
    const Vec denim=(peer.outfit&16) ? fabric(colors,cloth::Pants,{.274,.319,.394}) : Vec{.467,.418,.339};
    const Vec handTint=gloves ? fabric(colors,cloth::Gloves,rubber*1.31) : skin;
    const Vec gloveTab=wardrobeIndex(colors,cloth::Gloves) ? handTint*.56+flax*.37 : saddle;

    // The same step phase drives opposite arms and feet. Displace the
    // planted shoe along the direction of travel, bend the leg toward
    // the toe, and project the sole onto the local support plane.
    SwimPose swim(peer,origin,x,u,f);
    const double air=std::clamp(peer.air,0.,1.)*(1.-swim.amount);
    const double motion=std::clamp(peer.movement,0.,1.)*(1.-air)*(1.-swim.amount);
    const double run=std::clamp(peer.sprint,0.,1.)*motion;
    const double rest=1.-motion-air;
    // An easy breath, with a longer exhale. Offset remote players so a
    // group standing still never appears to share the same idle cycle.
    const double time=peer.clock+peer.id*.827;
    const double breath=rest*(sin(time*1.59)-.18*sin(time*3.18));
    const double balance=rest*(.68*sin(time*.51)+.32*sin(time*.94));
    const double ease=rest+.49*balance;
    const double climb=std::clamp(peer.lift*.13,-1.,1.);
    const double strafe=std::clamp(peer.strafe,-1.,1.);
    const double advance=std::clamp(peer.advance,-1.,1.);
    Vec travel=f*advance+x*strafe;
    Vec n=unit(chart.axes.local(peer.groundNormal));
    Vec ground=dot(n,u)>.4 ? n : u;
    if (atBench) ground=chart.axes.local(peer.seatUp);
    GroundPose pose(peer,origin,ground,f,chart.axes.local(peer.seat));
    double vertical=std::max(.4,dot(ground,u));
    Vec gradient=u-ground/vertical;
    double travelGrade=dot(gradient,travel);
    double scramble=atBench ? 0. : motion*(1.-pose.down)*smooth(.62,1.04,dot(gradient,f))
                                      *smooth(.32,.88,travelGrade)*smooth(.15,.75,advance);
    double grade=std::clamp(-dot(ground,travel),-.46,.52);
    const double stride=sin(peer.stride)*motion, weight=cos(peer.stride)*motion;
    const double reachPhase=stride*advance+.47*air;
    // The pelvis rises over a planted foot and dips on heel strike.
    const double bob=-.027*motion+(.029+.014*run)*cos(2.*peer.stride)*motion-.03*air;
    Vec sway=x*(-.032*weight+.031*ease)-f*(.019*rest+.024*run);
    Vec hips=origin+u*(bob-.165*scramble)+sway+f*(.043*scramble);
    Vec acrossHip=unit(x+f*(.156*reachPhase+.113*rest)+u*(.069*ease-.048*weight));
    Vec shoulderLine=unit(x-f*(.214*reachPhase+.142*ease-.046*weight));
    Vec spine=unit(u+f*(.083+.077*motion+.091*run+.133*motion*grade+.037*air-.012*breath+.84*scramble)
                     -x*(.046*ease-.039*weight-.081*strafe*motion-.075*scramble*stride));
    const bool dancing=peer.dance && !atBench && !peer.posture && !peer.swim && !steering;
    const double groove=peer.danceBeat*3.14159265359;
    const double shift=sin(groove), lift=.5-.5*cos(2.*groove);
    const double jumpBeat=dancing && peer.dance==3 ? .21*lift : 0.;
    if (dancing) {
        hips=hips+x*(.088*shift)+u*(jumpBeat-.083*(1.-lift));
        spine=unit(spine+x*(.16*shift)+f*(.076*cos(groove*2.)));
        shoulderLine=unit(x-f*(.32*cos(groove))-u*(.13*shift));
    }
    if (vr) {
        Vec hx=chart.axes.local(tracked.head.x),hz=chart.axes.local(tracked.head.z);
        double twist=std::clamp(atan2(dot(hx,f)*-1.-dot(hz,x),dot(hx,x)-dot(hz,f)),-1.,1.)*.48;
        shoulderLine=unit(x*cos(twist)-f*sin(twist));
        if (standingVR) {
            double bow=std::clamp(dot(hz,u),-.42,1.);
            // The near eye must see past the raised collar, especially
            // when a real crouch coincides with looking straight down.
            double bowAngle=peer.ownEyes ? .035+.025*bow+.08*squat : .075+.13*bow+.36*squat;
            spine=unit(u+lean*1.53+f*(bowAngle+.08*run)
                       -x*(.14*dot(hx,u)));
            hips=origin-u*(squat*.91)+sway*.24+u*(bob*.26)-f*(.12*squat);
            acrossHip=x;
        }
    }
    Vec forward=unit(cross(spine,shoulderLine));
    Vec lateral=cross(forward,spine);
    Basis body{hips+(u-spine)*.953+u*(.004*breath),lateral,spine,forward};
    if (pose.down>0. || swim.amount>0.) {
        if (pose.down>0.) pose.torso(body,breath);
        if (swim.amount>0.) swim.torso(body);
        lateral=body.right;
        spine=body.vertical;
        forward=body.front;
    }
    if (vr && atBench) {
        Vec hinge=body.at(0,.928,0);
        Vec reach=chart.axes.local(tracked.offset);
        spine=unit(spine+(reach-u*dot(u,reach))*(.82/std::max(1.,reach.length()*4.)));
        forward=unit(cross(spine,shoulderLine));
        lateral=cross(forward,spine);
        body={hinge-spine*.928,lateral,spine,forward};
        if (peer.ownEyes) {
            // The driver's camera is lower and farther back than a bench
            // eye. Fit the upper body below the actual unbanked eye, not
            // the nominal sitting height. Leave both feet on the floor.
            Vec eye=chart.toLocal(peer.eyeAnchor);
            if (peer.vehicleScale>0.)
                eye=pose.floor.origin+(eye-pose.floor.origin)/peer.vehicleScale;
            Vec shoulder=body.at(0,1.334,0);
            Vec toEye=eye-shoulder;
            double behind=std::max(0.,.215-dot(toEye,f));
            double below=std::max(0.,.295-dot(toEye,u));
            body.origin=body.origin-f*behind-u*below;
        }
    }
    // Use the same curved trouser sections for a bent or swimming leg.
    GroundPose legPose=pose;
    legPose.down=std::max({pose.down,swim.amount,scramble,standingVR?smooth(.015,.13,squat):0.});
    // Hip and shoulder rotations oppose each other. Let the hem lag
    // behind the waist and lift over the leading knee.
    auto drape=[&](double a,double y) {
        return (.017*rest+.057*reachPhase)*std::clamp(a/.106,-1.,1.)*(1.-smooth(.795,1.029,y))*(1.-legPose.down);
    };
    constexpr int legSides=24;
    constexpr int legPitch=legSides+1; // Includes the UV seam.
    size_t hipRing[2]{};

    for (int side : {-1,1}) {
        double s=double(side), swing=side*stride;
        // While loaded, sweep the shoe back by exactly the distance
        // traveled (2.73 radians per metre). Ease out at heel/toe roll,
        // with zero velocity where the free leg takes over.
        double phase=std::remainder(peer.stride-(side>0 ? tau*.5 : 0.),tau);
        double progress=std::abs(phase), roll=.843+.079*run;
        double quarter=tau*.25;
        double transition=std::clamp((progress-roll)/(quarter-roll),0.,1.);
        double maximum=(quarter+roll)*.5/2.73;
        double covered=std::min(progress,roll)+(quarter-roll)*transition*(1.-.5*transition);
        double flight=std::max(0.,weight*side);
        double step=progress<=quarter ? -std::copysign(covered/2.73,phase)*motion
                               : maximum*swing*(1.+.15*flight*flight);
        // A stride is measured along the bank. Its horizontal projection
        // gets shorter as the leading knee lifts toward the chest.
        step/=sqrt(1.+travelGrade*travelGrade);
        // A side shuffle widens, then closes to a boot-width gap. Keep
        // each foot on its own side even through a diagonal reversal.
        double stance=.127*rest+.085*motion+.115*air+.19*std::abs(strafe)*motion;
        double slide=.171*std::tanh(step/.171)*strafe*motion;
        double arc=flight*(1.+.38*run-.31*std::abs(strafe));
        Vec offset=x*(s*stance+slide)
                   +f*(step*advance+s*(.087*rest+.222*air)-.023*rest-.16*air);
        Vec footForward=unit(f+x*(.146*s+.156*motion*strafe));
        double toeRoll=smooth(.59,quarter,progress);
        double tilt=toeRoll*(.221+.082*run)*swing*advance*(1.-.8*scramble)-.31*flight-.46*air;
        // Hold the ankle within a comfortable pitch and a narrower lateral
        // roll. On steep slopes support the uphill edge of the sole (the
        // toes on an ascent) and let the unloaded edge lift off the ground.
        Vec wide=cross(footForward,u);
        double pitchGrade=std::clamp(dot(gradient,footForward),-.40,.26);
        double rollGrade=std::clamp(dot(gradient,wide),-.16,.16);
        Vec sole=unit(u-footForward*pitchGrade-wide*rollGrade);
        Vec shoeAxis=unit(cross(footForward,sole));
        Vec toe=cross(sole,shoeAxis);
        Vec footUp=unit(sole-toe*tilt);
        double gap=dot(cross(footUp,shoeAxis),ground)/vertical;
        double edge=fabs(dot(shoeAxis,ground))/vertical;
        double level=std::clamp(dot(offset,gradient),-.166-.15*scramble,.176+.20*scramble);
        double clearance=std::max(.078*gap,-.163*gap)+.047*edge+arc*(.131+.032*grade)
                        +air*(.06+.069*(1.-s)+.022*climb);
        Basis foot{origin+offset+u*(level+clearance),shoeAxis,footUp,cross(footUp,shoeAxis)};
        if (dancing) {
            const double sideStep=std::max(0.,-s*shift);
            foot.origin=foot.origin+u*(jumpBeat+.092*sideStep)+f*(sideStep*.115)+x*(s*.056);
        }
        Vec ankle=foot.at(0,.092,-.002);
        Vec hip=hips+u*.928+acrossHip*(s*(male?.089:.095));
        Vec bend=unit(footForward+x*(.105*strafe+.018*s));
        if(legPose.down>0.) {
            if(pose.down>0.) pose.boot(s,foot,ankle,hip,bend,body);
            if(swim.amount>0.) swim.boot(s,foot,ankle,hip,bend,body);
            shoeAxis=foot.right;
            footUp=foot.vertical;
        }
        Vec axis=unit(ankle-hip);
        bend=unit(bend-axis*dot(bend,axis));
        constexpr double thigh=.437,shin=.403;
        double span=std::max(.28,(ankle-hip).length());
        double along=.5*(span+(thigh*thigh-shin*shin)/span);
        double flex=sqrt(std::max(.00095,thigh*thigh-along*along));
        Vec knee=hip+axis*along+bend*flex;

        // Carve a rounded calf, a curved knee inset, a long side seam
        // and asymmetric compression folds where the trouser bunches
        // behind a flexed knee and over the top of the boot.
        model.section(cloth::Pants);
        model.material=2;
        Vec topCorrection=footUp*.054-(knee-ankle)*.135;
        double calfAngle=dot(unit(knee-ankle),f), thighAngle=dot(unit(hip-knee),f);
        // A resting foot on a high bank can flex the knee as much as
        // an active climb. Round the fabric about the planted leg too.
        GroundPose trouserPose=legPose;
        trouserPose.down=std::max(trouserPose.down,smooth(.43,.86,std::max(fabs(calfAngle),fabs(thighAngle))));
        const Vec ankleBend=knee-ankle-footUp*dot(knee-ankle,footUp);
        double compression=smooth(.03,.27,flex);
        std::array<Basis,24> planes;
        int count=0;
        auto leg=[&](double t,double width,double depth,double fore,double light=1.) {
            Vec p=t<1. ? ankle+(knee-ankle)*t : knee+(hip-knee)*(t-1.);
            if (t>.79 && t<1.21) {
                double v=(t-.79)/.42;
                p=knee+((ankle-knee)*((1.-v)*(1.-v))+(hip-knee)*(v*v))*.21;
            }
            double aroundAnkle=smooth(.04,.24,t)*(1.-smooth(.265,.55,t));
            if (boots) p=p+topCorrection*aroundAnkle;
            // Allow for the horizontal slice through a diagonally
            // flexed limb without pinching the fabric in profile.
            double angle=t<1.?calfAngle:thighAngle;
            depth*=1.+.46*angle*angle*(1.-trouserPose.down);
            if (male) {
                // Straighter cut from the seat through the knee and calf.
                // Keep the same ankle opening inside the boot.
                double fullness=smooth(.25,.53,t)*(1.-smooth(1.25,1.78,t));
                width+=.008*fullness-.004*smooth(1.52,1.84,t);
                depth+=.005*fullness;
            }
            // Use rest-pose distance for UVs in every stance. Switching
            // to world-space height mid-stride would slide the weave.
            planes[count++]=trouserPose.legRing(p,t,ankle,knee,hip,lateral,u,x);
            return Slice{.41*t,width,depth,fore,0,light};
        };
        const std::initializer_list<Slice> trousers={
            leg(-.03,.038,.044,0,.57),leg(.188,.046,.055,0,.67),
            leg(.224,.057,.058,-.003,.78),leg(.259,.065,.071,-.003,1.05),
            leg(.283,.059,.066,-.004,.84),leg(.338,.064,.071,-.007),
            leg(.45,.065,.079,-.012),leg(.57,.067,.078,-.013),
            leg(.705,.062,.072,-.009),leg(.766,.059,.064,-.008,.9),
            leg(.805,.065,.069,-.006),leg(.862,.063,.063,0,.8),
            leg(.903,.064,.068,0,1.07),leg(.966,.063,.07,.002),
            leg(1.02,.064,.07,.004),leg(1.095,.066,.069,.002,.98),
            leg(1.141,.068,.072,0),leg(1.18,.071,.076,0),
            leg(1.275,.078,.089,-.002),leg(1.39,.082,.096,-.005),
            leg(1.56,.087,.101,-.009),leg(1.71,.095,.11,-.016),
            leg(1.84,.098,.117,-.018,.87),leg(2.06,.098,.112,-.014,.59)};
        const auto legStart=m.vertices.size();
        if(isolate==cloth::Pants) hipRing[side>0]=legStart+(trousers.size()-1)*legPitch;
        model.form({origin,x,u,f},denim,trousers,legSides,.057,
            [&](Vec& p,double& shade,int j,double a,double b,Vec& dye) {
                double out=a*s;
                if (!male && isolate!=cloth::Pants && j>=18)
                    p.x+=s*.007*smooth(18.,21.,j)*std::max(0.,out);
                double wrinkle=sin(4.8*b+2.84*a+3.6*j+side+.55*compression);
                if (j>=2 && j<=5) {
                    p.y+=.012*out+.004*b+.004*wrinkle;
                    p.z+=.006*wrinkle;
                    p.x+=.003*wrinkle;
                    shade*=.97+.125*wrinkle;
                }
                if (j>=4 && j<=8) {
                    double fold=.004*sin(4.3*out+5.2*b+j);
                    p.x+=a*fold;
                    p.z+=b*fold;
                    shade+=25.*fold;
                }
                if (j>=9 && j<=16) {
                    p.y+=(j<=12 ? -.016*out : .015*out)+.009*b;
                    double gather=wrinkle*std::max(.16,-b)*(.69+.63*compression);
                    p.z+=.007*gather;
                    p.x-=.005*gather*a;
                    shade+=.21*gather;
                    if (j>=10 && j<=16 && b>-.04) dye=denim*.74;
                }
                if (j>=15 && j<=19) {
                    double taper=smooth(14.,17.,j)*(1.-smooth(17.,20.,j));
                    p.y+=taper*(.031*out-.016*b);
                    p.z+=taper*.006*wrinkle;
                    shade+=taper*.092*wrinkle;
                }
                if (j>=18 && j<=21) {
                    double pleat=cos(8.*a+2.1*b+j-.53*weight);
                    p.z+=.004*pleat*b;
                    shade*=.95+.084*pleat;
                }
                if (out>.983 && j>5) shade*=.71;
                if (out<-.51 && j>15) shade*=1.-.23*smooth(.51,.99,-out);
                if (out>.7 && b<-.3 && j>5) shade*=1.09;
                shade*=.978+.068*b+.072*out;
                {
                    // Bring the thigh into a closed trouser seat when
                    // lifting the knee rather than cutting off its top.
                    double gather=1.-legPose.down*smooth(20.,23.,j)*.56;
                    Vec v=planes[j].at(p.x*gather,p.y-trousers.begin()[j].y,p.z*gather)-origin;
                    p={dot(v,x),dot(v,u),dot(v,f)};
                }
                if (boots && j<6) {
                    // Tuck the compressed fabric inside the *tilted*
                    // collar. At the calf the pattern is free to follow
                    // the knee again, without a rigid cuff or clipping.
                    constexpr double height[]={.136,.171,.193,.207,.222,.239};
                    constexpr double width[]={.029,.037,.044,.054,.058,.062};
                    double y=height[j]+.012*b+.003*a+(j>2?.003*wrinkle:0.);
                    Vec fitted=foot.at(a*width[j],y,b*width[j]*1.063-.005)
                               +ankleBend*(.115*smooth(.093,.193,y))-origin;
                    p=GroundPose::blend(Vec{dot(fitted,x),dot(fitted,u),dot(fitted,f)},p,smooth(2.,6.,j));
                }
                if (j<20) return;
                // For the unoccupied garment, join each leg to one
                // half of the waistband. Roll the inseam inward as the
                // legs meet so there is no overlapping seat shell.
                if (isolate==cloth::Pants) {
                    double join=smooth(19.,22.,j);
                    double h=trousers.begin()[j].y+.09;
                    if (j==22) h=.841;
                    if (j==23) h=.894;
                    double fullness=smooth(20.,23.,j);
                    double half=.18+.009*fullness;
                    double w=std::max(0.,out)*(1.+.16*b*b);
                    double depth=b*(1.+.16*a*a);
                    Vec goal=body.at(s*half*w,h,-.008+(.11+.016*fullness)*depth)-origin;
                    p=GroundPose::blend(p,{dot(goal,x),dot(goal,u),dot(goal,f)},join);
                    shade=mix(shade,1.,join);
                    return;
                }
                // Hide the waistband beneath the parka even at full
                // stride. Only the upper leg is constrained by the seam.
                Vec v=x*p.x+u*p.y+f*p.z+origin-body.origin;
                double height=dot(v,spine);
                double outer=dot(v,lateral), depth=dot(v,body.front);
                double width=.192-.045*smooth(.873,1.012,height);
                if (!male) width+=fittedWidthOffset(height);
                double inner=std::clamp(outer,-width*.927,width*.927);
                double limit=(.123-.029*smooth(.873,1.012,height))*sqrt(1.-inner*inner/(width*width));
                double center=drape(inner,height)-.008;
                double inset=std::clamp(depth,center-limit,center+limit);
                Vec fit=(lateral*(inner-outer)+body.front*(inset-depth))*smooth(.743,.811,height);
                p=p+Vec{dot(fit,x),dot(fit,u),dot(fit,f)}*(1.-smooth(.08,.7,legPose.down));
            });
        if (!lowDetail && (peer.outfit&16)) {
            // Use the actual warped fabric as the pattern for the
            // reinforced knee panel, not a vertical axis at the shin.
            auto ring=[&](int row,int i) {
                return model.fabricPoint(legStart,legSides,row,i);
            };
            for(int j:{10,16}) {
                auto tack=[&](int i) {return Knot{ring(j,i),i==1 || i==11?.0007:.0022};};
                model.cord(denim*.93,u,{tack(1),tack(2),tack(3),tack(4),tack(5),
                    tack(6),tack(7),tack(8),tack(9),tack(10),tack(11)},4);
            }
            // A low-profile bellows pocket folds around the outer thigh.
            // The narrower left pocket carries a slanted zip instead.
            const int outside=s>0 ? 0 : 12;
            Vec pocketAxis=unit(ring(21,outside)-ring(18,outside));
            Vec across=unit(cross(ring(20,outside)-ring(20,12-outside),pocketAxis));
            Vec normal=cross(pocketAxis,across);
            Basis pocket{(ring(19,outside)+ring(20,outside))*.5,across,pocketAxis,normal};
            auto tailor=[&](Vec& p,double& shade,int,double a,double b) {
                p.x*=s>0?1.:.83;
                p.z-=4.1*p.x*p.x+.83*p.y*p.y;
                p.y+=.005*s*a;
                shade*=.91+.12*b-.092*a*a;
            };
            model.form(pocket,denim*.91,{{-.079,.043,.005,-.004,0,.58},
                {-.071,.054,.01,.003},{-.056,.056,.014,.005},
                {.04,.057,.012,.004},{.052,.055,.009,.003,0,.61},
                {.065,.052,.007}},12,.354,tailor);
            if(s>0) {
                model.form(pocket,denim,{{.017,.035,.002,.016,0,.76},
                    {.024,.055,.004,.017},{.042,.058,.006,.016},
                    {.063,.055,.006,.008},{.07,.05,.006,.001,0,1.31}},12,.34,tailor);
                model.material=6;
                model.form(pocket.shifted(0,.034,.021),brass*.76,
                    {{-.006,.001,.001},{0,.006,.003},{.006,.001,.001}},8);
            } else {
                model.cord(denim*.47,pocketAxis,{{pocket.at(-.044,.026,.01),.004},
                    {pocket.at(0,.035,.018),.004},{pocket.at(.044,.044,.009),.004}});
                model.material=6;
                model.cord(brass*.76,across,{{pocket.at(.031,.041,.016),.0032},
                    {pocket.at(.029,.025,.019),.0032}});
            }
        }
        model.section(cloth::Shoes);
        if (boots) {
            const bool dyed=wardrobeIndex(colors,cloth::Shoes)!=0;
            const Vec upper=fabric(colors,cloth::Shoes,saddle);
            const Vec capLeather=dyed ? upper*.67 : leather;
            const Vec seamLeather=dyed ? upper*.56+flax*.44 : welt;
            const Vec collar=dyed ? upper*.43 : lining;
            model.material=3;
            // A single last from tread to lining. The welt used to be a
            // separate open cylinder with a different toe spring from
            // the vamp, leaving a strip of daylight on either side.
            const auto first=m.vertices.size();
            model.form(foot,upper,{
                {.001,.001,.001,.043},{.001,.054,.124,.046},
                {.006,.063,.134,.047},{.018,.064,.137,.048},
                {.025,.065,.139,.048},{.028,.066,.14,.048},
                {.032,.066,.14,.048},{.034,.062,.137,.048,0,.68},
                {.043,.062,.136,.048},{.051,.062,.133,.047,0,1.09},
                {.068,.06,.12,.041},{.082,.058,.105,.029},
                {.101,.057,.088,.018},{.121,.055,.073,.006},
                {.143,.055,.066,-.002},{.165,.058,.064,-.005,0,.86},
                {.169,.061,.067,-.005},{.181,.062,.068,-.005,0,1.22},
                {.192,.058,.064,-.006},{.194,.05,.054,-.005},
                {.183,.046,.05,-.005,0,.48},{.122,.045,.046,0,0,.28}},lowDetail?16:24,.217,
                [&](Vec& p,double& shade,int j,double a,double b,Vec& dye) {
                    double arch=1.-smooth(.03,.55,fabs(b+.26));
                    double forward=smooth(.57,1.,b);
                    double base=1.-smooth(8.,13.,j);
                    p.y+=base*(.019*forward+.004*smooth(.67,1.,-b));
                    p.x*=1.+base*(.067*b-.071*arch-.037*a*s*forward);
                    p.x-=s*.005*base*forward;
                    if(j<5) {
                        p.y+=.009*arch*(1.-smooth(1.,4.,j));
                        dye=rubber*(j==4?.7:1.);
                    } else if(j<7) dye=seamLeather*(j==5?.8:1.12);
                    else if(j<10 || (j<=11 && (b>.71 || b<-.5))) dye=capLeather;
                    else if(j>=16) dye=collar;
                    else if(b>.78) dye=upper*.68;
                    if(j>9 && j<16) shade*=.99+.074*a*s;
                    if(j>=16) p.y+=.013*b+.003*a;
                    double bendBoot=.115*smooth(.093,.193,p.y);
                    p.x+=bendBoot*dot(ankleBend,shoeAxis);
                    p.z+=bendBoot*dot(ankleBend,foot.front);
                });
            if (!lowDetail) {
                // Sample the deformed quarters for the lace path. The
                // binding, eyelets and pull tab stay attached as the
                // ankle bends on a slope or a pedal.
                auto upperPoint=[&](int row,int offset) {
                    return model.fabricPoint(first,24,row,6+offset);
                };
                const Vec laceClearance=foot.front*.003+footUp*.002;
                for(int sign:{-1,1}) {
                    model.material=3;
                    auto laceStay=[&](int row){return upperPoint(row,3*sign)+laceClearance*.45;};
                    model.cord(capLeather,shoeAxis,{{laceStay(11),.006,.003},
                        {laceStay(12),.008,.003},{laceStay(13),.008,.003},
                        {laceStay(14),.008,.003},{laceStay(15),.007,.003}},6);
                    model.cord(capLeather,footUp,{{laceStay(12),.004,.003},
                        {upperPoint(11,5*sign),.006,.003},{upperPoint(10,7*sign),.007,.003},
                        {upperPoint(10,9*sign),.005,.003}},6);
                    for(int j=11;j<=15;++j) {
                        Vec eye=laceStay(j)+laceClearance;
                        model.material=6;
                        model.cord(brass*.89,shoeAxis,{{laceStay(j)-laceClearance,.005},
                            {eye,.0055},{eye+laceClearance*.3,.002}},6);
                        if(j==15) continue;
                        model.material=1;
                        auto lace=[&](int n) {
                            double t=(3.-n)/6.;
                            Vec top=upperPoint(j,n*sign)*(1.-t)+upperPoint(j+1,n*sign)*t;
                            return Knot{top+laceClearance*(1.33+.49*sign*(1.-fabs(n/3.))),.0024};
                        };
                        model.cord(flax*.88,footUp,{{eye,.0021},lace(2),lace(1),lace(0),
                            lace(-1),lace(-2),{upperPoint(j+1,-3*sign)+laceClearance*1.45,.0021}},4);
                    }
                }
                model.material=3;
                Vec tab=upperPoint(18,12);
                model.cord(upper,shoeAxis,{{upperPoint(10,-12),.014,.005},
                    {upperPoint(13,-12),.015,.005},{upperPoint(16,-12),.011,.004},
                    {tab-foot.front*.004,.01,.004},{tab+footUp*.016,.01,.004},
                    {tab+footUp*.016+foot.front*.011,.01,.004},
                    {tab+foot.front*.012,.01,.004}});
                // Split lug sole. Raised ribs wrap each sidewall but
                // stay within the foot's original collision dimensions.
                for(int i:{-10,-8,-6,-4,-2,2,4,6,8,10}) {
                    Vec inward=unit(upperPoint(2,i+12)-upperPoint(2,i));
                    Vec across=unit(upperPoint(2,i+1)-upperPoint(2,i-1));
                    model.cord(rubber*.86,across,{{upperPoint(1,i)+inward*.004,.01,.002},
                        {upperPoint(2,i),.011,.003},{upperPoint(3,i)+inward*.003,.01,.002}},6);
                }
            }
        } else {
            // Tuck the sock into the moving trouser leg. A rigid vertical
            // cuff would leave an open crescent when the toe points down.
            model.material=1;
            Vec calf=knee-ankle;
            model.form(foot,plain*.76,{{.007,.039,.102,.039},{.028,.057,.127,.049},
                {.061,.056,.116,.046},{.09,.052,.073,.006},{.108,.049,.058},
                {.126,.047,.052},{.143,.043,.046},{.152,.029,.033},{.158,.002,.002}},16,.085,
                [&](Vec& p,double&,int j,double,double) {
                    if(j<4) return;
                    double t=(j-3)*.043;
                    p.x+=dot(calf,shoeAxis)*t;
                    p.z+=dot(calf,foot.front)*t;
                    p.y=mix(p.y,.092+dot(calf,footUp)*t,smooth(3.,7.,j));
                });
        }

        model.section(coat ? cloth::Jacket : cloth::Shirt);
        // The elbow leads the arm swing. Relax one hand forward at
        // rest, draw both elbows up when running, open for balance in air.
        double pump=-s*(reachPhase-.175*weight);
        double relax=rest*(1.-swim.amount)*(1.-pose.down);
        double idle=sin(1.26*time+s*.74)*relax;
        double upperAngle=-.205+.093*s*ease+pump*(.525+.127*run)-.061*run+.138*air+.025*idle;
        double lowerAngle=upperAngle+.583+.189*motion+.611*run+.174*pump
                          +.122*s*rest+.038*breath+.036*idle;
        Vec shoulder=body.at((shoulderSpan(peer)-.017*pose.curl)*s,1.334-.005*s*ease+.003*breath,-.002+.011*pump);
        Vec elbow=shoulder+lateral*(s*(.071+.012*run+.139*air-.003*s*ease+.004*idle))
                    +(forward*sin(upperAngle)-spine*cos(upperAngle))*(.291-.072*air);
        Vec wrist=elbow+lateral*(s*(.008-.034*pump+.109*air-.025*run-.014*s*relax+.007*idle))
                    +(forward*sin(lowerAngle)-spine*cos(lowerAngle))*(.251-.036*air);
        Vec palm{};
        Basis grip{};
        if(dancing) {
            double a=.48+.51*s*shift;
            double accent=peer.dance==2 ? .78+.20*cos(2.*groove) :
                        peer.dance==3 ? .35+.64*lift : a;
            double reach=peer.dance==2 ? .27 : .67-.49*accent;
            elbow=shoulder+unit(lateral*(s*.73)+spine*(accent*1.81-.92)+forward*reach)*.292;
            wrist=elbow+unit(lateral*(s*(peer.dance==2 ? -.5 : .76*shift*s))+
                    spine*(.34+accent)+forward*(1.-accent))* .258;
        }
        if(steering) grip=steeringGrip(pose.floor,s,shoulder,elbow,wrist,steeringLock);
        else if(pose.down>0.) pose.arms(s,shoulder,elbow,wrist,palm);
        if(swim.amount>0.) swim.arms(s,body,shoulder,elbow,wrist);
        double brace=0.;
        if (scramble>0. && !(side==1 && peer.drawLight>0.))
            brace=scrambleGrip(scramble,s,peer.stride,time,origin,ground,f,shoulder,elbow,wrist);
        // Reach back to the belt, then bring the lamp forward. Swing the
        // upper arm and forearm separately, preserving both bone lengths.
        Vec aim{};
        double draw=side==1 && !peer.driving ? peer.drawLight : 0.;
        if (draw>0.) {
            double grab=smooth(0.,.235,draw), raise=smooth(.24,.94,draw);
            double pitch=asin(std::clamp(dot(look,u),-1.,1.));
            double sweep=sin(raise*3.14159265359);
            double humerus=mix(-.68,.265+.58*pitch-.053*motion,raise)+.09*sweep;
            double lower=mix(.24,1.99+.73*pitch,raise)+.16*sweep;
            Vec arm=unit(x*(.31+.22*sweep)+f*sin(humerus)-u*cos(humerus));
            Vec forearm=unit(x*(-.104+.27*sweep)+f*sin(lower)-u*cos(lower));
            Vec current=unit(wrist-elbow);
            elbow=shoulder+unit(unit(elbow-shoulder)*(1.-grab)+arm*grab)*.29;
            wrist=elbow+unit(current*(1.-grab)+forearm*grab)*.25;
            double elevation=mix(-1.25,pitch+.054,raise)+.014*motion*weight;
            aim=unit(f*cos(elevation)+u*sin(elevation)+x*(.22*sweep-.044*raise));
        }
        const auto& trackedHand=tracked.hands[side==1?0:1];
        bool hasHand=vr && trackedHand.valid;
        if (hasHand) {
            // Wrist and eye poses use the same metres and time sample.
            // The scaled seat transform is applied once at the end.
            Vec eye=peer.ownEyes ? chart.toLocal(peer.eyeAnchor) :
                (atBench ? pose.floor.origin+u*(.876*std::max(.01,peer.vehicleScale>0.?peer.vehicleScale:1.)) :
                 root+u*(1.68-peer.eyeDrop()))+chart.axes.local(tracked.offset);
            wrist=eye+chart.axes.local(trackedHand.wrist);
            if (atBench && peer.vehicleScale>0.)
                wrist=pose.floor.origin+(wrist-pose.floor.origin)/peer.vehicleScale;
            elbow=elbowFor(shoulder,wrist,lateral*s,spine,forward);
            aim=chart.axes.local(trackedHand.axes.y)*-1.;
        }
        auto sleeve=[&](double t,double r,double d,double light=1.) {
            Vec center=t<1.? wrist+(elbow-wrist)*t : elbow+(shoulder-elbow)*(t-1.);
            if(t>.64 && t<1.36) {
                double q=(t-.64)/.72;
                center=elbow+((wrist-elbow)*((1.-q)*(1.-q))+(shoulder-elbow)*(q*q))*.36;
            }
            double fullness=male ? .007*smooth(.2,1.4,t) : 0.;
            return Knot{center,r+fullness,d+fullness,light};
        };
        // Use one continuous raglan sleeve. Folds run diagonally inward
        // toward the crook of the elbow, with a dark woven outer panel.
        Vec armRise=unit(shoulder-elbow);
        double raisedArm=std::max(swim.amount,.78*(1.-smooth(.14,.82,dot(spine,armRise))));
        Vec cap=unit(GroundPose::blend(spine,armRise,raisedArm));
        model.material=1;
        if (!coat) {
            model.section(-1);
            bareArm(model,peer,lateral,wrist,elbow,shoulder);
            model.section(cloth::Shirt);
            model.material=1.125;
            Vec guide=fabs(dot(armRise,lateral))>.91 ? forward : lateral;
            model.cord(shirt,guide,{
                sleeve(1.52,.047,.05,.65),sleeve(1.515,.054,.057,.93),
                sleeve(1.525,.055,.058),sleeve(1.565,.055,.059),
                sleeve(1.72,.059,.063),sleeve(1.88,.061,.067),
                sleeve(2.,.058,.066),
                {shoulder+cap*.015-lateral*(s*.004),.054,.062},
                {shoulder+cap*.026-lateral*(s*.009),.046,.056},
                {shoulder+cap*.034-lateral*(s*.015),.035,.045},
                {shoulder+cap*.04-lateral*(s*.021),.021,.031},
                {shoulder+cap*.044-lateral*(s*.028),.001,.001}},24);
        } else model.cord(shell,lateral,{sleeve(.01,.037,.04,.66),sleeve(.11,.043,.049,.86),
            sleeve(.137,.053,.059,1.06),sleeve(.19,.059,.063),
            sleeve(.232,.054,.058),sleeve(.321,.055,.06),sleeve(.475,.058,.064),
            sleeve(.586,.059,.065),sleeve(.692,.062,.068),sleeve(.763,.065,.068),
            sleeve(.839,.057,.062),sleeve(.916,.064,.07),
            sleeve(.99,.059,.066),sleeve(1.063,.062,.068),
            sleeve(1.131,.065,.064),sleeve(1.21,.062,.066),
            sleeve(1.316,.062,.068),sleeve(1.516,.066,.072),
            sleeve(1.69,.07,.078),sleeve(1.817,.069,.077),
            sleeve(1.92,.066,.076),sleeve(2.,.063,.071),
            {shoulder+cap*.018-lateral*(s*.005),.059,.067},
            {shoulder+cap*.032-lateral*(s*.011),.052,.061},
            {shoulder+cap*.042-lateral*(s*.019),.04,.051},
            {shoulder+cap*.049-lateral*(s*.028),.024,.034},
            {shoulder+cap*.053-lateral*(s*.036),.001,.001}},24,
            [&](Vec& p,double& shade,int j,double a,double b,Vec& dye){
                double out=a*s;
                // Creases converge at the wrist and elbow. Keep the
                // outside of the loaded elbow taut as the arm flexes.
                double tuck=sin(4.8*out-2.7*b+2.02*j+.7*s);
                double stress=smooth(5.,9.,j)*(1.-smooth(14.,17.,j));
                double fold=tuck*((j>=2 && j<=6?.003:0.)+stress*(.0038+.0019*b));
                if (j<=6) p.y+=.013*out-.009*b+.003*tuck;
                if (j>=7 && j<=15) p.y+=.006*out*sin(1.22*j)+.005*b;
                if (j>=16 && j<=21) {
                    double slack=1.-smooth(17.,21.,j);
                    p.y+=(.016*b-.012*out)*slack;
                    p.x-=.006*s*b*slack;
                    fold+=.0024*sin(4.1*out-4.3*b+1.27*j)*slack;
                }
                p.x+=a*fold;
                p.z+=b*fold;
                if (j<=1) dye=storm;
                if (j>=6 && j<=14 && b<-.28) dye=shell+(storm-shell)*(.82*stress);
                if (j>=3 && j<=18 && out<-.64) dye=shell*.78;
                shade*=.94+.11*out+.032*b+15.*fold;
                if (j>=18) shade*=1.-.29*smooth(.24,.8,-out);
            });
        if (coat && !lowDetail) {
            // The tab sits over the outside wrist. A bias-cut cuff
            // follows the forearm, leaving the glove free to rotate.
            Vec upArm=unit(elbow-wrist), alongCuff=unit(cross(upArm,lateral));
            Basis cuff{wrist,cross(alongCuff,upArm),upArm,alongCuff};
            model.cord(storm,upArm,{{cuff.at(.01*s,.019,-.043),.011,.004},
                {cuff.at(.041*s,.029,-.031),.012,.005},
                {cuff.at(.048*s,.034,.003),.011,.005},
                {cuff.at(.034*s,.031,.038),.008,.004}},6);
            model.material=6;
            model.form(cuff.shifted(.051*s,.034,.002),brass,
                {{-.006,.002,.002},{0,.004,.007},{.006,.002,.002}},8);
        }

        model.section(cloth::Gloves);
        if (draw>=.21) {
            light=torchGrip(model,peer,wrist,hasHand ? chart.axes.local(trackedHand.axes.x) : x,aim);
            continue;
        }
        // A naturally pronated hand. Index through little finger have
        // progressively more curl and the thumb opposes them at the palm.
        model.material=gloves ? 3 : 4;
        if(steering && !hasHand) {
            drivingHand(model,grip,wrist,handTint);
            continue;
        }
        Vec handUp=unit(elbow-wrist+spine*(.028+.051*rest)+forward*.011);
        if (pose.down>0.) handUp=unit(GroundPose::blend(handUp,palm,pose.down));
        if (swim.amount>0.) handUp=unit(GroundPose::blend(handUp,unit(elbow-wrist-forward*.036),swim.amount));
        Vec handFront=unit(cross(handUp,lateral)-lateral*(s*(.239+.085*relax+.073*idle)));
        Vec handRight=unit(cross(handFront,handUp));
        if (brace>0.) {
            Vec uphill=unit(f-ground*dot(f,ground));
            handUp=unit(GroundPose::blend(handUp,uphill*(-1.),brace));
            Vec palmOut=GroundPose::blend(handRight,ground*s,brace);
            handRight=unit(palmOut-handUp*dot(palmOut,handUp));
        }
        if (swim.amount>0.) {
            // Present the broad palm on the pull, then feather the
            // hand through recovery as the elbow rises.
            double turn=swim.amount*(1.08+.29*s*cos(swim.phase-.86));
            handRight=handRight*cos(turn)+cross(handUp,handRight)*(s*sin(turn));
        }
        if (hasHand) {
            handUp=chart.axes.local(trackedHand.axes.y);
            handRight=chart.axes.local(trackedHand.axes.x);
        }
        Basis hand{wrist,handRight,handUp,cross(handUp,handRight)};
        if (isolate==cloth::Gloves) {
            // Lay the pair side by side, leather tabs toward the viewer.
            handUp=unit({.18*s,1,0});
            handRight={0,0,-s};
            hand={{.077*s,.17+.009*s,0},handRight,handUp,cross(handUp,handRight)};
        }
        Vec glove=handTint;
        model.form(hand,glove,{{-.109,.012,.029,-.002},{-.092,.018,.041,-.001},
            {-.079,.021,.042},{-.064,.022,.044,.003},{-.041,.021,.039,.005},
            {-.028,.02,.035,.002},{-.012,.019,.031},{.017,.025,.032},
            {.034,.024,.029},{.036,.022,.027},{.033,.018,.024,0,0,.47},
            {.016,.017,.023,0,0,.42}},lowDetail?12:16,.126,
            [&](Vec& p,double& light,int j,double a,double b,Vec& dye){
                if(!gloves) {
                    if (!coat && j>=6) {
                        double taper=smooth(5.,8.,j);
                        p.x*=1.-.275*taper;
                        p.z*=1.-.235*taper;
                        light=1.;
                    }
                    return;
                }
                double out=a*s;
                if(j>=2 && j<=5) {
                    p.y+=.006*b*b-.003*b;
                    if (out<-.38) dye=glove*.69;
                    if (out>.61) dye=glove*1.18+gloveTab*.22;
                    if (j==2 || j==5) light*=.76;
                }
                if(j>=7) dye=glove*.73;
            });
        if(lowDetail) {
            model.form(hand,glove,{{-.166,.008,.019,-.003,-.027*s},
                {-.141,.015,.033,0,-.013*s},{-.089,.018,.04}},8);
        } else {
            for(int k=0;k<4;k++) {
                double z=.03-.02*k, r=.0108-.0006*k;
                if (hasHand) {
                    // Flex each phalanx about the knuckle line. Grip curls
                    // the last three fingers, trigger controls the index.
                    double curlAmount=trackedHand.curl[k+1];
                    double length=(k==1?.075:.069)-.019*smooth(1.,3.,k);
                    double fan=(1.42-k)*(.041+.21*trackedHand.spread)*(1.-curlAmount);
                    auto phalanx=[&](double t) {
                        return (hand.vertical*(-cos(t))+hand.right*(-s*sin(t))+hand.front*fan)*length;
                    };
                    Vec start=hand.at(.001*s,-.093,z);
                    Vec a=start+phalanx(.06+.058*k+1.11*curlAmount)*.46;
                    Vec b=a+phalanx(.14+.068*k+2.32*curlAmount)*.32;
                    Vec c=b+phalanx(.20+.084*k+3.15*curlAmount)*.22;
                    model.cord(glove,hand.front,{{hand.at(.001*s,-.077,z),r,r*1.31},
                        {start,r,r*1.13},{a,r*.96,r*1.05},{b,r*.88,r},
                        {c,r*.74,r*.84},{c+(c-b)*.28,r*.46},{c+(c-b)*.43,.0006}},9);
                    continue;
                }
                double tip=.167+(k==1?.008:0.)-.022*smooth(1.,3.,k)-.033*run*(1.-brace);
                double curl=(.023+.006*k+.018*run+.003*idle)*(1.-.67*swim.amount)*(1.-.49*brace);
                model.cord(glove,hand.front,{
                    {hand.at(.002*s,-.076,z),r,r*1.35},
                    {hand.at(.005*s,-.104,z),r,r*1.23},
                    {hand.at(-(.003+.02*run)*s,-tip+.017-.02*run,z+.003),r,r*1.18},
                    {hand.at(-curl*s,-tip+.002,z+.004),r*.91,r},
                    {hand.at(-(curl+.007)*s,-tip+.005+.019*run,z+.005),r*.53,r*.58},
                    {hand.at(-(curl+.009)*s,-tip+.007+.019*run,z+.005),.0006,.0006}},8,
                    [&](Vec&,double& light,int j,double,double b) {
                        if(gloves) light*=(j==1?.78:1.)*(.96+.12*s*b);
                    });
            }
            if(gloves) {
                // Follow the whole wrist rather than letting a flat
                // leather tab cut through the back of the hand.
                model.form(hand,gloveTab,{{-.024,.02,.035,0,0,.69},
                    {-.021,.023,.036,0,0,1.13},{-.007,.023,.035},
                    {-.004,.021,.033,0,0,.69}},16,.105);
                model.cord(gloveTab,handUp,{{hand.at(.016*s,-.014,-.025),.009,.003},
                    {hand.at(.024*s,-.014,-.008),.009,.003},
                    {hand.at(.024*s,-.014,.008),.008,.003},
                    {hand.at(.022*s,-.014,.015),.004,.002}});
                for(double v:{-.014,0.,.014}) {
                    double knuckleArc=4.8*v*v;
                    model.cord(glove*1.29,hand.front,{{hand.at((.019-knuckleArc)*s,-.078,v),.0007},
                        {hand.at((.0225-knuckleArc)*s,-.063,v+.001),.0016},
                        {hand.at((.021-knuckleArc)*s,-.041,v+.003),.0008}},4);
                }
                model.material=6;
                model.form(hand.shifted(.026*s,-.014,.006),brass*.89,
                    {{-.004,.0007,.001},{0,.002,.004},{.004,.0007,.001}},8);
                model.material=3;
            }
        }
        if (hasHand) {
            double t=trackedHand.curl[0];
            model.cord(glove,handRight,{{hand.at(-.006*s,-.032,.021),.018},
                {hand.at(-(.016+.009*t)*s,-.055,.043),.016},
                {hand.at(-(.021+.018*t)*s,-.071,.063-.025*t),.014},
                {hand.at(-(.022+.022*t)*s,-.09,.074-.053*t),.011},
                {hand.at(-(.02+.024*t)*s,-.096,.077-.064*t),.005}},10);
        } else model.cord(glove,handRight,{{hand.at(-.005*s,-.035,.023),.016},
            {hand.at(-.021*s,-.066,.044),.015},
            {hand.at(-.033*s,-.087,.047),.012},
            {hand.at(-.039*s,-.106,.04),.009},
            {hand.at(-.038*s,-.109,.037),.004}},8);
    }

    model.section(cloth::Pants);
    if (model.isolate==cloth::Pants) {
        // The jacket normally hides the waist. Close the seat and fold
        // the waistband inward when the trousers are shown on their own.
        model.material=2;
        const auto waist=m.vertices.size();
        model.form(body,denim,{{.894,.189,.126,-.008},{.944,.173,.118,-.006},
            {.973,.16,.109,-.003,0,.79},{.984,.163,.112},{1.011,.158,.107},
            {1.016,.156,.106},{1.014,.147,.097,0,0,.56},{.935,.128,.089,0,0,.23}},legSides,.16);
        // Both sweeps use the same angular samples. Share the join
        // normals and material coordinates to avoid a horizontal line.
        auto across=m.vertices[hipRing[1]+legSides].uv.x/m.vertices[waist+legSides].uv.x;
        auto rise=m.vertices[hipRing[1]-legPitch].uv.y+.053f-m.vertices[waist].uv.y;
        for(size_t i=waist;i<m.vertices.size();++i) {
            m.vertices[i].uv.x*=across;
            m.vertices[i].uv.y+=rise;
        }
        for(int i=0;i<=legSides;++i) {
            if(i<=legSides/4 || i>=3*legSides/4) m.vertices[hipRing[1]+i]=m.vertices[waist+i];
            if(i>=legSides/4 && i<=3*legSides/4) m.vertices[hipRing[0]+i]=m.vertices[waist+i];
            if(i==legSides/4 || i==3*legSides/4) {
                auto& a=m.vertices[hipRing[0]-legPitch+i];
                auto& b=m.vertices[hipRing[1]-legPitch+i];
                a.normal=b.normal=unit(Vec(a.normal)+Vec(b.normal));
            }
        }
        model.cord(denim*.59,lateral,{{body.at(.016,1.012,.105),.003},
            {body.at(.016,.969,.11),.003},{body.at(.016,.921,.12),.003},
            {body.at(.012,.894,.121),.003},{body.at(-.004,.881,.12),.002}});
        for(double hand:{-1.,1.}) {
            model.cord(denim*1.15,lateral,{{body.at(.079*hand,.957,.098),.009,.005},
                {body.at(.076*hand,.975,.102),.011,.006},
                {body.at(.073*hand,1.011,.1),.011,.006},
                {body.at(.072*hand,1.015,.096),.01,.004}});
            model.cord(denim*.71,spine,{{body.at(.097*hand,.97,.094),.004},
                {body.at(.121*hand,.943,.089),.004},
                {body.at(.142*hand,.921,.08),.004},
                {body.at(.159*hand,.91,.071),.004},
                {body.at(.175*hand,.9,.052),.004},
                {body.at(.181*hand,.89,.03),.002}});
        }
        model.material=6;
        model.form(body.shifted(0,.997,.11),brass,
            {{-.008,.001,.001},{-.006,.007,.003},{0,.008,.003},
             {.006,.007,.003},{.008,.001,.001}},8);
    } else if (legPose.down>0.) {
        model.material=2;
        model.form(body.shifted(0,.929,0),denim*.83,
            {{-.119,.073,.072,-.024},{-.099,.134,.095,-.024},
             {-.055,.171,.122,-.012},{.011,.178,.117},
             {.063,.155,.096},{.092,.113,.073}},16,.12,
            [&](Vec& p,double&,int,double,double){p=p*legPose.down;});
    }
    model.section(coat ? cloth::Jacket : cloth::Shirt);
    // Fit the front placket, underarm inserts and pockets to the same
    // changing cross sections as the shell, including the raised hem.
    model.material=1;
    const std::initializer_list<Slice> cut={
        {.812,.179,.124,-.012,0,.56},{.822,.2,.152,-.012,0,.73},
        {.832,.205,.154,-.012,0,1.04},{.862,.201,.148,-.009},
        {.904,.195,.138,-.006},{.952,.182,.131,-.003},
        {.974,.176,.129,-.003},{.993,.168,.119,-.003,0,.76},
        {1.021,.159,.114,-.004,0,.88},{1.039,.16,.125,-.002,0,1.07},
        {1.05,.151,.117,-.003,0,.88},{1.072,.15,.111,-.001},
        {1.091,.147,.108,.002},{1.128,.149,.112,.005},
        {1.153,.153,.12,.008},{1.19,.161,.129,.014},
        {1.224,.172,.135,.018},{1.255,.177,.14,.018},
        {1.285,.178,.137,.015},{1.301,.178,.132,.013},
        {1.332,.181,.117,.009},{1.359,.182,.11,.002},
        {1.388,.17,.101,-.004},{1.403,.133,.089,-.005},{1.41,.056,.058}};
    auto sculpt=[&](Vec& p,double& shade,int row,double a,double b,Vec& dye) {
        if (male) {
            // Grade the pattern before pinning on the pockets, straps and
            // zip. The yoke widens, then turns in to the same shirt collar.
            double waist=smooth(.86,1.053,p.y);
            double chest=smooth(1.08,1.34,p.y);
            double collar=1.-smooth(1.389,1.41,p.y);
            p.x+=a*(-.009+.024*waist+.018*chest)*collar;
            p.y-=.004*a*ease*smooth(1.31,1.39,p.y)*collar;
            p.z+=b*.009*waist*collar;
            p.z-=.023*smooth(1.12,1.247,p.y)*(1.-smooth(1.26,1.346,p.y))*std::max(0.,b);
        } else p.x+=a*fittedWidthOffset(p.y);
        double curl=sin(13.*a+2.*b+p.y*4.21);
        double pinch=sin(a*8.+p.y*32.)*sin(b*3.-p.y*14.);
        if(row<7) {
            double drop=(7.-row)/7.;
            double rear=smooth(.08,.88,-b);
            double pleat=sin(12.3*a+.76*row+1.24*weight+.84*reachPhase);
            p.y+=(.039*b+.006*curl+.01*a)*drop;
            if (coat) {
                p.y-=rear*drop*(.014*smooth(0.,.41,std::abs(a))-.003);
                p.z-=rear*drop*(.012+.008*pleat+.014*motion);
                p.x+=.005*pleat*a*drop;
                // Retain enough ease over the raised knee and seat.
                p.y-=.013*scramble*rear*drop;
                shade+=.093*pleat*rear;
            }
            p.z+=.004*curl+drape(p.x,p.y);
            if (row<2) dye=storm;
        } else if(row<16) {
            double tuck=sin(row*2.23+a*5.);
            p.y+=.014*a*b+.006*tuck+.003*curl;
            p.x+=.005*pinch;
            p.z+=.005*tuck+.003*pinch;
            shade+=.075*tuck+.075*pinch;
        } else if (row<22) {
            p.y+=.013*a*a-.013*b+.004*a;
            p.z+=.004*curl+.005*breath*std::max(0.,b);
        }
        if (coat && row>=20 && !peer.ownEyes) {
            // Recess the shell under the visible shirt inside the open V.
            double opening=(1.-smooth(.031,.089,fabs(p.x)))*smooth(19.,21.,row);
            p.z-=.035*opening*smooth(-.25,.64,b);
            p.y-=.032*opening;
            p.y+=.01*smooth(.09,.14,fabs(p.x))*smooth(21.,23.,row);
        }
        if(row<12 && pose.down>0.) {
            double knee=pose.kneel?1.-smooth(-.43,.39,a):1.;
            double tuck=pose.down*(1.-smooth(.84,1.077,p.y))*smooth(-.53,.82,b);
            p.y+=tuck*(.068+.096*knee-.036*pose.curl);
            p.z+=tuck*.027;
        }
        if (row<=18 && row>6 && fabs(a)>.91) dye=storm;
        double occlusion=(peer.outfit&64) ? .29 : .092;
        shade*=.96+.048*curl-occlusion*smooth(.48,.98,-b)*smooth(.849,1.02,p.y);
    };
    if (coat) model.form(body,shell,cut,32,.053,sculpt);
    if (!coat || !peer.ownEyes) tShirt(model,body,peer,shirt,breath);
    // Close the collar with a folded lining where the first-person
    // camera omits the neck and head.
    if (peer.ownEyes) {
        model.form(body,coat?hood:shirt,{{1.38,.101,.084},{1.406,.093,.077},
            {1.418,.078,.067,0,0,.96},{1.42,.065,.055,0,0,.75},
            {1.415,.045,.042,0,0,.66},{1.414,.001,.001,0,0,.56}},28);
    }
    auto seam=[&](int row,double a,double extra=.004) {
        auto shape=cut.begin()[row];
        double b=sqrt(std::max(0.,1.-a*a));
        Vec local{shape.width*a*(1.+.053*b*b),shape.y,shape.z+shape.depth*b*(1.+.053*a*a)};
        Vec color;
        double light=1.;
        sculpt(local,light,row,a,b,color);
        return body.at(local.x+extra*a,local.y,local.z+extra*b);
    };
    model.section(-1);
    model.material=4;
    // A gradual taper and the two oblique neck muscles soften the line
    // between the crew neck and the jaw as the head turns.
    if (!peer.ownEyes) model.form(body,skin,{{1.37,.068,.067,0,0,.81},{1.42,.055,.056,.002,0,.90},
        {1.447,.048,.051,.003,0,.94},{1.469,.044,.048,.005,0,.97},
        {1.49,.043,.047,.008,0,.84},{1.51,.044,.048,.011,0,.76},
        {1.536,.051,.056,.015,0,.76},{1.568,.06,.066,.018,0,.77}},40,0.,
        [male](Vec& p,double& light,int,double a,double b) {
            double rise=smooth(1.406,1.54,p.y);
            double x=(fabs(a)-.19-.72*rise)/.22;
            double muscle=exp(-x*x)*smooth(.04,.46,b);
            if (male) {
                double thickness=smooth(1.411,1.46,p.y)*(1.-smooth(1.52,1.57,p.y));
                p.x+=.011*a*thickness;
                p.z+=.007*b*thickness;
            }
            p.x+=.0022*muscle*a;
            p.z+=.0028*muscle*b;
            light*=.963+.055*muscle;
        });
    model.section(coat ? cloth::Jacket : cloth::Shirt);
    if (coat) {
        model.material=1;
        model.cord(storm,lateral,{{seam(1,.014),.009,.005},{seam(3,.017),.009,.005},
            {seam(5,.027),.009,.005},{seam(8,.034),.009,.005},{seam(9,.031),.009,.005},
            {seam(11,.035),.009,.005},{seam(13,.025),.009,.005},{seam(15,.017),.009,.005},
            {seam(17,.02),.009,.005},{seam(19,.034),.009,.005},{body.at(.009,1.32,.138),.008,.004}});
        if (!lowDetail) {
            model.cord(shell*.63,lateral,{{seam(2,.014,.009),.0018},
                {seam(5,.027,.009),.0018},{seam(8,.034,.009),.0018},
                {seam(9,.031,.009),.0018},{seam(11,.035,.009),.0018},
                {seam(13,.025,.009),.0018},{seam(15,.017,.009),.0018},
                {seam(17,.02,.009),.0018},{seam(19,.034,.009),.0018}},4);
            auto slider=[&](Vec top,Vec bottom) {
                Vec width=unit(cross(forward,top-bottom));
                Vec lower=bottom+forward*.001;
                Vec high=top+forward*.003;
                model.material=6;
                model.cord(brass,width,{{top-forward*.006,.005,.005},
                    {high,.006,.004},{high-spine*.005,.004,.004}});
                model.cord(brass*.89,forward,{{high,.0018},
                    {lower+width*.0035,.0018},{lower-width*.0035,.0018},{high,.0018}},4);
            };
            slider(body.at(.009,1.32,.149),body.at(.008,1.292,.16));
            // Keep the two hand pockets clear of the central zip.
            for (int side:{-1,1}) {
                double s=double(side);
                model.material=1;
                model.cord(storm,lateral,{{seam(2,.37*s),.006},
                    {seam(3,.466*s),.009},{seam(4,.624*s),.009},
                    {seam(5,.761*s),.008},{seam(6,.792*s),.004}});
                slider(seam(5,.76*s,.013),seam(4,.657*s,.014));
            }
        }
        openHood(model,body,peer,hood);
    }
    model.section(cloth::Back);
    if (peer.outfit&64) {
        model.material=3;
        Vec packUp=unit(spine+lateral*(.026*weight+.019*ease)-forward*(.043+.018*motion));
        Vec packRight=unit(cross(forward+lateral*(.027*stride),packUp));
        Vec packBase=body.at(-.002+.006*weight,1.113-.007*motion-.009*stride*weight,-.185-.012*run);
        Basis pack{packBase,packRight,packUp,cross(packUp,packRight)};
        addRucksack(model,pack,colors);
        const bool dyed=wardrobeIndex(colors,cloth::Back)!=0;
        const PackTrim trim=dyed ? packTrim(fabric(colors,cloth::Back,saddle)) :
            PackTrim{leather,saddle,lining};
        // The padded shoulder harness makes a continuous loop from the
        // top of the load to its hip belt. Anchor the adjusting webbing
        // directly to the moving backpack.
        for (int i:{-1,1}) {
            auto at=[&](double a,double b,double c) {
                return body.at((a+(male?.016:fittedWidthOffset(b)))*i,b,c);
            };
            model.material=3;
            model.cord(trim.leather,lateral,{{pack.at(.096*i,.117,.027),.026,.011},
                {at(.117,1.297,-.153),.027,.012},{at(.145,1.376,-.079),.026,.013},
                {at(.142,1.401,-.022),.026,.014},{at(.131,1.397,.052),.024,.013},
                {seam(21,.663*i,.012),.024,.013},{seam(19,.648*i,.012),.022,.013},
                {seam(17,.652*i,.012),.022,.012},{seam(15,.747*i,.011),.021,.01},
                {seam(13,.934*i,.011),.019,.01},{at(.162,1.079,-.042),.014,.009},
                {pack.at(.128*i,-.098,.012),.014,.009}},8);
            if (!lowDetail) {
                // A second layer of thinner leather passes through the
                // brass adjuster, with an exposed edge on either side.
                auto strap=[&](int row,double a) {
                    return seam(row,a*i,.012)+forward*.014;
                };
                model.cord(trim.webbing,lateral,{{at(.143,1.408,-.042),.011,.003},
                    {at(.142,1.415,-.022),.013,.004},{at(.131,1.409,.059),.014,.004},
                    {seam(21,.663*i,.012)+forward*.011+spine*.009,.014,.004},
                    {strap(19,.648),.014,.004},{strap(17,.652),.014,.004},
                    {strap(15,.747),.012,.003},{seam(14,.83*i,.013),.008,.002}},12);
                model.material=6;
                Vec top=strap(17,.652), bottom=strap(15,.747);
                Vec across=unit(cross(forward,top-bottom));
                auto grip=[&](bool upper,double bias) {
                    return top+(bottom-top)*(upper?.02:.47)+forward*.005+across*bias;
                };
                model.cord(brass,forward,{{grip(false,-.02),.0034},{grip(false,.02),.0035},
                    {grip(true,.02),.0035},{grip(true,-.02),.0035},{grip(false,-.02),.0034}});
                model.cord(brass,lateral,{{grip(false,0),.0022},{grip(true,0),.0024}});
            }
        }
        model.material=3;
        // Curved waist harness tracks the darted shell and sits in
        // the gap between the lower pockets and the climbing pack.
        model.form(body,trim.lining,{{.977,.181,.135},{.982,.186,.14},
            {1.007,.18,.136},{1.013,.169,.129}},24,.08,
            [male](Vec& p,double&,int,double a,double b) {
                if (male) { p.x+=.012*a; p.z+=.008*b; }
                else p.x+=a*fittedWidthOffset(p.y);
                p.y-=.012*b+.007*a;
            });
        model.form(body.shifted(.022,.982,male?.147:.139),trim.webbing,{{-.018,.029,.008},
            {-.014,.034,.011},{.017,.035,.011},{.021,.031,.008}},8,.35);
        if(!lowDetail) {
            model.material=6;
            Basis buckle=body.shifted(.021,.982,male?.159:.151);
            model.cord(brass,forward,{{buckle.at(-.022,-.013,0),.0035},
                {buckle.at(.022,-.013,0),.0035},{buckle.at(.022,.013,0),.0035},
                {buckle.at(-.022,.013,0),.0035},{buckle.at(-.022,-.013,0),.0035}});
            model.cord(brass,spine,{{buckle.at(-.005,0,.002),.003},
                {buckle.at(.025,0,.003),.003}});
        }
    }
    model.section(-1);
    if (isolate>=0 && isolate!=cloth::Hat) return light;
    Vec headUp=u,headRight=x,headFront=f;
    if (pose.down>0.) {
        headUp=unit(GroundPose::blend(u,spine+forward*(.048+.088*pose.curl),pose.down));
        headRight=unit(GroundPose::blend(x,lateral+forward*(.117*pose.curl),pose.down));
        headFront=unit(cross(headUp,headRight));
        headRight=cross(headFront,headUp);
        if (pose.curl>0.) {
            // The sleeping head settles onto the arm, independent of
            // camera pitch while orbiting the resting character.
            double pitch=std::clamp(dot(look,u),-.52,.48);
            headUp=unit(headUp+headFront*(pose.curl*pitch));
            headFront=cross(headUp,headRight);
        }
    }
    if (belted && steering) {
        // Undo the seated torso's forward lean, retaining chassis bank
        // and road grade. Only the head turns with the camera.
        auto aim=driverLook(peer.forward,peer.seatFront,unit(peer.foot));
        headRight=x*cos(aim.yaw)-f*sin(aim.yaw);
        Vec ahead=cross(u,headRight);
        headUp=unit(u-ahead*aim.rise);
        headFront=cross(headUp,headRight);
    }
    if(swim.amount>0.) swim.head(headUp,headRight,headFront,look);
    if (peer.ownEyes) {
        if (exhale) *exhale={chart.toLocal(peer.eyeAnchor)-u*.065,chart.axes.local(tracked.head.z)*-1.};
    } else {
        if (vr) {
            headUp=chart.axes.local(tracked.head.y);
            headRight=chart.axes.local(tracked.head.x);
            headFront=chart.axes.local(tracked.head.z)*-1.;
        }
        explorerHead(model,peer,body,headUp,headRight,headFront,lateral,forward,stride,weight,exhale);
    }
    if(pose.down>0.) pose.compress(m,firstVertex);
    if (atBench && peer.vehicleScale>0. && peer.vehicleScale!=1.) {
        // The seat contact already includes the hull scale. Scale just
        // this rider around it to keep grips and boots on the controls.
        const auto resize=[&](Vec p) {
            return pose.floor.origin+(p-pose.floor.origin)*peer.vehicleScale;
        };
        for (size_t i=firstVertex;i<m.vertices.size();++i)
            m.vertices[i].pos=resize(m.vertices[i].pos);
        if (light.power>0.) light.lens=resize(light.lens);
        if (exhale) exhale->mouth=resize(exhale->mouth);
    }
    return light;
}
HandLight traveler(Mesh& mesh, const Chart& chart, const Visitor& peer, bool lowDetail, BreathSource* exhale,
                   double steeringLock) {
    return dressTraveler(mesh,chart,peer,lowDetail,-1,exhale,steeringLock);
}

Mesh studioGear(int slot, uint32_t wardrobe) {
    Mesh mesh;
    Visitor peer{};
    peer.wardrobe=wardrobe;
    peer.movement=0.;
    peer.forward={0,0,-1};
    peer.foot={0,1,0};
    if (slot==cloth::Count) {
        Tailoring model{mesh,true};
        model.isolate=slot;
        peer.drawLight=1.;
        torchGrip(model,peer,{}, {1,0,0},peer.forward);
    } else {
        peer.outfit=1<<slot;
        if (slot==cloth::Jacket) peer.outfit|=1<<cloth::Shirt;
        dressTraveler(mesh,{{{1,0,0},{0,1,0},{0,0,1}},peer.foot},peer,false,slot);
    }
    return mesh;
}
} // namespace skybox
