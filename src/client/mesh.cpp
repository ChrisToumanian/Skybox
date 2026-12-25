#include "plants.hpp"
#include "scenery.hpp"
#include <array>

namespace skybox {
void Mesh::triangle(Vec a, Vec b, Vec c, Vec mat) {
    uint32_t start = uint32_t(vertices.size());
    Vec normal = unit(cross(b - a, c - a));
    for (Vec v : {a, b, c}) {
        vertices.push_back({v, normal, mat, {}});
        indices.push_back(start++);
    }
}
namespace {
struct Point {
    Vec pos;
    double wash, rock, height, heat, moisture;
};

Point ground(const Planet& p, const Chart& chart, double x, double z) {
    Vec n = unit(chart.toWorld({x, 0, z}));
    Sample s = sample(p, n);
    return {chart.toLocal(n * (p.radius + s.height)), s.wash, s.rock, s.height, s.heat, s.moisture};
}

constexpr int N = 64;
constexpr double fineStep = .125;
// Paint contact shading on the three high-resolution rings, including the
// shared edge so a boulder's shadow follows it through the transition.
void contact(Mesh& m, Vec center, Vec root, double span, double strength) {
    constexpr int end = 2 * N + 1;
    double distance = std::max(fabs(root.x - center.x), fabs(root.z - center.z));
    if (distance >= 30.)
        return;
    strength *= 1. - smooth(22., 30., distance);
    for (int layer = 0; layer < 3; ++layer) {
        double step = fineStep * (1 << layer);
        auto index = [&](double pos, double origin) {
            return N + int(round(pos / step - 2 * round(origin / (2 * step))));
        };
        int ix = index(root.x, center.x), iz = index(root.z, center.z);
        int radius = int(ceil(span / step));
        for (int j = std::max(0, iz - radius); j <= std::min(end - 1, iz + radius); ++j)
            for (int i = std::max(0, ix - radius); i <= std::min(end - 1, ix + radius); ++i) {
                auto& v = m.vertices[(layer * end + j) * end + i];
                double d = (Vec(v.pos) - root).length2() / (span * span);
                float amount = float(strength * (1. - smooth(.04, 1., d)));
                v.material.x = std::min(v.material.x, -amount);
            }
    }
}
void scatter(Mesh& m, const Planet& p, const Chart& chart, Vec center, double grid, double range,
             int type) {
    scenery::scatterCells(
        p, unit(chart.toWorld(center)), grid, range, type,
        [&](Vec n, double d, double patch, double r, scenery::Random rng) {
            Vec pt = n * p.radius;
            auto s = sample(p, n);
            Vec at = chart.toLocal(n * (p.radius + s.height));
            // Feather the edge of the high-resolution detail band.
            double fade = 1. - smooth(range * .64, range, d);
            if (type == 3) {
                if (s.height < .66 || s.height > 110 || fade < .08 || s.heat < .16)
                    return;
                double h = (6.1 + 7 * r) * smooth(.0, .37, fade);
                auto before = m.vertices.size();
                double grove = noise(pt / 39, p.seed + 361);
                double season = noise(pt / 72, p.seed + 586);
                using plants::TreeForm;
                if (s.moisture <= .28 && s.heat > .43 && s.height > 3.1 && s.height < 85. &&
                    s.rock < .46 && patch + .49 * grove > .07 && r > .54 && d < 107.) {
                    plants::joshua(m, at, h * .365 * (1. - smooth(89., 110., d)), rng.n, d);
                } else if (s.heat > .68 && s.height < 15 && s.moisture > .28 && patch > -.34) {
                    if (r > .38 || s.height < 2.7)
                        plants::tree(m, at, h * .67, rng.n, d, true);
                    else if (r > .085)
                        plants::broadleaf(m, at, h * .65, rng.n, d, TreeForm::Coastal, 0.);
                } else if (s.heat < .69 && s.moisture > .604 && patch > -.31) {
                    if (s.heat > .298 && (grove + patch * .4 > .17 || r < .18))
                        plants::broadleaf(m, at, h * 1.06, rng.n, d, TreeForm::Aspen, .39 + .38 * season);
                    else
                        plants::tree(m, at, h, rng.n, d, false);
                } else if (s.heat > .46 && s.heat < .705 && s.height > 3. && s.moisture > .435 &&
                           grove * .49 + patch * .51 + .38 * r > .271) {
                    plants::broadleaf(m, at, h * .84, rng.n, d, TreeForm::Oak, .65 + .61 * season);
                }
                if (m.vertices.size() != before && d < 31.)
                    contact(m, center, at, .46 + .081 * h, .366);
            } else if (type == 4) {
                if (fade < .04)
                    return;
                double field = .64 * patch + .36 * noise(pt / 4.7, p.seed + 126);
                if (s.height < -.75 && s.height > -20 && field > -.032 && rng.get() < .42)
                    plants::grass(m, at, (.21 + .58 * r) * fade, rng.n, d, field, s.moisture, true);
                if (s.height > 1.5 && s.height < 108 && s.heat > .18 && s.moisture > .37) {
                    double cover =
                        smooth(s.heat > .71 ? .332 : .371, .535, s.moisture) * smooth(1.5, 3.3, s.height);
                    double tuft = (.406 + .175 * r) * (.79 + .41 * smooth(-.52, .42, field));
                    if (rng.get() < cover && (field > -.43 || rng.get() < .58)) {
                        auto first = m.vertices.size();
                        plants::grass(m, at, tuft * fade, rng.n, d, field, s.moisture, false);
                        if (d < 35.) {
                            // Seat the wide bases along the local slope rather than leaving the
                            // downslope edge of the grass suspended in the air.
                            auto slope = [&](Vec axis) {
                                return std::clamp((sample(p, unit(pt + axis * .45)).height - s.height) /
                                                      .45,
                                                  -.57, .57);
                            };
                            double dx = slope(chart.axes.x), dz = slope(chart.axes.z);
                            for (size_t k = first; k < m.vertices.size(); ++k) {
                                auto& blade = m.vertices[k];
                                Vec delta = Vec(blade.pos) - at;
                                if (blade.material.x < 18 || blade.material.x >= plants::SedgeBlade)
                                    blade.pos.y +=
                                        float((dx * delta.x + dz * delta.z) * (1. - blade.uv.y));
                            }
                        }
                    }
                }
            } else if (type == 2) {
                if (p.ocean && (s.height < .55 || s.height > 94))
                    return;
                bool island = s.heat > .71 && s.moisture > .32 && s.height > 1.7 && s.height < 22;
                if (patch + .3 * s.wash < (island             ? -.19
                                           : s.moisture > .62 ? -.09
                                                              : .096) ||
                    s.rock > .48 || fade < .04)
                    return;
                double size = (.32 + .76 * r * r) * fade;
                if (d < 31.)
                    contact(m, center, at, .32 + .61 * size, .243);
                if (island && r < .82)
                    plants::shrub(m, at, size * 1.68, rng.n, d, .78);
                else
                    plants::shrub(m, at, size, rng.n, d, s.moisture);
            } else {
                double w = type == 0 ? .021 + .115 * r * r : scenery::boulderWidth(r);
                if (type == 1 && d < 31.)
                    contact(m, center, at, w * 1.46 + .14, .387);
                Frame axes = northFrame(n);
                auto point = [&](Vec v) { return at + chart.axes.local(axes.world(v)); };
                scenery::stone({}, w * fade, rng, s.moisture, [&](Vec a, Vec b, Vec c, Vec mat) {
                    m.triangle(point(a), point(b), point(c), mat);
                });
            }
        });
}
} // namespace

Landscape buildLandscape(Planet p, Chart chart, Vec center) {
    Landscape result{chart, center, {}};
    Mesh& mesh = result.terrain;
    auto climate = sample(p, unit(chart.toWorld(center)));
    mesh.vertices.reserve(p.ocean && climate.moisture > .37 ? 1260000 : 390000);
    mesh.indices.reserve(p.ocean && climate.moisture > .37 ? 2730000 : 1050000);
    // Each ring is twice as coarse as its predecessor. The fine outer edge
    // shares the coarse edge's linear interpolation, eliminating T-junction gaps.
    constexpr int side = N * 2 + 3;
    auto tile = std::make_unique<Point[]>(side * side);
    auto point = [&](int i, int j) -> Point& { return tile[(j + N + 1) * side + i + N + 1]; };
    double prevX = 0, prevZ = 0;
    for (double step = fineStep; step <= 64; step *= 2) {
        double cx = round(center.x / (2 * step)) * (2 * step),
               cz = round(center.z / (2 * step)) * (2 * step);
        int dx = int((prevX - cx) / step), dz = int((prevZ - cz) / step);
        auto hole = [&](int i, int j, int margin) {
            return step > fineStep && std::abs(2 * (i - dx) + 1) < N - margin &&
                   std::abs(2 * (j - dz) + 1) < N - margin;
        };
        for (int j = -N - 1; j <= N + 1; ++j)
            for (int i = -N - 1; i <= N + 1; ++i)
                if (!hole(i, j, 6))
                    point(i, j) = ground(p, chart, cx + i * step, cz + j * step);
        uint32_t base = uint32_t(mesh.vertices.size());
        for (int j = -N; j <= N; ++j)
            for (int i = -N; i <= N; ++i) {
                auto v = point(i, j);
                if (std::abs(i) == N && j % 2)
                    v.pos = (point(i, j - 1).pos + point(i, j + 1).pos) * .5;
                if (std::abs(j) == N && i % 2)
                    v.pos = (point(i - 1, j).pos + point(i + 1, j).pos) * .5;
                // The outer edge borrows the coarse mesh's height too, so
                // bedding meets across changes in resolution.
                if (std::abs(i) == N && j % 2)
                    v.height = (point(i, j - 1).height + point(i, j + 1).height) * .5;
                if (std::abs(j) == N && i % 2)
                    v.height = (point(i - 1, j).height + point(i + 1, j).height) * .5;
                // Use both pairs of diagonals for a filtered normal. This avoids
                // pinching at the crests of closely spaced sandstone shelves.
                Vec z = point(i, j + 1).pos - point(i, j - 1).pos,
                    x = point(i + 1, j).pos - point(i - 1, j).pos;
                Vec along = point(i + 1, j + 1).pos - point(i - 1, j - 1).pos;
                Vec across = point(i + 1, j - 1).pos - point(i - 1, j + 1).pos;
                Vec n = unit(cross(z * 2 + along - across, x * 2 + along + across));
                mesh.vertices.push_back({v.pos, n, {0, v.wash, v.rock}, {v.height, v.heat, v.moisture}});
                if (i < N && j < N && !hole(i, j, 0)) {
                    uint32_t k = base + (j + N) * (2 * N + 1) + i + N, l = k + 2 * N + 1;
                    // Favor the diagonal that follows the contour across this
                    // cell, so long ridges don't break into a row of spikes.
                    if (fabs(point(i, j).height - point(i + 1, j + 1).height) <
                        fabs(point(i + 1, j).height - point(i, j + 1).height))
                        mesh.indices.insert(mesh.indices.end(), {k, l, l + 1, k, l + 1, k + 1});
                    else
                        mesh.indices.insert(mesh.indices.end(), {k, l, k + 1, k + 1, l, l + 1});
                }
            }
        prevX = cx;
        prevZ = cz;
    }
    scatter(mesh, p, chart, center, 1.05, 35, 0);
    scatter(mesh, p, chart, center, scenery::boulderGrid, 171, scenery::boulderLayer);
    scatter(mesh, p, chart, center, 3.7, 108, 2);
    if (p.ocean) {
        scatter(mesh, p, chart, center, 8.5, 166, 3);
        scatter(mesh, p, chart, center, .66, 56, 4);
    }
    return result;
}

// Chamfer the six faces with a narrow rounded edge so backlight catches the lip.
void addBlock(Mesh& m, const Chart& chart, const Block& b, bool ghost) {
    Vec pos = chart.toLocal(b.center);
    Vec a[] = {chart.axes.local(b.axes.x), chart.axes.local(b.axes.y), chart.axes.local(b.axes.z)};
    double h = b.size * .5, k = h * (ghost ? 1 : .974);
    Vec mat = {ghost ? 4. : 3., double(b.finish), b.size};
    for (int axis = 0; axis < 3; ++axis)
        for (int sign : {-1, 1}) {
            Vec n = a[axis] * sign, right = a[(axis + 1) % 3], up = a[(axis + 2) % 3] * sign;
            uint32_t start = uint32_t(m.vertices.size());
            for (double v : {-h, -k, k, h})
                for (double u : {-h, -k, k, h}) {
                    Vec core = n * k + right * std::clamp(u, -k, k) + up * std::clamp(v, -k, k);
                    Vec normal = ghost ? n : unit(n * h + right * u + up * v - core);
                    Vec pt = pos + core + normal * (h - k);
                    m.vertices.push_back({pt, normal, mat, {u / h, v / h, 0}});
                }
            for (int i = 0; i < 3; ++i)
                for (int j = 0; j < 3; ++j) {
                    uint32_t t = start + i * 4 + j;
                    m.indices.insert(m.indices.end(), {t, t + 1, t + 4, t + 1, t + 5, t + 4});
                }
        }
}
} // namespace skybox
