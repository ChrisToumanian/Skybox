#pragma once
#include "net.hpp"
#include "regions.hpp"
#include <unordered_set>

namespace skybox {
// Per-connection interest. Keep IDs here, never copies of queued transforms:
// an edit, vehicle move or deletion can happen while a slow receiver drains.
class RegionStream {
    Vec center{};
    std::unordered_set<uint32_t> resident;
    std::vector<uint32_t> additions;
    size_t cursor=0;
    bool draining=false;
    static constexpr double margin=32.;

    static void write(Channel& net, const Block& b, const char* tag) {
        if (b.loftOpen) net.sendLine(tag,b,b.paint,b.stretch,"LOFT");
        else if (b.stretched()) net.sendLine(tag,b,b.paint,b.stretch);
        else if (b.paint) net.sendLine(tag,b,b.paint);
        else net.sendLine(tag,b);
    }
public:
    // Prioritise the models for this neighbourhood over the remaining
    // backpack assets on a cold connection.
    std::array<bool,materialCount> local{};

    void refresh(const RegionIndex& index, Channel& net, Vec foot, bool reset=false) {
        center=foot;
        if (reset) {
            resident.clear();
            draining=true;
        } else {
            // Keep a short overlap band to avoid re-sending an entire street
            // whenever somebody walks back and forth along a threshold.
            for (auto it=resident.begin();it!=resident.end();) {
                auto b=index.find(*it);
                if (!b || !RegionIndex::includes(*b,foot,margin)) {
                    net.sendLine("DROP",*it);
                    it=resident.erase(it);
                    draining=true;
                } else ++it;
            }
        }
        additions=index.nearby(foot);
        cursor=0;
        local.fill(false);
        for (auto id : additions) local[index.find(id)->finish/2]=true;
        // Deliver the floor and immediate surroundings before READY/ARRIVE.
        // Bound this prefix even if a world has thousands of stacked pieces.
        if (reset) {
            while (cursor<additions.size() && cursor<128) {
                const auto& b=*index.find(additions[cursor]);
                if (RegionIndex::distance2(b,foot)>48.*48.) break;
                write(net,b,"BLOCK");
                resident.insert(b.id);
                ++cursor;
            }
        }
    }
    void pump(const RegionIndex& index, Channel& net, Vec foot) {
        // 48 m of prefetch in the index leaves a safety margin even at
        // vehicle speed. Replan only on movement, not every simulation tick.
        if ((foot-center).length2()>=20.*20.) refresh(index,net,foot);
        const auto end=std::min<size_t>(48*1024,net.out.size()+16*1024);
        while (cursor<additions.size() && net.out.size()<end) {
            auto id=additions[cursor++];
            if (resident.count(id)) continue;
            auto b=index.find(id);
            if (!b || !RegionIndex::includes(*b,foot,margin)) continue;
            resident.insert(id);
            write(net,*b,"LOAD");
            draining=true;
        }
        if (cursor==additions.size() && draining) {
            net.sendLine("STREAMED");
            draining=false;
        }
    }
    bool contains(uint32_t id) const { return resident.count(id)!=0; }
    void remove(Channel& net, uint32_t id) {
        if (resident.erase(id)) net.sendLine("DELETE",id);
    }
    void change(Channel& net, Vec foot, const Block& b, bool moving=false) {
        const bool seen=resident.count(b.id)!=0;
        if (!RegionIndex::includes(b,foot,seen ? margin : 0.)) {
            if (seen) {
                net.sendLine("DROP",b.id);
                resident.erase(b.id);
            }
            return;
        }
        resident.insert(b.id);
        local[b.finish/2]=true;
        // A car entering range is not a new placement.
        write(net,b,moving && !seen ? "LOAD" : "BLOCK");
    }
};
} // namespace skybox
