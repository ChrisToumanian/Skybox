#include "plugins.hpp"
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
static BOOL WINAPI handleClose(DWORD) {
    running = false;
    return TRUE;
}

class Save {
    fs::path path;

public:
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
        if (in >> trailer) {
            if (trailer != "COLORS")
                throw std::runtime_error("Unknown save extension");
            for (auto& b : blocks)
                if (!(in >> b.paint) || b.paint >= std::size(paints))
                    throw std::runtime_error("Corrupt object color");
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
        if (b.paint)
            net.sendLine("BLOCK", b, b.paint);
        else
            net.sendLine("BLOCK", b);
    }
    Body body;
    std::string name, label;
    bool refused = false;
    double yaw = 0, stride = 0;
    Clock::time_point lastTravel{};
    uint32_t id = 0, seq = 0;
    int outfit = 63;
    bool wardrobe = false, admin = false, flying = false;
    double credit = 15;
    bool ready = false, checkFloor = true;
    double idle = 0;
    Clock::time_point last = Clock::now(), action{};
};

class Server {
    Plugins cfg;
    Planet planet = cfg.planet;
    Channel listener;
    Blocks blocks;
    Save save{planet};
    uint32_t nextPlayer = 1, nextObject = 1;
    std::mt19937 entropy{std::random_device{}()};
    std::list<Peer> players;
    Journal journal;
    Clock::time_point startTime = Clock::now();
    std::map<std::string, Body> atlas;
    double seconds() const { return std::chrono::duration<double>(Clock::now() - startTime).count(); }
    bool blocked(Vec at) const {
        for (auto& o : blocks)
            if (o.overlaps(at))
                return true;
        return false;
    }
    void travel(Peer& p, const std::string& name, bool mark) {
        if (Clock::now() - p.lastTravel < std::chrono::milliseconds(500)) {
            p.net.sendLine("NOTE", "Please wait a moment before traveling again.");
            return;
        }
        p.lastTravel = Clock::now();
        if (mark) {
            if (atlas.count(name) || !journal.mark(name, p.body)) {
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
        if (atlas.count(name))
            site = atlas.at(name);
        else if (journal.landmarks.count(name))
            site = journal.landmarks.at(name);
        else {
            p.net.sendLine("NOTE", "Unknown destination");
            return;
        }
        if (blocked(site.foot)) {
            p.net.sendLine("NOTE", "The arrival point is occupied.");
            return;
        }
        site.velocity = {};
        p.body = site;
        p.checkFloor = true;
        p.yaw = 0;
        journal.remember(p.name, p.body);
        journal.flush();
        p.net.sendLine("ARRIVE", site.foot, site.axes.x, name);
    }
    void starterPier() {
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
                finish >= 2 * materialCount)
                throw std::runtime_error("Invalid starter pier cell");
            if (finish / 2 == 4 && cfg.triangles.empty())
                continue;
            auto center = base + axes.world({double(x), double(y), z - start});
            blocks.push_back({nextObject++, center, axes, 1, finish});
        }
        if (!save.write(blocks, nextObject))
            throw std::runtime_error("Could not save starter pier");
    }
    std::unordered_set<std::string> admins;
    std::array<std::string, materialCount> catalog, payloads;
    void refreshAssets() {
        std::istringstream rows(cfg.scanAssets());
        std::string row;
        while (std::getline(rows, row)) {
            std::istringstream fields(row);
            int slot;
            Asset a;
            if (!(fields >> slot >> a.kind >> a.half >> a.color >> a.bytes >> a.digest) ||
                slot < tv || slot >= materialCount)
                throw std::runtime_error("Invalid object catalog");
            if (catalog[slot] == row)
                continue;
            std::getline(fields >> std::ws, a.name);
            payloads[slot] = a.bytes ? cfg.payload(slot) : "";
            if (payloads[slot].size() != a.bytes)
                throw std::runtime_error("Missing object data");
            a.ready = a.bytes > 0;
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
        if (!p.ready || p.net.out.size() > 65536)
            return;
        for (int slot = tv; slot < materialCount; ++slot) {
            size_t& pos = p.offsets[slot];
            const auto& bytes = payloads[slot];
            if (!p.requested[slot] || pos >= bytes.size())
                continue;
            size_t length = std::min<size_t>(32768, bytes.size() - pos);
            p.net.sendLine("CHUNK", slot, pos, length);
            p.net.out.append(bytes, pos, length);
            pos += length;
            break;
        }
    }
    void refreshAdmins() {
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
            if (allowed == peer.admin)
                continue;
            peer.admin = allowed;
            if (!allowed && peer.flying) {
                peer.flying = false;
                peer.checkFloor = true;
            }
            peer.net.sendLine("FLIGHT", peer.admin, peer.flying);
        }
    }
    void join(Peer& p) {
        if (!journal.restore(p.name, p.body) || blocked(p.body.foot))
            p.body = spawn(planet, entropy(), blocks);
        p.body.velocity = {};
        p.ready = true;
        p.admin = admins.count(p.name) != 0;
        p.net.sendLine("WELCOME", protocol, planet.seed, planet.radius, planet.walk, planet.sprint,
                       p.body.foot, p.body.axes.x, cfg.tool);
        p.net.sendLine("WORLD", planet.ocean, planet.hour, planet.dayMinutes, planet.weather,
                       planet.avatars, seconds(), cfg.palette, "EDIT", "WEAR", "WOOD", "FLY", p.admin,
                       "FURNITURE", p.label);
        for (auto& row : catalog)
            if (!row.empty())
                p.net.sendLine("ASSET", row);
        std::istringstream triangles(cfg.triangles);
        std::string tri;
        while (std::getline(triangles, tri))
            p.net.sendLine("TRI", tri);
        for (auto& entry : journal.landmarks)
            p.net.sendLine("MARK", entry.first);
        for (auto& b : blocks)
            p.sendBlock(b);
        p.net.sendLine("READY");
        std::cout << "Player " << p.id << " joined.\n";
    }
    void act(Peer& p, int key, double yaw, double pitch, int material, unsigned wood) {
        if (!cfg.enabled || Clock::now() - p.action < std::chrono::milliseconds(50))
            return;
        p.action = Clock::now();
        Hit h = aim(p.body, yaw, pitch, planet, blocks, cfg.size, cfg.reach, material);
        if (!h.valid)
            return;
        for (auto& other : players)
            if (other.ready && h.preview.overlaps(other.body.foot))
                h.canPlace = false;
        if (key != 0 && h.target)
            for (auto& o : blocks)
                if (o.id == h.target)
                    material = o.finish / 2;
        if (key == 0 && ((material == 4 && cfg.triangles.empty()) ||
                         (material >= tv && !assets[material].ready)))
            return;
        std::string cmd = cfg.action(p.id, key, blocks.size(), h, material);
        if (cmd == "deny")
            return;
        Blocks updated = blocks;
        uint32_t next = nextObject;
        Block change{};
        if (cmd == "place" && h.canPlace && blocks.size() < 16384 && next < UINT32_MAX) {
            change = h.preview;
            change.finish = material * 2;
            if (material == 2)
                change.paint = woodPaint(wood);
            change.id = next++;
            updated.push_back(change);
        } else if (h.target && (cmd == "remove" || cmd == "finish")) {
            auto it =
                std::find_if(updated.begin(), updated.end(), [&](auto& b) { return b.id == h.target; });
            if (it == updated.end())
                return;
            if (cmd == "remove")
                updated.erase(it);
            else {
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
        if (!save.write(updated, next)) {
            std::cerr << "Save failed. No blocks changed.\n";
            p.net.sendLine("ERROR", "World save failed");
            return;
        }
        blocks.swap(updated);
        nextObject = next;
        for (auto& other : players)
            if (other.ready) {
                if (cmd == "remove") {
                    other.checkFloor = true;
                    other.net.sendLine("DELETE", h.target);
                } else
                    other.sendBlock(change);
            }
    }
    bool edit(Peer& p, uint32_t id, Vec origin, Vec east, Vec delta, double angle, double yaw,
              double pitch, unsigned paint, int glow) {
        if (!cfg.enabled || Clock::now() - p.action < std::chrono::milliseconds(50))
            return false;
        p.action = Clock::now();
        Hit h = aim(p.body, yaw, pitch, planet, blocks, cfg.size, cfg.reach);
        if (!id || h.target != id)
            return false;
        auto it = std::find_if(blocks.begin(), blocks.end(), [&](auto& o) { return o.id == id; });
        if (it == blocks.end() ||
            !((origin - it->center).length2() < 1.e-8 && (east - it->axes.x).length2() < 1.e-8))
            return false;
        auto change = transformed(*it, delta, angle);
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
        if ((change.center - p.body.eye()).length() > cfg.reach + .5 * it->size ||
            !canFit(change, blocks, planet))
            return false;
        for (auto& other : players)
            if (other.ready && change.overlaps(other.body.foot))
                return false;
        h.preview = change;
        h.canPlace = true;
        if (cfg.action(p.id, 3, blocks.size(), h, change.finish / 2, glow) != "move")
            return false;
        Blocks updated = blocks;
        updated[it - blocks.begin()] = change;
        if (!save.write(updated, nextObject))
            return false;
        blocks.swap(updated);
        for (auto& other : players)
            if (other.ready) {
                other.checkFloor = true;
                other.sendBlock(change);
            }
        return true;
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
        if (kind == "GO" || kind == "SAVE") {
            std::string name;
            if (!(s >> name) || !validName(name))
                return false;
            travel(p, name, kind == "SAVE");
            return true;
        }
        if (kind == "LOOK") {
            return bool(s >> p.yaw) && fabs(p.yaw) < 1000;
        }
        if (kind == "WEAR") {
            p.wardrobe = true;
            return bool(s >> p.outfit) && p.outfit >= 0 && p.outfit <= 63;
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
            if (p.admin) {
                p.flying = !p.flying;
                p.body.velocity = {};
                p.checkFloor = true;
                moved = true;
            }
            p.net.sendLine("FLIGHT", p.admin, p.flying);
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
            m.flying = p.flying;
            p.seq = m.seq;
            moved = true;
            // The input clock can catch up after a network stall, but can never
            // buy more than one second of movement per second over time.
            if (p.credit >= 1) {
                p.credit -= 1;
                Vec before = p.body.foot;
                move(p.body, m, planet, blocks);
                p.checkFloor = false;
                if (p.body.velocity.length2() == 0 || p.body.swimming(planet))
                    p.stride = fmod(p.stride + (p.body.foot - before).length() * 2.73, 6.2831853);
                p.yaw = m.yaw;
            }
            return true;
        }
        if (kind == "EDIT") {
            Vec origin, east, delta;
            uint32_t id;
            double angle, yaw, pitch;
            if (!(s >> id >> origin >> east >> delta >> angle >> yaw >> pitch) ||
                !(delta.length() < 32 && fabs(angle) < 7 && fabs(yaw) < 1000 && fabs(pitch) < 1.571))
                return false;
            unsigned paint = 0;
            if (!(s >> paint) || paint >= std::size(paints))
                return false;
            int glow = -1;
            s >> std::ws;
            if (!s.eof() && (!(s >> glow) || glow < 0 || glow > 1))
                return false;
            if (!edit(p, id, origin, east, delta, angle, yaw, pitch, paint, glow))
                p.net.sendLine("NOTE", "Could not update that object.");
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
            unsigned wood = 0;
            s >> std::ws;
            if (!s.eof() && (!(s >> wood) || wood >= woodCount || material != 2 || key != 0))
                return false;
            act(p, key, yaw, pitch, material, wood);
            return true;
        }
        return false;
    }

public:
    void start() {
        listener.listenOn(cfg.bind, cfg.port);
        refreshAdmins();
        refreshAssets();
        save.read(blocks, nextObject);
        journal.load(planet);
        for (int i = 0; i < 6; ++i)
            atlas[locations[i]] = destination(planet, Region(i));
        starterPier();
        std::cout << "Skybox  /  server 0.3.0\nSeed " << planet.seed << "   Radius " << planet.radius
                  << " m   Objects " << blocks.size() << "   Blocks tool " << (cfg.enabled ? "on" : "off")
                  << "\nListening on " << cfg.bind << ":" << cfg.port << " (TCP)   Ctrl+C to stop\n"
                  << std::flush;
        auto previous = Clock::now(), seen = previous, saved = previous, lastAdmins = previous;
        while (running) {
            auto now = Clock::now();
            if (now - lastAdmins > std::chrono::seconds(1)) {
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
                    std::cout << "Connection from " << addressOf(address) << " (#" << p.id << ")\n";
                }
            }
            if (now - seen > std::chrono::milliseconds(112) && planet.avatars) {
                seen = now;
                for (auto& player : players)
                    if (player.ready) {
                        for (auto& other : players)
                            if (other.ready && other.id != player.id &&
                                (other.body.foot - player.body.foot).length2() < 180. * 180.) {
                                player.net.sendLine("VISITOR", other.id, other.body.foot,
                                                    other.body.axes.forward(other.yaw), other.stride,
                                                    other.label,
                                                    player.wardrobe ? std::to_string(other.outfit) : "");
                            }
                    }
            }
            if (now - saved > std::chrono::seconds(3)) {
                for (auto& player : players)
                    if (player.ready)
                        journal.remember(player.name, player.body);
                journal.flush();
                saved = now;
            }
            players.remove_if([&](Peer& p) {
                p.credit = std::min(30., p.credit + steps);
                bool moved = false;
                bool ok = p.net.pump() && now - p.last < std::chrono::seconds(p.ready ? 30 : 6);
                std::string line;
                for (int n = 0; ok && !p.refused && p.net.line(line); ++n)
                    ok = n < 100 && message(p, line, moved);
                // Clients predict active ticks. Take over gravity if input stops,
                // including while a menu is open or another player removes a floor.
                p.idle = moved ? 0. : std::min(12., p.idle + steps);
                if (ok && p.ready && !moved && !p.flying && !p.body.swimming(planet) &&
                    (p.checkFloor || p.body.velocity.length2() > 0)) {
                    while (p.idle >= 7. && p.credit >= 1.) {
                        Vec before = p.body.foot;
                        move(p.body, {}, planet, blocks);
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
                if (ok && moved)
                    p.net.sendLine("POSE", p.seq, p.body.foot, p.body.axes.x, p.body.velocity);
                if (ok) {
                    sendVisuals(p);
                    ok = p.net.pump() && !(p.refused && p.net.out.empty());
                }
                if (!ok && p.ready) {
                    journal.remember(p.name, p.body);
                    journal.flush();
                }
                if (!ok)
                    std::cout << "Player " << p.id << " disconnected.\n";
                return !ok;
            });
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
        }
        for (auto& p : players)
            if (p.ready)
                journal.remember(p.name, p.body);
        journal.flush();
    }
};
} // namespace skybox

int wmain() {
    try {
        std::filesystem::current_path(skybox::home());
        SetConsoleTitleW(L"Skybox Server");
        SetConsoleCtrlHandler(skybox::handleClose, TRUE);
        skybox::Network network;
        skybox::Server server;
        server.start();
    } catch (const std::exception& e) {
        std::cerr << "Skybox: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
