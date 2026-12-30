#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>
#include <optional>
#include <string>

namespace skybox {
struct Vec {
    double x = 0, y = 0, z = 0;
    Vec operator+(Vec b) const { return {x + b.x, y + b.y, z + b.z}; }
    Vec operator-(Vec b) const { return {x - b.x, y - b.y, z - b.z}; }
    Vec operator*(double k) const { return {x * k, y * k, z * k}; }
    Vec operator/(double k) const { return *this * (1 / k); }
    double length2() const { return x * x + y * y + z * z; }
    double length() const { return std::sqrt(length2()); }
};
inline Vec cross(Vec a, Vec b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline double dot(Vec a, Vec b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
inline Vec unit(Vec a) {
    return a / std::max(1.e-12, a.length());
}
inline double mix(double a, double b, double t) {
    return a + (b - a) * t;
}
inline double smooth(double a, double b, double x) {
    double t = std::clamp((x - a) / (b - a), 0., 1.);
    return t * t * (3 - 2 * t);
}
struct Frame {
    Vec x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1};
    Vec local(Vec v) const { return {dot(v, x), dot(v, y), dot(v, z)}; }
    Vec world(Vec v) const { return x * v.x + y * v.y + z * v.z; }
    Vec forward(double yaw, double pitch = 0) const {
        return world({sin(yaw) * cos(pitch), sin(pitch), -cos(yaw) * cos(pitch)});
    }
};
Frame orient(Vec up, Vec east);
Frame northFrame(Vec up);
constexpr double turnStep = 3.141592653589793 / 12.;
inline double heading(Vec x, Vec up) {
    auto compass = northFrame(up);
    return atan2(dot(x,compass.z),dot(x,compass.x));
}
struct FoliageRule {
    int species, biomes;
    double spawnrate, size;
    unsigned color;
    int card;
    // Pack-provided 32 x 32 opacity, MSB at the left edge of each row.
    // Layer indices are local to a growth snapshot, never saved in a world.
    std::string silhouette;
    int layer=-1;
    bool assignLayer(size_t index) {
        if (silhouette=="-") silhouette.clear();
        if (silhouette.empty()) return true;
        if (silhouette.size()!=256 || silhouette.find_first_not_of("0123456789abcdefABCDEF")!=std::string::npos)
            return false;
        layer=int(index);
        return true;
    }
};
enum class TerrainTool { Raise, Lower, Flatten, Clear };
inline constexpr double minBrushRadius = 2., minClearRadius = 3., maxBrushRadius = 24.;
inline constexpr bool validTerrainBrush(TerrainTool tool, double radius) {
    return tool >= TerrainTool::Raise && tool <= TerrainTool::Clear &&
           radius >= (tool == TerrainTool::Clear ? minClearRadius : minBrushRadius) &&
           radius <= maxBrushRadius;
}
inline constexpr size_t maxTerrainEdits = 65536;
struct TerrainEdit {
    TerrainTool tool = TerrainTool::Raise;
    Vec center; // World-space contact. Only its direction sets the footprint.
    double radius = 8., level = 0.; // Metres. Flatten uses altitude above sea level.
};
struct TerrainLayer;
constexpr int minPlanetRadius = 500, defaultPlanetRadius = 45000;
constexpr double maxPlanetRadius = 6378137.; // WGS 84 equatorial radius, metres
constexpr int maxNewRadius = 637813; // Legacy Earth-size saves remain readable.
constexpr double maxObjectDistance = maxPlanetRadius + 16000.;
struct Planet {
    uint32_t seed = 3081991;
    double radius = defaultPlanetRadius;
    double walk = 4.4, sprint = 6.4;
    bool ocean = true;
    double dayMinutes = 45, hour = 6.55;
    int weather = 0;
    bool avatars = true, continents = true;
    Vec tile{1, 1, 1};
    std::vector<FoliageRule> foliageRules;
    std::shared_ptr<const TerrainLayer> terrain;
    bool climate = false; // New worlds opt in. Older saves retain their exact height function.
    bool basin = false; // New relief generation on climate worlds. Resolved per save.
    bool regional = false; // Preserve the local basins of older -basin saves and the offline study.
    bool earlyRelief = false; // First global relief preview, before rolling lowlands.
    bool study = false; // Offline reference composition only. Never loaded from a save.
    bool weathered = false; // Fracturing and solid outcrops on new relief worlds only.

    bool legacyRanges = false; // First Earth preview. Keep positions on their original ground.

    bool oldGroupedRanges = false; // Ranges 2, before basin walls and foothills.
    int bodyIndex=0;
    bool allBiomes=true, lunar=false;
    double homeRadius=0.;
    uint32_t systemSeed=0;
    int biomeMask=0;
    bool basinRanges() const { return groupedRanges() && !oldGroupedRanges; }

    bool largeWorld() const { return radius > 500000.; }
    bool groupedRanges() const {
        return largeWorld() && weathered && climate && basin && !regional && !earlyRelief && !legacyRanges;
    }
    double altitudeLimit() const { return largeWorld() ? 14000. : 500.; }
    double cameraFar() const { return largeWorld() ? 125000. : 6500.; }
    double flightLimit() const { return largeWorld() ? 12000. : 440.; }
};
// Existing copies (including landscape workers) retain the previous surface.
bool applyTerrain(Planet&, const TerrainEdit&);
// Test a generated root on the reference sphere, independent of soil height.
bool sceneryCleared(const Planet&, Vec unitDirection);
// Mask-only edits leave the raw terrain sample cache valid.
bool sameElevation(const std::shared_ptr<const TerrainLayer>&,const std::shared_ptr<const TerrainLayer>&);
inline double lunarRelief(const Planet& p) {
    return std::clamp(p.radius*.047,23.,220.);
}
inline double hourAt(const Planet& p, double seconds) {
    return std::fmod(p.hour + (p.dayMinutes > 0 ? seconds * .4 / p.dayMinutes : 0.), 24.);
}
struct Sample {
    double height, wash, rock;
    double heat = 0, moisture = 0, river = 0, dune = 0;
    double latitude = -1; // Absolute sine of latitude. Negative on classic maps.
    double maritime = 0; // Coastal exposure, independent of local elevation.
    // Physical height stays in metres for collision, coastlines and water.
    // Only the vegetation/snow bands use an equivalent local relief height.
    bool largeWorld = false;
    int biomeMask=0;
    static double reliefBand(double h) { return h>24. ? 24.+(h-24.)/22. : h; }
    double coverHeight() const { return largeWorld ? reliefBand(height) : height; }
    double canopy() const {
        if (!largeWorld) return 1.;
        const double base=std::min(1.,heat+.000091*std::max(0.,height-100.));
        const double line=650.+3220.*base;
        return 1.-smooth(line-440.,line,height);
    }
};
// Ordinals are stable pack bits. The same ecotones drive the map, ground
// material and wildlife. Placement consumes just the dominant habitat.
enum class Habitat { Coast, Desert, Meadow, Forest, Island, Alpine, Dunes, Snow, Jungle,
    Tundra, Taiga, ColdDesert, Steppe, Mediterranean, Savanna, Rainforest, Mangrove, CloudForest, Polar, Count };
constexpr int habitatCount=int(Habitat::Count);
constexpr int habitatBits=(1<<habitatCount)-1;
inline constexpr const char* habitatNames[]={"Coast","Desert","Meadow","Forest","Island","Alpine","Dunes","Snow","Jungle",
    "Tundra","Taiga","Cold Desert","Steppe","Mediterranean","Savanna","Rainforest","Mangrove","Cloud Forest","Polar"};
static_assert(std::size(habitatNames)==habitatCount);

inline Habitat classicHabitat(const Sample& s) {
    if (s.dune >= .5) return Habitat::Dunes;
    if (s.heat < .375 && s.height > 42.+169.*s.heat) return Habitat::Snow;
    if (s.heat < .33 || s.height>115.) return Habitat::Alpine;
    if (s.height<3.) return Habitat::Coast;
    if (s.heat>.71 && s.moisture>.32 && s.height<22.) return Habitat::Island;
    if (s.moisture<.31 && s.heat>.40) return Habitat::Desert;
    if (s.heat>.68 && s.moisture>.58) return Habitat::Jungle;
    return s.moisture>.55 ? Habitat::Forest : Habitat::Meadow;
}
template<class Fn> inline void visitHabitats(const Sample& s,Fn output) {
    using H=Habitat;
    auto emit=[&](H biome,double weight) {
        if (s.biomeMask && !(s.biomeMask & (1<<int(biome)))) {
            // Use one consistent substitution per climate, including ecotones.
            int i=(int(biome)*7+3)%habitatCount;
            while (!(s.biomeMask & (1<<i))) i=(i+1)%habitatCount;
            biome=H(i);
        }
        output(biome,weight);
    };
    if (s.latitude<0.) { emit(classicHabitat(s),1.); return; }
    // Hand the remaining fraction of a patch to each successive layer.
    // Narrow coastal and mountain habitats sit on top of regional belts.
    const double t=s.heat, h=s.coverHeight(), m=s.moisture;
    double left=1.;
    auto cover=[&](H id,double amount) {
        if (amount>0.) { emit(id,left*amount); left*=1.-amount; }
        return left<=0.;
    };
    if (cover(H::Dunes,smooth(.33,.67,s.dune))) return;
    const double latitude=s.latitude;
    if (cover(H::Polar,smooth(.90,.97,latitude)*(1.-smooth(.075,.146,t)))) return;
    if (cover(H::Snow,smooth(128.+t*178.,174.+t*178.,h))) return;
    if (cover(H::Alpine,smooth(90.+t*156.,137.+t*156.,h))) return;
    if (cover(H::Tundra,1.-smooth(.162,.222,t))) return;
    if (cover(H::Mangrove,smooth(.70,.80,t)*smooth(.46,.62,m)*
        (1.-smooth(3.1,6.,h))*std::max(s.maritime,s.river))) return;
    if (cover(H::Coast,1.-smooth(1.8,3.9,h))) return;
    if (cover(H::ColdDesert,(1.-smooth(.245,.335,m))*(1.-smooth(.43,.55,t)))) return;
    if (cover(H::Taiga,1.-smooth(.30,.38,t))) return;
    const double steppe=(1.-smooth(.365,.46,m))*(1.-smooth(.51,.67,t));
    if (cover(H::Steppe,steppe)) return;
    if (cover(H::Desert,1.-smooth(.245,.34,m))) return;
    if (cover(H::Mediterranean,smooth(.42,.54,t)*(1.-smooth(.67,.75,t))*
        (1.-smooth(.50,.64,m))*(.24+.76*s.maritime))) return;
    if (cover(H::CloudForest,smooth(.54,.66,t)*smooth(.58,.73,m)*smooth(86.,124.,h))) return;
    if (cover(H::Island,smooth(.68,.77,t)*smooth(.36,.55,m)*(1.-smooth(14.,26.,h))*s.maritime)) return;
    const double tropical=smooth(.63,.745,t);
    if (tropical>0.) {
        const double wet=smooth(.525,.65,m), lush=smooth(.69,.78,m);
        const double share=left*tropical;
        if (wet<1.) emit(H::Savanna,share*(1.-wet));
        if (wet>0. && lush<1.) emit(H::Jungle,share*wet*(1.-lush));
        if (lush>0.) emit(H::Rainforest,share*wet*lush);
        left*=1.-tropical;
    }
    if (left>0. && !cover(H::Forest,smooth(.48,.60,m))) emit(H::Meadow,left);
}
inline Habitat habitatOf(const Sample& s) {
    Habitat strongest=Habitat::Coast;
    double best=-1.;
    visitHabitats(s,[&](Habitat h,double w){ if (w>best) {best=w; strongest=h;} });
    return strongest;
}
inline int biomeMask(const Sample& s) { return 1<<int(habitatOf(s)); }
// Prevailing downwind tangent, shared by the ridges and surface ripples.
inline Vec duneWind(Vec n) {
    Vec east=unit(Vec{-n.z,0,n.x});
    if (east.length2()<.5) return {1,0,0};
    return unit(east+cross(east,n)*(.19*(1.-n.y*n.y)));
}
uint32_t hash32(uint32_t n);
double noise(Vec p, uint32_t seed);
Sample sample(const Planet&, Vec unitDirection);
inline Vec surface(const Planet& p, Vec dir) {
    return dir * (p.radius + sample(p, dir).height);
}

struct CarMotion {
    static constexpr int unsettled = 600;
    static constexpr int righting = 89, recovered = 120;
    int airTicks = 0, tipTicks = 0; // Absolute tick of a side (+) or roof (-) rollover.
    double pitch = 0., roll = 0.; // Radians from the driver's local tangent frame.
};
// The wheel plane loses grip between 38 and 49 degrees, regardless
// of whether the car is facing the slope or traversing it sideways.
inline double wheelSlip(double pitch, double roll) {
    return smooth(.788, .656, cos(pitch)*cos(roll));
}
struct Body {
    Frame axes;
    Vec foot;
    Vec velocity{}; // Radial in air, full 3D while swimming. Zero when standing.
    static constexpr int graceTicks = 6; // 100 ms after walking off support.
    int jumpGrace = 0;
    static constexpr int bufferTicks = 7; // One Space press just before landing.
    int jumpBuffer = 0;
    CarMotion carMotion{};
    // A surface jump starts with the feet still submerged. The first few
    // ticks of the impulse exceed the maximum swimming ascent (3.15 m/s).
    bool swimming(const Planet& p) const {
        return p.ocean && foot.length() < p.radius - 1.12 && dot(velocity, axes.y) <= 3.2;
    }
    bool atSurface(const Planet& p) const {
        return swimming(p) && foot.length() >= p.radius - 1.55;
    }
    Vec eye() const { return foot + axes.y * 1.68; }
};
struct Motion {
    uint32_t seq = 0;
    double yaw = 0, pitch = 0;
    double forward = 0, strafe = 0; // Vehicles accept analog input in [-1,1].
    int sprint = 0, vertical = 0; // Jump impulse or swimming / flight direction.
    bool flying = false; // Supplied by the server, never parsed from a MOVE packet.
    bool waterJump = false; // A new press, independent of holding the ascent key.
};
constexpr double tick = 1. / 60;
inline constexpr uint32_t paints[] = {0,          0xfff8ead3, 0xff41414a, 0xffbc5840, 0xffe4a748,
                                      0xff658855, 0xff2e938f, 0xff5475b1, 0xff947398, 0xffebcea0,
                                      0xffcc955d, 0xffbb663b, 0xff904938, 0xff664332, 0xff373032};
inline constexpr unsigned basicPaints = 9;
inline constexpr const char* woodNames[] = {"Teak", "Maple", "Oak", "Cedar", "Cherry", "Walnut", "Ebony"};
inline constexpr unsigned woodCount = sizeof(woodNames) / sizeof(*woodNames);
inline constexpr unsigned woodPaint(unsigned i) {
    return i ? basicPaints + i - 1 : 0;
}
inline constexpr unsigned woodIndex(unsigned color) {
    return color < basicPaints ? 0 : color - basicPaints + 1;
}
inline constexpr uint32_t woodColor(unsigned i) {
    return i ? paints[woodPaint(i)] : 0xffac7145;
}
static_assert(sizeof(paints) / sizeof(*paints) == basicPaints + woodCount - 1);
inline constexpr int tv = 6, litTable = 7;
// Stable save IDs. The first six types use the original construction tools.
// Slots 6 and 7 retain the original TV and table IDs across upgrades.
inline constexpr int materialCount = 256;
// Event roles correspond to the validated "show" manifest in objects.py.
namespace show {
enum Role { Spot=26, Beam, Strobe, Laser, Uplight, Floor, Neon, Ball, Fog,
            Panel, Screen, Sign, Pad, Bear, Console, Camera };
}
struct Asset {
    int kind = 0; // 0 OBJ, 1 TV, 2 diffuser, 3..12 finishes, 13 bench, 14..16 bridge, 17 lumber, 18 foliage, 19 architecture, 20 canoe, 21 decor, 22 tree, 23 parasol, 24 car, 25 door
    Vec half{.5, .5, .5};
    unsigned color = 0;
    size_t bytes = 0;
    std::string digest, name;
    bool ready = false;
    bool city = false; // Derived locally from the mesh finish IDs after streaming.
};
inline std::array<Asset, materialCount> assets;
inline int eventRole(int slot) {
    return slot>=tv && slot<materialCount && assets[slot].kind>=show::Spot &&
           assets[slot].kind<=show::Camera ? assets[slot].kind : 0;
}
inline bool display(int slot) { return slot == tv || (slot > litTable && assets[slot].kind == 1); }
inline bool diffuser(int slot) { return slot == litTable || (slot > litTable && assets[slot].kind == 2); }
inline bool bench(int slot) { return slot>litTable && slot<materialCount && assets[slot].kind==13; }
inline bool bridge(int slot) {
    return slot>litTable && slot<materialCount && assets[slot].kind>=14 && assets[slot].kind<=16;
}
inline bool lumber(int slot) { return slot>litTable && slot<materialCount && assets[slot].kind==17; }
inline bool foliage(int slot) { return slot>litTable && slot<materialCount && assets[slot].kind==18; }
inline bool architecture(int slot) { return slot>litTable && slot<materialCount && assets[slot].kind==19; }
inline bool door(int slot) { return slot>litTable && slot<materialCount && assets[slot].kind==25; }
inline bool tower(int slot) {
    if (!architecture(slot) || assets[slot].half.y<5.) return false;
    const auto& name=assets[slot].name;
    return name=="Construction Tower" || name=="Bronze Office Tower" || name=="Grand Avenue Hotel" ||
           name=="Terrace Apartments" || name=="Verdigris Spire" || name=="Gilded Mansard Tower" ||
           name=="Brick Loft House" || name=="Glass Plaza Tower" || name=="Courtyard Apartments";
}
inline bool canoe(int slot) { return slot>litTable && slot<materialCount && assets[slot].kind==20; }
inline bool automobile(int slot) { return slot>litTable && slot<materialCount && assets[slot].kind==24; }
inline bool vehicle(int slot) { return canoe(slot) || automobile(slot); }
inline bool openCar(int slot) { return automobile(slot) && assets[slot].color==0x79AA74; }
inline bool structural(int slot) { return bridge(slot) || lumber(slot) || architecture(slot) || door(slot); }
inline bool building(int slot) {
    return slot==0 || slot==1 || slot==2 || slot==5 || door(slot) ||
           (slot>litTable && slot<materialCount && assets[slot].kind>=3 && assets[slot].kind<=19 && !bench(slot) && !foliage(slot) && !canoe(slot));
}
// The factors are continuous. Keep an upper bound for physics and vertex
// precision, including when loading an untrusted server's object snapshot.
inline constexpr double minStretch = .05, maxStretch = 256.;
inline bool validStretch(Vec s) {
    auto valid=[](double v) {return v>=minStretch && v<=maxStretch;};
    return valid(s.x) && valid(s.y) && valid(s.z);
}
// Horizontal radius of the walking cylinder. Hands and gear may brush past props.
inline constexpr double bodyWidth = .22;
struct Block {
    uint32_t id = 0;
    Vec center;
    Frame axes;
    double size = 1;
    int finish = 0;
    unsigned paint = 0;
    Vec stretch{1,1,1};
    bool loftOpen = false; // Independent balcony pair on a two-level cabin.
    bool stretched() const { return (stretch-Vec{1,1,1}).length2()>1.e-14; }
    bool furniture() const { return display(finish / 2) || diffuser(finish / 2); }
    bool prop() const { return !building(finish / 2); }
    Vec halfExtents() const {
        if (structural(finish/2)) {
            Vec full=assets[finish/2].half;
            return Vec{full.x*stretch.x,full.y*stretch.y,full.z*stretch.z}*size;
        }
        if (!prop()) return stretch*(.5*size);
        if (finish / 2 > litTable)
            return assets[finish / 2].half * size;
        switch (finish / 2) {
        case 3:
            return Vec{.216, .5, .216} * size;
        case 4:
            return Vec{.34, .5, .34} * size;
        case tv:
            return Vec{.43, .3233, .3732} * size;
        case litTable:
            return Vec{.4301, .4162, .3977} * size;
        default:
            return Vec{.5, .5, .5} * size;
        }
    }
    // Crowns and fabric overhang the solid base. Selection still uses the full silhouette.
    Vec collisionHalf() const {
        Vec r=halfExtents();
        if (finish/2>litTable) {
            int kind=assets[finish/2].kind;
            if (kind==22 || kind==23) {
                double radius=(kind==22 ? 1.03 : .19)*size;
                r.x=std::min(r.x,radius);
                r.z=std::min(r.z,radius);
            }
        }
        return r;
    }
    double support(Vec n) const {
        Vec r = halfExtents();
        return r.x * fabs(dot(n, axes.x)) + r.y * fabs(dot(n, axes.y)) + r.z * fabs(dot(n, axes.z));
    }
    // Measure to the oriented box. A long beam can have an accessible end
    // while its center is distant, or pass well outside reach edge-on.
    Vec closestPoint(Vec point) const {
        Vec v = axes.local(point - center), h = halfExtents();
        return center + axes.world({std::clamp(v.x, -h.x, h.x), std::clamp(v.y, -h.y, h.y),
                                    std::clamp(v.z, -h.z, h.z)});
    }
    bool withinReach(Vec eye, double reach) const {
        return (closestPoint(eye) - eye).length2() <= reach * reach + 1.e-8;
    }
    bool overlaps(Vec feet, double width = bodyWidth) const;
};
using Blocks = std::vector<Block>;
constexpr double canoeFreeboard = .12;
// Water height at the tyre contact plane. Use factory type and scale,
// not paint, so a respray never changes the intake height.
inline double immersion(const Planet& p,const Block& car) {
    if (!p.ocean || !automobile(car.finish/2)) return 0.;
    return std::max(0.,p.radius+car.halfExtents().y-car.center.length());
}
inline double wadingLimit(const Block& car) {
    const int slot=car.finish/2;
    return (openCar(slot) || assets[slot].color==0x20232B ? 1. : .80)*car.size;
}
inline bool flooded(const Planet& p,const Block& car) {
    return immersion(p,car)>=wadingLimit(car);
}
// Reach the nearest surface without having to stand against a door.
constexpr double vehicleReach = 8.5;
constexpr double actionReach = 4.25;
// Both building operations use 500 feet. Play interactions stay local.
constexpr double editReach = 500. * .3048;
constexpr double placementReach = editReach;
inline Block* hull(Blocks& blocks, uint32_t id) {
    for (auto& b : blocks)
        if (b.id == id && vehicle(b.finish/2)) return &b;
    return nullptr;
}
bool afloat(const Planet&, const Block&, const Blocks&);
bool boardable(const Planet&, const Block&, const Blocks&);
Frame chassis(const Body&);
CarMotion carMotionFor(const Frame& tangent, const Frame& car);
bool requestCarRighting(CarMotion&);
// On failure the pose is unchanged. The host can retry near the takeoff.
bool parkVehicle(Block&, const Planet&, const Blocks&);
// Signed distances to the road in the wheel frame, in unscaled model metres.
std::array<double,4> tyreSupport(const Planet&,const Block&,const Blocks&,double track,
                                 double rearZ,double frontZ);
void paddle(Body&, Block&, const Motion&, const Planet&, const Blocks&);
void drive(Body&, Block&, const Motion&, const Planet&, const Blocks&);
void land(Body&, const Block&, const Planet&, const Blocks&, int seat=0);
struct BenchSeat {
    uint32_t id=0;
    Vec offset,front,up;
};
BenchSeat nearbySeat(Vec foot,const Blocks& blocks,uint32_t requested=0);
// Three bits per garment, from hat (least significant) through backpack.
// A zero index selects that garment's original finish.
inline constexpr uint32_t wardrobeMask = (1u << (7 * 3)) - 1;
// Render-only tracking. World-space axes, metres relative to the eyes.
// Index 0 is always the anatomical right hand, regardless of input mappings.
struct HandMotion {
    bool valid=false;
    Vec wrist;
    Frame axes; // X across the knuckles' normal, Y toward wrist, -Z toward thumb
    std::array<double,5> curl{};
    double spread=0;
};
struct AvatarMotion {
    bool active=false;
    Frame head;
    Vec offset, waistRight;
    std::array<HandMotion,2> hands;
};
// Index zero preserves the original explorer for existing profiles and peers.
inline constexpr Vec skinPalette[8] = {
    {.936,.696,.542},{.998,.825,.716},{.865,.596,.424},{.772,.532,.354},
    {.671,.417,.273},{.556,.324,.215},{.433,.252,.179},{.318,.191,.153}
};
inline constexpr Vec hairPalette[8] = {
    {.272,.147,.109},{.108,.086,.098},{.405,.244,.165},{.626,.262,.132},
    {.772,.552,.314},{.914,.796,.551},{.423,.401,.405},{.828,.822,.804}
};
struct Appearance {
    int bodyType=2, skinTone=0, hairColor=0;
    bool valid() const {
        return (bodyType==1 || bodyType==2) && skinTone>=0 && skinTone<8 && hairColor>=0 && hairColor<8;
    }
    unsigned code() const { return unsigned((bodyType==1) | (skinTone<<1) | (hairColor<<4)); }
};
struct Visitor {
    Appearance look;
    AvatarMotion tracking;
    bool ownEyes=false;
    Vec eyeAnchor{};
    int dance = 0;
    double danceBeat = 0.;
    uint32_t id = 0;
    Vec foot, forward;
    double stride = 0;
    std::string name;
    int outfit = 126;
    uint32_t wardrobe = 0;
    double movement = 1;
    // Client-side pose hints. They do not affect collisions or the network pose.
    Vec groundNormal{};
    double sprint=0, air=0, lift=0, strafe=0, advance=1;
    double clock=0, drawLight=0;
    bool lightOn=false;
    int posture=0; // 1 seated, 2 asleep, 3 kneeling
    uint32_t seatId=0;
    int vehicleSeat=0;
    double vehicleScale=0.;
    bool bench=false;
    bool driving=false, enclosed=false;
    Vec seat{},seatFront{},seatUp{};
    void sitOn(const BenchSeat& target) {
        bench=target.id!=0;
        seat=target.offset;
        seatFront=target.front;
        seatUp=target.up;
    }
    double restAmount=0.;
    // Local animation hints. Depth is measured down from the surface to
    // the physical foot, pitch is positive climbing, stroke in radians.
    double swim=0., waterDepth=0., swimPitch=0., stroke=0.;
    void restToward(int requested,double dt) {
        if (!posture) posture=requested;
        if (!posture) return;
        bool settle=requested==posture;
        double duration=(posture==2 ? 1.24 : .83)*(settle ? 1. : .74);
        restAmount=std::clamp(restAmount+(settle ? dt : -dt)/duration,0.,1.);
        if (!settle && restAmount==0.) posture=requested;
    }
    double eyeDrop() const {
        if (posture==2) return .77*smooth(0.,.56,restAmount)+.63*smooth(.48,1.,restAmount);
        if (posture==1 && bench) return (.804-dot(seat,seatUp))*smooth(0.,1.,restAmount);
        return (posture==1 ? .85 : .52)*smooth(0.,1.,restAmount);
    }
    // A normalized timeline lets a quick second press reverse the same pose.
    void useLight(bool on,double dt) {
        lightOn=on;
        drawLight=std::clamp(drawLight+dt*(on ? 1./.54 : -1./.43),0.,1.);
    }
};
enum class Region { Coast, Desert, Meadow, Forest, Island, Alpine, Dunes };
inline constexpr const char* locations[] = {"Cove", "Badlands", "Meadow", "Pines", "Islands", "Summit", "Dunes"};
inline constexpr const char* materials[] = {"Concrete",    "Travertine",  "Wood Plank", "Pier Lamp",
                                            "Ceramic Pot", "Glazed Tile", "CRT TV",     "Lit Table"};
inline std::string materialName(int slot) {
    if (slot >= tv && !assets[slot].name.empty())
        return assets[slot].name;
    return slot <= litTable ? materials[slot] : "Missing asset";
}
struct Hit {
    uint32_t target = 0;
    Vec point, normal;
    Block preview;
    bool valid = false, canPlace = false, inset = false;
    // Keep point on the original ray for visibility checks. The grid
    // axes span the contact plane through the selected cell's centre.
    double gridStep = 0.;
    Vec gridCenter, gridX, gridZ;
    bool outcrop = false;
};
Block transformed(Block source, Vec localOffset, double angle, double tilt = 0.);
// Strict pair test for undo. Flush surfaces do not intersect.
bool solidsIntersect(const Block&, const Block&);
bool canFit(const Block&, const Blocks&, const Planet&);
// Ordinary builds can intersect scenery. Physics and fitted joins still use canFit.
bool canBuildAt(const Block&, const Blocks&, const Planet&);
double walkRadius(const Planet&, Vec up);
void move(Body&, const Motion&, const Planet&, const Blocks&);
void moveAmong(Body&, const Motion&, const Planet&, const Blocks&, const std::vector<Body*>& neighbors);
Body spawn(const Planet&, uint32_t entropy, const Blocks&);
Body destination(const Planet&, Region, uint32_t variant = 0);
double cameraRoom(const Planet&, const Blocks&, Vec origin, Vec direction, double reach, uint32_t ignore = 0);
// Pick only the first visible surface, without constructing a placement preview.
Hit pickSurface(const Planet&, const Blocks&, Vec origin, Vec direction, double reach,
                const Block* preview = nullptr, bool objectsOnly = false);
Hit pickSurfaceFrom(const Body&, Vec origin, Vec direction, const Planet&, const Blocks&, double reach,
                    const Block* preview = nullptr, bool objectsOnly = false);
bool terrainVisible(const Planet&, const Blocks&, Vec eye, Vec center);
bool terrainVisibleFrom(const Body&, Vec origin, const Planet&, const Blocks&, Vec center);
// Intersect the camera or hand ray in world space. Reach, orientation
// toward the player and self-collision still use the avatar.
Hit aimFrom(const Body&, Vec origin, Vec direction, const Planet&, const Blocks&, double size, double reach,
            int material = 0, bool join = false, std::optional<int> bearing = {}, double gridStep = 0.);
Hit aim(const Body&, double yaw, double pitch, const Planet&, const Blocks&, double size, double reach,
        int material = 0, bool join = false, std::optional<int> bearing = {}, double gridStep = 0.);
} // namespace skybox
