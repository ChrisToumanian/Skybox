#include "forms.hpp"
#include <map>
#include <array>
namespace skybox {
namespace {
constexpr double tau = 6.283185307179586;
Vec pigment(Vec rgb) {
    return {5 + std::clamp(rgb.x, .0, .999), rgb.y, rgb.z};
}
Vec radial(double a) {
    return {cos(a), 0, sin(a)};
}
constexpr Vec up{0, 1, 0};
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
void oval(Mesh& m, Vec center, double r, double h, Vec color) {
    for (int i = 0; i < 5; i++) {
        double a = -tau * .25 + tau * i * .1, b = a + tau * .1;
        taper(m, center + up * (h * sin(a)), center + up * (h * sin(b)), r * cos(a), r * cos(b), color,
              9);
    }
}
// Cross sections in the traveler's horizontal plane. Share vertices along
// a fabric panel and start a fresh strip at a seam, cuff or hard brim.
struct Section {
    double y, width, depth, forward = 0;
};
void shape(Mesh& m, Vec center, Vec right, Vec upAxis, Vec front, Vec pigment,
           std::initializer_list<Section> rings, bool square = false) {
    static const auto rim = [] {
        std::array<Vec,12> result;
        for (int i=0;i<12;i++) result[i]=radial(tau*i/12.);
        return result;
    }();
    uint32_t base=uint32_t(m.vertices.size());
    for (auto p=rings.begin();p!=rings.end();++p) {
        auto& lo=p==rings.begin()? *p : p[-1];
        auto& hi=p+1==rings.end()? *p : p[1];
        for (int i=0;i<12;i++) {
            auto v=rim[i];
            if (square) {
                v.x*=1.38-.38*v.x*v.x;
                v.z*=1.38-.38*v.z*v.z;
            }
            auto point=[&](const Section& s) {
                return right*(v.x*s.width)+upAxis*s.y+front*(s.forward+v.z*s.depth);
            };
            Vec tangent=front*(v.x*p->depth)-right*(v.z*p->width);
            Vec normal=unit(cross(tangent,point(hi)-point(lo)));
            m.vertices.push_back({center+point(*p),normal,pigment,{}});
            uint32_t a=base+i,b=base+(i+1)%12;
            if (p+1!=rings.end()) m.indices.insert(m.indices.end(),{a,b,a+12,a+12,b,b+12});
        }
        base+=12;
    }
}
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
    ring(.18, .455, .117, .094, enamel);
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
    ring(.904, .913, .218, .211, bronze);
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
void traveler(Mesh& m, const Chart& chart, const Visitor& peer) {
    Vec origin = chart.toLocal(peer.foot);
    Vec u = chart.axes.local(unit(peer.foot)), look = chart.axes.local(peer.forward);
    Vec x = unit(cross(look,u)), f = unit(cross(u,x));
    double tilt = std::clamp(dot(look,u),-.56,.56);
    Vec headUp = unit(u-f*tilt);
    const bool coat=peer.outfit & 4;
    const Vec hide=pigment({.31,.185,.129}), edge=pigment({.49,.307,.183});
    const Vec brass=pigment({.979,.72,.34}), sole=pigment({.123,.101,.117});
    const Vec skin=pigment({.86,.55,.387}), hair=pigment({.194,.115,.098});
    const Vec scarf=pigment({.933,.805,.633}), neutral=pigment({.59,.536,.43});
    const Vec shirt=(peer.outfit & 2) ? scarf : neutral;
    const Vec jacket=coat ? pigment({.814,.294,.164}) : shirt;
    const Vec trim=coat ? pigment({.579,.181,.11}) : neutral;
    const Vec trousers=(peer.outfit & 16) ? pigment({.245,.254,.32}) : neutral;
    const double bob=.032*peer.movement*cos(2*peer.stride);
    const Vec body=origin+u*bob;
    // Flexible joints are overlapped under the cloth. The boot soles stay
    // at the ground plane through the planted half of each stride.
    for (int i : {-1,1}) {
        double swing=sin(peer.stride)*i*peer.movement;
        double lift=std::max(0.,cos(peer.stride)*i)*peer.movement;
        const Vec side=x*i;
        Vec hip=body+u*.918+side*.099;
        Vec knee=origin+u*(.50+bob*.5+lift*.086)+side*.103+f*(.142*swing+.025+.122*lift);
        Vec ankle=origin+u*(.105+.135*lift)+side*.105+f*(.294*swing);
        taper(m,hip,knee,.109,.075,trousers,10);
        taper(m,knee+u*.045,ankle,.079,.05,trousers,10);
        if (peer.outfit & 32) {
            shape(m,ankle,x,u,f,sole,{{-.105,.074,.144,.043},{-.079,.081,.149,.04}},true);
            shape(m,ankle,x,u,f,hide,{{-.08,.08,.149,.04},{-.04,.076,.144,.04},
                {.004,.07,.086},{.09,.073,.076},{.114,.057,.059}},true);
            taper(m,ankle+u*.066,ankle+u*.099,.079,.08,edge,10,true);
            for (double j : {-.01,.018,.046})
                taper(m,ankle+u*j+f*(.086-j*.4)-x*.04,ankle+u*j+f*(.086-j*.4)+x*.04,.005,.005,scarf);
        } else oval(m,ankle+f*.022-u*.036,.067,.069,neutral);

        Vec shoulder=body+u*1.334+side*.187-f*(swing*.033);
        Vec hand=shoulder-u*.567+side*.078-f*(swing*.221-.016);
        Vec elbow=(shoulder+hand)*.5-f*(.052+.03*std::abs(swing));
        Vec wrist=hand+(elbow-hand)*.19;
        oval(m,shoulder,.078,.078,jacket);
        taper(m,shoulder,elbow-u*.025,.082,.069,jacket,10);
        taper(m,elbow+u*.021,wrist,.072,.056,jacket,10);
        taper(m,wrist,wrist+u*.05,.059,.065,trim,10,true);
        taper(m,wrist+u*.034,wrist+u*.042,.067,.068,edge,10);
        auto glove=(peer.outfit&8)?sole:skin;
        oval(m,hand,.047,.081,glove);
        taper(m,hand+f*.038+u*.027,hand+f*.06-u*.026,.021,.014,glove,6,true);
    }
    auto torso=[&](Vec pigment,std::initializer_list<Section> rings) {
        shape(m,body,x,u,f,pigment,rings);
    };
    torso(jacket,{{.76,.186,.134},{.781,.228,.152},{.917,.216,.147},{1.075,.165,.114},
                  {1.154,.175,.128},{1.28,.206,.155,.013},{1.36,.214,.135},{1.411,.142,.103}});
    torso(trim,{{.773,.23,.153},{.8,.228,.155}});
    torso(hide,{{1.036,.184,.129},{1.073,.175,.123}});
    taper(m,body+u*1.076+f*.122,body+u*1.28+f*.17,.006,.006,brass);
    taper(m,body+u*.782+f*.156,body+u*1.073+f*.12,.007,.006,trim);
    torso(skin,{{1.36,.071,.075},{1.545,.076,.07}});
    if (coat) {
        // Folds of the hood and a small canvas pack with two buckled straps.
        torso(scarf,{{1.274,.12,.083,-.088},{1.355,.196,.145,-.047},
                     {1.403,.186,.165,-.014},{1.455,.126,.12},{1.46,.076,.079}});
        torso(shirt,{{1.371,.178,.174},{1.411,.164,.161},{1.44,.122,.133}});
        shape(m,body,x,u,f,hide,{{.928,.114,.046,-.211},{.952,.147,.081,-.21},
            {1.189,.15,.088,-.218},{1.262,.133,.068,-.211},{1.28,.116,.031,-.203}},true);
        shape(m,body,x,u,f,edge,{{1.133,.146,.075,-.237},{1.212,.154,.091,-.222},
            {1.268,.139,.083,-.211},{1.287,.114,.043,-.192}},true);
        for (int i : {-1,1}) {
            auto at=[&](double a,double b,double c){return body+x*(i*a)+u*b+f*c;};
            taper(m,at(.108,1.235,-.237),at(.161,1.405,-.056),.023,.022,hide);
            taper(m,at(.161,1.405,-.056),at(.155,1.349,.12),.023,.024,hide);
            taper(m,at(.155,1.35,.12),at(.142,1.155,.085),.024,.022,hide);
            taper(m,at(.079,.969,-.289),at(.079,1.239,-.308),.013,.014,hide);
            taper(m,at(.079,1.09,-.311),at(.079,1.122,-.314),.018,.017,brass,6,true);
            taper(m,at(.066,.895,.151),at(.153,.946,.105),.011,.011,trim,6);
        }
    }
    const Vec front=unit(cross(headUp,x)), head=body+u*1.479+headUp*.121;
    auto face=[&](double a,double b,double c){return head+x*a+headUp*b+front*c;};
    auto crown=[&](Vec pigment,std::initializer_list<Section> rings) {
        shape(m,head,x,headUp,front,pigment,rings);
    };
    crown(skin,{{-.128,.041,.045,.048},{-.101,.078,.084,.023},{-.04,.109,.111,.012},
                {.052,.113,.117},{.113,.094,.097},{.134,.046,.067}});
    crown(hair,{{-.129,.106,.061,-.075},{-.026,.128,.09,-.044},{.071,.129,.132,-.01},
                {.129,.106,.11},{.164,.061,.066},{.173,.002,.002}});
    for (int i : {-1,1}) {
        Vec eye=face(.045*i,-.004,.117);
        oval(m,eye,.009,.013,hair);
        taper(m,face(.021*i,.019,.12),face(.072*i,.025,.095),.005,.006,hair,6);
        taper(m,face(.089*i,.088,.067),face(.115*i,-.087,.054),.036,.018,hair);
    }
    taper(m,face(0.,.004,.118),face(0.,-.046,.135),.009,.014,skin,6,true);
    taper(m,face(-.025,-.074,.115),face(.025,-.074,.115),.006,.006,trim);
    // Irregular locks swing slightly at the shoulders.
    for (int j=-4;j<=4;j++) {
        double a=j*.399, length=.162+.027*sin(7.48*j+.36);
        Vec root=face(.102*sin(a),.047,-.096*cos(a));
        Vec bend=face(.121*sin(a),-.09,-.116*cos(a));
        Vec tip=face(.162*sin(a+.065*sin(peer.stride)*peer.movement),-length,-.174*cos(a));
        auto tint=j%3 ? hair : pigment({.307,.164,.108});
        taper(m,root,bend,.049,.046,tint,8);
        taper(m,bend,tip,.046,.009,tint,8);
    }
    if (peer.outfit & 1) {
        const Vec felt=pigment({.748,.561,.376});
        crown(felt,{{.067,.127,.144},{.059,.233,.246},{.07,.247,.257},
                    {.083,.225,.239},{.083,.155,.166},{.177,.138,.137},
                    {.197,.122,.121},{.204,.089,.084},{.184,.041,.04},{.185,.001,.001}});
        crown(hide,{{.084,.157,.168},{.112,.154,.16}});
        taper(m,face(.156,.087,.008),face(.155,.113,.007),.014,.014,brass,6,true);
    }
}
} // namespace skybox
