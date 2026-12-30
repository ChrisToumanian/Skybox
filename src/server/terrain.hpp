#pragma once
#include "journal.hpp"
#include <unordered_map>

namespace skybox {
struct TerrainMove {
    size_t index;
    Vec shift;
};

// Work from the old contact geometry, bottom to top. Each piece gets at
// most one translation. A second storey follows its physical support even
// when its centre lies over the feathered edge of the brush. Side-by-side
// paving stones and touching walls cannot pull an entire street along.
template<class Airborne>
std::vector<TerrainMove> terrainMoves(const Planet& before, const Planet& after, const Blocks& blocks,
                                      const TerrainEdit& edit, Airborne airborne) {
    // Removing a natural support must never reposition the player's builds.
    if (edit.tool == TerrainTool::Clear) return {};
    struct Piece {
        size_t index;
        double bottom, top;
    };
    std::vector<Piece> nearby;
    const Vec up = unit(edit.center);
    const auto frame = northFrame(up);
    for (size_t i = 0; i < blocks.size(); ++i) {
        const auto& b = blocks[i];
        auto local = frame.local(b.center-edit.center);
        // A narrow apron also admits overhanging roof edges and fixtures.
        const double span = edit.radius + 8.;
        if (fabs(local.x) > span+b.support(frame.x) || fabs(local.z) > span+b.support(frame.z))
            continue;
        if (canoe(b.finish/2) || (automobile(b.finish/2) && airborne(b.id))) continue;
        double height = b.support(up);
        nearby.push_back({i,local.y-height,local.y+height});
    }
    std::sort(nearby.begin(), nearby.end(), [](const Piece& a, const Piece& b) {
        return a.bottom != b.bottom ? a.bottom < b.bottom : a.index < b.index;
    });
    std::vector<TerrainMove> moved;
    // Only test actual support planes near this base, not every pair of
    // objects in a city. Every support in this table already has a shift.
    std::multimap<double,size_t> tops;
    for (auto piece : nearby) {
        const auto& b = blocks[piece.index];
        Vec shift;
        for (auto it=tops.lower_bound(piece.bottom-.055); it!=tops.end() && it->first<=piece.bottom+.055; ++it) {
            const auto& support = moved[it->second];
            const auto& base = blocks[support.index];
            // Give a flush contact a small vertical overlap for the same
            // oriented-box test used by building. Edges alone don't count.
            Block probe = b;
            probe.center = b.center - up * (piece.bottom-it->first+.015);
            if (solidsIntersect(base,probe)) {
                shift = support.shift;
                break;
            }
        }
        if (shift.length2() == 0.) {
            const Vec n = unit(b.center);
            if ((n-up).length2()*before.radius*before.radius >= edit.radius*edit.radius) continue;
            const double ground = walkRadius(before,n);
            const double half = b.support(n);
            // Preserve partial burial and the placement inset. Leave floating
            // or completely buried objects alone.
            const double above = b.center.length()-ground;
            if (above > half+.08 || above < -half-.08) continue;
            shift = n*(walkRadius(after,n)-ground);
        }
        if (shift.length2() < 1.e-16) continue;
        if (!vehicle(b.finish/2) && !foliage(b.finish/2))
            tops.emplace(piece.top,moved.size());
        moved.push_back({piece.index,shift});
    }
    return moved;
}

// One newline-terminated record commits one brush dab. A held brush only
// writes its new record, even on a planet with a large edit history.
class TerrainSave {
    fs::path path;
    LONGLONG bytes = 0;
    size_t motionBytes = 0;
    static constexpr LONGLONG maxBytes = 128 * 1024 * 1024;

