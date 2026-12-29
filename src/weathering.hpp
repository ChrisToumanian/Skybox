#pragma once
#include "world.hpp"
#include <mutex>

// A height-field adaptation of Mateos et al., CEIG 2024, sections 4-5
// (doi:10.2312/ceig.20241139, github.com/dimateos/UPC-MIRI-TFM-erosion).
// Solve a patch of fractured bedrock once per seed. Each column has two
// detachable prisms over an immovable core. The projected openings and
// losses are shared by the renderer, collision, maps and terrain edits.
namespace skybox::frost {
class Bedrock {
    static constexpr int side=48, count=side*side, ages=4;
    struct Surface {
        double x,z; // Jitter of a centre in the triangular lattice.
        struct Wear { double loss,opening[3]; };
        Wear wear[ages+1]{};
    };
    std::vector<Surface> rock;

    static int index(int i,int j) {
        return (i%side+side)%side + side*((j%side+side)%side);
    }
    static int adjacent(int k,int d) {
        constexpr int dx[]={1,0,-1,-1,0,1}, dz[]={0,1,1,0,-1,-1};
        return index(k%side+dx[d],k/side+dz[d]);
    }
    struct Bond {
        double area,resistance,life=1.;
        double permeability() const { return 1.-resistance*life; }
        void freeze(double& water,double roll) {
            // A broken joint still carries water to the next bed. Only
            // trapped water can wedge its faces apart on the next freeze.
            double held=std::min(water,life>0. ? .12*area+.24*resistance*life : .05*area);
            water-=held;
            if(life<=0.) return;
            life-=.82*held/(area*(1.+2.1*resistance));
            if(life<.32*roll) life=0.;
        }
    };
    struct Shard {
        Bond edge[3],base;
        bool air=false,attached=false;
        double depth;
    };
    // Six neighbours. Store each shared joint once on its positive side.
    static Bond& joint(Shard* bed,int k,int d) {
        return d<3 ? bed[k].edge[d] : bed[adjacent(k,d)].edge[d-3];
    }
    static void detach(std::vector<Shard>& blocks,std::vector<int>& queue) {
        // Flood through surviving bonds from the fixed core. Losing a
        // basal bond alone need not drop a laterally supported slab.
        queue.clear();
        for(auto& s:blocks) s.attached=false;
        auto support=[&](int i) {
            if(!blocks[i].attached && !blocks[i].air) {
                blocks[i].attached=true;
                queue.push_back(i);
            }
        };
        for(int k=count;k<2*count;++k)
            if(blocks[k].base.life>0.) support(k);
        for(size_t i=0;i<queue.size();++i) {
            int id=queue[i], k=id%count, layer=id-k;
            if(blocks[k].base.life>0.) support(layer ? k : k+count);
            for(int d=0;d<6;++d)
                if(joint(blocks.data()+layer,k,d).life>0.) support(layer+adjacent(k,d));
        }
        for(auto& s:blocks) s.air=!s.attached;
    }
public:
    explicit Bedrock(uint32_t seed) : rock(count) {
        auto roll=[&]{return hash32(seed+=0x9e3779b9u)/4294967296.;};
        std::vector<Shard> blocks(2*count);
        std::vector<int> queue;
        queue.reserve(blocks.size());
        for(auto& c:rock) {
            // Less than a quarter of a spacing per axis keeps the
            // entire bevel inside the nine-candidate search below.
            c.x=.49*(roll()-.5);
            c.z=.49*(roll()-.5);
        }
        for(auto& s:blocks) {
            s.depth=1.15+.88*roll();
            s.base={1.+.48*roll(),.22+.74*roll()};
            for(auto& b:s.edge) b={.29+.33*roll(),.14+.72*roll()};
        }
        // A storm starts on exposed tops. The descending water path
        // alternates a steep boundary and a bedding plane touching that
        // boundary. Bias entry by catchment area and flow by permeability.
        for(int age=1;age<=ages;++age) {
            // Most early storms widen hairline cracks. Keep snapshots
            // closer together once whole groups begin breaking away.
            const int storms=age==1 ? 22 : 3;
            for(int storm=0;storm<storms;++storm) {
                for(int path=0;path<count;++path) {
                    int k=int(roll()*count);
                    double water=.46+.59*roll();
                    for(int layer=0;layer<2 && water>0.;++layer) {
                        Shard* bed=blocks.data()+layer*count;
                        if(bed[k].air) continue;
                        double weight[6], sum=0.;
                        for(int d=0;d<6;++d) {
                            auto& b=joint(bed,k,d);
                            weight[d]=b.area*b.permeability();
                            sum+=weight[d];
                        }
                        double ticket=roll()*sum;
                        int d=0;
                        while(d<5 && (ticket-=weight[d])>0.) ++d;
                        const int other=adjacent(k,d);
                        if(!bed[other].air) {
                            joint(bed,k,d).freeze(water,roll());
                            double a=bed[k].base.permeability(), b=bed[other].base.permeability();
                            if(roll()*(a+b)<b) k=other;
                        }
                        bed[k].base.freeze(water,roll());
                    }
                }
                detach(blocks,queue);
            }
            // Record the exposed bed after each group of cycles. A
            // buried void is invisible while a supported roof remains.
            for(int k=0;k<count;++k) {
                auto& surface=rock[k].wear[age];
                for(int layer=0;layer<2;++layer) {
                    Shard* bed=blocks.data()+layer*count;
                    if(bed[k].air) {
                        surface.loss+=bed[k].depth;
                        continue;
                    }
                    for(int d=0;d<3;++d) {
                        const Bond& bond=bed[k].edge[d];
                        surface.opening[d]=smooth(.26,.02,bond.life)*smooth(.42,.23,bond.resistance);
                    }
                    break;
                }
            }
        }
    }
    double retreat(double x,double z,double exposure) const {
        // A thin bevel across Voronoi bisectors avoids vertical steps.
        // Include every competing shard at a corner, not just two.
        constexpr double spacing=.8660254037844386;
        const int row=int(floor(z/spacing+.5));
        struct Candidate { int i,j,k; double distance,weight; };
        Candidate candidates[9];
        int next=0;
        double best=2.;
        for(int j=row-1;j<=row+1;++j) {
            int col=int(floor(x-.5*j+.5));
            for(int i=col-1;i<=col+1;++i) {
                int k=index(i,j);
                double u=x-i-.5*j-rock[k].x, v=z-spacing*j-rock[k].z;
                double d=u*u+v*v;
                best=std::min(best,d);
                candidates[next++]={i,j,k,d,0.};
            }
        }
        double t=std::clamp(exposure,0.,1.)*ages;
        int a=std::min(int(t),ages-1);
        double sum=0.,loss=0.,cleft=0.;
        for(auto& c:candidates) {
            double gap=c.distance-best;
            if(gap>=.24) continue;
            c.weight=1.-gap/.24;
            c.weight*=c.weight;
            const auto* wear=rock[c.k].wear;
            sum+=c.weight;
            loss+=c.weight*mix(wear[a].loss,wear[a+1].loss,t-a);
            // Candidates arrive in row order, so each earlier neighbour
            // owns the common face. Its aperture is zero at both centres.
            for(auto* p=candidates;p<&c;++p) {
                if(!p->weight) continue;
                int di=c.i-p->i,dj=c.j-p->j;
                if(!(dj==0 && di==1) && !(dj==1 && (di==0 || di==-1))) continue;
                int d=dj==0 ? 0 : di==0 ? 1 : 2;
                const auto* shared=rock[p->k].wear;
                cleft+=c.weight*p->weight*mix(shared[a].opening[d],shared[a+1].opening[d],t-a);
            }
        }
        return loss/sum+1.12*cleft/(sum*sum);
    }
};

inline const Bedrock& bedrock(uint32_t seed) {
    static std::mutex guard;
    static uint32_t key;
    static std::shared_ptr<const Bedrock> cached;
    thread_local uint32_t active;
    thread_local std::shared_ptr<const Bedrock> current;
    if(!current || active!=seed) {
        std::lock_guard<std::mutex> lock(guard);
        if(!cached || key!=seed) {
            cached=std::make_shared<Bedrock>(seed);
            key=seed;
        }
        current=cached;
        active=seed;
    }
    return *current;
}
} // namespace skybox::frost

