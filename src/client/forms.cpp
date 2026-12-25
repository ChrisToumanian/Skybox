#include "forms.hpp"
#include <map>
#include <array>
#include <type_traits>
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
    int material = 1;

    // Material tags in uv.z belong only to travelers. Cloth and leather
    // carry approximate distances in metres in the rest pose, so the
    // grain follows a joint as it bends. Duplicate the vertex at the UV
    // seam, keeping its normal continuous with the rest of the section.
    template<class Ring>
    void sweep(Vec tint, int sides, int rows, double span, Ring ring) {
        static const auto circle = [] {
            std::array<Vec,96> points;
            for (int i=0; i<96; ++i) points[i]=radial(tau*i/96.);
            return points;
        }();
        const auto first = uint32_t(mesh.vertices.size());
        const bool seam=material>=1 && material<=3;
        const int pitch=sides+int(seam);
        double length=0.;
        for (int j=0; j<rows; ++j) {
            auto section = ring(j,length);
            for (int i=0; i<sides; ++i) {
                auto s = circle[i*(96/sides)];
                double light = 1;
                Vec dye=tint;
                auto point = section(s.x,s.z,light,dye);
                mesh.vertices.push_back({point,{},pigment(dye*light),{span*i/sides,length,double(material)}});
            }
            if (seam) {
                auto end=mesh.vertices[first+j*pitch];
                end.uv.x=float(span);
                mesh.vertices.push_back(end);
            }
        }
        for (int j=0; j<rows; ++j) {
            auto start=first+j*pitch;
            for (int i=0; i<sides; ++i) {
                auto a=start+i, next=start+(i+1)%sides, prev=start+(i+sides-1)%sides;
                auto at=[&](uint32_t k){return Vec(mesh.vertices[k].pos);};
                auto along=at(j+1<rows ? a+pitch : a)-at(j ? a-pitch : a);
                mesh.vertices[a].normal=unit(cross(at(next)-at(prev),along));
                if (seam) next=a+1;
                if (j+1<rows)
                    mesh.indices.insert(mesh.indices.end(),{a,next,a+pitch,a+pitch,next,next+pitch});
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
            length=s.y;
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
#include "explorer_head.inl"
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
    const Vec leather{.352,.205,.144}, saddle{.543,.319,.193}, welt{.714,.454,.242};
    const Vec brass{.958,.723,.345}, rubber{.153,.133,.138}, lining{.224,.126,.106};
    const Vec skin{.90,.58,.405}, flax{.881,.797,.652};
    const Vec shirt=(peer.outfit&2) ? Vec{.873,.797,.677} : Vec{.484,.463,.439};
    const Vec shell=coat ? Vec{.797,.319,.179} : shirt;
    const Vec storm=coat ? Vec{.519,.168,.114} : shirt*.71;
    const Vec yoke=coat ? Vec{.936,.46,.226} : shirt*1.07;
    const Vec denim=(peer.outfit&16) ? Vec{.274,.319,.394} : Vec{.467,.418,.339};

    // The same step phase drives opposite arms and feet. Displace the
    // planted shoe along the direction of travel, bend the leg toward
    // the toe, and project the sole onto the local support plane.
    const double air=std::clamp(peer.air,0.,1.);
    const double motion=std::clamp(peer.movement,0.,1.)*(1.-air);
    const double run=std::clamp(peer.sprint,0.,1.)*motion;
    const double rest=1.-motion-air;
    const double climb=std::clamp(peer.lift*.13,-1.,1.);
    const double strafe=std::clamp(peer.strafe,-1.,1.);
    const double advance=std::clamp(peer.advance,-1.,1.);
    Vec travel=f*advance+x*strafe;
    Vec n=unit(chart.axes.local(peer.groundNormal));
    Vec ground=dot(n,u)>.66 ? n : u;
    double grade=std::clamp(-dot(ground,travel),-.46,.52);
    const double stride=sin(peer.stride)*motion, weight=cos(peer.stride)*motion;
    const double reachPhase=stride*advance+.47*air;
    // The pelvis rises over a planted foot and dips on heel strike.
    const double bob=-.025*motion+(.031+.012*run)*cos(2.*peer.stride)*motion-.024*air;
    Vec sway=x*(-.026*weight+.024*rest)-f*(.014*rest+.024*run);
    Vec hips=origin+u*bob+sway;
    Vec acrossHip=unit(x+f*(.124*reachPhase+.087*rest)+u*(.032*rest-.044*weight));
    Vec shoulderLine=unit(x-f*(.171*reachPhase+.088*rest)-u*(.035*rest-.027*weight));
    Vec spine=unit(u+f*(.053+.086*motion+.127*run+.107*motion*grade+.037*air)
                     -x*(.025*rest-.028*weight-.081*strafe*motion));
    Vec forward=unit(cross(spine,shoulderLine));
    Vec lateral=cross(forward,spine);
    Basis body{hips+(u-spine)*.953,lateral,spine,forward};
    // Hip and shoulder rotations oppose each other. Let the hem lag
    // behind the waist and lift over the leading knee.
    auto drape=[&](double a,double y) {
        return (.017*rest+.057*reachPhase)*std::clamp(a/.106,-1.,1.)*(1.-smooth(.795,1.029,y));
    };

    for (int side : {-1,1}) {
        double s=double(side), swing=side*stride;
        double flight=std::max(0.,weight*side);
        double arc=flight*(1.+.39*run);
        double step=swing*(.356+.058*swing*swing+.048*run);
        Vec offset=x*(s*(.105*rest+.071*motion+.106*air)) + travel*step
                   +f*(s*(.071*rest+.222*air)-.018*rest-.16*air);
        Vec footForward=unit(f+x*(.146*s+.156*motion*strafe));
        double tilt=.10*rest*(1.-s)*.3+.187*swing*advance-.29*flight-.46*air;
        Vec shoeAxis=unit(cross(footForward,ground));
        Vec toe=cross(ground,shoeAxis);
        Vec footUp=unit(ground-toe*tilt);
        double level=std::clamp(-dot(offset,ground)/dot(ground,u),-.166,.176);
        double clearance=std::max(.078*tilt,-.163*tilt)+arc*(.131+.032*grade)
                        +air*(.06+.069*(1.-s)+.022*climb);
        Basis foot{origin+offset+u*(level+clearance),shoeAxis,footUp,cross(footUp,shoeAxis)};
        Vec ankle=foot.at(0,.092,-.002);
        Vec hip=hips+u*.928+acrossHip*(s*.092);
        Vec axis=unit(ankle-hip);
        Vec bend=unit(footForward+x*(.105*strafe+.018*s));
        bend=unit(bend-axis*dot(bend,axis));
        constexpr double thigh=.437,shin=.403;
        double span=std::max(.28,(ankle-hip).length());
        double along=.5*(span+(thigh*thigh-shin*shin)/span);
        double flex=sqrt(std::max(.00095,thigh*thigh-along*along));
        Vec knee=hip+axis*along+bend*flex;

        // Carve a rounded calf, a curved knee inset, a long side seam
        // and asymmetric compression folds where the trouser bunches
        // behind a flexed knee and over the top of the boot.
        model.material=2;
        Vec topCorrection=footUp*.054-(knee-ankle)*.135;
        auto leg=[&](double t,double width,double depth,double fore,double light=1.) {
            Vec p=t<1. ? ankle+(knee-ankle)*t : knee+(hip-knee)*(t-1.);
            double aroundAnkle=smooth(.04,.24,t)*(1.-smooth(.265,.55,t));
            if (boots) p=p+topCorrection*aroundAnkle;
            // Allow for the horizontal slice through a diagonally
            // flexed limb without pinching the fabric in profile.
            Vec segment=t<1.?unit(knee-ankle):unit(hip-knee);
            depth*=1.+.46*dot(segment,f)*dot(segment,f);
            Vec local=p-origin;
            return Slice{dot(local,u),width,depth,dot(local,f)+fore,dot(local,x),light};
        };
        model.form({origin,x,u,f},denim,{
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
            leg(1.84,.098,.117,-.018,.87),leg(2.06,.098,.112,-.014,.59)},16,.063,
            [&](Vec& p,double& shade,int j,double a,double b,Vec& dye) {
                double out=a*s;
                double wrinkle=sin(5.3*b+2.84*a+3.6*j+side);
                if (j>=2 && j<=5) {
                    p.y+=.012*out+.004*b;
                    p.z+=.006*wrinkle;
                    p.x+=.003*wrinkle;
                    shade*=.97+.125*wrinkle;
                }
                if (j>=9 && j<=16) {
                    p.y+=(j<=12 ? -.016*out : .015*out)+.009*b;
                    double gather=wrinkle*std::max(0.,-b);
                    p.z+=.006*gather;
                    shade+=.19*gather;
                    if (j>=10 && j<=15 && b>-.04) dye=denim*.76;
                }
                if (j>=15 && j<=19) {
                    double taper=smooth(14.,17.,j)*(1.-smooth(17.,20.,j));
                    p.y+=taper*(.031*out-.016*b);
                    p.z+=taper*.006*wrinkle;
                    shade+=taper*.092*wrinkle;
                }
                if(j==20 || j==21) shade*=.95+.05*cos(9.*a+2.1*b+j);
                if (out>.983 && j>5) shade*=.78;
                shade*=.978+.073*b+.061*out;
                if (j<20) return;
                // Hide the waistband beneath the parka even at full
                // stride. Only the upper leg is constrained by the seam.
                Vec v=x*p.x+u*p.y+f*p.z+origin-body.origin;
                double height=dot(v,spine);
                double outer=dot(v,lateral), depth=dot(v,body.front);
                double width=.192-.045*smooth(.873,1.012,height);
                double inner=std::clamp(outer,-width*.927,width*.927);
                double limit=(.123-.029*smooth(.873,1.012,height))*sqrt(1.-inner*inner/(width*width));
                double center=drape(inner,height)-.008;
                double inset=std::clamp(depth,center-limit,center+limit);
                Vec fit=(lateral*(inner-outer)+body.front*(inset-depth))*smooth(.743,.811,height);
                p=p+Vec{dot(fit,x),dot(fit,u),dot(fit,f)};
            });
        if (boots) {
            model.material=3;
            auto last=[](Vec& p,double& shade,int row,double a,double b) {
                p.y+=.024*smooth(.58,1.,b)+.006*smooth(.67,1.,-b);
                p.x*=1.+.069*b-.057*cos(5.*b);
                if (row==2) shade*=.8+.116*a;
            };
            model.form(foot,rubber,{{.001,.049,.112,.041},{.007,.063,.129,.046},
                {.019,.063,.137,.047},{.028,.064,.14,.048},{.035,.063,.14,.048}},16,.242,last);
            model.form(foot,welt,{{.029,.063,.139,.048},{.032,.065,.14,.048},
                {.039,.063,.139,.048}},16,.236,last);
            model.form(foot,saddle,{{.034,.062,.137,.048,0,.63},{.053,.062,.133,.045,0,1.15},
                {.064,.06,.125,.041,0,1.06},{.084,.057,.104,.027},
                {.113,.056,.079,.008,0,.9},{.143,.054,.067,-.003},
                {.166,.059,.066,-.005},{.178,.061,.067,-.005,0,.93},
                {.192,.058,.062,-.006,0,1.16},{.19,.046,.05,-.006,0,.6}},16,.217,
                [&](Vec& p,double& shade,int j,double a,double b,Vec& dye) {
                    if (j<=3) {
                        p.y+=.017*b;
                        if (b>.68 || b<-.41) dye=leather;
                    }
                    if (j>=6) {p.y+=.018*b+.004*a; dye=lining;}
                    double bendBoot=.115*smooth(.093,.193,p.y);
                    p.x+=bendBoot*dot(knee-ankle,shoeAxis);
                    p.z+=bendBoot*dot(knee-ankle,foot.front);
                    if (j==4 || j==5) shade*=.92+.16*a*s;
                });
            if (!lowDetail) {
                for(int j=0;j<4;j++) {
                    double y=.092+.02*j, d=.134-.02*j-.004*j*(3.-j);
                    double sign=j%2 ? 1. : -1.;
                    model.cord(flax,footUp,{{foot.at(-sign*.039,y,d-.012),.0032},
                        {foot.at(0,y+.006,d),.0033},{foot.at(sign*.039,y+.012,d-.017),.0032}},4);
                }
                model.cord(leather,shoeAxis,{{foot.at(0,.039,-.088),.019,.006},
                    {foot.at(0,.105,-.076),.015,.007},{foot.at(0,.166,-.071),.009,.004},
                    {foot.at(0,.202,-.067),.009,.004},{foot.at(0,.172,-.057),.008,.004}});
                model.cord(leather,footUp,{{foot.at(.048*s,.048,.102),.007},
                    {foot.at(.063*s,.077,.019),.012},{foot.at(.057*s,.134,-.022),.009}});
            }
        } else {
            // Tuck the sock into the moving trouser leg. A rigid vertical
            // cuff would leave an open crescent when the toe points down.
            model.material=1;
            Vec calf=knee-ankle;
            model.form(foot,shirt*.76,{{.007,.039,.102,.039},{.028,.057,.127,.049},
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

        // The elbow leads the arm swing. Relax one hand forward at
        // rest, draw both elbows up when running, open for balance in air.
        double pump=-s*(reachPhase-.16*weight);
        double upperAngle=-.19+.123*s*rest+pump*(.554+.152*run)-.07*run+.138*air;
        double lowerAngle=upperAngle+.54+.284*motion+.488*run+.076*pump;
        Vec shoulder=body.at(.164*s,1.347,-.013);
        Vec elbow=shoulder+lateral*(s*(.056+.014*run+.139*air))
                    +(forward*sin(upperAngle)-spine*cos(upperAngle))*(.293-.072*air);
        Vec wrist=elbow+lateral*(s*(.011-.024*pump+.109*air))
                    +(forward*sin(lowerAngle)-spine*cos(lowerAngle))*(.248-.036*air);
        auto sleeve=[&](double t,double r,double d,double light=1.) {
            Vec center=t<1.? wrist+(elbow-wrist)*t : elbow+(shoulder-elbow)*(t-1.);
            if(t>.64 && t<1.36) {
                double q=(t-.64)/.72;
                center=elbow+((wrist-elbow)*((1.-q)*(1.-q))+(shoulder-elbow)*(q*q))*.36;
            }
            return Knot{center,r,d,light};
        };
        // Use one continuous raglan sleeve. Folds run diagonally inward
        // toward the crook of the elbow, with a dark woven outer panel.
        model.material=1;
        model.cord(shell,lateral,{sleeve(.018,.036,.039,.76),sleeve(.096,.043,.048),
            sleeve(.123,.054,.056),sleeve(.173,.056,.063),
            sleeve(.22,.051,.059),sleeve(.31,.054,.061),sleeve(.42,.057,.063),
            sleeve(.585,.061,.066),sleeve(.698,.059,.07),sleeve(.773,.063,.067),
            sleeve(.839,.055,.059),sleeve(.92,.061,.067),
            sleeve(.99,.063,.069),sleeve(1.063,.061,.064),
            sleeve(1.119,.062,.068),sleeve(1.183,.063,.068),
            sleeve(1.315,.066,.073),sleeve(1.52,.064,.073),
            sleeve(1.726,.067,.076),sleeve(1.84,.07,.077),
            sleeve(1.943,.066,.073),sleeve(2.,.062,.068),
            {shoulder+spine*.027-lateral*(s*.008),.056,.063},
            {shoulder+spine*.043-lateral*(s*.019),.046,.055},
            {shoulder+spine*.05-lateral*(s*.042),.027,.038}},16,
            [&](Vec& p,double& shade,int j,double a,double b,Vec& dye){
                double out=a*s;
                double wrinkle=sin(7.*a+3.2*b+2.4*j+.6*side);
                if (j<=6) {
                    p.y+=.012*out-.006*b;
                    if(j>=2) {
                        p.x+=.004*wrinkle;
                        p.z+=.004*wrinkle;
                        shade+=.114*wrinkle;
                    }
                }
                if (j>=8 && j<=15) {
                    p.y+=.01*out*sin(1.26*j)+.005*b;
                    p.z+=.005*wrinkle*(.6+b);
                    shade+=.136*wrinkle*(.6+b);
                }
                if (j==16 || j==17) p.y+=.021*b;
                if (j>15) p.x-=.004*s*b;
                if (j>=17 && j<=21) p.y-=.019*out+.013*b;
                if (j>=19) dye=yoke;
                if (j<=1) dye=storm;
                if (j>=6 && j<=14 && b<-.29) {
                    double panel=smooth(5.,9.,j)*(1.-smooth(12.,15.,j));
                    dye=shell+(storm-shell)*(.79*panel);
                }
                shade*=.94+.12*out+.016*b;
            });

        // A naturally pronated hand. Index through little finger have
        // progressively more curl and the thumb opposes them at the palm.
        model.material=gloves ? 3 : 4;
        Vec handUp=unit(elbow-wrist+spine*(.028+.051*rest)+forward*.011);
        Vec handFront=unit(cross(handUp,lateral)-lateral*(s*.211));
        Vec handRight=unit(cross(handFront,handUp));
        Basis hand{wrist,handRight,handUp,cross(handUp,handRight)};
        Vec glove=gloves ? rubber*1.31 : skin;
        model.form(hand,glove,{{-.109,.012,.029,-.002},{-.092,.018,.041,-.001},
            {-.064,.022,.044,.003},{-.041,.021,.039,.005},
            {-.012,.019,.031},{.017,.025,.032},{.036,.023,.028}},12,.126);
        if(lowDetail) {
            model.form(hand,glove,{{-.166,.008,.019,-.003,-.027*s},
                {-.141,.015,.033,0,-.013*s},{-.089,.018,.04}},8);
        } else {
            for(int k=0;k<4;k++) {
                double z=.03-.02*k, r=.0108-.0006*k;
                double tip=.167+(k==1?.008:0.)-.022*smooth(1.,3.,k)-.033*run;
                double curl=.019+.006*k+.021*run;
                model.cord(glove,hand.front,{
                    {hand.at(.002*s,-.076,z),r,r*1.35},
                    {hand.at(.005*s,-.104,z),r,r*1.23},
                    {hand.at(-(.003+.02*run)*s,-tip+.017-.02*run,z+.003),r,r*1.18},
                    {hand.at(-curl*s,-tip+.002,z+.004),r*.91,r},
                    {hand.at(-(curl+.007)*s,-tip+.005+.019*run,z+.005),r*.53,r*.58}},8);
            }
            if(gloves) {
                model.cord(saddle,hand.front,{{hand.at(.016*s,-.079,0),.026,.003},
                    {hand.at(.022*s,-.05,.004),.029,.005},
                    {hand.at(.021*s,-.035,.007),.018,.004}});
            }
        }
        model.cord(glove,handRight,{{hand.at(-.005*s,-.035,.023),.016},
            {hand.at(-.021*s,-.066,.044),.015},
            {hand.at(-.033*s,-.087,.047),.012},
            {hand.at(-.039*s,-.106,.04),.009},
            {hand.at(-.038*s,-.109,.037),.004}},8);
    }

    // Fit the front placket, underarm inserts and pockets to the same
    // changing cross sections as the shell, including the raised hem.
    model.material=1;
    const std::initializer_list<Slice> cut={
        {.821,.179,.117,-.012,0,.56},{.829,.192,.147,-.012,0,.72},
        {.838,.199,.152,-.012,0,.94},{.862,.201,.147,-.009},
        {.904,.195,.138,-.006},{.952,.182,.131,-.003},
        {.974,.176,.129,-.003},{.993,.168,.119,-.003,0,.76},
        {1.021,.159,.114,-.004,0,.88},{1.039,.16,.125,-.002,0,1.07},
        {1.05,.151,.117,-.003,0,.88},{1.072,.15,.111,-.001},
        {1.091,.147,.108,.002},{1.128,.149,.112,.005},
        {1.153,.153,.12,.008},{1.19,.161,.129,.014},
        {1.224,.172,.135,.018},{1.255,.177,.14,.018},
        {1.285,.178,.137,.015},{1.301,.178,.132,.013},
        {1.332,.181,.117,.009},{1.359,.182,.11,.002},
        {1.388,.164,.101,-.004},{1.403,.133,.089,-.005},{1.427,.069,.071}};
    auto sculpt=[&](Vec& p,double& shade,int row,double a,double b,Vec& dye) {
        double curl=sin(13.*a+2.*b+p.y*4.21);
        double pinch=sin(a*8.+p.y*32.)*sin(b*3.-p.y*14.);
        if(row<7) {
            p.y+=(.037*b+.007*curl+.008*a)*(7.-row)/7.;
            p.z+=.004*curl+drape(p.x,p.y);
            if (row<2) dye=storm;
        } else if(row<16) {
            double tuck=sin(row*2.23+a*5.);
            p.y+=.014*a*b+.006*tuck+.003*curl;
            p.x+=.005*pinch;
            p.z+=.005*tuck+.003*pinch;
            shade+=.075*tuck+.075*pinch;
        } else if (row<22) {
            p.y+=.02*a*a-.013*b+.009*a;
            p.z+=.004*curl;
        }
        if (row>=19) dye=yoke;
        if (row<=18 && row>6 && fabs(a)>.91) dye=storm;
        shade*=.96+.048*curl-.24*smooth(.48,.98,-b)*smooth(.92,1.06,p.y);
    };
    model.form(body,shell,cut,32,.053,sculpt);
    auto seam=[&](int row,double a,double extra=.004) {
        auto shape=cut.begin()[row];
        double b=sqrt(std::max(0.,1.-a*a));
        Vec local{shape.width*a*(1.+.053*b*b),shape.y,shape.z+shape.depth*b*(1.+.053*a*a)};
        Vec color;
        double light=1.;
        sculpt(local,light,row,a,b,color);
        return body.at(local.x+extra*a,local.y,local.z+extra*b);
    };
    model.material=4;
    model.form(body,skin,{{1.37,.068,.067},{1.454,.052,.055,.003},
        {1.508,.047,.052,.011},{1.547,.055,.063,.018},{1.568,.061,.066,.018}},16);
    if (!coat) {
        model.material=1;
        model.form(body,shirt*.79,{{1.392,.101,.091,-.002,0,.67},
            {1.412,.109,.095,-.002},{1.433,.075,.076,.001,0,1.13},
            {1.441,.064,.068,.004},{1.439,.042,.043,.005,0,.6}},24,0.,
            [](Vec& p,double&,int,double a,double b) {p.y+=.006*a-.011*b;});
    }
    if (coat) {
        model.material=1;
        model.cord(storm,lateral,{{seam(1,.014),.009,.005},{seam(3,.017),.009,.005},
            {seam(5,.027),.009,.005},{seam(8,.034),.009,.005},{seam(9,.031),.009,.005},
            {seam(11,.035),.009,.005},{seam(13,.025),.009,.005},{seam(15,.017),.009,.005},
            {seam(17,.02),.009,.005},{seam(19,.034),.009,.005},{seam(21,.067),.009,.005}});
        if (!lowDetail) {
            // Contrast tape at the yoke and a diagonal map pocket.
            for (int side:{-1,1}) {
                double s=double(side);
                model.cord(shell*.83,spine,{{seam(19,0),.004},{seam(19,.19*s),.004},
                    {seam(19,.39*s),.004},{seam(19,.58*s),.004},{seam(19,.76*s),.003}});
                model.cord(storm,lateral,{{seam(2,.37*s),.006},
                    {seam(3,.466*s),.009},{seam(4,.624*s),.009},
                    {seam(5,.761*s),.008},{seam(6,.792*s),.004}});
                model.cord(brass,lateral,{{seam(4,.65*s,.011),.004},
                    {seam(5,.736*s,.011),.004}});
            }
            model.cord(storm,lateral,{{seam(14,-.24),.006},
                {seam(16,-.342),.006},{seam(18,-.433),.006}});
            model.cord(brass,lateral,{{seam(17,-.41,.012),.004},
                {seam(18,-.435,.013),.004}});
        }
        // A slouched hood behind the nape and an asymmetric rolled
        // merino neck warmer tucked into the open storm collar.
        model.form(body,flax,{{1.251,.053,.04,-.158,0,.47},{1.292,.118,.064,-.148,0,.76},
            {1.32,.147,.072,-.132},{1.348,.158,.082,-.124,0,1.07},
            {1.373,.166,.097,-.106,0,.81},{1.393,.171,.128,-.073},
            {1.421,.158,.14,-.049},{1.442,.125,.119,-.029},
            {1.441,.081,.081,-.021,0,.66}},24,.044,
            [](Vec& p,double& shade,int j,double a,double b) {
                double t=sin(a*7.+j*.52);
                p.y+=.026*a*t+.011*b-.044*std::max(0.,-b);
                p.z+=.009*t;
                shade*=.92+.141*t;
            });
        model.form(body,shirt,{{1.336,.086,.074,.043,0,.61},
            {1.35,.104,.103,.048},{1.365,.113,.107,.047,0,1.09},
            {1.382,.114,.103,.043,0,.86},{1.394,.116,.11,.042},
            {1.418,.114,.108,.036,0,.92},{1.432,.11,.105,.026},
            {1.451,.087,.09,.009},{1.448,.048,.05,.007,0,.62}},32,0.,
            [](Vec& p,double& shade,int j,double a,double b) {
                double fold=smooth(0.,5.,j);
                p.y+=a*(.009+.017*fold)-b*.01+sin(4.*a+.41*j)*.008;
                p.y+=.024*a*a*(1.-fold);
                p.z+=.021*a*a*(1.-fold);
                shade*=.93+.098*a-.09*cos(7.*a+.21*j);
            });
        model.material=3;
        Basis pack=body.shifted(.003+.006*weight,1.126-.008*motion,-.195);
        model.form(pack,leather,{{-.174,.114,.048,0,0,.72},{-.157,.144,.082},
            {-.098,.152,.089,0,0,1.12},{.043,.149,.085,0,0,.78},
            {.133,.142,.079},{.166,.126,.073},{.19,.104,.064},{.205,.042,.031}},16,.34);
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
                {at(.119,1.307,-.165),.025,.012},{at(.146,1.383,-.082),.025,.012},
                {at(.141,1.407,-.022),.024,.013},{at(.132,1.397,.052),.024,.013},
                {seam(21,.663*i,.012),.024,.013},{seam(19,.648*i,.012),.022,.013},
                {seam(17,.652*i,.012),.022,.012},{seam(15,.747*i,.011),.021,.01},
                {seam(13,.934*i,.011),.019,.01},{at(.162,1.079,-.042),.014,.009},
                {at(.134,1.011,-.184),.014,.009}},8);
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
                model.cord(brass,lateral,{{seam(16,.7*i,.026),.023,.006},
                    {seam(17,.654*i,.026),.022,.006}});
            }
        }
        // Curved waist harness tracks the darted shell and sits in
        // the gap between the lower pockets and the climbing pack.
        model.form(body,lining,{{.977,.181,.135},{.982,.186,.14},
            {1.007,.18,.136},{1.013,.169,.129}},24,.08,
            [](Vec& p,double&,int,double a,double b) { p.y-=.012*b+.007*a; });
        model.form(body.shifted(.022,.982,.139),saddle,{{-.018,.029,.008},
            {-.014,.034,.011},{.017,.035,.011},{.021,.031,.008}},8,.35);
        if(!lowDetail) {
            model.form(body.shifted(.024,.982,.149),brass,{{-.011,.019,.002},
                {.01,.019,.002}},8,.41);
            // A small enamelled bottle inside the right pouch.
            auto flask=pack.shifted(.143,-.047,.005);
            model.form(flask,{.208,.416,.439},{{-.012,.034,.04},
                {.083,.037,.042},{.099,.028,.03},{.109,.018,.019}},12);
            model.form(flask,welt,{{.106,.022,.022},{.121,.022,.022},
                {.125,.005,.005}},12);
        }
        model.material=1;
        // A soft, rolled teal rain cover held under the pack.
        const Basis roll{pack.at(0,-.15,-.047),forward,lateral,spine};
        model.form(roll,{.225,.389,.376},{{-.17,.002,.002,0,0,.32},
            {-.173,.021,.021,0,0,.65},{-.178,.03,.03,0,0,.94},
            {-.174,.039,.039,0,0,.44},{-.176,.042,.042,0,0,.71},
            {-.17,.057,.057},{-.106,.044,.047},{-.037,.054,.056},
            {.044,.053,.052},{.11,.045,.045},{.163,.058,.054},{.174,.04,.038,0,0,.7},
            {.172,.035,.035,0,0,.47},{.176,.028,.027},{.17,.016,.015,0,0,.6},
            {.17,.002,.002,0,0,.36}},16);
        for(int side:{-1,1}) {
            model.material=3;
            double a=.107*side;
            model.form(roll,saddle,{{a-.013,.05,.051},{a+.013,.05,.051}},12);
        }
    }
    explorerHead(model,peer,body,u,x,f,lateral,forward,stride,weight);
}
} // namespace skybox
