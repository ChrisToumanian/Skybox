#pragma once
#include "scenery.hpp"

namespace skybox::arenite {
// Outcrops are separate solids, so the ordinary terrain sample beneath a
// bridge remains a valid floor. All dimensions and coordinates are in metres.
struct Formation {
    Vec base;
    Frame axes;
    uint32_t seed;
    bool arch;
    double height, span, depth; // span and depth are half extents
    Sample ground;
};

// A brush removes the formation it touches, even when flattening to the
// existing level. The stored stamps, including replays, are the only state.
bool shaped(const Planet&, Vec up, double radius);

inline constexpr double reach = 11.;
template<class Visit>
void nearby(const Planet& p, Vec direction, double range, Visit visit) {
    if (p.lunar || !p.weathered) return;
    scenery::scatterCells(p, direction, 88., range, 13,
        [&](Vec up, double, double patch, double rank, scenery::Random rng) {
            if (rank > .58 || patch < -.48) return;
            const Sample s = sample(p, up);
            if ((p.ocean && s.height < 6.) || s.river > .12 || s.dune > .16 || s.wash > .6) return;
            // Exposed dry benches are most favourable. Occasional colder
            // stone bridges survive in the rockier parts of the uplands.
            const double dry = 1. - smooth(.23, .41, s.moisture);
            const double chance = dry * (.23 + .35 * s.rock) + (1. - dry) * .10 * s.rock;
            if (rank >= chance) return;

            const auto north = northFrame(up);
            const double angle = 6.28318530718 * rng.get();
            const Frame axes = orient(up, north.x * cos(angle) + north.z * sin(angle));
            const bool arch = rng.get() < .38;
            const double height = 6.4 + 6.7 * rng.get();
            const double span = arch ? 5.6 + 2.8 * rng.get() : 3. + 2.3 * rng.get();
            const double depth = arch ? 1.6 + 1.45 * rng.get() : span * (.60 + .32 * rng.get());
            const double footprint = arch ? hypot(span, depth) + .85 : span * 1.46;
            if (p.terrain && shaped(p, up, footprint)) return;
            const Vec base = up * (p.radius + s.height);
            // Anchor both piers below grade. Avoid a suspended foot on
            // cliffs or a passage that opens directly into a hillside.
            for (Vec delta : {axes.x * (.78 * span), axes.z * depth})
                for (double side : {-1., 1.})
                    if (fabs(sample(p, unit(base + delta * side)).height - s.height) > 1.75)
                        return;
            visit(Formation{base, axes, rng.n, arch, height, span, depth, s});
        });
}

// Sweep a closed section along a bridge or up a pillar. Inspired by Yang
// et al., Arenite (2025): use a resistant load-bearing core, softer eroded
// beds and an asymmetric wind cut as procedural approximations to weathering.
struct Surface {
    static constexpr int rows = 35, sides = 32, end = rows * sides;
    std::array<Vec, end + 2> points;

