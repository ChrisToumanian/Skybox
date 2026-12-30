#pragma once
#include "world.hpp"
#include <future>
#include <memory>
#include <unordered_set>

namespace skybox {
struct Float3 {
    float x, y, z;
    Float3(double a = 0, double b = 0, double c = 0) : x(float(a)), y(float(b)), z(float(c)) {}
    Float3(Vec v) : Float3(v.x, v.y, v.z) {}
    operator Vec() const { return {x, y, z}; }
};
struct Vertex {
    Float3 pos, normal, material, uv;
    uint32_t paint = 0;
};
struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    void triangle(Vec a, Vec b, Vec c, Vec material);
};
// All GPU coordinates live in a nearby tangent frame, keeping depth and
// procedural texturing stable even on very large planets.
struct Chart {
    Frame axes;
    Vec origin;
    Vec toLocal(Vec point) const { return axes.local(point - origin); }
    Vec toWorld(Vec point) const { return origin + axes.world(point); }
};
// One unit strip per instance. Store the two endpoint materials and all
// four packed normals so a grass tuft retains its rounded lighting.
struct PlantCard {
    Float3 base, width, rise, bottom, top, uv;
    uint32_t paint;
    std::array<uint32_t,4> normals;
};
struct PlantRange {
    uint64_t id;
    uint32_t first, count;
};
// A contiguous run of complete plants. Terrain between runs is always drawn.
struct PlantPatch {
    uint32_t first=0, count=0;
    Float3 lo{1.e20,1.e20,1.e20}, hi{-1.e20,-1.e20,-1.e20};
};
template<class Visible, class Draw>
void landscapeRanges(const std::vector<PlantPatch>& patches, uint32_t total, Visible visible, Draw draw) {
    // Split only at culled patches. Adjacent visible patches and all the
    // non-plant indices in between can share a single draw.
    uint32_t first=0;
    for (const auto& patch : patches) if (!visible(patch)) {
        if (first<patch.first) draw(first,patch.first-first);
        first=patch.first+patch.count;
    }
    if (first<total) draw(first,total-first);
}
// A small water map in the same local frame as the terrain. Snapping to
// the sample spacing keeps overlapping texels fixed as the player moves.
struct RiverMask {
    static constexpr int size = 64, spacing = 4;
    std::array<uint8_t,size*size> values{}, shelf{};
    Vec region{}; // centre x, z and reciprocal width
    void build(const Planet&, const Chart&, Vec center);
};
// Stable sites where moist air can rise over an exposed ridge.
struct RidgeSite {
    Vec peak;
    double lift,moisture,variation;
};
// One stream per moving view. The worker owns it for the duration of a
// build. Independent probes can still request a complete reference mesh.
struct LandscapeStream;
std::shared_ptr<LandscapeStream> makeLandscapeStream();
struct Landscape {
    Chart chart;
    Vec center;
    Mesh terrain;
    std::vector<PlantRange> plants;
    RiverMask rivers{};
    std::optional<Mesh> basinDetail;
    std::shared_ptr<const TerrainLayer> basinEdits;
    std::vector<RidgeSite> ridges;
    std::vector<PlantPatch> plantPatches;
    std::vector<PlantCard> cards;
    std::vector<PlantPatch> cardPatches;
    size_t samplesBuilt=0, samplesReused=0;
};
using ClearedPlants = std::unordered_set<uint64_t>;
constexpr size_t maxClearedPlants = 65536;
inline constexpr double treeRange = 328.;
inline constexpr double woodlandReach = 1250., alpineReach = 3520.;
// Copy only the placed cabin's foundation transform into the worker. Opening
// a door or repainting the building doesn't change the plants underneath it.
struct CabinFootprint {
    Vec base, half;
    Frame axes;
    bool operator==(const CabinFootprint& b) const {
        return (base-b.base).length2()<1.e-12 && (half-b.half).length2()<1.e-12 &&
               (axes.x-b.axes.x).length2()<1.e-14 && (axes.z-b.axes.z).length2()<1.e-14;
    }
    bool covers(Vec point) const {
        const Vec p=axes.local(point-base);
        // Include companion shoots up to .47 m from their parent tuft.
        // The final metre contains only the narrow entry steps.
        constexpr double margin=.48;
        if (p.y < -1.8 || p.y > 2. || std::abs(p.z)>half.z+margin) return false;
        const double width=p.z>half.z*5./6.+margin ? .285*half.x : half.x;
        return std::abs(p.x)<=width+margin;
    }
};
// Local detail preferences never enter the planet, its seeds or its saves.
struct VegetationSettings {
    static constexpr int maximum=500;
    int groundDensity=250, treeVisibility=250;
    std::vector<CabinFootprint> cabins{};
    double treeScale() const { return .01*std::clamp(treeVisibility,0,maximum); }
    bool sheltered(Vec point) const {
        for (const auto& cabin : cabins) if (cabin.covers(point)) return true;
        return false;
    }
};
struct WildHit {
    uint64_t id = 0;
    Vec point{};
};
WildHit wildPlant(const Planet&, const Chart&, Vec eye, Vec origin, Vec ray, double limit,
                  const ClearedPlants&, uint64_t requested = 0, VegetationSettings settings = {});
// World-space foot contact in a nearby natural tree, or id == 0.
WildHit treePerch(const Planet&, Vec ground, const ClearedPlants&, Vec* rootDirection=nullptr);
Landscape buildLandscape(Planet planet, Chart chart, Vec center, const ClearedPlants& cleared = {},
                         VegetationSettings settings = {}, LandscapeStream* stream = nullptr);
bool basinMeshActive(const Planet&, const Chart&);
Mesh basinMesh(const Planet&, const Chart&);
void addBlock(Mesh&, const Chart&, const Block&, bool ghost = false);
} // namespace skybox
