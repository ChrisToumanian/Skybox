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
constexpr Vec up{0, 1, 0};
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
void oval(Mesh& m, Vec center, double r, double h, Vec color) {
    for (int i = 0; i < 5; i++) {
        double a = -tau * .25 + tau * i * .1, b = a + tau * .1;
        taper(m, center + up * (h * sin(a)), center + up * (h * sin(b)), r * cos(a), r * cos(b), color,
              9);
    }
}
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
void traveler(Mesh& m, const Chart& chart, const Visitor& peer) {
    Vec origin = chart.toLocal(peer.foot);
    Vec u = chart.axes.local(unit(peer.foot)), look = chart.axes.local(peer.forward);
    Vec x = unit(cross(look,u)), f = unit(cross(u,x));
    double tilt = std::clamp(dot(look,u),-.56,.56);
    Vec headUp = unit(u-f*tilt);
    // The same coat color is visible to the wearer and other players.
    auto cloth = pigment(!peer.name.empty() && (peer.name.front() % 2) ? Vec{.706, .296, .155} : Vec{.109, .386, .432});
    auto leather = pigment({.184, .142, .125}), linen = pigment({.917, .819, .627});
    auto neutral = pigment({.41, .383, .352});
    auto shirt = (peer.outfit & 2) ? linen : neutral;
    auto jacket = (peer.outfit & 4) ? cloth : shirt;
    auto trousers = (peer.outfit & 16) ? pigment({.234, .221, .255}) : neutral;
    double bob = .041 * peer.movement * cos(2*peer.stride);
    for (int i : {-1, 1}) {
        double sway = sin(peer.stride) * i * peer.movement;
        double lift = std::max(0.,cos(peer.stride)*i) * peer.movement;
        auto hip = origin + u * (.88+bob) + x * (i * .107),
             knee = origin + u * (.48 + bob*.5 + lift*.09) + x * (i * .124) + f * (.145 * sway + .042 + .14*lift);
        auto ankle = origin + u * (.087 + .135 * lift) + x * (i * .118) + f * (.29 * sway);
        taper(m, hip, knee, .11, .076, trousers);
        taper(m, knee, ankle, .087, .058, trousers);
        if (peer.outfit & 32)
            taper(m, ankle - f * .062, ankle + f * .163, .089, .075, leather, 8, true);
        else
            oval(m, ankle, .067, .071, neutral);
        auto shoulder = origin + u * (1.32+bob) + x * (i * .205) - f * (sway*.04);
        auto hand = shoulder - u * .557 + x * (.098 * i) - f * (sway * .229);
        Vec elbow = (shoulder+hand)*.5 - f*(.045+.04*std::abs(sway));
        taper(m, shoulder, elbow, .093, .071, jacket);
        taper(m, elbow, hand, .074, .053, jacket);
        oval(m, hand, .06, .078, (peer.outfit & 8) ? leather : neutral);
    }
    origin = origin + u*bob;
    taper(m, origin + u * .71, origin + u * 1.425, .298, .204, jacket, 12, true);
    taper(m, origin + u * 1.33, origin + u * 1.498, .278, .151, shirt, 12, true);
    Vec head = origin + u*1.49 + headUp*.103;
    oval(m, head, .138, .174, leather);
    if (peer.outfit & 1) {
        taper(m, head + headUp*.105, head + headUp*.134, .275, .29, linen, 14, true);
        taper(m, head + headUp*.134, head + headUp*.221, .162, .135, linen, 14, true);
    }
    oval(m, origin + u * 1.101 - f * .235, .177, .234, pigment({.432, .265, .163}));
}
} // namespace skybox
