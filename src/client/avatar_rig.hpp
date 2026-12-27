#pragma once
#include "stereo.hpp"

namespace skybox {
// Head orientation is instantaneous. A small look around doesn't move
// the boots. Larger turns bring the hips around, even across +/- pi.
struct AvatarRig {
    double yaw=0.;
    std::array<HandMotion,2> fingers{};
    std::array<double,2> lost{};
    void advance(const StereoFrame& frame,double dt,bool walking) {
        const auto& h=frame.head.axes;
        double look=atan2(h.x.z-h.z.x,h.x.x+h.z.z);
        double delta=std::remainder(look-yaw,6.28318530718);
        double slack=walking ? .04 : .54;
        yaw=std::remainder(yaw+(delta-std::clamp(delta,-slack,slack))*
            (1.-exp(-dt*(walking?10.:7.))),6.28318530718);
        for (int i:{0,1}) {
            const auto& sample=frame.hands[i];
            auto& out=fingers[i];
            if (!sample.valid) {
                lost[i]+=dt;
                if (lost[i]>.085 || !frame.focused) out={};
                continue;
            }
            lost[i]=0.;
            double t=out.valid ? 1.-exp(-dt*24.) : 1.;
            out.valid=true;
            out.axes=compose(h,sample.axes);
            out.wrist=frame.head.offset+h.world(sample.wrist);
            out.spread=mix(out.spread,sample.spread,t);
            for (int k=0;k<5;++k) out.curl[k]=mix(out.curl[k],sample.curl[k],t);
        }
    }
    AvatarMotion pose(Frame base,const StereoFrame& frame) const {
        AvatarMotion out;
        out.active=true;
        const auto rig=rigAxes(base,frame.turn);
        out.head=compose(rig,frame.head.axes);
        out.waistRight=rigAxes(rig,yaw).x;
        out.offset=rig.world(frame.head.offset);
        out.hands=fingers;
        for (auto& hand:out.hands) if (hand.valid) {
            hand.wrist=rig.world(hand.wrist-frame.head.offset);
            hand.axes=compose(rig,hand.axes);
        }
        return out;
    }
};

inline Vec elbowFor(Vec shoulder,Vec& wrist,Vec outside,Vec up,Vec front) {
    // The flexion plane points out and back for dropped arms, out and
    // down when reaching. Extend the clavicle/arm chain a little for
    // different real arm spans, limiting implausible tracking samples.
    Vec delta=wrist-shoulder;
    double length=delta.length();
    Vec axis=length<.005 ? front : delta/length;
    double span=std::clamp(length,.085,.745);
    wrist=shoulder+axis*span;
    Vec pole=outside*(.59+.28*dot(axis,up))-up*.88-front*.61;
    Vec bend=pole-axis*dot(axis,pole);
    if (bend.length2()<.016) bend=outside-axis*dot(axis,outside);
    double upper=.300,lower=.261;
    double along=.5*(span+(upper*upper-lower*lower)/span);
    double flex=sqrt(std::max(.0004,upper*upper-along*along));
    return shoulder+axis*along+unit(bend)*flex;
}
} // namespace skybox
