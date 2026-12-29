#pragma once
#include "ui.hpp"
#include "environment.hpp"
#include "furniture.hpp"
#include "forms.hpp"
#include "tire_tracks.hpp"
#include "suspension.hpp"
#include "stage.hpp"
#include "stereo.hpp"
#include <map>
#include <optional>
#include <tuple>
#include <unordered_map>
namespace skybox {
inline bool automaticHeadlights(double sunHeight) { return sunHeight < .12; }
struct WildlifeView;
struct View {
    const StereoFrame* stereo = nullptr; // valid during this draw only
    const WildlifeView* wildlife = nullptr;
    bool cockpit = false;
    Body body;
    double yaw = 0, pitch = -.105;
    double lens = 1.;
    bool studio = false;
    const Mesh* studioGear = nullptr; // Borrowed for the synchronous gallery draw.
    bool studioMask = false;
    Vec cameraOffset{};
    Vec pivot() const {
        if (self.driving) return body.foot+body.axes.y*(.08*self.vehicleScale);
        if (self.vehicleScale>0. && self.bench)
            return body.foot+self.seat+body.axes.y*(.876*self.vehicleScale);
        if (self.bench && self.posture==1)
            return body.eye()+(self.seat-body.axes.y*.804)*smooth(0.,1.,self.restAmount);
        return body.eye()-body.axes.y*self.eyeDrop();
    }
    Vec eye() const { return pivot() + cameraOffset; }
    bool insideCabin() const { return cockpit && self.enclosed; }
    Visitor self{};
    int throttle = 0;
    double steeringInput = 0;
    std::map<uint32_t,std::array<double,4>> carDoors;
    std::unordered_map<uint32_t,bool> vehicleLights;
    Forecasts fronts;
    std::vector<Strike> flashes;
    Hit hit;
    std::optional<Vec> brushCenter;
    double fade = 0, seconds = 0;
    std::vector<Visitor> visitors;
};
struct StreamStats {
    size_t landscapes = 0, batches = 0, objects = 0;
    size_t drawn = 0, deferred = 0;
};
class Renderer {
    std::map<uint32_t,show::Stage::Pose> dancePoses;
    gl::Program sky, scene, depth, overlay, finish, tags, particles, bolt;
    GLuint target = 0, screen[2]{};
    GLuint eyeTarget = 0;
    gl::Program irradiance, edges;
    GLuint glow=0,glowTarget=0;
    GLuint resolved=0,resolveTarget=0;
    int resolveWidth=0,resolveHeight=0;
    const StereoEye* lensEye = nullptr;
    TrackedPose projected;
    int width = 0, height = 0;
    void resize(int w, int h);
    gl::Shadow shadows[2][2], shelter, travelerShadow, canopy;
    int shadowIndex = 0;
    bool shadowBlend = false;
    Vec shadowDirs[2];
    gl::Geometry terrain[2], preview, people, arcs;
    gl::Geometry basinSurface;
    std::unique_ptr<gl::Shadow> sandShadow;
    Frame basinAxes;
    std::shared_ptr<const TerrainLayer> basinEdits;
    int active = 0;
    std::optional<Landscape> incoming;
    // Free completed CPU staging memory outside the frame that shows the ring.
    std::future<void> retired;
    size_t uploaded = 0;
    bool rebasing = false;
    Mesh avatars;
    gl::Geometry boats, windscreens;
    Vec sun{}, lightX{}, lightY{}, air{}, weather{};
    double clock = 0, lastLight = -1, cityCover = 0, liquidRain = 0;
    GLuint emptyVAO = 0, noiseMap = 0, foliageMap = 0, cloudMap = 0, groundMap = 0, rockMap = 0;
    GLuint mossMap = 0, riverMap = 0;
    GLuint forecastMap = 0, dustMap = 0;
    bool dustNearby = false;
    double forecastTime = -1.;
    int forecastMode = -1;
    Forecasts forecastCells;
    std::vector<DustSource> dustSources;
    void projectForecast(const View& view);
    Vec riverRegion{};
    GLuint coatMaps=0, fishMaps=0;
    struct Instance {
        Block block;
        bool distant;
        std::optional<bool> headlights{};
        bool entrance=false;
        bool cockpit=false;
        bool operator==(const Instance&) const;
    };
    std::vector<Instance> boatCache;
    std::map<uint32_t,std::array<double,4>> lastDoors;
    struct WheelPose {
        double distance=0., steer=0., coastUntil=-1.;
        Vec sprayVelocity{};
        Suspension suspension{};
    };
    std::map<uint32_t,WheelPose> drivers;
    TireTracks tracks;
    struct Bounds {
        Vec lo{1.e20,1.e20,1.e20}, hi{-1.e20,-1.e20,-1.e20};
        void include(Vec point, double margin);
        double distance2(Vec p) const;
    };
    struct Clip {
        Vec origin, front, right, up;
        double aspect = 0, span = 0, lens = 1.;
        bool sees(const Bounds&) const;
        static Clip camera(const View&, const Chart&, double aspect);
    };
    struct Batch {
        Bounds bounds, desired;
        gl::Geometry geometry, glass;
        std::vector<Instance> visible, next;
    };
    // Zero for the shared scene material, otherwise the TV texture slot.
    // Keep ID pages spatially compact even when builders alternate between sites.
    using Key = std::tuple<int, uint32_t, int, int, int>;
    using Batches = std::map<Key, Batch>;
    Batches batches, staged;
    bool stageDirty = false, activePending = false;
    double frameSeconds = 1./60.;
    StreamStats stats;
    void group(Batches&, const Chart&, Vec, const Blocks&, int refreshedSlot,
               std::vector<const Block*>* lights);
    void buildBatch(Batch&, const Chart&);
    bool stageObjects(const Blocks&, const View&, double aspect);
    bool service(Batches&, const Chart&, const View&, double aspect, bool staging);
    void drawObjects(const Clip&);
    std::array<int, 8> screenLights{};
    Chart chart{};
    Vec lastCenter{}, shadowFocus{};
    std::vector<Vec> modelNormals;
    bool dirty = true;
    Planet planet;
    std::future<Landscape> job;
    std::vector<PlantRange> plantRanges;
    std::vector<PlantPatch> plantPatches;
    std::vector<GLsizei> landscapeCounts;
    std::vector<const void*> landscapeOffsets;
    void drawLandscape(const Clip&);
    std::vector<RidgeSite> ridges;
    std::vector<uint64_t> whileBuilding;
    Vec landscapeFocus{};
    bool refreshLandscape = false, refreshCards = false;
    // A saved preference can change while the previous job is uploading.
    // Pick plants against the exact clumps currently on screen.
    VegetationSettings vegetation, pendingVegetation, visibleVegetation;
    std::vector<uint8_t> stagedCards;
    std::shared_ptr<ClearedPlants> cleared = std::make_shared<ClearedPlants>();
    ClearedPlants& editGarden();
    void accept(Landscape&& result, const Blocks& blocks);
    void lighting(const gl::Program& program);
    void project(const gl::Program&, const View&, double aspect);

public:
    Ui ui;
    double localDust() const { return weather.z; }
    double localRain() const { return liquidRain; }
    void setVegetation(VegetationSettings settings) {
        if(settings.groundDensity==vegetation.groundDensity &&
           settings.treeVisibility==vegetation.treeVisibility) return;
        vegetation=settings;
        refreshLandscape=true;
    }
    Furniture furniture;
    Block editing{};
    std::vector<Vec> model;
    void newGarden() { cleared = std::make_shared<ClearedPlants>(); whileBuilding.clear(); refreshLandscape=false; }
    void updateGrowth(const Planet& p) {
        planet.foliageRules=p.foliageRules;
        refreshLandscape=refreshCards=true;
    }
    void updateTerrain(const Planet& p, Vec center) {
        planet.terrain=p.terrain;
        dustSources.clear();
        // The outermost mesh corners are just under 6 km away. A pending
        // job keeps its own snapshot. Queue one refresh for all newer edits.
        if ((unit(center)-unit(landscapeFocus)).length()*planet.radius<6000.)
            refreshLandscape=true;
    }
    bool removePlant(uint64_t id, bool live);
    bool restorePlant(uint64_t id, Vec point);
    bool canClearPlant() const { return cleared->size()<maxClearedPlants; }
    WildHit pickPlant(Vec eye, Vec camera, Vec ray, double range) const {
        return wildPlant(planet,chart,eye,camera,ray,range,*cleared,0,visibleVegetation);
    }
    StreamStats streamStats() const { return stats; }
    bool landscapeReady() const { return !job.valid() && !incoming && !refreshLandscape; }
    Renderer();
    ~Renderer();
    void reset(const Planet&, const Body&, const Blocks&);
    void changed(const Blocks&, int refreshedSlot = -1);
    bool inMotion(uint32_t id) const { return drivers.count(id)!=0; }
    void vehicleMotion(uint32_t id) {
        // A driverless hull can coast into view between region snapshots.
        drivers[id].coastUntil=clock+.36;
    }
    void environment(const Planet& p) {
        planet.hour = p.hour;
        planet.dayMinutes = p.dayMinutes;
        planet.weather = p.weather;
        planet.tile = p.tile;
        dirty = true;
    }
    void reloadModels(const Planet& p, const Blocks&);
    void draw(const View&, const Blocks&, int width, int height, const UiState& state,
              const fs::path* scenePhoto=nullptr);
};
} // namespace skybox
