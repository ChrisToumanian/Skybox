#pragma once
#include "world.hpp"
#include <memory>
#include <mutex>
#include <queue>

namespace skybox {
// A sparse drainage graph and a few overlapping continental cores. Only
// the broad geography scales with the planet, not the local surface detail.
class Geography {
    struct Core { Vec center; double radius; };
    struct Reach {
        Vec start, delta;
        double invLength2, width;
    };
    uint32_t seed;
    std::vector<Core> cores;
    std::vector<Reach> rivers;
    static constexpr int bins = 32;
    std::array<std::vector<int>,bins*bins*bins> nearby;
    static int cell(double v) {
        return std::clamp(int((1+v)*(.5*bins)),0,bins-1);
    }
    static int bin(int x, int y, int z) { return x+bins*(y+bins*z); }

    void segment(Vec a, Vec b, double width) {
        Vec d = b-a;
        int i = int(rivers.size());
        rivers.push_back({a,d,1./std::max(1.e-16,d.length2()),width});
        // Give both banks room to taper back to the undisturbed hillside.
        auto low = [](double x,double y) { return cell(std::min(x,y)-.024); };
        auto high = [](double x,double y) { return cell(std::max(x,y)+.024); };
        for (int z=low(a.z,b.z);z<=high(a.z,b.z);++z)
            for (int y=low(a.y,b.y);y<=high(a.y,b.y);++y)
                for (int x=low(a.x,b.x);x<=high(a.x,b.x);++x)
                    nearby[bin(x,y,z)].push_back(i);
    }

    void drainage() {
        // Flood inland from the sea, then accumulate upstream areas in
        // reverse order. Tributaries share the downstream channel and every
        // drainage path has an outlet, including across the longitude seam.
        constexpr int w=256,h=w/2;
        struct Basin {
            Vec n;
            double land, area, level = 1.e6;
            int downstream = -1;
        };
        std::vector<Basin> map(w*h);
        using Entry = std::pair<double,int>;
        std::priority_queue<Entry,std::vector<Entry>,std::greater<Entry>> frontier;
        for (int i=0;i<w*h;++i) {
            double lon=(i%w+.5)*6.28318530718/w, theta=(i/w+.5)*3.14159265359/h;
            auto& b=map[i];
            b.n={sin(theta)*cos(lon),cos(theta),sin(theta)*sin(lon)};
            b.area=sin(theta);
            b.land=landmass(b.n);
            if (b.land<-.024) {
                b.level=0;
                frontier.emplace(0.,i);
            }
        }
        std::vector<int> order;
        while (!frontier.empty()) {
            auto [level,i]=frontier.top();
            frontier.pop();
            if (level!=map[i].level) continue;
            order.push_back(i);
            for (int y=std::max(0,i/w-1);y<=std::min(h-1,i/w+1);++y)
                for (int x=-1;x<=1;++x) {
                    int j=y*w+(i%w+w+x)%w;
                    auto& next=map[j];
                    if (next.level<=level) continue;
                    double cost=std::max(level,next.land)+(map[i].n-next.n).length()*.19;
                    if (cost>=next.level) continue;
                    next.level=cost;
                    next.downstream=i;
                    frontier.emplace(cost,j);
                }
        }
        for (auto it=order.rbegin();it!=order.rend();++it) {
            auto& b=map[*it];
            if (b.downstream<0) continue;
            auto& parent=map[b.downstream];
            parent.area+=b.area;
            if (b.area<34.) continue;
            // Round corners and join all tributaries at the same midpoint.
            Vec a=(b.n+parent.n)*.5, c=parent.n;
            if (parent.downstream>=0) c=(c+map[parent.downstream].n)*.5;
            double width=std::min(.0033,.00049+.000102*sqrt(b.area));
            Vec last=unit(a);
            for (int k=1;k<=4;++k) {
                double t=k*.25;
                Vec end=unit(a*((1-t)*(1-t))+parent.n*(2*t*(1-t))+c*(t*t));
                segment(last,end,width);
                last=end;
            }
        }
    }

public:
    explicit Geography(uint32_t key) : seed(key) {
        uint32_t state=key;
        auto randUnit=[&] { return hash32(state+=0x9e3779b9u)/4294967296.; };
        int count=5+int(randUnit()*5);
        double phase=randUnit()*6.28318530718;
        double scale=sqrt(1.08/count);
        for (int i=0;i<count;++i) {
            double y=(i+.28+.44*randUnit())*2/count-1;
            double angle=phase+i*2.3999632297+.61*(randUnit()-.5);
            double radius=scale*(.70+.46*randUnit());
            Vec center={cos(angle)*sqrt(1-y*y),y,sin(angle)*sqrt(1-y*y)};
            cores.push_back({center,radius});
            Frame frame=northFrame(center);
            // Offset lobes form peninsulas, straits and island arcs.
            for (int j=0;j<4;++j) {
                Vec bearing=frame.forward(randUnit()*6.28318530718);
                double offset=radius*(.58+.88*randUnit());
                cores.push_back({unit(center+bearing*offset),radius*(.24+.32*randUnit())});
            }
        }
        drainage();
    }

