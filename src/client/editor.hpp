#pragma once
#include "world.hpp"
#include <array>

namespace skybox {
constexpr double viewScale = .616;
inline double uiScale(int w, int h) {
    return std::clamp(std::min(w / 1360., h / 855.), .65, 2.5);
}
// The VR panel spans a fixed viewing angle even on an ultrawide mirror.
// Scale its controls and the editor's pointer hit zones together.
inline double headsetScale(int w,int h) {
    return std::min(w/975.,h/572.);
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
    // Translation arrows, turn ring, free move, tilt ring and paired handles for opposite faces.
    static constexpr int stretchMode = 3, paintMode = 4;
    static constexpr int firstStretch = 6, handleCount = firstStretch + 6;
    std::array<RotationRing, 2> rings{};
    Block source, preview;
    Vec offset{}, center{}, right, front, up, eye, pickedPoint;
    std::array<Vec, 3> directions{}, stretchDirections{};
    double rotation = 0., tilt = 0., pixels = 0., width = 0., height = 0., scale = 1.;
    int handle = -1;
    Vec startMouse{}, startOffset{};
    double startRotation = 0., startTilt = 0., startPixels = 0.;
    bool valid = false, visible = false, shiftDown = false;
    Vec savedOffset{};
    Vec savedStretch{1, 1, 1}, startStretch{}, startDirection{};
    double savedRotation = 0., savedTilt = 0., savedSize = 1., startSize = 1.;
    int dimension = -1;
    std::string input;

    bool uniform() const { return source.prop(); }
    int sizeHandles() const { return uniform() ? 1 : 3; }
    int faceCount() const { return uniform() ? 1 : 6; }
    Vec faceDirection(int face) const { return stretchDirections[face%3] * (face<3 ? 1. : -1.); }
    static double component(Vec v, int axis) { return axis == 0 ? v.x : axis == 1 ? v.y : v.z; }
    double originalSpan(int axis) const {
        return 2. * component(source.halfExtents(), axis) / component(source.stretch, axis);
    }
    static std::string hundredths(double value) {
        // Preserve the exact cross-section of inch-size boards (e.g. 10.16 cm).
        auto n = int(std::round(value * 100.));
        std::string result = std::to_string(n / 100);
        if (n % 100) {
            result += '.';
            result += char('0' + n / 10 % 10);
            if (n % 10) result += char('0' + n % 10);
        }
        return result;
    }
    std::string centimetres(int axis) const {
        return hundredths(200. * component(preview.halfExtents(), axis));
    }
    std::string percent() const { return hundredths(preview.size * 100.); }
    void resize(int axis, double value) {
        if (uniform()) {
            // Anchor the local base for tilted props. Canoes instead sit
            // one scaled freeboard above the planet's water surface.
            const double oldSize = preview.size, oldHeight = preview.halfExtents().y;
            preview.size = std::clamp(value, .25, 4.);
            const Vec shift = canoe(source.finish / 2)
                ? unit(preview.center) * (canoeFreeboard * (preview.size - oldSize))
                : preview.axes.y * (preview.halfExtents().y - oldHeight);
            offset = offset + source.axes.local(shift);
            preview.center = source.center + source.axes.world(offset);
            return;
        }
        const double span = originalSpan(axis);
        Vec& s = preview.stretch;
        double& factor = axis == 0 ? s.x : axis == 1 ? s.y : s.z;
        const double next = std::clamp(value / span, minStretch, maxStretch);
        // Anchor the lower face and the starting end of a piece of stock.
        if (axis == 1 || (axis == 2 && lumber(source.finish / 2))) {
            Vec axisDir = axis == 1 ? preview.axes.y : preview.axes.z;
            offset = offset + source.axes.local(axisDir) * ((next - factor) * .5 * span);
            preview.center = source.center + source.axes.world(offset);
        }
        factor = next;
    }
    std::array<Vec, 3> projectAxes(const Frame& axes, Vec ray, double z) const {
        std::array<Vec, 3> out;
        std::array<Vec, 3> basis{axes.x, axes.y, axes.z};
        for (int i = 0; i < 3; ++i) {
            Vec d = basis[i] - ray * (dot(basis[i], front) / z);
            out[i] = unit({dot(d, right), -dot(d, up), 0});
        }
        // Opposite ends share a line. Keep the two clearest projections,
        // fanning a foreshortened axis into free space in the screen plane.
        std::array<int,3> order{0,1,2};
        std::sort(order.begin(), order.end(), [&](int a,int b) {
            return fabs(dot(basis[a],ray)) < fabs(dot(basis[b],ray));
        });
        for (int k=1; k<3; ++k) {
            Vec& d = out[order[k]];
            auto crowding = [&](Vec v) {
                double score = fabs(dot(v,out[order[0]]));
                if (k==2) score = std::max(score,fabs(dot(v,out[order[1]])));
                return score;
            };
            if (d.length2() > .5 && crowding(d) < .92) continue;
            Vec original=d;
            double best=2.;
            for (int i=0; i<24; ++i) {
                double angle=i*.2617993877991494;
                Vec v{cos(angle),sin(angle),0};
                double score = crowding(v) - .08*dot(v,original);
                if (score < best) { best=score; d=v; }
            }
        }
        return out;
    }

    void project(int w, int h, const Body& body, double yaw, double pitch, const Frame* head=nullptr,
                 double panelScale=viewScale,const Vec* fixedEye=nullptr) {
        scale = head ? headsetScale(w,h) : uiScale(w,h);
        width = w / scale;
        height = h / scale;
        eye = fixedEye ? *fixedEye : body.eye();
        front = body.axes.forward(yaw, pitch);
        right = body.axes.world({cos(yaw), 0, sin(yaw)});
        up = cross(right, front);
        if (head) {
            right=head->x;
            up=head->y;
            front=head->z*-1.;
        }
        // When only the near end of a long member is on screen, keep its
        // handles anchored near the selected surface, rather than far away.
        Vec pivot = preview.center;
        if (source.id && (pivot - pickedPoint).length2() > 25.)
            pivot = preview.closestPoint(pickedPoint);
        Vec ray = pivot - eye;
        visible = dot(ray, front) > .15;
        double z = std::max(.15, dot(ray, front));
        pixels = (head ? width : height) / (2 * panelScale * z);
        center = {width * .5 + dot(ray, right) * pixels, height * .5 - dot(ray, up) * pixels, 0};
        directions = projectAxes(source.axes, ray, z);
        if (uniform())
            stretchDirections[0] = unit({1., -1., 0.});
        else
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
        if (!visible || mode == paintMode)
            return -1;
        Vec delta = Vec{x, y, 0} - center;
        bool stretch = mode == stretchMode;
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
        for (int i = 0; i < (stretch ? faceCount() : 3); i++) {
            auto dir = stretch ? faceDirection(i) : directions[i];
            double along = std::clamp(dot(delta, dir), stretch ? 27. : 19., 125.);
            double distance = (delta - dir * along).length();
            if (distance < best) {
                best = distance;
                nearest = stretch ? i + firstStretch : i;
            }
        }
        return nearest;
    }
    void start(int axis, int x, int y, bool shift = false) {
        shiftDown = shift;
        handle = axis;
        startMouse = {x / scale, y / scale, 0};
        startOffset = offset;
        startRotation = rotation;
        startTilt = tilt;
        startPixels = pixels;
        startStretch = preview.stretch;
        startSize = preview.size;
        if (handle >= firstStretch)
            startDirection = faceDirection(handle - firstStretch);
        else if (handle < 3)
            startDirection = directions[handle];
    }
    void drag(int x, int y) {
        if (handle < 0)
            return;
        Vec mouse{x / scale, y / scale, 0}, delta = mouse - startMouse;
        if (handle >= firstStretch) {
            // Doubling and halving take the same screen distance for small
            // decor and full-size vehicles, regardless of camera distance.
            if (uniform()) {
                resize(0, startSize * std::exp2(dot(delta, startDirection) / 125.));
                return;
            }
            // Recompute from mouse-down so a clamped drag is fully reversible.
            int face = handle - firstStretch, axis = face % 3;
            Vec shift;
            if (shiftDown) {
                const auto& s = startStretch;
                double ratio = std::clamp(std::exp2(dot(delta,startDirection) / 125.),
                                          minStretch / std::min({s.x,s.y,s.z}),
                                          maxStretch / std::max({s.x,s.y,s.z}));
                auto scaled = [&](double v) { return std::clamp(v*ratio,minStretch,maxStretch); };
                preview.stretch = {scaled(s.x),scaled(s.y),scaled(s.z)};
                shift = preview.axes.y * ((preview.stretch.y-s.y)*.5*originalSpan(1));
            } else {
                double span = originalSpan(axis);
                double initial = component(startStretch,axis);
                double next = std::clamp(initial + dot(delta,startDirection)/(startPixels*span),
                                         minStretch,maxStretch);
                Vec& s = preview.stretch;
                s = startStretch;
                (axis==0 ? s.x : axis==1 ? s.y : s.z) = next;
                Vec normal = axis==0 ? preview.axes.x : axis==1 ? preview.axes.y : preview.axes.z;
                shift = normal * ((next-initial)*span*(face<3 ? .5 : -.5));
            }
            offset = startOffset + source.axes.local(shift);
            preview.center = source.center + source.axes.world(offset);
            return;
        } else if (handle == 3 || handle == 5) {
            const auto& ring = rings[handle == 3 ? 0 : 1];
            Vec a = ring.parameter(startMouse - center), b = ring.parameter(mouse - center);
            double angle = ring.sign * atan2(a.x * b.y - a.y * b.x, dot(a, b));
            double value = (handle == 3 ? startRotation : startTilt) + angle;
            if (shiftDown) {
                Vec vertical = unit(source.center);
                double base = handle == 3 ? heading(source.axes.x,vertical) :
                    atan2(-dot(source.axes.z,vertical), dot(source.axes.y,vertical));
                value = std::round((base+value)/turnStep)*turnStep-base;
            }
            (handle==3 ? rotation : tilt) = remainder(value, 6.283185307179586);
        } else {
            if (handle == 4)
                offset = startOffset + source.axes.local(right * delta.x - up * delta.y) / startPixels;
            else {
                Vec axis = handle == 0 ? Vec{1, 0, 0} : handle == 1 ? Vec{0, 1, 0} : Vec{0, 0, 1};
                offset = startOffset + axis * (dot(delta, startDirection) / startPixels);
            }
            if (shiftDown) {
                if (handle==0 || handle==4) offset.x = std::round(offset.x*10.)/10.;
                if (handle==1 || handle==4) offset.y = std::round(offset.y*10.)/10.;
                if (handle==2 || handle==4) offset.z = std::round(offset.z*10.)/10.;
            }
        }
        auto pose = transformed(source, offset, rotation, tilt);
        preview.center = pose.center;
        preview.axes = pose.axes;
    }
};
} // namespace skybox
