#include "plants.hpp"

namespace skybox::plants {
namespace {
constexpr Vec up{0, 1, 0};
constexpr double tau = 6.283185307179586, spiral = 2.399963;
Vec radial(double a) {
    return {cos(a), 0, sin(a)};
}
Vec paint(Species kind, Vec c) {
    return {double(kind) + std::clamp(c.x, .004, .996), c.y, c.z};
}
struct Dice {
    uint32_t state;
    double roll() { return hash32(state += 15121u) / 4294967296.; }
    double range(double a, double b) { return mix(a, b, roll()); }
};
void connect(Mesh& m, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    m.indices.insert(m.indices.end(), {a, b, c, c, b, d});
}

Vec curve(Vec a, Vec b, Vec c, Vec end, double t) {
    double s = 1. - t;
    return a * (s * s * s) + b * (3 * s * s * t) + c * (3 * s * t * t) + end * (t * t * t);
}

// Transport the cross section along a curved, tapering limb. The flare at
// the lower two rings blends a secondary limb into its parent.
void limb(Mesh& m, Vec tint, Vec a, Vec b, Vec c, Vec end, double radius, double tip, int sides,
          int steps, Species bark) {
    Vec tangent = unit(b - a);
    Vec across = unit(cross(tangent, fabs(tangent.x) < .85 ? Vec{1, 0, 0} : Vec{0, 0, 1}));
    auto first = uint32_t(m.vertices.size());
    double length = (b - a).length() + (c - b).length() + (end - c).length();
    for (int j = 0; j <= steps; j++) {
        double t = double(j) / steps, s = 1 - t;
        Vec point = curve(a, b, c, end, t);
        Vec axis = unit((b - a) * (s * s) + (c - b) * (2 * s * t) + (end - c) * (t * t));
        Vec side = unit(cross(axis, across));
        across = cross(side, axis);
        double r = mix(radius, tip, t) * (1. + .33 * s * s * s * s);
        double taper=(radius-tip+1.32*radius*s*s*s)/std::max(.001,length);
        for (int k = 0; k <= sides; k++) {
            double u = double(k) / sides;
            double phi = tau * u;
            Vec n = across * cos(phi) + side * sin(phi);
            // Fluting fades into the leader. Follow the slope of the
            // growing trunk instead of lighting it as a cylinder.
            double ribs=5.*phi+t*1.02, ridge=cos(ribs);
            double depth=(bark==PalmTrunk?.033:.084)*(.46+.54*s);
            Vec slope=n+axis*taper;
            if(sides>=10) {
                double fluting=3.6*sin(ribs)+.94*sin(3.*phi-2.8*t);
                slope=slope+cross(axis,n)*(depth*fluting);
            }
            // Cool the lower face and root flares, catch light on the
            // high side of the branches. Keep the same bark UVs at forks.
            double shade=(.68+.32*t)*(.963+.05*cos(4.*phi)+.084*ridge+.086*n.y);
            Vec bounce=Vec{.014,.016,.041}*(s*(1.-n.y))+Vec{.045,.029,.008}*std::max(0.,n.y);
            auto col=paint(bark,tint*shade+bounce);
            m.vertices.push_back({point+n*(r*(1.+depth*ridge)),unit(slope),col,{u,t*length,0.}});
            if (k && j) {
                auto i = first + j * (sides + 1) + k;
                connect(m, i - sides - 2, i - sides - 1, i - 1, i);
            }
        }
    }
}

// The crown is made from overlapping irregular masses. Their outer sprays
// use the same rounded lighting normals so each bough reads as one form.
void crown(Mesh& m, Vec center, double r, Vec tint, uint32_t seed, double dist, double aspect,
           bool compact=false) {
    Dice shape{seed};
    double spin = shape.roll() * tau;
    Vec major = radial(spin), minor = cross(up, major);
    double h = aspect * shape.range(.77, 1.12);
    tint=tint*.922+Vec{.004,.008,.021};
    double core = .522 + .237 * smooth(28., 90., dist);
    // Share the poles. Three six-vertex belts take the same memory as
    // the old pentagonal far crown and avoid all its collapsed triangles.
    int rings = compact ? 2 : dist < 15 ? 6 : dist < 64 ? 5 : 4;
    int sides = compact ? 5 : dist < 15 ? 11 : dist < 32 ? 9 : dist < 64 ? 8 : 6;
    double skew = shape.range(-.22, .22);
    double detail=1.-.67*smooth(24.,76.,dist);
    auto start = uint32_t(m.vertices.size());
    m.vertices.push_back({center-up*(h*r*core),up*(-1.),paint(Crown,tint*.51),{0.,spin,.019}});
    m.vertices.push_back({center+up*(h*r*core),up,paint(Crown,tint),{1.,spin,.048}});
    for (int j = 1; j < rings; ++j) {
        double v = double(j) / rings, phi = (v - .5) * tau * .5;
        double breadth = cos(phi) * (.94 + .12 * sin(tau * v));
        for (int k = 0; k < sides; k++) {
            double a = tau * (k+.41*(j%2)) / sides;
            double irregular=.166*sin(3*a+spin)+.105*cos(5*a+1.9*v);
            double edge=1.+irregular*(sides<=6?.84:1.15);
            double dy = .132 * cos(2 * a + spin) * breadth;
            Vec n = major * cos(a) + minor * sin(a);
            Vec p = (major * (cos(a) * 1.09) + minor * (sin(a) * .86)) * (breadth * edge);
            p = p + up * ((sin(phi) + dy) * h + skew * p.x);
            double flank=cos(3*a+spin);
            Vec normal = unit((n - cross(up,n)*(.284*flank*detail)) * (cos(phi) * .82)
                              + up * (sin(phi) * .95 + .45));
            double gradient = .386 + .534 * v + .072 * flank + .42*detail*irregular;
            double bend = .019 + .029 * v;
            m.vertices.push_back(
                {center + p * (r * core), normal, paint(Crown, tint * gradient+Vec{.013,.014,.038}*(1.-v)),
                 {v, spin+dot(p,major)+.56*dot(p,minor), bend}});
            auto row=start+2+(j-1)*sides;
            auto a0=row+k,a1=row+(k+1)%sides;
            if(j==1) m.indices.insert(m.indices.end(),{start,a1,a0});
            else if(j%2) connect(m,a0-sides,a1-sides,a0,a1);
            else connect(m,a0,a0-sides,a1,a1-sides);
            if(j==rings-1) m.indices.insert(m.indices.end(),{a0,a1,start+1});
        }
    }
    // On open trees retain the irregular sprays outside each small lobe,
    // even when a single belt is enough to support the mass of leaves.
    if (dist > 98 && !compact)
        return;
    int count = compact ? (dist<166. ? 3 : 1) : dist < 31 ? 46 : dist < 51 ? 27 : dist < 73 ? 15 : 7;
    for (int j = 0; j < count; j++) {
        double a = j * spiral + spin;
        // A second irrational step distributes the sprays from pole to
        // pole even when a shorter prefix is used for a distant crown.
        double band=fmod(.41421356237*j+spin/tau,1.);
        double phi=asin(mix(-.935,.968,band)+shape.range(-.03,.03));
        Vec d = major * cos(a) + minor * sin(a);
        Vec n = unit(d * cos(phi) + up * sin(phi));
        double edge = 1. + .166 * sin(3 * a + spin) + .105 * cos(5 * a + 1.9 * (phi / 3.142 + .5));
        Vec point = (major * (cos(a) * 1.09) + minor * (sin(a) * .86)) * (edge * .87 * cos(phi));
        point = point + up * (h * sin(phi) * .89 + skew * point.x);
        Vec azimuth = unit(cross(n, up));
        double twist = shape.range(-2.8, 2.8);
        Vec across = azimuth * cos(twist) + cross(n, azimuth) * sin(twist);
        Vec out = unit(n * shape.range(.33, .84) + cross(across, n) + up * .21);
        Vec normal = unit(n + up * .44);
        double size=r*shape.range(.63,1.04)*std::max(1.,.86+.19*h)*(1.+.26*smooth(24.,75.,dist));
        Vec root = center + point * (.925 * r) - out * (size * .412) - n * (r * .071);
        double exposure = std::clamp(sin(phi)*.54+.52,0.,1.);
        double shade = shape.range(.82, 1.08) * (.711 + .389 * exposure);
        // A common colour for the shoots of each lobe avoids a uniform
        // ball of foliage. Keep the transition stable across detail tiers.
        double lobe=(edge-1.)*detail;
        Vec shoot=tint*(1.+.25*lobe)+Vec{.153,.079,-.047}*lobe;
        double rake=cos(a*3.);
        // Droop alternate sprays over the crown. Tip light is warmer
        // than the underside and reads as layered groups of leaves.
        int rows=dist<18. && j%2==0 ? 2:1;
        auto base = uint32_t(m.vertices.size());
        for (int row=0;row<=rows;row++) {
            double t=double(row)/rows, bow=4.*t*(1.-t);
            Vec glow=Vec{.092,.054,.013}*(t*exposure)
                    +Vec{.012,.026,.064}*(1.-t*exposure);
            for (int s : {-1, 1}) {
                double bank=.168*s*t*rake;
                Vec p=root+(out*t+across*((.536+.131*t)*s+.14*rake*bow)+normal*(.15*bow+bank)
                            -up*((.136+.22*lobe)*t*t*(1.-exposure)))*size;
                Vec pigment = paint(Spray, shoot * (shade * (.652 + .479 * t + bank*.61))+glow);
                m.vertices.push_back({p,
                                      unit(normal + across * (.36*s-.14*rake*t)+out*(.68*t-.34)),
                                      pigment,
                                      {s * .5 + .5, t, .023 + .041 * t}});
            }
            if(row) {
                connect(m,base,base+1,base+2,base+3);
                base+=2;
            }
        }
    }
}
// The oldest blades hang below the living crown in a dry skirt. The
// independent seed keeps each branch in place as the blade count changes.
void fan(Mesh& m, Vec center, Vec axis, double size, uint32_t key, double distance) {
    Dice rng{key};
    Vec e = unit(cross(axis, {0, 0, 1})), f = cross(axis, e);
    int count = distance < 22 ? 104 : distance < 47 ? 52 : 22;
    int rows = distance < 11 ? 4 : distance < 22 ? 3 : 2;
    Vec green = Vec{.416, .49, .176} * rng.range(.84, 1.17);
    for (int i = 0; i < count; i++) {
        double t = (i + rng.roll() * .78) / count;
        double a = spiral * i;
        Vec out = e * cos(a) + f * sin(a), side = cross(out, axis);
        double elevation = mix(-1.41, 1.46, t);
        double length = rng.range(.72, 1.11) * size;
        Vec leaf = out * cos(elevation) + axis * sin(elevation);
        Vec base = center + (out * .137 + axis * (.42 * t - .283)) * size;
        double width = size * (distance < 22 ? .071 : distance < 47 ? .106 : .148);
        Vec tone =
            (t < .266 ? Vec{.548, .348, .175} : green + Vec{.218, .181, .023} * t) * rng.range(.77, 1.17);
        for (int j = 0; j <= rows; j++) {
            double u = double(j) / rows;
            double arch=.069+.164*(1.-smooth(.17,.46,t));
            double curl=.057*sin(a);
            Vec point=base+leaf*(length*u)+(axis*arch+side*curl)*(size*4.*u*(1.-u));
            Vec normal = unit(axis * cos(elevation) - out * sin(elevation)
                              + leaf*(arch*(8.*u-4.))+side*(curl*3.*u));
            for (int sign : {-1, 1}) {
                Vec p = point + side * (width * sign * (1. - u * u));
                m.vertices.push_back({p,
                                      unit(normal + side * (.52 * sign)),
                                      paint(Blade,tone*(.443+.647*u+.065*sign)+Vec{.096,.051,.016}*(u*u)),
                                      {.5 + sign * .48, u, .039 * length * u}});
            }
            if (j) {
                auto k = uint32_t(m.vertices.size()) - 4;
                connect(m, k, k + 1, k + 2, k + 3);
            }
        }
    }
    // Spikes of cream bells on the tips of selected mature branches.
    if (hash32(key) % 5 == 0 && distance < 38) {
        Vec tip = center + axis * (size * 1.73);
        limb(m, {.631, .548, .345}, center, center + axis * (size * .61), tip - axis * (size * .52), tip,
             size * .047, size * .013, 4, 2, SmoothBark);
        for (int j = 0; j < 26; j++) {
            Vec side = e * cos(j * spiral) + f * sin(j * spiral);
            double t = j / 26.;
            Vec start = tip - axis * (t * size * .69);
            Vec bud = start + (side * (.08 + .23 * t) + axis * .081) * size;
            Vec bottom = bud - axis * (size * .137);
            Vec cream = paint(Bloom, Vec{.979, .928, .719} * rng.range(.84, 1.12));
            for (int k = 0; k < 4; k++) {
                Vec d = radial(k * tau * .25) * (.06 * size),
                    q = radial((k + 1) * tau * .25) * (.06 * size);
                m.triangle(start, bud + d, bud + q, cream);
                m.triangle(bud + q, bud + d, bottom, cream);
            }
        }
    }
}
#include "climate_trees.inl"
} // namespace

void joshua(Mesh& m, Vec base, double h, uint32_t seed, double dist) {
    Dice rng{seed};
    Vec bark{.554, .403, .267};
    double angle = rng.roll() * tau;
    Vec lean = radial(angle);
    Vec fork = base + (up * rng.range(.34, .56) + lean * .073) * h;
    bool close = dist < 34.;
    limb(m, bark, base - up * (h * .11), base + up * (h * .12), fork - (lean * .081 + up * .13) * h, fork,
         h * .052, h * .037, close ? 14 : 6, close ? 9 : 3, JoshuaBark);
    int arms = 3 + int(rng.roll() * 3);
    for (int i = 0; i < arms; i++) {
        Vec d = radial(angle + i * spiral);
        Vec axis = unit(up + d * rng.range(-.15, .55));
        double length = h * rng.range(.61, 1.02);
        Vec elbow = fork + (d * rng.range(.17, .43) + up * rng.range(-.093, .23)) * length;
        Vec bud = elbow + axis * (length * rng.range(.125, .33));
        if (i == 0)
            bud = fork + (up * .531 + d * .102) * length;
        Vec a = fork - up * (.026 * h), b = fork + d * (.098 * h) + up * (.071 * h),
            c = bud - axis * (.163 * length);
        limb(m, bark, a, b, c, bud, h * .029, h * .021, close ? 8 : 5, close ? 6 : 4, JoshuaBark);
        fan(m, bud, axis, h * rng.range(.121, .177), seed + i * 431u, dist);
        if (i % 2 == 1) {
            Vec joint = curve(a, b, c, bud, .5);
            Vec next = unit(up * .87 + cross(d, up) * .51);
            Vec tip = joint + next * (.201 * h);
            limb(m, bark * .9, joint, joint + cross(d, up) * (.064 * h), tip - up * (h * .14), tip,
                 .024 * h, .016 * h, close ? 7 : 4, 4, JoshuaBark);
            fan(m, tip, next, .125 * h, seed + i * 133u, dist);
        }
    }
}

void broadleaf(Mesh& m, Vec base, double h, uint32_t seed, double dist, TreeForm form, double autumn) {
    Dice rng{seed};
    bool pale = form == TreeForm::Aspen;
    Species bark = pale ? AspenBark : SmoothBark;
    bool tropical = form == TreeForm::Coastal;
    auto angle = rng.roll() * tau;
    Vec turn = radial(angle), side = cross(up, turn);
    Vec trunk = pale ? Vec{.889, .838, .711} : tropical ? Vec{.417, .319, .246} : Vec{.501, .329, .216};
    double bend = h * rng.range(.036, .105);
    Vec crook = base + up * (.215 * h) + turn * bend;
    Vec fork = base + up * (h * (pale ? .464 : .33 + .077 * rng.roll())) + turn * (bend * .64) +
               side * (.43 * bend);
    Vec lead = fork + (up * .47 - turn * .076 + side * .078) * h;
    double radius = h * (pale ? .015 : tropical ? .032 : .035);
    bool near = dist < 39;
    limb(m, trunk, base - up * (.17 * h), crook - up * (.19 * h), crook + up * (.067 * h), fork,
         1.27 * radius, radius * .68, near ? 16 : 6, near ? 9 : 4, bark);
    Vec leaderStart = fork - up * (radius * .5), leaderBend = fork + up * (h * .113) - turn * (.09 * h),
        leaderTip = lead - up * (.135 * h);
    limb(m, trunk, leaderStart, leaderBend, leaderTip, lead, radius * .66, .008, near ? 7 : 4,
         near ? 5 : 3, bark);
    if (near) {
        for (int i = 0; i < 5; i++) {
            auto d = radial(angle + i * spiral);
            Vec foot = base + turn * (bend * .71);
            limb(m, trunk * .87, foot + up * (radius * 2.65), foot + d * radius + up * radius,
                 foot + d * (radius * 2.2),
                 foot + d * (radius * (3.27 + .38 * cos(i * 2.))) - up * (radius * 2.39), radius * .555,
                 radius * .14, 5, 4, bark);
        }
    }
    double width = h * (pale ? .186 : tropical ? .395 : .439) * rng.range(.84, 1.15);
    Vec green = tropical ? Vec{.171, .448, .182} : Vec{.391, .623, .154};
    if (pale)
        green = {.552, .681, .152};
    double hue = std::clamp(autumn + rng.range(-.17, .17), 0., 1.);
    Vec gold = {.925, .594, .098}, ember = {.848, .205, .079};
    Vec tint = green + (gold - green) * smooth(.18, .60, hue) + (ember - gold) * smooth(.61, .99, hue);
    tint = tint * rng.range(.86, 1.06);
    int count = pale ? 10 : 9;
    for (int i = 0; i < count; i++) {
        double t = (i + rng.roll() * .45) / count;
        double a = angle + spiral * i;
        auto d = radial(a), lat = cross(up, d);
        double v = std::max(0., (t - .34) * .87);
        Vec origin = curve(leaderStart, leaderBend, leaderTip, lead, v);
        Vec end = base + turn * (bend * .82) + up * (h * (.463 + .466 * t + rng.range(-.054, .068))) +
                  d * (width * (1. - .56 * t) * rng.range(.71, 1.14));
        Vec elbow =
            origin + (end - origin) * .57 + lat * (width * rng.range(-.19, .19)) - up * (.047 * h);
        auto branchRadius = radius * (.38 - .21 * t);
        Vec start = origin - up * (branchRadius * .24),
            bendOut = origin + d * (width * .34) + up * (.083 * h);
        Vec bendIn = elbow - up * (h * .021);
        limb(m, trunk, start, bendOut, bendIn, end, branchRadius, .008, near ? 6 : 3,
             near        ? 5
             : dist < 77 ? 3
                         : 1,
             bark);
        Vec color = (tint + Vec{.119, .117, .026} * t) * rng.range(.83, 1.09);
        double r = h * (pale ? .119 : .183) * rng.range(.79, 1.23);
        uint32_t key = hash32(seed + i * 29u);
        crown(m, end, r, color, key, dist, pale ? .972 : .579);
        if (dist < 64.) {
            Vec tip = origin + (end - origin) * .66 + lat * (r * .852) - up * (r * .34);
            Vec joint = curve(start, bendOut, bendIn, end, .5);
            limb(m, trunk, joint, joint + lat * (r * .38), tip - up * (r * .4), tip, branchRadius * .55,
                 .004, 4, 3, bark);
            crown(m, tip, r * .695, color * .875, key + 75, dist + 16, .535);
        }
    }
    crown(m, lead + up * (.088 * h), width * .535, tint + Vec{.096, .122, .046}, seed + 89u, dist,
          pale ? 1.14 : .63);
}

namespace {
// Low, wind-bent mesquite, a flat-topped thorn, the high forks of a cottonwood
// and a round maple. Branches fork a second time below the crown, where the
// scaffold is visible against the sky. Detail never consumes the shape RNG.
void spreading(Mesh& m, Vec base, double h, uint32_t seed, double dist, TreeForm form, double season) {
    bool thorn = form == TreeForm::UmbrellaThorn, scrub = form == TreeForm::Mesquite;
    bool dry = thorn || scrub, maple = form == TreeForm::RedMaple;
    Dice rng{seed};
    double spin = tau * rng.roll();
    Vec wind = radial(spin), drift = cross(wind, up);
    double reach = (thorn ? .56 : scrub ? .48 : maple ? .258 : .302) * h;
    double forkHeight = (thorn ? .47 : scrub ? .21 : maple ? .265 : .389) * h;
    double radius = (scrub ? .052 : thorn ? .03 : maple ? .026 : .034) * h;
    Vec trunk = dry ? Vec{.386, .249, .175} : maple ? Vec{.41, .303, .265} : Vec{.398, .328, .239};
    Vec fork = base + up * forkHeight + wind * (h * rng.range(.025, scrub ? .21 : .093));
    bool close = dist < 39;
    limb(m, trunk, base - up * (.14 * h), base + up * (.19 * h) - wind * (.043 * h),
         fork - up * (.079 * h) + drift * (.097 * h), fork, 1.21 * radius, .79 * radius,
         close ? 14 : 5, close ? 9 : 4, Bark);
    Vec tint = scrub ? Vec{.372, .452, .179} : thorn ? Vec{.491, .559, .196}
                 : maple ? Vec{.811, .178, .071} : Vec{.344, .526, .143};
    Vec autumn = maple ? Vec{.954, .433, .087} : Vec{.844, .626, .145};
    if (!dry)
        tint = tint + (autumn - tint) * smooth(-.29, .52, season + rng.range(-.19, .16));
    int count = scrub ? 5 : thorn ? 6 : 7;
    double aspect = thorn ? .274 : scrub ? .602 : maple ? .99 : 1.23;
    for (int i = 0; i < count; ++i) {
        double t = double(i) / (count - 1);
        Vec out = radial(spin + i * spiral + rng.range(-.13, .13)), side = cross(up, out);
        double rise = thorn ? .323 : scrub ? .23 + .275 * t : maple ? .209 + .39 * t : .251 + .318 * t;
        double spread = thorn ? 1. - .4 * t : 1. - .71 * t;
        Vec a = fork - up * (.38 * radius);
        Vec b = a + (up * (dry ? .05 : .144) + side * rng.range(-.093, .067)) * h + out * (.323 * reach);
        Vec tip = fork + up * (h * (rise + rng.range(-.053, .052))) +
                  out * (spread * reach * rng.range(.81, 1.08));
        Vec c = tip - up * (.15 * h) + side * (.18 * reach);
        limb(m, trunk, a, b, c, tip, radius * .46, radius * .063, close ? 6 : 4,
             close ? 5 : 3, Bark);
        double r = (thorn ? .349 : scrub ? .214 : maple ? .21 : .168) * h * rng.range(.83, 1.1);
        Vec green = (tint + Vec{.079, .098, .022} * t) * rng.range(.89, 1.07);
        uint32_t key = hash32(seed + i * 991u);
        crown(m, tip, r, green, key, dist, aspect,thorn && dist>98.);
        if (dist < 65.) {
            Vec joint = curve(a, b, c, tip, .52);
            Vec end = tip + (side * .86 - up * (thorn ? .09 : .49) - out * .43) * r;
            limb(m, trunk, joint, joint + side * (.43 * r), end - up * (.47 * r), end,
                 radius * .21, .018 * radius, 4, 3, Bark);
            crown(m, end, r * .711, green * .91, key + 47u, dist + 17., aspect * .89);
        }
    }
}

// Paired birch stems with open white bark between pendant fans of leaves.
void birch(Mesh& m, Vec base, double h, uint32_t seed, double dist, double season) {
    Dice rng{seed};
    double angle = tau * rng.roll();
    Vec white{.928, .895, .818}, gold{.871, .647, .149}, lime{.49, .621, .187};
    Vec green = lime + (gold - lime) * smooth(-.18, .47, season + rng.range(-.13, .11));
    bool close = dist < 42.;
    for (int stem = 0; stem < 2; ++stem) {
        double height = h * (stem ? .763 : 1.);
        Vec out = radial(angle + tau * .5 * stem);
        Vec a = base - up * (h * .123), b = base + up * (.213 * height);
        Vec tip = base + up * height + out * (h * (stem ? .218 : .104));
        Vec c = tip - up * (height * .39) + cross(up, out) * (.06 * h);
        limb(m, white, a, b, c, tip, height * .015, height * .002, close ? 10 : 5,
             close ? 9 : 5, AspenBark);
        for (int i = 0; i < 6; ++i) {
            double t = i / 5.;
            auto d = radial(angle + stem * 2.81 + spiral * i);
            Vec start = curve(a, b, c, tip, .432 + .49 * t);
            double reach = (.183 - .148 * t) * height * rng.range(.81, 1.16);
            Vec end = start + d * reach + up * (.092 * height);
            Vec peak = end + (up * .57 - d * .33) * reach;
            limb(m, white * .71, start, start + up * (.127 * height), peak, end, .0059 * height,
                 .001 * height, close ? 5 : 3, close ? 4 : 2, SmoothBark);
            double size = (.122 - .047 * t) * h;
            Vec tint = green * rng.range(.87, 1.11);
            crown(m, end, size, tint, hash32(seed + stem * 678u + i * 31u), dist, .89);
            if (dist < 63.) {
                for (int j = 0; j < 5; ++j) {
                    Vec w = radial(angle + j * spiral);
                    Vec p = end + w * (.52 * size);
                    Vec q = p + (w * .33 - up * (1.6 + .38 * sin(i + j * 3.))) * size;
                    leaf(m, Spray, tint, p, q, cross(up, w) * (.29 * size), w * (.14 * size), .06, 2);
                }
            }
        }
    }
}

// Young firs carry whorls almost to the ground. Reuse the compact profile
// for distant mature firs, matching their seeded lean, crown and clear stem.
void compactFir(Mesh& m, Vec base, double h, uint32_t seed, double dist) {
    bool young = h < 5.9, close = dist < 28.;
    auto roll = [&] { return hash32(seed += 13713u) / 4294967296.; };
    double spin = tau * roll();
    Vec axis = up + radial(spin) * (roll() * .055);
    double width = h * mix(.176, .252, roll()) * (young ? 1.22 : 1.);
    double bare = mix(.10, .32, roll()) * (young ? .59 : 1.);
    Vec bark = Vec{.409, .261, .164} * mix(.7, 1.12, roll());
    Vec green = Vec{.168, .329, .202} + Vec{.154, .154, .028} * roll();
    double shade = mix(.82, 1.17, roll()), droop = mix(.05, .34, roll());
    Vec tip = base + axis * h;
    limb(m, bark, base - up * (.12 * h), base + axis * (.31 * h), base + axis * (.64 * h),
         tip, .017 * h, .0013 * h, close ? 6 : 4, close ? 3 : 1, Bark);
    int levels = young ? (close?8:6) : 9;
    for (int i = 0; i < levels; ++i) {
        double f = (i + .19) / levels;
        Vec root = base + axis * (h * mix(bare, 1., f));
        int count = close ? 6 : 4;
        Vec tint = (green + Vec{.105,.129,.016} * f) * (shade * (.79 + f * .28));
        for (int j = 0; j < count; ++j) {
            Vec out = radial(spin + i * spiral + tau * (j + .37 * roll()) / count);
            Vec side = cross(up, out);
            double reach = width * pow(1.-f,.69) * mix(.85,1.14,roll());
            Vec end = root + (out + up * (.44 * f - droop + .4 * roll() - .23)) * reach;
            Vec arc=up*(-.09*reach);
            Vec joint=root+up*(.031*h*sin(i*2.13+j*4.73));
            leaf(m,Spruce,tint,joint,end,(side+up*.29)*(reach*(close?.431:.626)),
                 arc,.039,close?2:1,dist<10.?.043*reach:0.);
            if (close || j % 2 == 0)
                leaf(m,Fir,tint*.86,joint,end-up*(reach*.15),
                     (up-side*.32)*(.34*reach+.018*h),arc,.034);
            if (close && i<levels-1) {
                Vec p=joint+(end-joint)*.49+arc;
                Vec twig=out*.21+side*(j%2?.33:-.33)+up*(.23*f-.19);
                leaf(m,Fir,tint*1.086,p,p+twig*reach,(side+up*.61)*(.164*reach),
                     arc*.21,.04,1,0.,.01);
            }
        }
    }
    for (int i = 0; i < 2; ++i)
        leaf(m, Fir, green * 1.25, tip - up * (.144 * h), tip + up * (.014 * h),
             radial(spin + i * tau * .25) * (.034 * h), {}, .033);
}

// Cedar limbs sag into curtains, larch twigs turn upwards and Scots pines
// carry irregular tufts high on a bent, russet trunk. The needle cards sit
// on the same boughs at every distance, with smaller sprays near the viewer.
void needleTree(Mesh& m, Vec base, double h, uint32_t seed, double dist, TreeForm form, double season) {
    bool cedar = form == TreeForm::WeepingCedar, pine = form == TreeForm::ScotsPine;
    bool close = dist < 37., medium = dist < 72.;
    Dice rng{seed};
    double angle = tau * rng.roll();
    Vec wind = radial(angle);
    Vec a = base - up * (.13 * h), b = base + (up * .427 - wind * (pine ? .136 : .044)) * h;
    Vec tip = base + (up + wind * rng.range(.023, pine ? .199 : .09)) * h;
    Vec c = tip - up * (.391 * h) + wind * ((pine ? .112 : .029) * h);
    Vec bark = pine ? Vec{.536, .311, .187} : Vec{.409, .256, .16};
    limb(m, bark, a, b, c, tip, .021 * h, .001 * h, close ? 11 : 6, close ? 9 : 5, Bark);
    Vec green = cedar ? Vec{.162, .333, .276} : pine ? Vec{.207, .385, .228} : Vec{.431, .606, .201};
    if (!pine && !cedar)
        green = green + (Vec{.848,.527,.096} - green) * smooth(-.21,.61,season + rng.range(-.16,.14));
    green = green * rng.range(.85, 1.11);
    int tiers = pine ? 6 : 10, count = pine ? 4 : 6;
    double bare = pine ? .492 : cedar ? .316 : .241;
    // A few snapped and weathered lower branches beneath the live boughs.
    if (close) {
        for (int j = 0; j < (pine ? 10 : 5); ++j) {
            Vec d = radial(angle + j * spiral);
            Vec p = curve(a, b, c, tip, mix(.15, bare, .27 + .69 * rng.roll()));
            double length = h * rng.range(.038,.087);
            Vec q = p + (d - up * rng.range(.1,.53)) * length;
            Vec mid = p + (q-p) * .6 - up * (.137 * length);
            limb(m, bark * .76, p, p + d * (.14 * length), mid, q,
                 .0047 * h, .0013 * h, 4, 3, Bark);
            Vec off = (q + p) * .5 - up * (.068 * length);
            Vec end = off + (cross(up,d) * .32 + d * .23 + up * .14) * length;
            limb(m, bark * .69, off, off + d * (.12 * length), end - up * (.1 * length),
                 end, .0017 * h, .00047 * h, 3, 2, Bark);
        }
    }
    for (int i = 0; i < tiers; ++i) {
        double t = double(i) / tiers;
        double span = h * (pine ? .263 : cedar ? .254 : .192) * (1. - t * (pine ? .61 : .84));
        for (int j = 0; j < count; ++j) {
            Dice branch{hash32(seed + i * 413u + j * 341u)};
            double u = t + branch.range(.032, .66) / tiers;
            Vec start = curve(a, b, c, tip, mix(bare, .992, u));
            Vec out = radial(angle + spiral * i + (j + branch.range(-.218, .22)) * tau / count);
            Vec side = cross(up, out);
            double reach = span * branch.range(pine ? .59 : .79, 1.16);
            double rise = (pine ? .27 : cedar ? -.51 : -.032) + branch.range(-.21, .17) + t * .29;
            Vec end = start + (out + up * rise) * reach;
            Vec arc = up * ((cedar ? .217 : -.154) * reach);
            Vec tint = green * (branch.range(.71, .973) + t * .297);
            if (!medium && j % 3 == 1 && !pine)
                continue;
            if (close || (pine && medium)) {
                Vec p = (end - start) / 3.;
                limb(m, bark, start, start + p + arc * 1.33, end - p + arc * 1.33, end,
                     (pine ? .007 : .004) * h, .0009 * h, close ? 4 : 3, close ? 3 : 2, Bark);
            }
            if (pine) {
                // Crossed lower sprays connect the stem to each cluster of shoots.
                Vec joint = start + (end - start) * .429 + arc * .98;
                Vec lower = end + out * (.056 * h) - up * (.017 * h);
                double breadth = (.059 * h + .208 * reach);
                leaf(m, Spruce, tint * .78, medium ? joint : start, lower, side * breadth,
                     arc * .31, .04, close ? 2 : 1, dist<12.?.083*breadth:0.);
                leaf(m, Fir, tint * .81, medium ? joint : start, lower, up * (.58 * breadth),
                     arc * .31, .04, close ? 2 : 1);
                for (int k = 0; k < (close ? 9 : medium ? 6 : 3); ++k) {
                    auto d = radial(spiral * k + j);
                    Vec point = end + (d + up * branch.range(-.19,.74)) * (.058 * h + .238 * reach);
                    double jointAt=branch.range(.49,.79);
                    auto p = start + (end-start)*jointAt + arc*(4.*jointAt*(1.-jointAt));
                    Vec bank=cross(up,d)+up*branch.range(-.63,.6);
                    leaf(m, Fir, tint*branch.range(.81,1.08), p, point, bank * (.061 * h), up * (.014 * h),
                         .052, close ? 2 : 1);
                }
                continue;
            }
            double width = reach * (medium ? .381 : .504);
            leaf(m, cedar ? Spruce : Fir, tint, start, end, side * width, arc, .048, medium ? 3 : 1,
                 dist<12.?.118*width:0.);
            leaf(m, Fir, tint * .844, start, end, unit(up + side * .42) * (.7 * width),
                 arc, .05, close ? 3 : 1);
            if (medium) {
                for (int k = 0; k < (close ? 5 : 2); ++k) {
                    double f = .707 + .217 * cos(k * spiral);
                    Vec p = start + (end - start) * f + arc * (4. * f * (1. - f));
                    Vec lateral = side * (k % 2 == 1 ? -1. : 1.);
                    Vec twig = (out * .19 + lateral * .245 + up * (cedar ? -.61 : .29)) * reach;
                    leaf(m, cedar ? Spruce : Fir, tint * 1.05, p, p + twig, lateral * (.16 * reach),
                         up * (reach * (cedar ? .065 : -.061)), .062, 2);
                }
            }
        }
    }
    for (int i = 0; i < 3; ++i)
        leaf(m, Fir, green * 1.18, tip - up * (.083 * h), tip + up * (.018 * h),
             radial(angle + i * spiral) * (.026 * h), {}, .034);
}

// Each palm leaf has a long petiole and a pleated fan, radiating from one
// joint. Fewer, wider segments preserve the same span on the distant tree.
void fanPalm(Mesh& m, Vec base, double h, uint32_t seed, double dist) {
    Dice rng{seed};
    double angle = tau * rng.roll();
    Vec lean = radial(angle) * (rng.range(.054, .136) * h);
    Vec hub = base + up * (.803 * h) + lean;
    bool close = dist < 36.;
    limb(m, {.601,.436,.307}, base - up * (.134 * h), base + up * (.391 * h),
         hub - up * (.353 * h) + lean * .49, hub, .033 * h, .022 * h, close ? 12 : 6,
         close ? 9 : 4, PalmTrunk);
    int blades = close ? 15 : dist < 70. ? 9 : 5;
    for (int i = 0; i < 17; ++i) {
        Dice frond{hash32(seed + i * 489u)};
        double elevation = -.973 + 2.399 * i / 16. + frond.range(-.113, .113);
        Vec out = radial(angle + spiral * i), side = cross(up, out);
        Vec d = out * cos(elevation) + up * sin(elevation);
        Vec tip = hub + d * (h * frond.range(.108, .148));
        Vec green = (i < 3 ? Vec{.66,.456,.212} : Vec{.337,.535,.172}) * frond.range(.81, 1.14);
        limb(m, green, hub, hub + d * (.054 * h), tip - d * (.028 * h) + up * (.027 * h),
             tip, .007 * h, .0029 * h, close ? 5 : 3, close ? 3 : 1, SmoothBark);
        for (int j = 0; j < blades; ++j) {
            double spread = 2.28 * (double(j) / (blades - 1) - .5);
            Vec along = d * cos(spread) + side * sin(spread);
            Vec across = side * cos(spread) - d * sin(spread);
            double size = h * frond.range(.12, .15) * (1. - .184 * spread * spread);
            Vec end=tip+along*size-up*(h*(.018+.006*cos(6.37*i+2.12*j)));
            leaf(m,Blade,green*(j%2?.92:1.04),tip,end,across*(size*1.29/blades),
                 up*(.018*h),.057,close?5:2,dist<11.?.28*size/blades:0.);
        }
    }
}

// Splayed stilt roots and forked heads distinguish screw pines from palms.
void pandanus(Mesh& m, Vec base, double h, uint32_t seed, double dist) {
    Dice rng{seed};
    double angle = tau * rng.roll();
    bool close = dist < 37.;
    Vec bark{.561, .41, .303};
    Vec a = base - up * (.167 * h), b = base + up * (.208 * h);
    Vec fork = base + (up * .455 + radial(angle) * .139) * h;
    Vec c = fork - up * (.149 * h);
    limb(m, bark, a, b, c, fork, .044 * h, .036 * h, close ? 10 : 6, close ? 7 : 4, PalmTrunk);
    for (int i = 0; i < 7; ++i) {
        Vec d = radial(angle + i * spiral);
        Vec p = curve(a,b,c,fork,rng.range(.531,.79));
        Vec q = base + (d * rng.range(.153, .263) - up * .112) * h;
        limb(m, bark * .814, p, p + d * (.081 * h), q + up * (.233 * h), q,
             h * .023, h * .013, close ? 6 : 3, close ? 4 : 2, SmoothBark);
    }
    for (int i = 0; i < 3; ++i) {
        Vec d = radial(angle + i * spiral);
        Vec hub = fork + (d * rng.range(.14,.284) + up * rng.range(.174,.391)) * h;
        limb(m, bark, fork, fork + d * (.168 * h), hub - up * (.183 * h), hub, .029 * h,
             .019 * h, close ? 7 : 4, close ? 5 : 3, PalmTrunk);
        Dice blades{hash32(seed + i * 1993u)};
        int count = close ? 56 : dist < 70. ? 31 : 17;
        for (int j = 0; j < count; ++j) {
            double t = (j + blades.roll()) / count;
            Vec out = radial(angle + j * spiral + i);
            Vec end = hub + (out * (.14 + .131 * sin(3.21 * t)) + up * (.42 * t - .241)) *
                            (h * blades.range(.79, 1.16));
            Vec green = (t < .151 ? Vec{.639,.364,.172} : Vec{.172,.416,.157} +
                         Vec{.239,.194,.021} * t) * blades.range(.87,1.19);
            leaf(m, Blade, green, hub, end, cross(up, out) * (h * (close ? .024 : .043)),
                 up * (h * (.132 - .089 * t)), .051, dist<11. ? 7 : close ? 5 : 2,
                 close ? .007 * h : 0.);
        }
    }
}
} // namespace

// A cell's climate determines the family. A separate stable draw lets
// several species share one grove without correlating them with tree size.
TreeForm chooseTree(const Sample& s, double patch, double grove, double r, uint32_t seed) {
    double pick = hash32(seed ^ 0x9cc6a25du) / 4294967296.;
    // Bare galleries without pack rules follow the same evergreen tree line.
    if (biomeMask(s)==(1<<7)) {
        if (s.moisture<.29 || patch+.51*grove<-.17) return TreeForm::Empty;
        return pick<.14 ? TreeForm::ScotsPine : pick<.31 ? TreeForm::WeepingCedar : TreeForm::Conifer;
    }
    if (s.moisture <= .28 && s.heat > .43 && s.height > 3.1 && s.height < 85. && s.rock < .36 &&
        patch + .49 * grove > .07 && r > .54) {
        if (pick < .14 + .2 * s.wash) return TreeForm::Mesquite;
        return pick > .857 ? TreeForm::UmbrellaThorn : TreeForm::Joshua;
    }
    if (s.heat > .68 && s.height < 15. && s.moisture > .28 && patch > -.34) {
        if (r <= .085 && s.height >= 2.7) return TreeForm::Empty;
        if (pick < .241) return TreeForm::FanPalm;
        if (pick > .817) return TreeForm::Pandanus;
        return r > .38 || s.height < 2.7 ? TreeForm::Coconut : TreeForm::Coastal;
    }
    if (s.heat < .69 && s.moisture > .604 && patch > -.31) {
        if (s.heat > .298 && (grove + patch * .4 > .17 || r < .18)) {
            if (pick < .347) return TreeForm::Birch;
            return pick > .867 ? TreeForm::Larch : TreeForm::Aspen;
        }
        if (pick < .182) return TreeForm::WeepingCedar;
        if (pick < .333) return TreeForm::ScotsPine;
        return pick > .865 ? TreeForm::Larch : TreeForm::Conifer;
    }
    // Open subalpine stands below the snow line. Leave the wind-scoured
    // rock and driest moraine bare even when the adjoining valley is green.
    if (s.heat < .391 && s.moisture > .41 && s.rock < .42 && s.height > 2. &&
        patch + .64 * grove + .23 * s.wash > .122) {
        if (pick < .163) return TreeForm::ScotsPine;
        return pick > .79 ? TreeForm::Larch : TreeForm::Conifer;
    }
    if (s.heat > .46 && s.heat < .705 && s.height > 3. && s.moisture > .435 &&
        grove * .49 + patch * .51 + .38 * r > .271) {
        if (pick < .248) return TreeForm::RedMaple;
        return pick > .774 - .12 * s.wash ? TreeForm::Cottonwood : TreeForm::Oak;
    }
    return TreeForm::Empty;
}

// Unpainted foliage can use the spare low byte for the snow load. The
// branch mask lives in the atlas, so snow follows the needles in the wind
// without another layer of triangles, a decal, or a second texture fetch.
void settleSnow(Mesh& mesh, size_t first, double amount) {
    if (amount<=.003) return;
    unsigned packed=unsigned(std::clamp(amount,0.,1.)*255.+.5);
    for (auto i=first;i<mesh.vertices.size();++i) {
        auto& v=mesh.vertices[i];
        // Pack crowns use different cutout slots from their close branches.
        if (v.material.x>=Spruce && v.material.x<Blade && !v.paint)
            v.paint=packed;
    }
}

// Share each species' height between the full generator and its skyline.
// Radius and crown base are fractions of that final height.
struct CrownShape {
    double scale, radius, bare;
    Species tile;
    Vec tint;
};
static const CrownShape crowns[] = {
    {1.06, .25, .31, Brush, {.552,.681,.152}}, // Aspen
    {.65,  .49, .32, Brush, {.171,.448,.182}}, // Coastal
    {.84,  .54, .28, Brush, {.391,.623,.154}}, // Oak
    {.365, .35, .59, Frond, {.408,.442,.182}}, // Joshua
    {.67,  .44, .76, Frond, {.245,.504,.143}}, // Coconut
    {1.,   .24, .18, Spruce,{.208,.387,.223}}, // Conifer
    {.326, .58, .18, Brush, {.372,.452,.179}}, // Mesquite
    {.461, .65, .53, Brush, {.491,.559,.196}}, // Thorn
    {.471, .48, .41, Frond, {.291,.527,.129}}, // Pandanus
    {.683, .34, .73, Frond, {.341,.532,.171}}, // Fan palm
    {1.,   .27, .25, Fir,   {.162,.333,.276}}, // Cedar
    {1.,   .29, .47, Spruce,{.207,.385,.228}}, // Scots pine
    {1.,   .23, .22, Fir,   {.431,.606,.201}}, // Larch
    {.942, .31, .29, Brush, {.49,.621,.187}},  // Birch
    {1.113,.42, .34, Brush, {.344,.526,.143}}, // Cottonwood
    {.815, .37, .23, Brush, {.811,.178,.071}}, // Maple
    {1.,   .163,.14, Spruce,{.141,.304,.233}}, // Black spruce
    {.32,  .72, .13, Meadow,{.438,.513,.211}}, // Saxaul
    {.55,  .665,.31, Brush, {.352,.491,.297}}, // Olive
    {.71,  .928,.53, Brush, {.429,.528,.134}}, // Umbrella acacia
    {1.33, .48, .524,Brush, {.179,.401,.132}}, // Kapok
    {.63,  .668,.35, Brush, {.114,.376,.166}}, // Red mangrove
    {.43,  .63, .38, Fern,  {.185,.489,.171}}, // Tree fern
};
static_assert(std::size(crowns)==int(TreeForm::Empty));

double treeHeight(TreeForm form,double nominal) {
    return form==TreeForm::Empty ? 0. : crowns[int(form)].scale*nominal;
}

// Projecting a whole tree keeps the forks and shadowed spaces beneath the
// canopy on the same four vertices. Extend the stem along its own axis so
// the mask still intersects the terrain at the exact root of the 3D tree.
void crownQuad(Mesh& m,Vec base,Vec leader,Vec side,Vec vertical,Vec material,
               int slot,uint32_t pigment,double bend) {
    const auto k=uint32_t(m.vertices.size());
    const double u=crownU(slot);
    const Vec foot=base-(leader-base)*.1;
    m.vertices.push_back({foot-side,vertical,material,{u,0,0},pigment});
    m.vertices.push_back({foot+side,vertical,material,{u+1,0,0},pigment});
    m.vertices.push_back({leader-side,vertical,material,{u,1,bend},pigment});
    m.vertices.push_back({leader+side,vertical,material,{u+1,1,bend},pigment});
    m.indices.insert(m.indices.end(),{k,k+1,k+2,k+1,k+3,k+2});
}

void treeCards(Mesh& m, Vec base, double h, uint32_t seed, TreeForm form, double season, int card,
               Vec skylineSide,int layer) {
    if (form==TreeForm::Empty) return;
    const auto& shape=crowns[int(form)];
    h*=shape.scale;
    Dice rng{seed};
    double spin=tau*rng.roll(), width=h*shape.radius*rng.range(.9,1.11);
    // A projected crown should read as the average mass of its branches.
    // Drawing the full span of the longest twig on every card makes a solid
    // disc that catches much more light than the separated lobes.
    bool umbrella=form==TreeForm::Acacia || form==TreeForm::UmbrellaThorn;
    bool broad=form==TreeForm::Mangrove || form==TreeForm::Olive || form==TreeForm::Kapok;
    Vec tint=shape.tint;
    if (umbrella || broad) {
        width*=umbrella ? .79 : .89;
        h*=umbrella ? .91 : .96;
        tint=tint*(umbrella ? .66 : .78)+Vec{.0,.0,.014};
    }
    const bool skyline=skylineSide.length2()>.5;
    const auto tile=card<0 ? shape.tile : Species(Spruce+card);
    auto project=[&](Vec leader,double span,Vec color) {
        uint32_t choice=hash32(seed+1187u);
        int slot=layer>=0 ? nativeCrowns+layer : 2*int(form)+int(choice&1u);
        crownQuad(m,base,leader,skylineSide*((choice&2u) ? -span : span),up,paint(tile,color),slot);
    };
    // Climate packs ship complete silhouettes rendered from each species,
    // including the stilt roots, so their cards extend to the ground.
    if (form>=TreeForm::BlackSpruce && card>=0) {
        auto first=m.vertices.size();
        // Keep the base pinned. A shared lean and gently staggered crowns
        // avoid three exact copies of the same umbrella at the same height.
        Dice habit{hash32(seed+8431u)};
        bool spreading=umbrella || broad;
        Vec lean=radial(spin)*(h*habit.range(-.085,.085));
        if (skyline) {
            project(base+up*h+(spreading ? lean : Vec{}),width,tint*rng.range(.95,1.1));
            return;
        }
        for (int i=0;i<3;++i) {
            auto across=radial(spin+i*tau/6.);
            double span=spreading ? habit.range(.89,1.08) : 1.;
            double drop=spreading && i ? habit.range(.024,.105) : 0.;
            if (spreading && habit.roll()<.5) across=across*(-1.);
            leaf(m,Species(Spruce+card),tint*rng.range(.95,1.1),
                 base-up*(h*.065),base+up*(h*(1.-drop))+(spreading ? lean : Vec{}),across*(width*span),{},.038);
        }
        for (size_t i=first;i<m.vertices.size();++i) {
            auto& v=m.vertices[i];
            Vec delta=Vec(v.pos)-base;
            v.normal=unit({delta.x,.2*h+delta.y*.56,delta.z});
        }
        return;
    }
    bool palm=shape.tile==Frond, needle=shape.tile==Spruce || shape.tile==Fir;
    Vec lean=radial(spin)*(h*rng.range(.018,form==TreeForm::Coconut ? .31 : .096));
    double bare=shape.bare;
    if (needle) {
        Dice habit{seed};
        double yaw=tau*habit.roll();
        lean=radial(yaw)*(h*habit.range(.023,form==TreeForm::ScotsPine ? .199 : .09));
    }
    if (form==TreeForm::Conifer) {
        // Match the roll sequence of compactFir. The leader and the
        // lowest branch should not jump when the mesh gives way to cards.
        auto roll = [&] { return hash32(seed += 13713u) / 4294967296.; };
        spin=tau*roll();
        lean=radial(spin)*(.055*h*roll());
        width=h*mix(.176,.252,roll())*(h<5.9 ? 1.22 : 1.);
        bare=mix(.10,.32,roll())*(h<5.9 ? .59 : 1.);
    }
    Vec crown=base+lean+up*h;
    Vec gold{.925,.594,.098}, ember{.848,.205,.079};
    if (form==TreeForm::Aspen || form==TreeForm::Oak) {
        double hue=(form==TreeForm::Aspen ? .39+.38*season : .65+.61*season)+rng.range(-.17,.17);
        tint=tint+(gold-tint)*smooth(.18,.60,hue)+(ember-gold)*smooth(.61,.99,hue);
    } else if (form==TreeForm::Larch || form==TreeForm::Birch || form==TreeForm::Cottonwood)
        tint=tint+(gold-tint)*smooth(-.2,.56,season+rng.range(-.14,.12));
    tint=tint*rng.range(.89,1.14);
    if (skyline) {
        project(crown,width*(needle || umbrella ? 1. : 1.16),tint);
        return;
    }
    bool pale=form==TreeForm::Aspen || form==TreeForm::Birch;
    auto tip=base+(crown-base)*(palm ? .96 : needle ? bare+.23 : .66);
    double radius=h*(pale ? .014 : needle ? .018 : .026);
    limb(m,pale ? Vec{.88,.81,.7} : Vec{.405,.292,.193},
         base-up*(.17*h),base,(base+tip)*.5,tip,radius,radius*(palm ? .72 : .24),3,1,Bark);
    // Crossed cutouts stay fixed as the camera turns. Broad crowns have
    // overlapping lobes, conifers a single leader, palms a fan of fronds.
    auto first=m.vertices.size();
    int count=palm ? 7 : needle ? 3 : 5;
    Vec shoulder=base+(crown-base)*bare;
    for (int i=0;i<count;++i) {
        auto out=radial(spin+i*(needle ? tau/6. : spiral));
        Vec across=cross(up,out);
        double reach=width*rng.range(.84,1.08);
        Vec root=shoulder, end=crown;
        if (palm) {
            root=tip;
            end=tip+(out+up*rng.range(-.47,.72))*reach;
            reach*=.43;
        } else if (needle) {
            // The three projected boughs end at different heights. Tilt
            // only the skirt so the leader stays single from every angle.
            root=root+up*(h*rng.range(-.03,.042));
            auto tilt=up*(reach*rng.range(-.29,.29));
            auto countBefore=m.vertices.size();
            leaf(m,tile,tint*rng.range(.89,1.07),root,end,across*reach,{},.047);
            m.vertices[countBefore].pos=Vec(m.vertices[countBefore].pos)-tilt;
            m.vertices[countBefore+1].pos=Vec(m.vertices[countBefore+1].pos)+tilt;
            continue;
        } else if (i>0) {
            root=root+out*(reach*.21);
            end=end+out*(reach*.58)-up*((1.-shape.bare)*h*rng.range(.04,.32));
            reach*=.84;
        }
        leaf(m,tile,tint*rng.range(.91,1.11),root,end,across*reach,{},.047);
    }
    // A shared rounded canopy normal avoids bright seams where the planes cross.
    Vec center=(shoulder+crown)*.5;
    for (size_t i=first;i<m.vertices.size();++i) {
        auto& v=m.vertices[i];
        Vec delta=Vec(v.pos)-center;
        v.normal=unit({delta.x,delta.y*.62+.18*h,delta.z});
    }
}

void growTree(Mesh& m, Vec base, double h, uint32_t seed, double dist, TreeForm form, double season) {
    if (form==TreeForm::Empty) return;
    h*=crowns[int(form)].scale;
    switch (form) {
    case TreeForm::Aspen: return broadleaf(m, base, h, seed, dist, form, .39 + .38 * season);
    case TreeForm::Coastal: return broadleaf(m, base, h, seed, dist, form, 0.);
    case TreeForm::Oak: return broadleaf(m, base, h, seed, dist, form, .65 + .61 * season);
    case TreeForm::Joshua: return joshua(m, base, h, seed, dist);
    case TreeForm::Coconut: return tree(m, base, h, seed, dist, true);
    case TreeForm::Conifer:
        if (h < 5.9 || dist > 76.) return compactFir(m, base, h, seed, dist);
        return tree(m, base, h, seed, dist, false);
    case TreeForm::Pandanus: return pandanus(m, base, h, seed, dist);
    case TreeForm::FanPalm: return fanPalm(m, base, h, seed, dist);
    case TreeForm::WeepingCedar:
    case TreeForm::ScotsPine:
    case TreeForm::Larch: return needleTree(m, base, h, seed, dist, form, season);
    case TreeForm::Birch: return birch(m, base, h, seed, dist, season);
    case TreeForm::Mesquite:
    case TreeForm::UmbrellaThorn:
    case TreeForm::Cottonwood:
    case TreeForm::RedMaple: return spreading(m, base, h, seed, dist, form, season);
    case TreeForm::BlackSpruce: return blackSpruce(m,base,h,seed,dist);
    case TreeForm::Saxaul: return saxaul(m,base,h,seed,dist);
    case TreeForm::Olive:
    case TreeForm::Acacia:
    case TreeForm::Kapok:
    case TreeForm::Mangrove: return broadClimateTree(m,base,h,seed,dist,form);
    case TreeForm::TreeFern: return treeFern(m,base,h,seed,dist);
    case TreeForm::Empty: return;
    }
}
} // namespace skybox::plants
