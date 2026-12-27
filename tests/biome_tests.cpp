#include "scenery.hpp"
#include <cstdio>
#include <iomanip>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace skybox;
namespace {
void check(bool cond,const char* problem) {
    if (!cond) throw std::runtime_error(problem);
}
struct Site {
    Vec foot, east;
    double score=-1.e9;
    int count=0;
};
using Survey=std::array<Site,habitatCount>;
// Offline route selection only. The simulation still owns every spawn,
// including whether an animal has wandered away before the player arrives.
struct WildlifeSurvey {
    std::array<double,10> low{},high{};
    double total=0.;
    void load(const char* file) {
        int kind; double rate;
        std::ifstream in(file);
        while (in>>kind>>rate) {
            if (kind>=23 && kind<33) {
                low[kind-23]=total;
                high[kind-23]=total+rate;
            }
            total+=rate;
        }
        check(total>0.,"Missing spawn table");
    }
    Vec nearby(const Planet& p,Vec n,Habitat id) const {
        const int slot=int(id)-int(Habitat::Tundra);
        if (total<=0. || slot<0) return {};
        Vec sight{};
        double best=100.;
        scenery::scatterCells(p,n,3.2,21.,9,[&](Vec at,double d,double,double r,scenery::Random) {
            if (d<7.) return;
            const double roll=r*std::max(total,720.*std::max({fabs(at.x),fabs(at.y),fabs(at.z)})/(3.2*3.2));
            if (roll<low[slot] || roll>=high[slot]) return;
            auto patch=sample(p,at);
            if (patch.height<.5 || habitatOf(patch)!=id) return;
            double dist=fabs(d-12.);
            if (dist<best) {best=dist; sight=unit(at-n);}
        });
        return sight;
    }
};
void survey(Planet p,int count,std::ostream* tour,const WildlifeSurvey& fauna={}) {
    p.climate=true;
    Survey sites{};
    int land=0, arctic=0, icy=0, equator=0, hot=0;
    double high=0.;
    auto dry=[&](Vec n) { return sample(p,n); };
    for (int i=0;i<count;++i) {
        const double y=2.*(i+.5)/count-1., a=i*2.399963229728653, r=sqrt(1.-y*y);
        Vec n{cos(a)*r,y,sin(a)*r};
        auto s=dry(n);
        check(std::isfinite(s.height) && s.height<425.,"Unsafe peak height");
        if (s.height<.32) continue;
        ++land;
        const auto id=habitatOf(s);
        auto& site=sites[int(id)];
        ++site.count;
        double sum=0.;
        int seen=0;
        visitHabitats(s,[&](Habitat type,double weight){
            check(!(seen&(1<<int(type))) && weight>0 && weight<=1.,"Invalid biome blend");
            seen|=1<<int(type);
            sum+=weight;
        });
        check(fabs(sum-1.)<1e-8 && (seen&biomeMask(s)),"Coverage mismatch");
        if (fabs(y)>.97) {++arctic; icy+=s.heat<.14;}
        if (fabs(y)<.18) {++equator; hot+=s.heat>.68;}
        high=std::max(high,s.height);
        if (!tour || (id<Habitat::Tundra && id!=Habitat::Snow)) continue;
        const auto foot=n*(p.radius+s.height);
        const Frame f=northFrame(n);
        auto probe=[&](Vec v){ return dry(unit(foot+v)); };
        const double slope=hypot(probe(f.x).height-s.height,probe(f.z).height-s.height);
        if (slope>.22 || s.height<.75) continue;
        const bool coast=id==Habitat::Mangrove;
        int nearby=0;
        bool safe=true;
        for(int j=0;j<8;++j) {
            auto ray=f.forward(j*.7853981634);
            if (fabs(probe(ray*3.5).height-s.height)>1.5 ||
                (!coast && fabs(probe(ray*10.).height-s.height)>5.)) safe=false;
            const auto patch=probe(f.forward(j*.7853981634)*(coast?12.:32.));
            nearby+=patch.height>.24 && habitatOf(patch)==id;
        }
        if (!safe || (nearby<(coast?2:5) && site.score>0.)) continue;
        const Vec animal=fauna.nearby(p,n,id);
        for (int j=0;j<(animal.length2()>0. ? 7 : 6);++j) {
            const auto forward=j==6 ? unit(animal+cross(n,animal)*.19) : f.forward(j*1.047197551);
            auto near=probe(forward*7.), mid=probe(forward*24.), far=probe(forward*215.);
            double score=nearby*3.-slope*32.-fabs(near.height-s.height)*1.7;
            score+=habitatOf(near)==id ? 4. : -4.;
            score+=std::clamp(s.height-mid.height,-6.,4.);
            if (coast) score+=mid.height<0 ? 16. : -6.;
            else score+=habitatOf(mid)==id ? 3. : -3.;
            if (id==Habitat::Snow) {
                // Look across a pass at a taller peak rather than down at
                // a featureless summit plateau.
                score+=std::min(215.,s.height)*.20+std::clamp(far.height-s.height,0.,120.)*.14;
                score+=std::clamp(probe(forward*460.).height-s.height,0.,110.)*.082;
            }
            else {
                const double rise=far.height-s.height;
                score+=std::clamp(rise/18.,-1.,2.)-std::max(0.,rise-27.)*.48;
                if (id==Habitat::Steppe || id==Habitat::Tundra || id==Habitat::ColdDesert)
                    score+=std::clamp((s.height-probe(forward*95.).height)*.48,-13.,9.);
                if (id==Habitat::Taiga) score+=std::clamp(s.height/8.,0.,12.);
                if (id==Habitat::Steppe) score-=s.rock*16.;
                if (j==6) score+=29.;
            }
            if (score>site.score) {site.foot=foot; site.east=unit(cross(forward,n)); site.score=score;}
        }
    }
    check(land>count/16,"No land");
    check(!arctic || icy>.93*arctic,"Warm polar land");
    check(!equator || hot>.85*equator,"Cold equator");
    std::cout<<"seed "<<p.seed<<" samples "<<count<<" land "<<land<<" cold polar "<<icy<<"/"<<arctic
        <<" warm equator "<<hot<<"/"<<equator<<" highest "<<high<<" m\n";
    auto write=[&](char type,const char* name,const Site& site) {
        auto a=site.foot,b=site.east;
        *tour<<std::setprecision(17)<<type<<" "<<name<<" "<<a.x<<" "<<a.y<<" "<<a.z<<" "<<b.x<<" "<<b.y<<" "<<b.z<<"\n";
    };
    for (int i=0;i<habitatCount;++i) {
        auto& site=sites[i];
        std::cout<<habitatNames[i]<<" "<<site.count<<"  ";
        if (i%4==3) std::cout<<"\n";
        if (p.seed==3081991 && i>=int(Habitat::Tundra)) check(site.count,"Missing biome on default world");
        if (!tour || (i<int(Habitat::Tundra) && i!=int(Habitat::Snow))) continue;
        check(site.score>-1.e8,habitatNames[i]);
        const std::string label=std::string("\"")+(i==int(Habitat::Snow)?"High Peaks":habitatNames[i])+"\"";
        write('T',label.c_str(),site);
        if(i==int(Habitat::Savanna)) write('S',"Spawn",site);
    }
    std::cout<<"\n";
}
}
int main(int argc,char** argv) {
    Planet p;
    if (argc==2 || argc==3) {
        WildlifeSurvey fauna;
        if (argc==3) fauna.load(argv[2]);
        std::ofstream out(argv[1]);
        check(bool(out),"Cannot write preview route");
        survey(p,argc==3 ? 232000 : 145000,&out,fauna);
        return 0;
    }
    for (unsigned seed:{3081991u,759937u,2981u}) {
        p.seed=seed;
        survey(p,28000,nullptr);
    }
    check(biomeMask({2.,0.,0.,.88,.72})==1,"Old coast changed");
    check(habitatOf(sample(p,{1,0,0}))==classicHabitat(sample(p,{1,0,0})),"Classic climate selection");
    return 0;
}
