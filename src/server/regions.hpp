#pragma once
#include "world.hpp"
#include <cstring>
#include <unordered_map>
#include <utility>

namespace skybox {
// Each object lives in exactly one cell. Pick the smallest grid where its
// entire visibility volume fits within one cell width of its centre. A
// lookup then needs just the 27 neighbouring cells of each occupied grid,
// even for a long, rotated bridge spanning many ordinary prop cells.
class RegionIndex {
    using Grid = std::unordered_map<uint64_t, std::vector<uint32_t>>;
    struct Entry {
        Block object;
        size_t level;
        uint64_t cell;
        size_t offset;
    };
    std::unordered_map<uint32_t, Entry> objects;
    std::vector<Grid> grids;

    // Mirror Renderer::group, with a buffer for movement between queries.
    static double range(const Block& b) {
        const auto& asset = assets[b.finish/2];
        double draw = asset.city ? (b.prop() ? (asset.kind==22 ? 1120. : 805.) : 2400.)
                                 : (b.prop() ? 180. : 600.);
        return draw + 48.;
    }
    static double width(size_t level) { return double(256u << level); }
    static uint64_t key(int x, int y, int z) {
        // At the smallest cell width even a 510 km coordinate fits in 12 signed bits.
        return uint16_t(x) | uint64_t(uint16_t(y)) << 16 | uint64_t(uint16_t(z)) << 32;
    }
    static int cell(double x, double w) { return int(std::floor(x / w)); }
    void detach(const Entry& entry) {
        auto& grid=grids[entry.level];
        auto bucket=grid.find(entry.cell);
        auto& ids=bucket->second;
        // Swap with the last ID so a moving car can leave a busy cell in O(1).
        ids[entry.offset]=ids.back();
        objects.at(ids.back()).offset=entry.offset;
        ids.pop_back();
        if (ids.empty()) grid.erase(bucket);
    }

public:
    // The client identifies skyline assets by the finish byte of each
    // OWM1 vertex. The same information is available at pack load time,
    // including for third-party models. The high byte protects end caps.
    static bool cityModel(int kind, const std::string& payload) {
        uint32_t header[6]{};
        if (kind < 19 || payload.size() < sizeof header) return false;
        std::memcpy(header, payload.data(), sizeof header);
        const auto count = header[4];
        if (header[3]!=0x314d574f || count>(kind==24 ? 65535u : 16384u) || header[0]<12+count*36 ||
            header[0]>payload.size()-12) return false;
        for (uint32_t i=0; i<count; ++i) {
            const auto finish = uint8_t(payload[sizeof header + i*36 + 32]);
            if (finish>=46 && finish<=70) return true;
        }
        return false;
    }

    static double distance2(const Block& b, Vec foot) {
        return (b.closestPoint(foot)-foot).length2();
    }
    static bool includes(const Block& b, Vec foot, double extra=0.) {
        const double r = range(b)+extra;
        return distance2(b,foot)<=r*r;
    }
    const Block* find(uint32_t id) const {
        auto it=objects.find(id);
        return it==objects.end() ? nullptr : &it->second.object;
    }
    void erase(uint32_t id) {
        auto it=objects.find(id);
        if (it==objects.end()) return;
        detach(it->second);
        objects.erase(it);
    }
    void update(const Block& b) {
        const double reach=range(b)+std::max({b.support({1,0,0}), b.support({0,1,0}), b.support({0,0,1})});
        size_t level=0;
        while (width(level)<reach) ++level;
        const double w=width(level);
        const uint64_t k=key(cell(b.center.x,w),cell(b.center.y,w),cell(b.center.z,w));
        auto [it,inserted]=objects.try_emplace(b.id);
        auto& entry=it->second;
        if (!inserted) {
            if (entry.level==level && entry.cell==k) {
                entry.object=b;
                return;
            }
            detach(entry);
        }
        if (level>=grids.size()) grids.resize(level+1);
        auto& ids=grids[level][k];
        entry={b,level,k,ids.size()};
        ids.push_back(b.id);
    }
    void rebuild(const Blocks& blocks) {
        grids.clear();
        objects.clear();
        objects.reserve(blocks.size());
        for (const auto& b : blocks) update(b);
    }
    std::vector<uint32_t> nearby(Vec foot) const {
        std::vector<std::pair<double,uint32_t>> hits;
        for (size_t level=0; level<grids.size(); ++level) {
            const auto& grid=grids[level];
            if (grid.empty()) continue;
            const double w=width(level);
            const int x=cell(foot.x,w), y=cell(foot.y,w), z=cell(foot.z,w);
            for (int i=x-1;i<=x+1;++i)
                for (int j=y-1;j<=y+1;++j)
                    for (int k=z-1;k<=z+1;++k) {
                        auto bucket=grid.find(key(i,j,k));
                        if (bucket==grid.end()) continue;
                        for (uint32_t id : bucket->second) {
                            const Block& b=objects.at(id).object;
                            const double d=distance2(b,foot), r=range(b);
                            if (d<=r*r) hits.emplace_back(d,id);
                        }
                    }
        }
        std::sort(hits.begin(),hits.end());
        std::vector<uint32_t> ids;
        ids.reserve(hits.size());
        for (auto hit : hits) ids.push_back(hit.second);
        return ids;
    }
};
} // namespace skybox
