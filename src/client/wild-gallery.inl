// --gallery <folder> with a wild.plan marker. Frame the actual, posed
// wildlife meshes for the store and use the same poses for the field shots.
if (fs::exists(folder/"wild.plan") || fs::exists(folder/"school.plan") || fs::exists(folder/"habitats.plan")) {
    const bool school=fs::exists(folder/"school.plan");
    struct Subject {
        unsigned coat;
        double yaw, studioAngle, fieldAngle, lift;
        Region habitat;
    };
    constexpr Subject species[]={
        {0xb68a68, .88,.17,.26,0.,Region::Meadow},
        {0x734b37, .88,.16,.14,0.,Region::Meadow},
        {0x877560,-.95,.15,.12,0.,Region::Meadow},
        {0xc6975c,1.01,.21,.16,0.,Region::Meadow},
        {0xd2753b,-.95,.18,.20,0.,Region::Meadow},
        {0xa7562d, .97,.18,.38,0.,Region::Meadow},
        {0xbd8a55,-.73,.12,.08,0.,Region::Meadow},
        {0xaf7946, .94,1.0,.81,0.,Region::Dunes},
        {0x6a9a49,-.98,.65,.56,0.,Region::Island},
        {0x548dca, .98,.17,.23,0.,Region::Meadow},
        {0xaa8157, .62,.67,.26,6.,Region::Dunes},
        {0xdfe6e9,-.54,.52,-.04,3.,Region::Coast},
        {0xde553d, .88,.58,.13,4.,Region::Island}
    };
    constexpr int count=int(std::size(species));
    constexpr double clockTime=2., idleTime=clockTime+1.61;
    const bool motionStudy=fs::exists(folder/"motion.plan");
    int phase=0,level=0;
    const bool rabbits=fs::exists(folder/"rabbit.plan");
    auto poseAnimal=[&](Mesh& mesh,int kind) {
        if (aquatic::fish(kind)) {
            double heading=(kind%2 ? 1.22 : -1.19);
            drawFish(mesh,kind,{},{sin(heading),0.,cos(heading)},{0.,1.,0.},{1.,1.,1.},.27,idleTime,1.,0.);
            return;
        }
        if (aquatic::landMammal(kind)) {
            constexpr unsigned shades[]={0xeeebe1,0x765544,0xcea16d,0xd1a46d,0x67483b,
                                         0xefe8d6,0xd29454,0xac9777,0xd86d42,0xf6ebcf};
            const unsigned c=shades[kind-aquatic::firstLand];
            const Vec coat=Vec{double(c>>16),double(c>>8&255),double(c&255)}/255.;
            const double yaw=motionStudy ? (phase<3 ? 1.16 : 2.23) :
                             kind==31 ? -1.1 : (kind%2 ? .984 : -.893);
            drawMammal(mesh,kind,{},{sin(yaw),0.,cos(yaw)},{0.,1.,0.},coat,
                       .5,motionStudy?3.4:0.,idleTime+.12*phase,level==1,1.,level==2?96.:0.);
            return;
        }
        const auto& s=species[kind];
        unsigned rgb=s.coat;
        Vec coat=Vec{double(rgb>>16),double(rgb>>8&255),double(rgb&255)}/255.;
        Vec forward{sin(s.yaw),0.,cos(s.yaw)}, up{0.,1.,0.};
        if (!kind && rabbits) {
            constexpr unsigned coats[]={0xb68a68,0x87624b,0xf1f3f1,0xa59890,0xdcb88b};
            constexpr double cycle[]={.15,.43,.70,.96};
            unsigned c=coats[level];
            double yaw=phase<0 ? -.84 : 1.25;
            drawRabbit(mesh,{},{sin(yaw),0.,cos(yaw)},up,
                Vec{double(c>>16),double(c>>8&255),double(c&255)}/255.,
                phase<0 ? 1. : cycle[phase], phase<0 ? 0. : 4.6,
                idleTime+level*.53,false,1.);
        }
        else if (!kind) drawRabbit(mesh,{},forward,up,coat,1.,0.,idleTime,false,1.);
        else if (kind<=6) {
            if (motionStudy) {
                double yaw=phase<3 ? 1.14 : 2.31;
                forward={sin(yaw),0.,cos(yaw)};
                drawMammal(mesh,kind,{},forward,up,coat,.5,3.4,idleTime+.12*phase,level==1,1.,level==2?64.:0.);
            } else drawMammal(mesh,kind,{},forward,up,coat,1.,0.,idleTime,false,1.);
        }
        else drawFauna(mesh,kind,{},forward,up,coat,s.lift?.5:1.,s.lift?2.:0.,idleTime,false,1.,s.lift?1.:0.);
    };
    // Fit around the silhouette including projecting muzzles, wing tips,
    // antlers and tails. The field camera stays in world coordinates.
    struct Framing { Vec center; double distance; };
    auto frameAnimal=[&](Mesh& mesh,int kind,double angle,double width,double height,
                         double u=0.,double v=0.) {
        const auto first=mesh.vertices.size();
        poseAnimal(mesh,kind);
        if (mesh.vertices.size()==first) throw std::runtime_error("Missing wildlife mesh "+std::to_string(kind));
        const double c=cos(angle),s=sin(angle);
        auto turn=[&](Vec p) { return Vec{p.x,c*p.y-s*p.z,s*p.y+c*p.z}; };
        Vec lo{99,99,99},hi{-99,-99,-99};
        for (auto i=first;i<mesh.vertices.size();++i) {
            auto& vert=mesh.vertices[i];
            Vec p=turn(vert.pos);
            vert.pos=p;
            vert.normal=turn(vert.normal);
            lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
            hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
        }
        Vec center=(lo+hi)*.5;
        double distance=.001;
        for (auto i=first;i<mesh.vertices.size();++i) {
            Vec p=Vec(mesh.vertices[i].pos)-center;
            distance=std::max(distance,p.z+std::max(fabs(p.x)/width,fabs(p.y)/height));
        }
        if (view.studio) {
            for (auto i=first;i<mesh.vertices.size();++i) {
                Vec p=(Vec(mesh.vertices[i].pos)-center)*(3./distance);
                double extent=.174*(3.-p.z);
                mesh.vertices[i].pos=p+Vec{u*extent,.94+v*extent,0.};
            }
        }
        return Framing{{center.x,c*center.y+s*center.z,c*center.z-s*center.y},distance};
    };

    ui.aa=2;
    ui.inWorld=false;
    win.w=win.h=640;
    planet=Planet{};
    planet.dayMinutes=0;
    planet.hour=8.34;
    planet.weather=1;
    planet.ocean=false;
    view={};
    blocks.clear();
    const auto site=orient({1,0,0},{0,.69,.724});
    view.body={site,{planet.radius+410.,0,0}};
    previousFoot=view.body.foot;
    view.studio=true;
    view.seconds=clockTime;
    view.pitch=0;
    view.lens=.174/viewScale;
    view.cameraOffset=site.world({0,.94-1.68,3.});
    renderer->reset(planet,view.body,blocks);
    if (rabbits) {
        phase=-1;
        for(level=0; level<5; ++level) {
            Mesh mesh;
            frameAnimal(mesh,0,.14,.148,.148);
            view.studioGear=&mesh;
            capture("rabbit-"+std::to_string(level));
            view.studioGear=nullptr;
        }
        Mesh mesh;
        level=0;
        for (phase=0;phase<4;++phase)
            frameAnimal(mesh,0,.08,.074,.074,phase%2-.5,.5-phase/2);
        view.studioGear=&mesh;
        capture("hop");
        Mesh coats;
        phase=-1;
        win.w=1400;
        win.h=280;
        for (level=0;level<5;++level)
            frameAnimal(coats,0,.14,.155,.155,2.*level-4.);
        view.studioGear=&coats;
        capture("coats");
        view.studioGear=nullptr;
        level=0;
        // Continue through the ordinary wildlife renderer for a check of
        // ground contact and daylight response at actual game scale.
    }
    if (fs::exists(folder/"habitats.plan")) {
        const bool store=!motionStudy && fs::exists(folder/"store.plan");
        if (store) { win.w=1024; win.h=576; }
        for (int kind=aquatic::firstLand;kind<aquatic::modelCount;++kind) {
            Mesh mesh;
            if (motionStudy) {
                for (level=0;level<3;++level) for (phase=0;phase<6;++phase)
                    frameAnimal(mesh,kind,.17,.026,.052,(phase-2.5)/3.,(1.-level)*2./3.);
            } else frameAnimal(mesh,kind,.16,.153*win.w/win.h,.153);
            view.studioGear=&mesh;
            capture(std::string(motionStudy?"motion-":"model-")+std::to_string(kind));
            if (store) {
                view.studioMask=true;
                capture("mask-"+std::to_string(kind));
                view.studioMask=false;
            }
            view.studioGear=nullptr;
        }
        return;
    }
    if (fs::exists(folder/"forage.plan")) {
        // Compare toe contact and bill clearance at a fixed scale across
        // a walk, two pecks and a stationary branch pose.
        win.w=win.h=400;
        for (int i=0;i<8;++i) {
            Mesh mesh;
            double time=i<4?.18*i:6.2831853/10.4*(2.+.10*(i-5));
            drawFauna(mesh,9,{0.,.813,0.},unit({1.,0.,.32}),{0.,1.,0.},{.325,.553,.792},
                      i<4?.04*i+.15:1.,i<4?.48:0.,time,false,2.6,0.,i!=7);
            view.studioGear=&mesh;
            view.lens=.096/viewScale;
            capture("forage-"+std::to_string(i));
            view.studioGear=nullptr;
        }
        return;
    }
    if (school) {
        const int end=aquatic::first+aquatic::count;
        for(int i=aquatic::first;i<=end;++i) {
            Mesh mesh;
            if (i<end) frameAnimal(mesh,i,i==22?.89:.18,.156,.156);
            else {
                // Four rows, with the ray sharing the wider bottom row.
                constexpr int lineup[]={13,14,15,16,17,18,19,20,21,22};
                for(int j=0;j<aquatic::count;++j) {
                    int row=j<6 ? j/3 : 2+(j-6)/2, n=row<2?3:2;
                    int kind=lineup[j];
                    frameAnimal(mesh,kind,kind==22?.76:.16,.156/n,.037,
                                (2.*(j%n)+1.)/n-1.,.75-.5*row);
                }
            }
            view.studioGear=&mesh;
            capture("model-"+std::to_string(i));
            view.studioGear=nullptr;
        }
        win.w=1440;
        win.h=810;
        planet.ocean=true;
        planet.seed=3081991;
        view={};
        view.seconds=clockTime;
        wildlife={};
        wildlife.models.resize(end);
        for (int i=0;i<end;++i) wildlife.models[i].kind=i;
        view.wildlife=&wildlife;
        view.body=destination(planet,Region::Island);
        auto f=northFrame(unit(view.body.foot));
        view.body.axes=f;
        Vec sea{};
        // Look for a shallow shelf with room for the ray and the camera.
        for (double r=6.;r<1600. && !sea.length2();r+=5.)
            for (double angle=0.;angle<6.28;angle+=.22) {
                Vec dir=unit(view.body.foot+f.x*(r*sin(angle))+f.z*(r*cos(angle)));
                double h=sample(planet,dir).height;
                if(h< -4.1 && h> -6.4) {sea=dir*(planet.radius-2.7);break;}
            }
        if (!sea.length2()) throw std::runtime_error("Missing coastal shelf");
        f=northFrame(unit(sea));
        view.body.axes=f;
        auto swim=[&](int kind,Vec offset,double yaw) {
            Vec at=sea+f.world(offset);
            Vec along=(f.x*sin(yaw)+f.z*cos(yaw))*.22;
            unsigned id=unsigned(wildlife.animals.size())+1;
            wildlife.animals[id]={unsigned(kind),0xffffff,at-along,at+along,clockTime-.5,1.,1.,yaw};
        };
        for(int i=aquatic::first;i<=end;++i) {
            wildlife.animals.clear();
            double d=2.25;
            if (i<end) {
                Mesh mesh;
                auto frame=frameAnimal(mesh,i,i==22?.62:.08,.31,.166);
                d=std::max(.81,frame.distance);
                swim(i,{},i%2 ? 1.22 : -1.19);
                view.pitch=i==22?-.62:-.08;
                view.lens=(.23/viewScale)*(frame.distance/d);
                view.body.foot=sea+f.world(frame.center)-f.forward(0.,view.pitch)*d-f.y*1.68;
            } else {
                for (int j=0;j<9;++j)
                    swim(j%3?18:17,{.35*(j%3-1)+.104*sin(j*8.),.22*(j/3-1)+.072*cos(j*5.),.24*sin(j*4.)},1.14+.22*sin(j));
                swim(16,{-.85,.35,-1.},-1.39);
                swim(16,{-.45,.44,-.89},-1.48);
                view.pitch=-.12;
                view.lens=.295/viewScale;
                view.body.foot=sea-f.forward(0.,view.pitch)*d-f.y*1.68;
            }
            previousFoot=view.body.foot;
            localSky(11.);
            renderer->reset(planet,view.body,{});
            capture("shot-"+std::to_string(i));
        }
        return;
    }
    if (motionStudy) {
        win.w=win.h=512;
        for (int kind:{1,2,3,4,5,6}) for (phase=0;phase<5;++phase) for (level=0;level<3;++level) {
            Mesh mesh;
            frameAnimal(mesh,kind,.16,.153,.153);
            view.studioGear=&mesh;
            capture("motion-"+std::to_string((kind-1)*15+phase*3+level));
            view.studioGear=nullptr;
        }
        return;
    }
    for (int index=0;!rabbits && index<=count;++index) {
        Mesh mesh;
        if (index<count) frameAnimal(mesh,index,species[index].studioAngle,.153,.153);
        else {
            constexpr int lineup[]={10,12,11,1,6,2,3,5,4,0,7,8,9};
            static_assert(std::size(lineup)==count);
            for (int slot=0;slot<count;++slot) {
                int kind=lineup[slot], row=slot/3;
                if (slot>=9) row=3;
                int n=row==3?4:3;
                double u=(2.*(slot-3*row)+1.)/n-1.;
                frameAnimal(mesh,kind,species[kind].studioAngle,.156/n,.038,u,.75-.50*row);
            }
        }
        view.studioGear=&mesh;
        capture("model-"+std::to_string(index));
        view.studioGear=nullptr;
    }

    win.w=1440;
    win.h=810;
    planet.ocean=true;
    planet.seed=3081991;
    view={};
    view.seconds=clockTime;
    wildlife={};
    wildlife.models.resize(count);
    for (int i=0;i<count;++i) wildlife.models[i].kind=i;
    view.wildlife=&wildlife;
    for (int index=0;index<=(rabbits ? 0 : count);++index) {
        wildlife.animals.clear();
        const auto& s=species[index<count?index:6];
        view.body=destination(planet,s.habitat);
        auto f=northFrame(unit(view.body.foot));
        view.body.axes=f;
        auto ground=surface(planet,unit(view.body.foot-f.z*1.78));
        auto place=[&](int kind,Vec at,double yaw,double lift,double size=1.) {
            unsigned id=unsigned(wildlife.animals.size())+1;
            Vec glide=lift>0.?f.x*sin(yaw)+f.z*cos(yaw):Vec{};
            wildlife.animals[id]={unsigned(kind),species[kind].coat,at-glide,at+glide,
                                  clockTime-.5,lift>0.?1.:0.,size,yaw,lift};
            if(kind<9) wildlife.animals[id].ground(planet);
        };
        renderer->newGarden();
        if (index<count) {
            Mesh mesh;
            const double lens=.225;
            auto frame=frameAnimal(mesh,index,s.fieldAngle,lens*1.24,lens*.73);
            double distance=std::max(frame.distance,.84);
            if (rabbits || index==7 || index==8 || index==9 || index==5) {
                // Short animals need a flat patch so the ground doesn't
                // swallow a tail. Sample in metres around the chosen site.
                double best=1e6;
                Vec origin=ground;
                for (int z=-4;z<=4;++z) for (int x=-4;x<=4;++x) {
                    Vec at=surface(planet,unit(origin+f.x*x+f.z*z));
                    double tilt=0.;
                    for (Vec step:{f.x,f.x*(-1.),f.z,f.z*(-1.)})
                        tilt+=fabs(dot(surface(planet,unit(at+step*.48))-at,f.y));
                    if (tilt<best) { best=tilt; ground=at; }
                }
            }
            // Legacy store shots hide plants in front of the subject.
            // Keep all live vegetation when checking rabbit contact.
            if (!s.lift && !rabbits) {
                for (int layer:{2,4}) {
                    scenery::scatterCells(planet,unit(ground),layer==4?.66:3.7,distance+1.,layer,
                        [&](Vec n,double,double,double,scenery::Random cell) {
                            Vec local=f.local((n-unit(ground))*planet.radius);
                            if (local.z<-.52 || fabs(local.x)>1.1) return;
                            for (unsigned sibling=0;sibling<16;++sibling)
                                renderer->removePlant(cell.cell+sibling,false);
                        });
                }
            }
            place(index,ground,s.yaw,s.lift);
            Vec focus=ground+f.world(frame.center)+f.y*s.lift;
            view.pitch=-s.fieldAngle;
            view.body.foot=focus-f.forward(0.,view.pitch)*distance-f.y*1.68;
            view.lens=(lens/viewScale)*(frame.distance/distance);
        } else {
            auto onGround=[&](double x,double z) { return surface(planet,unit(ground+f.x*x+f.z*z)); };
            place(6,onGround(-.78,.05),.7,0.);
            place(6,onGround(.91,-1.38),-.89,0.,.89);
            place(0,onGround(.48,1.06),-.94,0.);
            place(9,onGround(.37,-.38),.72,1.68);
            place(9,onGround(1.76,-.51),-.39,1.94);
            view.body.foot=ground+f.z*4.7-f.y*.42;
            view.pitch=-.088;
            view.lens=.296/viewScale;
        }
        previousFoot=view.body.foot;
        localSky(9.1);
        renderer->reset(planet,view.body,{});
        capture("shot-"+std::to_string(index));
    }
    return;
}
