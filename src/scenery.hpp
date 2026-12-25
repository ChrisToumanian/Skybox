#pragma once
#include "world.hpp"

namespace skybox::scenery {
struct Random {
    uint32_t n;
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

// Generate the same planet-fixed cells for the renderer and the server.
// Near a player a 2 m lookup visits at most nine cells on each relevant face.
template <class Visit>
void scatterCells(const Planet& p, Vec direction, double grid, double range, int type, Visit visit) {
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
                if (d > range)
                    continue;
                double patch = noise(pt / 17, p.seed + 108);
                double r = rng.get();
                if (type == boulderLayer && patch < .17)
                    continue;
                Vec n = pt / p.radius;
                visit(n, d, patch, r, rng);
            }
    }
}

// Local stone coordinates share a stable north-facing frame for both the
// mesh and collision triangles, independent of the observing player's yaw.
template <class Triangle> void stone(Vec at, double w, Random rng, double moisture, Triangle triangle) {
    Vec mat{1, moisture, rng.get()};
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
