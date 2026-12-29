#include "scenery.hpp"
#include "basin.hpp"
#include "runoff.hpp"
#include <cstdio>
#include <iomanip>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace skybox;
namespace {
void check(bool cond,const char* problem) {
    if (!cond) {
        std::cerr<<problem<<std::endl;
        throw std::runtime_error(problem);
    }
}
void checkReliefOutsideBasins() {
    // No Atlas site fits this globe. Compare the two height functions at
    // identical points, separating pure sand from non-sandy high ground.
    Planet legacy;
    legacy.radius=11000.;
    legacy.climate=true;
    Planet relief=legacy;
    relief.basin=true;
    check(!basin::available(relief),"Expected a planet without a basin lookout");
    constexpr int count=16384;
    Planet early=relief;
    early.earlyRelief=true;
    int dunes=0, peaks=0, lowlands=0;
    for(int i=0;i<count;++i) {
        double y=2.*(i+.5)/count-1., a=i*2.399963229728653, r=sqrt(1.-y*y);
        Vec n{cos(a)*r,y,sin(a)*r};
        auto old=sample(legacy,n);
        auto before=sample(early,n);
        auto now=sample(relief,n);
        const double delta=fabs(now.height-before.height);
        check(delta<=4.,"Excessive lowland change");
        if(before.height<=8. || before.height>=172. || before.river>=.17 || before.dune>=.32)
            check(delta==0.,"Lowland relief reached a protected landform");
        if(delta>.25) ++lowlands;
        bool sand=old.dune>=.999;
        bool peak=old.dune==0. && old.height>=125.;
        if(!sand && !peak) continue;
        check(std::isfinite(now.height),"Invalid relief outside basins");
        if(fabs(now.height-old.height)<.25) continue;
        if(sand && now.dune>=.999) ++dunes;
        if(peak && now.dune==0.) ++peaks;
    }
    check(dunes>1,"No wind-shaped dunes outside basins");
    check(peaks>1,"No alpine weathering outside basins");
    check(lowlands>1,"No new valley shoulders outside basins");
}
void checkBasin() {
    // Opposing slopes drain into a sloping valley. Extra rainfall should
    // deepen its floor while the same dry or flat catchment stays intact.
    auto valley=[](double x,double z){return .27*std::abs(x)+.16*(z-840.);};
    auto valleyDepth=[&](double rain) {
        basin::Runoff r;
        auto weather=[rain](double,double,double){return rain;};
        double d=r.incision(0.,1280.,valley,weather);
        check(d==r.incision(0.,1280.,valley,weather),"Runoff depends on query count");
        check(r.incision(0.,840.,valley,weather)==0.,"Unsealed runoff edge");
        if(rain>0.) {
            // Compare against an equally steep plane. A steeper valley
            // wall can erode faster even when it collects less rain.
            basin::Runoff control;
            auto plane=[](double,double z){return .16*(z-840.);};
            check(d>control.incision(0.,1280.,plane,weather),"No flow convergence");
        }
        return d;
    };
    check(valleyDepth(0.)==0. && valleyDepth(1.)>valleyDepth(.22),"No rainfall response");
    Planet classic;
    classic.climate=true;
    Planet p=classic;
    p.regional=p.basin=p.study=true;
    const Vec up{1.,0.,0.};
    const double plain=sample(p,up).height;
    check(fabs(plain-basin::datum)<2. && plain!=sample(classic,up).height,"Basin lookout");
    check(sample(p,up*-1.).height==sample(classic,up*-1.).height,"Basin changed opposite hemisphere");

    // Measure relief above the lookout's tangent plane, excluding the
    // planet's curvature. Test broad belts rather than a particular crest.
    Planet alternate=p;
    ++alternate.seed;
    double sand=0., hills=0., peaks=0., variation=0.;
    for (int x=-120;x<=120;x+=12) for (int depth=0;depth<=2400;depth+=20) {
        const Vec n=basin::axis(p.radius,x,depth);
        const auto s=sample(p,n);
        const double rise=(p.radius+s.height)*n.x-(p.radius+plain);
        check(std::isfinite(rise) && s.height<425. && s.dune>=0. && s.dune<=1.,"Invalid basin sample");
        if (depth>=340 && depth<=800 && s.dune>.5) sand=std::max(sand,rise);
        if (depth>=940 && depth<=1350) hills=std::max(hills,rise);
        if (depth>=1700 && depth<=2200) peaks=std::max(peaks,rise);
        if (depth==700) {
            variation=std::max(variation,fabs(s.height-sample(alternate,n).height));
            check(sample(p,n).height==s.height,"Basin sampling depends on query order");
        }
    }
    check(sand>17. && sand<55. && hills>sand && hills<peaks && peaks>175.,"Basin relief");
    check(variation>.01,"Basin dunes ignore seed");

    for(uint32_t seed : {3081991u,97102u,61381u}) {
        Planet natural=p;
        natural.study=false;
        natural.seed=seed;
        check(basin::available(natural),"Missing generated catchment");
        auto frame=basin::lookout(natural).axes;
        check((frame.y-up).length()>.08,"Generated lookout is fixed");
        double tallest=0., largest=0.;
        for(int x=-196;x<=196;x+=14) for(int d=280;d<2250;d+=16){
            auto s=sample(natural,basin::axis(frame,p.radius,x,d));
            check(std::isfinite(s.height) && s.height<450.,"Generated altitude invalid");
            if(s.dune>.5) largest=std::max(largest,s.height);
            tallest=std::max(tallest,s.height);
        }
        check(largest>45. && tallest>193.,"Missing wind or uplift");
        Planet fresh=natural;
        fresh.regional=false;
        check(!basin::region(fresh,frame.y*fresh.radius),"New world inherited a regional patch");
        auto site=basin::lookout(fresh);
        check(site.foot.length()>fresh.radius,"No dry survey point");
        auto dir=site.axes.y;
        auto beforeSurvey=sample(fresh,dir);
        auto again=basin::lookout(fresh);
        check((site.foot-again.foot).length()<1.e-5 &&
              sample(fresh,dir).height==beforeSurvey.height,"Survey changed the terrain");
    }
    // Starting a new elevation function must not create a vertical step.
    for(double d:{810.,1260.}) for(int x=-530;x<530;x+=31) {
        double before=sample(p,basin::axis(p.radius,x,d-.001)).height;
        double after=sample(p,basin::axis(p.radius,x,d+.001)).height;
        check(fabs(after-before)<.04,"Discontinuous basin transition");
    }
    Planet compact=p;
    compact.radius=12000.;
    for(int x=-260;x<=260;x+=17) for(int d=1580;d<=2280;d+=19) {
        double altitude=sample(compact,basin::axis(compact.radius,x,d)).height;
        check(altitude>0. && altitude<=375.,"Compact world exceeds brush clearance");
    }
    const Vec crest=basin::axis(p.radius,62.,720.);
    const double before=sample(p,crest).height;
    Planet edited=p;
    check(applyTerrain(edited,{TerrainTool::Raise,surface(p,crest),8.}),"Basin brush rejected");
    check(sample(edited,crest).height>before && sample(p,crest).height==before &&
          sample(edited,up).height==plain,"Basin brush or terrain snapshot");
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
        if (!tour || (!p.basin && id<Habitat::Tundra && id!=Habitat::Snow)) continue;
        const auto foot=n*(p.radius+s.height);
        const Frame f=northFrame(n);
        auto probe=[&](Vec v){ return dry(unit(foot+v)); };
        const double slope=hypot(probe(f.x).height-s.height,probe(f.z).height-s.height);
        if (slope>.22 || s.height<.75) continue;
        const bool coast=id==Habitat::Mangrove || id==Habitat::Coast;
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
        if (!tour || (!p.basin && i<int(Habitat::Tundra) && i!=int(Habitat::Snow))) continue;
        check(site.score>-1.e8,habitatNames[i]);
        check(int(habitatOf(dry(unit(site.foot))))==i,"Survey landing changed habitat");
        const std::string label=std::string("\"")+(i==int(Habitat::Snow)?"High Peaks":habitatNames[i])+"\"";
        write('T',label.c_str(),site);
        if(i==int(Habitat::Savanna)) write('S',"Spawn",site);
    }
    std::cout<<"\n";
}
}
int main(int argc,char** argv) {
    Planet p;
    if (argc==4 && std::string(argv[1])=="--relief") {
        p.basin=true;
        p.seed=uint32_t(std::stoul(argv[2]));
        std::ofstream out(argv[3]);
        check(bool(out),"Cannot write relief route");
        survey(p,145000,&out);
        return 0;
    }
    if (argc==2 || argc==3) {
        WildlifeSurvey fauna;
        if (argc==3) fauna.load(argv[2]);
        std::ofstream out(argv[1]);
        check(bool(out),"Cannot write preview route");
        survey(p,argc==3 ? 232000 : 145000,&out,fauna);
        return 0;
    }
    checkReliefOutsideBasins();
    checkBasin();
    for (unsigned seed:{3081991u,759937u,2981u}) {
        p.seed=seed;
        survey(p,28000,nullptr);
        Planet relief=p;
        relief.basin=true;
        survey(relief,28000,nullptr);
    }
    check(biomeMask({2.,0.,0.,.88,.72})==1,"Old coast changed");
    check(habitatOf(sample(p,{1,0,0}))==classicHabitat(sample(p,{1,0,0})),"Classic climate selection");
    return 0;
}
