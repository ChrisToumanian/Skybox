#pragma once
#include "mesh.hpp"
namespace skybox::plants {
// The first eight materials and Spray use cutouts from the shared atlas.
enum Species {
    Spruce = 10,
    Fir,
    Frond,
    Meadow,
    Brush,
    Fern,
    Oats,
    Sedge,
    Blade,
    Kelp,
    Bark,
    PalmTrunk,
    Bloom,
    Pad,
    SedgeBlade,
    Crown,
    Spray,
    SmoothBark,
    AspenBark,
    JoshuaBark
};
void leaf(Mesh&, Species kind, Vec pigment, Vec root, Vec tip, Vec side, Vec arc, double flex,
          int steps = 1, double fold = 0, double rootFlex = 0);
void joshua(Mesh&, Vec base, double height, uint32_t seed, double distance);
enum class TreeForm {
    Aspen, Coastal, Oak, Joshua, Coconut, Conifer,
    Mesquite, UmbrellaThorn, Pandanus, FanPalm, WeepingCedar, ScotsPine, Larch,
    Birch, Cottonwood, RedMaple, Empty
};
TreeForm chooseTree(const Sample&, double patch, double grove, double sizeRoll, uint32_t seed);
void growTree(Mesh&, Vec base, double height, uint32_t seed, double distance, TreeForm, double season);
void treeCards(Mesh&, Vec base, double height, uint32_t seed, TreeForm, double season, int card);
void settleSnow(Mesh&, size_t first, double amount);
void broadleaf(Mesh&, Vec base, double height, uint32_t seed, double distance, TreeForm form,
               double autumn);
// A pack selects a native generator. Nothing in the payload is executable.
bool specimen(Mesh&, const std::string& species, double height, double distance);
constexpr int textureSize = 1024;
const std::vector<uint8_t>& foliageAtlas();
// The GPU texture stacks pack masks below the native atlas. Each of 16
// columns has 64-pixel cells with a 16-pixel gutter around a 32-pixel mask.
inline bool hasCard(const FoliageRule& rule) {
    return rule.layer>=0 && rule.layer<192 && rule.silhouette.size()==256;
}
std::vector<uint8_t> packAtlas(const std::vector<FoliageRule>& rules);
void tree(Mesh&, Vec base, double height, uint32_t seed, double distance, bool palm);
void shrub(Mesh&, Vec base, double radius, uint32_t seed, double distance, double moisture, int variant = -1);
enum class GroundKind {
    Original, BarrelCactus, Ocotillo, Gentian, Paintbrush, Lupine, BlackEyedSusan,
    LilyOfTheValley, RedTrillium, Heliconia, SpiderLily
};
GroundKind groundKind(const Sample& site, uint32_t seed, double patch);
bool groundPlant(Mesh&, Vec base, double size, uint32_t seed, double distance,
                 const Sample& site, double patch);
void grass(Mesh&, Vec base, double height, uint32_t seed, double distance, double patch, double moisture,
           bool sea, int variant = -1, int card = -1);
} // namespace skybox::plants
