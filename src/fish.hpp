#pragma once
#include "world.hpp"

namespace skybox::aquatic {
// Stable built-in model IDs shared with objects.py. Length includes the
// tail and sets collision clearance as well as the projected LOD scale.
constexpr int first=13;
struct Model { const char* name; double length; };
inline constexpr Model models[]={
    {"sardine",.21}, {"anchovy",.145}, {"mackerel",.38}, {"snapper",.32},
    {"butterflyfish",.17}, {"tang",.23}, {"grouper",.94}, {"barracuda",1.22},
    {"mahi",.97}, {"ray",1.5}
};
inline constexpr int count=int(std::size(models));
inline constexpr int firstLand=first+count;
inline constexpr int modelCount=firstLand+10;
inline bool bird(int kind) { return kind>=9 && kind<first; }
inline bool landMammal(int kind) { return kind>=firstLand && kind<modelCount; }
inline bool fish(int kind) { return kind>=first && kind<first+count; }
inline int habitat(const Sample& water) {
    // The land classifier treats every warm submerged location as coast.
    // Distinguish cold water, temperate shelves and the two tropical zones.
    if (water.heat<.33) return 1<<5;
    if (water.heat>.68) return water.moisture>.58 ? 1<<8 : 1<<4;
    return 1;
}
// One quadratic segment travels over the wire per turn. Test exactly the
// same path on the host that the renderer samples between simulation ticks.
inline Vec position(Vec from,Vec to,Vec bend,double t) {
    return from+(to-from)*t+bend*(2.*t*(1.-t));
}
inline Vec tangent(Vec from,Vec to,Vec bend,double t) {
    return to-from+bend*(2.-4.*t);
}
} // namespace skybox::aquatic
