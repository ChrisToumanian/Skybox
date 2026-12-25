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
        for (int k = 0; k <= sides; k++) {
            double u = double(k) / sides;
            double phi = tau * u;
            Vec n = across * cos(phi) + side * sin(phi);
            double ridge = 1. + .105 * cos(5 * phi + t * 1.02);
            auto col = paint(bark, tint * ((.78 + .21 * t) * (.95 + .05 * cos(4 * phi))));
            m.vertices.push_back({point + n * (r * ridge), n, col, {u, t * length, 0.}});
            if (k && j) {
                auto i = first + j * (sides + 1) + k;
                connect(m, i - sides - 2, i - sides - 1, i - 1, i);
            }
        }
    }
}

// The crown is made from overlapping irregular masses. Their outer sprays
// use the same rounded lighting normals so each bough reads as one form.
void crown(Mesh& m, Vec center, double r, Vec tint, uint32_t seed, double dist, double aspect) {
    Dice shape{seed};
    double spin = shape.roll() * tau;
    Vec major = radial(spin), minor = cross(up, major);
    double h = aspect * shape.range(.77, 1.12);
    double core = .706 + .27 * smooth(34., 93., dist);
    int rings = dist < 32 ? 5 : dist < 64 ? 4 : 3;
    int sides = dist < 32 ? 9 : dist < 64 ? 7 : 5;
    double skew = shape.range(-.22, .22);
    auto start = uint32_t(m.vertices.size());
    for (int j = 0; j <= rings; ++j) {
        double v = double(j) / rings, phi = (v - .5) * tau * .5;
        double breadth = cos(phi) * (.94 + .12 * sin(tau * v));
        for (int k = 0; k < sides; k++) {
            double a = tau * k / sides;
            double edge = 1. + .166 * sin(3 * a + spin) + .105 * cos(5 * a + 1.9 * v);
            double dy = .086 * cos(2 * a + spin) * breadth;
            Vec n = major * cos(a) + minor * sin(a);
            Vec p = (major * (cos(a) * 1.09) + minor * (sin(a) * .86)) * (breadth * edge);
            p = p + up * ((sin(phi) + dy) * h + skew * p.x);
            Vec normal = unit(n * (cos(phi) * .82) + up * (sin(phi) * .95 + .45));
            double gradient = .66 + .43 * v + .06 * cos(3 * a + spin);
            double bend = .019 + .029 * v;
            m.vertices.push_back(
                {center + p * (r * core), normal, paint(Crown, tint * gradient), {v, spin, bend}});
            if (j) {
                auto lo = start + (j - 1) * sides;
                int next = (k + 1) % sides;
                connect(m, lo + k, lo + next, lo + sides + k, lo + sides + next);
            }
        }
    }
    if (dist > 89)
        return;
    int count = dist < 31 ? 49 : dist < 51 ? 26 : dist < 73 ? 13 : 6;
    for (int j = 0; j < count; j++) {
        double a = j * spiral + spin;
        double phi = shape.range(-1.16, 1.32);
        Vec d = major * cos(a) + minor * sin(a);
        Vec n = unit(d * cos(phi) + up * sin(phi));
        double edge = 1. + .166 * sin(3 * a + spin) + .105 * cos(5 * a + 1.9 * (phi / 3.142 + .5));
        Vec point = (major * (cos(a) * 1.09) + minor * (sin(a) * .86)) * (edge * .87 * cos(phi));
        point = point + up * (h * sin(phi) * .89 + skew * point.x);
        Vec azimuth = unit(cross(n, up));
        double twist = shape.range(-2.8, 2.8);
        Vec across = azimuth * cos(twist) + cross(n, azimuth) * sin(twist);
        Vec out = unit(n * shape.range(.33, .84) + cross(across, n) + up * .21);
        Vec normal = unit(n + up * .54);
        double size = r * shape.range(.64, 1.028);
        Vec root = center + point * (.966 * r) - out * (size * .375) - n * (r * .071);
        double shade = shape.range(.86, 1.15) * (.955 + .12 * sin(phi));
        auto base = uint32_t(m.vertices.size());
        for (int t = 0; t < 2; t++) {
            Vec pigment = paint(Spray, tint * (shade * (.8 + .24 * t)));
            for (int s : {-1, 1}) {
                Vec p = root + (out * t + across * (.50 * s)) * size;
                m.vertices.push_back({p,
                                      unit(normal + across * (.27 * s)),
                                      pigment,
                                      {s * .5 + .5, double(t), .023 + .041 * t}});
            }
        }
        connect(m, base, base + 1, base + 2, base + 3);
    }
}
// The oldest blades hang below the living crown in a dry skirt. The
// independent seed keeps each branch in place as the blade count changes.
void fan(Mesh& m, Vec center, Vec axis, double size, uint32_t key, double distance) {
    Dice rng{key};
    Vec e = unit(cross(axis, {0, 0, 1})), f = cross(axis, e);
    int count = distance < 22 ? 104 : distance < 47 ? 52 : 22;
    int rows = distance < 22 ? 3 : 2;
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
            Vec point = base + leaf * (length * u) + axis * ((t < .31 ? .23 : .076) * size * 4. * u * (1. - u));
            Vec normal = unit(axis * cos(elevation) - out * sin(elevation) + axis * (.36 * u));
            for (int sign : {-1, 1}) {
                Vec p = point + side * (width * sign * (1. - u * u * u));
                m.vertices.push_back({p,
                                      unit(normal + side * (.52 * sign)),
                                      paint(Blade, tone * (.53 + .54 * u)),
                                      {.5 + sign * .41, u, .039 * length * u}});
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
} // namespace

void joshua(Mesh& m, Vec base, double h, uint32_t seed, double dist) {
    Dice rng{seed};
    Vec bark{.554, .403, .267};
    double angle = rng.roll() * tau;
    Vec lean = radial(angle);
    Vec fork = base + (up * rng.range(.34, .56) + lean * .073) * h;
    bool close = dist < 34.;
    limb(m, bark, base - up * (h * .11), base + up * (h * .12), fork - (lean * .081 + up * .13) * h, fork,
         h * .052, h * .037, close ? 10 : 6, close ? 6 : 3, JoshuaBark);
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
         1.27 * radius, radius * .68, near ? 11 : 6, near ? 7 : 4, bark);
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
    Vec gold = {.996, .665, .071}, ember = {.936, .201, .066};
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
} // namespace skybox::plants