    static std::string encode(const TerrainEdit& edit) {
        std::ostringstream out;
        out << std::setprecision(17) << "TERRAIN " << int(edit.tool) << ' ' << edit.center
            << ' ' << edit.radius << ' ' << edit.level << '\n';
        return out.str();
    }
    bool commit(const std::string& row) {
        if (bytes + LONGLONG(row.size()) > maxBytes) return false;
        HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                                  OPEN_ALWAYS, FILE_FLAG_WRITE_THROUGH, nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;
        LARGE_INTEGER size{}, start{};
        start.QuadPart = bytes;
        // Discard an incomplete tail left by an interrupted write. Never
        // fill in a missing or truncated save with a gap of zero bytes.
        DWORD written = 0;
        bool ok = GetFileSizeEx(file, &size) && size.QuadPart >= bytes &&
                  SetFilePointerEx(file, start, nullptr, FILE_BEGIN) &&
                  (size.QuadPart == bytes || SetEndOfFile(file)) &&
                  WriteFile(file, row.data(), DWORD(row.size()), &written, nullptr) &&
                  written == row.size();
        CloseHandle(file);
        if (ok) bytes += written;
        return ok;
    }
public:
    std::vector<std::string> records;
    bool dirty = false, hasClear = false;
    void load(Planet& planet, Blocks& blocks, size_t checkpoint) {
        path = fs::path("data") / (worldName(planet) + ".terrain");
        if (!fs::exists(path)) return;
        std::ifstream file(path, std::ios::binary);
        auto invalid = [&] { throw std::runtime_error("Invalid terrain save: " + path.string()); };
        if (!file || fs::file_size(path) > maxBytes) invalid();
        std::unordered_map<uint32_t,Block*> byId;
        for (auto& b : blocks) byId.emplace(b.id,&b);
        std::string row;
        while (std::getline(file, row)) {
            if (file.eof()) break; // A missing newline means an uncommitted record.
            if (!bytes) {
                if (row != "OWT1") invalid();
            } else {
                std::istringstream in(row);
                std::string tag;
                int tool;
                TerrainEdit edit;
                if (row.size() > 2*1024*1024 || !(in >> tag >> tool >> edit.center >> edit.radius >> edit.level)
                    || tag != "TERRAIN") invalid();
                edit.tool = TerrainTool(tool);
                if (!applyTerrain(planet, edit)) invalid();
                if (edit.tool == TerrainTool::Clear) hasClear = true;
                records.push_back(encode(edit));
                if (!(in >> std::ws).eof()) {
                    // Exact centres make recovery idempotent. The ordinary
                    // object save may already contain some or all of them.
                    size_t total;
                    if (edit.tool == TerrainTool::Clear || !(in >> tag >> total) ||
                        tag != "MOVE" || total > 16384) invalid();
                    for (size_t i=0; i<total; ++i) {
                        uint32_t id;
                        Vec center;
                        if (!(in >> id >> center) || !id || !(center.length() < maxObjectDistance)) invalid();
                        if (records.size() <= checkpoint) continue;
                        auto found = byId.find(id);
                        if (found == byId.end()) invalid();
                        found->second->center = center;
                        dirty = true;
                    }
                    if (!(in >> std::ws).eof()) invalid();
                    motionBytes += row.size();
                }
            }
            bytes += row.size() + 1;
        }
        if (!file.eof() || file.bad()) invalid();
    }
    bool append(const TerrainEdit& edit, const Blocks& blocks, const std::vector<TerrainMove>& moved) {
        auto row = encode(edit);
        std::string save = bytes ? "" : "OWT1\n";
        if (moved.empty()) save += row;
        else {
            std::ostringstream out;
            out << std::setprecision(17) << row.substr(0,row.size()-1) << " MOVE " << moved.size();
            for (auto move : moved) {
                const auto& b = blocks[move.index];
                out << ' ' << b.id << ' ' << b.center+move.shift;
            }
            save += out.str() + '\n';
        }
        if (!commit(save)) return false;
        if (edit.tool == TerrainTool::Clear) hasClear = true;
        if (!moved.empty()) {
            dirty = true;
            motionBytes += save.size();
        }
        records.push_back(std::move(row));
        return true;
    }
    // Called only after an atomic object save records the replay cursor.
    // Drop covered motion data in batches, leaving brush history intact.
    void checkpoint() {
        dirty = false;
        if (motionBytes < 1024*1024) return;
        auto temp = path;
        temp += ".tmp";
        std::ofstream out(temp,std::ios::binary);
        out << "OWT1\n";
        for (const auto& row : records) out << row;
        auto size = out.tellp();
        out.close();
        if (out && MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            bytes = size;
            motionBytes = 0;
        }
    }
};

struct TerrainStream {
    bool watching = false, ready = false, clearCapable = false;
    size_t cursor = 0;
    // The history grows while this subscriber drains. Include all edits in
    // order, then switch to live broadcasts on the same simulation thread.
    void pump(const TerrainSave& save, Channel& net) {
        if (!watching || ready) return;
        const auto end = std::min<size_t>(48 * 1024, net.out.size() + 16 * 1024);
        while (cursor < save.records.size() && net.out.size() < end)
            net.out += save.records[cursor++];
        if (cursor == save.records.size()) {
            net.sendLine("TERRAIN_READY");
            ready = true;
        }
    }
};
} // namespace skybox
