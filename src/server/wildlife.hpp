#pragma once
#include "net.hpp"
#include "fish.hpp"
#include "scenery.hpp"
#include "client/mesh.hpp"
#include <unordered_set>
#include <random>
#include <unordered_map>

namespace skybox {
// The server chooses each landing. Peers receive a segment only at takeoff
// or on entering the area, and animate between the same two ground points.
class Wildlife {
    struct Species {
        int biomes, temperament;
        double rate, size, walk, run, alert, radius, chance;
        unsigned coats[habitatCount];
        int legacy=-1;
        std::string model;
        int kind=0;
        bool rabbit=false;
        int minSchool=1, maxSchool=1;
        double minDepth=.7, maxDepth=6.;
    };
    struct Animal {
        unsigned id, type, coat;
        Vec home, from, to;
        double start, duration, size, yaw;
        double next=0., running=0.;
        unsigned revision=1;
        uint64_t cell=0, perch=0;
        Vec perchRoot{};
        double lift=0.;
        Vec bend{};
        unsigned walks=0;
    };
    std::mt19937 random{9917};
    unsigned nextId=1;
    std::vector<Animal> animals;
    std::vector<Species> species;
    size_t landTypes=0;
    double last=0.;
    double rand01() {return random()/4294967296.;}

    // Reuse the same storage between ticks. Each obstacle belongs to one
    // cell on a grid wide enough to contain its full rejection diameter.
    // A stretched wall or a tower therefore never fills thousands of bins.
    struct Obstacle {
        double radius2;
        unsigned piece, next;
    };
    std::vector<Obstacle> obstacles;
    std::vector<unsigned> heads;
    std::vector<double> inverseWidths;
    unsigned bucket(int x,int y,int z,unsigned level) const {
        // Hash collisions only add candidates to the exact test below.
        unsigned hash=unsigned(x)*73856093u ^ unsigned(y)*19349663u ^
                      unsigned(z)*83492791u ^ level*2654435761u;
        return hash & (unsigned(heads.size())-1);
    }
    void indexObstacles(const Blocks& blocks) {
        unsigned bins=64;
        while (bins<blocks.size()) bins*=2;
        heads.assign(bins,0);
        inverseWidths.clear();
        obstacles.clear();
        obstacles.reserve(blocks.size());
        for (unsigned i=0;i<blocks.size();++i) {
            const auto& piece=blocks[i];
            if (foliage(piece.finish/2)) continue;
            const double radius2=2.*(piece.halfExtents().length2()+4.);
            unsigned level=0;
            double width=8.;
            while (.25*width*width<radius2) { width*=2.; ++level; }
            if (level>=inverseWidths.size()) inverseWidths.resize(level+1);
            inverseWidths[level]=1./width;
            Vec p=piece.center*inverseWidths[level];
            auto& head=heads[bucket(int(std::floor(p.x)),int(std::floor(p.y)),int(std::floor(p.z)),level)];
            obstacles.push_back({radius2,i,head});
            head=unsigned(obstacles.size()); // One-based links, zero ends a chain.
        }
    }
    bool clear(const Blocks& blocks, Vec from, Vec to) {
        if (blocks.empty()) return true;
        if (heads.empty()) indexObstacles(blocks);
        const Vec middle=(from+to)*.5;
        for (unsigned level=0;level<inverseWidths.size();++level) {
            if (!inverseWidths[level]) continue;
            // Every candidate center is within half a cell of the midpoint
            // on each axis. The interval touches at most two cells per axis.
            Vec p=middle*inverseWidths[level];
            int x=int(std::floor(p.x-.5)), y=int(std::floor(p.y-.5)), z=int(std::floor(p.z-.5));
            for (int k=0;k<8;++k) {
                auto link=heads[bucket(x+(k&1),y+((k>>1)&1),z+(k>>2),level)];
                while (link) {
                    const auto& item=obstacles[link-1];
                    link=item.next;
                    const auto& piece=blocks[item.piece];
                    if ((piece.center-middle).length2()>item.radius2) continue;
                    if (piece.withinReach(to,.20) || piece.withinReach(middle,.20)) return false;
                }
            }
        }
        return true;
    }
    static int habitat(const Planet& planet,Vec n,Vec& at) {
        auto s=sample(planet,n);
        if (planet.ocean && s.height<.24) return 0;
        at=n*(planet.radius+s.height);
        return biomeMask(s);
    }
    void populate(const Planet& planet,const Blocks& blocks,Vec center,
                  std::unordered_set<uint64_t>& occupied) {
        // One lottery per fixed patch, shared by all observers. An empty
        // patch stays empty. Revisiting or standing still never rerolls it.
        double total=0.;
        for (size_t i=0;i<landTypes;++i) total+=species[i].rate;
        if (total<=0.) return;
        constexpr double grid=3.2;
        scenery::scatterCells(planet,unit(center),grid,56.,9,
            [&](Vec n,double d,double,double r,scenery::Random rng) {
                // Scatter keeps 72% of projected cells. Correct the area
                // distortion towards the borders of each cube face.
                double density=720.*std::max({fabs(n.x),fabs(n.y),fabs(n.z)})/(grid*grid);
                double pick=r*std::max(total,density);
                if (pick>=total || animals.size()>=1536 || occupied.count(rng.cell)) return;
                unsigned i=0;
                for (;i<landTypes;++i) if ((pick-=species[i].rate)<0.) break;
                if (i==landTypes) return;
                const auto& s=species[i];
                if ((!aquatic::bird(s.kind) && d>36.) || d<3.5) return;
                Vec at;
                int mask=habitat(planet,n,at);
                if (!(mask&s.biomes) || !clear(blocks,at,at)) return;
                unsigned coat=0;
                while ((1<<coat)!=mask) ++coat;
                animals.push_back({nextId++,i,s.coats[coat],at,at,at,last,0.,
                                   s.size*(.87+.23*rng.get()),rng.get()*6.2831853,last+rand01()*3.});
                animals.back().cell=rng.cell;
                occupied.insert(rng.cell);
            });
    }
    double patrolAngle(const Species& s,uint64_t cell,double orbit) const {
        const double phase=hash32(uint32_t(cell)^uint32_t(cell>>32))*(6.2831853/4294967296.);
        return std::remainder(phase+last*std::min(.72,.86*s.walk/orbit),6.283185307179586);
    }
    static double patrolRadius(const Species& s) {
        return std::min(s.radius*.79,std::max(.6,s.walk*2.9));
    }
    // A separate lottery per school keeps the land and bird distributions
    // stable when a host enables or disables fish. All siblings occupy one
    // scatter cell, shared by observers swimming into the same inlet.
    void shoals(const Planet& planet,const Blocks& blocks,Vec center,
                std::unordered_set<uint64_t>& occupied,size_t& fishCount) {
        if (!planet.ocean || center.length()>planet.radius+24. || fishCount>=512) return;
        double total=0.;
        for (auto i=landTypes;i<species.size();++i) total+=species[i].rate;
        if (total<=0.) return;
        constexpr double grid=5.;
        unsigned added=0;
        scenery::scatterCells(planet,unit(center),grid,29.,10,
            [&](Vec n,double d,double,double r,scenery::Random rng) {
                const double density=720.*std::max({fabs(n.x),fabs(n.y),fabs(n.z)})/(grid*grid);
                double pick=r*std::max(total,density);
                if (pick>=total || d<2. || occupied.count(rng.cell) || added>=48 || fishCount>=512) return;
                unsigned i=unsigned(landTypes);
                for (;i<species.size();++i) if ((pick-=species[i].rate)<0.) break;
                if (i==species.size()) return;
                const auto& s=species[i];
                const Sample water=sample(planet,n);
                const int biome=aquatic::habitat(water);
                if (!(s.biomes&biome)) return;
                int coat=0;
                while ((1<<coat)!=biome) ++coat;
                double length=s.size*aquatic::models[s.kind-aquatic::first].length;
                double top=std::max(s.minDepth,.29+.46*length);
                double bottom=std::min(s.maxDepth,-water.height-.32-.49*length);
                if (bottom<top) return;
                const double depth=mix(top,bottom,rng.get());
                const Vec anchor=n*(planet.radius-depth);
                if ((anchor-center).length2()>32.*32.) return;
                const Frame basis=northFrame(n);
                double heading=patrolAngle(s,rng.cell,patrolRadius(s));
                double layout=rng.get()*6.2831853;
                const int count=s.minSchool+int(rng.get()*(1+s.maxSchool-s.minSchool));
                for (int j=0;j<count && added<48 && fishCount<512 && animals.size()<1536;++j) {
                    // A staggered spiral gives a shoal breadth and vertical
                    // separation without stacking every fish on the leader.
                    double theta=layout+2.39996*j;
                    double spread=sqrt(double(j))*(.23+.73*length);
                    Vec offset=(basis.x*sin(theta)+basis.z*cos(theta))*spread;
                    double level=std::clamp(depth+(rng.get()-.5)*std::min(.51,1.5*spread),top,bottom);
                    Vec facing=unit(anchor+offset);
                    Vec at=facing*(planet.radius-level);
                    if ((j && sample(planet,facing).height> -level-.31-.48*length) ||
                        !clear(blocks,at,at)) continue;
                    animals.push_back({nextId++,i,s.coats[coat],at,at,at,last,0.,
                                       s.size*(.84+.25*rng.get()),heading,last+.24*rng.get()});
                    animals.back().cell=rng.cell;
                    occupied.insert(rng.cell);
                    ++added;
                    ++fishCount;
                }
            });
    }
    static Vec swimmingPoint(const Animal& a,double time) {
        if (a.duration<=0.) return a.to;
        return aquatic::position(a.from,a.to,a.bend,std::clamp((time-a.start)/a.duration,0.,1.));
    }
    void swim(Animal& a,const Species& s,const Planet& planet,const Blocks& blocks,Vec nearest) {
        Vec from=swimmingPoint(a,last), away=from-nearest;
        bool alert=s.temperament!=1 && away.length2()<s.alert*s.alert;
        // Interrupt a patrol to evade an approaching swimmer. Don't restart
        // the escape every tick while the swimmer is still inside the radius.
        if (last<a.next && (!alert || last<a.running)) return;
        auto f=northFrame(unit(from));
        double length=a.size*aquatic::models[s.kind-aquatic::first].length;
        const double orbit=patrolRadius(s);
        const double angle=patrolAngle(s,a.cell,orbit);
        // Schoolmates share a circling target relative to their own home,
        // with a small independent weave. They regroup after a scare.
        Vec patrol=a.home-from+(f.x*sin(angle)+f.z*cos(angle))*orbit;
        Vec desired=alert ? away*(s.temperament==0 ? 1. : -1.) : patrol;
        double yaw=atan2(dot(desired,f.x),dot(desired,f.z))+.12*sin(last*1.41+a.id);
        bool dart=alert || last<a.running || rand01()<s.chance;
        const double speed=(dart ? s.run : s.walk)*(.93+.14*rand01());
        double duration=std::min((dart?.58:1.71)*(.84+.32*rand01()),2.6/speed);
        double travel=speed*duration;
        const double nearSurface=std::max(s.minDepth,.29+.42*length);
        double level=planet.radius-from.length();
        double cruise=planet.radius-a.home.length()+.29*sin(angle*1.95+.13*a.id);
        double vertical=alert && dot(away,f.y)<0. ? .25*travel : cruise-level;
        double depth=std::clamp(level+std::clamp(vertical,-.22*travel,.27*travel),nearSurface,s.maxDepth);
        double incoming=a.yaw;
        if (last<a.start+a.duration) {
            Vec dir=aquatic::tangent(a.from,a.to,a.bend,(last-a.start)/a.duration);
            incoming=atan2(dot(dir,f.x),dot(dir,f.z));
        }
        for(int trial=0;trial<5;++trial) {
            // At a bank try progressively wider turns. A shorter, climbing
            // last resort also lets fish leave a shallow pocket.
            double wanted=yaw+(trial==0 ? 0. : trial==1 ? 1.06 : trial==2 ? -1.06 : trial==3 ? 2.4 : -2.4);
            double turn=std::remainder(wanted-incoming,6.283185307179586);
            // Ordinary strokes start tangent to the previous stroke and
            // swing through twice the angle between heading and chord.
            // Evading a swimmer or the bank can require a sharper pivot.
            double halfTurn=std::clamp(.59*turn,-.62,.62);
            double heading=trial || alert ? wanted : incoming+halfTurn;
            double span=trial<3 ? travel : .48*travel;
            Vec direction=f.x*sin(heading)+f.z*cos(heading);
            double target=trial<3 ? depth : std::max(nearSurface,level-.17*span);
            Vec to=unit(from+direction*span)*(planet.radius-target);
            Vec delta=to-from;
            // Bend in the horizontal plane only. Endpoints alone then bound
            // the dive depth even during a sharp turn under the surface.
            Vec side=f.x*cos(heading)-f.z*sin(heading);
            Vec bend=side*(-.5*span*tan(halfTurn));
            bool open=true;
            Vec prior=from;
            int steps=std::max(2,int(ceil(span/.48)));
            for (int j=1;j<=steps;++j) {
                Vec at=aquatic::position(from,to,bend,double(j)/steps);
                double floor=planet.radius+sample(planet,unit(at)).height;
                if (at.length()<floor+.28+.44*length || !clear(blocks,prior,at)) {
                    open=false;
                    break;
                }
                prior=at;
            }
            if (!open) continue;
            a.from=from;
            a.to=to;
            a.bend=bend;
            Vec exit=delta-bend*2.;
            a.yaw=atan2(dot(exit,f.x),dot(exit,f.z));
            a.start=last;
            a.duration=span/speed;
            a.next=last+a.duration;
            if (alert) a.running=last+1.1;
            ++a.revision;
            return;
        }
        a.next=last+.55;
        a.running=a.next;
    }
    // A zero-lift segment is a short foraging walk. Its endpoints and
    // clock use the same replication path as flight. Never walk off a limb.
    bool forage(Animal& a,const Species& s,const Planet& planet,const Blocks& blocks) {
        const auto f=northFrame(unit(a.to));
        double yaw=a.yaw+(rand01()-.5)*2.4;
        double distance=(s.kind==9?.24:.41)*(.8+.91*rand01())*a.size;
        Vec step=(f.x*sin(yaw)+f.z*cos(yaw))*distance;
        Vec at;
        if (!(habitat(planet,unit(a.to+step),at)&s.biomes) ||
            fabs(at.length()-a.to.length())>.32*distance || !clear(blocks,a.to,at)) return false;
        a.from=a.to;
        a.to=at;
        a.start=last;
        a.duration=std::clamp(distance/std::max(.12,s.walk*.67),.54,1.24);
        a.yaw=yaw;
        a.lift=0.;
        a.next=last+a.duration+1.05+rand01()*1.6;
        ++a.revision;
        return true;
    }
    void fly(Animal& a,const Species& s,const Planet& planet,const Blocks& blocks,
             const ClearedPlants& cleared,Vec away,bool alert) {
        Frame f=northFrame(unit(a.to));
        Vec home=a.home-a.to;
        bool returning=home.length2()>s.radius*s.radius;
        Vec desired=alert ? away : home;
        double angle=alert || returning ? atan2(dot(desired,f.x),dot(desired,f.z)) : rand01()*6.2831853;
        // Make a second canopy search if the first site is open ground.
        // Gulls settle on shore more often than woodland birds.
        bool seekBranch=rand01()<(s.kind==11 ? .48 : .94);
        for (int trial=0;trial<5;++trial) {
            double yaw=angle+(rand01()-.5)*(trial ? 5.8 : .96);
            double length=(s.kind==10 ? 28. : 17.)+rand01()*18.;
            Vec ground;
            if (!(habitat(planet,unit(a.to+(f.x*sin(yaw)+f.z*cos(yaw))*length),ground)&s.biomes)) continue;
            WildHit perch;
            Vec perchRoot;
            if (seekBranch && trial<2) {
                perch=treePerch(planet,ground,cleared,&perchRoot);
                if (!perch.id) continue;
            }
            Vec to=perch.id ? perch.point : ground;
            Vec delta=to-a.to;
            double distance=delta.length();
            if (distance<5. || distance>50. || (to-a.home).length2()>55.*55. ||
                (alert && dot(away,delta)<0.) || !clear(blocks,to,to)) continue;
            double lift=(s.kind==10 ? 9. : 3.5)+distance*(.105+.11*rand01());
            // A fixed parabolic arc is enough to reproduce the path on
            // every client. Raise it over ridges and reject obstructed arcs.
            int steps=int(ceil(distance/1.5));
            for (int j=1;j<steps;++j) {
                double t=double(j)/steps;
                Vec p=a.to+delta*t;
                double minHeight=planet.radius+sample(planet,unit(p)).height+.24;
                lift=std::max(lift,(minHeight-p.length())/(4.*t*(1.-t)));
            }
            if (lift>22.) continue;
            bool open=true;
            Vec prev=a.to;
            for (int j=1;j<=steps;++j) {
                double t=double(j)/steps;
                Vec p=a.to+delta*t;
                p=p+unit(p)*(4.*t*(1.-t)*lift);
                if (!clear(blocks,prev,p)) {open=false;break;}
                prev=p;
            }
            if (!open) continue;
            a.from=a.to;
            a.to=to;
            a.yaw=atan2(dot(delta,f.x),dot(delta,f.z));
            a.perch=perch.id;
            a.perchRoot=perchRoot;
            a.start=last;
            a.lift=lift;
            a.duration=std::clamp((distance+1.13*lift)/(.89*s.run),2.6,11.);
            a.walks=0;
            a.next=last+a.duration+2.+rand01()*(perch.id ? 11. : 7.);
            ++a.revision;
            return;
        }
        a.next=last+1.;
    }
    void hop(Animal& a,const Species& s,const Planet& planet,const Blocks& blocks,Vec away,
             bool alert,const std::vector<Vec>& observers) {
        if (alert && s.temperament==2 && away.length2()<2.25) return;
        const auto f=northFrame(unit(a.to));
        auto bearing=[&](Vec d) { return atan2(dot(d,f.x),dot(d,f.z)); };
        constexpr double circle=6.283185307179586;
        // Steer back in a broad curve. Snapping to the home bearing as soon
        // as a sprint crosses the roam radius sent rabbits back at players.
        const Vec home=a.home-a.to;
        const double pull=smooth(.68*s.radius,s.radius,home.length());
        const double toward=std::remainder(bearing(home)-a.yaw,circle);
        const double course=alert ? bearing(s.temperament==0 ? away : away*(-1.))
                                  : a.yaw+pull*std::clamp(toward,-.85,.85);
        // A spontaneous skip is a single longer hop, never a flight burst.
        // Retain pack speeds for escape but bound travel per landing.
        const bool skip=!alert && rand01()<s.chance;
        const double speed=alert ? s.run : skip ? std::min(s.run,s.walk*1.55) : s.walk;
        const double stride=alert ? .91+.17*rand01() : skip ? .46+.14*rand01() : .26+.13*rand01();
        const double length=std::min({stride*a.size,.38*speed,1.15});
        const double angle=course+(rand01()-.5)*(alert ? .36 : 1.12);
        const double side=rand01()<.5 ? 1. : -1.;
        for (double offset:{0.,side*.77,-side*.77,side*1.5,-side*1.5}) {
            const double yaw=std::remainder(angle+offset,circle);
            if (!alert && fabs(std::remainder(yaw-a.yaw,circle))>1.45) continue;
            Vec at;
            const Vec step=(f.x*sin(yaw)+f.z*cos(yaw))*length;
            if (!(habitat(planet,unit(a.to+step),at)&s.biomes) ||
                fabs(at.length()-a.to.length())>.04+.65*length || !clear(blocks,a.to,at)) continue;
            // A second observer must not send the next bound straight back
            // at the first. Outside flight, graze along the edge of the area.
            if (s.temperament==0 && std::any_of(observers.begin(),observers.end(),[&](Vec p) {
                return (at-p).length2()<std::min(s.alert*s.alert,away.length2());
            })) continue;
            a.from=a.to;
            a.to=at;
            a.yaw=yaw;
            // Announce the landing early, allowing a planted turn before
            // takeoff on the same server clock for every observer.
            a.start=last+.12;
            a.duration=std::max(alert ? .17 : .21,(at-a.from).length()/speed);
            a.next=a.start+a.duration+1.15+rand01()*2.45;
            ++a.revision;
            return;
        }
        a.next=last+.75;
    }
    void move(Animal& a, const Planet& planet, const Blocks& blocks, Vec nearest, const ClearedPlants& cleared,
              const std::vector<Vec>& observers) {
        if (last < a.start+a.duration) return;
        const Species& s=species[a.type];
        Vec away=a.to-nearest;
        bool alert=s.temperament!=1 && away.length2()<s.alert*s.alert;
        if (aquatic::bird(s.kind)) {
            if (!a.perch && !alert && last>=a.next && a.walks<2 &&
                rand01()<(s.kind==10?.23:.69) && forage(a,s,planet,blocks)) {
                ++a.walks;
                return;
            }
            if ((a.perch && (cleared.count(a.perch) || sceneryCleared(planet,a.perchRoot))) || last>=a.next ||
                (alert && last>=a.start+a.duration+.12))
                fly(a,s,planet,blocks,cleared,away,alert);
            return;
        }
        if (!alert && last<a.next) return;
        if (s.rabbit) {
            hop(a,s,planet,blocks,away,alert,observers);
            return;
        }
        auto f=northFrame(unit(a.to));
        bool returning=(a.home-a.to).length2()>s.radius*s.radius;
        double angle=a.yaw;
        if (alert || returning) {
            Vec desired=alert ? away*(s.temperament==0 ? 1. : -1.) : a.home-a.to;
            if (alert && s.temperament==2 && away.length2()<2.25) return;
            angle=atan2(dot(desired,f.x),dot(desired,f.z));
        }
        if (alert) a.running=last+.53;
        else if (last>=a.running && rand01()<s.chance) a.running=last+.55+rand01()*.98;
        bool run=last<a.running;
        double speed=run ? s.run : s.walk;
        double stride=s.kind ? (run ? .49 : 1.1) : (run ? .25 : .38);
        double duration=std::min(stride+rand01()*.106,2.1/speed);
        double length=duration*speed;
        angle+=(rand01()-.5)*(alert ? .49 : returning || run ? .94 : 4.7);
        for (int trial=0;trial<4;trial++) {
            double heading=angle+(trial==0 ? 0. : trial==1 ? .9 : trial==2 ? -.9 : 2.93);
            Vec dir=f.x*sin(heading)+f.z*cos(heading), at;
            if (!(habitat(planet,unit(a.to+dir*length),at)&s.biomes) ||
                fabs(at.length()-a.to.length())>.08+.76*length || !clear(blocks,a.to,at)) continue;
            a.from=a.to;
            a.to=at;
            a.yaw=heading;
            a.start=last;
            a.duration=duration;
            a.next=last+duration+(run ? 0. : .3+rand01()*2.7);
            ++a.revision;
            return;
        }
        a.next=last+.7;
    }
public:
    void reset(const std::string& specs) {
        animals.clear();
        species.clear();
        std::istringstream data(specs);
        for (std::string line;std::getline(data,line);) {
            Species s{};
            std::istringstream row(line);
            row>>s.biomes>>s.rate>>s.size>>s.walk>>s.run>>s.alert>>s.radius>>s.chance>>s.temperament;
            for (auto& coat:s.coats) row>>coat;
            if (row && std::getline(row>>std::ws,s.model,'|') && species.size()<64) {
                if (!s.model.empty() && s.model.back()==' ') s.model.pop_back();
                std::istringstream kind(s.model.substr(s.model.find_last_of(' ')+1));
                if (!(kind>>s.kind) || s.kind<0 || s.kind>=aquatic::modelCount) continue;
                // Custom part-based models share kind zero with the rabbit.
                if (!s.kind) {
                    std::istringstream model(s.model);
                    double ears,tail;
                    unsigned parts;
                    s.rabbit=(model>>ears>>tail>>parts) && !parts;
                }
                if (aquatic::fish(s.kind) && (!(row>>s.minSchool>>s.maxSchool>>s.minDepth>>s.maxDepth) ||
                    s.minSchool<1 || s.maxSchool>8 || s.minSchool>s.maxSchool ||
                    !(s.minDepth>=.35 && s.minDepth<=s.maxDepth && s.maxDepth<=64.))) continue;
                species.push_back(s);
            }
        }
        // Legacy WATCHWILD clients understand only the land/bird prefix.
        auto pivot=std::stable_partition(species.begin(),species.end(),
            [](const Species& s){ return !aquatic::fish(s.kind); });
        landTypes=size_t(pivot-species.begin());
        // Keep the original type indices compact for clients predating
        // biome packs, even if a new mammal sorts before an old bird.
        int index=0;
        for (auto& s:species)
            if (s.kind<aquatic::first+aquatic::count && index<32) s.legacy=index++;
    }
    template<class Peer> int wireType(const Peer& p,size_t i) const {
        if (p.watchesBiomes) return int(i);
        int id=species[i].legacy;
        return !p.watchesFish && (i>=landTypes || id>=16) ? -1 : id;
    }
    template<class Peer> void subscribe(Peer& p) {
        p.watchesWild=true;
        p.wildNext=0.;
        p.seenWild.clear();
        p.net.sendLine("WILD_RESET");
        for (size_t i=0;i<species.size();++i)
            if (const int id=wireType(p,i); id>=0)
                p.net.sendLine("WILD_TYPE",id,species[i].model);
    }
    template<class Players> void tickNear(double time,const Planet& planet,const Blocks& blocks,Players& players,
                                         const ClearedPlants& cleared) {
        if (species.empty() || time-last<.080) return;
        last=time;
        // Cars can move and blocks may be edited between ticks. Rebuild
        // lazily only when a habitat check actually needs a collision query.
        heads.clear();
        std::vector<Vec> observers;
        for (auto& p:players) if (p.ready && p.watchesWild && !p.sync)
            observers.push_back(p.body.foot);
        std::unordered_set<uint64_t> occupied;
        size_t fishCount=0;
        animals.erase(std::remove_if(animals.begin(),animals.end(),[&](Animal& a) {
            const auto& s=species[a.type];
            bool fish=aquatic::fish(s.kind);
            double range=fish ? 41. : aquatic::bird(s.kind) ? 80. : 54.;
            const Vec current=fish ? swimmingPoint(a,last) : a.to;
            double best=range*range;
            Vec closest{};
            bool active=false;
            for (auto pos:observers) {
                if ((a.home-pos).length2()<range*range) active=true;
                double d=(current-pos).length2();
                if (d<best) {closest=pos; best=d;}
            }
            if (!active) return true;
            if (fish) {
                ++fishCount;
                swim(a,s,planet,blocks,closest);
            } else if (closest.length2() || (a.to-a.home).length2()>1.)
                move(a,planet,blocks,closest,cleared,observers);
            occupied.insert(a.cell);
            return false;
        }),animals.end());
        for (auto& p:players) if (p.ready && p.watchesWild && !p.sync &&
            (last>=p.wildNext || (p.wildCenter-p.body.foot).length2()>36.)) {
            populate(planet,blocks,p.body.foot,occupied);
            if (p.watchesFish) shoals(planet,blocks,p.body.foot,occupied,fishCount);
            p.wildCenter=p.body.foot;
            p.wildNext=last+2.;
        }
        for (auto& p:players) if (p.ready && p.watchesWild && !p.sync && p.net.out.size()<65536) {
            std::unordered_map<unsigned,unsigned> now;
            unsigned visibleFish=0;
            for (auto& a:animals) {
                bool fish=a.type>=landTypes;
                if (wireType(p,a.type)<0 || (fish && visibleFish>=64)) continue;
                bool bird=aquatic::bird(species[a.type].kind);
                double range=fish ? 32. : bird ? 74. : 42.;
                if (now.size()>=256 || ((a.to-p.body.foot).length2()>range*range &&
                    ((!bird && !fish) || last>a.start+a.duration || (a.from-p.body.foot).length2()>range*range))) continue;
                if (fish) ++visibleFish;
                now.emplace(a.id,a.revision);
                auto it=p.seenWild.find(a.id);
                if (it!=p.seenWild.end() && it->second==a.revision) continue;
                const int type=wireType(p,a.type);
                if (fish)
                    p.net.sendLine("WILD",a.id,type,a.coat,a.from,a.to,a.start,a.duration,a.size,a.yaw,a.bend);
                else if (bird)
                    p.net.sendLine("WILD",a.id,type,a.coat,a.from,a.to,a.start,a.duration,a.size,a.yaw,a.lift);
                else
                    p.net.sendLine("WILD",a.id,type,a.coat,a.from,a.to,a.start,a.duration,a.size,a.yaw);
            }
            for (auto& old:p.seenWild)
                if (!now.count(old.first)) p.net.sendLine("WILD_DROP",old.first);
            p.seenWild.swap(now);
        }
    }
};
} // namespace skybox
