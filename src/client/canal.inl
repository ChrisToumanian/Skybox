// Offline scene authoring uses the exact installed models, block transforms
// and renderer used during play. Export an ordinary, editable OWB1 world.
const bool cityPlan = fs::exists(folder/"city.plan");
if (std::ifstream plan{folder/(cityPlan ? "city.plan" : "canal.plan")}; plan) {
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
            (kind<18 || kind>show::Camera) || !(half.x>=.01 && half.y>=.01 && half.z>=.01 &&
            half.x<=6 && half.y<=6 && half.z<=6)) throw std::runtime_error("Invalid canal model");
        auto& asset=assets[slot];
        asset.kind=kind;
        // Old gallery plans omit the display name.
        std::string label;
        std::getline(plan,label);
        if (!label.empty()) asset.name=label.substr(1);
        asset.half=half;
        std::ifstream file(folder/(std::to_string(slot)+".visual"),std::ios::binary);
        asset.ready=renderer->furniture.load(slot,std::string(std::istreambuf_iterator<char>(file),{}));
        if(!asset.ready) throw std::runtime_error("Canal model failed to load");
    }
    Frame site;
    bool ocean=false;
    // An optional surveyed site for island builds. The file gives the
    // outward normal, local east and floor datum above sea level, in metres.
    const bool island=fs::exists(folder/"lagoon.site");
    // A land build can supply the same OWT1 brush strokes as the installed
    // relief world. Apply them before checking the site and walking routes.
    if (std::ifstream ground{folder/"relief3.terrain"}; ground) {
        planet.climate=planet.basin=planet.weathered=true;
        std::string tag;
        if (!island || !(ground>>tag) || tag!="OWT1")
            throw std::runtime_error("Expected surveyed site and OWT1 header");
        while (ground>>tag) {
            int tool;
            TerrainEdit edit;
            if (tag!="TERRAIN" || !(ground>>tool>>edit.center>>edit.radius>>edit.level))
                throw std::runtime_error("Bad gallery brush record");
            edit.tool=TerrainTool(tool);
            if (!applyTerrain(planet,edit)) throw std::runtime_error("Invalid gallery brush");
        }
    }
    double datum=cityPlan ? 5. : 0.;
    if (std::ifstream coordinates{folder/"lagoon.site"}; coordinates) {
        Vec up,east;
        if (!(coordinates>>up>>east>>datum) || fabs(up.length()-1.)>.0001 ||
            fabs(east.length()-1.)>.0001 || fabs(dot(up,east))>.0001 ||
            fabs(datum)>300. || sample(planet,up).height>=datum)
            throw std::runtime_error("Invalid island site");
        site=orient(up,east);
        ocean=true;
    }
    for(int i=0;i<360 && !ocean;++i){
        double lon=(14.38+i/15.)*solarRad;
        Vec up=unit({cos(lon),.38,sin(lon)});
        Vec light=sunlight((cityPlan ? 17.42 : 15.4)+lon/solarRad);
        Vec flat=unit(light-up*dot(light,up));
        site=orient(up,cityPlan ? cross(up,flat)*.64+flat*.768 : cross(up,flat)*.78-flat*.626);
        ocean=true;
        if(cityPlan){
            for(int z=0;z>=-2050 && ocean;z-=80)
                for(int x=-620;x<=340;x+=80)
                    if(sample(planet,unit(up*planet.radius+site.world({double(x),0,double(z)}))).height>-2.) {
                        ocean=false; break;
                    }
            continue;
        }
        for(int x=-90;x<=90;x+=15)
            for(int z=30;z>=-135;z-=15)
                if(sample(planet,unit(up*planet.radius+site.world({double(x),0,double(z)}))).height>-5.) ocean=false;
    }
    if(!ocean) throw std::runtime_error("No open lagoon");
    Vec origin=site.y*(planet.radius+datum);
    if(!(plan>>count) || count<1 || count>16384) throw std::runtime_error("Canal capacity");
    blocks.clear();
    for(int i=1;i<=count;++i){
        Vec pos,stretch;
        double yaw;
        int slot;
        unsigned paint;
        if(!(plan>>slot>>pos>>yaw>>stretch>>paint) || slot<tv || slot>=materialCount ||
           !assets[slot].ready || !validStretch(stretch) || paint>=std::size(paints) ||
           !(pos.length()<(cityPlan ? 2650. : 1000.) && fabs(yaw)<100.))
            throw std::runtime_error("Invalid piece "+std::to_string(i));
        auto axes=orient(site.y,site.world({cos(yaw),0,-sin(yaw)}));
        double size=1.;
        if((cityPlan || island) && !building(slot)){
            size=stretch.y;
            if(!(size>=.25 && size<=4 && fabs(stretch.x-size)<.0001 && fabs(stretch.z-size)<.0001))
                throw std::runtime_error("Nonuniform prop scale");
            stretch={1,1,1};
        }
        blocks.push_back({uint32_t(i),origin+site.world(pos),axes,size,slot*2,paint,stretch});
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
    if (std::ifstream checks{folder/"walk.plan"}; checks) {
        // Exercise real player footing and collision on the exported build.
        Vec from,to;
        while (checks>>from>>to) {
            // Exercise the usable width of doorways along interior routes.
            for (auto& b:blocks) if (door(b.finish/2)) b.finish|=1;
            auto start=origin+site.world(from);
            auto delta=to-from;
            Body walker{orient(unit(start),delta.length()<.01 ? site.x :
                cross(site.world(delta),site.y)),start};
            Motion walk;
            if (delta.length()>.01) walk.forward=1;
            double distance=hypot(delta.x,delta.z);
            for(int i=0;i<20;++i) move(walker,{},planet,blocks);
            for(int i=0;i<int(distance/(planet.walk*tick)+.5);++i) move(walker,walk,planet,blocks);
            auto end=site.local(walker.foot-origin);
            if (walker.swimming(planet) || (end-to).length()>.30)
                throw std::runtime_error("Route blocked at "+std::to_string(end.x)+" "+
                    std::to_string(end.y)+" "+std::to_string(end.z));
        }
    }
    if (island) for (auto& b:blocks) if (door(b.finish/2)) b.finish&=~1;
    {
        std::ofstream places(folder/"lagoon.places");
        places<<std::setprecision(17)<<"S Spawn "<<landing<<' '<<site.x<<'\n';
        if(cityPlan) {
            places<<"L Lookout "<<landing<<' '<<site.x<<'\n';
            places<<"L Garage "<<origin+site.world({19.3,.04,15.})<<' '<<site.x<<'\n';
        }
    }
    view.body={site,origin};
    localSky(cityPlan ? 17.42 : 15.4);
    std::ofstream(folder/"lagoon.hour")<<planet.hour;
    view.self={};
    view.seconds=0;
    ui.aa=2;
    if (std::ifstream shots{folder/"products.plan"}; shots) {
        std::string name;
        int lo,hi,white;
        Vec from,to;
        double fov,at;
        auto all=blocks;
        while(shots>>name>>lo>>hi>>white>>from>>to>>at>>fov) {
            if (lo<0 || hi<=lo || hi>int(all.size())) throw std::runtime_error("Invalid scene range");
            if (name.empty() || name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-")!=std::string::npos ||
                !(fov>.1 && fov<=2) || !((to-from).length()>.01)) throw std::runtime_error("Invalid product shot");
            blocks.assign(all.begin()+lo,all.begin()+hi);
            win.w=white?1280:1920;
            win.h=white?1280:1080;
            view.studio=(white!=0);
            view.seconds=1.22;
            view.body={site,origin+site.world(from)-site.y*1.68};
            auto ray=unit(to-from);
            view.pitch=asin(ray.y);
            view.yaw=atan2(ray.x,-ray.z);
            view.lens=fov;
            localSky(at);
            renderer->reset(planet,view.body,blocks);
            draw();
            // Measure steady-state rendering separately from world loading and PNG encoding.
            if (fs::exists(folder/"timing.probe")) {
                std::ofstream results(folder/(name+".timing.txt"));
                for (int batch=-1;batch<6;++batch) {
                    glFinish();
                    const auto start=Clock::now();
                    for (int i=0;i<30;++i) {
                        view.seconds=1.22+((batch+1)*30+i)/60.;
                        draw();
                    }
                    glFinish();
                    if (batch>=0) results<<std::chrono::duration<double,std::milli>(Clock::now()-start).count()/30.<<'\n';
                }
                view.seconds=1.22;
                draw();
            }
            capture(name);
        }
        return;
    }
    // Optional shot list, sampled at fixed frame times by the authoring tool.
    // Rebuild the scenery at cuts only, so shadows and gait stay continuous.
    if (std::ifstream shots{folder/"sequence.plan"}; shots) {
        win.w=1920; win.h=1080;
        int frames=0, fps=0, outfit=0, contact=0;
        if (!(shots>>frames>>fps>>outfit>>ui.wardrobe>>contact) ||
            frames<1 || frames>3600 || fps<1 || fps>120 || outfit<0 || outfit>127)
            throw std::runtime_error("Invalid shot list");
        ui.outfit=outfit;
        std::vector<unsigned char> pixels(size_t(win.w)*win.h*4);
        for (int i=0;i<frames;++i) {
            int cut,number,actor;
            Vec feet,heading,lensPos,subject;
            double timeOfDay;
            if (!(shots>>number>>cut>>actor>>planet.weather>>timeOfDay>>feet>>heading
                     >>view.self.stride>>view.self.movement>>lensPos>>subject>>view.lens)
                || planet.weather<1 || planet.weather>5 || !(view.lens>.08 && view.lens<2.)
                || !(timeOfDay>=0 && timeOfDay<24 && feet.length()<1000 &&
                     lensPos.length()<1000 && subject.length()<1000 && number>=0)
                || (lensPos-subject).length()<.01)
                throw std::runtime_error("Invalid frame "+std::to_string(i));
            view.seconds=view.self.clock=number/double(fps)+5.;
            view.body={site,origin+site.world(feet)};
            previousFoot=view.body.foot;
            view.self.forward=site.world(unit(heading));
            view.self.advance=1.;
            view.self.groundNormal=site.y;
            view.cameraOffset=actor ? origin+site.world(lensPos)-view.pivot() : Vec{};
            if (!actor) view.body.foot=origin+site.world(lensPos)-site.y*1.68;
            Vec direction=unit(subject-lensPos);
            view.pitch=asin(direction.y);
            view.yaw=atan2(direction.x,-direction.z);
            localSky(timeOfDay);
            if (!i || cut) renderer->reset(planet,view.body,blocks);
            else renderer->environment(planet);
            if (contact) capture("take-"+std::to_string(number));
            else {
                draw();
                glReadPixels(0,0,win.w,win.h,0x80E1,GL_UNSIGNED_BYTE,pixels.data());
                DWORD written=0;
                if (glGetError()!=GL_NO_ERROR ||
                    !WriteFile(GetStdHandle(STD_OUTPUT_HANDLE),pixels.data(),DWORD(pixels.size()),&written,nullptr) ||
                    written!=pixels.size()) throw std::runtime_error("Video encoder pipe failed");
            }
        }
        return;
    }
    win.w=1920; win.h=1008;
    if(cityPlan){win.w=960;win.h=1280;}
    int index=0;
    Vec eye,target;
    double hour,lens;
    // Optional surface study. One preset per camera (clear, rain, storm)
    // makes matched comparisons without changing the packaged world.
    std::ifstream weatherPlan(folder/"rain.plan");
    while(plan>>eye>>target>>hour>>lens){
        if(!(lens>.1 && lens<=2 && hour>=0 && hour<=24)) throw std::runtime_error("Invalid camera");
        if(weatherPlan.is_open() && (!(weatherPlan>>planet.weather) || planet.weather<1 || planet.weather>3))
            throw std::runtime_error("Expected a clear, rainy or stormy preset for each camera");
        if(cityPlan && (index>=5 || weatherPlan.is_open())) {win.w=1920;win.h=1080;}
        view.body={site,origin+site.world(eye)-site.y*1.68};
        auto ray=unit(target-eye);
        view.pitch=asin(ray.y);
        view.yaw=atan2(ray.x,-ray.z);
        view.lens=lens;
        localSky(hour);
        renderer->reset(planet,view.body,blocks);
        capture((cityPlan ? "city-" : "canal-")+std::to_string(++index));
    }
    if(!index) throw std::runtime_error("No views");
    if (island && !cityPlan) return;
    if(cityPlan) {
        // Product shots use the installed mesh and in-game material at
        // two scales, first isolated and then placed on a city block.
        plan.clear();
        std::string request,key;
        int slot;
        if (!(plan>>request) || request!="catalog") return;
        const auto city=blocks;
        auto shoot=[&](Vec focus,double pitch,double lens,double distance,double hour,std::string name){
            Vec camera=focus+Vec{0,sin(pitch)*distance,cos(pitch)*distance};
            view.body={site,origin+site.world(camera)-site.y*1.68};
            view.yaw=0.; view.pitch=-pitch; view.lens=lens;
            localSky(hour);
            renderer->reset(planet,view.body,blocks);
            capture(name);
        };
        while(plan>>slot>>key) {
            if(slot<tv || slot>=materialCount || !assets[slot].ready ||
               key.find_first_not_of("abcdefghijklmnopqrstuvwxyz")!=std::string::npos)
                throw std::runtime_error("Invalid city gallery model");
            bool car=automobile(slot)||key=="bus"||key=="wagon";
            bool tree=assets[slot].kind==22;
            bool ground=assets[slot].half.y<.2;
            bool high=architecture(slot) && !ground && key!="crane";
            double spin=car ? -.87 : tree ? .32 : -.48;
            Frame axes=orient(site.y,site.world({cos(spin),0,-sin(spin)}));
            Vec scale=high ? Vec{2.7,3.8,2.7} : Vec{1,1,1};
            Vec r=assets[slot].half;
            r={r.x*scale.x,r.y*scale.y,r.z*scale.z};
            double depth=fabs(sin(spin))*r.x+fabs(cos(spin))*r.z;
            double width=fabs(cos(spin))*r.x+fabs(sin(spin))*r.z;
            Vec center{21.5,.049+r.y,-16.};
            if(high || tree || key=="crane") center={-53.,.165+r.y,-105.};
            if(tree) center={-21.,.165+r.y,-76.};
            if(ground) center={-10.,.171+r.y,-75.};
            Block piece{16001,origin+site.world(center),axes,1.,slot*2,0,scale};
            win.w=win.h=960;
            blocks={piece};
            view.studio=true;
            double tilt=ground ? .61 : car ? .288 : .176;
            double fit=std::max(width,r.y*cos(tilt)+depth*sin(tilt));
            shoot(center,tilt,.265,fit*7.19,14.23,"model-"+key);
            win.w=1440; win.h=810;
            view.studio=false;
            blocks.clear();
            // Set aside the motor court when framing an individual vehicle.
            for(const auto& prop : city) {
                auto loc=site.local(prop.center-origin);
                if(automobile(prop.finish/2) && loc.z>0.) continue;
                if ((high || tree || ground || key=="crane") && loc.x<0. && loc.z>-137.
                    && loc.x>-110. && assets[prop.finish/2].kind==22) continue;
                blocks.push_back(prop);
            }
            blocks.push_back(piece);
            tilt=ground ? .565 : car ? .179 : .164;
            fit=std::max(width*.5625,r.y*cos(tilt)+depth*sin(tilt));
            shoot(center,tilt,.504,fit*4.23+depth*.25,14.27,"preview-"+key);
        }
        return;
    }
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