namespace skybox {
inline double frostRetreat(Vec p,uint32_t seed,double h,double rock,double orogen,double heat,
                           double rain,double river,double dune,double wash) {
    double mountain=smooth(.09,.67,orogen)*smooth(63.,154.,h);
    double mesa=smooth(.19,.81,rock)*smooth(38.,86.,h);
    double bare=std::max(mountain,mesa)*smooth(.16,0.,river)*smooth(.14,0.,dune)*smooth(.52,0.,wash);
    if(bare<=0.) return 0.;
    // More thaw water on high, damp rock. Old cracks remain visible in
    // drier regions. Annual climate only, never the current server clock.
    double cold=smooth(.64,.16,heat-.00117*std::max(0.,h-65.));
    double moisture=smooth(0.,.6,rain+.21*mountain);
    double age=.47+.25*cold+.28*moisture;
    const auto& stone=frost::bedrock(seed);
    // Bend and stretch the beds at a much larger scale than the shards.
    // Blend projections in sphere space, including at the poles.
    Vec n=unit(p);
    double dip=noise(p/69.,seed+0x671d2u), bend=noise(p/103.,seed+0xab2b1u);
    Vec q=p+Vec{dip,bend,.63*dip-.7*bend}*22.;
    double loss=0.,total=0.;
    auto face=[&](double axis,double x,double z) {
        double weight=smooth(.38,.85,fabs(axis));
        if(weight<=0.) return;
        total+=weight;
        // Narrow cross joints split the larger, elongated slabs.
        double slab=stone.retreat((x+.34*z)/11.3,(z-.19*x)/6.9,age);
        double chip=stone.retreat((.62*x-.81*z)/5.5,(.79*x+.58*z)/3.3,age);
        loss+=weight*mix(slab,chip,.22);
    };
    face(n.x,q.y,q.z);
    face(n.y,q.z,q.x);
    face(n.z,q.x,q.y);
    return bare*loss/total;
}
} // namespace skybox
