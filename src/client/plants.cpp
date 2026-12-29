#include "plants.hpp"

namespace skybox::plants {
namespace {
constexpr Vec up{0, 1, 0};
constexpr double tau = 6.283185307179586;
struct Dice {
    uint32_t seed;
    double roll() { return hash32(seed += 13713u) / 4294967296.; }
    double between(double a, double b) { return mix(a, b, roll()); }
};
Vec radial(double a) {
    return {cos(a), 0, sin(a)};
}
Vec color(Species id, Vec c) {
    return {double(id) + std::clamp(c.x, .001, .998), c.y, c.z};
}

void quad(Mesh& m, uint32_t i) {
    m.indices.insert(m.indices.end(), {i, i + 1, i + 2, i + 2, i + 1, i + 3});
}
} // namespace
// Folded and curved leaf surfaces remain in plant space as the camera turns.
// The last coordinate stores how far the wind may displace each vertex.
void leaf(Mesh& m, Species kind, Vec pigment, Vec root, Vec tip, Vec side, Vec arc, double flex,
          int steps, double fold, double rootFlex) {
    Vec center = tip - root;
    double normalSign=cross(side,center).y<0. ? -1. : 1.;
    bool card = kind < Blade || kind == Spray;
    bool grassCard=kind==Meadow || kind==Sedge || kind==Oats;
    bool shaped=(steps>=3 && (kind==Blade || kind==Fern || kind==Frond))
                || (steps>=2 && kind==Brush);
    double twist=shaped ? (kind==Fern ? .53 : .32)*sin(7.3*center.x+12.6*center.z+3.7*center.y):0.;
    double halfWidth=shaped ? side.length() : 0.;
    // Both attachment points stay fixed. Let the midrib lean off centre
    // and roll the two halves around it as the leaf opens.
    if (shaped) arc=arc+side*(.62*twist);
    double curvature=fold==0 && shaped ? .17 : fold;
    double edgeSlope=fold==0 ? curvature/(halfWidth+.00001) : fold/(side.length2()+.00001);
    for (int j = 0; j <= steps; j++) {
        double t = double(j) / steps;
        Vec spine = root + center * t + arc * (4. * t * (1. - t));
        double w = card ? 1. : (.68 + .51 * sin(t * 3.7)) * (1. - t * t);
        // The atlas already splays each blade. Changing the width of
        // the card also sheared UVs across its triangle diagonals, which
        // put a visible zigzag down every near blade.
        if (grassCard) w=.854;
        if (kind==Blade && steps>=3)
            w=(.24+.76*smooth(0.,.36,t))*(1.-smooth(.46,1.,t));
        // Cool occlusion where blades bunch, warmer light at the tips.
        Vec shade = pigment * (.526+.588*t-.057*t*t) + Vec{.071*t*t,.033*t,.042*(1.-t)};
        double bend = mix(rootFlex, flex, t * t);
        Vec tangent = center + arc * (4. - 8. * t);
        Vec n=unit(cross(side,tangent))*normalSign;
        Vec transverse=side;
        if (shaped) {
            // Roll the rib about the local tangent. Folding in this frame
            // also works for vertical and hanging leaves.
            double bank=twist*(2.*t-1.);
            transverse=unit(side+n*(bank*halfWidth))*halfWidth;
            n=unit(n-unit(side)*bank);
        }
        int across = fold == 0 ? 1 : 2;
        for (int i = 0; i <= across; ++i) {
            double u = double(i) / across;
            double sign = 2 * u - 1;
            Vec v = spine + transverse * (w * sign) - n * (w * fold * fabs(sign));
            Vec norm = edgeSlope==0. ? n : unit(n + transverse * (sign * edgeSlope));
            // Light the whole tuft as a gently rounded clump. The broad
            // crossed faces otherwise alternate light and dark wedges.
            if (grassCard) norm=unit(n*.41+up*(.73+.42*t)+side*(sign*.82));
            double facet=fold==0 ? 1.+.19*sign*twist : 1.066-.098*fabs(sign)+sign*(.048+.079*twist);
            m.vertices.push_back({v, norm, color(kind, shade*facet), {u, t, bend}});
        }
        if (j) {
            uint32_t k = uint32_t(m.vertices.size()) - 2 * (across + 1);
            if (across == 1)
                quad(m, k);
            else {
                for (int i = 0; i < 2; i++, k++)
                    m.indices.insert(m.indices.end(), {k, k + 1, k + 3, k + 3, k + 1, k + 4});
            }
        }
    }
}
namespace {
// A tapered trunk or stem with continuous UVs. The two radii allow a swollen
// root collar or a slim end to a live twig.
void stem(Mesh& m, Species kind, Vec pigment, Vec a, Vec b, double r, double top, int sides, double y = 0,
          double angle = 0, double flex = 0) {
    Vec axis = unit(b - a);
    Vec u = unit(cross(axis, std::abs(axis.z) > .94 ? Vec{1, 0, 0} : Vec{0, 0, 1}));
    Vec v = cross(u, axis);
    double len = (b - a).length();
    for (int i = 0; i <= sides; i++) {
        double t = double(i) / sides;
        double phase = angle + tau * t;
        Vec n = u * cos(phase) + v * sin(phase);
        Vec slope=unit(n+axis*((r-top)/std::max(.0001,len)));
        Vec tint=pigment*(.965+.048*dot(n,Vec{.52,0.,.85}));
        double base=kind==PalmTrunk || kind==Bark ? .957 : .84;
        m.vertices.push_back({a + n * r, slope, color(kind,tint*base), {t, y, 0}});
        m.vertices.push_back({b + n * top, slope, color(kind,tint), {t, y + len, flex}});
        if (i)
            quad(m, uint32_t(m.vertices.size()) - 4);
    }
}

void conifer(Mesh& m, Vec base, double h, Dice rng, double dist) {
    double turn = rng.roll() * tau;
    Vec lean = radial(turn) * (rng.roll() * .055 * h);
    Vec top = base + up * h + lean;
    double width = rng.between(.176, .252) * h;
    double bare = rng.between(.10, .32);
    Vec bark = Vec{.409, .261, .164} * rng.between(.7, 1.12);
    bool close = dist < 34;
    bool medium = dist < 75;
    stem(m, Bark, bark, base - up * (.12 * h), top, h * .019, h * .0016, close ? 14 : 6);
    if (close) {
        // Old broken stubs below the live crown.
        for (int i = 0; i < 6; i++) {
            Vec p = base + (top - base) * (bare * (.41 + i * .122));
            auto d = radial(turn + i * 2.4);
            stem(m, Bark, bark * .83, p, p + (d - up * .27) * (.025 * h * (1 + i % 3)), .0038 * h,
                 .0013 * h, 4);
        }
    }
    Vec green = Vec{.168, .329, .202} + Vec{.154, .154, .028} * rng.roll();
    green = green * rng.between(.82, 1.17);
    double droop = rng.between(.05, .34);
    int tiers = 16 + int(rng.roll() * 4);
    for (int i = 0; i < tiers; i++) {
        double t = 1. - pow(1. - (i + .23) / tiers, 1.16);
        double u = bare + (1. - bare) * t;
        double reach =
            width * pow(1. - t, .617) * rng.between(.88, 1.15) * (.82 + .18 * smooth(0, .21, t));
        auto center = base + (top - base) * u;
        int count = 7 + int(3. * rng.roll()) - int(2.6 * t);
        turn += 2.36 + rng.roll() * .68;
        for (int j = 0; j < count; j++) {
            double a = turn + (j + rng.roll() * .52) * tau / count;
            Vec d = radial(a), lateral = cross(up, d);
            Vec root = center + up * (rng.between(-.033, .033) * h * (1. - .65 * t));
            double length = reach * rng.between(.75, 1.2);
            // The old whorls carry heavy tips and the young ones turn
            // skyward, with the newest shoots wrapped around the leader.
            double rise = t * .44 - droop + rng.between(-.28, .19);
            Vec end = root + (d + up * rise) * length;
            Vec arc = up * (-length * (.04 + .13 * t));
            double roll = rng.between(-.46, .46);
            Vec side = unit(lateral + up * roll);
            Vec greenTip = (green + Vec{.101, .114, .017} * t) * rng.between(.83, 1.16);
            double flex = std::min(.065, length * .036);
            Species variety = (i + j) % 3 ? Spruce : Fir;
            if (!medium && j % 4 == 1)
                continue;
            double w = (.34 + (medium ? 0 : .116)) * length;
            leaf(m, variety, greenTip, root, end, side * w, arc, flex, close ? 2 : 1,
                 dist<12. && i%2==0 ? .12*w : 0.);
            // Drooping sprays fill the space below each horizontal fan.
            Vec lower = unit(up + side * (j % 2 ? .44 : -.44));
            leaf(m, Spruce, greenTip * .84, root, end - up * (length * .181), lower * (.316 * length), arc,
                 flex, close ? 2 : 1);
            // Short pendant shoots spring from the trunk between the main
            // whorls. Their length follows the internode spacing, so the
            // narrowing top doesn't expose a stack of bare horizontal gaps.
            if ((j&1)==0 && i>0) {
                double node=h*(1.-bare)/tiers;
                Vec start=root-up*(.22*node);
                Vec shoot=unit(d+lateral*.47)*(.49*length)+up*(node*(.64*t-.97));
                Vec fringe=(lateral*(j%4?.7:-.7)+up)*(.099*length+.29*node);
                leaf(m,Fir,greenTip*.82,start,start+shoot,fringe,{},.63*flex);
            }
            if (close) {
                stem(m, Bark, bark * .74, root, root + (end - root) * .78 + arc, .0039 * h, .001 * h, 3);
                for (int k : {-1, 1}) {
                    auto p = root + (end - root) * .39 + arc;
                    Vec q = p + (d * .43 + lateral * (.36 * k) + up * (rise * .45 - .21)) * length;
                    leaf(m, Fir, greenTip * 1.03, p, q,
                         unit(side * .47 + up * (k * .62)) * (.185 * length), arc * .3, flex, 1, 0,
                         flex * .16);
                    if (dist<14. && (i+j)%3==1) {
                        Vec start=p+(q-p)*.51;
                        Vec sprig=(d*.176+lateral*(k*.073)+up*(.053+.117*t))*length;
                        leaf(m,Spruce,greenTip*1.15,start,start+sprig,
                             (side+up*.39)*(.065*length),{},flex,1,0.,flex*.53);
                    }
                }
            }
        }
    }
    for (int j = 0; j < 3; j++) {
        Vec d = radial(turn + j * 2.09);
        leaf(m, Fir, green * 1.35, top - up * (h * .088), top + (up * (.003 + .011 * j) + d * .012) * h,
             cross(up, d) * (.017 * h), {}, .043);
    }
}

void coconut(Mesh& m, Vec base, double h, Dice rng, double dist) {
    auto lean = radial(tau * rng.roll()) * (h * rng.between(.12, .39));
    double width = h * rng.between(.018, .024);
    Vec prev = base - up * (h * .09);
    int count = dist < 48 ? 12 : 6;
    double last = width * 1.56, start = 0;
    Vec bark = Vec{.54, .414, .299} * rng.between(.78, 1.15);
    for (int i = 1; i <= count; ++i) {
        double t = double(i) / count;
        double radius = width * (1. - .29 * t + .32 * exp(-t * 14.) + .22 * smooth(.84, 1, t));
        Vec p = base + up * (h * t) + lean * (t * (1.8 - .8 * t));
        stem(m, PalmTrunk, bark, prev, p, last, radius, dist < 48 ? 11 : 6, start);
        start += (p - prev).length();
        prev = p;
        last = radius;
    }
    auto head = prev;
    double turn = tau * rng.roll();
    double size = rng.between(.335, .435) * h;
    Vec green = Vec{.212, .407, .139} * rng.between(.83, 1.18);
    int number = 16 + int(rng.roll() * 6);
    for (int i = 0; i < number; i++) {
        double t = double(i) / (number - 1);
        double a = turn + 2.39996 * i + rng.between(-.23, .23);
        Vec d = radial(a), side = cross(up, d);
        double length = size * rng.between(.84, 1.17) * (i < 3 ? .72 : 1.);
        double upright = smooth(.68, 1., t);
        Vec tip = head + (d * (.96 - .65 * upright - .56 * (1. - smooth(.0, .21, t))) +
                          up * (1.33 * t - .836 + .43 * upright)) *
                             length;
        Vec bow = (up * (.18 + .185 * sin(t * 3.14)) + side * rng.between(-.166, .166)) * length;
        Vec tone =
            (i < 2 ? Vec{.407, .344, .162} : green + Vec{.119, .087, .0} * t) * rng.between(.78, 1.2);
        double w = length * rng.between(.154, .208);
        double flex = length * .052;
        int sections = dist < 37 ? 9 : dist < 85 ? 5 : 3;
        leaf(m, Frond, tone, head, tip, side * w, bow, flex, sections, w * .89);
    }
    if (dist < 42) {
        for (int i = 0; i < 8; i++) {
            Vec p = head + radial(turn + i * 2.4) * width;
            auto lower = p - up * (rng.between(1.3, 2.85) * width);
            stem(m, Blade, {.409, .378, .113}, p, lower, width * .33, width * .67, 8);
            stem(m, Blade, {.366, .318, .091}, lower, lower - up * (width*.56), width * .67, width*.58, 8);
            stem(m, Blade, {.366, .318, .091}, lower-up*(width*.56),lower-up*width, width*.58, .003, 8);
        }
    }
}

// Soft, slightly pear-shaped florets and fruit. The two rings have
// different radii and their own normals, with a blush of light on top.
void floret(Mesh& m,Vec a,Vec b,double radius,Vec tint,double bend=0.) {
    Vec axis=unit(b-a), side=unit(cross(axis,fabs(axis.z)<.9 ? Vec{0,0,1}:Vec{1,0,0}));
    Vec front=cross(axis,side);
    constexpr int count=8;
    auto k=uint32_t(m.vertices.size());
    auto add=[&](Vec p,Vec n,Vec c){m.vertices.push_back({p,n,color(Bloom,c),{.5,.5,bend}});};
    add(a,axis*(-1.),tint*.61);
    add(b,axis,tint*1.09+Vec{.068,.047,.017});
    for(int j=0;j<count;j++){
        Vec offset=side*cos(tau*j/count)+front*sin(tau*j/count);
        add(a+(b-a)*.329+offset*(radius*.84),unit(offset-axis*.41),tint*.8);
        add(a+(b-a)*.701+offset*radius,unit(offset+axis*.32),tint);
        uint32_t p=k+2+j*2, q=k+2+(j+1)%count*2;
        m.indices.insert(m.indices.end(),{k,q,p,p,q,p+1,p+1,q,q+1,k+1,p+1,q+1});
    }
}

// Cambered, slightly twisted petals taper into the receptacle. Shared
// by the meadow, cactus and woodland blooms at close range.
void petalRibbon(Mesh& m,Vec base,Vec axis,Vec out,double radius,double width,
                 double cup,double roll,Vec tint,double bend=0.) {
    Vec side=cross(axis,out);
    for(int j=0;j<=4;j++){
        double t=j*.25;
        double fan=std::array{.09,.603,.932,1.,.37}[j];
        double rise=cup*t*t+.105*4.*t*(1.-t);
        Vec along=base+(out*t+axis*rise+side*(roll*t*t*.118))*radius;
        Vec normal=unit(axis-out*(2.*cup*t+.42*(1.-2.*t)));
        for(int k=-1;k<=1;k++){
            double lift=(.09*k*k+.121*k*roll)*fan+.046*roll*k*t*t;
            Vec p=along+(side*(k*width*fan)+axis*lift-out*(.061*t*k*k))*radius;
            Vec n=unit(normal-side*(.48*k+.29*roll)-out*(.19*k*roll*t));
            // Gold at the throat fades into a pale, curled margin.
            Vec pigment=tint*(.458+.594*smooth(0.,.76,t)+.058*k*roll)
                       +Vec{.082,.057,.032}*(t*k*k)
                       +Vec{.22,.104,.019}*((1.-t)*(1.-t)*(1.-.64*k*k));
            pigment=pigment*(1.+.148*sin(4.7*t)*(1.-k*k));
            m.vertices.push_back({p,n,color(Bloom,pigment),{.5+.5*k,t,bend}});
        }
        if(j) {
            auto k=uint32_t(m.vertices.size())-6;
            for(int i=0;i<2;i++,++k)
                m.indices.insert(m.indices.end(),{k,k+3,k+1,k+1,k+3,k+4});
        }
    }
}

// Cupped petals use a common bend at the end of the stem so the entire
// flower moves together. Poppies have broader lobes and a dark seed head.
void flower(Mesh& m, Vec root, Vec top, double r, Vec petal, double turn, bool near) {
    // Blooms turn back toward the sky, with a small individual nod.
    Vec normal = unit(unit(top-root)*.47+up*.53+radial(turn)*.38);
    Vec side = unit(cross(normal, {0, 0, 1})), forward = cross(side, normal);
    double bend = (top - root).length() * .071;
    if(near && (top-root).length()>r*4.) {
        // Curve the scape through two leaf nodes before it turns up into
        // the bloom. Adjacent rings share the same wind displacement.
        Vec bow=(root-top+up*(top.y-root.y))*(-.22)+side*(r*.54*cos(turn));
        auto node=[&](double t){return root+(top-root)*t+bow*(4.*t*(1.-t));};
        Vec across=unit(cross(top-root,forward)),other=unit(cross(across,top-root));
        for (double t:{0.,.392,.688,1.}) {
            auto first=uint32_t(m.vertices.size());
            for(int i=0;i<3;++i) {
                Vec n=across*cos(tau*i/3.)+other*sin(tau*i/3.);
                Vec tint=Vec{.379,.493,.19}*(.63+.37*t);
                m.vertices.push_back({node(t)+n*(r*(.079-.039*t)),n,color(Blade,tint),{.5,t,bend*t}});
                if(t>0.) {
                    auto a=first+i,b=first+(i+1)%3;
                    m.indices.insert(m.indices.end(),{a-3,b-3,a,a,b-3,b});
                }
            }
        }
        for(double sign:{-1.,1.}) {
            Vec start=node(.54+.148*sign);
            Vec tip=start+(normal*1.11+side*(1.68*sign)+forward*.92)*r;
            leaf(m,Blade,{.294,.513,.145},start,tip,forward*(.35*r),up*(.38*r),
                 bend*.71,3,r*.071,bend*(.54+.148*sign));
        }
    } else stem(m, Blade, {.354, .457, .158}, root, top, r * .08, r * .059, 3, 0., 0., bend);
    bool poppy = petal.y < .25;
    bool violet=petal.z>.8 && petal.x<.8;
    int count = poppy || violet ? 5 : petal.z > .8 ? 11 : 6;
    auto add = [&](Vec p, Vec n, Vec tint) {
        m.vertices.push_back({p, n, color(Bloom, tint), {0., 0., bend}});
    };
    for (int i = 0; i < count; i++) {
        double t = turn + i * tau / count;
        Vec d = side * cos(t) + forward * sin(t);
        Vec edge = cross(normal, d);
        double width = r * (poppy ? .61 : violet ? .491 : petal.z > .8 ? .205 : .407);
        double cup = (poppy ? .62 : violet ? .14 : petal.z>.8 ? -.11 : .39)
                     + .18 * cos(i * 1.9 + turn);
        Vec mid = top + (d * .55 + normal * (cup * .29)) * r;
        Vec tip = top + (d + normal * cup) * r;
        Vec tint = petal * (.945 + .08 * sin(i * 3.7));
        if (near) {
            petalRibbon(m,top,normal,d,r*(1.+.076*sin(i*3.21)),width/r,cup,
                        sin(i*2.45+turn),tint,bend);
            continue;
        }
        uint32_t k = uint32_t(m.vertices.size());
        add(top, normal, tint * (poppy ? .36 : .68));
        for (int sign : {-1, 1}) {
            add(mid + edge * (sign * width), unit(normal - edge * (sign * .31) - d * .22), tint * .96);
        }
        m.indices.insert(m.indices.end(), {k, k + 1, k + 2});
        add(tip, normal, tint);
        m.indices.insert(m.indices.end(), {k + 1, k + 2, k + 3});
    }
    Vec ochre = poppy ? Vec{.207, .115, .152} : Vec{.925, .434, .051};
    if (near) {
        floret(m,top,top+normal*(r*.29),r*.251,ochre,bend);
        return;
    }
    auto start = uint32_t(m.vertices.size());
    add(top + normal * (r * .224), normal, poppy ? Vec{.856, .614, .11} : Vec{.996, .718, .114});
    for (int j = 0; j <= 8; j++) {
        Vec d = side * cos(j * tau / 8) + forward * sin(j * tau / 8);
        add(top + (d * .263 + normal * .054) * r, unit(normal + d * .72), ochre);
        if (j)
            m.indices.insert(m.indices.end(), {start, start + j, start + j + 1});
    }
}

// Flattened prickly-pear pads grow in short chains. Each new pad springs
// from the rim of the previous one, with a slightly different orientation.
void pricklyPear(Mesh& m, Vec base, double scale, Dice rng, double dist) {
    double turn = tau * rng.roll();
    bool close = dist < 24;
    int sides = dist<9. ? 14 : close ? 12 : 7;
    int stacks = dist<9. ? 9 : close ? 7 : 4;
    int branches = 3 + int(rng.roll() * 4);
    Vec green = Vec{.395, .604, .341} * rng.between(.84, 1.12);
    for (int arm = 0; arm < branches; ++arm) {
        Vec d = radial(turn + 2.4 * arm);
        Vec root=base+(d*.007-up*.089)*scale;
        int pads = 2 + int(rng.roll() * 3);
        for (int i = 0; i < pads; ++i) {
            double h = scale * rng.between(.277, .41);
            Vec axis = unit(up * rng.between(.58, 1.11) + d * rng.between(.19, .946));
            Vec x = unit(cross(axis, radial(turn + arm * 2.4 + rng.between(-1.1, 1.1))));
            Vec z = cross(x, axis);
            Vec padColor = green * (rng.between(.79, 1.12) + .071 * i);
            double r = rng.between(.29, .39);
            for (int j = 0; j <= stacks; j++) {
                double t = double(j) / stacks;
                double phi = (t - .5) * tau * .5;
                double y = .5 + .5 * sin(phi);
                for (int k = 0; k <= sides; k++) {
                    double angle = tau * k / sides;
                    double edge=1.+.39*(y-.5)+.028*sin(5.*angle+12.*y+arm);
                    Vec p = root +
                            (axis * y + (x * (r * edge * cos(angle)) + z * (.091 * sin(angle))) * cos(phi)) * h;
                    Vec norm = unit(axis * (sin(phi) * 2.) +
                                    (x * (cos(angle) / r) + z * (sin(angle) / .091)) * cos(phi));
                    Vec rim=(i ? Vec{.194,.114,.006}:Vec{.169,.073,.031})*pow(fabs(cos(angle)),4.);
                    auto mat = color(Pad, padColor * (.62 + .48 * t) + rim);
                    m.vertices.push_back({p, norm, mat, {double(k) / sides, y, 0}});
                    if (j && k) {
                        auto v = uint32_t(m.vertices.size()) - 1;
                        uint32_t u = v - sides - 1;
                        m.indices.insert(m.indices.end(), {u - 1, u, v - 1, v - 1, u, v});
                    }
                }
            }
            // Short bunches of glochids catch the sun along both margins.
            // Reuse the exact edge vertices, including the pad's waviness.
            if (dist<9.) {
                auto first=uint32_t(m.vertices.size())-(sides+1)*(stacks+1);
                for (int k:{0,sides/2}) for (int j=2;j<=7;++j) {
                    auto& edge=m.vertices[first+j*(sides+1)+k];
                    Vec p=edge.pos, n=edge.normal, side=cross(n,z);
                    auto v=uint32_t(m.vertices.size());
                    for(double sign:{-1.,1.}) {
                        m.vertices.push_back({p+side*(sign*.013*h),n,color(Bloom,{.592,.34,.108}),{.5,.5,0}});
                        m.vertices.push_back({p+(n*.045+axis*.023+z*(.03*sign))*h,n,
                                              color(Bloom,{.979,.827,.53}),{.5,.5,0}});
                    }
                    m.indices.insert(m.indices.end(),{v,v+1,v+2,v+2,v+3,v});
                }
            }
            root = root + axis * (.889 * h);
            if (i == pads - 1 && rng.roll() > .36) {
                for (int k = -1; k <= 1; k += 2) {
                    auto dir = unit(axis + x * (.46 * k));
                    auto a = root + x * (.122 * h * k), b = a + dir * (.164 * h);
                    if(close){
                        floret(m,a,b,h*.084,{.799,.097,.213});
                        floret(m,b-dir*(.031*h),b+dir*(.049*h),h*.053,{.998,.49,.16});
                        continue;
                    }
                    stem(m, Bloom, {.799, .097, .213}, a, b, h * .053, h * .086, 6);
                    stem(m, Bloom, {.951, .335, .16}, b, b + dir * (.062 * h), .081 * h, .019 * h, 6);
                }
            }
        }
    }
}

void rosette(Mesh& m, Vec base, double h, Dice rng, double distance, int variant = -1) {
    double turn = rng.roll() * tau;
    bool yucca = rng.roll() < .53;
    if (variant >= 0) yucca = variant == 28;
    Vec green = yucca ? Vec{.411, .509, .245} : Vec{.252, .508, .432};
    green = green * rng.between(.85, 1.12);
    bool close = distance < 26;
    int count = close ? (yucca ? 39 : 29) : distance < 55 ? 18 : 10;
    bool flowering = hash32(rng.seed) % 100 < 34;
    for (int i = 0; i < count; ++i) {
        double t = (i + rng.roll() * .6) / count;
        Vec d = radial(turn + i * 2.39996);
        double h1 = h * rng.between(.84, 1.18);
        Vec root = base + (d * .032 - up * .053) * h;
        Vec tip = base + (d * (.89 - .79 * t) + up * (.10 + 1.16 * t)) * h1;
        Vec grey = t < .13 ? Vec{.64, .427, .206} : green + Vec{.12, .15, .045} * t;
        double width = (yucca ? .042 : .104) * h * (distance > 26 ? 1.34 : 1.);
        Vec side = cross(d, up) * width;
        auto start=m.vertices.size();
        leaf(m, Blade, grey * rng.between(.79, 1.19), root, tip, side,
             (up * (1. - t) * .24 - d * .104+side*(.56*sin(5.9*i))) * h1, .025 * h,
             distance<9. ? 8 : close ? 5 : 3,
             close ? width * (yucca?.37:.52) : 0);
        if (close && !yucca) {
            // A waxy blue bloom, sunburned margins and a dry apical spine.
            for (auto j=start;j<m.vertices.size();++j) {
                auto& v=m.vertices[j];
                Vec c=Vec(v.material)-Vec{Blade,0.,0.};
                double edge=fabs(v.uv.x*2.-1.);
                if (v.uv.y==1.f) c={.297,.169,.102};
                else c=c+Vec{.11,.009,-.051}*edge+Vec{.079,.078,.084}*(1.-edge);
                v.material=color(Blade,c);
            }
        }
    }
    if (h > .47 && distance < 43 && flowering) {
        Vec bottom = base + up * (.49 * h);
        Vec top = base + (up * 2.38 + radial(turn) * .14) * h;
        stem(m, Bark, {.67, .451, .215}, bottom, top, .019 * h, .006 * h, 5);
        for (int i = 0; i < 19; i++) {
            Vec axis = radial(turn + 2.4 * i);
            Vec p = top - (top - bottom) * (.029 * i);
            Vec q = p + (axis * (.035 + .016 * i) + up * .124) * h;
            stem(m, Blade, {.62, .582, .249}, p, q, .009 * h, .006 * h, 3);
            Vec c = yucca ? Vec{.975, .886, .632} : Vec{.981, .303, .084};
            for (int j = 0; j < 4; j++) {
                auto a = q + radial(2.4 * j) * (.042 * h);
                Vec b=a+(up*(yucca?-.121:.116)+radial(2.4*j)*.065)*h;
                if (distance<10.) floret(m,a,b,.03*h,c);
                else stem(m,Bloom,c,a,b,.025*h,.018*h,3);
            }
        }
    }
}
#include "ground_flora.inl"
#include "climate_ground.inl"
} // namespace

GroundKind groundKind(const Sample& site, uint32_t seed, double patch) {
    // Keep most existing shrubs. Independent seed bits select the family and
    // colour within a patch, so adding a detail tier cannot change a species.
    const double odds = .28 + .08 * site.wash + .08 * std::clamp(patch, 0., 1.);
    if (hash32(seed ^ 0x35cbf312u) / 4294967296. >= odds)
        return GroundKind::Original;
    const double local = .36 + .37 * std::clamp(patch, -.32, .95);
    const bool first = hash32(seed ^ 0xb21898d3u) / 4294967296. < local;
    if (site.latitude>=0.) {
        auto h=habitatOf(site);
        if (h==Habitat::CloudForest || h==Habitat::Rainforest || h==Habitat::Mangrove)
            return first ? GroundKind::Heliconia : GroundKind::SpiderLily;
    }
    if (site.heat < .33)
        return first ? GroundKind::Gentian : GroundKind::Paintbrush;
    if (site.moisture < .32)
        return first ? GroundKind::BarrelCactus : GroundKind::Ocotillo;
    if (site.heat > .71 && site.height < 22)
        return first ? GroundKind::Heliconia : GroundKind::SpiderLily;
    if (site.moisture > .61)
        return first ? GroundKind::LilyOfTheValley : GroundKind::RedTrillium;
    return first ? GroundKind::Lupine : GroundKind::BlackEyedSusan;
}

bool groundPlant(Mesh& m, Vec base, double size, uint32_t seed, double distance,
                 const Sample& site, double patch) {
    auto kind = groundKind(site, seed, patch);
    if (kind == GroundKind::Original) return false;
    GroundFlora{m, base, size, seed, distance}.grow(kind);
    return true;
}

// A low sward independent of the choice of wildflower or tall plant.
// Each fan owns a fixed set of blades. The density slider adds fans and
// distance thins whole fans over a different interval for every root.
void turf(Mesh& m, Vec root, Vec normal, Vec east, uint32_t seed, double distance,
          double vigor, double moisture, double duff, unsigned density) {
    Dice rng{seed};
    Vec across=unit(cross(east,normal));
    east=cross(normal,across);
    const double turn=rng.roll()*tau;
    auto dir=[&](double a) {return east*cos(a)+across*sin(a);};
    const double wet=smooth(.26,.73,moisture);
    const double strength=std::min(1.,density/500.);
    const Vec straw{.64,.484,.226};
    const Vec sap=Vec{.542,.593,.216}+Vec{-.25,-.060,-.055}*wet;
    const Vec wind=dir(turn+.46);
    // A permanent first fan defines the root's outer limit. Higher
    // settings may fill out that footprint without adding distant roots.
    const double reach=24.+7.*rng.roll();
    // Curved, crisscrossing sprays fill the gaps between individual
    // geometric blades. Vary footprint and lean separately from height.
    // The furthest band has a single row, with roots anchored to the slope.
    int rows=4+int((4.+12.*strength)*(.55+.45*vigor));
    for(int i=0;i<rows;++i) {
        Dice spray{hash32(seed+uint32_t(i)*11297u+8347u)};
        // Keep a sparse, overlapping outer skirt. Its density tapers
        // over many update intervals rather than a ring at the player's feet.
        double end=i==0 ? 46.+6.*spray.roll() : i<4 ? 36.+10.*spray.roll() : reach*(.74+.52*spray.roll());
        double fade=1.-smooth(.52*end,end,distance);
        if(fade<.07) continue;
        double a=turn+i*2.39996+spray.between(-.54,.54);
        Vec center=root+dir(a)*(.66*sqrt(spray.roll()))-normal*.017;
        Vec out=dir(spray.roll()*tau);
        Vec width=cross(normal,out)*spray.between(.151,.387);
        double h=spray.between(.142,.357)*(.59+.74*vigor)*fade;
        double spread=smooth(12.,29.,distance);
        width=width*(1.+.64*spread);
        Vec rise=(normal+out*spray.between(-.38,.49)+wind*.23)*(h*(1.+.35*spread));
        double age=std::clamp(.76-.59*wet-.25*vigor+spray.between(-.41,.42),0.,1.);
        Vec tint=(sap+(straw-sap)*age)*spray.between(.88,1.26);
        bool stems=spray.roll()<.067 && vigor>.38;
        if(stems) { tint=(tint+straw)*.56; rise=rise*1.64; width=width*.47; }
        leaf(m,stems ? Oats : (i%2 ? Sedge : Meadow),tint,center,center+rise,
             width*sqrt(fade),out*(-.13*h),.073*h,distance<10. ? 3 : (distance<17. ? 2 : 1));
    }
    if(distance>=reach) return;
    int fans=3+int((4.+9.*strength)*(.31+.69*vigor));
    for(int i=0;i<fans;++i) {
        Dice fan{hash32(seed+uint32_t(i)*3719u)};
        double rank=fan.roll();
        double end=i==0 ? reach : reach*(.47+.53*rank);
        double fade=1.-smooth(.56*end,end,distance);
        if(fade<.06) continue;
        double a=turn+2.39996*i+fan.between(-.55,.55);
        double radius=fan.between(.064,.64);
        Vec base=root+dir(a)*radius-normal*.012;
        double cured=std::clamp(fan.between(-.31,.31)+.92-.83*wet-.37*vigor,0.,1.);
        Vec colorBase=(sap+(straw-sap)*cured)*fan.between(.73,1.12);
        double h=fan.between(.118,.298)*(.62+.76*vigor)*fade;
        double width=fan.between(.0039,.0086)*sqrt(fade);
        int count=4+int(fan.roll()*6.);
        for(int k=0;k<count;++k) {
            Vec out=dir(a+k*2.40+fan.between(-.33,.33));
            Vec acrossBlade=cross(normal,out)*width;
            Vec foot=base+out*fan.between(.009,.121);
            double len=h*fan.between(.62,1.21);
            double bend=fan.between(.11,.76);
            Vec tip=foot+(normal*(1.-.52*bend)+out*bend+wind*.19)*len;
            Vec middle=foot+normal*(len*(.52+.12*bend))+out*(len*bend*.31)+wind*(len*.079);
            Vec blade=colorBase*fan.between(.78,1.19);
            if(fan.roll()<.17) blade=(blade+straw)*.47;
            auto j=uint32_t(m.vertices.size());
            Vec lo=unit(normal*.37-out),hi=unit(normal*.73-out);
            for(double sign:{-1.,1.})
                m.vertices.push_back({foot+acrossBlade*sign,lo,color(SedgeBlade,blade*.62),{0,0,0}});
            for(double sign:{-1.,1.})
                m.vertices.push_back({middle+acrossBlade*(sign*.69),hi,color(SedgeBlade,blade*(.94+.12*sign)),{0,.53,len*.021}});
            quad(m,j);
            if(distance<11.) {
                Vec curl=middle+(tip-middle)*.56+(middle-(foot+tip)*.5)*.27;
                for(double sign:{-1.,1.})
                    m.vertices.push_back({curl+acrossBlade*(sign*.38),unit(hi+normal),
                                          color(SedgeBlade,blade*(1.09+.08*sign)),{0,.78,len*.046}});
                j+=2;
                quad(m,j);
            }
            m.vertices.push_back({tip,normal,color(SedgeBlade,blade*1.16+Vec{.042,.035,.013}),{0,1,len*.074}});
            m.indices.insert(m.indices.end(),{j+2,j+3,j+4});
        }
    }
    if(distance>=17.9) return;
    Vec d=dir(turn), side=dir(turn+1.571);
    double scale=1.-smooth(9.,18.,distance);
    if (rng.roll()<.036+.157*duff) {
        double r=rng.between(.012,.033)*scale;
        Vec p=root+side*.141+normal*(r*.62);
        Vec tip=p+d*rng.between(.18,.37)*scale;
        Vec bark=Vec{.37,.256,.154}*rng.between(.74,1.25);
        stem(m,Bark,bark,p-d*(.23*scale),p,r,r*.87,5);
        stem(m,Bark,bark,p,tip+side*(.064*scale),r*.88,r*.29,5);
        stem(m,Bark,bark*.92,p,(tip+p)*.5-side*(.115*scale)+normal*(.03*scale),r*.55,r*.14,4);
    }
    if (distance>=15.) return;
    double drop=1.-smooth(8.,15.,distance);
    // Sheltered hollows hold prostrate broadleaf plants among the straw.
    if(rng.roll()<(.16+wet*(.39+.22*duff))) {
        Vec center=root+d*.124-normal*.005;
        for(int k=0;k<7;++k) {
            Vec axis=dir(turn+k*2.4);
            double len=rng.between(.093,.239)*drop;
            Vec end=center+(axis+normal*rng.between(.12,.88))*len;
            leaf(m,Blade,Vec{.313,.496,.142}*rng.between(.83,1.25),center,end,
                 cross(normal,axis)*(.19*len),normal*(len*.22),len*.041,3,.029*len);
        }
    }
    if(rng.roll()>.52+.46*duff) return;
    int count=2+int((2.+5.*duff)*rng.roll());
    Vec cluster=root+d*.288;
    for (int i=0; i<count; ++i) {
        Vec axis=dir(turn+rng.between(-2.36,2.36));
        double len=rng.between(.066,.153)*drop;
        Vec start=cluster+axis*rng.between(.035,.279)+normal*(.005+rng.roll()*.005);
        Vec ochre=Vec{.485,.295,.116}*rng.between(.51,1.27);
        leaf(m,Blade,ochre,start,start+axis*len,cross(normal,axis)*(len*.23),
             normal*(len*.076),0.,3,.035*len);
    }
}

void tree(Mesh& m, Vec base, double h, uint32_t seed, double dist, bool palm) {
    if (palm)
        coconut(m, base, h, Dice{seed}, dist);
    else
        conifer(m, base, h, Dice{seed}, dist);
}

void shrub(Mesh& m, Vec base, double h, uint32_t seed, double dist, double moisture, int variant) {
    Dice rng{seed};
    double turn = rng.roll() * tau;
    bool damp = moisture > .49;
    if (variant == 27 || (variant < 0 && moisture < .28 && h > .413 && hash32(seed + 23u) % 100 < 26)) {
        pricklyPear(m, base, h, rng, dist);
        return;
    }
    if (variant == 28 || variant == 29 || (variant < 0 && !damp && rng.roll() < .57)) {
        rosette(m, base, h, rng, dist, variant);
        return;
    }
    bool fern = variant >= 0 ? variant == 30 : damp && rng.roll() < .74;
    bool near = dist < 28;
    // Independent, per-clump habit. All LODs keep the same lean and
    // palette, and the existing species and seed choices stay unchanged.
    Dice habit{hash32(seed+295u)};
    double reach=habit.between(.82,1.14);
    Vec lean=radial(turn+.64)*habit.between(.05,.24);
    Vec green = damp ? Vec{.145,.369,.236} + Vec{.226,.151,-.067}*habit.roll()
                     : Vec{.453, .509, .241};
    bool silver=!damp && rng.roll()<.43;
    bool bloom = variant >= 0 ? variant == 33 : !damp && rng.roll() < .38;
    bool sage=!damp && !bloom;
    if (sage) green=silver ? Vec{.494,.573,.437} : Vec{.457,.534,.369};
    if (bloom) green=silver ? Vec{.367,.482,.237} : Vec{.339,.468,.192};
    Vec baseColor = green * rng.between(.74, 1.1);
    int count = dist < 45 ? 15 : 8;
    for (int i = 0; i < count; i++) {
        double a = turn + 2.4 * i + habit.between(-.26,.26);
        Vec d = radial(a), side = cross(up, d);
        // Alternate old low fronds and new upright shoots. Keep the same
        // first eight branches when the distant mesh drops the rest.
        double t = ((i*4)%15 + rng.roll()*.9)/15.;
        Vec root = base - up * (.125 * h);
        Vec p = base + (d * ((1.07 - .88 * t)*reach) + (up + lean) * (.19 + .92 * t))
                         * (h * rng.between(.79, 1.12));
        double sweep=(fern ? .36 : .118) * (1.12-t) * habit.between(.82,1.19);
        Vec arc = (up*sweep - d*(.09+.057*t) + side*habit.between(-.055,.055)) * h;
        Vec tint = (baseColor + Vec{.102, .086, .001} * t) * rng.between(.81, 1.16);
        tint=tint*(.84+.17*t)+Vec{.083,.041,.009}*((1.-t)*(1.-t));
        if (fern) {
            // Outer fronds reach and droop. Younger leaves rise nearly
            // straight from the middle, without curling back on themselves.
            double width=h*(.198-.054*t)*habit.between(.84,1.12);
            Vec bank=unit(side+up*(.23*sin(2.*a)))*width;
            leaf(m, Fern, tint, root, p, bank, arc, h * .067, dist<9. ? 8 : near ? 5 : 2,
                 near ? .25 * width : 0);
        } else {
            // Expose a woody stool with separate canes at the root. The
            // older outer stems spread before rising into the crown.
            root=root+(d*.046+side*(.027*sin(a*5.)))*h;
            Vec out=p-base;
            double radius=sage ? .83 : .734;
            p=base+out*radius+up*(h*(.194+.099*sin(a*3.1)+.136*t))
                  +side*(h*.083*sin(a*4.));
            arc=arc*.31+(up*(.053-.087*t)+d*(.096+.058*t)+side*(.061*cos(6.7*a)))*h;
            Vec elbow = root + (p - root) * (.217+.054*cos(4.*a)) + arc * .29;
            if (near)
                stem(m, Bark, {.397, .292, .197}, root, elbow, .023 * h, .008 * h, 3);
            double width=(sage?.169:.196)*(.92+.17*cos(a*3.));
            Vec spread=unit(side+cross(unit(p-elbow),side)*(.81*sin(4.71*a)));
            leaf(m, Brush, tint, near ? elbow : root, p, spread*(h*width), arc * .7, h * .059,
                 near ? 2 : 1,dist<9. ? h*.035 : 0.);
            if (near) {
                auto q = p + (side*(.177+.084*cos(a*6.))-d*.252+up*(.094-.32*t))*h;
                Vec bank=unit(cross(unit(q-elbow),side)+side*.52);
                leaf(m, Brush, tint * .93, elbow, q, bank*(width*h), arc * .58, h * .062,
                     2);
                if (bloom && i % 3 == 0) {
                    Vec bud=p-(p-elbow)*.108+arc*.14;
                    auto first=m.vertices.size();
                    flower(m,bud,p+up*(.062*h),.074*h+.007,{.998,.742,.116},a,dist<10.);
                    if(dist<10.)
                        flower(m,bud,bud+side*(.089*h)+up*(.068*h),.054*h,
                               {.966,.592,.104},a+.31,true);
                    // Carry the parent twig's bend through the blossoms.
                    for(auto j=first;j<m.vertices.size();++j) m.vertices[j].uv.z+=float(.049*h);
                }
            }
        }
    }
}

// Broad, twisted kelp blades and slender fans of eelgrass. All sections are
// horizontal, including the curled edges, so h is a hard ceiling even when
// a ribbon folds. The underwater current bends the blades down and sideways.
static void seaweed(Mesh& m, Vec base, double h, Dice rng, double dist, bool tall) {
    double turn=rng.roll()*tau;
    Vec current=radial(rng.between(-.52,.52))*(h*rng.between(.075,.16));
    double gold=rng.roll();
    Vec pigment=tall ? Vec{.121,.476,.346}+Vec{.235,.066,-.175}*gold
                     : Vec{.195,.51,.264}+Vec{.164,.111,-.094}*gold;
    // Thin from the youngest leaves out. Stagger transitions by clump and
    // keep the same leader, colour, length and tip across all detail levels.
    double lod=dist*rng.between(.91,1.09);
    int count=tall ? (lod<10 ? 10 : lod<22 ? 7 : 4)
                   : (lod<10 ? 15 : lod<22 ? 10 : 6);
    int steps=tall ? (lod<7 ? 14 : lod<14 ? 9 : lod<25 ? 5 : 3)
                   : (lod<7 ? 8 : lod<14 ? 5 : lod<25 ? 3 : 2);
    int across=lod<8. ? 2 : 1;
    for (int i=0; i<count; ++i) {
        Vec out=radial(turn+2.4*i+rng.between(-.19,.19)), side=cross(out,up);
        double age=std::min(1.,i/(tall ? 9. : 14.));
        double rise=h*(i==0 ? 1. : rng.between(.74,.995)*(1.-.53*age));
        double spread=std::min(h,.75)*rng.between(.006,tall ? .043 : .086);
        double buried=.025+1.55*spread;
        Vec root=base+out*spread-up*buried;
        Vec fan=out*(h*(tall ? .061+.138*age : .111+.235*age))+current;
        double phase=rng.roll()*tau, waves=rng.between(5.5,8.4);
        Vec curl=side*(rise*rng.between(.026,.053));
        Vec green=pigment*rng.between(.84,1.09);
        double width=std::min(tall ? .098 : .026,h*(tall ? .051 : .022))*rng.between(.75,1.13);
        double drift=rise*rng.between(.105,.177);
        for (int j=0; j<=steps; ++j) {
            double t=double(j)/steps, angle=phase+t*waves;
            double wave=sin(angle), slope=cos(angle);
            Vec center=root+up*((rise+buried)*t)+fan*(t*t)+curl*(t*wave);
            Vec tangent=up*(rise+buried)+fan*(2.*t)+curl*(wave+t*waves*slope);
            Vec edge=unit(side+out*((tall ? .81 : .39)*slope));
            Vec n=unit(cross(tangent,edge));
            // A short stalk opens into a rippled blade, then pinches to a
            // fine point. The raised centre catches the projected caustics.
            double profile=tall ? (.14+.86*smooth(.04,.38,t))*(1.+.115*wave*slope*2.)
                                : .87+.13*wave;
            double w=width*profile*(1.-.982*smooth(tall ? .57 : .66,1.,t));
            Vec shade=green*(.49+.58*t)+Vec{.124*t*t,.048*t,.048*(1.-t)};
            uint32_t row=uint32_t(m.vertices.size());
            for (int k=0;k<=across;++k) {
                double u=double(k)/across, sign=u*2.-1.;
                Vec p=center+edge*(w*sign);
                if (across==2 && k==1) p=p+cross(up,edge)*(.23*w);
                Vec normal=unit(n+edge*(sign*.28));
                Vec tint=shade*(1.12-.16*fabs(sign)+.047*wave*sign);
                m.vertices.push_back({p,normal,color(Kelp,tint),{u,t,drift*t*(.27+.73*t)}});
            }
            if (j) for (int k=0;k<across;++k) {
                uint32_t b=row+k, a=b-across-1;
                m.indices.insert(m.indices.end(),{a,b,a+1,a+1,b,b+1});
            }
        }
    }
}

void grass(Mesh& m, Vec base, double h, uint32_t seed, double dist, double patch, double moisture,
           bool sea, int variant, int card, bool companion) {
    // Only the two main sprays grow blossoms and intricate cotton heads.
    // Keep this floor below grassLod so the pack material switch stays in sync.
    if (variant>=cottonGrass && variant<=mossCampion)
        return climateGround(m,base,h,seed,companion ? std::max(10.,dist) : dist,patch,variant,card);
    Dice rng{seed};
    if (sea) {
        bool tall = variant >= 0 ? variant == 42 : rng.roll() > .56;
        seaweed(m,base,h,rng,dist,tall);
        return;
    }
    double turn = rng.roll() * tau;
    bool lush = moisture > .64;
    Vec green = moisture < .28 ? Vec{.799,.626,.354} : lush ? Vec{.237, .433, .196} : Vec{.428, .574, .201};
    green = green * rng.between(.84, 1.15) + Vec{.115, .044, .02} * patch;
    // Dry seed stalks and last season's straw cluster in the same patch.
    // A separate seed keeps the blade positions and flowers unchanged.
    double straw=smooth(.48,.97,hash32(seed^0x548d3abdu)/4294967296.+patch*.43);
    green=green+(Vec{.71,.574,.268}-green)*(straw*(lush?.18:.38));
    // Reuse the existing sprays for three overlapping layers. The field
    // already includes woodland edges and soil variation. Grazed pockets
    // stay low while sheltered tufts keep their long blades and seed heads.
    // Independent rolls keep the positions of flowers and all roots stable.
    double cover=variant==34 ? 0. : smooth(.27,.46,moisture);
    double pocket=hash32(seed^0x42ac3943u)/4294967296.;
    double low=cover*smooth(.36,.96,pocket-.62*patch);
    double cured=cover*(.14+.68*straw)*(1.-.58*smooth(.42,.88,moisture));
    const Vec hay{.648,.512,.264};
    Vec root = base - up * (.14 * h);
    bool oats = variant >= 0 ? variant == 37 : rng.roll() > .906;
    // Keep the first spray as the clump thins out. Two crossing seed-fixed
    // planes cover oblique views, then just one wide cutout at the horizon.
    double far=card<0 ? 0. : smooth(31.,51.,dist);
    int count = !companion && dist < 29 ? 4 : 3;
    for (int i = 0; i < count; i++) {
        double a = turn + i * 2.4;
        Vec d = radial(a), side = cross(d, up);
        Vec p = root + d * (h * rng.between(.035, .304));
        double size = h * rng.between(.73, 1.16);
        bool heads = i == 0 && oats;
        Species kind = heads ? Oats : (i % 2 ? Meadow : Sedge);
        Vec c = heads ? Vec{.632, .547, .272} : green * rng.between(.85, 1.13);
        if (card>=0 && !i) kind=Species(Spruce+card);
        double width=.867;
        if (!heads) {
            // Squash the height without narrowing the tuft or exposing roots.
            double cut=low*(i%2 ? .44 : .27);
            size*=1.-cut;
            width/=1.-cut;
            p=p+up*(.14*h*cut);
            if (i==1) c=c+(hay-c)*cured;
        }
        if (i==3) {
            double keep=1.-smooth(21.,29.,dist);
            if (keep<.04) continue;
            size*=keep;
        }
        if (far>0.) {
            double keep=i==2 ? 1.-far : i==1 ? 1.-smooth(51.,74.,dist) : 1.;
            if (keep<.04) continue;
            size*=keep*(1.+.14*far);
            width+=.56*far;
            p=p-up*(.09*h*far);
        }
        leaf(m, kind, c, p, p + (up * (heads ? 1.55 : 1.04) + d * .195) * size, side * (size * width),
             d * (-.023 * size), .058 * size,
             !companion && dist < 15 ? 4
             : dist < 26 ? 2
                         : 1);
    }
    if (!companion && dist < 30) {
        // A low, less wind-exposed skirt fans out unevenly. Leave some
        // mineral soil between tufts instead of a continuous grass carpet.
        for (int i = 0; i < 3; i++) {
            double end=30.-i*2.5;
            double keep=1.-smooth(end-7.,end,dist);
            if (keep<.04) break;
            Vec d = radial(turn + 2.1 * i);
            double shortness=cover*(i==0 ? .25 : i==1 ? 1. : .42+.56*pocket);
            Vec p = root + d * (h * (.403+.198*shortness)) + up*(.061*h*shortness);
            double reach=.70+.172*sin(2.1*i+turn);
            Vec tint=green*(.84+.1*i)+Vec{.117,.068,.01}*(straw*(1.-.5*i));
            double growth=1.-.5*shortness;
            tint=tint+(hay-tint)*(cured*shortness);
            double size=h*keep;
            leaf(m, Sedge, tint, p, p + (up * (reach*growth) + d * (.279-.093*shortness)) * size,
                 cross(d, up) * ((.739+.106*shortness)*size), d * (-.019 * size), .042*size*growth, dist < 15 ? 3 : 1);
        }
    }
    if (dist < (companion ? 22. : 29.)) {
        // Keep individual blades past the close tier. Thin the outer blades
        // first, preserving each surviving blade's position, colour and bend.
        Dice blades{seed + 230u};
        bool full=!companion && dist<13.;
        for (int k = 0; k < (companion ? 4 : 8); k++) {
            double end=(companion ? 22. : 29.)-2.*k;
            double keep=1.-smooth(end-6.,end,dist);
            if (keep<.04) break;
            Vec d = radial(turn + k * 2.4);
            Vec p = root + d * (h*blades.between(.14, .84));
            double lean=blades.between(.11,.39);
            Vec q = p + (d * lean + up * blades.between(.42, .88)) * h;
            Vec c = green * blades.between(.76, 1.25);
            // The outer ageing blades curl into the litter before they
            // bleach. Keep this subset fixed through all density settings.
            double age=cured*smooth(.26,.79,hash32(seed+193u*k)/4294967296.);
            c=c+(hay-c)*age;
            q=q+(d-up)*(.173*h*age);
            Vec side = cross(d, up) * (blades.between(.009,.017) * h * keep);
            Vec bow=(up*.31-d*.23)*(h*lean)+side*blades.between(-1.6,1.6)+up*(.103*h*age);
            Vec mid = p + (q - p) * .37 + bow*.75;
            Vec upper = p + (q - p) * (full ? .70 : .56) + bow;
            auto mat = color(SedgeBlade, c*.53+Vec{.0,.004,.026});
            auto n = unit(up*.23-d);
            auto upperNormal=unit(up*(.44+lean)-d);
            uint32_t v = uint32_t(m.vertices.size());
            for (int s : {-1, 1})
                m.vertices.push_back({p + side * s, n, mat, {0, 0, 0}});
            if (full) {
                for (int s : {-1, 1})
                    m.vertices.push_back({mid + side * (.89 * s), n, color(SedgeBlade,c*(.844+.076*s)), {0, .37, .012 * h}});
                quad(m, v);
                v+=2;
            }
            for (int s : {-1, 1})
                m.vertices.push_back({upper + side * ((full?.53:.69) * s), upperNormal,
                                      color(SedgeBlade,c*((full?1.:.93)+.09*s)), {0, full?.7:.56, (full?.04:.026)*h}});
            m.vertices.push_back({q, up, color(SedgeBlade,c+Vec{.121,.079,.02}), {0, 1, .078 * h}});
            quad(m, v);
            m.indices.insert(m.indices.end(), {v + 2, v + 3, v + 4});
        }
    }
    if (!companion && dist < 26 && ((variant >= 38 && variant <= 41) ||
        (variant < 0 && moisture >= .28 && patch > .08 && hash32(seed + 509u) % 100 < (lush ? 7u : 48u)))) {
        Vec petal = rng.roll() > .43 ? Vec{.986, .764, .128} : Vec{.988, .972, .858};
        if (variant == 38) petal = {.986, .764, .128};
        if (variant == 39) petal = {.988, .972, .858};
        if (variant==41 || (variant<0 && patch > .33))
            petal = {.676, .488, .968};
        else if (variant==40 || (variant<0 && patch > .195 && !lush))
            petal = {.994, .159, .067};
        int n = 3 + int(rng.roll() * 4);
        for (int j = 0; j < n; j++) {
            Vec tip =
                base + (radial(j * 2.4 + turn) * rng.between(.19, .72) + up * rng.between(.83, 1.39)) * h;
            flower(m, root, tip, rng.between(.059, .094), petal, turn + j, dist < 10);
        }
    }
}

// Height is measured above the root. Match the high-detail silhouette first,
// then keep the root and scale fixed when switching to a cheaper distant mesh.
bool specimen(Mesh& out, const std::string& species, double height, double distance) {
    static constexpr const char* names[] = {
        "aspen", "coastal-tree", "oak", "joshua-tree", "coconut-palm", "spruce",
        "mesquite", "umbrella-thorn", "pandanus", "fan-palm", "weeping-cedar", "scots-pine",
        "larch", "birch", "cottonwood", "red-maple", "barrel-cactus", "ocotillo",
        "gentian", "paintbrush", "lupine", "black-eyed-susan", "lily-of-the-valley", "red-trillium",
        "heliconia", "spider-lily", "fir-sapling", "prickly-pear", "yucca", "agave",
        "wood-fern", "leafy-shrub", "sagebrush", "flowering-brush", "desert-grass", "meadow-grass",
        "sedge", "wild-oats", "buttercups", "white-daisies", "poppies", "violet-meadow",
        "kelp", "seagrass",
        "black-spruce", "saxaul", "olive-tree", "umbrella-acacia", "kapok",
        "red-mangrove", "tree-fern", "cotton-grass", "feather-grass", "moss-campion"
    };
    auto found = std::find(std::begin(names),std::end(names),species);
    if (found == std::end(names) || !(height>=.02 && height<=10.)) return false;
    int k = int(found - names);
    static_assert(int(TreeForm::BlackSpruce)==16 && int(GroundKind::SpiderLily)==10 &&
                  std::size(names)==mossCampion+1);
    uint32_t seed = hash32(7331u+k);
    auto grow = [&](double d) {
        if (treeFromPack(k)!=TreeForm::Empty) growTree(out,{},8.,seed,d,treeFromPack(k),.34);
        else if (k < 26) GroundFlora{out,{},.65,seed,d}.grow(GroundKind(k-15));
        else if (k == 26) growTree(out,{},2.3,seed,d,TreeForm::Conifer,0.);
        else if (k <= 33) shrub(out,{},.62,seed,d,(k==30||k==31) ? .76 : .22,k);
        else grass(out,{},.52,seed,d,k==41 ? .41 : k==40 ? .26 : .07,
                   k==34 ? .17 : k==36 ? .78 : .46,k==42 || k==43,k);
    };
    grow(0.);
    double top=0.;
    for (const auto& v : out.vertices) top=std::max(top,double(v.pos.y));
    if (top<=0.) return false;
    if (distance>0.) {
        out.vertices.clear();
        out.indices.clear();
        grow(distance);
    }
    double scale=height/top;
    for (auto& v : out.vertices) {
        v.pos=Vec(v.pos)*scale - up*(.5*height);
        v.uv.z*=float(scale);
    }
    return !out.indices.empty();
}
} // namespace skybox::plants
