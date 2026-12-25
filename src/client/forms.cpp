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

struct Tailoring {
    Mesh& mesh;
    bool detail;

    // Use the same angles at both levels of detail. The near model has
    // extra cross sections for the face, garment folds and hardware.
    template<class Ring>
    void sweep(Vec tint, int sides, int rows, Ring ring) {
        static const auto circle = [] {
            std::array<Vec,96> points;
            for (int i=0; i<96; ++i) points[i]=radial(tau*i/96.);
            return points;
        }();
        const auto first = uint32_t(mesh.vertices.size());
        for (int j=0; j<rows; ++j) {
            auto section = ring(j);
            for (int i=0; i<sides; ++i) {
                auto s = circle[i*(96/sides)];
                double light = 1;
                auto point = section(s.x,s.z,light);
                mesh.vertices.push_back({point,{},pigment(tint*light),{}});
            }
        }
        for (int j=0; j<rows; ++j) {
            auto start=first+j*sides;
            for (int i=0; i<sides; ++i) {
                auto a=start+i, next=start+(i+1)%sides, prev=start+(i+sides-1)%sides;
                auto at=[&](uint32_t k){return Vec(mesh.vertices[k].pos);};
                auto along=at(j+1<rows ? a+sides : a)-at(j ? a-sides : a);
                mesh.vertices[a].normal=unit(cross(at(next)-at(prev),along));
                if (j+1<rows)
                    mesh.indices.insert(mesh.indices.end(),{a,next,a+sides,a+sides,next,next+sides});
            }
        }
    }

    template<class Sculpt = Plain>
    void form(const Basis& axes, Vec tint, std::initializer_list<Slice> sections,
              int sides=16, double square=0, Sculpt sculpt={}) {
        if (!detail) sides=std::max(6,sides/2);
        sweep(tint,sides,int(sections.size()),[&](int j) {
            auto s=sections.begin()[j];
            return [&,s,j](double x,double z,double& light) {
                double a=x*(1.+square*z*z), b=z*(1.+square*x*x);
                Vec local{s.x+s.width*a,s.y,s.z+s.depth*b};
                light=s.light;
                sculpt(local,light,j,x,z);
                return axes.at(local.x,local.y,local.z);
            };
        });
    }

