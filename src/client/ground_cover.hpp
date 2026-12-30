#pragma once
#include "world.hpp"

namespace skybox::groundCover {
// Palette shared by the orbital atlas, map and local ground. Basaltic
// lowlands are a cool grey while freshly exposed ejecta are nearly white.
inline Vec lunarTint(const Sample& s) {
    return Vec{179.,177.,172.}+Vec{-90.,-84.,-72.}*s.rock+Vec{49.,50.,52.}*s.wash;
}

// Linear terrain pigments for the lighting pass, paired with the overhead
// canopy colours on the illustrated map. Snow is added after the substrate.
struct Palette {
    Vec floor, canopy;
    double snow;
};
inline constexpr Palette colors[] = {
    {{.824,.697,.525}, {234,211,166}, 0.},   // Coast
    {{.811,.563,.383}, {218,161,113}, 0.},   // Desert
    {{.405,.546,.216}, {166,189,104}, 0.},   // Meadow
    {{.241,.359,.151}, { 67,132, 83}, 0.},   // Forest
    {{.486,.594,.235}, {125,180,107}, 0.},   // Island
    {{.385,.397,.345}, {138,147,144}, .11},  // Alpine scree
    {{.848,.687,.476}, {247,207,136}, 0.},   // Dunes
    {{.328,.356,.402}, {112,128,154}, 1.},   // Snow
    {{.196,.335,.140}, { 62,138, 97}, 0.},   // Jungle
    {{.484,.356,.189}, {177,144,105}, .08},  // Tundra, russet heath
    {{.222,.289,.157}, { 68,111, 99}, .03},  // Taiga, moss and needles
    {{.631,.548,.424}, {197,177,148}, .01},  // Cold desert, windblown loess
    {{.565,.528,.277}, {189,184,117}, 0.},   // Steppe, curing grass
    {{.502,.434,.209}, {162,162, 94}, 0.},   // Mediterranean, scrub
    {{.694,.472,.161}, {215,169, 75}, 0.},   // Savanna, ferric soil
    {{.151,.265,.104}, { 36,105, 72}, 0.},   // Rainforest, shaded litter
    {{.272,.241,.148}, { 58,137,124}, 0.},   // Mangrove, tidal mud
    {{.251,.423,.215}, { 87,155,123}, 0.},   // Cloud forest, moss
    {{.413,.517,.602}, {161,198,213}, 1.}    // Polar ice
};
static_assert(std::size(colors) == size_t(Habitat::Count));

struct Surface {
    Vec color{};
    double snow=0.;
};
template<bool atlas = false>
inline Surface surfaceAt(const Sample& s) {
    Surface result;
    visitHabitats(s,[&](Habitat habitat,double weight) {
        const auto& paint=colors[size_t(habitat)];
        result.color=result.color+(atlas ? paint.canopy : paint.floor)*weight;
        result.snow+=weight*paint.snow;
    });
    // Retain small snowbanks in cold wet hollows, but keep the dry
    // continental interior exposed. Avoid painting the seabed white.
    const double frost=(1.-smooth(.10,.29,s.heat))*smooth(.26,.58,s.moisture);
    result.snow=mix(result.snow,1.,.24*frost)*smooth(-.18,.42,s.height);
    return result;
}
inline double snow(const Sample& s) {
    if (s.latitude>=0.) return surfaceAt(s).snow;
    const double meltLine=42.+169.*s.heat;
    return (1.-smooth(.302,.414,s.heat))*smooth(meltLine-13.,meltLine+28.,s.height);
}
} // namespace skybox::groundCover
