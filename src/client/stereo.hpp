#pragma once
#include "world.hpp"
namespace skybox {
// OpenXR LOCAL uses metres, right-handed Y up, looking along -Z.
// Offsets are relative to the initial head centre or last recenter.
struct TrackedPose {
    Vec offset;
    Frame axes;
};
struct StereoEye : TrackedPose {
    double left=-1., right=1., bottom=-1., top=1.; // signed tangents
    unsigned texture=0; // runtime-owned 2D GL color target
    Vec projection() const {
        return {(right+left)/(right-left),(top+bottom)/(top-bottom),0};
    }
};
struct StereoFrame {
    int width=0,height=0;
    TrackedPose head;
    std::array<HandMotion,2> hands; // VIEW-relative, sampled at display time
    bool focused=false;
    StereoEye eyes[2];
    double turn=0; // client snap yaw, independent of physical head rotation
};
inline Frame compose(const Frame& a,const Frame& b) {
    return {a.world(b.x),a.world(b.y),a.world(b.z)};
}
inline Frame rigAxes(Frame base,double yaw) {
    return {base.world({cos(yaw),0,sin(yaw)}),base.y,base.forward(yaw)*-1.};
}
inline TrackedPose onPlanet(const TrackedPose& local, Vec anchor, Frame rig) {
    return {anchor+rig.world(local.offset),compose(rig,local.axes)};
}
inline double headYaw(const Frame& head) { return atan2(-head.z.x,head.z.z); }
inline double headPitch(const Frame& head) { return asin(std::clamp(-head.z.y,-1.,1.)); }
}
