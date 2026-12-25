#pragma once
#include "world.hpp"

namespace skybox {
// Metres in the placed object's local frame. Tower walls stretch around
// human-sized portals. Standalone door assemblies resize as a single prop.
struct Doorway {
    Vec half;
    double width, height, sill, wall, z;
    bool single=false;
    double bottom() const { return sill-half.y; }
    double leafWidth() const { return single ? width : width*.5; }
    double hinge() const { return z-.375*wall; }
    Vec pivot(double side) const { return {side*width*.5,0,hinge()}; }
    // Local frame of a leaf rotated away from the doorway toward +Z.
    Frame swing(double side, double radians) const {
        const double c=cos(radians), s=-side*sin(radians);
        return {{c,0,s},{0,1,0},{-s,0,c}};
    }
};
constexpr double doorArc=1.5707963267948966;
inline double towerCeiling(const Block& b) {
    const double h=b.halfExtents().y;
    return h-std::min(.29*h,std::max(.16,2.*h-2.55));
}
inline bool hasDoor(const Block& b) {
    if (door(b.finish/2)) return true;
    if (!tower(b.finish/2)) return false;
    const Vec h=b.halfExtents();
    return h.x>=1. && h.y>=1.3 && h.z>=.4;
}
inline bool doorOpen(const Block& b) { return (b.finish&1) && hasDoor(b); }
inline Doorway doorway(const Block& b) {
    const Vec h=b.halfExtents();
    if (door(b.finish/2)) {
        const bool single=assets[b.finish/2].half.x<.78;
        const auto scale=b.stretch*b.size;
        return {h,(single ? .90 : 1.44)*scale.x,2.24*scale.y,.05*scale.y,.32*scale.z,.16*scale.z,single};
    }
    return {h,1.44,2.24,.05,.16,h.z};
}
bool doorHit(const Block&, Vec worldPoint);
bool doorBlocked(const Block&, Vec feet);
} // namespace skybox
