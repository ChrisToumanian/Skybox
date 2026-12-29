#pragma once
#include "doors.hpp"

namespace skybox {
// Collision counterpart of tools/aframe.py. Measurements here are in the
// asset's local metres from grade, with +Z facing the front steps. Only
// the parent block is saved. Its two moving leaves use the normal door path.
template<class Predicate>
bool cabinShell(const Block& b,const Doorway& d,const Predicate& test) {
    const Vec h=d.half, scale{h.x/4.,h.y/4.2,h.z/6.};
    auto box=[&](double x0,double x1,double y0,double y1,double z0,double z1) {
        const Vec lo{x0*scale.x,y0*scale.y-h.y,z0*scale.z};
        const Vec hi{x1*scale.x,y1*scale.y-h.y,z1*scale.z};
        return test(Block{b.id,b.center+b.axes.world((lo+hi)*.5),b.axes,1.,0,0,hi-lo});
    };
    constexpr double floor=.60, loft=3.68, balcony=loft-.18, peak=8.40;
    constexpr double left=-1.22, right=-.12, bottom=.30, landing=-4.20;
    if (box(-4.,4.,0.,floor,-6.,5.) ||
        box(-2.16,2.16,balcony,loft,-5.68,landing) ||
        box(-2.16,2.16,balcony,loft,bottom,3.) ||
        box(-2.16,left,balcony,loft,landing,bottom) ||
        box(right,2.16,balcony,loft,landing,bottom)) return true;

    // Build the pitched slabs in stretched space so the inside and outside
    // of both slopes remain aligned when the roof pitch changes.
    const Vec ridge=b.center+b.axes.y*h.y-b.axes.z*(1.4*scale.z);
    const double rise=(peak-floor)*scale.y, length=std::hypot(h.x,rise);
    const double c=h.x/length, s=rise/length, thickness=.28*s*scale.x;
    for (double side:{-1.,1.}) {
        const Frame axes{b.axes.x*c-b.axes.y*(s*side),b.axes.x*(s*side)+b.axes.y*c,b.axes.z};
        const Vec center=ridge+axes.x*(side*length*.5)-axes.y*(thickness*.5);
        if (test(Block{b.id,center,axes,1.,0,0,{length,thickness,9.2*scale.z}})) return true;
    }

    // Taper the end walls with overlapping bands. Each band terminates
    // inside a roof slab so the glass is sealed right up to the rafters.
    auto gable=[&](double low,double high,double z,double gap=0.) {
        for (double y=low;y<high;) {
            double top=std::min(y+.44,high);
            double span=4.*(peak-top)/(peak-floor);
            if (gap==0. ? box(-span,span,y,top,z-.08,z+.08) :
                (box(-span,-gap,y,top,z-.08,z+.08) || box(gap,span,y,top,z-.08,z+.08))) return true;
            y=top;
        }
        return false;
    };
    const double edge=d.width*.5/scale.x, sill=d.sill/scale.y, head=sill+d.height/scale.y;
    if (gable(floor,7.83,-5.76) ||
        box(-edge,edge,floor,sill,2.84,3.) ||
        gable(floor,head,2.92,edge) || gable(head,balcony,2.92) ||
        gable(loft,5.92,1.90,.90) || gable(5.92,7.83,1.90)) return true;

    // Guardrails leave the front gate and the upper stair landing open.
    if (box(-3.98,-3.90,floor,1.52,3.,5.) || box(3.90,3.98,floor,1.52,3.,5.) ||
        box(-3.98,-1.10,floor,1.52,4.92,5.) || box(1.10,3.98,floor,1.52,4.92,5.) ||
        box(-2.,2.,loft,4.60,2.92,3.) ||
        box(left-.04,left+.04,loft,4.60,landing,bottom) ||
        box(right-.04,right+.04,loft,4.60,landing,bottom) ||
        box(left,right,loft,4.60,bottom-.04,bottom+.04)) return true;
    for (int i=0;i<3;++i) {
        double z=6.-i/3., y=.15*(i+1);
        if (box(-1.10,1.10,0.,y,z-1./3.,z) ||
            box(-1.14,-1.06,y,y+.92,z-1./3.,z) || box(1.06,1.14,y,y+.92,z-1./3.,z)) return true;
    }
    for (int i=0;i<15;++i) {
        double z=bottom-.30*i, y=floor+(loft-floor)*(i+1)/16.;
        if (box(left,right,y-.10,y,z-.30,z) ||
            box(right-.04,right+.04,y,y+.92,z-.30,z)) return true;
    }
    return false;
}
} // namespace skybox
