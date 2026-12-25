#pragma once
#include "world.hpp"
#include <array>

namespace skybox {
constexpr double viewScale = .616;
inline double uiScale(int w, int h) {
    return std::clamp(std::min(w / 1360., h / 855.), .65, 2.5);
}
struct EditTool {
    struct RotationRing {
        Vec major, minor;
        double sign = 1;
        Vec at(double angle) const { return major * cos(angle) + minor * sin(angle); }
        Vec parameter(Vec p) const {
            return {dot(p, major) / major.length2(), dot(p, minor) / minor.length2(), 0};
        }
        double distance(Vec p) const {
            Vec v = parameter(p);
            return (p - at(atan2(v.y, v.x))).length();
        }
    };
    // Three translation arrows, turn ring, free move and tilt ring.
    static constexpr int handleCount = 6;
    std::array<RotationRing, 2> rings{};
    Block source, preview;
    Vec offset{}, center{}, right, front, up, eye;
    std::array<Vec, 3> directions;
    double rotation = 0., tilt = 0., pixels = 0., width = 0., height = 0., scale = 1.;
    int handle = -1;
    Vec startMouse{}, startOffset{};
    double startRotation = 0., startTilt = 0., startPixels = 0.;
    bool valid = false, visible = false;
    Vec savedOffset{};
    double savedRotation = 0., savedTilt = 0.;

    void project(int w, int h, const Body& body, double yaw, double pitch) {
        scale = uiScale(w, h);
        width = w / scale;
        height = h / scale;
        eye = body.eye();
        front = body.axes.forward(yaw, pitch);
        right = body.axes.world({cos(yaw), 0, sin(yaw)});
        up = cross(right, front);
        Vec ray = preview.center - eye;
        visible = dot(ray, front) > .15;
        double z = std::max(.15, dot(ray, front));
        pixels = height / (2 * viewScale * z);
        center = {width * .5 + dot(ray, right) * pixels, height * .5 - dot(ray, up) * pixels, 0};
        int i = 0;
        for (auto axis : {source.axes.x, source.axes.y, source.axes.z}) {
            Vec d = axis - ray * (dot(axis, front) / z);
            Vec projected{dot(d, right), -dot(d, up), 0};
            directions[i++] = unit(projected);
        }
        // Axes nearly parallel to the view otherwise collapse into the
        // same handle. Use an oblique direction for the depth arrow.
        if (fabs(dot(directions[0], directions[2])) > .91 || directions[0].length2() < .5 ||
            directions[2].length2() < .5) {
            int depth = fabs(dot(source.axes.x, front)) > fabs(dot(source.axes.z, front)) ? 0 : 2;
            directions[depth] = unit(Vec{depth == 0 ? .62 : -.62, 1, 0});
        }
        if (directions[1].length2() < .5)
            directions[1] = {0, -1, 0};
        // Project each rotation plane into the view, keeping an edge-on
        // ring wide enough to grab. Use that same ellipse for dragging.
        auto ring = [&](Vec axis, double radius) {
            Vec minor{dot(axis, right), -dot(axis, up), 0};
            minor = minor.length2() < 1.e-6 ? Vec{0, 1, 0} : unit(minor);
            Vec major{minor.y, -minor.x, 0};
            double facing = dot(axis, unit(ray));
            return RotationRing{major * radius, minor * (radius * std::clamp(fabs(facing), .34, 1.)),
                                facing < 0 ? -1. : 1.};
        };
        rings[0] = ring(unit(source.center) * -1, 84);
        rings[1] = ring(preview.axes.x, 99);
    }
    int hit(double x, double y, int mode) const {
        if (!visible || mode == 3)
            return -1;
        Vec delta = Vec{x, y, 0} - center;
        if (mode != 1) {
            double turn = rings[0].distance(delta), pitch = rings[1].distance(delta);
            if (std::min(turn, pitch) < 9)
                return turn <= pitch ? 3 : 5;
        }
        if (mode == 2)
            return -1;
        if (delta.length() < 16)
            return 4;
        for (int i = 0; i < 3; i++) {
            double along = std::clamp(dot(delta, directions[i]), 19., 125.);
            if ((delta - directions[i] * along).length() < 13)
                return i;
        }
        return -1;
    }
    void start(int axis, int x, int y) {
        handle = axis;
        startMouse = {x / scale, y / scale, 0};
        startOffset = offset;
        startRotation = rotation;
        startTilt = tilt;
        startPixels = pixels;
    }
    void drag(int x, int y) {
        if (handle < 0)
            return;
        Vec mouse{x / scale, y / scale, 0}, delta = mouse - startMouse;
        if (handle == 3 || handle == 5) {
            const auto& ring = rings[handle == 3 ? 0 : 1];
            Vec a = ring.parameter(startMouse - center), b = ring.parameter(mouse - center);
            double angle = ring.sign * atan2(a.x * b.y - a.y * b.x, dot(a, b));
            if (handle == 3)
                rotation = remainder(startRotation + angle, 6.283185307179586);
            else
                tilt = remainder(startTilt + angle, 6.283185307179586);
        } else {
            if (handle == 4)
                offset = startOffset + source.axes.local(right * delta.x - up * delta.y) / startPixels;
            else {
                Vec axis = handle == 0 ? Vec{1, 0, 0} : handle == 1 ? Vec{0, 1, 0} : Vec{0, 0, 1};
                offset = startOffset + axis * (dot(delta, directions[handle]) / startPixels);
            }
        }
        auto color = preview.paint;
        int finish = preview.finish;
        preview = transformed(source, offset, rotation, tilt);
        preview.paint = color;
        preview.finish = finish;
    }
};
} // namespace skybox