    void cord(Vec tint, Vec guide, std::initializer_list<Knot> path, int sides=6) {
        if (!detail) sides=4;
        sweep(tint,sides,int(path.size()),[&](int j) {
            auto p=path.begin()+j;
            const auto& a=p==path.begin()? *p : p[-1];
            const auto& b=p+1==path.end()? *p : p[1];
            Vec direction=unit(b.center-a.center);
            Vec normal=unit(cross(direction,guide));
            Vec right=cross(normal,direction)*p->width;
            Vec front=normal*(p->depth>0 ? p->depth : p->width);
            return [=](double x,double z,double& light) {
                light=p->light;
                return p->center+right*x+front*z;
            };
        });
    }
};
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
void traveler(Mesh& m, const Chart& chart, const Visitor& peer, bool lowDetail) {
    Tailoring model{m,!lowDetail};
    const Vec origin=chart.toLocal(peer.foot);
    const Vec u=chart.axes.local(unit(peer.foot)), look=chart.axes.local(peer.forward);
    const Vec x=unit(cross(look,u)), f=cross(u,x);
    const bool coat=peer.outfit&4, boots=peer.outfit&32, gloves=peer.outfit&8;
    const Vec leather{.393,.244,.17}, saddle{.555,.326,.184}, welt{.695,.443,.226};
    const Vec brass{.97,.744,.376}, rubber{.158,.126,.111}, lining{.239,.138,.104};
    const Vec skin{.90,.58,.405}, hair{.234,.139,.109}, flax{.914,.804,.631};
    const Vec shirt=(peer.outfit&2) ? Vec{.868,.792,.663} : Vec{.514,.487,.421};
    const Vec shell=coat ? Vec{.772,.297,.174} : shirt;
    const Vec facing=coat ? Vec{.527,.171,.106} : shirt*.74;
    const Vec denim=(peer.outfit&16) ? Vec{.277,.308,.37} : Vec{.448,.42,.36};
    const double motion=std::clamp(peer.movement,0.,1.);
    const double stride=sin(peer.stride)*motion, weight=cos(peer.stride)*motion;
    // Hip translation follows the weight-bearing leg. Shoulders turn
    // against the hips. A small forward lean keeps the pack over the feet.
    const double bob=-.019*cos(2*peer.stride)*motion;
    Vec sway=x*(-.019*weight+.006*(1.-motion));
    Vec hips=origin+u*bob+sway;
    Vec lateral=unit(x-f*(stride*.102+.033*(1.-motion)));
    Vec forward=cross(u,lateral);
    Vec spine=unit(u+forward*(.051+.095*motion)-x*(.023*weight));
    Basis body{hips+(u-spine)*.95,lateral,spine,cross(spine,lateral)};
    // The lower front of the coat follows the advancing thigh. Both the
    // pockets and the hidden trouser tops share this same seam.
    auto drape=[&](double a,double y) {
        return stride*.067*std::clamp(a/.116,-1.,1.)*(1.-smooth(.74,.985,y));
    };

    for (int side : {-1,1}) {
        const double swing=stride*side, lift=std::max(0.,weight*side);
        const double reach=.343*swing+.048*side*(1.-motion);
        Vec along=unit(f+x*(side*.108)), shoeAxis=cross(along,u);
        Vec tipUp=unit(u-along*(.12*swing-.19*lift));
        Basis foot{origin+x*(side*.105)+f*reach+u*(.115*lift+.017*std::abs(swing)),
                   shoeAxis,tipUp,cross(tipUp,shoeAxis)};
        Vec ankle=foot.at(0,.109,0);
        Vec knee=origin+u*(.496+.084*lift+bob*.46)+x*(side*.093)+sway*.54+
                 f*(.036+.17*reach+.103*swing+.153*lift);
        Vec hip=hips+u*.926+x*(side*.093)+f*(.034*swing);
        // One unbroken trouser surface from ankle to hip. Taper in at the
        // back of the knee and shape a calf under the draped cloth.
        auto leg=[&](double t,double width,double depth,double fore,double light=1.) {
            Vec p=t<1. ? ankle+(knee-ankle)*t : knee+(hip-knee)*(t-1.);
            Vec local=p-origin;
            return Slice{dot(local,u),width,depth,dot(local,f)+fore,dot(local,x),light};
        };
        model.form({origin,x,u,f},denim,{
            leg(-.05,.046,.058,0,.57),leg(.24,.059,.064,0,.67),leg(.32,.065,.074,0),
            leg(.35,.062,.073,-.003,.81),leg(.43,.069,.075,-.009,.92),
            leg(.61,.075,.083,-.012),leg(.77,.071,.076,-.01),leg(.89,.067,.069,-.001,.83),
            leg(.94,.071,.078,.004,1.09),leg(1.,.073,.078,.006),
            leg(1.08,.074,.077,.003,.94),leg(1.18,.079,.086,.003),
            leg(1.47,.09,.098,.004,1.03),leg(1.59,.093,.101,.003,.97),
            leg(1.73,.096,.104,.002,.83),leg(2.,.098,.112,0,.59)},12,.055,
            [&](Vec& p,double& shade,int j,double a,double b) {
                if(j==7 || j==8 || j==3) p.y+=.017*a*side-.006*b;
                shade*=.923+.074*b+.07*a*side;
                if (j<12) return;
                Vec offset=x*p.x+u*p.y+f*p.z+origin-body.origin;
                double level=dot(offset,spine), alongLeg=dot(offset,lateral);
                double acrossLeg=dot(offset,body.front), waist=smooth(.878,1.02,level);
                double width=.208-.062*waist;
                double inside=std::clamp(alongLeg,-width*.915,width*.915);
                double depth=(.135-.038*waist)*sqrt(1.-inside*inside/(width*width));
                double center=drape(inside,level)-.009;
                double inset=std::clamp(acrossLeg,center-depth,center+depth);
                Vec fit=(lateral*(inside-alongLeg)+body.front*(inset-acrossLeg))*smooth(.665,.735,level);
                p=p+Vec{dot(fit,x),dot(fit,u),dot(fit,f)};
            });
        if (boots) {
            model.form(foot,rubber,{{0,.056,.114,.046},{.008,.07,.133,.045},
                {.033,.074,.145,.049},{.043,.072,.146,.05}},16,.30,
                [](Vec& p,double&,int,double,double b){p.y+=.024*smooth(.61,1.,b);});
            model.form(foot,leather,{{.036,.071,.144,.051,0,.68},{.055,.074,.143,.05,0,1.15},
                {.077,.074,.135,.048,0,1.13},{.095,.072,.113,.03},
                {.13,.07,.084,.005,0,.79},{.179,.067,.078,-.003},
                {.213,.076,.078,0,0,.94},{.228,.073,.075,0,0,1.11},
                {.228,.058,.06,0,0,.55}},16,.22);
            model.form(foot,welt,{{.174,.071,.081,-.003},{.181,.072,.081,-.003},
                {.191,.071,.08,-.003}},12,.25);
            if (!lowDetail) {
                for(int j=0;j<4;j++) {
                    double y=.094+.021*j, d=.136-.018*j+.002*j*(j-3.);
                    double sign=j%2 ? 1. : -1.;
                    model.cord(flax,u,{{foot.at(-sign*.047,y,d-.013),.004},
                        {foot.at(0,y+.005,d),.004},{foot.at(sign*.047,y+.011,d-.017),.004}},4);
                }
                model.cord(saddle,shoeAxis,{{foot.at(0,.046,-.092),.014,.007},
                    {foot.at(0,.139,-.082),.014,.006},{foot.at(0,.22,-.081),.012,.005},
                    {foot.at(0,.247,-.07),.01,.004},{foot.at(0,.22,-.06),.009,.004}});
            }
        } else {
            model.form(foot,shirt*.76,{{.008,.04,.099,.038},{.037,.067,.13,.05},
                {.077,.061,.118,.048},{.115,.057,.064},{.17,.049,.052}},12);
        }

        // Round shoulder cap, flexed elbow, forearm taper and gathered cuff.
        Vec shoulder=body.at(.179*side,1.356,.001);
        Vec elbow=body.at(.237*side,1.089,-.048-.147*swing);
        Vec wrist=body.at(.252*side,.855+.083*swing*swing,.057-.277*swing+.028*side*(1.-motion));
        auto sleeve=[&](double t,double r,double light=1.) {
            Vec center=t<1.? wrist+(elbow-wrist)*t : elbow+(shoulder-elbow)*(t-1.);
            return Knot{center,r,r*1.057,light};
        };
        model.cord(shell,lateral,{sleeve(.025,.047,.67),sleeve(.17,.061,.79),
            sleeve(.23,.068,1.12),sleeve(.28,.064,.83),sleeve(.44,.065),
            sleeve(.68,.07),sleeve(.807,.069,.87),sleeve(.852,.074,1.05),
            sleeve(.93,.074,.92),sleeve(1.04,.072,.89),sleeve(1.31,.079),
            sleeve(1.69,.081),sleeve(1.89,.079,1.07),sleeve(2.,.07,1.08),
            {shoulder+spine*.038,.053,.062},{shoulder+spine*.057,.026,.031},
            {shoulder+spine*.061,.003,.003}},16);
        model.cord(facing,lateral,{sleeve(-.02,.041),sleeve(.005,.053),
            sleeve(.134,.06,1.16),sleeve(.164,.06),sleeve(.171,.052,.69)},12);
        if (coat) {
            model.cord(shell*.82,lateral,{sleeve(1.58,.084),sleeve(1.62,.085)},12);
            model.cord(welt,lateral,{sleeve(.078,.059),sleeve(.103,.059)},12);
        }
        Vec palmUp=unit(elbow-wrist+spine*.6), palmRight=unit(lateral+forward*(side*.31));
        Basis hand{wrist,palmRight,palmUp,cross(palmUp,palmRight)};
        Vec glove=gloves ? rubber : skin;
        model.form(hand,glove,{{-.164,.007,.015,.008},{-.148,.018,.039,.011},
            {-.119,.029,.044,.006},{-.088,.032,.046},{-.048,.032,.041},
            {-.015,.028,.037},{.022,.035,.038}},12,.17);
        model.cord(glove,palmRight,{{hand.at(-.011*side,-.044,.019),.021},
            {hand.at(-.022*side,-.08,.05),.017},{hand.at(-.036*side,-.106,.049),.009}});
        if (!lowDetail && gloves)
            model.form(hand,leather,{{-.048,.034,.044},{-.027,.034,.041}},12,.16);
    }

    // The shell has ease over the hips, a draw waist and a gently curved
    // back hem. Warm and cool folds are vertex tints in the same cloth.
    model.form(body,shell,{{.756,.174,.119,-.009,0,.52},{.769,.214,.159,-.012,0,.72},
        {.784,.222,.161,-.012,0,1.05},{.823,.217,.154,-.011},{.89,.212,.151,-.006},
        {.956,.19,.128,0,0,.95},{.99,.178,.127,0,0,1.08},{1.02,.168,.117,0,0,.68},
        {1.043,.159,.114,0,0,.74},{1.063,.166,.118,0,0,1.08},{1.083,.164,.119,.002},
        {1.107,.16,.115,.005,0,.88},{1.139,.169,.124,.008},
        {1.205,.18,.138,.012},{1.288,.19,.147,.015},{1.339,.197,.136,.009},
        {1.38,.195,.115},{1.406,.161,.099},{1.431,.079,.075}},24,.076,
        [&](Vec& p,double& shade,int row,double a,double b) {
            double wave=sin(12.*a+p.y*5.)*cos(8.*b-p.y*3.);
            if(row<5) p.y+=(.031*b+.008*wave+.006*a)*(5.-row)/5.;
            else if (row<13) p.y+=a*(.017+.013*b)+.006*wave;
            p.z+=.007*wave+drape(p.x,p.y);
            shade*=.94+.124*wave-.23*smooth(.54,1.,-b)*smooth(.87,1.08,p.y);
        });
    model.form(body,skin,{{1.36,.069,.072},{1.492,.057,.062,.005},
                          {1.577,.069,.07,.018}},16);
    if (coat) {
        model.form(body,leather,{{1.001,.18,.131},{1.014,.183,.135,0,0,1.25},
            {1.052,.179,.13},{1.057,.172,.122,0,0,.83}},24,.08);
        model.cord(facing,lateral,{{body.at(.004,.806,.153),.012,.006},
            {body.at(.002,.888,.152),.012,.006},{body.at(.005,1.018,.128),.012,.006},
            {body.at(.004,1.118,.129),.012,.006},{body.at(.004,1.242,.162),.012,.007},
            {body.at(.005,1.302,.168),.012,.007},{body.at(.008,1.373,.129),.013,.007}});
        if (!lowDetail) {
            model.form(body.shifted(.003,1.028,.135),brass,{{-.018,.03,.009},{.017,.03,.009}},8,.49);
            for (double side:{-1.,1.}) {
                auto hem=[&](double a,double y,double d){return body.at(side*a,y,d+drape(side*a,y));};
                model.cord(facing,lateral,{{hem(.055,.847,.144),.009},
                    {hem(.12,.892,.128),.011},{hem(.164,.941,.084),.01}});
                model.cord(brass,lateral,{{hem(.143,.914,.114),.005},
                    {hem(.148,.936,.108),.005}});
            }
        }
    }
    if (coat) {
        // Folded hood lies low over the pack. Shape the rolled edge by
        // hand to leave the neck and jaw clear when looking down.
        auto gather=[](Vec& p,double& shade,int j,double a,double b) {
            double t=sin(a*6.+j*.59);
            p.y+=.016*a*t+.014*b-.036*std::max(0.,-b);
            p.z+=.011*t;
            shade*=.91+.096*t;
        };
        model.form(body,flax,{{1.288,.089,.045,-.13,0,.51},{1.336,.157,.092,-.111,0,.82},
            {1.383,.185,.132,-.071},{1.401,.19,.164,-.047,0,1.08},
            {1.416,.178,.161,-.042,0,.81},{1.424,.177,.157,-.041},
            {1.458,.15,.134,-.031},{1.451,.098,.088,-.016,0,.64}},24,.044,gather);
        model.form(body,shirt,{{1.352,.089,.077,.057,0,.76},{1.369,.117,.114,.036},
            {1.395,.129,.119,.027,0,1.09},{1.406,.124,.107,.024,0,.83},
            {1.422,.122,.117,.022},{1.445,.121,.102,.011},
            {1.466,.093,.094,.006,0,.95},{1.458,.048,.05,.007,0,.67}},24,0.,
            [](Vec& p,double& shade,int j,double a,double b) {
                p.y+=a*.018-b*.018+sin(4.*a+.31*j)*.01;
                shade*=.93+.08*a-.07*cos(9.*a+.17*j);
            });
        Basis pack=body.shifted(.003,1.119,-.202);
        model.form(pack,leather,{{-.174,.114,.048,0,0,.72},{-.157,.144,.082},
            {-.098,.152,.089,0,0,1.12},{.043,.149,.085,0,0,.78},
            {.133,.142,.079},{.166,.124,.067},{.177,.043,.032}},16,.34);
        model.form(pack,saddle,{{.014,.134,.058,-.024,0,.53},{.022,.151,.073,-.025},
            {.036,.153,.078,-.023,0,1.09},{.086,.148,.09,-.009},
            {.147,.146,.09,.001},{.177,.112,.062,.006,0,1.06},
            {.184,.057,.046}},16,.31,[](Vec& p,double&,int j,double a,double b) {
                if(j<4) p.y+=(.041*a*a+.012*b)*(4.-j)/4.;
            });
        if (!lowDetail) {
            model.cord(welt,spine,{{pack.at(-.128,.056,-.075),.004},
                {pack.at(-.088,.03,-.097),.004},{pack.at(0,.02,-.103),.004},
                {pack.at(.088,.03,-.097),.004},{pack.at(.128,.056,-.075),.004}});
            model.form(pack.shifted(0,.079,-.096),leather,
                {{-.024,.005,.009},{0,.026,.01},{.024,.005,.009}},8);
            model.form(pack.shifted(0,.079,-.106),welt,
                {{-.012,.002,.004},{0,.013,.006},{.012,.002,.004}},8);
        }
        // Shoulder straps, flap keepers, and side bellows pockets.
        for (int i:{-1,1}) {
            auto at=[&](double a,double b,double c) { return body.at(a*i,b,c); };
            model.cord(leather,lateral,{{at(.103,1.236,-.221),.026,.011},
                {at(.123,1.301,-.165),.028,.012},{at(.165,1.395,-.094),.028,.013},
                {at(.163,1.425,-.024),.028,.014},{at(.155,1.417,.066),.026,.014},
                {at(.142,1.359,.113),.024,.011},{at(.132,1.285,.138),.023,.01},
                {at(.139,1.207,.105),.024,.01},{at(.164,1.11,.037),.018,.009},
                {at(.176,1.08,-.038),.018,.009},{at(.134,1.011,-.184),.017,.009}},8);
            double offset=.081*i;
            model.cord(lining,lateral,{{pack.at(offset,-.123,-.077),.016,.007},
                {pack.at(offset,-.053,-.094),.016,.006},{pack.at(offset,.001,-.101),.016,.008},
                {pack.at(offset,.072,-.102),.016,.008},{pack.at(offset,.15,-.087),.017,.006},
                {pack.at(offset,.179,-.053),.017,.007},{pack.at(offset,.17,.01),.016,.008}});
            model.form(pack.shifted(.142*i,-.064,.005),saddle,{{-.077,.018,.044,0,0,.54},
                {-.064,.037,.062},{.017,.035,.064},{.022,.039,.061,0,0,.67},
                {.052,.031,.057},{.058,.017,.045}},12,.21);
            if (!lowDetail) {
                Basis buckle=pack.shifted(offset,-.004,-.104);
                model.cord(brass,forward,{{buckle.at(-.02,-.014,0),.004},
                    {buckle.at(.02,-.014,0),.004},{buckle.at(.02,.016,0),.004},
                    {buckle.at(-.02,.016,0),.004},{buckle.at(-.02,-.014,0),.004}});
                model.cord(welt,lateral,{{pack.at(offset,-.084,-.101),.009,.007},
                    {pack.at(offset,-.016,-.103),.012,.007}});
                model.cord(brass,lateral,{{at(.137,1.24,.13),.025,.008},
                    {at(.131,1.256,.144),.025,.008}});
            }
        }
        // A soft, rolled teal rain cover held under the pack.
        const Basis roll{pack.at(0,-.15,-.047),forward,lateral,spine};
        model.form(roll,{.22,.36,.345},{{-.176,.042,.042,0,0,.62},
            {-.17,.057,.057},{-.106,.044,.047},{-.037,.054,.056},
            {.044,.053,.052},{.11,.045,.045},{.163,.058,.054},{.174,.04,.038,0,0,.7}},12);
        for(int side:{-1,1}) {
            double a=.107*side;
            model.form(roll,saddle,{{a-.013,.05,.051},{a+.013,.05,.051}},12);
        }
    }
    const double pitch=std::clamp(dot(look,u),-.52,.48);
    Vec headUp=unit(u-f*pitch+x*(.027+.014*weight));
    Vec headFront=unit(cross(headUp,x)), headRight=cross(headFront,headUp);
    const Basis head{body.at(0,1.482,.018)+headUp*.124,headRight,headUp,headFront};
    auto face=[&](double a,double b,double c){return head.at(a,b,c);};
    // Tapered jaw, cheek planes and shallow eye sockets. The bridge is
    // part of the same surface as the forehead, cheeks and upper lip.
    model.form(head,skin,{{-.116,.025,.018,.066,0,.71},{-.109,.043,.042,.045,0,.92},
        {-.092,.063,.067,.022},{-.079,.069,.076,.016},{-.062,.073,.082,.014},
        {-.044,.079,.089,.01},{-.024,.084,.091,.009,0,1.04},
        {-.01,.086,.09,.007},{.002,.086,.091,.005,0,.89},
        {.017,.088,.095,.006},{.044,.087,.098,.004},
        {.071,.082,.089,.002,0,.93},{.098,.069,.081,-.002,0,.78},
        {.117,.035,.045,0,0,.71}},32,.147,
        [](Vec& p,double& shade,int row,double a,double b) {
            if(b<=0.) return;
            double nose=std::max(0.,1.-fabs(a)*4.2);
            if(row==5) p.z+=.021*nose;
            if(row==6) p.z+=.017*nose;
            if(row==7 || row==8) p.z+=.010*nose;
            if(row==8) p.z-=.004*smooth(0.,.31,fabs(a));
            if(row==4) shade-=.14*nose;
            if(row==6) shade+=.058*smooth(.18,.5,fabs(a));
            shade*=1.-.24*smooth(.43,.85,fabs(a));
        });
    if (!lowDetail) {
        for (int side:{-1,1}) {
            auto at=[&](double a,double b,double c){return face(side*a,b,c);};
            model.cord(hair,headUp,{{at(.014,.014,.104),.001},
                {at(.03,.023,.101),.004},{at(.053,.024,.09),.003},
                {at(.065,.018,.076),.001}});
            model.cord({.943,.829,.696},headUp,{{at(.016,-.005,.098),.001},
                {at(.034,-.004,.094),.006,.003},{at(.05,-.004,.087),.004,.003},
                {at(.055,-.002,.082),.001}});
            model.form(head.shifted(.034*side,-.003,.096),hair,
                {{-.006,.004,.003},{.001,.007,.005},{.006,.005,.004}},8);
            model.cord({.114,.064,.058},headUp,{{at(.016,-.004,.101),.001},
                {at(.031,.001,.1),.002},{at(.046,.002,.094),.0024},
                {at(.061,.004,.082),.0008}});
            model.cord({.578,.226,.177},headUp,{{face(0,-.07,.097),.003},
                {at(.009,-.069,.098),.004},{at(.023,-.066,.092),.001}});
            model.cord({.869,.401,.316},headUp,{{face(0,-.076,.096),.004},
                {at(.009,-.075,.096),.003},{at(.023,-.066,.091),.0008}});
            model.form(head.shifted(.081*side,-.024,0),skin,{{-.025,.007,.012},
                {0,.014,.019},{.029,.009,.013}},8);
            model.form(head.shifted(.089*side,-.048,.012),brass,
                {{-.009,.002,.002},{-.002,.006,.006},{.005,.003,.003}},8);
        }
    }

    // Hair flows off an asymmetric part, sweeping around the jaw and
    // turning out at the scarf. The tips trail a half beat behind the head.
    model.form(head,hair,{{-.142,.072,.05,-.061},{-.085,.103,.074,-.041},
        {.024,.108,.099,-.016},{.092,.103,.109,-.009},{.124,.074,.084},
        {.141,.044,.054},{.145,.002,.003}},24,0.,
        [](Vec& p,double& shade,int j,double a,double b) {
            if(j==2) {p.y+=.047*b+.023*a;p.z+=.024*std::max(b,0.);}
            shade*=.91+.09*a;
        });
    int strands=lowDetail ? 9 : 17;
    for (int j=0; j<strands; ++j) {
        double a=-1.92+3.84*j/(strands-1.);
        double sx=sin(a), sz=-cos(a), wave=sin(3.742*j+.56);
        double d=.013*wave+.012*weight;
        double w=lowDetail ? .035 : .021;
        Vec root=face(.082*sx,.088,.075*sz);
        Vec temple=face(.102*sx,.026,.107*sz);
        Vec ear=face(.106*sx+.008*wave,-.047,.117*sz+.006*wave);
        Vec nape=body.at(.105*sx+d,1.485+.014*wave,.143*sz+.021);
        Vec curl=body.at(.137*sx+d,1.446+.019*wave,.191*sz-.001);
        Vec end=body.at(.139*sx+.017*wave+.027*weight+.015,1.382+.031*wave+.014*sx,
                        .214*sz+.011*stride);
        Vec guide=headRight*cos(a)+headFront*sin(a);
        Vec tint=hair*(1.17+.29*wave);
        model.cord(tint,guide,{{root,w,.023},{temple,w*1.13,.025,1.12},
            {ear,w*1.16,.027,.83},{nape,w*1.39,.024,1.21},
            {curl,w*1.17,.023,.94},{(curl+end)*.5+forward*(.016*wave)-lateral*.009,w*.96,.021,1.21},
            {end,w*.37,.007,.92}},8);
    }
    model.cord(hair*1.12,headUp,{{face(.037,.103,.043),.039,.033},
        {face(.004,.089,.081),.031,.03},{face(-.051,.065,.087),.019,.024},
        {face(-.082,.027,.066),.013,.018},{face(-.093,-.032,.052),.002}});

    if (peer.outfit&1) {
        // A curled brim, pinched crown and leather hatband. The underside
        // is darker felt, with a thin sun-faded edge around the brim.
        const Basis hat{face(0,.088,-.009),headRight,unit(headUp+headFront*.043),
                        unit(headFront-headUp*.043)};
        const Vec felt{.756,.559,.366};
        auto brim=[](Vec& p,double& shade,int j,double a,double b) {
            double curve=.023*a*a-.013*b+.008*a-.004*b*b;
            p.y+=curve*(j==0 || j==4?.28:1.);
            shade*=.94+.075*a+.043*b;
        };
        model.form(hat,felt,{{-.01,.084,.106,0,0,.42},{-.009,.202,.225,0,0,.64},
            {-.005,.211,.229,0,0,.96},{.002,.208,.226,0,0,1.12},
            {.009,.126,.146}},32,0.,brim);
        model.form(hat,felt,{{-.002,.129,.149},{.034,.126,.144},
            {.084,.113,.136,0,0,1.06},{.104,.105,.124},
            {.111,.093,.112,0,0,1.1},{.107,.075,.094},
            {.087,.061,.076,0,0,.83},{.081,.001,.001,0,0,.71}},24,.09,
            [](Vec& p,double& shade,int j,double a,double b) {
                if(j>=2) {
                    p.x*=1.-.21*std::max(0.,b);
                    p.y+=.011*a*a-.007*b;
                    shade-=.17*std::max(0.,b*b*a*a*4.);
                }
            });
        model.form(hat,leather,{{.011,.13,.15},{.016,.134,.151,0,0,1.25},
            {.041,.128,.146},{.046,.126,.144,0,0,1.24}},24,.09);
        model.form(hat.shifted(-.131,0,.014),brass,
                   {{.016,.004,.016},{.04,.005,.016}},8,.35);
    }
}
} // namespace skybox
