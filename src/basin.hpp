#pragma once
#include "world.hpp"
namespace skybox::basin {
// Coordinates on a tangent plane. The foreland faces the local divide.
inline constexpr double datum = 32., magnification = 5.6, pitch = .052;
inline Vec axis(double radius, double x, double depth) {
    return unit({radius + datum, -depth, x});
}
inline Vec axis(Frame f,double radius,double x,double depth) {
    return unit(f.y*(radius+datum)+f.x*x-f.z*depth);
}
bool available(const Planet&);
Body lookout(const Planet&);
std::optional<Frame> region(const Planet&,Vec world);
bool openFloor(const Planet&,Vec world);
} // namespace skybox::basin