    double landmass(Vec n) const {
        auto f=[&](double frequency,uint32_t salt) { return noise(n*frequency,seed+salt); };
        Vec warped=unit(n+Vec{f(5,195),f(5,614),f(5,296)}*.17);
        double distance=-2.;
        for (auto& c : cores) {
            double d2=(warped-c.center).length2();
            if (d2<1.) distance=std::max(distance,c.radius-sqrt(d2));
        }
        return distance+.092*f(12,754)+.043*f(27,117)+.021*f(62,443);
    }

    // Rivers are cut down to the same water surface as estuaries and seas.
    // Distance is measured to the channel center, not a map-only overlay.
    double valley(Vec n, Vec local, double radius, double& height, double* relief=nullptr) const {
        auto& reaches=nearby[bin(cell(n.x),cell(n.y),cell(n.z))];
        if (reaches.empty()) return 0;
        Vec bend{noise(n*96,seed+311),noise(n*96,seed+312),noise(n*96,seed+313)};
        Vec p=unit(n+bend*.005+local*((relief ? .08 : .46)/radius));
        double width=0, best=1;
        for (int i : reaches) {
            auto& r=rivers[i];
            Vec offset=p-r.start;
            double t=std::clamp(dot(offset,r.delta)*r.invLength2,0.,1.);
            double d2=(offset-r.delta*t).length2();
            if (d2<best) { best=d2; width=r.width; }
        }
        double d=sqrt(best)*radius;
        width=std::clamp(width*radius,9.,208.);
        double bank=std::clamp(radius*.008,70.,600.);
        // Lower the regional relief over the surrounding watershed, well
        // before carving the final few metres of bank at the waterline.
        if (relief) {
            const double reach=std::min(.012*radius,6500.+7.*(*relief));
            *relief *= smooth(width,width+reach,d);
        }
        double influence=1-smooth(width*.6,width+bank,d);
        if (influence<=0) return 0;
        double bed=mix(-4.5,2.,smooth(.35,1.36,d/width));
        height=mix(height,std::min(height,bed),influence);
        return 1-smooth(width*.9,width*1.3,d);
    }
};

// Terrain jobs run on worker threads. Reuse the immutable graph without
// locking per vertex. Threads finishing a previous planet retain its data.
inline const Geography& geography(uint32_t seed) {
    static std::mutex guard;
    static uint32_t key;
    static std::shared_ptr<const Geography> cached;
    thread_local std::shared_ptr<const Geography> current;
    thread_local uint32_t active;
    if (!current || active!=seed) {
        std::lock_guard<std::mutex> lock(guard);
        if (!cached || key!=seed) {
            cached=std::make_shared<Geography>(seed);
            key=seed;
        }
        current=cached;
        active=seed;
    }
    return *current;
}
} // namespace skybox
