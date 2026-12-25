// Small, repeatable player builds for the release gallery. All measurements
// are in metres and use the same material slots as tests/gallery.py.
{
    planet = Planet{};
    planet.seed=973121;
    planet.weather=1;
    planet.dayMinutes=0;
    view.seconds=0;
    constexpr double rightAngle=1.5707963267948966;
    const int stone=9, pine=2, brick=8, slate=12, lamp=3;
    const unsigned cedar=woodPaint(3), walnut=woodPaint(5), dark=woodPaint(6);
    Frame site;
    Vec origin;
    auto locate=[&](Vec place,double heading,double lift) {
        blocks.clear();
        Vec north=unit(place);
        view.body={northFrame(north),surface(planet,north)};
        site=orient(north,cross(view.body.axes.forward(heading),north));
        origin=view.body.foot+site.y*lift;
    };
    auto blockAt=[&](int slot,Vec point,Vec size=Vec{1,1,1},unsigned stain=0,double yaw=0.,double tilt=0.) {
        Block b{uint32_t(blocks.size()+1),origin+site.world(point),site,1.,slot*2,stain,size};
        blocks.push_back(transformed(b,{},yaw,tilt));
    };
    auto photo=[&](const char* name,Vec eye,Vec target,double hour) {
        view.body.foot=origin+site.world(eye)-site.y*1.68;
        skyView(unit(site.world(target-eye)));
        localSky(hour);
        renderer->reset(planet,view.body,blocks);
        capture(name);
    };

    // Lake refuge. A high gable with an open truss over a covered veranda.
    locate({-.2147315502311,-.9419525128906,.2581004161068},2.54,props.empty()?1.25:1.64);
    blockAt(stone,{0,-2.12,-.9},{7.84,4.,6.24});
    blockAt(pine,{0,-.13,.28},{8.26,.26,8.96},walnut);
    for (int i=0;i<8;++i) {
        blockAt(pine,{0,-.135-.195*i,4.94+.36*i},{2.55,.17,.36},walnut);
        for (int side:{-1,1})
            blockAt(stone,{side*1.32,-1.75-.1*i,4.94+.36*i},{.26,3.4-.19*i,.362});
    }
    for (double side:{-1.,1.}) {
        for (double z:{-3.92,0.,2.12,4.5}) {
            blockAt(pine,{side*3.88,.39,z},{.26,4.78,.26},dark);
            blockAt(stone,{side*3.88,-1.15,z},{.53,3.05,.53});
        }
        blockAt(pine,{side*3.89,1.33,-.9},{.16,2.66,6.2},cedar);
        blockAt(pine,{side*3.86,2.69,.32},{.32,.32,9.82},walnut);
        blockAt(pine,{side*3.32,1.34,2.12},{1.12,2.68,.16},walnut);
        blockAt(pine,{side*1.94,.44,2.12},{1.84,.88,.16},walnut);
        blockAt(17,{side*1.94,1.72,2.12},{1.81,1.67,.13});
        for (double x:{1.,1.96,2.87})
            blockAt(pine,{side*x,1.56,2.26},{.14,3.12,.16},dark);
        blockAt(pine,{side*2.,.86,2.26},{2.07,.15,.23},cedar);
        for (double z:{-.55,1.6,3.69}) {
            blockAt(20,{side*3.99,.54,z});
        }
        blockAt(20,{side*2.61,.54,4.56},{1.,1.,1.22},0,rightAngle);
        blockAt(pine,{side*3.63,.78,4.36},{.48,.12,.49},walnut);
        blockAt(lamp,{side*3.63,1.34,4.36});
        blockAt(pine,{side*1.45,.83,2.53},{.38,.12,.56},walnut);
        blockAt(lamp,{side*1.45,1.39,2.56});
        // Slate roof, verge boards and rafters share the same pitch.
        constexpr double pitch=.702;
        blockAt(slate,{side*2.36,4.08,.26},{10.,.22,6.19},2,rightAngle,-side*pitch);
        for (double z:{-4.71,2.25,4.56,5.23})
            blockAt(pine,{side*2.36,3.93,z},{.22,.31,6.22},walnut,rightAngle,-side*pitch);
        blockAt(pine,{side*4.71,2.04,.26},{.18,.28,10.2},dark);
        blockAt(pine,{side*1.28,3.39,4.52},{.15,.19,1.95},cedar,rightAngle,side*.74);
        blockAt(pine,{side*2.0,3.45,2.15},{.18,1.51,.19},dark);
    }
    blockAt(pine,{0,1.4,-3.91},{7.72,2.8,.24},walnut);
    blockAt(pine,{0,2.69,4.49},{7.92,.26,.24},walnut);
    blockAt(pine,{0,2.71,2.18},{7.92,.25,.24},dark);
    for(double side:{-1.,1.}) {
        blockAt(pine,{.48*side,1.23,2.04},{.93,2.45,.14},cedar);
        blockAt(17,{.48*side,1.74,2.128},{.62,.94,.07});
        blockAt(14,{.12*side,.97,2.16},{.07,.24,.13},2);
    }
    // Fill the gable with individual courses under the sloping roof.
    for (int i=0;i<20;++i) {
        double y=2.8+i*.157;
        for (double z:{2.12,-3.92})
            blockAt(pine,{0,y,z},{7.55-i*.385,.156,.16},cedar);
    }
    blockAt(pine,{0,4.32,4.51},{.23,3.18,.23},walnut);
    blockAt(pine,{0,6.11,.26},{.29,.19,10.12},dark);
    blockAt(17,{0,4.08,2.29},{2.23,1.8,.17});
    blockAt(pine,{0,4.08,2.4},{.13,2.,.16},dark);
    blockAt(pine,{0,4.09,2.41},{2.46,.12,.16},dark);
    blockAt(stone,{-2.62,2.41,-1.66},{1.03,8.36,1.08});
    blockAt(stone,{-2.62,6.62,-1.66},{1.27,.17,1.32});
    blockAt(brick,{-2.62,6.91,-1.66},{.65,.43,.68});
    if (props.empty()) {
        blockAt(18,{-2.42,.23,3.26});
        blockAt(litTable,{2.6,.418,3.25});
    } else {
        dress("cabin",site,origin);
        for (Vec p:{Vec{-6.,9.,-1.}, {-7.3,6.,2.8}, {6.04,6.9,-3.7}, {8.6,9.2,-6.}, {6.15,4.2,2.5},
                    {9.20,7.56,1.73}, {11.3,6.1,.2}, {8.15,4.,4.1}, {9.34,3.1,5.2}}) {
            Vec up=unit(origin+site.world({p.x,0,p.z}));
            auto ground=surface(planet,up);
            if (ground.length()>planet.radius-.45)
                blocks.push_back({uint32_t(blocks.size()+1),ground+up*(p.y*.5-.16),site,
                                  p.y/(2*assets[23].half.y),46});
        }
        photo("gable",{-6.15,3.13,13.29},{.24,2.38,1.13},15.35);
        photo("porch",{-2.58,1.94,8.82},{0,1.73,3.59},16.4);
        photo("hearth",{-4.26,2.69,12.34},{0,2.44,2.1},16.63);
    }
    photo("refuge",{-7.9,3.68,13.95},{0,2.28,.41},16.84);
    photo("cabin",{6.7,2.57,14.1},{0,2.5,1.},7.8);
    photo("alpine",{-6.84,2.64,13.81},{0,2.58,.8},9.67);
    photo("chalet",{-6.45,3.55,13.9},{0,2.27,1.04},15.79);
    photo("lodge",{-5.3,1.99,13.7},{0,2.75,.86},17.92);

    // The desert outpost steps up from a shaded arcade to an open watchtower.
    locate({.65404329659,-.33190102731,.6797566287},-1.49,.55);
    const int adobe=10;
    auto wall=[&](double x,double y,double z,double w,double h,double depth) {
        blockAt(adobe,{x,y,z},{w,h,depth});
    };
    wall(0.,-1.45,0.,12.2,2.9,7.65);
    blockAt(stone,{0,-1.1,0},{12.26,1.49,7.71});
    wall(0.,1.51,-2.1,11.98,3.02,3.36);
    for(double x:{-5.64,-2.62,.4,3.42,5.64}) {
        wall(x,1.53,3.39,.52,3.06,.55);
        blockAt(stone,{x,.32,3.39},{.62,.66,.65});
        blockAt(pine,{x,2.87,3.4},{.78,.22,.73},walnut);
        blockAt(pine,{x,1.26,3.82},{.43,.12,.64},walnut);
        blockAt(lamp,{x,1.82,3.91});
    }
    for(double x:{-4.1,-1.1,1.91,4.57}) {
        blockAt(pine,{x,1.17,-.39},{1.43,2.34,.17},walnut);
        blockAt(pine,{x,2.35,-.34},{1.84,.23,.27},cedar);
        for (double side:{-1.,1.})
            blockAt(pine,{x+side*.78,1.16,-.33},{.13,2.32,.17},dark);
    }
    if (props.empty()) {
        blockAt(18,{-3.78,.24,2.2});
        blockAt(18,{1.77,.24,2.2});
    }
    wall(0.,3.23,0.,12.,.39,7.51);
    for (int i=0;i<18;i++)
        blockAt(pine,{-5.55+i*.65,3.14,.12},{.24,.26,8.25},walnut);
    for(double z:{-3.58,3.58})wall(0,3.66,z,12.,.55,.34);
    for(double x:{-5.82,5.82})wall(x,3.66,0,.36,.54,6.84);
    for(int i=0;i<5;i++)wall(-1.1,-.53-.14*i,3.99+i*.38,2.65,.92,.38);
    // Tower has deep window reveals and an open, timber-shaded top floor.
    wall(3.32,4.83,-.31,4.17,2.94,4.26);
    for(double x:{2.2,3.35,4.50}){
        blockAt(pine,{x,5.12,1.85},{.57,1.27,.1},dark);
        blockAt(pine,{x,5.8,1.93},{.85,.11,.28},walnut);
        wall(x,4.45,1.99,.83,.14,.41);
    }
    wall(3.32,6.51,-.31,4.59,.43,4.66);
    for(int i=0;i<7;i++)
        blockAt(pine,{1.52+i*.60,6.3,-.31},{.21,.21,5.01},dark);
    for(double x:{1.45,5.19})for(double z:{-2.22,1.6}){
        wall(x,7.75,z,.48,2.18,.5);
        blockAt(pine,{x,8.75,z},{.73,.22,.76},walnut);
    }
    for(double z:{-2.19,1.59})
        blockAt(20,{3.32,7.23,z},{1.,.9,1.63},0,rightAngle);
    for(double x:{1.5,5.15})blockAt(20,{x,7.23,-.31},{1.,.9,1.68});
    blockAt(pine,{3.32,8.98,-.31},{5.13,.25,5.03},walnut);
    for(int i=0;i<9;++i)
        blockAt(pine,{1.03+.57*i,9.17,-.31},{.22,.18,5.56},cedar);
    wall(3.32,9.3,-.31,4.71,.26,4.81);
    blockAt(lamp,{3.32,7.225,.57});
    // Slatted shade canopy over the roof terrace.
    for(double x:{-5.4,-.56})for(double z:{-2.84,1.42})
        blockAt(pine,{x,4.72,z},{.23,2.59,.23},walnut);
    for(double z:{-2.84,1.42})
        blockAt(pine,{-2.98,5.96,z},{5.83,.25,.26},walnut);
    for (int i=0;i<14;++i)
        blockAt(pine,{-5.71+i*.42,6.15,-.67},{.21,.19,5.24},cedar);
    if (props.empty()) {
        blockAt(18,{-3.63,3.66,-1.81});
        blockAt(litTable,{-2.37,3.84,-.52});
    } else dress("desert",site,origin);
    for(int i=0;i<19;++i)
        wall(-6.93,1.18-.18*i,-3.19+.38*i,1.71,4.42,.38);
    if (!props.empty()) {
        photo("awning",{-.58,5.12,5.25},{-3.22,4.35,-.277},16.24);
        photo("arcade",{-5.2,3.6,15.5},{0,3.82,1.24},15.3);
        photo("adobe",{6.5,5.26,17.6},{0,3.82,1.24},16.66);
        photo("oasis",{-8.88,6.48,16.73},{.22,3.81,1.6},7.85);
    }
    photo("outpost",{-11.,4.5,18.1},{.22,3.71,0},7.28);
    photo("lookout",{-9.4,2.78,17.2},{0,3.58,0},17.7);
    photo("terrace",{11.,6.04,17.6},{0,3.91,0},16.25);
}
