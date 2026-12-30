#pragma once
#include "world.hpp"
#include "basin.hpp"

namespace skybox::scenery {
// Plant IDs are persisted. Keep legacy packing, but reserve 25 signed
// bits per axis for 66 cm ground-cover cells on the largest planets.
inline int layerShift(const Planet& p) { return p.largeWorld() ? 54 : 46; }
struct Random {
    uint32_t n;
    uint64_t cell = 0;
    double get() {
        n += 0x9e3779b9u;
        return hash32(n) * (1. / 4294967296.);
    }
};

constexpr double boulderGrid = 5.75;
constexpr int boulderLayer = 1;
inline double boulderWidth(double r) {
    return .17 + 1.16 * r * r;
}

// Optional thinning for distant render rings only. Reject the inner disk
// and subpixel cells before evaluating their patch noise. A fixed rank per
// cell keeps a larger viewing distance a superset of a shorter one.
struct ScatterBand {
    double inner=0., full=0.;
    bool accepts(double d,uint32_t seed) const {
        if (d<inner) return false;
        if (!full || d<=full) return true;
        return hash32(seed^0x57bd1481u)/4294967296.*d*d < full*full;
    }
};

// Generate the same planet-fixed cells for the renderer and the server.
// Near a player a 2 m lookup visits at most nine cells on each relevant face.
template <class Visit>
void scatterCells(const Planet& p, Vec direction, double grid, double range, int type, Visit visit,
                  ScatterBand band={}) {
    if (p.lunar) return;
    // Project from the dominant face of a cube. Hashing global cells keeps
    // individual plants and stones fixed when the moving chart is replaced.
    Vec c = direction * p.radius;
    const double axis[] = {c.x, c.y, c.z};
    const int radius = int(ceil(range / grid));
    for (int face = 0; face < 3; ++face) {
        if (fabs(axis[face]) + range < p.radius / sqrt(3.))
            continue;
        int a = (face + 1) % 3, b = (face + 2) % 3;
        int cx = int(floor(axis[a] / grid)), cz = int(floor(axis[b] / grid));
        uint32_t salt = face * 13 + (axis[face] < 0 ? 7 : 0) + type * 2943u + p.seed;
        for (int j = cz - radius; j <= cz + radius; ++j)
            for (int i = cx - radius; i <= cx + radius; ++i) {
                Random rng{hash32(i * 0x47ab2bd1u + j * 0x143d89a9u + salt)};
                double x = (i + rng.get()) * grid, z = (j + rng.get()) * grid;
                if (rng.get() > .72)
                    continue;
                double r2 = p.radius * p.radius - x * x - z * z;
                if (r2 < std::max(x * x, z * z))
                    continue;
                double v[3];
                v[a] = x;
                v[b] = z;
                v[face] = copysign(sqrt(r2), axis[face]);
                Vec pt = {v[0], v[1], v[2]};
                double d = (pt - c).length();
                if (d > range || !band.accepts(d,rng.n))
                    continue;
                // Keep boulders and tall trees off the wind-scoured floor.
                // Low shrubs and grasses use the same cells here as in
                // every other desert, including when picking or clearing.
                if (p.basin && type!=2 && type!=4 && basin::openFloor(p,pt))
                    continue;
                double patch = noise(pt / 17, p.seed + 108);
                double r = rng.get();
                if (type == boulderLayer && patch < .17)
                    continue;
                Vec n = pt / p.radius;
                // Both the loose rock mesh and boulder support use this root.
                // Plant siblings are checked individually after their offsets.
                if ((type == 0 || type == boulderLayer) && p.terrain && sceneryCleared(p,n))
                    continue;
                // Four low bits identify siblings.
                if (type>=2) {
                    uint64_t layer = type*6 + face*2 + (axis[face]<0);
                    const int shift=layerShift(p), bits=(shift-4)/2;
                    const uint64_t mask=(1ull<<bits)-1;
                    rng.cell = (layer<<shift) | ((uint64_t(i)&mask)<<(4+bits)) |
                               ((uint64_t(j)&mask)<<4);
                }
                visit(n, d, patch, r, rng);
            }
    }
}

// Profiles describe the crown, fracture angle and footprint. The material
// index is encoded below 1.5, in the existing stone shader's material range.
// Keep the geology choice independent of LOD, colour and foliage RNG.
struct Lithology {
    double height, depth, shoulder, cap, dip, wear, taper, shear;
    int faces;
};
inline constexpr Lithology outcrops[] = {
    {.40,.82,.62,.79,.08,.07,.96,.04,8}, // jointed sandstone ledge
    {.64,.79,.39,.42,.15,.05,.94,.07,10},// granite dome
    {.89,.66,.69,.72,.20,.07,.89,.15,6}, // basalt column
    {.25,.62,.46,.67,.25,.09,.97,.05,6}, // slate flag
    {.69,.55,.34,.34,.79,.12,.82,.25,7}, // schist wedge
    {.52,.91,.66,.61,.12,.15,.89,.02,9}, // weathered limestone
    {.31,.89,.38,.51,.04,.04,.95,.04,11},// river cobble
    {.73,.51,.57,.53,.43,.08,.88,.14,5}, // ironstone shard
    {.54,.69,.47,.46,.38,.13,.91,.18,8}, // gneiss
    {.57,.93,.70,.72,.06,.11,.98,.04,7}, // tuff bench
};
inline int rockType(Random r) { return int(hash32(r.n^0x0933a43bU)%11); }

// Local stone coordinates share a stable north-facing frame for both the
// mesh and collision triangles, independent of the observing player's yaw.
template <class Triangle> void stone(Vec at, double w, Random rng, double moisture, Triangle triangle) {
    int kind=rockType(rng);
    Vec mat{1.+kind/32., moisture, rng.get()};
    if (kind) {
        const auto& shape=outcrops[kind-1];
        double bearing=6.28318530718*rng.get(), r=sin(bearing), c=cos(bearing);
        double h=w*shape.height*(.85+.31*rng.get()), side=shape.depth*(.91+.16*rng.get());
        auto local=[&](double x,double y,double z){
            return at+Vec{c*x-r*z,y,r*x+c*z};
        };
        Vec crown=local(w*shape.shear,h,0.);
        bool detailed=w>.16;
        int count=detailed ? shape.faces : 5;
        struct Edge { Vec foot, bench, rim; } prev, first;
        for (int i=0; i<=count; ++i) {
            Edge next;
            if (i==count) next=first;
            else {
                double phi=6.28318530718*(i+.18*rng.get())/count;
                double scale=w*(1.+(rng.get()*2.-1.)*shape.wear);
                double x=scale*cos(phi), z=side*scale*sin(phi);
                double crest=std::clamp(h*(.942+shape.dip*x/w+.072*(rng.get()-.5)),.15*h,1.22*w);
                double bench=std::min(crest*.92,h*(shape.shoulder+.09*(rng.get()-.5)));
                double top=shape.cap*(.922+.133*rng.get());
                next={local(x,-w*.49,z),
                      local(x*shape.taper,bench,z*shape.taper),
                      local(x*top+w*.56*shape.shear,crest,z*top)};
                if (!i) first=next;
            }
            if (i) {
                if (detailed) {
                    triangle(prev.rim,crown,next.rim,mat);
                    triangle(prev.bench,prev.rim,next.rim,mat);
                    triangle(prev.bench,next.rim,next.bench,mat);
                } else triangle(prev.bench,crown,next.bench,mat);
                triangle(prev.foot,prev.bench,next.bench,mat);
                triangle(prev.foot,next.bench,next.foot,mat);
            }
            prev=next;
        }
        return;
    }
    const double a = rng.get() * 6.28, h = w * (.22 + .60 * rng.get()), sz = w * (.5 + rng.get() * .55);
    Vec top = at + Vec{w * (rng.get() - .5) * .55, h, w * (rng.get() - .5) * .55};
    // A sloping split plane and a worn shoulder follow the same footprint.
    // Only larger stones need a second bevel.
    Vec slope = {rng.get() * .54 - .27, 0, rng.get() * .54 - .27};
    Vec prev{}, base{}, rim{};
    bool large = w > .32;
    int count = large ? 7 : 5;
    Random shape = rng;
    for (int i = 0; i <= count; i++) {
        if (i == count)
            rng = shape;
        double angle = a + (i % count) * 6.283185 / count;
        Vec radial = Vec{w * cos(angle), 0, sz * sin(angle)} * (.82 + .31 * rng.get());
        Vec ridge = at + radial * (.78 + .19 * rng.get()) + Vec{0, h * (.31 + .3 * rng.get()), 0};
        Vec bevel =
            top + radial * (.49 + .18 * rng.get()) + Vec{0, dot(slope, radial) * .56 - .056 * h, 0};
        Vec low = at + radial + Vec{0, -w * .47, 0};
        if (i) {
            if (large) {
                triangle(rim, top, bevel, mat);
                triangle(prev, rim, bevel, mat);
                triangle(prev, bevel, ridge, mat);
            } else
                triangle(prev, top, ridge, mat);
            triangle(base, prev, ridge, mat);
            triangle(base, ridge, low, mat);
        }
        base = low;
        prev = ridge;
        rim = bevel;
    }
}

} // namespace skybox::scenery
