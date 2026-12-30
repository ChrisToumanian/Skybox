// Included inside skybox after seededSample. A small rain-shadow basin
// connecting an alluvial apron, a transverse dune field and an alpine divide.
namespace basin {
namespace {
struct Drift { double x,z,rise,length,bend,skew; };
struct Summit { double x,z,top,across,along,cap; };
struct Region {
    Frame frame;
    uint32_t key;
    std::vector<Drift> dunes;
    std::vector<Summit> range;
    double tilt=1.,sand=1.,relief=1.,skew=0.;
    std::shared_ptr<Runoff> runoff=std::make_shared<Runoff>();
};
#include "basin_reference.inl"

static void populate(Region& r) {
    scenery::Random random{r.key};
    auto roll=[&](){ return random.get(); };
    r.tilt=roll()<.5 ? -1. : 1.;
    r.skew=roll()*86.-43.;
    r.sand=.81+.31*roll();
    r.relief=.87+.21*roll();
    // A wind field sorts the saltating sand by fetch. Older, larger
    // dunes have wider spacing and longer horns than the youngest row.
    for(double row=344.;row<797.;) {
        double fetch=smooth(298.,801.,row),size=5.+26.*fetch;
        double x=-166.+roll()*size;
        for(;x<162.;x+=size*(1.62+1.17*roll())) {
            double mass=size*(.62+.56*roll());
            double length=17.+size*(1.44+roll());
            r.dunes.push_back({x,row+length*(roll()-.5),mass,length,
                               (.21+.29*roll())*length,.72*(roll()-.5)});
        }
        row+=24.+size*(2.2+1.33*roll());
    }
    // Intersecting headwalls share the same long-wavelength uplift.
    for(double x=-710.;x<785.;x+=19.+41.*roll()) {
        double shoulder=noise({x/136.,0.,0.},r.key+135);
        double top=204.+25.*shoulder+10.*roll()+.042*r.tilt*x;
        r.range.push_back({x,1910.+106.*roll(),top,42.+45.*roll(),
                           74.+56.*roll(),4.+9.*roll()});
    }
}

// Index distributed catchments on the sphere. Only inland, relatively
// dry belts can host an erg against a mountain divide. Reject river beds
// and allow a buffer for the transition to the surrounding terrain.
struct Atlas {
    std::vector<Region> sites;
    static constexpr int bins=20;
    std::array<std::vector<int>,bins*bins*bins> cells;
    static int cell(double x) { return std::clamp(int((1.+x)*(.5*bins)),0,bins-1); }
    static int id(int x,int y,int z) {return (x*bins+y)*bins+z;}
    explicit Atlas(const Planet& p) {
        if (p.study) {
            Region r{northFrame({1,0,0}),p.seed};
            referenceLayout(r);
            sites.push_back(std::move(r));
        } else if (p.radius>=12000.) {
            scenery::Random rng{p.seed^0x8ad4981du};
            const auto& terrain=geography(p.seed);
            int count=std::clamp(int(p.radius/900.),6,150);
            for (int k=0;k<3200 && int(sites.size())<count;k++) {
                double lat=.18+.36*rng.get(),lon=6.283185307* rng.get();
                if (rng.get()<.5) lat=-lat;
                double s=sqrt(1.-lat*lat);
                Vec up{s*cos(lon),lat,s*sin(lon)};
                if (terrain.landmass(up)<.092) continue;
                auto basis=northFrame(up);
                double angle=(rng.get()-.5)*.56;
                Frame frame=orient(up,basis.x*cos(angle)+basis.z*sin(angle));
                bool clear=true;
                for (const auto& site:sites)
                    if((site.frame.y-up).length2()*p.radius*p.radius<6450.*6450.) {clear=false;break;}
                if(!clear) continue;
                for(double d : {0.,680.,1390.,2100.}) {
                    auto candidate=seededSample(p,axis(frame,p.radius,0.,d));
                    if(candidate.height<6. || candidate.river>.02 ||
                        (d==0. && (candidate.moisture>.48 || candidate.heat<.44))) {clear=false;break;}
                }
                if (!clear) continue;
                Region r{frame,hash32(p.seed+unsigned(k)*683u)};
                populate(r);
                sites.push_back(std::move(r));
            }
        }
        for(int i=0;i<int(sites.size());++i) {
            Vec c=sites[i].frame.y;
            double a=3300./p.radius;
            for(int x=cell(c.x-a);x<=cell(c.x+a);++x)
                for(int y=cell(c.y-a);y<=cell(c.y+a);++y)
                    for(int z=cell(c.z-a);z<=cell(c.z+a);++z) cells[id(x,y,z)].push_back(i);
        }
    }
    const Region* find(Vec n,double r,double distance) const {
        for(int i:cells[id(cell(n.x),cell(n.y),cell(n.z))])
            if((n-sites[i].frame.y).length2()*r*r<distance*distance) return &sites[i];
        return nullptr;
    }
};
// Share immutable controls between the sampler, mesher and renderer.
// Retain the active atlas per worker, so vertex queries take no locks.
const Atlas& atlas(const Planet& p) {
    using Key=std::tuple<uint32_t,double,bool,bool>;
    static std::mutex mutex;
    static Key key;
    static std::shared_ptr<const Atlas> shared;
    thread_local Key currentKey;
    thread_local std::shared_ptr<const Atlas> local;
    Key query{p.seed,p.radius,p.study,p.weathered};
    if(!local || currentKey!=query) {
        std::lock_guard<std::mutex> lock(mutex);
        if (!shared || key!=query) {
            shared=std::make_shared<Atlas>(p);
            key=query;
        }
        local=shared;
        currentKey=query;
    }
    return *local;
}

struct Relief {
    const Region& region;
    uint32_t seed;
    // Two-dimensional value noise in the site's metre coordinates. Integer
    // lattice hashes make every query independent of tile and traversal order.
    double field(double x,double z,unsigned channel,Vec* gradient=nullptr) const {
        int i=int(floor(x)), j=int(floor(z));
        const uint32_t a=0x9e3779b1u,b=0x85ebca77u;
        uint32_t k=seed+channel*19531u+uint32_t(i)*a+uint32_t(j)*b;
        double u=x-i,v=z-j;
        double h00=hash32(k),h10=hash32(k+a),h01=hash32(k+b),h11=hash32(k+a+b);
        constexpr double scale=2./4294967295.;
        if (gradient) {
            // Quintic interpolation keeps slope-dependent erosion smooth
            // across lattice lines. Reuse the same four corner hashes.
            auto fade=[](double t) { return t*t*t*(10.+t*(6.*t-15.)); };
            double du=30.*u*u*(1.-u)*(1.-u),dv=30.*v*v*(1.-v)*(1.-v);
            u=fade(u); v=fade(v);
            *gradient={du*mix(h10-h00,h11-h01,v)*scale,0.,dv*mix(h01-h00,h11-h10,u)*scale};
        } else {
            u*=u*(3.-2.*u); v*=v*(3.-2.*v);
        }
        return mix(mix(h00,h10,u),mix(h01,h11,u),v)*scale-1.;
    }
    static double join(double a,double b,double width) {
        double d=std::max(0.,width-fabs(a-b));
        return std::max(a,b)+d*d*(.25/width);
    }
    // Rows carry unequal amounts of sand. A lobe migrates more quickly
    // at its ends, leaving an arcuate crest and two downwind horns.
    // Each cross-section has a long convex stoss and a truncated slip face.
    double sand(double x,double z) const {

        double u=x+4.5*field(x/48.,z/56.,31)+.48*field(x/9.,z/11.,32);
        double v=z+8.*field(x/59.,z/76.,33)+2.*field(x/22.,z/28.,34);
        // Repeat only the broad sediment budget across the valley. Local
        // transport, curvature, and smaller superimposed ripples vary by seed.
        double drift=2.31*field(x/27.,z/19.,39)+.22*field(x/4.,z/5.,40);
        // A fresh avalanche leaves short notches in the brink. Give the
        // scars a finite length along the wind and a narrow band of influence.
        double gust=smooth(-.24,.65,field((x+.18*z)/16.,z/11.,201));
        double scuff=gust*(.37*field(x/3.7,z/2.6,202)+.14*field(x/1.2,z/1.4,203));
        double ridge=0.;
        for (const auto& d:region.dunes) {
            double t=(v-d.z)/d.length;
            if (fabs(t)>=1.) continue;
            double amplitude=d.rise*(1.-t*t)*(1.-.31*t*t);
            double horn=d.bend*t*t*(1.-.32*t)+d.skew*(v-d.z);
            double q=u-d.x-horn-drift;
            q-=324.*floor((q+191.)/324.);
            if (q>amplitude*4.6 || q< -amplitude*5.1) continue;
            double depth=amplitude*(1.+.118*field(x/38.,z/41.,37));
            double brink=1.-smooth(.12,3.8,fabs(q));
            q-=brink*scuff;
            depth*=1.-.22*brink*std::max(0.,-scuff)/(1.+depth);
            double ramp=std::clamp(1.+q/(4.5*depth+.001),0.,1.3);
            double wind=depth*ramp*ramp*(1.33-.33*ramp);
            double lee=depth-.605*q/std::sqrt(1.+.42*pow(2.*d.bend*t/d.length+d.skew,2.));
            double lobe=-join(-lee,-wind,std::max(.00001,std::min(.27,.098*depth)));
            if (lobe>0.) ridge=join(ridge,lobe,std::min(2.15,.76*lobe));
        }
        double reservoir=exp(-pow((x-56.+region.skew)/87.,2.)-pow((z-685.)/143.,2.));
        // A younger train obliquely crosses the older, slower dunes.
        // Smaller crosswinds split individual shoulders into satellite
        // ridges. Keep them inconspicuous on the tallest exposed crests.
        double phase=(.38*x+.83*z+5.*field(x/34.,z/35.,48)+2.5*field(x/19.,z/45.,49))/21.;
        phase-=floor(phase);
        double ripple=std::max(0.,-join(-phase/.77,-(1.-phase)/.23,.25));
        double small=2.65*(ripple*ripple-.30)*(.68+.54*field(x/29.,z/28.,50));
        double veil=1.07*field(x/17.,z/24.,52)+.36*field(x/9.,z/12.,53);
        // Oblique deflation hollows scallop the toes of the larger forms.
        double scoops=field((x-.66*z)/19.,(z+.17*x)/28.,55);
        double cut=smooth(.21,.97,scoops)*smooth(2.,8.,ridge);
        veil-=cut*(2.1+1.4*field(x/34.,z/49.,56));
        return .97*ridge+reservoir*7.6+small*(1.-.84*smooth(7.,26.,ridge))
              +1.2*field(x/45.,z/58.,46)+veil;
    }
    // Short, converging cuts follow the long axis of the buttresses. Warp
    // the next tributary using the previous divide, with fine scree below.
    double fluting(double x,double z,double scale) const {
        double cut=0.,gain=1.;
        double a=(x+.11*z)/scale,b=(z-.24*x)/(2.35*scale);
        // Slope feedback inspired by I. Quilez, Value Noise Derivatives.
        // Carry the dip of the larger ribs into the next tributaries. The
        // softened absolute value keeps the derivative finite on divides.
        Vec dip{};
        for(unsigned i=0;i<5;i++) {
            Vec slope;
            double f=field(a,b,60+i,&slope);
            double rib=sqrt(.0025+f*f);
            double detail=.30+.70/(1.+.63*dip.length2());
            cut+=gain*detail*(.42-rib);
            dip=dip*.81+slope*(f/rib);
            double u=2.05*a+.39*b+.51*f;
            b=2.1*b-.17*a;
            a=u;
            gain*=.49;
        }
        return cut;
    }
    double foothills(double x,double z) const {
        // Staggered thrust fronts. Incised spurs run obliquely out of the
        // range, exposing different facets to the low morning sun.
        struct Fold {double foot,altitude,tilt,reach;};
        constexpr Fold swells[]={{1050,33,.079,191},{1265,69,.086,220},{1490,120,.105,256}};
        double h=0.;
        double u=x+10.*field(x/96.,z/94.,71)+3.*field(x/34.,z/52.,72);
        for(unsigned i=0;i<3;++i) {
            auto f=swells[i];
            double strike=f.foot+(.22-.19*i)*x+44.*field(u/112.,z/255.,76+i)
                       +10.*field(u/55.,z/117.,79+i);
            double mass=f.altitude+f.tilt*x+18.*field(u/135.,z/153.,82+i)+7.*field(u/59.,z/88.,85+i);
            if(i==2) mass+=13.*smooth(16.,247.,x)-7.*smooth(10.,120.,-x)+region.skew*.29;
            if(i==2) mass-=10.*smooth(152.,231.,x);
            double t=(z-strike)/f.reach;
            h=join(h,mass-(sqrt(t*t+.042)-.162)*(t<0.?81.:68.),12.);
        }
        // Adjacent spurs share a meandering drainage axis. Its bends
        // concentrate the sun on one side, then the other as it descends.
        // Vary bend, width and incision independently. Shallow swales
        // disappear into broad shoulders between occasional deep channels.
        double bed=field((x+.21*z)/144.,z/193.,192);
        double drain=smooth(-.54,.69,field(x/91.,z/118.,193)+.35*bed);
        double arc=sin(z*.023+2.8*field(x/185.,z/189.,93)+.53*field(x/53.,z/81.,191));
        double finger=x-.27*z+(15.+7.*bed)*arc+11.*field(x/72.,z/103.,94);
        double gully=field(finger/56.,z/147.,96)+.26*field(finger/24.,z/63.,97);
        double width=.24+.12*bed+.065*(1.-drain);
        double cut=(1.7+4.8*drain)*exp(-gully*gully/(width*width));
        double wear=(2.1+1.1*drain)*fluting(finger,z,52.)-cut
                   +(7.2+3.4*bed)*field(finger/74.,z/172.,245)
                   +4.3*field((x-.16*z)/46.,z/82.,99);
        return h+smooth(1.,39.,h)*(wear+.36*field(x/3.5,z/4.6,98));
    }
    // The divide is a chain of adjoining rock masses with unequal strike,
    // headwall slope and cap width. Intersections produce cols. A separate
    // snow apron accumulates below the steep headwalls.
    double divide(double x,double z) const {

        double u=x+10.*field(x/64.,z/89.,101)+2.9*field(x/17.,z/36.,102);
        // Resistant joints expose a few steep slabs above the softer cols.
        double joint=field(x/97.,z/113.,141);
        double v=z+10.*field(x/47.,z/56.,104);
        double high=0.;
        for (const auto& peak:region.range) {
            double b=(v-peak.z)/peak.along;
            double a=(u-peak.x-8.*b)/peak.across;
            double r=a*a+b*b;
            if(r>9.) continue;
            double hard=smooth(.16,.78,joint+.25*a);
            double bevel=(.12+1.65*peak.cap/peak.across)*(1.-.54*hard);
            double d=sqrt(r+bevel*bevel)-bevel;
            double wall=hard*smooth(.19,.79,-b+.16*a);
            double height=peak.top+hard*12.+4.*joint-d*(56.+d*23.)-wall*17.;
            high=join(high,height,4.6);
        }
        double seam=x-.21*z+4.6*field(x/27.,z/48.,105);
        double summit=smooth(186.,231.,high);
        high+=(1.-.77*summit)*(9.*fluting(seam,z,18.)+1.85*field(x/3.,z/4.6,107))-2.;
        // A gentler, wind-loaded spur crossing in front of the main peaks.
        double axial=1749.+.27*x+32.*field(x/90.,z/75.,111);
        double apron=152.+x*.056+64.*smooth(120.,430.,x)-25.*smooth(183.,337.,-x)+12.*field(x/99.,z/135.,113)
            +13.*field(x/57.,z/86.,114)-.51*(sqrt(196.+pow(z-axial,2.))-14.);
        double rib=x+.17*z+12.*field(x/48.,z/88.,115)+14.*sin(z*.021+x*.009);
        apron+=6.*fluting(rib,z,36.)+5.4*field(rib/23.,z/34.,116)+8.*smooth(135.,297.,x);
        // Ice funnels into a handful of broad hanging valleys.
        apron-=24.*exp(-pow((x+178.+.23*(z-1650.)+19.*sin(z*.029))/33.,2.))
              +14.*exp(-pow((x-9.-.34*(z-1650.))/28.,2.));
        // Resistant blocks and shallow saddles interrupt the otherwise
        // continuous bevel of a summit. Keep broad faces in between.
        double fault=smooth(-.34,.51,field(x/39.,z/70.,205));
        high+=summit*fault*(1.8*field(seam/5.7,z/14.,206)+.76*field(seam/2.2,z/5.,207));
        return join(apron,high,13.);
    }
    double ground(double x,double z,double& dune) const {
        double h=-2.65*smooth(-40.,165.,z)+.24*field(x/52.,z/38.,1)+.079*field(x/12.,z/9.,2);
        double sandbelt=smooth(300.,362.,z)*(1.-smooth(776.,879.,z));
        if(sandbelt>0.) {
            double sandH=region.sand*sand(x,z);
            h+=sandbelt*sandH;
            dune=sandbelt*smooth(-1.8,1.1,sandH+field(x/14.,z/15.,26));
        }
        if(z>810.) {
            double folds=region.relief*foothills(x,z)*smooth(810.,980.,z)*(1.-smooth(1780.,1980.,z));
            h=mix(h,join(h,folds,6.),smooth(810.,881.,z));
            if (z>1260.) h=mix(h,join(h,region.relief*divide(x,z+region.skew),10.),smooth(1260.,1340.,z));
        }
        return h;
    }
};
} // namespace

#include "basin_survey.inl"

// The old basin preview has its own save version. New lookouts are
// discovered by sampling and have no influence on world generation.
static std::optional<Frame> viewpoint(const Planet& p) {
    if(!p.basin || p.lunar) return {};
    if(!p.regional) return survey(p);
    if(atlas(p).sites.empty()) return {};
    return atlas(p).sites.front().frame;
}
bool available(const Planet& p) { return viewpoint(p).has_value(); }

Body lookout(const Planet& p) {
    auto frame=viewpoint(p);
    if(!frame) return {};
    return {*frame,frame->y*walkRadius(p,frame->y)};
}
std::optional<Frame> region(const Planet& p,Vec world) {
    if(!p.lunar && p.basin && p.regional) {
        if(auto* site=atlas(p).find(unit(world),p.radius,2900.)) return site->frame;
    }
    return {};
}
bool openFloor(const Planet& p,Vec world) {
    if (p.lunar || !p.regional) return false;
    if (const auto* site=atlas(p).find(unit(world),p.radius,1350.)) {
        auto at=site->frame.local(world);
        return at.z> -874. && at.z<235. && fabs(at.x)<622.;
    }
    return false;
}

static Sample landform(const Planet& p,Vec n) {
    double r=p.radius+datum;
    auto* site=atlas(p).find(n,p.radius,3270.);
    if(!site) return seededSample(p,n);
    Vec local=site->frame.local(n);
    double x=local.x*r/local.y, z=-local.z*r/local.y;
    double weight=(1.-smooth(665.,1180.,fabs(x)))*smooth(-720.,-330.,z)*(1.-smooth(2360.,3000.,z));
    if (weight<=0.) return seededSample(p,n);
    double sand=0.;
    Relief relief{*site,site->key};
    double level=relief.ground(x*site->tilt,z,sand);
    if(z>840.) {
        level-=site->runoff->incision(x*site->tilt,z,[&](double u,double v) {
            double ignored=0.;
            return relief.ground(u,v,ignored);
        },[&](double u,double v,double h) {
            double rain=.52+.33*relief.field(u/201.,v/206.,197);
            return rain+.45*smooth(59.,155.,h);
        });
    }
    // Remove the small planet's curvature across the basin floor, then
    // return a radial altitude for physics, maps, saves and the brush.
    double h=(r+level)/local.y-p.radius;
    // On compact globes the tangent plane climbs away from the sphere
    // rapidly. Leave room for a full 64 m brush below the save ceiling.
    if (h>336.) h=336.+39.*(h-336.)/(39.+h-336.);
    double rock=smooth(812.,1050.,z);
    double heat=.64-.46*smooth(72.,192.,level);
    double water=.10+.38*smooth(38.,123.,level);
    Sample s{h,0.,rock,heat,water,0.,sand,fabs(n.y),0.};
    if(weight<1.) {
        auto base=seededSample(p,n);
        s={mix(base.height,h,weight),base.wash*(1.-weight),mix(base.rock,rock,weight),
            mix(base.heat,heat,weight),mix(base.moisture,water,weight),base.river*(1.-weight),
            mix(base.dune,sand,weight),fabs(n.y),mix(base.maritime,0.,weight)};
    }
    return s;
}
} // namespace basin
