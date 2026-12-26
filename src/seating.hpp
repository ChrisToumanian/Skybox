#pragma once
#include "world.hpp"

namespace skybox {
// Older decor packs identify their models by name rather than slot number.
// Contact in the baked mesh's local frame: cushion height above the base,
// forward position (+Z, clear of the backrest), and usable half-span in X.
// Fixed chairs stay centred. A long seat follows the position of the sitter.
struct Cushion {
    const char* name;
    double height, forward, span;
};
inline const Cushion* cushion(int slot) {
    if (slot<=litTable || slot>=materialCount || assets[slot].kind!=21) return nullptr;
    static constexpr Cushion shapes[] = {
        {"Adirondack Chair", .486, .143, 0.},
        {"Bentwood Chair",   .489, .045, 0.},
        {"Cane Bar Stool",   .853, .049, 0.},
        {"Lagoon Chaise",    .449, .794, 0.},
        {"Linen Sofa",       .546, .286, .99},
        {"Oasis Divan",      .499, .249, .69}
    };
    for (const auto& shape:shapes)
        if (assets[slot].name==shape.name) return &shape;
    return nullptr;
}
inline bool seating(int slot) { return bench(slot) || cushion(slot); }
inline constexpr double seatReach=2.65;

inline int vehicleSeats(int slot) {
    if (canoe(slot)) return 3;
    if (automobile(slot)) return openCar(slot) ? 2 : 4;
    return 0;
}

// Contact on the cushion, relative to the hull centre in local metres.
// +Z is the bow, +X the driver's left. Keep the first canoe rider on
// the middle thwart for compatibility with single-paddler saves.
inline Vec seatOffset(const Block& hull, int seat) {
    const int slot=hull.finish/2;
    if (seat<0 || seat>=vehicleSeats(slot)) return {};
    if (canoe(slot))
        return Vec{0,.0083,seat==0 ? 0. : seat==1 ? .94 : -1.18}*hull.size;
    const double side=seat%2 ? -1. : 1.;
    if (openCar(slot)) return Vec{side*.4,-.14,-.05}*hull.size;
    const bool rear=seat>=2;
    const bool suv=assets[slot].color==0x20232B;
    const double height=suv ? .744 : rear ? .697 : .615;
    const double along=suv ? (rear ? -.85 : .15) : (rear ? -.785 : .16);
    return Vec{side*(suv ? .421 : .393),height-assets[slot].half.y,along}*hull.size;
}
} // namespace skybox
