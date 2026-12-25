// Offline scene authoring uses the exact installed models, block transforms
// and renderer used during play. Export an ordinary, editable OWB1 world.
if (std::ifstream plan{folder/"canal.plan"}; plan) {
    planet.seed=3081991;
    planet.radius=45000;
    planet.ocean=planet.continents=true;
    planet.weather=1;
    planet.dayMinutes=0;
    planet.hour=15.4;
    int count;
    if (!(plan>>count) || count<1 || count>materialCount) throw std::runtime_error("Invalid collection");
    for(int i=0;i<count;++i) {
        int slot,kind;
        Vec half;
        if(!(plan>>slot>>kind>>half) || slot<tv || slot>=materialCount ||
            (kind<19 || kind>23) || !(half.x>=.01 && half.y>=.01 && half.z>=.01 &&
            half.x<=6 && half.y<=6 && half.z<=6)) throw std::runtime_error("Invalid canal model");
        auto& asset=assets[slot];
        asset.kind=kind;
        asset.half=half;
        std::ifstream file(folder/(std::to_string(slot)+".visual"),std::ios::binary);
        asset.ready=renderer->furniture.load(slot,std::string(std::istreambuf_iterator<char>(file),{}));
        if(!asset.ready) throw std::runtime_error("Canal model failed to load");
    }
    Frame site;
    bool ocean=false;
    for(int i=0;i<360 && !ocean;++i){
        double lon=(14.38+i/15.)*solarRad;
        Vec up=unit({cos(lon),.38,sin(lon)});
        Vec light=sunlight(15.4+lon/solarRad);
        Vec flat=unit(light-up*dot(light,up));
        site=orient(up,cross(up,flat)*.78-flat*.626);
        ocean=true;
        for(int x=-90;x<=90;x+=15)
            for(int z=30;z>=-135;z-=15)
                if(sample(planet,unit(up*planet.radius+site.world({double(x),0,double(z)}))).height>-5.) ocean=false;
    }
    if(!ocean) throw std::runtime_error("No open lagoon");
    Vec origin=site.y*planet.radius;
    if(!(plan>>count) || count<1 || count>16384) throw std::runtime_error("Canal capacity");
    blocks.clear();
    for(int i=1;i<=count;++i){
        Vec pos,stretch;
        double yaw;
        int slot;
        unsigned paint;
        if(!(plan>>slot>>pos>>yaw>>stretch>>paint) || slot<tv || slot>=materialCount ||
           !assets[slot].ready || !validStretch(stretch) || paint>=std::size(paints) ||
           !(pos.length()<1000 && fabs(yaw)<100.)) throw std::runtime_error("Invalid canal piece "+std::to_string(i));
        auto axes=orient(site.y,site.world({cos(yaw),0,-sin(yaw)}));
        blocks.push_back({uint32_t(i),origin+site.world(pos),axes,1.,slot*2,paint,stretch});
    }
    std::ofstream world(folder/"lagoon.owb");
    world << std::setprecision(17) << "OWB1 " << count << ' ' << count+1 << '\n';
    for(const auto& b:blocks) world << b << '\n';
    world<<"COLORS";
    for(const auto& b:blocks) world<<' '<<b.paint;
    world<<"\nSTRETCH";
    for(const auto& b:blocks) world<<' '<<b.stretch;
    world<<'\n';
    Vec spawn;
    if(!(plan>>spawn)) throw std::runtime_error("Missing pier");
    auto landing=origin+site.world(spawn);
    std::ofstream(folder/"lagoon.places")<<std::setprecision(17)<<"S Spawn "<<landing<<' '<<site.x<<'\n';
    view.body={site,origin};
    localSky(15.4);
    std::ofstream(folder/"lagoon.hour")<<planet.hour;
    view.self={};
    view.seconds=0;
    ui.aa=2;
    win.w=1920; win.h=1008;
    int index=0;
    Vec eye,target;
    double hour,lens;
    while(plan>>eye>>target>>hour>>lens){
        if(!(lens>.1 && lens<=2 && hour>=0 && hour<=24)) throw std::runtime_error("Invalid camera");
        view.body={site,origin+site.world(eye)-site.y*1.68};
        auto ray=unit(target-eye);
        view.pitch=asin(ray.y);
        view.yaw=atan2(ray.x,-ray.z);
        view.lens=lens;
        localSky(hour);
        renderer->reset(planet,view.body,blocks);
        capture("canal-"+std::to_string(++index));
    }
    if(!index) throw std::runtime_error("No views");
    // Keep costume and portrait checks separate from the wide gameplay views.
    auto scout=[&](std::string label, Vec foot, double yaw, double facing,
                   double distance, double lift, double pitch, double lens, double hour) {
        view.body={site,origin+site.world(foot)};
        ui.outfit=126;
        view.cameraOffset=site.forward(yaw)*(-distance)+site.y*lift;
        view.yaw=yaw; view.pitch=pitch; view.lens=lens;
        view.self.forward=site.forward(yaw+facing,-.024);
        localSky(hour);
        renderer->reset(planet,view.body,blocks);
        capture(label);
    };
    scout("study",{.16,.776,1.65},2.73,3.00,.89,0.,-.074,.57,15.02);
    scout("study-side",{.16,.776,1.65},2.36,2.38,.90,.04,-.083,.58,15.63);
    scout("promenade",{11.69,.79,-1.83},.12,2.84,3.48,.06,-.182,.74,14.39);
    scout("embark",{.36,.776,1.44},.34,.71,3.82,.35,-.22,.84,15.56);
    scout("landing",{.25,.776,1.66},-.54,2.78,4.26,.37,-.193,.76,15.87);
    scout("garden",{15.38,.79,-1.07},-.52,2.63,3.69,.04,-.163,.78,14.62);
    scout("boatside",{.31,.776,1.25},.31,2.84,3.55,.07,-.164,.74,14.67);
    scout("study-sun",{.31,.776,1.25},.31,2.84,.97,.00,-.065,.58,14.67);
    scout("canal-walk",{.31,.776,1.25},.31,2.84,2.60,.04,-.15,.71,14.67);
    view.self.movement=0.;
    scout("pack-back",{11.69,.79,-1.83},.12,.0,3.27,.06,-.20,.72,14.39);
    view.self.movement=1.;
    view.self.stride=1.17;
    scout("walk-side",{11.69,.79,-1.83},.12,1.98,3.58,.06,-.20,.72,14.39);
    view.self.stride=0.;
    auto stroke=[&](std::string label, double depth, double speed, double phase, double facing,
                    double lift, double tilt, double inclination) {
        view.self.swim=1.;
        view.self.waterDepth=depth;
        view.self.movement=speed;
        view.self.swimPitch=inclination;
        view.self.stroke=phase;
        scout(label,{-5.,-depth,-9.},.44,facing,2.88,lift,tilt,.77,14.97);
    };
    stroke("swim-tread",1.28,0.,.83,2.85,.22,-.18,0.);
    stroke("swim-side",1.28,1.,4.78,1.35,.48,-.27,0.);
    stroke("swim-front",1.28,1.,.67,2.86,.07,-.128,0.);
    stroke("swim-back",1.28,1.,3.8,.07,.78,-.35,0.);
    stroke("swim-under",3.7,1.,.64,1.2,-.45,-.04,-.34);
    stroke("swim-rise",3.7,1.,.81,2.38,-.31,-.089,.71);
    stroke("swim-glide",2.8,1.,1.72,1.83,-.86,.12,.26);
    stroke("swim-breathe",1.28,1.,4.37,1.96,.39,-.242,0.);
    view.self={};
    view.cameraOffset={};
    plan.clear();
    std::string mode;
    int base;
    if(plan>>mode>>base && mode=="catalog" && architecture(base)){
        // Product shots use the same geometry, glass and lighting as Play.
        auto town=blocks;
        win.w=1600; win.h=900;
        auto pose=[&](Vec eyePos, Vec focus, double lensScale) {
            view.body={site,origin+site.world(eyePos)-site.y*1.68};
            Vec aim=unit(focus-eyePos);
            view.pitch=asin(aim.y);
            view.yaw=atan2(aim.x,-aim.z);
            view.lens=lensScale;
        };
        int number;
        std::string id,label;
        std::ifstream list(folder/"models.txt");
        while(list>>number>>id && std::getline(list,label)){
            if((number<tv || number>=materialCount || !assets[number].ready) || id.find_first_not_of("abcdefghijklmnopqrstuvwxyz")!=std::string::npos)
                throw std::runtime_error("Unknown model");
            Vec r=assets[number].half;
            bool boat=canoe(number)||id=="launch";
            double yaw=boat?1.12:-.49;
            auto axes=orient(site.y,site.world({cos(yaw),0,-sin(yaw)}));
            Vec size={fabs(cos(yaw))*r.x+fabs(sin(yaw))*r.z,r.y,
                      fabs(sin(yaw))*r.x+fabs(cos(yaw))*r.z};
            double fit=std::max(size.x*.58,size.y+.33*size.z);
            Vec center{0,(boat?.13:.48+r.y),-10};
            Block item{16001,origin+site.world(center),axes,1.,number*2};
            blocks={item};
            view.studio=true;
            double dist=fit*6.4;
            pose(center+Vec{0,.32*dist,dist},center,.317);
            localSky(15.7);
            renderer->reset(planet,view.body,blocks);
            capture("model-"+id);
            view.studio=false;
            blocks=town;
            blocks.push_back(item);
            if(!boat){
                double wide=std::max(2.,2.*std::max(size.x,size.z)+.32);
                Vec scale{wide/(2.*assets[base].half.x),1.,wide/(2.*assets[base].half.z)};
                blocks.push_back({16002,origin+site.world({0,.48-assets[base].half.y,-10}),site,1.,base*2,0,scale});
            }
            dist=fit*3.67;
            pose(center+Vec{0,.25*dist,dist},center,.64);
            renderer->reset(planet,view.body,blocks);
            capture("preview-"+id);
        }
    }
    return;
}