    explicit Surface(const Formation& f) {
        scenery::Random rng{f.seed};
        const double skew = (rng.get() - .5) * .23;
        const double roof = .52 + .15 * rng.get();
        const double opening = .37 + .14 * rng.get();
        const double core = .26 + .17 * rng.get();
        const double sill = .47 + .21 * rng.get();
        const double lean = .10 + .19 * rng.get();
        const double ledge = smooth(.32, .89, rng.get());
        const double shoulder = .12 + .31 * rng.get();
        // Nearly planar bedding crosses the vertical flutes on both piers.
        auto relief = [&](Vec q) {
            const double bed = q.y + .067 * q.x - .038 * q.z;
            const double strata = noise({0., bed * 1.7, 0.}, f.seed + 1);
            const double flutes = noise({q.x * .72, q.y * .18, q.z * .72}, f.seed + 2);
            return .084 * strata + .115 * flutes + .047 * noise(q * 1.8, f.seed + 3);
        };
        auto bridge = [&](double u, double a, double b) {
            const double x = u * f.span;
            const double edge = smooth(.59, 1., fabs(u));
            const double lip = fabs((u - skew) / opening);
            // A broad resistant bed leaves a flatter lintel. The softer
            // flank is cut back further, breaking the symmetry of the crest.
            const double vault = sqrt(std::max(0., 1. - lip * lip * mix(1., lip * lip, ledge)));
            const double ridge = noise({.54 * x, 0., a}, f.seed + 4);
            const double crown = f.height * (1. - edge * (shoulder + .055 - .09 * u) + skew * u) +
                                 .81 * ridge + .21 * noise({x * 1.46, .4, a}, f.seed + 8);
            // At the spring of the arch, turn down steeply into two
            // thickening legs, continuing the opening well below grade.
            const double bottom = mix(f.height * (.16 + (roof - .16) * vault), -2.8,
                                      smooth(.92, 1.23, lip)) + .26 * noise({x, 0., a}, f.seed + 5);
            const double y = mix(bottom, crown, .5 + .5 * b);
            const double bed = y / f.height;
            // Widen the roots where fallen scree banks against the piers.
            // Differential retreat follows gently tilted beds across the
            // entire span, preserving an overhanging lip above softer seams.
            const double course = bed + .036 * u - .014 * a;
            const double pedestal = 1. - smooth(-.11, .35, course);
            const double wear = smooth(.16, .49, course) * (1. - smooth(.53, .72, course));
            const double band = noise({0., course * 12., 0.}, f.seed + 9);
            const double lipWear = smooth(.016, .11, band) - .5;
            const double thickness = (1. - .60 * edge) *
                (.93 + .47 * pedestal - .25 * wear + .12 * lipWear);
            const double z = a * f.depth * thickness;
            const double cut = relief({x, y, z});
            const double retreat = .102 * pedestal - .107 * wear - .13 * bed * bed +
                                   .038 * lipWear + .06 * cut;
            return Vec{x * (1. + retreat * smooth(.40, .96, fabs(u))) + .27 * cut + .24 * bed,
                       y, z * (1. + cut) + .25 * sin(x * .68 + skew) + .31 * bed};
        };
        auto pillar = [&](double t, double a, double b) {
            const double y = t < 0. ? t * 34. : t * f.height;
            const double foot = 1. - smooth(.01, sill, t);
            const double cap = smooth(sill - .025, sill + .14, t);
            const double rim = smooth(.85, 1., t);
            // Recess one side of the stem and let the cap project over
            // it. The windward shelf varies independently of the neck.
            const double stem = core + .38 * foot + .22 * ledge * (1. - foot);
            const double radius = mix(stem, .92 - (.55 - .32 * ledge) * rim, cap);
            const double x = f.span * a * radius, z = f.depth * b * radius;
            const double cut = relief({x, y, z});
            const double drift = lean * (cap - .42 * (1. - foot)) + skew * t;
            const double r = 1. + cut - (.15 + .27 * ledge) * a * (1. - cap) * (1. - foot);
            return Vec{x * r + f.span * drift, y + skew * x - .048 * z +
                       .16 * noise({x * .72, y * .21, z * .72}, f.seed + 7),
                       z * r + .26 * sin(5.3 * t)};
        };
        for (int i = 0; i < sides; ++i) {
            auto round = [](double q) { return q * (1.34 - .34 * q * q); };
            const double phi = 6.28318530718 * i / sides;
            const double a = round(cos(phi)), b = round(sin(phi));
            for (int j = 0; j < rows; ++j) {
                points[j * sides + i] = f.arch ? bridge(2. * j / (rows - 1) - 1., a, b)
                                              : pillar((j - 2.) / (rows - 3), a, b);
            }
            points[end] = points[end] + points[i] / sides;
            points[end + 1] = points[end + 1] + points[end - sides + i] / sides;
        }
        Vec bevel = f.arch ? Vec{.11, 0., 0.} : Vec{0., .18, 0.};
        points[end] = points[end] - bevel;
        points[end + 1] = points[end + 1] + bevel;
    }

