#pragma once
#include "world.hpp"
#include <array>

namespace skybox {
constexpr double viewScale = .616;
inline double uiScale(int w, int h) {
    return std::clamp(std::min(w / 1360., h / 855.), .65, 2.5);
}
struct EditTool {
    Block source, preview;
    Vec offset{}, center{}, right, front, up, eye;
    std::array<Vec, 3> directions;
    double rotation = 0., pixels = 0., width = 0., height = 0., scale = 1.;
    int handle = -1;
    Vec startMouse{}, startOffset{};
    double startRotation = 0., startPixels = 0.;
    bool valid = false, visible = false;
    Vec savedOffset{};
    double savedRotation = 0;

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
    }
    int hit(double x, double y, int mode) const {
        if (!visible || mode == 3)
            return -1;
        Vec delta = Vec{x, y, 0} - center;
        if (mode != 1 && fabs(delta.length() - 80) < 10)
            return 3;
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
        startPixels = pixels;
    }
    void drag(int x, int y) {
        if (handle < 0)
            return;
        Vec mouse{x / scale, y / scale, 0}, delta = mouse - startMouse;
        if (handle == 3) {
            Vec a = startMouse - center, b = mouse - center;
            rotation =
                remainder(startRotation + atan2(a.x * b.y - a.y * b.x, dot(a, b)), 6.283185307179586);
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
        preview = transformed(source, offset, rotation);
        preview.paint = color;
        preview.finish = finish;
    }
};
} // namespace skybox
