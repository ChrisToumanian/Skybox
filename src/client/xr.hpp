#pragma once
#include "stereo.hpp"
#include <memory>
#include <algorithm>
namespace skybox {
struct VrOptions {
    bool leftHanded=false;
    int turnDegrees=30;
    int smoothing=1;
    bool valid() const {
        return (turnDegrees==15 || turnDegrees==30 || turnDegrees==45 || turnDegrees==60) &&
               smoothing>=0 && smoothing<=2;
    }
};
// Virtual focal length for sizing edit handles at the selected object.
constexpr double panelTangent=.635;
struct VrAim {
    Vec origin{}, direction{};
    bool tracked=false;
};
// OpenXR grip -Z runs from little finger to thumb. The glove extends
// along -Y, with its thumb on -Z. The aim action is a separate pointer.
inline void placeControllerHand(HandMotion& hand,const TrackedPose& grip,bool left) {
    hand.valid=true;
    hand.axes=grip.axes;
    hand.wrist=grip.offset+grip.axes.y*.074+grip.axes.x*(left ? -.015 : .015);
}
struct VrInput {
    double moveX=0,moveY=0,turnX=0,turnY=0,throttle=0,brake=0;
    bool throttleActive=false,brakeActive=false;
    bool pack=false,build=false,jump=false,exit=false,recenter=false,map=false; // rising edges
    bool up=false,packHeld=false,grip=false,modifier=false,focused=false;
    VrAim aim,alternate;
    void mirrorHands() {
        std::swap(moveX,turnX); std::swap(moveY,turnY);
        std::swap(throttle,brake); std::swap(pack,jump);
        std::swap(throttleActive,brakeActive);
        std::swap(packHeld,up); std::swap(build,exit);
        std::swap(recenter,map); std::swap(grip,modifier);
        std::swap(aim,alternate);
    }
};
class Headset {
    struct Impl;
    std::unique_ptr<Impl> impl;
public:
    Headset();
    ~Headset();
    void open(void* dc,void* glContext);
    // Poll, pace frame, acquire both eye images. False = idle or closing.
    bool begin(StereoFrame& frame,VrInput& input);
    void end();
    bool closing() const;
    void recenter();
};
}
