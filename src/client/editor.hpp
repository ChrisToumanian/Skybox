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
    // Translation arrows, turn ring, free move, tilt ring and three square stretch handles.
    static constexpr int stretchMode = 4, firstStretch = 6, handleCount = firstStretch + 3;
    std::array<RotationRing, 2> rings{};
    Block source, preview;
    Vec offset{}, center{}, right, front, up, eye;
    std::array<Vec, 3> directions{}, stretchDirections{};
    double rotation = 0., tilt = 0., pixels = 0., width = 0., height = 0., scale = 1.;
    int handle = -1;
    Vec startMouse{}, startOffset{};
    double startRotation = 0., startTilt = 0., startPixels = 0.;
    bool valid = false, visible = false;
    Vec savedOffset{};
    Vec savedStretch{1, 1, 1}, startStretch{}, startDirection{};
    double savedRotation = 0., savedTilt = 0.;

    bool stretchable() const { return building(source.finish / 2); }
    std::array<Vec, 3> projectAxes(const Frame& axes, Vec ray, double z) const {
        std::array<Vec, 3> out;
        std::array<Vec, 3> basis{axes.x, axes.y, axes.z};
        for (int i = 0; i < 3; ++i) {
            Vec d = basis[i] - ray * (dot(basis[i], front) / z);
            out[i] = unit({dot(d, right), -dot(d, up), 0});
        }
        // When two projected axes coincide, give the foreshortened one
        // an oblique handle. Include tilted frames and overhead views.
        for (int i = 0; i < 3; ++i) {
            int j = (i + 1) % 3;
            bool collapsed = out[i].length2() < .5;
            if (!collapsed && dot(out[i], out[j]) < .93)
                continue;
            int depth = collapsed || fabs(dot(basis[i],front)) >= fabs(dot(basis[j],front)) ? i : j;
            double best = 2.;
            for (double dx : {-.62, .62})
                for (double dy : {1., -1.}) {
                    Vec candidate = unit({dx, dy, 0});
                    double score = std::max(dot(candidate, out[(depth + 1) % 3]),
                                            dot(candidate, out[(depth + 2) % 3]));
                    if (score < best) {
                        best = score;
                        out[depth] = candidate;
                    }
                }
        }
        return out;
    }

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
        directions = projectAxes(source.axes, ray, z);
        stretchDirections = projectAxes(preview.axes, ray, z);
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
        bool stretch = mode == stretchMode;
        if (stretch && !stretchable())
            return -1;
        if (!stretch && mode != 1) {
            double turn = rings[0].distance(delta), pitch = rings[1].distance(delta);
            if (std::min(turn, pitch) < 9)
                return turn <= pitch ? 3 : 5;
        }
        if (mode == 2)
            return -1;
        if (!stretch && delta.length() < 16)
            return 4;
        double best = stretch ? 15. : 13.;
        int nearest = -1;
        for (int i = 0; i < 3; i++) {
            auto dir = stretch ? stretchDirections[i] : directions[i];
            double along = std::clamp(dot(delta, dir), stretch ? 27. : 19., 125.);
            double distance = (delta - dir * along).length();
            if (distance < best) {
                best = distance;
                nearest = stretch ? i + firstStretch : i;
            }
        }
        return nearest;
    }
    void start(int axis, int x, int y) {
        handle = axis;
        startMouse = {x / scale, y / scale, 0};
        startOffset = offset;
        startRotation = rotation;
        startTilt = tilt;
        startPixels = pixels;
        startStretch = preview.stretch;
        if (handle >= firstStretch)
            startDirection = stretchDirections[handle - firstStretch];
    }
    void drag(int x, int y) {
        if (handle < 0)
            return;
        Vec mouse{x / scale, y / scale, 0}, delta = mouse - startMouse;
        if (handle >= firstStretch) {
            // Freeze the drag plane at press time. As a block grows upward,
            // its center moves, but its lower face must stay put.
            int axis = handle - firstStretch;
            Vec base=source.halfExtents();
            Vec size{2.*base.x/source.stretch.x,2.*base.y/source.stretch.y,2.*base.z/source.stretch.z};
            double span=axis==0?size.x:axis==1?size.y:size.z;
            double change = dot(delta, startDirection) / (startPixels * span);
            Vec value = startStretch;
            double& factor = axis == 0 ? value.x : axis == 1 ? value.y : value.z;
            factor = std::clamp(factor + change, .05, 8.);
            double lift = (value.y - startStretch.y) * .5 * size.y;
            // Keep the starting end fixed as a timber's length changes.
            double extension=lumber(source.finish/2) ? (value.z-startStretch.z)*.5*size.z : 0.;
            offset = startOffset + source.axes.local(preview.axes.y*lift + preview.axes.z*extension);
            preview.stretch = value;
        } else if (handle == 3 || handle == 5) {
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
        Vec stretch = preview.stretch;
        preview = transformed(source, offset, rotation, tilt);
        preview.paint = color;
        preview.finish = finish;
        preview.stretch = stretch;
    }
};
} // namespace skybox
