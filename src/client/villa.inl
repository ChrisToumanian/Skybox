// Two white cantilevers and an open breezeway above the lagoon.
{
    planet.seed = 3081991;
    planet.radius = 45000.;
    planet.weather = 1;
    planet.ocean = planet.continents = true;
    view.cameraOffset = {};
    view.fronts.clear();
    view.seconds = 0;
    view.self = {};
    blocks.clear();
    auto island = destination(planet, Region::Island, 1);
    Frame site{island.axes.x * -1., island.axes.y, island.axes.z * -1.};
    Vec origin = site.y * planet.radius + site.z * 15.;
    auto place = [&](int slot, Vec pos, Vec size, unsigned paint = 0, double yaw = 0.) {
        Block b{uint32_t(blocks.size()+1), origin+site.world(pos), site, 1., 2*slot, paint};
        b.stretch = size;
        if (yaw) b = transformed(b, {}, yaw);
        blocks.push_back(b);
    };
    auto slab = [&](int slot, double x, double y, double z, double w, double h, double depth,
                    unsigned paint = 0) { place(slot, {x,y,z}, {w,h,depth}, paint); };
    // Shore landing, floating stone stair and recessed foundations.
    slab(9,0,-.45,0,16.2,3.,8.9,2);
    slab(11,0,1.19,0,19,.28,10.4);
    slab(2,0,1.365,0,18.9,.07,10.3,11);
    for (int j=0;j<8;++j) slab(1,4.7,1.18-j*.1575,5.43+j*.46,3.9,.14,.46);
    for (double x:{3.16,6.22}) slab(0,x,-.80,8.1,.15,1.35,.15,2);
    // Double-height split stone spine and projecting white roof slabs.
    slab(9,1.08,4.91,-.6,1.32,7.02,5.8);
    slab(11,1.08,8.49,-.6,1.48,.14,5.96);
    slab(11,-3.92,4.59,-.36,8.68,.38,7.76);
    slab(13,-3.92,4.35,-.36,8.56,.10,7.64,11);
    slab(11,-3.92,7.75,-.36,8.68,.38,7.76);
    slab(13,-3.92,7.51,-.36,8.56,.10,7.64,11);
    slab(1,-8.06,6.12,-.36,.4,2.68,7.64);
    slab(1,-6.92,2.85,-.48,.32,2.9,6.7);
    for (int floor=0; floor<2; ++floor) {
        const double deck = floor ? 4.78 : 1.4, h = floor ? 2.68 : 2.9;
        slab(17,-3.15,deck+h*.5,-2.45,7.1,h,.14);
        for (int j=0; j<5; ++j) slab(0,-6.56+1.7*j,deck+h*.5,-2.29,.075,h,.11,2);
        if (props.empty()) for (int j=0; j<(floor?12:7); ++j)
            place(2,{(floor?-7.55:-6.4)+j*.244,deck+h*.5,floor?2.24:2.64},
                  {.098,h,.30},11,.46);
        slab(0,-.07,deck+h*.5,2.42,.12,h,.12,2);
        if (!props.empty()) continue;
        // A low built-in seat and a pair of pillows under the eaves.
        slab(2,-2.55,deck+.14,.43,3.34,.28,1.,12);
        slab(0,-2.55,deck+.37,.63,3.34,.18,.76,1);
        slab(0,-2.55,deck+.57,.03,3.34,.58,.2,1);
        for (double x:{-3.82,-1.28}) slab(0,x,deck+.66,.3,.52,.4,.28,floor?6:3);
        place(litTable,{-2.55,deck+.4162,1.97},{1,1,1});
    }
    if (props.empty()) {
    // Fine dark balcony balusters and handrails.
    for (int j=0; j<10; ++j) slab(0,-7.68+.87*j,5.26,3.3,.055,.96,.055,2);
    for (int j=0; j<3; ++j) slab(0,-3.765,5.06+.35*j,3.355,7.99,.05,.05,2);
    }
    // Open, single-storey wing with a timber canopy.
    slab(11,5.22,4.58,-.6,6.96,.36,7.2);
    slab(13,5.22,4.345,-.6,6.84,.11,7.08,11);
    slab(2,5.1,2.845,-3.42,6.,2.89,.22,11);
    slab(17,4.95,2.845,-3.23,4.9,2.89,.16);
    for (int j=0; j<11; ++j) slab(2,8.,2.845,-2.91+j*.475,.48,2.89,.12,11);
    for (int j=0; j<15; ++j) slab(2,1.99+j*.464,4.42,3.98,.13,.21,1.96,11);
    slab(0,5.22,4.24,4.48,6.84,.15,.15,2);
    for (double x : {1.89,8.55}) slab(0,x,2.7825,4.48,.13,2.765,.13,2);
    slab(2,4.67,2.,-.85,4.24,1.2,1.,12);
    slab(11,4.67,2.665,-.85,4.52,.13,1.25);
    if (props.empty()) for(int i=0;i<4;++i) {
        slab(0,3.2+i,1.74,.28,.1,.68,.1,2);
        slab(2,3.2+i,2.14,.28,.56,.12,.48,10);
    }
    // Low return rails at the sides of the sundeck.
    for (double x:{-9.12,9.12}) {
        for (int j=0; j<7; ++j) slab(0,x,1.82,-4.77+j*1.58,.055,.84,.055,2);
        for (int j=0; j<3; ++j) slab(0,x+(x>0?.058:-.058),1.61+j*.336,0,.06,.065,9.68,2);
    }
    if (props.empty()) for (int j=0; j<3; ++j) {
        double x=3.2+j*1.47;
        slab(0,x,3.91,-.76,.05,.76,.05,2);
        slab(14,x,3.4,-.76,.34,.26,.34);
        slab(0,x,3.245,-.76,.28,.05,.28,1);
    }
    for(double x:{3.16,6.22}) {
        Block brace{uint32_t(blocks.size()+1), origin+site.world({x,.367,7.04}), site,1.,0,2};
        brace.stretch={.15,.20,3.64};
        blocks.push_back(transformed(brace,{},0.,.33));
    }
    if (props.empty()) for (double x:{-6.65,-4.99,-3.33}) {
        slab(2,x,1.51,4.02,1.04,.22,2.13,11);
        slab(0,x,1.685,4.02,1.,.13,2.09,1);
        slab(0,x,1.845,3.21,.96,.19,.45,6);
    }
    dress("villa",site,origin);
    auto villaView = [&](std::string name, Vec eye, Vec focus, double hour) {
        Vec ray=unit(focus-eye);
        view.body={site,origin+site.world(eye)-site.y*1.68};
        view.yaw=atan2(ray.x,-ray.z);
        view.pitch=asin(ray.y);
        localSky(hour);
        renderer->reset(planet,view.body,blocks);
        capture(name);
    };
    villaView("villa", {-8.8,4.0,14.1}, {-.5,3.6,.4}, 16.7);
    villaView("villa-2", {10.4,5.25,15.8}, {.95,3.25,.45}, 16.3);
    villaView("villa-3", {-10.35,2.21,13.85}, {-.65,3.6,.4}, 17.32);
    if (!props.empty()) {
        villaView("villa-4", {-8.7,3.72,8.28}, {-2.27,2.6,2.1}, 16.12);
        villaView("villa-5", {6.6,3.21,11.49}, {-.24,3.57,.49}, 15.7);
        villaView("villa-6", {-5.7,3.03,14.75}, {-.35,3.34,.2}, 15.88);
    }
    blocks.clear();
}
