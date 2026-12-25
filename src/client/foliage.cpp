#include "plants.hpp"

namespace skybox::plants {
namespace {
struct P {
    double x, y;
    P operator+(P b) const { return {x + b.x, y + b.y}; }
    P operator-(P b) const { return {x - b.x, y - b.y}; }
    P operator*(double t) const { return {x * t, y * t}; }
};

// A small coverage and pigment map. The two channels are premultiplied
// together so distant leaves retain their colour when the GPU filters them.
struct Painter {
    std::vector<uint8_t> map = std::vector<uint8_t>(textureSize * textureSize * 2);
    int tile = 0;
    uint32_t id = 571;
    double rand() { return hash32(id += 1127u) / 4294967296.; }
    void stroke(P a, P b, double start, double end, double tint) {
        P d = b - a;
        double inv = 1. / std::max(.0001, d.x * d.x + d.y * d.y);
        double r = std::max(start, end) + 1;
        int left = std::max(3, int(std::min(a.x, b.x) - r)),
            right = std::min(252, int(std::max(a.x, b.x) + r));
        int low = std::max(3, int(std::min(a.y, b.y) - r)),
            top = std::min(508, int(std::max(a.y, b.y) + r));
        for (int y = low; y <= top; y++) {
            for (int x = left; x <= right; x++) {
                P p = {x - a.x, y - a.y};
                double t = std::clamp((p.x * d.x + p.y * d.y) * inv, 0., 1.);
                P e = p - d * t;
                double width = mix(start, end, t);
                double ds = e.x * e.x + e.y * e.y;
                if (ds > (width + .5) * (width + .5))
                    continue;
                double cover = std::min(1., width + .5 - sqrt(ds));
                int k = 2 * ((y + 512 * (tile / 4)) * textureSize + x + 256 * (tile % 4));
                map[k] = uint8_t(mix(map[k], 255., cover));
                map[k + 1] = uint8_t(mix(map[k + 1], std::clamp(tint, 0., 1.) * 255, cover));
            }
        }
    }
    void leaf(P a, P b, double width, double tint) {
        P mid = a + (b - a) * .47;
        stroke(a, mid, .5, width, tint * .86);
        stroke(mid, b, width, .2, tint);
        if (width > 4)
            stroke(a, b, .7, .18, std::min(.99, tint + .21));
    }
    void needles(P a, P b, double size, double tint) {
        P dir = b - a;
        double len = sqrt(dir.x * dir.x + dir.y * dir.y);
        auto axis = dir * (1. / std::max(.001, len));
        P side = {-axis.y, axis.x};
        stroke(a, b, 2.1, .56, tint * .59);
        for (double i = 1; i < len; i += 1.88 + rand() * 2.05) {
            auto stem = a + axis * i;
            for (int sign : {-1, 1}) {
                double l = size * (.64 + rand() * .61) * (1. - .43 * i / len);
                P tip = stem + (axis * (.48 + rand() * .76) + side * (sign * (.42 + rand() * .61))) * l;
                stroke(stem, tip, 1.34, .18, tint * (.72 + rand() * .54));
            }
        }
    }
    void evergreen(bool open) {
        P root{128, 4}, top{127, 472};
        stroke(root, top, 4., 1., .34);
        for (int i = 0; i < 24; i++) {
            double t = (i + rand() * .78) / 25.;
            int sign = i % 2 ? 1 : -1;
            P from = root + (top - root) * t;
            double len = (.63 + .37 * rand()) * (.98 - .65 * t);
            P end = from + P{sign * (open ? 117. : 99.), 96. + 56. * rand()} * len;
            double shade = .45 + .32 * t + .115 * rand();
            for (int j = 0; j < (open ? 3 : 5); j++) {
                double u = j / (open ? 3. : 5.);
                P p = from + (end - from) * u;
                P q = p + P{sign * (j % 2 ? 32. : -14.), 38. + 26. * rand()} * (len * (1. - .42 * u));
                needles(p, q, open ? 10. : 13., shade * (.93 + .29 * rand()));
            }
            needles(from, end, 13., shade);
        }
        needles(root + P{0, 21}, top + P{1, 17}, 20., .67);
    }
    void palm() {
        for (int sign : {-1, 1}) {
            for (int j = 0; j < 37; ++j) {
                double t = .045 + j * .0244 + rand() * .014;
                double l = (.73 + rand() * .27) * pow(sin(t * 3.14), .57);
                P a = {128., t * 491}, d = {sign * 118. * l, (72. + 102. * t) * l};
                double shade = .49 + .38 * rand();
                P b = a + P{d.x * .48, d.y * .645};
                double w = 2.03 + rand() * 1.61;
                stroke(a, b, 3.8, w, shade * .9);
                stroke(b, a + d, w, .23, shade);
                stroke(a + P{0., 2}, b + P{0., 2}, .72, .56, shade + .13);
            }
        }
        stroke({128, 0}, {128, 498}, 5, .83, .8);
    }
    void clump(bool fine, bool heads) {
        int count = heads ? 7 : (fine ? 33 : 23);
        for (int i = 0; i < count; i++) {
            double side = rand() * 2 - 1;
            double l = (.36 + .63 * rand()) * (1. - .21 * fabs(side));
            P start = {128 + side * (heads ? 86. : 79.) + rand() * 15., 3};
            double reach = (rand() - .47) * 55 + side * 29;
            P old = start;
            double shade = .42 + rand() * .36;
            double width = heads ? 2.5 : (fine ? 1.83 : 2.59) * (.77 + .72 * rand());
            for (int k = 1; k <= 5; k++) {
                double t = k * .2;
                P end = start +
                        P{reach * t * (.62 + .38 * t), (heads ? 392. : 493.) * l * t * (1.14 - .14 * t)};
                stroke(old, end, width * (1.17 - .98 * (t - .2)), width * (heads ? .85 : 1.17 - 1.08 * t),
                       shade * (.51 + t * .68));
                old = end;
            }
            if (heads) {
                for (int j = 0; j < 11; j++) {
                    P p = old + P{reach * .017, 5.5} * j;
                    leaf(p,
                         p + P{(j % 2 ? 1. : -1.) * (4. + rand() * 6) + reach * .042, 15. + rand() * 8},
                         2.45, .81 + rand() * .11);
                }
            }
        }
    }
    void twigs(bool fern) {
        P root = {128, 3}, tip = {128, 482};
        stroke(root, tip, 3.6, 1, .52);
        for (int sign : {-1, 1}) {
            int count = fern ? 27 : 9;
            for (int j = 0; j < count; j++) {
                double t = .08 + .88 * (j + .6 * rand()) / count;
                P a = root + (tip - root) * t;
                double l = (.83 + .17 * rand()) * (1. - t * t);
                if (fern) {
                    P b = a + P{sign * 114., 37. + 60. * t} * l;
                    leaf(a, b, 8.7 * l + 1., .47 + .29 * rand() + .13 * t);
                } else {
                    // Fill the end of each twig with a fan of overlapping leaf pairs.
                    double spread = .89 + .105 * rand();
                    P b = a + P{sign * 95. * spread, 107.} * sqrt(l);
                    stroke(a, b, 2.7, .72, .38);
                    for (int i = 0; i < 9; i++) {
                        P c = a + (b - a) * ((i + rand() * .71) * .114);
                        double angle = (i % 2 ? .32 : 1.51) + rand() * .79;
                        P end = c + P{sign * cos(angle), sin(angle)} * (23. + rand() * 26.);
                        leaf(c, end, 6.4 + rand() * 5., .29 + .52 * rand() + .14 * t);
                    }
                }
            }
        }
    }
};
} // namespace
static std::vector<uint8_t> makeAtlas() {
    Painter p;
    p.tile = Spruce - 10;
    p.evergreen(false);
    p.tile = Fir - 10;
    p.evergreen(true);
    p.tile = Frond - 10;
    p.palm();
    p.tile = Meadow - 10;
    p.clump(false, false);
    p.tile = Brush - 10;
    p.twigs(false);
    p.tile = Fern - 10;
    p.twigs(true);
    p.tile = Oats - 10;
    p.clump(true, true);
    p.tile = Sedge - 10;
    p.clump(true, false);
    return std::move(p.map);
}
const std::vector<uint8_t>& foliageAtlas() {
    static const auto atlas = makeAtlas();
    return atlas;
}
} // namespace skybox::plants
