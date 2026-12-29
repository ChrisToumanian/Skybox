#pragma once
#include "doors.hpp"

namespace skybox {
inline bool glazing(int slot) {
    if (!architecture(slot)) return false;
    const auto& name=assets[slot].name;
    return name=="Clear Glass Pane" || name=="Arched Window" ||
           name=="Trefoil Window" || name=="Pediment Window";
}

// Ctrl-place in a single plain wall. The server commits the frame and
// its surrounding pieces in the same save. Nothing depends on CSG at run
// time, and the remaining wall pieces are ordinary editable materials.
inline bool wallOpening(const Block& wall,Hit& hit,Blocks* pieces=nullptr) {
    const auto material=wall.finish/2;
    const auto& item=hit.preview;
    if (!building(material) || structural(material) || !wall.id || aFrameCabin(item.finish/2) ||
        (!door(item.finish/2) && !glazing(item.finish/2))) return false;
    const Vec n=wall.axes.local(hit.normal);
    if (std::abs(n.y)>.001 || dot(unit(wall.center),wall.axes.y)<.96) return false;
    const bool alongX=std::abs(n.z)>.999;
    const Vec half=wall.halfExtents();
    const double w=alongX ? half.x : half.z;
    const double depth=alongX ? half.z : half.x;
    if (depth>.6) return false;
    const Vec point=wall.axes.local(hit.point-wall.center);
    const Vec h=item.halfExtents();
    if (w<h.x || half.y<h.y) return false;
    const double x=std::clamp(alongX ? point.x : point.z,h.x-w,w-h.x);
    const double y=door(item.finish/2) ? h.y-half.y : std::clamp(point.y,h.y-half.y,half.y-h.y);
    const Vec across=alongX ? wall.axes.x : wall.axes.z;
    auto part=[&](double x0,double x1,double y0,double y1) {
        if (x1-x0<1.e-6 || y1-y0<1.e-6) return true;
        Block b=wall;
        b.center=b.center+across*((x0+x1)*.5)+wall.axes.y*((y0+y1)*.5);
        b.stretch.y=(y1-y0)/b.size;
        (alongX ? b.stretch.x : b.stretch.z)=(x1-x0)/b.size;
        if (!validStretch(b.stretch)) return false;
        if (pieces) pieces->push_back(b);
        return true;
    };
    if (!part(-w,x-h.x,-half.y,half.y) || !part(x+h.x,w,-half.y,half.y) ||
        !part(x-h.x,x+h.x,-half.y,y-h.y) || !part(x-h.x,x+h.x,y+h.y,half.y)) return false;
    hit.preview.axes=orient(wall.axes.y,cross(wall.axes.y,hit.normal));
    double offset=door(item.finish/2) ? std::max(0.,depth-h.z) : 0.;
    hit.preview.center=wall.center+across*x+wall.axes.y*y+hit.normal*offset;
    return true;
}
} // namespace skybox
