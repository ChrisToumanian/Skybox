#include "assets.hpp"
#include "basin.hpp"
#include "client/mesh.hpp"
#include "environment.hpp"
#include "console.hpp"
#include "journal.hpp"
#include "stream.hpp"
#include "terrain.hpp"
#include "voice.hpp"
#include "avatar_motion.hpp"
#include "wildlife.hpp"
#include "seating.hpp"
#include "doors.hpp"
#include "inset.hpp"
#include <chrono>
#include <deque>
#include <fstream>
#include <iostream>
#include <list>
#include <random>
#include <thread>
#include <unordered_set>
#include <atomic>

namespace skybox {
using Clock = std::chrono::steady_clock;
constexpr size_t worldObjectLimit = 16384;
static std::atomic<bool> running{true};
static std::atomic<bool> finished{false};
static BOOL WINAPI handleClose(DWORD event) {
    running = false;
    if (event == CTRL_CLOSE_EVENT || event == CTRL_SHUTDOWN_EVENT)
        for (int i=0; i<400 && !finished; ++i) Sleep(10);
    return TRUE;
}

class Save {
    fs::path path;

public:
    ClearedPlants cleared;
    size_t terrainCheckpoint = 0;
    explicit Save(const Planet& p) {
        fs::create_directories("data");
        path = fs::path("data") / (worldName(p) + ".owb");
    }
    bool exists() const { return fs::exists(path); }
    void read(Blocks& blocks, uint32_t& next) {
        if (!fs::exists(path))
            return;
        std::ifstream in(path);
        std::string magic;
        size_t count = 0;
        if (!(in >> magic >> count >> next) || magic != "OWB1" || count > worldObjectLimit || !next)
            throw std::runtime_error("Invalid object save: " + path.string());
        std::unordered_set<uint32_t> ids;
        for (size_t i = 0; i < count; ++i) {
            Block b;
            if (!(in >> b) || b.id >= next || !ids.insert(b.id).second)
                throw std::runtime_error("Corrupt block in " + path.string());
            blocks.push_back(b);
        }
        // Existing OWB1 worlds have no palette trailer.
        std::string trailer;
        while (in >> trailer) {
            if (trailer=="COLORS") {
                for (auto& b : blocks)
                    if (!(in >> b.paint) || b.paint >= std::size(paints))
                        throw std::runtime_error("Corrupt object color");
            } else if (trailer=="STRETCH") {
                for (auto& b : blocks)
                    if (!(in >> b.stretch) || !validStretch(b.stretch))
                        throw std::runtime_error("Corrupt object dimensions");
            } else if (trailer=="TERRAIN") {
                if (!(in >> terrainCheckpoint) || terrainCheckpoint > maxTerrainEdits)
                    throw std::runtime_error("Invalid terrain checkpoint");
            } else if (trailer=="CLEARED") {
                size_t total;
                if (!(in>>total) || total > maxClearedPlants || !cleared.empty())
                    throw std::runtime_error("Invalid foliage count");
                for (size_t i=0;i<total;++i) {
                    uint64_t id;
                    if (!(in>>id) || !id || !cleared.insert(id).second)
                        throw std::runtime_error("Invalid foliage key");
                }
            } else throw std::runtime_error("Unknown save extension");
        }
    }
    bool write(const Blocks& blocks, uint32_t next, size_t terrainCount) {
        auto temp = path;
        temp += ".tmp";
        std::ofstream out(temp);
        out << "OWB1 " << blocks.size() << ' ' << next << '\n' << std::setprecision(17);
        for (const auto& b : blocks)
            out << b << '\n';
        if (std::any_of(blocks.begin(), blocks.end(), [](auto& b) { return b.paint != 0; })) {
            out << "COLORS";
            for (auto& b : blocks)
                out << ' ' << b.paint;
            out << '\n';
        }
        if (std::any_of(blocks.begin(), blocks.end(), [](auto& b) { return b.stretched(); })) {
            out << "STRETCH";
            for (const auto& b : blocks) out << ' ' << b.stretch;
            out << '\n';
        }
        if (!cleared.empty()) {
            out << "CLEARED " << cleared.size() << '\n';
            for (auto id : cleared) out << id << '\n';
        }
        if (terrainCount) out << "TERRAIN " << terrainCount << '\n';
        out.close();
        return out && MoveFileExW(temp.c_str(), path.c_str(),
                                  MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    }
};
struct BuildUndo {
    Block piece{};
    uint64_t plant = 0;
    Vec point{};
    std::vector<uint32_t> contacts;
    Block edited{};
};
struct Peer {
    Channel net;
    bool watchesPlants = false, watchesWild = false, watchesFish = false, watchesBiomes = false;
    Vec wildCenter{};
    double wildNext=0.;
    std::unordered_map<unsigned,unsigned> seenWild;
    std::deque<BuildUndo> history;
    void remember(BuildUndo item) {
        if (history.size() == 32) history.pop_front();
        history.push_back(std::move(item));
    }
    // A client requests only the visuals missing from its content cache.
    std::array<size_t, materialCount> offsets{};
    std::array<bool, materialCount> requested{};
    RegionStream stream;
    TerrainStream terrain;
    std::optional<uint32_t> flattenStroke;
    double flattenLevel = 0.;
    int previewSlot = -1;
    uint64_t mapRevision = 0;
    Body body;
    std::string name, label;
    bool refused = false;
    double yaw = 0, pitch = 0, stride = 0;
    Clock::time_point lastTravel{};
    uint32_t id = 0, seq = 0, sync = 0;
    Clock::time_point management{}, lastChat{};
    bool voiceEnabled = false;
    bool watchesMotion = false;
    double motionCredit = 3.;
    double voiceCredit = 6.;
    int outfit = 126;
    uint32_t wardrobe = 0;
    bool wearCapable = false, wardrobeCapable = false, styleCapable = false;
    Appearance look;
    bool flashCapable = false, flash = false;
    bool swimCapable = false;
    bool terrainMarksSent = false;
    int posture = 0, dance = 0;
    uint32_t seatId = 0;
    uint32_t vehicleId = 0;
    int vehicleSeat = 0;
    bool vehicleMoved = false, inCar=false;
    Block groundedCar{}; // The last boardable pose before takeoff.
    bool inFlight() const {
        return inCar && (body.carMotion.airTicks || body.carMotion.tipTicks);
    }
    Clock::time_point lastVehicleUpdate{};
    int headlights=-1;
    Clock::time_point lastHorn{}, lastLights{};
    std::unordered_map<uint32_t,int> seenLights;
    void stand() { dance=0; inCar=false; body.carMotion={}; posture=0; seatId=vehicleId=0; vehicleSeat=0; headlights=-1; }
    bool watchesSpawn = false, watchesTeleport = false, admin = false, flying = false;
    double credit = 15;
    bool ready = false, checkFloor = true, pushed = false;
    double idle = 0;
    Clock::time_point last = Clock::now(), action{};
};

struct WorldState {
    Planet planet;
    Forecasts fronts;
    Blocks blocks;
    RegionIndex regions;
    uint64_t revision = 1;
    uint64_t mapped = 0;
    std::string overview;
    // Only when the map is opened, report one grey pixel per built-up
    // area. No remote object IDs, shapes, materials or transforms.
    const std::string& survey() {
        if (mapped==revision) return overview;
        using Tile = std::array<int,3>;
        std::map<Tile,std::pair<unsigned,Vec>> counts;
        for (const auto& b : blocks) if (!b.prop()) {
            const Vec c=b.center/64.;
            auto& tile=counts[{int(floor(c.x)),int(floor(c.y)),int(floor(c.z))}];
            ++tile.first;
            tile.second=tile.second+b.center;
        }
        std::unordered_set<unsigned> cells;
        for (const auto& row : counts) {
            if (row.second.first<4) continue;
            const Vec n=unit(row.second.second);
            const double x=.5+atan2(n.z,n.x)/(24*solarRad);
            const double y=acos(std::clamp(n.y,-1.,1.))/(12*solarRad);
            cells.insert((unsigned(x*16384)&16383) + 16384*std::min(8191u,unsigned(y*8192)));
        }
        overview="SURVEY\n";
        size_t batch=0;
        for (unsigned cell : cells) {
            if (!batch) overview+="TOWN";
            overview+=" "+std::to_string(cell);
            if (++batch==96) { overview+='\n'; batch=0; }
        }
        if (batch) overview+='\n';
        overview+="SURVEY_END\n";
        mapped=revision;
        return overview;
    }
    Save save;
    TerrainSave terrain;
    Journal journal;
    uint32_t nextObject = 1;
    std::map<std::string, Body> atlas;
    explicit WorldState(Planet p) : planet(savedTerrain(p)), save(planet) {}
    void load(const AssetHost& cfg) {
        // Keep named destinations tied to the seed, even after a builder
        // changes the slope that made a particular site score highly.
        planet.terrain.reset();
        save.read(blocks, nextObject);
        journal.load(planet);
        for (int i = 0; i < int(std::size(locations)); ++i) {
            // Preserve older maps and any existing user bookmark named Dunes.
            if (Region(i) == Region::Dunes && (!planet.ocean || !planet.continents || journal.landmarks.count(locations[i])))
                continue;
            atlas[locations[i]] = destination(planet, Region(i));
        }
        if (basin::available(planet) && !journal.landmarks.count("Basin"))
            atlas["Basin"] = basin::lookout(planet);
        terrain.load(planet,blocks,save.terrainCheckpoint);
        starterPier(cfg);
        regions.rebuild(blocks);
    }
    bool blocked(Vec at) const {
        for (auto& o : blocks)
            if (o.overlaps(at))
                return true;
        return false;
    }
    // Landmarks follow the ground. Preserve elevated player bookmarks and
    // deck spawns unless a terrain edit has placed them below the new floor.
    bool supported(Body& site, bool onGround = false) const {
        Vec up = unit(site.foot);
        double floor = walkRadius(planet,up);
        if (onGround || site.foot.length() < floor)
            site.foot = up*floor;
        return !blocked(site.foot);
    }
    Body arrival(const std::string& name, uint32_t entropy) const {
        Body body;
        if (!journal.restore(name,body) || !supported(body)) {
            if (journal.spawnPoint && !blocked(journal.spawnPoint->foot))
                body=*journal.spawnPoint;
            else body=spawn(planet,entropy,blocks);
            if (!supported(body))
                body=spawn(planet,entropy,blocks);
        }
        body.velocity = {};
        body.jumpGrace = body.jumpBuffer = 0;
        return body;
    }
    void starterPier(const AssetHost& cfg) {
        if (save.exists() || cfg.starter.empty())
            return;
        const auto& site = atlas.at("Cove");
        auto axes = site.axes;
        Vec base = axes.y * (planet.radius + .16);
        double start = 0;
        for (int i = 2; i < 25; ++i) {
            if (sample(planet, unit(base - axes.z * i)).height <= .71) {
                start = i;
                break;
            }
        }
        if (start == 0 || sample(planet, unit(base - axes.z * (start + 13))).height > -.45)
            return;
        std::istringstream layout(cfg.starter);
        int x, y, z, finish;
        while (layout >> x >> y >> z >> finish) {
            if (x < -32 || x > 32 || y < -16 || y > 16 || z < -32 || z > 32 || finish < 0 ||
                finish >= 2 * tv)
                throw std::runtime_error("Invalid starter pier cell");
            if (finish / 2 == 4 && cfg.triangles.empty())
                continue;
            auto center = base + axes.world({double(x), double(y), z - start});
            blocks.push_back({nextObject++, center, axes, 1, finish});
        }
        if (!save.write(blocks, nextObject, terrain.records.size()))
            throw std::runtime_error("Could not save starter pier");
    }
};

class Server {
    AssetHost& cfg;
    WorldState world{cfg.planet};
    Console& console;
    Channel listener;
    uint32_t nextPlayer = 1;
    std::mt19937 entropy{std::random_device{}()};
    std::list<Peer> players;
    Clock::time_point startTime = Clock::now();
    double seconds() const { return std::chrono::duration<double>(Clock::now() - startTime).count(); }
    void travel(Peer& p, const std::string& name, bool mark) {
        if (Clock::now() - p.lastTravel < std::chrono::milliseconds(500)) {
            p.net.sendLine("NOTE", "Please wait a moment before traveling again.");
            return;
        }
        p.lastTravel = Clock::now();
        if (mark) {
            if (world.atlas.count(name) || !world.journal.mark(name, dismountedPosition(p))) {
                p.net.sendLine("NOTE", "Choose another name or check the 32 landmark limit.");
                return;
            }
            for (auto& other : players)
                if (other.ready)
                    other.net.sendLine("MARK", name);
            p.net.sendLine("NOTE", "Saved", name);
            return;
        }
        Body site;
        const bool landmark = world.atlas.count(name) != 0;
        if (landmark)
            site = world.atlas.at(name);
        else if (world.journal.landmarks.count(name))
            site = world.journal.landmarks.at(name);
        else {
            p.net.sendLine("NOTE", "Unknown destination");
            return;
        }
        if (!world.supported(site,landmark)) {
            p.net.sendLine("NOTE", "The arrival point is occupied.");
            return;
        }
        arrive(p, site, name);
    }
    void publicTravel(Peer& p, std::string name) {
        // Only resolve admin-defined destinations here.
        if (name.empty())
            return p.net.sendLine("NOTE","Enter a valid destination name.");
        Body site;
        if (_stricmp(name.c_str(),"Spawn")==0) {
            if (!world.journal.spawnPoint)
                return p.net.sendLine("NOTE","Spawn has not been set.");
            site=*world.journal.spawnPoint;
            name="Spawn";
        } else {
            auto i=world.journal.teleports.find(name);
            if (i==world.journal.teleports.end())
                return p.net.sendLine("NOTE","Unknown destination.");
            site=i->second;
            name=i->first;
        }
        if (Clock::now() - p.lastTravel < std::chrono::milliseconds(500))
            return p.net.sendLine("NOTE","Please wait a moment before traveling again.");
        if (!world.supported(site))
            return p.net.sendLine("NOTE","The arrival point is occupied.");
        p.lastTravel = Clock::now();
        arrive(p,site,name);
    }
    bool vehiclesDirty = false;
    bool recoverVehicle(Block& car,const Block& grounded,const Blocks& poses) const {
        if (parkVehicle(car,world.planet,poses)) return true;
        if (!grounded.id || grounded.id!=car.id || grounded.finish!=car.finish) return false;
        Block backup=grounded;
        // Another driver may have parked at the lip since takeoff.
        if (!boardable(world.planet,backup,poses) && !parkVehicle(backup,world.planet,poses))
            return false;
        car=backup;
        return true;
    }
    bool recoverVehicle(Block& car,const Peer& peer,const Blocks& poses) const {
        return recoverVehicle(car,peer.groundedCar,poses);
    }
    // Extremely rare: another vehicle is covering the only valid landing
    // on an isolated platform when the driver disconnects. Keep the backup
    // until the platform clears, even after removing the driver's Peer.
    std::unordered_map<uint32_t,Block> pendingParking;
    // The controls belong to the driver. The velocity and the suspension
    // state belong to the vehicle, even between drivers.
    void advanceHull(Body& body, Block* mount, Block& backup, const Motion& m) {
        const auto prior=*mount;
        const Body driver=body;
        drive(body,*mount,m,world.planet,world.blocks);
        if ((body.carMotion.airTicks || body.carMotion.tipTicks) && !driver.carMotion.airTicks && !driver.carMotion.tipTicks &&
            boardable(world.planet,prior,world.blocks))
            backup=prior;
        if (body.carMotion.airTicks==CarMotion::unsettled &&
            recoverVehicle(*mount,backup,world.blocks)) {
            body={orient(unit(mount->center),cross(mount->axes.z,unit(mount->center))),mount->center};
            body.carMotion=carMotionFor(body.axes,mount->axes);
        }
        // A pedestrian can stop a car without being damaged or
        // shoved through a wall. Allow an existing overlap to clear.
        if (world.planet.avatars && automobile(mount->finish/2)) {
            for (auto& other : players) {
                if (!other.ready || other.sync || other.flying || other.vehicleId ||
                    !mount->overlaps(other.body.foot)) continue;
                if (driver.carMotion.airTicks || driver.carMotion.tipTicks) {
                    // Never rewind gravity or hold the car forever above
                    // a walker. Once it settles, use the same wall-aware
                    // clearance as a passenger stepping out beside it.
                    if (!(body.carMotion.airTicks || body.carMotion.tipTicks)) {
                        const int side=dot(other.body.foot-mount->center,mount->axes.x)<0. ? 1 : 0;
                        land(other.body,*mount,world.planet,world.blocks,side);
                        other.pushed=other.checkFloor=true;
                    }
                    continue;
                }
                if (prior.overlaps(other.body.foot)) continue;
                *mount=prior;
                body=driver;
                body.velocity={};
                break;
            }
        }
    }
    struct Coast {
        Body body;
        Block backup;
        Clock::time_point sent;
    };
    std::unordered_map<uint32_t,Coast> coasting;
    double coastSteps=0;
    static bool moving(const Body& body) {
        return body.velocity.length2()>0. || body.carMotion.airTicks || body.carMotion.tipTicks;
    }
    void advanceCoasting(double steps) {
        if (coasting.empty()) { coastSteps=0; return; }
        coastSteps+=std::min(steps,12.);
        const int count=int(coastSteps);
        if (!count) return;
        coastSteps-=count;
        const auto now=Clock::now();
        for (auto it=coasting.begin();it!=coasting.end();) {
            auto* mount=hull(world.blocks,it->first);
            if (!mount || !(automobile(mount->finish/2) || canoe(mount->finish/2))) {
                it=coasting.erase(it);
                continue;
            }
            auto& coast=it->second;
            auto& body=coast.body;
            for (int i=0;i<count;++i) {
                advanceHull(body,mount,coast.backup,{});
                if (!moving(body) || body.carMotion.airTicks==CarMotion::unsettled) break;
            }
            const bool active=moving(body) && body.carMotion.airTicks!=CarMotion::unsettled;
            if (!active && automobile(mount->finish/2) && !flooded(world.planet,*mount) &&
                !boardable(world.planet,*mount,world.blocks)) {
                if (recoverVehicle(*mount,coast.backup,world.blocks)) {
                    body={orient(unit(mount->center),cross(mount->axes.z,unit(mount->center))),mount->center};
                    body.carMotion=carMotionFor(body.axes,mount->axes);
                } else pendingParking[mount->id]=coast.backup;
            }
            vehiclesDirty=true;
            if (active && now-coast.sent<std::chrono::milliseconds(65)) { ++it; continue; }
            coast.sent=now;
            world.regions.update(*mount);
            for (auto& other:players) {
                if (other.vehicleId==mount->id) {
                    other.body=body;
                    other.groundedCar=coast.backup;
                    other.pushed=true;
                }
                if (other.ready) other.stream.change(other.net,other.body.foot,*mount,true);
            }
            if (active) ++it;
            else it=coasting.erase(it);
        }
    }
    // A crash or server restart must not leave a car suspended above
    // a crest. Project only unsettled cars in the copy being serialized.
    bool writePlacements(const Blocks& poses,uint32_t next) {
        Blocks parked;
        for (const auto& entry : coasting) {
            // Canoes always float. Grounded cars are already safe to save.
            auto live=std::find_if(poses.begin(),poses.end(),[&](const Block& b){return b.id==entry.first;});
            if (live==poses.end() || !automobile(live->finish/2) ||
                (!entry.second.body.carMotion.airTicks && !entry.second.body.carMotion.tipTicks &&
                 (flooded(world.planet,*live) || boardable(world.planet,*live,poses)))) continue;
            if (parked.empty()) parked=poses;
            if (auto* car=hull(parked,entry.first))
                if (!recoverVehicle(*car,entry.second.backup,parked)) return false;
        }
        for (const auto& [id,backup] : pendingParking) {
            if (parked.empty()) parked=poses;
            auto* car=hull(parked,id);
            if (car && !boardable(world.planet,*car,parked) && !recoverVehicle(*car,backup,parked))
                return false;
        }
        for (const auto& driver : players) {
            if (!driver.inCar || driver.vehicleSeat) continue;
            // A moving chassis can follow a bank too steep to park on.
            // Find a safe pose only in the copy, never snap a sliding driver.
            auto mount=std::find_if(poses.begin(),poses.end(),[&](const Block& b){return b.id==driver.vehicleId;});
            if (mount==poses.end() || (!driver.inFlight() && (flooded(world.planet,*mount) ||
                boardable(world.planet,*mount,poses)))) continue;
            if (parked.empty()) parked=poses;
            if (auto* car=hull(parked,driver.vehicleId))
                if (!recoverVehicle(*car,driver,parked)) return false;
        }
        if (!world.save.write(parked.empty() ? poses : parked,next,world.terrain.records.size()))
            return false;
        world.terrain.checkpoint();
        return true;
    }
    bool saveVehicles() {
        for (auto it=pendingParking.begin();it!=pendingParking.end();) {
            auto* car=hull(world.blocks,it->first);
            if (car && !boardable(world.planet,*car,world.blocks)) {
                if (!recoverVehicle(*car,it->second,world.blocks)) {++it; continue;}
                world.regions.update(*car);
                for (auto& rider:players) if (rider.vehicleId==car->id) {
                    rider.body={orient(unit(car->center),cross(car->axes.z,unit(car->center))),car->center};
                    rider.body.carMotion=carMotionFor(rider.body.axes,car->axes);
                    rider.pushed=true;
                }
                for (auto& other:players) if (other.ready)
                    other.stream.change(other.net,other.body.foot,*car,true);
                vehiclesDirty=true;
            }
            it=pendingParking.erase(it);
        }
        if ((vehiclesDirty || world.terrain.dirty) && !writePlacements(world.blocks,world.nextObject)) {
            console.log("Object checkpoint failed. Will retry.");
            return false;
        }
        vehiclesDirty=false;
        return true;
    }
    bool occupiedVehicle(uint32_t id,int seat=-1) const {
        if (coasting.count(id)) return true;
        return id && std::any_of(players.begin(),players.end(),
            [&](const Peer& peer){return peer.vehicleId==id && (seat<0 || seat==peer.vehicleSeat);});
    }
    bool supportsDrivers(const Blocks& changed) {
        // A bridge can be edited while occupied, provided the wheels can
        // still settle. Never strand a driver over a deleted stretch of road.
        for (const auto& peer : players) {
            if (!peer.vehicleId || peer.inFlight() || coasting.count(peer.vehicleId)) continue;
            auto* car = hull(world.blocks, peer.vehicleId);
            if (car && automobile(car->finish/2) && !flooded(world.planet,*car) &&
                !boardable(world.planet,*car,changed) && boardable(world.planet,*car,world.blocks))
                return false;
        }
        return true;
    }
    void sendVehicle(Peer& p, bool final = false) {
        if (!p.vehicleId || p.vehicleSeat || (!p.vehicleMoved && !final)) return;
        if (auto* mount=hull(world.blocks,p.vehicleId)) {
            // The driver uses POSE during motion, but also needs the last
            // exact transform before dismounting or teleporting elsewhere.
            if (final && (moving(p.body) || (p.inCar &&
                          wheelSlip(p.body.carMotion.pitch,p.body.carMotion.roll)>.15))) {
                coasting[mount->id]={p.body,p.groundedCar,Clock::now()};
                p.vehicleMoved=vehiclesDirty=true;
            } else if (final && p.inCar && !flooded(world.planet,*mount) &&
                       !boardable(world.planet,*mount,world.blocks)) {
                if (!recoverVehicle(*mount,p,world.blocks)) {
                    pendingParking[mount->id]=p.groundedCar;
                    vehiclesDirty=true;
                    return;
                }
                p.body={orient(unit(mount->center),cross(mount->axes.z,unit(mount->center))),mount->center};
                p.body.carMotion=carMotionFor(p.body.axes,mount->axes);
                p.vehicleMoved=vehiclesDirty=true;
            }
            world.regions.update(*mount);
            if (final) {
                p.stream.change(p.net,p.body.foot,*mount);
                for (auto& rider:players)
                    if (rider.vehicleId==p.vehicleId && rider.vehicleSeat) {
                        rider.body=p.body;
                        rider.pushed=true;
                    }
            }
            if (p.vehicleMoved)
                for (auto& other:players)
                    if (other.ready && &other!=&p)
                        other.stream.change(other.net,other.body.foot,*mount,true);
        }
        p.vehicleMoved=false;
        p.lastVehicleUpdate=Clock::now();
    }
    Body dismountedPosition(const Peer& p) {
        Body result=p.body;
        if (!p.vehicleId) return result;
        if (auto* mount=hull(world.blocks,p.vehicleId)) {
            Block atRest=*mount;
            if (p.inCar && immersion(world.planet,atRest)>0.) {
                // Prefer a clear swim exit next to the actual seat, even
                // mid-descent. Don't project the vehicle to the seabed.
                const Vec half=atRest.halfExtents(), seat=seatOffset(atRest,p.vehicleSeat);
                const double side=seat.x<0 ? -1. : 1.;
                for (double dx : {side,-side}) {
                    const Vec door=atRest.center+atRest.axes.z*seat.z+atRest.axes.x*(dx*(half.x+.55));
                    const Vec radial=unit(door);
                    const double h=std::max(door.length()-.64,walkRadius(world.planet,radial)+.015);
                    const Vec foot=radial*h;
                    if (h>door.length()+.86 || std::any_of(world.blocks.begin(),world.blocks.end(),
                        [&](const Block& b){return b.overlaps(foot) ||
                            (b.id!=atRest.id && b.overlaps(foot-atRest.axes.x*(dx*.36)));})) continue;
                    return {orient(radial,result.axes.x),foot};
                }
            } else if (p.inFlight() && !recoverVehicle(atRest,p,world.blocks)) {
                const Vec up=unit(atRest.center);
                result={orient(up,result.axes.x),up*std::max(world.planet.radius,walkRadius(world.planet,up))};
                return result;
            }
            land(result,atRest,world.planet,world.blocks,p.vehicleSeat);
            result.carMotion={};
        }
        return result;
    }
    void leaveVehicle(Peer& p) {
        if (!p.vehicleId) return;
        sendVehicle(p,true);
        p.body=dismountedPosition(p);
        p.body.velocity={};
        p.stand();
        p.checkFloor=true;
        p.pushed=true;
    }
    void arrive(Peer& p, Body site, const std::string& name) {
        sendVehicle(p,true);
        p.flattenStroke.reset();
        site.velocity = {};
        site.jumpGrace = site.jumpBuffer = 0;
        p.body = site;
        p.stand();
        p.checkFloor = true;
        p.yaw = p.pitch = p.stride = 0;
        world.journal.remember(p.name, p.body);
        world.journal.flush();
        p.seenLights.clear();
        p.net.sendLine("REGION");
        p.stream.refresh(world.regions,p.net,site.foot,true);
        p.net.sendLine("ARRIVE", site.foot, site.axes.x, name);
    }
    std::unordered_set<std::string> admins;
    std::array<std::string, materialCount> catalog, payloads, thumbnails;
    std::string grabbable;
    void sendIcon(Peer& p, int slot) {
        p.net.sendLine("ICON",slot,thumbnails[slot].size());
        p.net.out += thumbnails[slot];
    }
    std::string lastTriangles;
    void sendModel(Peer& p) {
        std::istringstream triangles(cfg.triangles);
        std::string tri;
        while (std::getline(triangles, tri))
            p.net.sendLine("TRI", tri);
    }
    Wildlife wildlife;
    void sendGrowth(Peer& p) {
        p.net.sendLine("GROWTH_RESET");
        for (auto& r:world.planet.foliageRules) {
            if (!p.watchesBiomes && (r.species>=44 || !(r.biomes&511))) continue;
            p.net.sendLine("GROWTH",r.species,p.watchesBiomes ? r.biomes : (r.biomes&511),r.spawnrate,r.size,r.color,r.card,
                           r.silhouette.empty() ? "-" : r.silhouette.c_str());
        }
        p.net.sendLine("GROWTH_END");
    }
    void refreshAssets() {
        const auto oldWild=cfg.critters, oldGrowth=cfg.growth;
        const auto oldTool = cfg.tool, oldPalette = cfg.palette;
        auto update = cfg.scanAssets();
        std::istringstream diagnostics(cfg.diagnostics());
        std::string text;
        while (std::getline(diagnostics,text)) console.log(text);
        if (update.empty()) return;
        if (cfg.critters!=oldWild || cfg.growth!=oldGrowth) {
            wildlife.reset(cfg.critters);
            for (auto& p:players) if (p.ready && p.watchesWild) wildlife.subscribe(p);
        }
        if (cfg.growth!=oldGrowth) {
            auto& rules=world.planet.foliageRules;
            rules.clear();
            std::istringstream data(cfg.growth);
            for (std::string line; std::getline(data,line) && rules.size()<materialCount;) {
                FoliageRule r;
                std::istringstream row(line);
                if (!(row>>r.species>>r.biomes>>r.spawnrate>>r.size>>r.color>>r.card)) continue;
                row>>r.silhouette;
                if (r.assignLayer(rules.size())) rules.push_back(std::move(r));
            }
            cfg.planet.foliageRules=rules;
            for (auto& p:players) if (p.ready && p.watchesWild) sendGrowth(p);
        }
        for (int slot=0; slot<materialCount; ++slot) {
            auto icon=cfg.payload(slot,true);
            if (icon==thumbnails[slot]) continue;
            thumbnails[slot]=std::move(icon);
            for (auto& peer : players)
                if (peer.ready && peer.previewSlot>slot) sendIcon(peer,slot);
        }
        auto tris = std::move(lastTriangles);
        lastTriangles = cfg.triangles;
        if (oldTool != cfg.tool || oldPalette != cfg.palette || tris != cfg.triangles) {
            for (auto& peer : players) {
                if (!peer.ready) continue;
                peer.net.sendLine("TOOLS", cfg.palette, cfg.tool);
                sendModel(peer);
                peer.net.sendLine("TOOLS_READY");
            }
        }
        std::istringstream rows(update);
        std::string row;
        std::getline(rows, row);
        auto previous=grabbable;
        grabbable=row.size()>7 ? row.substr(7) : "";
        if (grabbable!=previous)
            for (auto& peer:players)
                if (peer.ready && peer.watchesMotion)
                    peer.net.sendLine("XRGRAB",grabbable);
        while (std::getline(rows, row)) {
            std::istringstream fields(row);
            int slot;
            Asset a;
            if (!(fields >> slot >> a.kind >> a.half >> a.color >> a.bytes >> a.digest) ||
                slot < tv || slot >= materialCount || a.kind<0 || a.kind>show::Camera)
                throw std::runtime_error("Invalid object catalog");
            if (catalog[slot] == row)
                continue;
            std::getline(fields >> std::ws, a.name);
            payloads[slot] = a.bytes ? cfg.payload(slot) : "";
            if (payloads[slot].size() != a.bytes)
                throw std::runtime_error("Missing object data");
            a.ready = a.bytes > 0;
            a.city = RegionIndex::cityModel(a.kind,payloads[slot]);
            if (vehicle(slot))
                for (auto& peer:players)
                    if (peer.vehicleId) {
                        auto* mount=hull(world.blocks,peer.vehicleId);
                        if (mount && mount->finish/2==slot) leaveVehicle(peer);
                    }
            assets[slot] = a;
            catalog[slot] = row;
            for (auto& p : players) {
                p.offsets[slot] = 0;
                p.requested[slot] = false;
                if (p.ready)
                    p.net.sendLine("ASSET", row);
            }
        }
        // Pack changes can alter bounds, classification or visibility range.
        ++world.revision;
        world.regions.rebuild(world.blocks);
        for (auto& p : players) if (p.ready)
            p.stream.refresh(world.regions,p.net,p.body.foot);
    }
    void sendVisuals(Peer& p) {
        // Bound the queue for slow connections. Control messages and positions
        // can be interleaved between these length-prefixed binary fragments.
        // Fill a single bounded batch, so each tiny foliage recipe doesn't
        // consume an entire server tick. Leave queued control traffic first.
        constexpr size_t budget=32*1024+64, header=48;
        if (!p.ready || p.net.out.size()>=budget) return;
        for (int i=0; i<2*(materialCount-tv) && p.net.out.size()+header<budget; ++i) {
            const int slot=tv+i%(materialCount-tv);
            if (!p.requested[slot] || p.stream.local[slot]!=(i<materialCount-tv)) continue;
            size_t& pos=p.offsets[slot];
            const auto& bytes=payloads[slot];
            while (pos<bytes.size() && p.net.out.size()+header<budget) {
                size_t room=budget-p.net.out.size()-header;
                size_t length=std::min({size_t(32768),bytes.size()-pos,room});
                p.net.sendLine("CHUNK",slot,pos,length);
                p.net.out.append(bytes,pos,length);
                pos+=length;
            }
        }
        // Inventory artwork is optional. Avoid queuing a catalogue-sized
        // burst ahead of player movement and local geometry on a slow link.
        if (p.previewSlot<0 || p.previewSlot>=materialCount) return;
        while (p.previewSlot<materialCount) {
            int slot=p.previewSlot;
            if (!thumbnails[slot].empty()) {
                if (p.net.out.size()+header+thumbnails[slot].size()>budget) break;
                sendIcon(p,slot);
            }
            ++p.previewSlot;
        }
        if (p.previewSlot==materialCount) p.net.sendLine("PREVIEWS_OK");
    }
    bool canFly(const Peer& p) const { return p.admin || cfg.allowFlight; }
    bool canTeleport(const Peer& p) const { return p.admin || cfg.allowTeleport; }
    void announceTerrainMarks(Peer& p) {
        if (p.terrainMarksSent || !canTeleport(p)) return;
        for (const char* name : {"Dunes", "Basin"})
            if (world.atlas.count(name)) p.net.sendLine("MARK", name);
        p.terrainMarksSent = true;
    }
    void permissions(Peer& p) {
        p.net.sendLine("FLIGHT", p.admin, p.flying, canFly(p), canTeleport(p));
    }
    void refreshAdmins() {
        bool oldFly = cfg.allowFlight, oldTeleport = cfg.allowTeleport;
        cfg.permissions();
        std::istringstream file(cfg.adminNames());
        admins.clear();
        std::string name;
        while (file >> name)
            if (validName(name))
                admins.insert(name);
        for (auto& peer : players) {
            if (!peer.ready)
                continue;
            bool allowed = admins.count(peer.name) != 0;
            if (allowed == peer.admin && oldFly == cfg.allowFlight && oldTeleport == cfg.allowTeleport)
                continue;
            peer.admin = allowed;
            if (!canFly(peer) && peer.flying) {
                peer.flying = false;
                peer.checkFloor = true;
            }
            permissions(peer);
            announceTerrainMarks(peer);
        }
    }
    void presence(const Peer& p, bool joined) {
        const char* action=joined ? "joined" : "left";
        for (auto& peer:players)
            if (peer.ready && (joined || peer.id!=p.id))
                peer.net.sendLine("PRESENCE",p.label,action);
        console.log(p.label+" "+action+".");
    }
    void join(Peer& p) {
        p.body = world.arrival(p.name, entropy());
        p.stand();
        p.ready = true;
        p.admin = admins.count(p.name) != 0;
        // A new height function needs an explicit handshake. Older clients
        // reject this greeting before predicting movement on the wrong ground.
        p.net.sendLine(world.planet.weathered ? "WELCOME_RELIEF3" : world.planet.regional ? "WELCOME_BASIN" :
                       world.planet.earlyRelief ? "WELCOME_RELIEF" : world.planet.basin ? "WELCOME_RELIEF2" : "WELCOME", protocol,
                       world.planet.seed, world.planet.radius, world.planet.walk, world.planet.sprint,
                       p.body.foot, p.body.axes.x, cfg.tool);
        p.net.sendLine("WORLD", world.planet.ocean, world.planet.hour, world.planet.dayMinutes, world.planet.weather,
                       world.planet.avatars, seconds(), cfg.palette, world.planet.continents, std::quoted(cfg.name), "EDIT", "WEAR", "WOOD", "FLY", p.admin, canFly(p), canTeleport(p),
                       "FURNITURE", p.label, "SPAWN", "FLASH", "TP", "TARGET", "TURN", "UNDO_DELETE", "WILD", "ANALOG", "ADMIN", "TERRAIN", "VOICE", "SNAP", "XRPOSE", "CLIMATE", world.planet.climate, "STYLE", "CAMERA", "TPPOLICY");
        for (auto& row : catalog)
            if (!row.empty())
                p.net.sendLine("ASSET", row);
        sendModel(p);
        snapshot(p);
        presence(p,true);
    }
    size_t blockCount() const {
        return std::count_if(world.blocks.begin(), world.blocks.end(),
                             [](const Block& b) { return b.finish / 2 < tv || building(b.finish/2); });
    }
    void carryTerrainObjects(const std::vector<TerrainMove>& moves) {
        if (moves.empty()) return;
        ++world.revision;
        std::unordered_map<uint32_t,Vec> shifts;
        for (auto move : moves) shifts.emplace(world.blocks[move.index].id,move.shift);
        auto carry = [](Body& body, Vec delta) {
            body.foot = body.foot + delta;
            body.axes = orient(unit(body.foot),body.axes.x);
        };
        // Test the old supports before publishing any new object positions.
        for (auto& peer : players) if (peer.ready) {
            Vec delta;
            if (peer.vehicleId || peer.seatId) {
                auto match = shifts.find(peer.vehicleId ? peer.vehicleId : peer.seatId);
                if (match != shifts.end()) delta = match->second;
            } else if (!peer.flying && peer.body.velocity.length2() < 1.e-10) {
                // A small downward probe identifies the floor under the
                // standing cylinder, independent of the brush's footprint.
                Vec foot = peer.body.foot;
                for (auto move : moves) {
                    const auto& b = world.blocks[move.index];
                    if (b.overlaps(foot-peer.body.axes.y*.06) && !b.overlaps(foot)) {
                        delta = move.shift;
                        break;
                    }
                }
            }
            if (delta.length2() > 0.) {
                carry(peer.body,delta);
                if (peer.inCar && !peer.inFlight())
                    peer.groundedCar.center = peer.groundedCar.center + delta;
                peer.pushed = true;
            }
            // Undo an earlier transform in the new frame. It must not
            // silently undo a terrain lift made by somebody else.
            for (auto& entry : peer.history) if (entry.edited.id) {
                auto match = shifts.find(entry.edited.id);
                if (match == shifts.end()) continue;
                entry.edited.center = entry.edited.center + match->second;
                entry.piece.center = entry.piece.center + match->second;
            }
        }
        for (auto move : moves) {
            auto& b = world.blocks[move.index];
            b.center = b.center + move.shift;
            if (auto it = coasting.find(b.id); it != coasting.end()) {
                carry(it->second.body,move.shift);
                it->second.backup.center = it->second.backup.center + move.shift;
            }
            world.regions.update(b);
            for (auto& peer : players) if (peer.ready)
                peer.stream.change(peer.net,peer.body.foot,b,true);
        }
    }
    // CAMERA is optional and comes after all legacy build arguments. The
    // sender gives only a local offset, never an authoritative world pose.
    static bool readCamera(std::istream& s, std::optional<Vec>& camera) {
        if ((s>>std::ws).eof()) return true;
        std::string tag;
        Vec offset;
        if (!(s>>tag>>offset) || tag!="CAMERA" || !(s>>std::ws).eof()) return false;
        camera=offset;
        return true;
    }
    std::optional<Vec> buildEye(const Peer& p, const std::optional<Vec>& camera) {
        const Vec eye=p.body.eye();
        if (!camera) return eye;
        // Reproduce the desktop follow boom and reject origins behind a wall
        // or underground. Allow five centimetres for movement prediction at
        // the end of the boom, still inside cameraRoom's clearance margin.
        const double length=camera->length();
        if (p.vehicleId || p.seatId || !(length<=24.01)) return {};
        const Vec offset=p.body.axes.world(*camera);
        if (length>.05 && cameraRoom(world.planet,world.blocks,eye,offset/length,length)<length-.05)
            return {};
        return eye+offset;
    }
    void sculpt(Peer& p, TerrainTool tool, Vec point, double radius, uint32_t stroke, std::optional<Vec> camera) {
        if (!p.terrain.ready || p.vehicleId || p.last-p.action < std::chrono::milliseconds(85) ||
            !(tool >= TerrainTool::Raise && tool <= TerrainTool::Flatten &&
              radius >= minBrushRadius && radius <= maxBrushRadius &&
              fabs(point.length()-world.planet.radius) < 500.)) return;
        p.action = p.last;
        if (!cfg.enabled || !cfg.allowClear)
            return p.net.sendLine("NOTE", "Terrain editing is disabled.");
        if (world.terrain.records.size() >= maxTerrainEdits)
            return p.net.sendLine("NOTE", "This world has reached its terrain edit limit.");

        // Authoritative contact and height. Allow a little latency when two
        // builders are at work, but never accept a point through a wall, across
        // the planet, or a flatten height supplied by the sender.
        const Vec up = unit(point);
        const double ground = sample(world.planet,up).height;
        const Vec center = up * (world.planet.radius + ground);
        auto eye=buildEye(p,camera);
        if (!eye) return;
        if (!((center-point).length2() <= 1. &&
              terrainVisibleFrom(p.body,*eye,world.planet,world.blocks,center))) {
            // A bridge roof or overhang can be many metres above the soil.
            // Verify the visible rock from the validated camera, then stamp
            // the underlying height field using only the server's elevation.
            if (!world.planet.weathered) return;
            const Hit hit=pickSurfaceFrom(p.body,*eye,point-*eye,world.planet,world.blocks,editReach);
            if (!hit.valid || !hit.outcrop || !((hit.point-point).length2()<=.01)) return;
        }
        const bool flat = tool == TerrainTool::Flatten;
        double level = flat ? (p.flattenStroke == stroke ? p.flattenLevel : ground) : 0.;
        const TerrainEdit edit{tool,center,radius,level};
        Planet next = world.planet;
        if (!applyTerrain(next,edit)) return;
        auto moves = terrainMoves(world.planet,next,world.blocks,edit,[&](uint32_t id) {
            auto coast = coasting.find(id);
            if (coast != coasting.end())
                return coast->second.body.carMotion.airTicks || coast->second.body.carMotion.tipTicks;
            return pendingParking.count(id) || std::any_of(players.begin(),players.end(),[&](const Peer& driver) {
                return driver.vehicleId == id && driver.inFlight();
            });
        });
        if (!world.terrain.append(edit,world.blocks,moves))
            return p.net.sendLine("NOTE", "Could not save the terrain edit.");
        world.planet.terrain = std::move(next.terrain);
        if (flat) {
            p.flattenStroke = stroke;
            p.flattenLevel = level;
        } else p.flattenStroke.reset();
        for (auto& other : players) if (other.ready) {
            other.checkFloor = true;
            if (other.terrain.ready) other.net.out += world.terrain.records.back();
        }
        carryTerrainObjects(moves);
    }
    void clearPlant(Peer& p, uint64_t id, Vec point, std::optional<Vec> camera) {
        Vec eye=p.body.eye();
        double reach=camera ? editReach : 7.01;
        auto& cleared = world.save.cleared;
        if (!cfg.allowClear || !id || !((point-eye).length2()<=reach*reach) ||
            Clock::now()-p.action < std::chrono::milliseconds(50) || cleared.count(id)) return;
        p.action = Clock::now();
        if (cleared.size() >= maxClearedPlants) {
            p.net.sendLine("NOTE","The world has reached its plant removal limit.");
            return;
        }
        // Never accept an arbitrary cell or a click through a wall. Recreate
        // the requested root from this world's seed at the authoritative pose.
        auto origin=buildEye(p,camera);
        if (!origin) return;
        const Vec delta=point-*origin;
        const double distance=delta.length();
        if (!(distance>.001) || (distance>.035 &&
            pickSurface(world.planet,world.blocks,*origin,delta/distance,distance-.035).valid)) return;
        if (!wildPlant(world.planet,{p.body.axes,p.body.foot},eye,point,{},0.,cleared,id).id) return;
        cleared.insert(id);
        if (!writePlacements(world.blocks,world.nextObject)) {
            cleared.erase(id);
            p.net.sendLine("ERROR","World save failed");
            return;
        }
        p.remember({{},id,point});
        for (auto& other : players)
            if (other.ready) other.net.sendLine("UPROOT",id,point);
    }
    // Undo only the submitting player's accepted edit. A later edit by
    // somebody else, an occupied car or a new obstruction takes priority.
    bool restoreEdit(Peer& p, const BuildUndo& entry) {
        const auto& before=entry.piece;
        const auto& after=entry.edited;
        auto it=std::find_if(world.blocks.begin(),world.blocks.end(),[&](const auto& b){return b.id==before.id;});
        if (it==world.blocks.end() || it->finish!=after.finish || it->paint!=after.paint ||
            it->size!=after.size || (it->stretch-after.stretch).length2()>1.e-14 ||
            (it->center-after.center).length2()>1.e-14 || (it->axes.x-after.axes.x).length2()>1.e-14 ||
            (it->axes.y-after.axes.y).length2()>1.e-14) {
            p.net.sendLine("NOTE","Object changed since your edit.");
            return true; // Stale history must not block older, independent edits.
        }
        if (occupiedVehicle(before.id) || !canBuildAt(before,world.blocks,world.planet) ||
            std::any_of(players.begin(),players.end(),[&](auto& q){return q.ready && before.overlaps(q.body.foot);})) {
            p.net.sendLine("NOTE","Clear the object and try undo again.");
            return false;
        }
        Blocks updated=world.blocks;
        updated[it-world.blocks.begin()]=before;
        if (building(before.finish/2) && !supportsDrivers(updated)) return false;
        if (!writePlacements(updated,world.nextObject)) {
            p.net.sendLine("ERROR","World save failed");
            return false;
        }
        world.blocks.swap(updated);
        ++world.revision;
        world.regions.update(before);
        for (auto& other:players) if (other.ready) {
            other.checkFloor=true;
            other.stream.change(other.net,other.body.foot,before);
        }
        return true;
    }
    void undoBuild(Peer& p) {
        if (p.history.empty()) return;
        auto& last=p.history.back();
        if (last.edited.id) {
            if (!restoreEdit(p,last)) return;
        } else if (last.plant) {
            if (!cfg.allowClear || !world.save.cleared.erase(last.plant)) return;
            if (!writePlacements(world.blocks,world.nextObject)) {
                world.save.cleared.insert(last.plant);
                p.net.sendLine("ERROR","World save failed");
                return;
            }
            for (auto& other : players)
                if (other.ready && other.watchesPlants)
                    other.net.sendLine("RESTORE_PLANT",last.plant,last.point);
        } else {
            auto& b=last.piece;
            int material=b.finish/2;
            // An intentional overlap is part of the original build. Do not
            // restore into a new obstruction, occupied space or a recycled ID.
            bool blocked=!canBuildAt(b,world.blocks,world.planet);
            for (auto& o : world.blocks)
                if (o.id==b.id || (solidsIntersect(b,o) &&
                    std::find(last.contacts.begin(),last.contacts.end(),o.id)==last.contacts.end())) {
                    blocked=true;
                    break;
                }
            // A deleted paving tile can drop everyone onto its underlay.
            // Only step up a shallow floor from that support, and only if
            // the restored position is clear. Never lift through a ceiling.
            std::vector<std::pair<Peer*,Vec>> stepUps;
            for (auto& other : players) {
                if (!other.ready || !b.overlaps(other.body.foot)) continue;
                const Vec foot=other.body.foot, up=unit(foot);
                const double ny=dot(up,b.axes.y), half=b.collisionHalf().y;
                const double above=dot(foot-b.center,b.axes.y);
                if (ny<.99995 || half>.23 || above < -half-.035 || other.flying ||
                    other.vehicleId || other.seatId || (material>=tv && !structural(material))) {
                    blocked=true;
                    break;
                }
                const Vec raised=foot+up*((half-above)/ny+.002);
                if (b.overlaps(raised) || std::any_of(world.blocks.begin(),world.blocks.end(),
                        [&](const Block& o){return o.overlaps(raised);})) {
                    blocked=true;
                    break;
                }
                stepUps.emplace_back(&other,raised);
            }
            if (blocked) {
                p.net.sendLine("NOTE","That spot is occupied. Clear it and try undo again.");
                return;
            }
            Hit h;
            h.preview=b;
            h.valid=h.canPlace=true;
            size_t count=material<tv || building(material) ? blockCount() : world.blocks.size();
            if (world.blocks.size()>=worldObjectLimit || (material>=tv && !assets[material].ready) ||
                (material==4 && cfg.triangles.empty()) || cfg.action(p.id,0,count,h,material,-1,true)!="place") {
                p.net.sendLine("NOTE","Can't restore that object right now.");
                return;
            }
            Blocks updated=world.blocks;
            updated.push_back(b);
            if (!writePlacements(updated,world.nextObject)) {
                p.net.sendLine("ERROR","World save failed");
                return;
            }
            world.blocks.swap(updated);
            ++world.revision;
            world.regions.update(b);
            for (auto& [peer,foot] : stepUps) {
                peer->body.foot=foot;
                peer->body.axes=orient(unit(foot),peer->body.axes.x);
                peer->pushed=true;
            }
            for (auto& other : players)
                if (other.ready) {
                    other.checkFloor=true;
                    other.stream.change(other.net,other.body.foot,b);
                }
        }
        p.history.pop_back();
    }
    // Only the struck panel or its frame can toggle. Recast the same ray
    // the client used, so a request through a wall or on a distant floor
    // of a skyscraper can't operate its entrance.
    void operateDoor(Peer& p, uint32_t id, double yaw, double pitch, bool wantOpen) {
        if (p.vehicleId || p.posture || !p.stream.contains(id) ||
            p.last-p.action<std::chrono::milliseconds(180)) return;
        p.action=p.last;
        auto it=std::find_if(world.blocks.begin(),world.blocks.end(),[id](const Block& b){return b.id==id;});
        if (it==world.blocks.end() || !hasDoor(*it) || !assets[it->finish/2].ready || doorOpen(*it)==wantOpen) return;
        auto hit=aim(p.body,yaw,pitch,world.planet,world.blocks,cfg.size,actionReach);
        if (hit.target!=id || !doorHit(*it,hit.point)) return;
        for (const auto& player:players)
            if (player.ready && !player.sync && doorBlocked(*it,player.body.foot)) return;
        it->finish^=1;
        if (!writePlacements(world.blocks,world.nextObject)) {
            it->finish^=1;
            p.net.sendLine("ERROR","World save failed");
            return;
        }
        ++world.revision;
        world.regions.update(*it);
        for (auto& peer:players)
            if (peer.ready) peer.stream.change(peer.net,peer.body.foot,*it);
    }
    void act(Peer& p, int key, double yaw, double pitch, int material, unsigned paint, bool join,
             uint32_t expectedTarget = 0, std::optional<int> bearing = {}, bool snap = false,
             std::optional<Vec> camera = {}) {
        if (Clock::now() - p.action < std::chrono::milliseconds(50))
            return;
        p.action = Clock::now();
        auto eye=buildEye(p,camera);
        if (!eye) return;
        Hit h;
        if (key==0 && camera) {
            h=aimFrom(p.body,*eye,p.body.axes.forward(yaw,pitch),world.planet,world.blocks,
                      cfg.cell(material),placementReach,material,join,bearing,snap ? cfg.size : 0.);
        } else if (key==1) {
            h=pickSurfaceFrom(p.body,*eye,p.body.axes.forward(yaw,pitch),world.planet,world.blocks,
                              editReach,nullptr,true);
        } else {
            h=aim(p.body,yaw,pitch,world.planet,world.blocks,cfg.cell(material),
                  key==0 ? placementReach : std::max(7.,cfg.reach),key==0 ? material : 0,
                  join,bearing,snap ? cfg.size : 0.);
        }
        // An edit in flight may expose another object along the same ray.
        if (!h.valid || (expectedTarget && h.target != expectedTarget) || occupiedVehicle(h.target))
            return;
        for (auto& other : players)
            if (other.ready && h.preview.overlaps(other.body.foot))
                h.canPlace = false;
        if (key != 0 && h.target)
            for (auto& o : world.blocks)
                if (o.id == h.target)
                    material = o.finish / 2;
        if (key == 2 && expectedTarget && ((!display(material) && !eventRole(material)) ||
            (h.point - p.body.eye()).length2() > actionReach*actionReach)) return;
        if (key == 2 && (h.point - p.body.eye()).length() > cfg.range(material))
            return;
        if (key == 0 && ((material == 4 && cfg.triangles.empty()) ||
                         (material >= tv && !assets[material].ready)))
            return;
        auto worldFull = [&] {
            p.net.sendLine("NOTE", "This placement would exceed the world limit of",
                           std::to_string(worldObjectLimit) + " objects.");
        };
        if (key==0 && h.canPlace && !h.inset && world.blocks.size()>=worldObjectLimit)
            return worldFull();
        std::string cmd = cfg.action(p.id, key, (material < tv || building(material)) ? blockCount() : world.blocks.size(), h, material);
        if (cmd.rfind("full ",0)==0)
            return p.net.sendLine("NOTE", "This world has reached its block limit of", cmd.substr(5) + ".");
        if (cmd == "deny")
            return;
        Blocks updated = world.blocks;
        uint32_t next = world.nextObject;
        Block change{};
        Blocks surround;
        if (cmd == "place" && h.inset) {
            auto wall=std::find_if(updated.begin(),updated.end(),[&](const auto& piece){return piece.id==h.target;});
            if (wall==updated.end() || !wallOpening(*wall,h,&surround) || next>=UINT32_MAX-surround.size()) return;
            if (updated.size()+surround.size()>worldObjectLimit) return worldFull();
            updated.erase(wall);
            for (size_t i=0;i<surround.size();++i) {
                surround[i].id=i==0 ? h.target : next++;
                updated.push_back(surround[i]);
            }
        }
        if (cmd == "place" && h.canPlace && updated.size() < worldObjectLimit && next < UINT32_MAX) {
            change = h.preview;
            change.finish = material * 2 + (eventRole(material)==show::Console);
            change.paint = paint;
            change.id = next++;
            updated.push_back(change);
            if (h.inset && !supportsDrivers(updated)) return;
        } else if (h.target && (cmd == "remove" || cmd == "finish")) {
            auto it =
                std::find_if(updated.begin(), updated.end(), [&](auto& b) { return b.id == h.target; });
            if (it == updated.end())
                return;
            if (cmd == "remove") {
                change = *it;
                updated.erase(it);
                if (building(material) && !supportsDrivers(updated)) return;
            } else {
                if (hasDoor(*it)) return;
                if (it->finish / 2 == 2) {
                    it->finish = 4;
                    it->paint = woodPaint((woodIndex(it->paint) + 1) % woodCount);
                } else
                    it->finish ^= 1;
                change = *it;
            }
        } else
            return;
        // Commit to disk before advertising any mutation.
        if (!writePlacements(updated, next)) {
            console.log("Save failed. No blocks changed.");
            p.net.sendLine("ERROR", "World save failed");
            return;
        }
        world.blocks.swap(updated);
        world.nextObject = next;
        ++world.revision;
        if (h.inset) {
            if (surround.empty()) world.regions.erase(h.target);
            for (const auto& part:surround) world.regions.update(part);
        }
        if (cmd=="remove") {
            world.regions.erase(h.target);
            BuildUndo removed{change};
            for (const auto& o : world.blocks)
                if (solidsIntersect(change,o)) removed.contacts.push_back(o.id);
            p.remember(std::move(removed));
        } else world.regions.update(change);
        for (auto& other : players)
            if (other.ready) {
                if (cmd == "remove") {
                    other.checkFloor = true;
                    other.stream.remove(other.net,h.target);
                } else {
                    if (h.inset) {
                        if (surround.empty()) other.stream.remove(other.net,h.target);
                        for (const auto& part:surround) other.stream.change(other.net,other.body.foot,part);
                        other.checkFloor=true;
                    }
                    other.stream.change(other.net,other.body.foot,change);
                }
            }
    }
    bool edit(Peer& p, uint32_t id, Vec origin, Vec east, Vec up, Vec delta, double angle, double tilt,
              double yaw, double pitch, unsigned paint, int glow, Vec before, Vec after, double oldSize, double newSize,
              std::optional<Vec> camera) {
        if (Clock::now() - p.action < std::chrono::milliseconds(50))
            return false;
        p.action = Clock::now();
        auto eye=buildEye(p,camera);
        if (!eye) return false;
        Hit h=pickSurfaceFrom(p.body,*eye,p.body.axes.forward(yaw,pitch),world.planet,world.blocks,
                              editReach,nullptr,true);
        if (!id || h.target != id || occupiedVehicle(id))
            return false;
        auto it = std::find_if(world.blocks.begin(), world.blocks.end(), [&](auto& o) { return o.id == id; });
        if (it == world.blocks.end() ||
            !((origin - it->center).length2() < 1.e-8 && (east - it->axes.x).length2() < 1.e-8 &&
              (up - it->axes.y).length2() < 1.e-8))
            return false;
        auto change = transformed(*it, delta, angle, tilt);
        if (before.x>0.) {
            if ((it->stretch-before).length2()>1.e-10 || it->prop()) return false;
            change.stretch=after;
        }
        if (oldSize>0.) {
            if (!it->prop() || fabs(it->size-oldSize)>1.e-7) return false;
            change.size=newSize;
        }
        if (paint >= basicPaints && it->finish / 2 != 2)
            return false;
        change.paint = paint;
        if (glow >= 0) {
            if (!change.furniture())
                return false;
            change.finish = (change.finish & ~1) | (glow ? 0 : 1);
        }
        if (paint >= basicPaints && change.finish == 5)
            change.finish = 4;
        if (!change.withinReach(p.body.eye(), editReach) ||
            !canBuildAt(change, world.blocks, world.planet))
            return false;
        for (auto& other : players)
            if (other.ready && change.overlaps(other.body.foot))
                return false;
        h.preview = change;
        h.canPlace = true;
        if (cfg.action(p.id, 3, world.blocks.size(), h, change.finish / 2, glow) != "move")
            return false;
        Blocks updated = world.blocks;
        updated[it - world.blocks.begin()] = change;
        if (building(change.finish/2) && !supportsDrivers(updated)) return false;
        if (!writePlacements(updated, world.nextObject))
            return false;
        p.remember({*it,0,{},{},change});
        world.blocks.swap(updated);
        ++world.revision;
        world.regions.update(change);
        for (auto& other : players)
            if (other.ready) {
                other.checkFloor = true;
                other.stream.change(other.net,other.body.foot,change);
            }
        return true;
    }
    uint32_t transition = 0;
    double normalDay = cfg.planet.dayMinutes > 0 ? cfg.planet.dayMinutes : 45.;
    Clock::time_point lastSwitch{};
    bool savePositions() {
        for (auto& peer : players)
            if (peer.ready)
                world.journal.remember(peer.name, dismountedPosition(peer));
        return saveVehicles() && world.journal.flush();
    }
    void sendEnvironment(Peer& p) {
        std::ostringstream zones;
        zones << std::setprecision(13) << world.fronts.size();
        for (auto& f : world.fronts) zones << ' ' << f.center << ' ' << f.kind;
        // Appended for clients that animate local showers. Older clients
        // read the original count and positions and ignore this suffix.
        if (!world.fronts.empty()) {
            zones << " START";
            for (auto& f : world.fronts) zones << ' ' << f.started;
        }
        p.net.sendLine("ENV", world.planet.hour, world.planet.dayMinutes, world.planet.weather, zones.str());
    }
    void snapshot(Peer& p) {
        if (!world.fronts.empty()) sendEnvironment(p);
        p.terrainMarksSent = false;
        announceTerrainMarks(p);
        for (const auto& entry : world.journal.landmarks)
            p.net.sendLine("MARK", entry.first);
        p.stream.refresh(world.regions,p.net,p.body.foot,true);
        // 48 decimal uint64s plus the prefix fit a 1024-byte protocol line.
        // Batch the initial snapshot only. Live edits arrive one at a time.
        unsigned batch = 0;
        for (auto id : world.save.cleared) {
            if (!batch) p.net.out += "CLEARED";
            p.net.out += ' ';
            p.net.out += std::to_string(id);
            if (++batch == 48) {
                p.net.out += '\n';
                batch = 0;
            }
        }
        if (batch) p.net.out += '\n';
        p.net.sendLine("READY");
    }
    void switchSeed(Peer& actor, uint32_t next, const std::string& name) {
        auto fail = [&](const char* text) { actor.net.sendLine("WORLD_ERROR", text); };
        if (!validWorldName(name)) return fail("Invalid world name.");
        if (name!=cfg.name && fs::exists(home().parent_path()/"worlds"/name))
            return fail("That world name is already in use.");
        if (next == world.planet.seed)
            return fail("Choose a different seed.");
        if (Clock::now() - lastSwitch < std::chrono::seconds(2))
            return fail("Wait a moment before switching planets.");
        lastSwitch = Clock::now();
        if (!savePositions())
            return fail("Could not save player positions.");
        // Build the complete replacement before changing the live world.
        // Never truncate a previous planet or apply late edits to a new seed.
        try {
            auto settings = world.planet;
            settings.seed = next;
            settings.climate = cfg.planet.climate;
            settings.basin = cfg.planet.basin;
            settings.weathered = cfg.planet.weathered;
            WorldState candidate(settings);
            candidate.load(cfg);
            std::map<uint32_t, Body> arrivals;
            for (auto& peer : players)
                if (peer.ready)
                    arrivals[peer.id] = candidate.arrival(peer.name, entropy());
            // Windows will not rename a directory held as the working directory.
            fs::current_path(home());
            bool saved = cfg.saveSeed(world.planet.seed,next,name);
            fs::current_path(home().parent_path()/"worlds"/cfg.name);
            if (!saved)
                return fail("Check world.yaml for changes or write errors.");
            world = std::move(candidate);
            wildlife.reset(cfg.critters);
            pendingParking.clear();
            coasting.clear();
            coastSteps=0;
            cfg.planet.seed = next;
            ++transition;
            if (!transition)
                ++transition;
            for (auto& peer : players) {
                if (!peer.ready)
                    continue;
                peer.sync = transition;
                peer.watchesSpawn = false;
                peer.watchesTeleport = false;
                peer.terrain = {};
                peer.flattenStroke.reset();
                peer.mapRevision = 0;
                peer.seenLights.clear();
                peer.body = arrivals.at(peer.id);
                peer.stand();
                peer.history.clear();
                peer.watchesWild=false;
                peer.seenWild.clear();
                peer.vehicleMoved=false;
                peer.checkFloor = true;
                peer.flying = false;
                peer.seq = 0;
                peer.stride = peer.yaw = peer.pitch = peer.idle = 0;
                peer.credit = 15;
                peer.lastTravel = {};
                peer.net.sendLine(world.planet.weathered ? "PLANET_RELIEF3" : world.planet.regional ? "PLANET_BASIN" :
                                  world.planet.earlyRelief ? "PLANET_RELIEF" : world.planet.basin ? "PLANET_RELIEF2" : "PLANET", transition, next,
                                  peer.body.foot, peer.body.axes.x, world.planet.continents, std::quoted(cfg.name), world.planet.climate);
                snapshot(peer);
            }
            console.log(actor.label + " switched to seed " + std::to_string(next));
        } catch (const std::exception& e) {
            console.log(std::string("Could not load seed: ") + e.what());
            fail("Could not load this seed. Check the server console.");
        }
    }
    // The host console is trusted, including when the list starts empty.
    // In-game calls arrive here only after administer checks live permissions.
    void adminCommand(std::istringstream& input, Peer* caller = nullptr) {
        auto reply = [&](const std::string& text) {
            if (caller) caller->net.sendLine("NOTE", text);
            else console.log(text);
        };
        std::string action, name, extra;
        input >> action;
        if (!caller) refreshAdmins();
        if (_stricmp(action.c_str(),"teleport")==0) {
            if (input >> name) {
                const bool enable = _stricmp(name.c_str(),"on")==0;
                if ((!enable && _stricmp(name.c_str(),"off")!=0) || input >> extra)
                    return reply("Use /admin teleport, /admin teleport on or /admin teleport off.");
                if (!cfg.setTeleport(enable))
                    return reply("Could not update world.yaml. Check the file and try again.");
                // Refresh through the same path as a live edit to world.yaml.
                refreshAdmins();
                if (cfg.allowTeleport != enable)
                    return reply("Check world.yaml. The change could not be verified.");
                if (caller) console.log(caller->label + " set teleportation to " + (enable ? "everyone." : "admins only."));
            }
            return reply(cfg.allowTeleport ? "Teleportation: everyone." : "Teleportation: admins only.");
        }
        if (_stricmp(action.c_str(),"list")==0 && !(input >> extra)) {
            std::vector<std::string> names(admins.begin(), admins.end());
            std::sort(names.begin(), names.end());
            if (names.empty()) return reply("Admins: none");
            std::string line;
            for (const auto& entry : names) {
                // Older clients display at most 80 characters of each NOTE.
                if (line.size() + 2 + entry.size() > 78) {
                    reply(line);
                    line.clear();
                }
                line += (line.empty() ? "Admins: " : ", ") + entry;
            }
            return reply(line);
        }
        bool grant = _stricmp(action.c_str(),"set")==0;
        if ((!grant && _stricmp(action.c_str(),"remove")!=0) ||
            !(input >> name) || !validName(name) || input >> extra)
            return reply("Usage: /admin list, /admin set Name, /admin remove Name, /admin teleport [on|off]");
        if (grant) {
            for (const auto& peer : players) {
                if (!peer.ready || _stricmp(peer.label.c_str(),name.c_str())!=0) continue;
                if (peer.name.empty()) return reply("Guests must choose a username first.");
                if (peer.name != name) return reply("Names are case-sensitive. Use " + peer.name + ".");
            }
        }
        if (admins.count(name) == size_t(grant))
            return reply(name + (grant ? " is already an admin." : " is not an admin."));
        if (!cfg.updateAdmin(name,grant))
            return reply("Could not update admins.yaml. Check the file and try again.");
        refreshAdmins();
        if (admins.count(name) != size_t(grant))
            return reply("Check admins.yaml. The change could not be verified.");
        std::string result = std::string(grant ? "Added admin " : "Removed admin ") + name + ".";
        if (caller) console.log(caller->label + " / " + result);
        reply(result);
    }
    void administer(Peer& p, std::istringstream& input, const std::string& command) {
        const bool pin = command=="SETTP";
        const char* failure = (pin || command=="ADMIN") ? "NOTE" : "WORLD_ERROR";
        if (Clock::now() - p.management < std::chrono::milliseconds(250)) {
            p.net.sendLine(failure, "Wait a moment before applying more changes.");
            return;
        }
        p.management = Clock::now();
        if (p.admin)
            refreshAdmins();
        if (!p.admin) {
            p.net.sendLine(failure, "Administrator access required.");
            return;
        }
        if (command == "ADMIN") return adminCommand(input, &p);
        std::string extra;
        if (command == "SETSPAWN" || pin) {
            Body site=dismountedPosition(p);
            site.axes=orient(site.axes.y,site.axes.world({cos(p.yaw),0,sin(p.yaw)}));
            site.velocity={};
            if (pin) {
                std::string name;
                std::getline(input,name);
                name=travelName(name);
                if (name.empty())
                    return p.net.sendLine("NOTE","Enter a valid destination name.");
                if (_stricmp(name.c_str(),"Spawn")==0)
                    return p.net.sendLine("NOTE","Use /setspawn to change Spawn.");
                auto& pins=world.journal.teleports;
                if (pins.size()>=maxTravelPins && !pins.count(name))
                    return p.net.sendLine("NOTE","The world has reached its teleport limit.");
                if (world.blocked(site.foot))
                    return p.net.sendLine("NOTE","Choose an unobstructed destination.");
                if (!world.journal.setTeleport(name,site))
                    return p.net.sendLine("NOTE","Could not save the destination.");
                for (auto& peer : players)
                    if (peer.ready && peer.watchesTeleport)
                        peer.net.sendLine("TPPIN",site.foot,name);
                return p.net.sendLine("NOTE","Saved teleport",name);
            }
            if (input >> extra || world.blocked(site.foot))
                return p.net.sendLine("WORLD_ERROR","Choose an unobstructed spawn.");
            if (!world.journal.setSpawn(site))
                return p.net.sendLine("WORLD_ERROR","Could not save the spawn point.");
            for (auto& peer : players)
                if (peer.ready && peer.watchesSpawn) peer.net.sendLine("SPAWN",site.foot);
            return p.net.sendLine("SPAWN_OK");
        }
        if (command == "REGENERATE") {
            int64_t current, next;
            if (!(input >> current >> next) || current != world.planet.seed ||
                next < 0 || next > UINT32_MAX)
                p.net.sendLine("WORLD_ERROR", "Invalid seed or planet changed.");
            else {
                std::string name=cfg.name;
                input >> std::ws;
                if (!input.eof() && (!(input >> std::quoted(name)) || input >> extra))
                    return p.net.sendLine("WORLD_ERROR","Invalid world name.");
                switchSeed(p, uint32_t(next),name);
            }
            return;
        }
        int minute, paused, weather;
        if (!(input >> minute >> paused >> weather) || input >> extra || minute < -1 ||
            minute >= 1440 || paused < 0 || paused > 1 || weather < -1 || weather > 5) {
            p.net.sendLine("WORLD_ERROR", "Invalid environment settings.");
            return;
        }
        auto& planet = world.planet;
        double elapsed = seconds();
        double hour = minute < 0 ? localHour(planet,elapsed,p.body.foot) : minute/60.;
        // The clock describes the sun over the prime meridian. A time entered
        // by the host is solar time at the host's server-verified position.
        // Older clients send the previous pause flag with every edit.
        // A time selection always resumes the day. Weather alone never
        // changes the clock, even for hosts using the console to pause.
        if (minute >= 0) {
            planet.dayMinutes = normalDay;
            planet.hour = 0.;
            planet.hour = wrapHour(hour-localHour(planet,elapsed,p.body.foot));
        }
        if (weather >= 0) setWeather(planet,world.fronts,p.body.foot,weather,elapsed);
        for (auto& peer : players)
            if (peer.ready) sendEnvironment(peer);
        p.net.sendLine("WORLD_OK");
        console.log(p.label + " set time to " + std::to_string(int(hour)) +
                    (int(hour*60)%60 < 10 ? ":0" : ":") + std::to_string(int(hour*60)%60) +
                    (planet.dayMinutes == 0 ? " (frozen)" : " (running)") + ", local weather " + std::to_string(weatherChoice(planet,world.fronts,p.body.foot,elapsed)) + ".");
    }
    void vehicleTick(Peer& p,Block* mount,const Motion& m) {
        if (!mount) { leaveVehicle(p); return; }
        if (p.vehicleSeat) return;
        const auto prior=*mount;
        advanceHull(p.body,mount,p.groundedCar,m);
        if ((prior.center-mount->center).length2()>1.e-14 ||
            (prior.axes.x-mount->axes.x).length2()>1.e-14 ||
            (prior.axes.y-mount->axes.y).length2()>1.e-14)
            p.vehicleMoved=vehiclesDirty=true;
        for (auto& rider:players)
            if (rider.vehicleId==p.vehicleId && rider.vehicleSeat) {
                rider.body=p.body;
                rider.groundedCar=p.groundedCar;
                rider.pushed=true;
            }
        // The VISITOR look vector is independent of the replicated car hull.
        // Canoes still use the bow direction to orient their passengers.
        if (p.inCar && m.seq) { p.yaw=m.yaw; p.pitch=m.pitch; }
        else if (!p.inCar) p.yaw=p.pitch=0.;
    }
    bool message(Peer& p, const std::string& line, bool& moved) {
        std::istringstream s(line);
        std::string kind;
        s >> kind;
        p.last = Clock::now();
        if (!p.ready) {
            int version;
            if (kind != "HELLO" || !(s >> version) || version != protocol)
                return false;
            // Admission is serialized on the simulation thread. Preserve
            // exact spelling for saves and admin rights, fold it only here.
            auto occupied = [&](const std::string& label) {
                for (const auto& other : players)
                    if (other.ready && _stricmp(other.label.c_str(), label.c_str()) == 0)
                        return true;
                return false;
            };
            if (s >> p.name) {
                std::string extra;
                if (!validName(p.name) || s >> extra)
                    return false;
                if (occupied(p.name)) {
                    p.net.sendLine("BUSY");
                    p.refused = true;
                    return true;
                }
                p.label = p.name;
            } else {
                // A generated display label never becomes an admin or save key.
                int number = 0;
                do {
                    p.label = "Guest_" + std::to_string(++number);
                } while (occupied(p.label));
            }
            join(p);
            return true;
        }
        if (p.sync && kind != "PING" && kind != "FETCH") {
            uint32_t token;
            if (kind == "SYNC" && s >> token && token == p.sync)
                p.sync = 0;
            return true;
        }
        if (kind == "XRPOSE") {
            std::string packet, extra;
            if (!(s>>packet) || s>>extra) return true;
            if (packet=="ON") {
                if (!p.watchesMotion && !grabbable.empty()) p.net.sendLine("XRGRAB",grabbable);
                p.watchesMotion=true;
                return true;
            }
            if (!world.planet.avatars) return true;
            AvatarMotion pose;
            if (!p.watchesMotion || p.motionCredit<1. || !motion::decode(packet,pose)) return true;
            p.motionCredit-=1.;
            // Only nearby, interested peers need limb updates. Never queue
            // stale poses behind downloads and never trust a sender ID.
            for (auto& other:players)
                if (&other!=&p && other.ready && !other.sync && other.watchesMotion &&
                    other.net.out.size()<4096 && (p.body.foot-other.body.foot).length2()<36.*36.)
                    other.net.sendLine("XRPOSE",p.id,packet);
            return true;
        }
        if (kind == "VOICE") {
            std::string packet, extra;
            if (!(s >> packet) || s >> extra) return true;
            if (packet == "ON" || packet == "OFF") {
                p.voiceEnabled = packet == "ON";
                return true;
            }
            if (!p.voiceEnabled || p.voiceCredit < 1. || !voice::valid(packet)) return true;
            p.voiceCredit -= 1.;
            // Drop late audio instead of building up a backlog behind game traffic.
            for (auto& other : players)
                if (&p != &other && other.ready && !other.sync && other.voiceEnabled &&
                    other.net.out.size() < 4096 &&
                    (p.body.foot - other.body.foot).length2() < voice::range * voice::range)
                    other.net.sendLine("VOICE", p.label, p.body.foot, packet);
            return true;
        }
        if (kind == "CHAT") {
            std::string text;
            std::getline(s, text);
            if (chatText(text).empty()) {
                p.net.sendLine("NOTE", "Invalid chat message.");
                return true;
            }
            if (p.last - p.lastChat < std::chrono::milliseconds(400)) {
                p.net.sendLine("NOTE", "Chat is moving too fast. Try again.");
                return true;
            }
            p.lastChat = p.last;
            console.log("<"+p.label+"> "+text);
            for (auto& other : players)
                if (other.ready)
                    other.net.sendLine("CHAT", p.label, text);
            return true;
        }
        if (kind == "ADMIN" || kind == "ENV" || kind == "REGENERATE" || kind == "SETSPAWN" || kind == "SETTP") {
            administer(p, s, kind);
            if (p.sync) moved = false;
            return true;
        }
        // Check all travel requests here, including pins clicked by older clients.
        if ((kind == "TP" || kind == "TELEPORT" || kind == "GO" || kind == "SAVE") && !canTeleport(p)) {
            p.net.sendLine("NOTE", "Teleportation is disabled.");
            return true;
        }
        if (kind == "TP") {
            std::string name;
            std::getline(s,name);
            publicTravel(p,travelName(name));
            return true;
        }
        // Legacy SAVE writes permanent shared landmarks, just like SETTP.
        if (kind == "SAVE" && !p.admin) {
            p.net.sendLine("NOTE","Administrator access required.");
            return true;
        }
        if (kind == "TELEPORT") {
            double x, y;
            std::string extra;
            if (!(s >> x >> y) || s >> extra || !(x >= 0 && x <= 1 && y >= 0 && y <= 1)) {
                p.net.sendLine("NOTE", "Invalid map position.");
                return true;
            }
            if (Clock::now() - p.lastTravel < std::chrono::milliseconds(500)) {
                p.net.sendLine("NOTE", "Please wait before teleporting again.");
                return true;
            }
            p.lastTravel = Clock::now();
            constexpr double pi = 3.141592653589793;
            double lon = (x - .5) * 2 * pi, theta = y * pi;
            Vec up{sin(theta) * cos(lon), cos(theta), sin(theta) * sin(lon)};
            const auto& planet = world.planet;
            double level = walkRadius(planet, up);
            if (planet.ocean)
                level = std::max(level, planet.radius);
            Body site{northFrame(up), up * level};
            for (int n = 0; n < 48 && world.blocked(site.foot); ++n)
                site.foot = site.foot + up * .25;
            if (world.blocked(site.foot))
                p.net.sendLine("NOTE", "The arrival point is occupied.");
            else
                arrive(p, site, "Teleported");
            return true;
        }
        if (kind == "GO" || kind == "SAVE") {
            std::string name;
            if (!(s >> name) || !validName(name))
                return false;
            travel(p, name, kind == "SAVE");
            return true;
        }
        if (kind == "LOOK") {
            if (!(s >> p.yaw) || !(fabs(p.yaw) < 1000)) return false;
            s >> std::ws;
            return s.eof() || ((s >> p.pitch) && fabs(p.pitch) <= 1.571);
        }
        if (kind=="WATCHWILD") {
            if (!p.watchesWild) {
                std::string capability;
                p.watchesFish=bool(s>>capability) && capability=="FISH";
                p.watchesBiomes=p.watchesFish && bool(s>>capability) && capability=="BIOMES";
                wildlife.subscribe(p);
                sendGrowth(p);
            }
            return true;
        }
        if (kind == "WATCHPLANTS") {
            p.watchesPlants=true;
            return true;
        }
        if (kind == "WATCHTERRAIN") {
            p.terrain.watching = true;
            return true;
        }
        if (kind == "SCULPT") {
            int tool;
            Vec point;
            double radius;
            int64_t stroke;
            std::optional<Vec> camera;
            if ((s >> tool >> point >> radius >> stroke) && readCamera(s,camera) &&
                stroke >= 0 && stroke <= UINT32_MAX)
                sculpt(p, TerrainTool(tool), point, radius, uint32_t(stroke),camera);
            return true;
        }
        if (kind == "WATCHSPAWN") {
            if (!p.watchesSpawn && world.journal.spawnPoint)
                p.net.sendLine("SPAWN",world.journal.spawnPoint->foot);
            p.watchesSpawn = true;
            return true;
        }
        if (kind == "WATCHTP") {
            if (!p.watchesTeleport) {
                for (const auto& [name,site] : world.journal.teleports)
                    p.net.sendLine("TPPIN",site.foot,name);
                p.watchesTeleport = true;
            }
            return true;
        }
        if (kind == "WEAR") {
            int outfit, colors = 0;
            if (!(s >> outfit) || outfit < 0 || outfit > outfitMask) return false;
            // Sending the optional word, even zero, opts this receiver into
            // color snapshots. One-argument clients retain their old layout.
            const bool colored = !(s >> std::ws).eof();
            if (colored && (!(s >> colors) || colors < 0 || uint32_t(colors) > wardrobeMask)) return false;
            Appearance look;
            const bool styled = colored && !(s >> std::ws).eof();
            if (styled && (!(s >> look.bodyType >> look.skinTone >> look.hairColor) ||
                           !look.valid() || !(s >> std::ws).eof())) return false;
            p.look = look;
            p.styleCapable = styled;
            if (!colored && !p.flashCapable) {
                if (outfit > 63) return false;
                if (outfit & 4) outfit |= 64; // older jackets included the pack
            }
            p.outfit = outfit;
            p.wardrobe = uint32_t(colors);
            p.wearCapable = true;
            p.wardrobeCapable = colored;
            return true;
        }
        if (kind == "BOARD") {
            uint32_t id;
            double yaw,pitch;
            int seat=0;
            if (!(s>>id>>yaw>>pitch) || !id || !(fabs(yaw)<=3.142 && fabs(pitch)<=1.571)) return false;
            if (!(s>>std::ws).eof() && (!(s>>seat) || !(s>>std::ws).eof())) return false;
            if (p.vehicleId || p.last-p.action<std::chrono::milliseconds(60)) return true;
            p.action=p.last;
            auto* mount=hull(world.blocks,id);
            if (!mount || seat<0 || seat>=vehicleSeats(mount->finish/2) || occupiedVehicle(id,seat) || !assets[mount->finish/2].ready ||
                !mount->withinReach(p.body.eye(),vehicleReach) ||
                aim(p.body,yaw,pitch,world.planet,world.blocks,cfg.size,vehicleReach).target!=id ||
                !boardable(world.planet,*mount,world.blocks)) return true;
            if (p.flying) { p.flying=false; permissions(p); }
            Vec up=unit(mount->center);
            p.body={orient(up,cross(mount->axes.z,up)),mount->center};
            p.inCar=automobile(mount->finish/2);
            if (p.inCar) p.groundedCar=*mount;
            if (p.inCar) p.body.carMotion=carMotionFor(p.body.axes,mount->axes);
            p.dance=0;
            p.posture=1;
            p.vehicleId=p.seatId=id;
            p.vehicleSeat=seat;
            if (seat) for (auto& other:players)
                if (other.vehicleId==id && !other.vehicleSeat) {
                    p.body=other.body;
                    p.groundedCar=other.groundedCar;
                }
            p.flash=false;
            p.yaw=p.pitch=p.stride=0.;
            p.checkFloor=false;
            moved=true;
            return true;
        }
        if (kind=="RIGHT_CAR") {
            // Use the normal collision-tested end of the rollover. A driver
            // cannot use this to steer in midair, move a level car or fly.
            auto& motion=p.body.carMotion;
            if (p.inCar && !p.vehicleSeat && requestCarRighting(motion)) p.pushed=true;
            return true;
        }
        if (kind=="LIGHTS" || kind=="HORN") {
            auto* car=hull(world.blocks,p.vehicleId);
            if (p.vehicleSeat || !car || !automobile(car->finish/2)) return true;
            if (kind=="LIGHTS") {
                int on;
                if (!(s>>on) || (on!=0 && on!=1)) return false;
                if (p.last-p.lastLights>=std::chrono::milliseconds(120)) {
                    p.headlights=on;
                    p.lastLights=p.last;
                }
            } else if (p.last-p.lastHorn>=std::chrono::milliseconds(650)) {
                p.lastHorn=p.last;
                for (auto& other:players)
                    if (other.ready && other.stream.contains(car->id) &&
                        (other.body.foot-car->center).length2()<90.*90.)
                        other.net.sendLine("HORN",car->center);
            }
            return true;
        }
        if (kind == "ASHORE") {
            if (p.inFlight()) {
                const auto* car=hull(world.blocks,p.vehicleId);
                if (!car || immersion(world.planet,*car)<=0.) return true;
            }
            if (auto* mount=hull(world.blocks,p.vehicleId);
                mount && automobile(mount->finish/2) &&
                (dismountedPosition(p).foot-p.body.foot).length2()<1.e-8)
                return true; // All four sides and the roof are blocked.
            leaveVehicle(p);
            return true;
        }
        if (kind == "DANCE") {
            int style;
            if (!(s >> style) || style<0 || style>3) return false;
            if (!style || (!p.posture && !p.vehicleId && !p.flying && !p.body.swimming(world.planet) &&
                std::any_of(assets.begin(),assets.end(),[](const Asset& a){return a.ready && a.kind==show::Pad;})))
                p.dance=style;
            return true;
        }
        if (kind == "REST") {
            if (p.vehicleId) return true;
            int pose;
            if (!(s >> pose) || pose<0 || pose>3) return false;
            uint32_t requested=0;
            s >> std::ws;
            if (!s.eof()) {
                std::string extra;
                if (pose!=1 || !(s >> requested) || !requested || s >> extra) return false;
            }
            // Never fall back to a neighboring bench on a stale click.
            if (requested && hull(world.blocks,requested)) return true;
            if (p.flying && requested && nearbySeat(p.body.foot,world.blocks,requested).id) {
                p.flying=false;
                p.body.velocity={};
                permissions(p);
            }
            p.dance=0;
            p.posture=p.flying || p.body.swimming(world.planet) ? 0 : pose;
            p.seatId=p.posture==1 ? nearbySeat(p.body.foot,world.blocks,requested).id : 0;
            if (requested && !p.seatId) p.stand();
            if(p.posture) p.flash=false;
            return true;
        }
        if (kind == "FLASH") {
            std::string state, extra;
            if (!(s >> state) || (state != "0" && state != "1") || (s >> extra)) return false;
            // The initial state opts this observer into the extended VISITOR
            // format. Coalesce toggles into the normal nearby-player update.
            p.flashCapable = true;
            p.flash = !p.vehicleId && state == "1";
            if (p.flash && !p.vehicleId) p.stand();
            return true;
        }
        if (kind=="SURVEY") {
            if (p.mapRevision!=world.revision) {
                p.net.out+=world.survey();
                p.mapRevision=world.revision;
            }
            return true;
        }
        if (kind=="PREVIEWS") {
            if (p.previewSlot<0) p.previewSlot=0;
            return true;
        }
        if (kind == "FETCH") {
            int slot;
            std::string digest;
            if (!(s >> slot >> digest) || slot < tv || slot >= materialCount)
                return false;
            if (assets[slot].ready && assets[slot].digest == digest)
                p.requested[slot] = true;
            return true;
        }
        if (kind == "PING") {
            p.net.sendLine("PONG", seconds());
            return true;
        }
        if (kind == "FLY") {
            if (canFly(p)) {
                leaveVehicle(p);
                p.flying = !p.flying;
                p.stand();
                p.body.velocity = {};
                p.body.jumpGrace = p.body.jumpBuffer = 0;
                p.checkFloor = true;
                moved = true;
            }
            permissions(p);
            return true;
        }
        if (kind == "MOVE") {
            Motion m;
            if (!(s >> m.seq >> m.yaw >> m.forward >> m.strafe >> m.sprint) || m.seq != p.seq + 1 ||
                !(fabs(m.yaw)<1000 && fabs(m.forward)<=1 && fabs(m.strafe)<=1) ||
                m.sprint < 0 || m.sprint > 1)
                return false;
            if (!(s >> m.vertical >> m.pitch) || m.vertical < -1 || m.vertical > 1 ||
                !(fabs(m.pitch) <= 1.571))
                return false;
            // Older clients send only vertical and pitch. A held ascent
            // cannot trigger jumps, including on the first tick at the surface.
            s >> std::ws;
            if (!s.eof()) {
                if (!(s >> m.waterJump)) return false;
                p.swimCapable = true;
            }
            m.flying = p.flying;
            // Last analog input may still be in flight when the vehicle
            // disappears. Consume its sequence without walking on foot.
            if (!p.vehicleId && (m.forward!=std::round(m.forward) || m.strafe!=std::round(m.strafe))) {
                m.forward=m.strafe=0.;
                m.vertical=0;
            }
            if (!p.vehicleId && (m.forward || m.strafe || m.vertical)) p.stand();
            p.seq = m.seq;
            moved = true;
            // The input clock can catch up after a network stall, but can never
            // buy more than one second of movement per second over time.
            if (p.credit >= 1) {
                p.credit -= 1;
                if (p.vehicleId) {
                    auto* mount=hull(world.blocks,p.vehicleId);
                    vehicleTick(p,mount,m);
                    return true;
                }
                Vec before = p.body.foot;
                std::vector<Body*> neighbors;
                if (world.planet.avatars && !m.flying && !p.body.swimming(world.planet) && (m.forward || m.strafe))
                    for (auto& peer : players)
                        if (&peer != &p && peer.ready && !peer.flying && !peer.sync && !peer.vehicleId &&
                            (peer.body.foot-before).length2()<5.) neighbors.push_back(&peer.body);
                if (neighbors.empty()) {
                    move(p.body, m, world.planet, world.blocks);
                } else {
                    std::vector<Vec> positions;
                    for (auto* body : neighbors) positions.push_back(body->foot);
                    moveAmong(p.body,m,world.planet,world.blocks,neighbors);
                    size_t i = 0;
                    for (auto& peer : players)
                        if (i<neighbors.size() && &peer.body==neighbors[i]) {
                            if ((positions[i]-peer.body.foot).length2()>1.e-12) peer.pushed=true;
                            ++i;
                        }
                }
                p.checkFloor = false;
                if (p.body.velocity.length2() == 0 || p.body.swimming(world.planet))
                    p.stride = fmod(p.stride + (p.body.foot - before).length() * 2.73, 6.2831853);
                p.yaw = m.yaw;
                p.pitch = m.pitch;
            } else if (!m.flying && !p.vehicleId &&
                       (p.body.swimming(world.planet) ? m.waterJump && p.body.atSurface(world.planet)
                                                      : m.vertical > 0)) {
                // A packet burst can exhaust movement credit. Keep the
                // one-shot press for the next paid tick without moving early.
                p.body.jumpBuffer = Body::bufferTicks;
            }
            return true;
        }
        if (kind == "EDIT") {
            Vec origin, east, up, delta;
            uint32_t id;
            double angle, tilt, yaw, pitch;
            if (!(s >> id >> origin >> east >> up >> delta >> angle >> tilt >> yaw >> pitch) ||
                // An anchored resize can move the center a long way. The
                // original ray and the resulting box must both stay in reach.
                !(std::isfinite(delta.length2()) && fabs(angle) < 7 && fabs(tilt) < 7 &&
                  fabs(yaw) < 1000 && fabs(pitch) < 1.571))
                return false;
            unsigned paint = 0;
            if (!(s >> paint) || paint >= std::size(paints))
                return false;
            int glow = -1;
            s >> std::ws;
            Vec before{},after{};
            double oldSize=0.,newSize=0.;
            if (!s.eof() && s.peek()!='C') {
                if (!(s >> glow) || glow < -2 || glow > 1) return false;
                if (glow==-2) {
                    if (!(s>>oldSize>>newSize>>glow) || glow < -1 || glow>1 ||
                        !(oldSize>=.25 && oldSize<=4. && newSize>=.25 && newSize<=4.)) return false;
                } else if (glow==-1 && (!(s >> before >> after) || !validStretch(before) || !validStretch(after)))
                    return false;
            }
            std::optional<Vec> camera;
            if (!readCamera(s,camera)) return false;
            if (!edit(p,id,origin,east,up,delta,angle,tilt,yaw,pitch,paint,glow,before,after,oldSize,newSize,camera))
                p.net.sendLine("NOTE", "Could not update that object.");
            return true;
        }
        if (kind == "UNDO_DELETE") {
            if (!(s>>std::ws).eof()) return false;
            undoBuild(p);
            return true;
        }
        if (kind == "UPROOT") {
            uint64_t id;
            Vec point;
            std::optional<Vec> camera;
            if (!(s>>id>>point) || !readCamera(s,camera)) return false;
            clearPlant(p,id,point,camera);
            return true;
        }
        if (kind == "DOOR") {
            uint32_t id;
            double yaw,pitch;
            int open;
            if (!(s>>id>>yaw>>pitch>>open) || !id || !(fabs(yaw)<=3.142 && fabs(pitch)<=1.571)
                || (open!=0 && open!=1) || !(s>>std::ws).eof()) return false;
            operateDoor(p,id,yaw,pitch,open!=0);
            return true;
        }
        if (kind == "POWER") {
            uint32_t id;
            double yaw, pitch;
            if (!(s >> id >> yaw >> pitch) || !id || !(fabs(yaw) <= 3.142 && fabs(pitch) <= 1.571)
                || !(s >> std::ws).eof()) return false;
            act(p, 2, yaw, pitch, tv, 0, false, id);
            return true;
        }
        if (kind == "ACT") {
            int key;
            double yaw, pitch;
            if (!(s >> key >> yaw >> pitch) || key < 0 || key > 2 || !(fabs(yaw) < 1000) ||
                !(fabs(pitch) <= 1.571))
                return false;
            int material;
            if (!(s >> material) || material < 0 || material >= materialCount)
                return false;
            unsigned paint = 0;
            bool join = false, snap = false;
            std::optional<int> bearing;
            std::optional<Vec> camera;
            uint32_t expectedTarget = 0;
            s >> std::ws;
            if (!s.eof()) {
                if (key == 1) {
                    if (s.peek()=='T') {
                        std::string option;
                        int64_t id;
                        if (!(s >> option >> id) || option != "TARGET" || id <= 0 || id > UINT32_MAX)
                            return false;
                        expectedTarget = uint32_t(id);
                    }
                    if (!readCamera(s,camera)) return false;
                } else if (key != 0) return false;
                else {
                    std::string option;
                    auto nextOption = [&] {
                        s >> std::ws;
                        option.clear();
                        if (!s.eof()) s >> option;
                    };
                    nextOption();
                    if (material == 2 && option != "TURN" && option != "SNAP" && option != "CAMERA") {
                        // Wood uses a numeric finish in place of JOIN / PAINT.
                        unsigned wood;
                        std::istringstream finish(option);
                        if (!(finish >> wood) || !finish.eof() || wood >= woodCount) return false;
                        paint = woodPaint(wood);
                        nextOption();
                    } else {
                        if (option == "JOIN") {
                            if (!structural(material)) return false;
                            join = true;
                            nextOption();
                        }
                        if (option == "PAINT") {
                            if (!(s >> paint) || paint >= basicPaints) return false;
                            nextOption();
                        }
                    }
                    if (option == "TURN") {
                        int steps;
                        if (join || !(s >> steps) || steps < -12 || steps > 12) return false;
                        bearing = steps;
                        nextOption();
                    }
                    if (option == "SNAP") {
                        if (join) return false;
                        snap = true;
                        nextOption();
                    }
                    if (option == "CAMERA") {
                        Vec offset;
                        if (!(s >> offset)) return false;
                        camera=offset;
                        nextOption();
                    }
                    if (!option.empty()) return false;
                }
                s >> std::ws;
                if (!s.eof()) return false;
            }
            act(p, key, yaw, pitch, material, paint, join, expectedTarget, bearing, snap, camera);
            return true;
        }
        return false;
    }

public:
    Server(Console& output, AssetHost& config) : cfg(config), console(output) {}
    bool start() {
        listener.listenOn(cfg.bind, cfg.port);
        refreshAdmins();
        refreshAssets();
        world.load(cfg);
        auto status = [&]() {
            std::string names;
            for (auto& p : players)
                if (p.ready) names += (names.empty() ? "" : ", ") + p.label;
            console.log(cfg.name + "   |   Seed " + std::to_string(world.planet.seed) + "   |   " +
                        std::to_string(world.blocks.size()) + " objects   |   TCP " + std::to_string(cfg.port));
            console.log(names.empty() ? "No players connected." : "Online: " + names);
        };
        console.log("Skybox 0.19.0 is listening on " + cfg.bind + ":" + std::to_string(cfg.port));
        status();
        bool restart = false;
        auto previous = Clock::now(), seen = previous, saved = previous, lastAdmins = previous;
        while (running) {
            auto cmd = console.command();
            if (cmd == "status" || cmd == "players") {
                status();
            } else if (cmd == "admin" || cmd.rfind("admin ",0)==0) {
                std::istringstream input(cmd.substr(5));
                adminCommand(input);
            } else if (cmd == "clock pause" || cmd == "clock resume") {
                auto& p = world.planet;
                const double t = seconds(), current = hourAt(p,t);
                p.dayMinutes = cmd == "clock pause" ? 0. : normalDay;
                p.hour = 0.;
                p.hour = wrapHour(current-hourAt(p,t));
                for (auto& peer : players) if (peer.ready) sendEnvironment(peer);
                console.log(p.dayMinutes ? "Clock running." : "Clock paused.");
            } else if (cmd == "quit" || cmd == "restart") {
                if (savePositions()) {
                    restart = cmd == "restart";
                    break;
                }
                console.log("Cannot save positions. Check the world data folder and try again.");
            }
            auto now = Clock::now();
            if (now - lastAdmins > std::chrono::seconds(1)) {
                pruneForecasts(world.fronts,seconds());
                refreshAdmins();
                refreshAssets();
                lastAdmins = now;
            }
            double steps = std::chrono::duration<double>(now - previous).count() / tick;
            previous = now;
            advanceCoasting(steps);
            wildlife.tickNear(seconds(),world.planet,world.blocks,players,world.save.cleared);
            sockaddr_in address{};
            int size = sizeof address;
            SOCKET s = accept(listener.sock, (sockaddr*)&address, &size);
            if (s != INVALID_SOCKET) {
                if (players.size() >= size_t(cfg.maxPlayers))
                    closesocket(s);
                else {
                    Peer& p = players.emplace_back();
                    p.id = nextPlayer++;
                    p.net.adopt(s);
                    // Report a connection once the handshake succeeds.
                }
            }
            if (now - seen > std::chrono::milliseconds(112)) {
                seen = now;
                // Send only explicit light changes on cars the observer has
                // loaded. New arrivals also see an already moving driver's lights.
                for (auto& observer : players) if (observer.ready) {
                    for (auto& driver : players)
                        if (driver.vehicleId && driver.headlights>=0 && observer.stream.contains(driver.vehicleId)) {
                            auto [it,fresh]=observer.seenLights.try_emplace(driver.vehicleId,driver.headlights);
                            if (fresh || it->second!=driver.headlights) {
                                it->second=driver.headlights;
                                observer.net.sendLine("LIGHTS",driver.vehicleId,driver.headlights);
                            }
                        }
                    for (auto it=observer.seenLights.begin();it!=observer.seenLights.end();) {
                        if (!observer.stream.contains(it->first)) it=observer.seenLights.erase(it);
                        else if (std::none_of(players.begin(),players.end(),
                                 [&](const Peer& d){return d.vehicleId==it->first && d.headlights>=0;})) {
                            observer.net.sendLine("LIGHTS",it->first,-1);
                            it=observer.seenLights.erase(it);
                        } else ++it;
                    }
                }
                for (auto& p : players)
                    if (p.seatId && !p.vehicleId && !nearbySeat(p.body.foot,world.blocks,p.seatId).id) p.stand();
                for (auto& player : players)
                    if (world.planet.avatars && player.ready) {
                        for (auto& other : players)
                            if (other.ready && other.id != player.id &&
                                (other.body.foot - player.body.foot).length2() < 180. * 180.) {
                                std::string gear;
                                if (player.wardrobeCapable)
                                    gear = std::to_string(visitorGear(other.outfit, other.wardrobe) |
                                        (uint64_t(player.styleCapable ? other.look.code() : 0) << appearanceShift));
                                else if (player.wearCapable || player.flashCapable)
                                    gear = std::to_string(player.flashCapable ? other.outfit : other.outfit&63);
                                if (player.flashCapable) {
                                    gear += other.flash ? " 1 " : " 0 ";
                                    gear += std::to_string(other.posture);
                                    if (other.seatId) gear += " " + std::to_string(other.seatId);
                                    if (other.vehicleSeat) gear += " " + std::to_string(other.vehicleSeat);
                                    // Only standing poses need a swim flag. A flying player
                                    // or someone launching out of the water can be submerged.
                                    if (player.swimCapable && !other.posture)
                                        gear += (!other.vehicleId && !other.flying && other.body.swimming(world.planet))
                                            ? " 1" : " 0";
                                    if (player.swimCapable && !other.posture && other.dance)
                                        gear += " " + std::to_string(other.dance);
                                }
                                player.net.sendLine("VISITOR", other.id, other.body.foot,
                                                    other.vehicleId && (!other.inCar || other.vehicleSeat) ? other.body.axes.forward(0.) :
                                                        other.body.axes.forward(other.yaw, other.pitch), other.stride,
                                                    other.label, gear);
                            }
                    }
            }
            if (now - saved > std::chrono::seconds(3)) {
                for (auto& player : players)
                    if (player.ready)
                        world.journal.remember(player.name, dismountedPosition(player));
                saveVehicles();
                world.journal.flush();
                saved = now;
            }
            players.remove_if([&](Peer& p) {
                p.credit = std::min(30., p.credit + steps);
                // 50 voice packets per second with up to 120 ms of network jitter.
                p.motionCredit = std::min(3., p.motionCredit + steps * tick * 25.);
                p.voiceCredit = std::min(6., p.voiceCredit + steps * tick * 50.);
                bool moved = false;
                // Use the same bounded queue while a join snapshot drains across ticks.
                constexpr size_t snapshotLimit=8 * 1024 * 1024;
                bool ok = p.net.pump(snapshotLimit) && now - p.last < std::chrono::seconds(p.ready ? 30 : 6);
                std::string line;
                // First connection to a full catalogue can enqueue over 100 FETCH
                // requests at once. Keep the per-pass budget and service any
                // remaining complete lines on the next pass of the server loop.
                for (int n = 0; n < 100 && ok && !p.refused && p.net.line(line); ++n)
                    ok = message(p, line, moved);
                // Clients predict active ticks. Take over gravity if input stops,
                // including while a menu is open or another player removes a floor.
                p.idle = moved ? 0. : std::min(12., p.idle + steps);
                if (ok && p.ready && !p.sync && !moved && !p.flying && !p.vehicleId && !p.body.swimming(world.planet) &&
                    (p.checkFloor || p.body.jumpBuffer || p.body.velocity.length2() > 0)) {
                    while (p.idle >= 7. && p.credit >= 1.) {
                        Vec before = p.body.foot;
                        move(p.body, {}, world.planet, world.blocks);
                        p.checkFloor = false;
                        p.idle -= 1.;
                        if ((before - p.body.foot).length2() > 1.e-16) {
                            moved = true;
                            p.credit -= 1.;
                        }
                        if (!p.body.velocity.length2())
                            break;
                    }
                }
                // Finish a jump or rollover even when the driver opens a
                // menu or misses a packet. Charge the same movement budget.
                if (ok && p.ready && !p.sync && !moved && !p.vehicleSeat) {
                    // After a brief input gap a rolling car coasts to a stop.
                    // Keep the same budget as client movement for catch-up.
                    while (p.inCar && (p.inFlight() || p.body.velocity.length2()>0. ||
                           wheelSlip(p.body.carMotion.pitch,p.body.carMotion.roll)>.15) &&
                           p.idle>=(p.inFlight() ? 7. : 11.) && p.credit>=1.) {
                        --p.idle;
                        --p.credit;
                        vehicleTick(p,hull(world.blocks,p.vehicleId),{});
                        moved=true;
                    }
                }
                if (p.vehicleMoved && now-p.lastVehicleUpdate>=std::chrono::milliseconds(65)) sendVehicle(p);
                if (ok && (moved || p.pushed)) {
                    if (p.inCar) {
                        const auto& motion=p.body.carMotion;
                        p.net.sendLine("POSE",p.seq,p.body.foot,p.body.axes.x,p.body.velocity,0,0,
                            p.vehicleId,p.vehicleSeat,motion.airTicks,motion.tipTicks,motion.pitch,motion.roll);
                    } else if (p.vehicleSeat)
                        p.net.sendLine("POSE",p.seq,p.body.foot,p.body.axes.x,p.body.velocity,0,0,p.vehicleId,p.vehicleSeat);
                    else if (p.vehicleId)
                        p.net.sendLine("POSE",p.seq,p.body.foot,p.body.axes.x,p.body.velocity,0,0,p.vehicleId);
                    else
                        p.net.sendLine("POSE", p.seq, p.body.foot, p.body.axes.x, p.body.velocity,
                                       p.body.jumpGrace, p.body.jumpBuffer);
                    p.pushed = false;
                }
                if (ok) {
                    if (p.ready) {
                        p.terrain.pump(world.terrain,p.net);
                        p.stream.pump(world.regions,p.net,p.body.foot);
                    }
                    sendVisuals(p);
                    // The initial catalogue and cleared-plant IDs still share this queue.
                    ok = p.net.pump(snapshotLimit) && !(p.refused && p.net.out.empty());
                }
                if (!ok && p.ready) {
                    leaveVehicle(p);
                    world.journal.remember(p.name, p.body);
                    world.journal.flush();
                    presence(p,false);
                }
                return !ok;
            });
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
        }
        savePositions();
        console.log(restart ? "Saved. Restarting..." : "Saved. Shutting down...");
        for (auto& p : players)
            if (p.ready) {
                console.log(p.label + (restart ? " left for restart." : " left for shutdown."));
                p.net.sendLine(restart ? "RESTART" : "SHUTDOWN");
                p.net.pump();
            }
        return restart;
    }
};
} // namespace skybox

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR args, int) {
    using namespace skybox;
    if (std::wstring(args) == L"--console") return Console::viewer();
    bool headless = std::wstring(args) == L"--headless";
    try {
        Console console(headless);
        fs::current_path(home());
        SetConsoleCtrlHandler(handleClose, TRUE);
        Network network;
        while (running) {
            try {
                assets = {};
                fs::current_path(home());
                AssetHost config;
                if (config.name.empty()) {
                    std::string chosen = headless ? "Skybox" : "";
                    if (!headless) console.log("What would you like to name your world?");
                    while (running && chosen.empty()) {
                        chosen=console.input();
                        if (chosen=="quit") { running=false; break; }
                        if (chosen=="restart") { chosen.clear(); console.log("Enter a world name"); }
                        if (!chosen.empty() && !validWorldName(chosen)) {
                            console.log("Use 1 to 32 letters, numbers, spaces, hyphens or underscores.");
                            chosen.clear();
                        }
                        Sleep(25);
                    }
                    if (!running) break;
                    // Existing installations keep a backup in world/data.
                    auto target=home().parent_path()/"worlds"/chosen;
                    fs::create_directories(target);
                    auto legacy=home().parent_path()/"world"/"data";
                    if (fs::exists(legacy) && !fs::exists(target/"data"))
                        fs::copy(legacy,target/"data",fs::copy_options::recursive);
                    if (!config.saveSeed(config.planet.seed,config.planet.seed,chosen))
                        throw std::runtime_error("Could not save the world name.");
                }
                auto folder=home().parent_path()/"worlds"/config.name;
                fs::create_directories(folder/"data");
                fs::current_path(folder);
                Server server(console,config);
                if (!server.start())
                    break;
            } catch (const std::exception& e) {
                console.log(std::string("Server error: ") + e.what());
                if (headless) return 1;
                console.show();
                while (running) {
                    auto command = console.command();
                    if (command == "restart") break;
                    if (command == "quit") return 1;
                    Sleep(50);
                }
            }
        }
        finished = true;
    } catch (const std::exception& e) {
        finished = true;
        if (!headless) MessageBoxA(nullptr, e.what(), "Skybox Server", MB_OK | MB_ICONERROR);
        return 1;
    }
    return 0;
}
