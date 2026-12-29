// Find a view over unmodified sand and its surrounding watershed. Neither
// the terrain sampler nor the renderer depends on the chosen coordinates.
static std::optional<Frame> survey(const Planet& p) {
    if (!p.basin || !p.climate || !p.continents || !p.ocean || p.radius<12000.) return {};
    static std::mutex guard;
    static uint32_t seed=0;
    static double radius=0.;
    static bool early=false,weathered=false;
    static std::optional<Frame> cached;
    std::lock_guard<std::mutex> lock(guard);
    if (seed==p.seed && radius==p.radius && early==p.earlyRelief && weathered==p.weathered) return cached;

    // An equal-area spiral samples both dry belts. Offset it by seed so
    // adjacent planets do not preferentially return the same longitude.
    struct Prospect { Vec sand, forward; double score; };
    std::vector<Prospect> prospects;
    std::optional<Frame> fallback;
    double bestSand=.2;
    const double phase=hash32(p.seed)*(6.283185307179586/4294967296.);
    constexpr int count=22000;
    for(int i=0;i<count;++i) {
        double y=(.12+.435*(i+.5)/count)*(i%2 ? 1. : -1.);
        double t=phase+2.39996322972865*i, r=sqrt(1.-y*y);
        Vec n{r*cos(t),y,r*sin(t)};
        const auto s=seededSample(p,n);
        if (s.river>.01) continue;
        if (s.dune>bestSand) {
            bestSand=s.dune;
            fallback=northFrame(n);
        }
        if (s.dune<.61) continue;
        // Look across the prevailing wind. Only probe for a distant range
        // here, deferring costly line-of-sight checks to a short list.
        const auto basis=northFrame(n);
        for(double angle : {-.52,-.21,.17,.49}) for(double sign : {-1.,1.}) {
            Vec forward=basis.forward(angle)*sign;
            double best=0.;
            for(double d : {760.,1050.,1360.,1640.,1910.}) {
                auto v=seededSample(p,unit(n*p.radius+forward*d));
                double snow=smooth(128.+178.*v.heat,174.+178.*v.heat,v.height);
                double rise=(v.height-41.-.5*(d+435.)*(d+435.)/p.radius)/(d+435.);
                best=std::max(best,1.3*snow+2.1*smooth(.025,.115,rise)
                                 -4.*std::abs(.12-rise));
            }
            prospects.push_back({n,forward,best+s.dune});
        }
    }
    std::stable_sort(prospects.begin(),prospects.end(),[](const Prospect& a,const Prospect& b) {
        return a.score>b.score;
    });
    // Accumulate only the visible angular size of each layer. The running
    // horizon counts a second brink when sand reappears behind a hollow.
    auto rate=[&](Frame f,Sample ground,int width) {
        double score=0.,previous=0.,previous2=0.,peaks=0.;
        const double eye=p.radius+ground.height+1.67;
        for(int i=-width;i<=width;++i) {
            Vec ray=f.forward(0.)+f.x*(.17*i/width);
            double horizon=-.049,sand=0.,rock=0.,ice=0.,brink=0.,layers=0.;
            int hidden=0;
            for(int d=18;d<2600;d+=(d<900 ? 18 : 44)) {
                Vec n=unit(f.y*eye+ray*d);
                auto v=seededSample(p,n);
                const double rise=(dot(n,f.y)*(p.radius+v.height)-eye)/d;
                if(rise<=horizon) {
                    if(rise<horizon-.004) ++hidden;
                    continue;
                }
                double visible=rise-horizon;
                horizon=rise;
                if(d<100) continue;
                if(d<1000 && v.dune>.5) {
                    if(hidden>=2) { layers+=smooth(.002,.009,brink); brink=0.; }
                    sand+=visible*v.dune;
                    brink+=visible;
                } else if(d>500) {
                    double snow=smooth(128.+178.*v.heat,174.+178.*v.heat,v.height);
                    rock+=visible*(1.-snow);
                    ice+=visible*snow;
                }
                hidden=0;
            }
            layers+=smooth(.002,.009,brink);
            score+=11.*smooth(.002,.041,sand)+9.*smooth(.004,.055,rock)
                  +13.*smooth(.001,.024,ice)+6.*std::min(3.,layers)
                  -150.*std::abs(horizon-.114)-155.*std::max(0.,horizon-.148);
            if(i>1-width)
                peaks+=smooth(.001,.011,previous-std::max(horizon,previous2));
            previous2=previous;
            previous=horizon;
        }
        return score/(2*width+1)+std::min(7.,4.*peaks)-4.*ground.dune;
    };
    struct View { Frame frame; Sample ground; double score; };
    std::vector<View> candidates;
    int checked=0;
    for(const auto& site:prospects) {
        if(++checked>92) break;
        for(double d : {240.,410.,570.,730.}) {
            Vec up=unit(site.sand*p.radius-site.forward*d);
            auto ground=seededSample(p,up);
            if(ground.height<15. || ground.height>66. || ground.moisture>.48 ||
               ground.river>.02 || ground.maritime>.28) continue;
            Frame f=orient(up,cross(site.forward,site.sand));
            auto height=[&](double z) {return seededSample(p,unit(up*p.radius-f.z*z)).height;};
            if(std::abs(height(3.)-ground.height)>.95 || height(32.)>ground.height+2.1 ||
               height(96.)>ground.height+5.) continue;
            candidates.push_back({f,ground,rate(f,ground,1)});
        }
    }
    // Check the best approaches again with a finer sweep. A single high
    // point in the centre need not imply a varied silhouette on either side.
    std::stable_sort(candidates.begin(),candidates.end(),[](const View& a,const View& b) {
        return a.score>b.score;
    });
    auto chosen=fallback;
    double best=-1.e9;
    checked=0;
    for(const auto& view:candidates) {
        if(++checked>25) break;
        double score=rate(view.frame,view.ground,5);
        if(score>best) { chosen=view.frame; best=score; }
    }
    early=p.earlyRelief;
    weathered=p.weathered;
    seed=p.seed;
    radius=p.radius;
    cached=chosen;
    return cached;
}
