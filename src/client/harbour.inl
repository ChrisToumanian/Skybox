// A repeatable gallery scene. Every facade, stair and railing is assembled
// from ordinary Skybox objects, without importing or writing a player save.
{
    planet.seed=3081991;
    planet.radius=45000.;
    planet.weather=1;
    planet.ocean=planet.continents=true;
    planet.dayMinutes=0;
    view.cameraOffset={};
    view.self={};
    view.seconds=0;
    view.fronts.clear();
    blocks.clear();
    auto island=destination(planet,Region::Island,1);
    Frame site{island.axes.x*-1.,island.axes.y,island.axes.z*-1.};
    Vec origin=site.y*planet.radius+site.z*16.;
    auto put=[&](int slot,Vec pos,Vec size,unsigned tint=0,double tilt=0.){
        Block b{uint32_t(blocks.size()+1),origin+site.world(pos),site,1.,slot*2,tint,size};
        blocks.push_back(tilt ? transformed(b,{},0.,tilt) : b);
    };
    auto plant=[&](int slot,const char* species,double height){
        assets[slot].kind=18;
        assets[slot].half={.2,height*.5,.2};
        assets[slot].ready=renderer->furniture.load(slot,std::string("OWF1")+species);
        if(!assets[slot].ready) throw std::runtime_error("Invalid harbour plant");
    };
    plant(23,"fan-palm",5.4);
    plant(24,"leafy-shrub",.68);
    plant(25,"coconut-palm",5.4);
    const unsigned plaster[]={1,4,1,3,6,9,10,1,8,3,4,1};
    const unsigned green=5, ink=14;
    int houses=0;
    // A fishing town with a stepped promenade and a lane up to a bell tower.
    for(int tier=0;tier<4;tier++){
        double base=1.26+3.8*tier, z=2.-13.*tier;
        put(9,{0,base*.5-2,z-3.8},{98.,base+3.7,13.});
        put(1,{0,base-.075,z-3.8},{98.3,.15,13.1});
        for(int i=-6;i<=6;i++){
            if(i==0 || (i==-2 && tier==1)) continue;
            unsigned seed=hash32(212+17*tier+i);
            int floors=2+int(seed%3);
            double x=7.45*i, w=6.38+.15*(seed%5), height=3.03*floors;
            double front=z-.72-.21*((seed>>8)%6);
            unsigned wall=plaster[(seed>>10)%12], trim=(seed&64)?green:2;
            ++houses;
            put(0,{x,base+height*.5,front-3.68},{w,height,7.36},wall);
            put(9,{x,base+.27,front-3.68},{w+.11,.54,7.50});
            for(int j=0;j<floors;j++){
                double y=base+j*3.03;
                put(1,{x,y+2.97,front-3.68},{w+.24,.13,7.57},1);
                for(int k=-1;k<=1;k++){
                    const bool door=j==0 && k==0;
                    double u=x+2.13*k, level=y+(door?1.16:1.61);
                    put(2,{u,level,front+.05},{door?1.55:1.1,door?2.32:1.56,.12},ink);
                    put(1,{u,y+2.44,front+.12},{1.53,.13,.29},1);
                    if(!door){
                        put(1,{u,y+.79,front+.11},{1.39,.14,.30},1);
                        for(double s:{-1.,1.})
                            put(2,{u+s*.73,level,front+.096},{.33,1.55,.11},trim);
                        put(1,{u,level,front+.14},{.06,1.56,.07},9);
                        put(1,{u,level+.18,front+.14},{1.15,.07,.068},9);
                    }
                }
                for(double s:{-1.,1.}) for(double off:{1.8,5.55}) {
                    put(2,{x+s*w*.50,y+1.61,front-off},{.11,1.61,1.01},ink);
                    put(1,{x+s*w*.50,y+.78,front-off},{.36,.13,1.25},1);
                }
                if(j==1 || (seed&4 && j>0)){
                    put(1,{x,y+.05,front+.56},{5.84,.18,1.19},1);
                    put(2,{x,y+.96,front+1.10},{5.69,.075,.08},ink);
                    for(int post=-8;post<=8;post++)
                        put(2,{x+.35*post,y+.52,front+1.10},{.056,.87,.06},ink);
                    for(double end:{-2.8,2.8}) put(2,{x+end,y+.96,front+.57},{.07,.075,1.07},ink);
                }
            }
            const double roof=base+height;
            int tile=(seed%5==0)?12:8;
            // Recessed stepped infill beneath the two pitched roof slabs.
            for(int step=0;step<7;step++)
                put(0,{x,roof+.1+step*.21,front-3.68},{w,.22,7.25-step*.97},wall);
            for(double s:{-1.,1.})
                put(tile,{x,roof+.78,front-3.68+s*2.04},{w+.59,.23,4.56},tile==8?3:0,s*.365);
            put(tile,{x,roof+1.56,front-3.68},{w+.61,.24,.31},tile==8?3:0);
            put(8,{x-2.2,roof+1.57,front-4.79},{.61,2.13,.61});
            put(1,{x-2.2,roof+2.66,front-4.79},{.77,.16,.77},1);
            if(!tier){
                for(int stripe=-6;stripe<=6;stripe++){
                    unsigned tint=(stripe%2)?1:((seed&2)?6:3);
                    put(0,{x+.416*stripe,base+2.45,front+.92},{.416,.08,1.94},tint,.27);
                    put(0,{x+.416*stripe,base+2.10,front+1.83},{.416,.24,.08},tint);
                }
                for(double s:{-1.,1.}){
                    put(2,{x+1.95*s,base+.36,front+1.27},{1.03,.11,.75},11);
                    put(2,{x+1.95*s,base+.18,front+1.27},{.18,.36,.18},ink);
                }
            }
        }
        if(tier<3) for(int j=0;j<22;j++)
            put(1,{0,base+.095+j*.171,z-2.4-j*.365},{5.86,.22,.375},1);
    }
    double tx=-14.9,tz=-14.;
    put(10,{tx,15.,tz},{4.95,20.,4.95},1);
    for(double y:{6.,14.,22.1,24.82,28.9})
        put(1,{tx,y,tz},{5.43,.34,5.43},1);
    for(double x:{-2.,2.})for(double z:{-2.,2.})
        put(10,{tx+x,26.9,tz+z},{.68,4.,.68},1);
    put(14,{tx,27.18,tz},{1.38,2.54,1.38});
    for(int j=0;j<12;j++)
        put(15,{tx,29.2+j*.39,tz},{5.7-j*.48,.41,5.7-j*.48});
    put(14,{tx,34.6,tz},{.14,2.,.14});
    for(int i=-11;i<=11;i++){
        if(!i) continue;
        double x=i*4.15;
        put(9,{x,1.55,3.29},{1.47,.66,1.04});
        put(24,{x,2.1,3.29},{1,1,1});
        if(i%2) put((i%3)?23:25,{x,4.48,3.29},{1,1,1});
        else put(3,{x,2.35,3.29},{1,1,1});
    }
    for(int i=-31;i<=31;i++) {
        double x=i*1.53;
        put(2,{x,.39,4.89},{.21,2.68,.24},13);
        put(2,{x,1.76,4.89},{.25,.13,.27},10);
    }
    for(int dock=-2;dock<=2;dock++){
        double x=dock*18.7;
        for(int j=0;j<6;j++) {
            put(19,{x,1.08,5.38+j*2.},{1.5,1,1});
            for(double s:{-1.,1.}) put(21,{x+1.39*s,.51,5.31+j*2.},{1,1,1});
        }
        for(double s:{-1.,1.}) put(3,{x+1.39*s,1.98,15.3},{1,1,1});
    }
    std::ofstream(folder/"harbour.txt")<<houses<<" houses, one bell tower, "<<blocks.size()<<" placed objects\n";
    auto shot=[&](const char* name,Vec eye,Vec target,double hour){
        Vec ray=unit(target-eye);
        view.body={site,origin+site.world(eye)-site.y*1.68};
        view.yaw=atan2(ray.x,-ray.z);
        view.pitch=asin(ray.y);
        localSky(hour);
        renderer->reset(planet,view.body,blocks);
        capture(name);
    };
    shot("harbour",{33,23,44},{-4,9,-4},16.7);
    shot("harbour-gold",{-28,19,39},{1,9,-5},17.58);
    shot("quayside",{5,4.1,18},{-8,7,1},16.9);
    shot("harbour-wide",{30,36,61},{-2,6,-6},15.9);

    // Verify work counts instead of machine-dependent frame time thresholds.
    // Keep this path offline so it never changes a player's world.
    std::ofstream report(folder/"harbour.txt",std::ios::app);
    auto renderCity = [&] { renderer->draw(view,blocks,win.w,win.h,ui); };
    auto start = renderer->streamStats();
    renderer->changed(blocks);
    renderCity();
    if (renderer->streamStats().objects != start.objects)
        throw std::runtime_error("Unchanged city was rebuilt");
    blocks.front().paint ^= 1;
    renderer->changed(blocks);
    renderCity();
    auto edit = renderer->streamStats();
    if (edit.batches != start.batches+1 || edit.objects <= start.objects ||
        edit.objects-start.objects > 128)
        throw std::runtime_error("Single edit did not stay in one batch");
    blocks.front().paint ^= 1;
    renderer->changed(blocks);
    renderCity();
    const auto home = view.body.foot;
    auto travel = [&](double metres) {
        view.body.foot = home + site.x*metres;
        auto before = renderer->streamStats();
        auto last = before;
        size_t peak = 0;
        double deadline = now()+12.;
        glFinish();
        while (last.landscapes == before.landscapes) {
            renderer->draw(view,blocks,win.w,win.h,ui);
            glFinish();
            auto current = renderer->streamStats();
            peak = std::max(peak,current.objects-last.objects);
            last = current;
            if (now()>deadline || glGetError()!=GL_NO_ERROR)
                throw std::runtime_error("City streaming failed");
        }
        report << metres << " m, objects rebuilt " << last.objects-before.objects
               << ", peak per frame " << peak << '\n';
        if (peak >= blocks.size()/2)
            throw std::runtime_error("City rebuilt in one frame");
        return last.objects-before.objects;
    };
    if (travel(10.) >= 128)
        throw std::runtime_error("Terrain update rebuilt buildings");
    travel(900.);
    if (travel(0.) != blocks.size())
        throw std::runtime_error("Missing or redundant batches on return to town");
    // Simulate low frame rate with the town behind the camera. An edit
    // nearby still needs to appear, a distant one can wait for the turn.
    const auto facing = view.yaw;
    view.yaw += 3.141592653589793;
    for (int i=0;i<6;++i) {
        view.seconds += .04;
        renderCity();
    }
    auto away = renderer->streamStats();
    auto middle = blocks.size()/2;
    blocks[middle].paint ^= 1;
    put(1,{30,34,57},{1,1,1});
    renderer->changed(blocks);
    renderCity();
    auto loaded = renderer->streamStats();
    report << "Facing away, objects drawn " << away.drawn << ", deferred batches "
           << loaded.deferred << '\n';
    if (away.drawn || !loaded.deferred || loaded.objects != away.objects+1)
        throw std::runtime_error("Near objects did not take priority under load");
    view.yaw = facing;
    renderCity();
    auto back = renderer->streamStats();
    if (back.deferred || !back.drawn || back.objects <= loaded.objects)
        throw std::runtime_error("Turning toward the town did not refresh it");
    report << "PASS: city streaming and edits\n";
    blocks.clear();
}