    template<class Emit> void faces(Emit emit) const {
        for (int j = 0; j < end; j += sides)
            for (int i = 0; i < sides; ++i) {
                const int a = j + i, b = j + (i + 1) % sides;
                if (!j) emit(end, a, b);
                if (j + sides == end) emit(end + 1, b, a);
                else {
                    emit(a, a + sides, b);
                    emit(b, a + sides, b + sides);
                }
            }
    }
};

// Repeated footsteps and camera casts usually touch a single formation.
// Only cache local geometry: the seed determines every dimension. Placement
// and the current terrain-edit snapshot are checked on every lookup.
inline const Surface& geometry(const Formation& f) {
    thread_local std::optional<Surface> cache;
    thread_local uint32_t seed;
    if (!cache || seed != f.seed) {
        cache.emplace(f);
        seed = f.seed;
    }
    return *cache;
}

// Barycentric line/triangle test in local metres. Retain the orientation
// for callers distinguishing an entrance into rock from an exit into air.
template<class Hit>
void intersect(Vec a, Vec b, Vec c, Vec origin, Vec dir, Hit hit) {
    const Vec e = b - a, g = c - a, n = cross(e, g);
    const double d = dot(n, dir);
    if (fabs(d) < 1.e-11) return;
    const Vec delta = origin - a, q = cross(delta, dir);
    const double u = -dot(q, g) / d;
    if (u < -1.e-9 || u > 1.000000001) return;
    const double v = dot(q, e) / d;
    if (v < -1.e-9 || u + v > 1.000000001) return;
    hit(-dot(delta, n) / d, n);
}

inline bool ray(const Planet& p, Vec origin, Vec dir, double& nearest, Vec& normal) {
    if (p.lunar || !p.weathered || !(nearest > 0.)) return false;
    bool found = false;
    // Enclose the edit ray on the reference sphere, including the margin
    // for radial projection from below sea level on the smallest planet.
    const double half = .5 * nearest;
    nearby(p, unit(origin + dir * half), reach + 1.16 * half, [&](const Formation& f) {
        Vec delta = f.base + f.axes.y * (.5 * f.height) - origin;
        if ((delta - dir * std::clamp(dot(delta, dir), 0., nearest)).length2() > 15. * 15.) return;
        const auto& rock = geometry(f);
        const Vec eye = f.axes.local(origin - f.base), local = f.axes.local(dir);
        rock.faces([&](int a, int b, int c) {
            intersect(rock.points[a], rock.points[b], rock.points[c], eye, local, [&](double t, Vec n) {
                if (t < 0. || t >= nearest) return;
                nearest = t;
                normal = f.axes.world(unit(n));
                found = true;
            });
        });
    });
    return found;
}

// Intersect a radial line and samples around the walking disk with the
// closed mesh. Keep distinct intervals when a cut leaves air above a ledge.
// Both bounds are absolute radii, independent of the player's altitude.
template<class Visit>
void intervals(const Planet& p, Vec foot, double width, Visit visit) {
    if (p.lunar || !p.weathered) return;
    const Vec up = unit(foot);
    nearby(p, up, reach + width, [&](const Formation& f) {
        const Vec dir = f.axes.local(up);
        const double radius = dot(f.base, f.axes.y) / dir.y;
        const Vec root = f.axes.local(up * radius - f.base);
        const double extent = width + 15. * hypot(dir.x, dir.z);
        if (fabs(root.x) > extent + 1.5 * f.span || fabs(root.z) > extent + 1.6 * f.depth + .6) return;
        const auto& rock = geometry(f);
        struct Cut { double y; bool entering; };
        std::array<std::vector<Cut>, 9> cuts;
        constexpr double d = .7071067811865475;
        constexpr Vec probes[] = {{}, {1,0,0}, {-1,0,0}, {0,0,1}, {0,0,-1},
                                  {d,0,d}, {d,0,-d}, {-d,0,d}, {-d,0,-d}};
        rock.faces([&](int i, int j, int k) {
            const Vec a = rock.points[i], b = rock.points[j], c = rock.points[k];
            if (std::min({a.x,b.x,c.x}) > root.x + extent || std::max({a.x,b.x,c.x}) < root.x - extent ||
                std::min({a.z,b.z,c.z}) > root.z + extent || std::max({a.z,b.z,c.z}) < root.z - extent)
                return;
            for (size_t q = 0; q < (width > 0. ? cuts.size() : 1); ++q) {
                const Vec offset = probes[q] * width;
                const Vec origin = root + offset - dir * dot(offset, dir);
                intersect(a, b, c, origin, dir, [&](double y, Vec n) {
                    cuts[q].push_back({radius + y, dot(n, dir) < 0.});
                });
            }
        });
        for (auto& line : cuts) {
            std::sort(line.begin(), line.end(), [](Cut a, Cut b) { return a.y < b.y; });
            double low = 0.;
            for (auto cut : line) {
                if (cut.entering) low = cut.y;
                else if (low > 0.) {
                    if (cut.y > low + 1.e-7) visit(low, cut.y);
                    low = 0.;
                }
            }
        }
    });
}
} // namespace skybox::arenite
