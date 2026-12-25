#include "assets.hpp"
#include "client/mesh.hpp"
#include "environment.hpp"
#include "console.hpp"
#include "journal.hpp"
#include <chrono>
#include <fstream>
#include <iostream>
#include <list>
#include <random>
#include <thread>
#include <unordered_set>
#include <atomic>

namespace skybox {
using Clock = std::chrono::steady_clock;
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
        if (!(in >> magic >> count >> next) || magic != "OWB1" || count > 16384 || !next)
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
    bool write(const Blocks& blocks, uint32_t next) {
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
        out.close();
        return out && MoveFileExW(temp.c_str(), path.c_str(),
                                  MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    }
};
struct Peer {
    Channel net;
    // A client requests only the visuals missing from its content cache.
    std::array<size_t, materialCount> offsets{};
    std::array<bool, materialCount> requested{};
    void sendBlock(const Block& b) {
        if (b.stretched())
            net.sendLine("BLOCK", b, b.paint, b.stretch);
        else if (b.paint)
            net.sendLine("BLOCK", b, b.paint);
        else
            net.sendLine("BLOCK", b);
    }
    Body body;
    std::string name, label;
    bool refused = false;
    double yaw = 0, pitch = 0, stride = 0;
    Clock::time_point lastTravel{};
    uint32_t id = 0, seq = 0, sync = 0;
    Clock::time_point management{}, lastChat{};
    int outfit = 126;
    uint32_t wardrobe = 0;
    bool wearCapable = false, wardrobeCapable = false;
    bool flashCapable = false, flash = false;
    bool swimCapable = false;
    int posture = 0;
    uint32_t seatId = 0;
    uint32_t vehicleId = 0;
    bool vehicleMoved = false;
    Clock::time_point lastVehicleUpdate{};
    void stand() { posture=0; seatId=vehicleId=0; }
    bool watchesSpawn = false, admin = false, flying = false;
    double credit = 15;
    bool ready = false, checkFloor = true, pushed = false;
    double idle = 0;
    Clock::time_point last = Clock::now(), action{};
};

struct WorldState {
    Planet planet;
    Forecasts fronts;
    Blocks blocks;
    Save save;
    Journal journal;
    uint32_t nextObject = 1;
    std::map<std::string, Body> atlas;
    explicit WorldState(Planet p) : planet(savedTerrain(p)), save(planet) {}
    void load(const AssetHost& cfg) {
        save.read(blocks, nextObject);
        journal.load(planet);
        for (int i = 0; i < 6; ++i)
            atlas[locations[i]] = destination(planet, Region(i));
        starterPier(cfg);
    }
    bool blocked(Vec at) const {
        for (auto& o : blocks)
            if (o.overlaps(at))
                return true;
        return false;
    }
    Body arrival(const std::string& name, uint32_t entropy) const {
        Body body;
        // An upland terrain revision may raise the ground beneath a save.
        // Resolve it before sending the first pose, keeping the same location.
        auto supported = [&](Body& site) {
            Vec up = unit(site.foot);
            double floor = walkRadius(planet,up);
            if (site.foot.length() < floor)
                site.foot = up*floor;
            return !blocked(site.foot);
        };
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
        if (!save.write(blocks, nextObject))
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
        if (world.atlas.count(name))
            site = world.atlas.at(name);
        else if (world.journal.landmarks.count(name))
            site = world.journal.landmarks.at(name);
        else {
            p.net.sendLine("NOTE", "Unknown destination");
            return;
        }
        if (world.blocked(site.foot)) {
            p.net.sendLine("NOTE", "The arrival point is occupied.");
            return;
        }
        arrive(p, site, name);
    }
    bool vehiclesDirty = false;
    bool saveVehicles() {
        if (vehiclesDirty && !world.save.write(world.blocks,world.nextObject)) {
            console.log("Vehicle checkpoint failed. Will retry.");
            return false;
        }
        vehiclesDirty=false;
        return true;
    }
    bool occupiedVehicle(uint32_t id) const {
        return id && std::any_of(players.begin(),players.end(),
            [&](const Peer& peer){return peer.vehicleId==id;});
    }
    bool supportsDrivers(const Blocks& changed) {
        // A bridge can be edited while occupied, provided the wheels can
        // still settle. Never strand a driver over a deleted stretch of road.
        for (const auto& peer : players) {
            if (!peer.vehicleId) continue;
            auto* car = hull(world.blocks, peer.vehicleId);
            if (car && automobile(car->finish/2) && !boardable(world.planet, *car, changed))
                return false;
        }
        return true;
    }
    void sendVehicle(Peer& p, bool final = false) {
        if (!p.vehicleId || (!p.vehicleMoved && !final)) return;
        if (auto* mount=hull(world.blocks,p.vehicleId)) {
            // The driver uses POSE during motion, but also needs the last
            // exact transform before dismounting or teleporting elsewhere.
            if (final) p.sendBlock(*mount);
            if (p.vehicleMoved)
                for (auto& other:players)
                    if (other.ready && &other!=&p) other.sendBlock(*mount);
        }
        p.vehicleMoved=false;
        p.lastVehicleUpdate=Clock::now();
    }
    Body dismountedPosition(const Peer& p) {
        Body result=p.body;
        if (p.vehicleId)
            if (auto* mount=hull(world.blocks,p.vehicleId))
                land(result,*mount,world.planet,world.blocks);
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
        site.velocity = {};
        site.jumpGrace = site.jumpBuffer = 0;
        p.body = site;
        p.stand();
        p.checkFloor = true;
        p.yaw = p.pitch = p.stride = 0;
        world.journal.remember(p.name, p.body);
        world.journal.flush();
        p.net.sendLine("ARRIVE", site.foot, site.axes.x, name);
    }
    std::unordered_set<std::string> admins;
    std::array<std::string, materialCount> catalog, payloads, thumbnails;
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
    void refreshAssets() {
        const auto oldTool = cfg.tool, oldPalette = cfg.palette;
        auto update = cfg.scanAssets();
        std::istringstream diagnostics(cfg.diagnostics());
        std::string text;
        while (std::getline(diagnostics,text)) console.log(text);
        if (update.empty()) return;
        for (int slot=0; slot<materialCount; ++slot) {
            auto icon=cfg.payload(slot,true);
            if (icon==thumbnails[slot]) continue;
            thumbnails[slot]=std::move(icon);
            for (auto& peer : players)
                if (peer.ready) sendIcon(peer,slot);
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
        while (std::getline(rows, row)) {
            std::istringstream fields(row);
            int slot;
            Asset a;
            if (!(fields >> slot >> a.kind >> a.half >> a.color >> a.bytes >> a.digest) ||
                slot < tv || slot >= materialCount || a.kind<0 || a.kind>24)
                throw std::runtime_error("Invalid object catalog");
            if (catalog[slot] == row)
                continue;
            std::getline(fields >> std::ws, a.name);
            payloads[slot] = a.bytes ? cfg.payload(slot) : "";
            if (payloads[slot].size() != a.bytes)
                throw std::runtime_error("Missing object data");
            a.ready = a.bytes > 0;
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
    }
    void sendVisuals(Peer& p) {
        // Bound the queue for slow connections. Control messages and positions
        // can be interleaved between these length-prefixed binary fragments.
        // Fill a single bounded batch, so each tiny foliage recipe doesn't
        // consume an entire server tick. Leave queued control traffic first.
        constexpr size_t budget=64*1024, header=48;
        if (!p.ready || p.net.out.size()>=budget) return;
        for (int slot=tv; slot<materialCount && p.net.out.size()+header<budget; ++slot) {
            if (!p.requested[slot]) continue;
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
    }
    bool canFly(const Peer& p) const { return p.admin || cfg.allowFlight; }
    bool canTeleport(const Peer& p) const { return p.admin || cfg.allowTeleport; }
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
        p.net.sendLine("WELCOME", protocol, world.planet.seed, world.planet.radius, world.planet.walk, world.planet.sprint,
                       p.body.foot, p.body.axes.x, cfg.tool);
        p.net.sendLine("WORLD", world.planet.ocean, world.planet.hour, world.planet.dayMinutes, world.planet.weather,
                       world.planet.avatars, seconds(), cfg.palette, world.planet.continents, std::quoted(cfg.name), "EDIT", "WEAR", "WOOD", "FLY", p.admin, canFly(p), canTeleport(p),
                       "FURNITURE", p.label, "SPAWN", "FLASH");
        for (int slot=0; slot<materialCount; ++slot)
            if (!thumbnails[slot].empty()) sendIcon(p,slot);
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
    void clearPlant(Peer& p, uint64_t id, Vec point) {
        Vec eye = p.body.eye(), delta = point-eye;
        double distance = delta.length();
        auto& cleared = world.save.cleared;
        if (!cfg.allowClear || !id || !(distance>.001 && distance<=7.01) ||
            Clock::now()-p.action < std::chrono::milliseconds(50) || cleared.count(id)) return;
        p.action = Clock::now();
        if (cleared.size() >= maxClearedPlants) {
            p.net.sendLine("NOTE","The world has reached its plant removal limit.");
            return;
        }
        // Never accept an arbitrary cell or a click through a wall. Recreate
        // the requested root from this world's seed at the authoritative pose.
        Vec ray=p.body.axes.local(delta/distance);
        Hit wall=aim(p.body,atan2(ray.x,-ray.z),asin(std::clamp(ray.y,-1.,1.)),
                     world.planet,world.blocks,cfg.size,distance);
        if (wall.valid && (wall.point-eye).length()+.035<distance) return;
        if (!wildPlant(world.planet,{p.body.axes,p.body.foot},eye,point,{},0.,cleared,id).id) return;
        cleared.insert(id);
        if (!world.save.write(world.blocks,world.nextObject)) {
            cleared.erase(id);
            p.net.sendLine("ERROR","World save failed");
            return;
        }
        for (auto& other : players)
            if (other.ready) other.net.sendLine("UPROOT",id,point);
    }
    void act(Peer& p, int key, double yaw, double pitch, int material, unsigned paint, bool join, uint32_t powerTarget = 0) {
        if (Clock::now() - p.action < std::chrono::milliseconds(50))
            return;
        p.action = Clock::now();
        Hit h = aim(p.body, yaw, pitch, world.planet, world.blocks, cfg.cell(material),
                    key == 0 ? cfg.range(material) : std::max(7., cfg.reach), key==0 ? material : 0, join);
        if (!h.valid || occupiedVehicle(h.target))
            return;
        for (auto& other : players)
            if (other.ready && h.preview.overlaps(other.body.foot))
                h.canPlace = false;
        if (key != 0 && h.target)
            for (auto& o : world.blocks)
                if (o.id == h.target)
                    material = o.finish / 2;
        if (powerTarget && (h.target != powerTarget || !display(material) ||
                            (h.point - p.body.eye()).length2() > 9.)) return;
        if (key != 0 && (h.point - p.body.eye()).length() > cfg.range(material))
            return;
        if (key == 0 && ((material == 4 && cfg.triangles.empty()) ||
                         (material >= tv && !assets[material].ready)))
            return;
        std::string cmd = cfg.action(p.id, key, (material < tv || building(material)) ? blockCount() : world.blocks.size(), h, material);
        if (cmd == "deny")
            return;
        Blocks updated = world.blocks;
        uint32_t next = world.nextObject;
        Block change{};
        if (cmd == "place" && h.canPlace && world.blocks.size() < 16384 && next < UINT32_MAX) {
            change = h.preview;
            change.finish = material * 2;
            change.paint = paint;
            change.id = next++;
            updated.push_back(change);
        } else if (h.target && (cmd == "remove" || cmd == "finish")) {
            auto it =
                std::find_if(updated.begin(), updated.end(), [&](auto& b) { return b.id == h.target; });
            if (it == updated.end())
                return;
            if (cmd == "remove") {
                updated.erase(it);
                if (building(material) && !supportsDrivers(updated)) return;
            } else {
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
        if (!world.save.write(updated, next)) {
            console.log("Save failed. No blocks changed.");
            p.net.sendLine("ERROR", "World save failed");
            return;
        }
        world.blocks.swap(updated);
        world.nextObject = next;
        for (auto& other : players)
            if (other.ready) {
                if (cmd == "remove") {
                    other.checkFloor = true;
                    other.net.sendLine("DELETE", h.target);
                } else
                    other.sendBlock(change);
            }
    }
    bool edit(Peer& p, uint32_t id, Vec origin, Vec east, Vec up, Vec delta, double angle, double tilt,
              double yaw, double pitch, unsigned paint, int glow, Vec before, Vec after) {
        if (Clock::now() - p.action < std::chrono::milliseconds(50))
            return false;
        p.action = Clock::now();
        Hit h = aim(p.body, yaw, pitch, world.planet, world.blocks, cfg.size, std::max(7., cfg.reach));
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
        if (!change.withinReach(p.body.eye(), cfg.range(change.finish / 2)) ||
            !canFit(change, world.blocks, world.planet))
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
        if (!world.save.write(updated, world.nextObject))
            return false;
        world.blocks.swap(updated);
        for (auto& other : players)
            if (other.ready) {
                other.checkFloor = true;
                other.sendBlock(change);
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
        for (const auto& entry : world.journal.landmarks)
            p.net.sendLine("MARK", entry.first);
        for (const auto& b : world.blocks)
            p.sendBlock(b);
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
            cfg.planet.seed = next;
            ++transition;
            if (!transition)
                ++transition;
            for (auto& peer : players) {
                if (!peer.ready)
                    continue;
                peer.sync = transition;
                peer.watchesSpawn = false;
                peer.body = arrivals.at(peer.id);
                peer.stand();
                peer.vehicleMoved=false;
                peer.checkFloor = true;
                peer.flying = false;
                peer.seq = 0;
                peer.stride = peer.yaw = peer.pitch = peer.idle = 0;
                peer.credit = 15;
                peer.lastTravel = {};
                peer.net.sendLine("PLANET", transition, next, peer.body.foot, peer.body.axes.x, world.planet.continents, std::quoted(cfg.name));
                snapshot(peer);
            }
            console.log(actor.label + " switched to seed " + std::to_string(next));
        } catch (const std::exception& e) {
            console.log(std::string("Could not load seed: ") + e.what());
            fail("Could not load this seed. Check the server console.");
        }
    }
    void administer(Peer& p, std::istringstream& input, const std::string& command) {
        if (Clock::now() - p.management < std::chrono::milliseconds(250)) {
            p.net.sendLine("WORLD_ERROR", "Wait a moment before applying more changes.");
            return;
        }
        p.management = Clock::now();
        if (p.admin)
            refreshAdmins();
        if (!p.admin) {
            p.net.sendLine("WORLD_ERROR", "Administrator access required.");
            return;
        }
        std::string extra;
        if (command == "SETSPAWN") {
            Body site=dismountedPosition(p);
            site.axes=orient(site.axes.y,site.axes.world({cos(p.yaw),0,sin(p.yaw)}));
            site.velocity={};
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
        if (minute >= 0 || (planet.dayMinutes == 0) != bool(paused)) {
            planet.dayMinutes = paused ? 0. : normalDay;
            planet.hour = 0.;
            planet.hour = wrapHour(hour-localHour(planet,elapsed,p.body.foot));
        }
        if (weather >= 0) setWeather(planet,world.fronts,p.body.foot,weather,elapsed);
        for (auto& peer : players)
            if (peer.ready) sendEnvironment(peer);
        p.net.sendLine("WORLD_OK");
        console.log(p.label + " set time to " + std::to_string(int(hour)) +
                    (int(hour*60)%60 < 10 ? ":0" : ":") + std::to_string(int(hour*60)%60) +
                    (paused ? " (frozen)" : " (running)") + ", local weather " + std::to_string(weatherChoice(planet,world.fronts,p.body.foot,elapsed)) + ".");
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
        if (kind == "ENV" || kind == "REGENERATE" || kind == "SETSPAWN") {
            administer(p, s, kind);
            if (p.sync) moved = false;
            return true;
        }
        if (kind == "TELEPORT") {
            double x, y;
            std::string extra;
            if (!canTeleport(p)) {
                p.net.sendLine("NOTE", "Teleportation is disabled.");
                return true;
            }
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
        if (kind == "WATCHSPAWN") {
            if (!p.watchesSpawn && world.journal.spawnPoint)
                p.net.sendLine("SPAWN",world.journal.spawnPoint->foot);
            p.watchesSpawn = true;
            return true;
        }
        if (kind == "WEAR") {
            int outfit, colors = 0;
            if (!(s >> outfit) || outfit < 0 || outfit > outfitMask) return false;
            // Sending the optional word, even zero, opts this receiver into
            // color snapshots. One-argument clients retain their old layout.
            const bool colored = !(s >> std::ws).eof();
            if (colored && (!(s >> colors) || colors < 0 || uint32_t(colors) > wardrobeMask ||
                            !(s >> std::ws).eof())) return false;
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
            if (!(s>>id>>yaw>>pitch) || !id || !(fabs(yaw)<=3.142 && fabs(pitch)<=1.571)
                || !(s>>std::ws).eof()) return false;
            if (p.vehicleId || p.flying || p.last-p.action<std::chrono::milliseconds(60)) return true;
            p.action=p.last;
            auto* mount=hull(world.blocks,id);
            if (!mount || occupiedVehicle(id) || !assets[mount->finish/2].ready ||
                !mount->withinReach(p.body.eye(),3.) ||
                aim(p.body,yaw,pitch,world.planet,world.blocks,cfg.size,3.).target!=id ||
                !boardable(world.planet,*mount,world.blocks)) return true;
            Vec up=unit(mount->center);
            p.body={orient(up,mount->axes.x*(-1.)),mount->center};
            p.posture=1;
            p.vehicleId=p.seatId=id;
            p.flash=false;
            p.yaw=p.pitch=p.stride=0.;
            p.checkFloor=false;
            moved=true;
            return true;
        }
        if (kind == "ASHORE") {
            if (auto* mount=hull(world.blocks,p.vehicleId);
                mount && automobile(mount->finish/2) &&
                (dismountedPosition(p).foot-p.body.foot).length2()<1.e-8)
                return true; // All four sides and the roof are blocked.
            leaveVehicle(p);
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
                !(fabs(m.yaw) < 1000) || m.forward < -1 || m.forward > 1 || m.strafe < -1 ||
                m.strafe > 1 || m.sprint < 0 || m.sprint > 1)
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
            if (!p.vehicleId && (m.forward || m.strafe || m.vertical)) p.stand();
            p.seq = m.seq;
            moved = true;
            // The input clock can catch up after a network stall, but can never
            // buy more than one second of movement per second over time.
            if (p.credit >= 1) {
                p.credit -= 1;
                if (p.vehicleId) {
                    auto* mount=hull(world.blocks,p.vehicleId);
                    if (!mount) { leaveVehicle(p); return true; }
                    const auto prior=*mount;
                    const Body driver=p.body;
                    drive(p.body,*mount,m,world.planet,world.blocks);
                    // A pedestrian can stop a car without being damaged or
                    // shoved through a wall. Allow an existing overlap to clear.
                    if (world.planet.avatars && automobile(mount->finish/2)) {
                        for (const auto& other : players) {
                            if (!other.ready || other.sync || other.flying || other.vehicleId ||
                                !mount->overlaps(other.body.foot) || prior.overlaps(other.body.foot)) continue;
                            *mount=prior;
                            p.body=driver;
                            p.body.velocity={};
                            break;
                        }
                    }
                    if ((prior.center-mount->center).length2()>1.e-14 ||
                        (prior.axes.x-mount->axes.x).length2()>1.e-14)
                        p.vehicleMoved=vehiclesDirty=true;
                    p.yaw=p.pitch=0.;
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
            if (!s.eof()) {
                if (!(s >> glow) || glow < -1 || glow > 1) return false;
                if (glow==-1 && (!(s >> before >> after) || !validStretch(before) || !validStretch(after)))
                    return false;
            }
            if (!edit(p, id, origin, east, up, delta, angle, tilt, yaw, pitch, paint, glow,before,after))
                p.net.sendLine("NOTE", "Could not update that object.");
            return true;
        }
        if (kind == "UPROOT") {
            uint64_t id;
            Vec point;
            if (!(s>>id>>point) || !(s>>std::ws).eof()) return false;
            clearPlant(p,id,point);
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
            bool join = false;
            s >> std::ws;
            if (!s.eof()) {
                if (key != 0) return false;
                if (material == 2) {
                    unsigned wood;
                    if (!(s >> wood) || wood >= woodCount) return false;
                    paint = woodPaint(wood);
                } else {
                    std::string option;
                    if (!(s >> option)) return false;
                    if (option == "JOIN") {
                        if (!structural(material)) return false;
                        join = true;
                        s >> std::ws;
                        option.clear();
                        if (!s.eof() && !(s >> option)) return false;
                    }
                    if (!option.empty() && (option != "PAINT" || !(s >> paint) || paint >= basicPaints))
                        return false;
                }
                s >> std::ws;
                if (!s.eof()) return false;
            }
            act(p, key, yaw, pitch, material, paint, join);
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
        console.log("Skybox 0.8.0 is listening on " + cfg.bind + ":" + std::to_string(cfg.port));
        status();
        bool restart = false;
        auto previous = Clock::now(), seen = previous, saved = previous, lastAdmins = previous;
        while (running) {
            auto cmd = console.command();
            if (cmd == "status" || cmd == "players") {
                status();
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
            if (now - seen > std::chrono::milliseconds(112) && world.planet.avatars) {
                seen = now;
                for (auto& p : players)
                    if (p.seatId && !p.vehicleId && !nearbySeat(p.body.foot,world.blocks,p.seatId).id) p.stand();
                for (auto& player : players)
                    if (player.ready) {
                        for (auto& other : players)
                            if (other.ready && other.id != player.id &&
                                (other.body.foot - player.body.foot).length2() < 180. * 180.) {
                                std::string gear;
                                if (player.wardrobeCapable)
                                    gear = std::to_string(visitorGear(other.outfit, other.wardrobe));
                                else if (player.wearCapable || player.flashCapable)
                                    gear = std::to_string(player.flashCapable ? other.outfit : other.outfit&63);
                                if (player.flashCapable) {
                                    gear += other.flash ? " 1 " : " 0 ";
                                    gear += std::to_string(other.posture);
                                    if (other.seatId) gear += " " + std::to_string(other.seatId);
                                    // Only standing poses need a swim flag. A flying player
                                    // or someone launching out of the water can be submerged.
                                    if (player.swimCapable && !other.posture)
                                        gear += (!other.vehicleId && !other.flying && other.body.swimming(world.planet))
                                            ? " 1" : " 0";
                                }
                                player.net.sendLine("VISITOR", other.id, other.body.foot,
                                                    other.vehicleId ? other.body.axes.forward(0.) :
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
                if (p.vehicleMoved && now-p.lastVehicleUpdate>=std::chrono::milliseconds(65)) sendVehicle(p);
                if (ok && (moved || p.pushed)) {
                    if (p.vehicleId)
                        p.net.sendLine("POSE",p.seq,p.body.foot,p.body.axes.x,p.body.velocity,0,0,p.vehicleId);
                    else
                        p.net.sendLine("POSE", p.seq, p.body.foot, p.body.axes.x, p.body.velocity,
                                       p.body.jumpGrace, p.body.jumpBuffer);
                    p.pushed = false;
                }
                if (ok) {
                    sendVisuals(p);
                    // A full join may carry 16,384 transformed objects, 65,536
                    // removals and a catalogue of up to 192 icons.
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
