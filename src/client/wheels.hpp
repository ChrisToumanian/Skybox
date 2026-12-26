#pragma once
#include "world.hpp"

namespace skybox {
// Vehicle meshes face +Z, so local +X points to the driver's left. Lock
// is positive toward that local X axis, independent of the rolling direction.
inline double frontLock(int input,double speed) {
    return -input*mix(.53,.205,smooth(1.,23.,fabs(speed)));
}
inline double rollingLock(const Frame& before,const Frame& after,double travel,double axle) {
    // For a reversing car both the heading change and the travel flip.
    return std::clamp(atan(axle*dot(after.z,before.x)/travel),-.54,.54);
}
inline Vec tyreRotation(Vec a,double roll,double lock) {
    const double y=a.y*cos(roll)-a.z*sin(roll), z=a.y*sin(roll)+a.z*cos(roll);
    return {a.x*cos(lock)+z*sin(lock),y,z*cos(lock)-a.x*sin(lock)};
}
} // namespace skybox
