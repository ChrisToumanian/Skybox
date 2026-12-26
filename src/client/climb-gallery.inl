// --gallery <folder> with a climb.plan marker. Compare the same bank at
// several points in the gait, then inspect the boots across the incline.
if (fs::exists(folder/"climb.plan")) {
    view={};
    blocks.clear();
    ui.inWorld=ui.flying=false;
    ui.outfit=126;
    ui.wardrobe=0;
    ui.aa=2;
    win.w=1440;
    win.h=960;
    planet=Planet{};
    planet.weather=1;
    planet.dayMinutes=0.;

    // Find a continuous 40–50 degree stretch of the actual desert terrain.
    // Reject ledges and boulders under the boots, wrists and camera.
    auto desert=destination(planet,Region::Desert);
    double best=1.e9;
    for (uint32_t i=0;i<12000;++i) {
        Vec up=unit(desert.foot+desert.axes.x*(int(hash32(i)%300)-150)
                              +desert.axes.z*(int(hash32(i+1)%270)-135));
        Vec root=surface(planet,up);
        if (root.length()<planet.radius+4.) continue;
        auto frame=northFrame(up);
        auto slope=[&](Vec axis) {
            return (sample(planet,unit(root+axis*.237)).height-
                    sample(planet,unit(root-axis*.237)).height)/.474;
        };
        Vec uphill=frame.x*slope(frame.x)+frame.z*slope(frame.z);
        double grade=uphill.length();
        if (grade<.85 || grade>1.19 || walkRadius(planet,up)>root.length()+.001) continue;
        Body candidate{orient(up,cross(uphill,up)),root};
        Vec normal=footing(candidate);
        double cosine=dot(normal,up);
        if (cosine<.643 || cosine>.766) continue;
        double error=0.;
        for (double right:{-.31,.31}) for (double ahead:{-.46,.23,.71}) {
            Vec target=root+candidate.axes.x*right-candidate.axes.z*ahead;
            Vec dir=unit(target);
            error=std::max(error,fabs(dot(dir*walkRadius(planet,dir)-root,normal)));
        }
        for (double side:{-1.,1.}) {
            Vec dir=unit(root+candidate.axes.x*(side*3.6));
            error+=std::max(0.,walkRadius(planet,dir)-root.length()-.37);
        }
        double score=error+.25*fabs(grade-1.13);
        if (score<best) {
            best=score;
            view.body=candidate;
            if (best<.008) break;
        }
    }
    if (best>.085) throw std::runtime_error("No continuous bank for the climbing gallery");
    previousFoot=view.body.foot;
    lastStance=supportNormal={};
    view.self.groundNormal=footing(view.body);
    const auto axes=view.body.axes;
    // Pick a sunlit profile and keep the same light across the sequence.
    double hour=12., light=-2.;
    for (double h=8.;h<=16.;h+=.5) {
        localSky(h);
        auto sun=sunlight(planet.hour);
        double score=dot(sun,view.self.groundNormal)+.47*fabs(dot(sun,axes.x));
        if (score>light) { hour=h; light=score; }
    }
    localSky(hour);
    double side=dot(sunlight(planet.hour),axes.x)>0. ? 1. : -1.;
    renderer->reset(planet,view.body,blocks);
    auto shot=[&](const char* name,double phase,double angle,double pitch,double height,
                  double halfHeight,bool across=false) {
        view.self.movement=across ? 0. : 1.;
        view.self.forward=across ? axes.x*side : axes.forward(0.);
        view.self.stride=phase;
        view.seconds=view.self.clock=1.28+phase*.19;
        view.yaw=-side*angle;
        view.pitch=pitch;
        Vec focus=view.body.foot+axes.y*height-axes.z*(across ? 0. : .17);
        view.cameraOffset=focus-view.pivot()-axes.forward(view.yaw,pitch)*3.6;
        view.lens=halfHeight/(3.6*viewScale);
        capture(name);
    };
    shot("climb-01-plant",0.,1.57,-.085,.735,.96);
    shot("climb-02-reach",1.45,1.57,-.085,.735,.96);
    shot("climb-03-brace",3.14,1.57,-.085,.735,.96);
    shot("climb-04-quarter",3.58,1.04,-.16,.735,1.04);
    shot("climb-05-stand",0.,.72,-.09,.835,1.09,true);
    shot("climb-06-boots",0.,.36,-.22,.18,.46,true);
    return;
}
