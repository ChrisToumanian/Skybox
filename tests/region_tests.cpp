#include "server/regions.hpp"
#include <iostream>
#include <random>
#include <stdexcept>

using namespace skybox;
static void check(bool ok, const char* what) {
    if (!ok) throw std::runtime_error(what);
}
int main() {
    // A low byte of 46 identifies a city surface, even with an end cap.
    uint32_t header[]{54,0,0,0x314d574f,1,3};
    std::string mesh(66,'\0');
    std::memcpy(mesh.data(),header,sizeof header);
    mesh[56]=46;
    mesh[57]=12;
    check(RegionIndex::cityModel(19,mesh) && !RegionIndex::cityModel(13,mesh) &&
          !RegionIndex::cityModel(19,mesh.substr(0,32)),"City finish detection");
    mesh[56]=71;
    check(!RegionIndex::cityModel(19,mesh),"Ordinary finish");

    assets[8].kind=19;
    assets[8].half={6,1,1};
    assets[9].kind=19;
    assets[10].kind=22;
    assets[11].kind=24;
    for (int i=9;i<=11;++i) assets[i].city=true;
    RegionIndex index;
    Block span{1,{-4096,0,0},{},4,16};
    span.stretch={256,1,1};
    Block car{2,{-800,0,0},{},1,22};
    Block tree{3,{1100,0,0},{},1,20};
    Block tower{4,{2420,0,0},{},1,18};
    index.rebuild({tower,tree,car,span});
    check(index.nearby({})==std::vector<uint32_t>{1,2,3,4},"Extents and skyline");
    check(!RegionIndex::includes(car,{55,0,0}) && RegionIndex::includes(car,{55,0,0},10),
          "Hysteresis");
    car.center={8000,0,0};
    index.update(car);
    index.erase(3);
    check(!index.find(3) && index.find(2)->center.x==8000 &&
          index.nearby({})==std::vector<uint32_t>{1,4},"Relocate and remove");
    assets[8].half.x=.1;
    index.rebuild({span});
    check(index.nearby({}).empty(),"Asset bounds changed");
    assets[8].half.x=6;

    // Compare against an exhaustive scan across cell boundaries and axes.
    std::mt19937 rng(7821);
    std::uniform_real_distribution<double> value(-1.,1.);
    auto point=[&] {return Vec{value(rng),value(rng),value(rng)};};
    Blocks blocks;
    for (uint32_t i=1;i<=16384;++i) {
        auto x=unit(point()), z=unit(cross(x,point()));
        Block b{i,point()*5600.,{x,cross(z,x),z},1.,(int(i%6)+6)*2};
        if (i%5==0) b.stretch={256,.1,48};
        if (i%147==0) b.center={}; // equal distances must use ID order
        blocks.push_back(b);
    }
    index.rebuild(blocks);
    for (int n=0;n<160;++n) {
        auto foot=n==0 ? Vec{} : point()*6000.;
        std::vector<std::pair<double,uint32_t>> expected;
        for (const auto& b : blocks) {
            const auto& a=assets[b.finish/2];
            const double r=48+(a.city ? (b.prop() ? (a.kind==22?1120:805) : 2400)
                                      : (b.prop() ? 180 : 600));
            if (b.withinReach(foot,r))
                expected.emplace_back((b.closestPoint(foot)-foot).length2(),b.id);
        }
        std::sort(expected.begin(),expected.end());
        auto ids=index.nearby(foot);
        check(ids.size()==expected.size(),"Missing or duplicate object");
        for (size_t i=0;i<ids.size();++i) check(ids[i]==expected[i].second,"Wrong order");
        for (int j=0;j<12;++j) {
            auto& b=blocks[rng()%blocks.size()];
            b.center=point()*5000.;
            index.update(b);
            index.erase(blocks.back().id);
            blocks.pop_back();
        }
    }
    std::cout<<"PASS: spatial lookup, stretched bridges, city visibility, updates and removals\n";
}
