#pragma once
#include "world.hpp"
#include "seating.hpp"

namespace skybox {
// Map camera direction onto a small neck motion, relative to the
// driver's seat. The chase camera normally looks down at the road.
// Keep a level gaze there and taper side glances across the rear view.
struct DriverLook { double yaw, rise; };
inline DriverLook driverLook(Vec camera,Vec seatFront,Vec radial) {
    Vec right=cross(seatFront,radial);
    double side=dot(camera,right)/std::max(.4,right.length());
    return {.255*side,.275*std::max(0.,dot(camera,radial))};
}
// Vehicle meshes face +Z, so local +X points to the driver's left. Lock
// is positive toward that local X axis, independent of the rolling direction.
inline double frontLock(double input,double speed) {
    return -input*mix(.53,.205,smooth(1.,23.,fabs(speed)));
}
// Road coordinates are measured from the tyre contact patch. The same
// wheel frame locates the rim, instrument panel and both glove contacts.
struct SteeringColumn {
    Vec hub;
    double radius;
    Vec up;
    Vec axis() const { return {0.,-up.z,up.y}; }
};
inline SteeringColumn steeringColumn(int slot) {
    if (openCar(slot)) return {{.4,1.14,.42},.175,unit({0.,.958,.287})};
    if (assets[slot].color==0x20232B) return {{.421,1.,.512},.165,unit({0.,1.,.38})};
    return {{.393,.928,.572},.157,unit({0.,1.,.27})};
}
inline double steeringAngle(double lock) {
    return std::clamp(lock*2.18,-1.12,1.12);
}
inline Vec driverEye(const Block& car,int seat) {
    const int slot=car.finish/2;
    const double height=openCar(slot)?1.466:assets[slot].color==0x20232B?1.333:1.202;
    auto p=seatOffset(car,seat);
    p.y=(height-assets[slot].half.y)*car.size;
    // Put the eye just ahead of the headrest, with the wheel below the
    // road horizon even when the entire cabin follows a slope.
    p.z-=car.size*(seat>=2?.018:.067);
    return car.center+car.axes.world(p);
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
