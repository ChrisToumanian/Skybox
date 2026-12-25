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
        window(site,origin,{-3.17,deck+h*.5,-2.45},7.16,h,{0,0,-1});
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
    // Timber jambs leave the full bar window open to the lagoon.
    slab(2,2.3,2.845,-3.23,.4,2.89,.22,11);
    slab(2,7.75,2.845,-3.23,.7,2.89,.22,11);
    window(site,origin,{4.95,2.845,-3.23},4.9,2.89,{0,0,-1});
    for (double x:{4.13,5.77}) slab(2,x,2.845,-3.23,.067,2.89,.15,11);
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
    if (!props.empty()) {
        // A continuous glazed frontage to the low living room. The doorway
        // and its exposed timber return line up with the terrace lounge.
        window(site,origin,{-4.645,2.85,2.65},4.23,2.9,{0,0,1});
        window(site,origin,{-.155,2.85,2.65},1.15,2.9,{0,0,1});
        for (double x:{-6.69,-5.28,-3.87,.36})
            slab(0,x,2.85,2.65,.086,2.90,.13,2);
        slab(11,-1.63,4.09,2.65,1.8,.42,.25);
        slab(2,.351,2.85,2.46,.137,2.9,.429,11);
        // A low sideboard below the glazing. The television sits on a
        // separate teak cabinet facing into the lounge along the west wall.
        slab(2,-3.82,1.699,-2.064,3.397,.458,.485,11);
        slab(11,-3.82,1.978,-2.067,3.52,.1,.526);
        for (double x:{-5.,-3.82,-2.64})
            slab(1,x,1.699,-1.81,1.097,.373,.052,1);
        for (int i=0;i<18;++i)
            slab(2,-6.714,2.85,-1.381+i*.132,.091,2.9,.102,11);
        slab(2,-6.327,1.673,-.261,.64,.546,1.926,11);
        slab(11,-6.324,1.981,-.261,.721,.07,1.977);
        place(tv,{-6.27,2.339,-.254},{1.,1.,1.},0,-1.57079632679);
        blocks.back().finish|=1; // The screen stays off until someone clicks it.
        furnish(site,origin,"villa.tray",{-2.633,2.028,-2.067},-.16,.907);
        furnish(site,origin,"villa.lantern",{-5.207,2.028,-2.047},.156,.818);
        furnish(site,origin,"villa.palm",{-6.149,1.4,-1.821},.413,.865);
        furnish(site,origin,"villa.side",{-5.681,1.4,.646},-.394);
        furnish(site,origin,"villa.light",{-3.78,3.18,.92});
        slab(2,0.,1.87,-1.60,.619,.94,1.27,11);
        slab(11,0.,2.402,-1.60,.76,.124,1.36);
        slab(3,0.,2.964,-1.8,1.,1.,1.);
        // A light stair cantilevers off the back of the deck. The landing
        // turns around the end of the upstairs window to reach the balcony.
        for (int i=0;i<20;++i) {
            double x=.155-.31*i, y=1.4+.169*(i+1);
            slab(2,x,y-.068,-4.702,.31,.136,.915,11);
            if (i%4==0)
                slab(0,x,y+.397,-5.135,.06,.94,.06,2);
        }
        for (double z:{-4.39,-5.034,-5.135}) {
            const bool handrail=z<-5.1;
            double width=handrail?.078:.123, depth=handrail?.076:.207;
            slab(0,-2.79,3.1745+(handrail?.877:-.226),z,width,depth,hypot(6.2,3.38),2);
            blocks.back()=transformed(blocks.back(),{},1.57079632679,-atan2(3.38,6.2));
        }
        slab(11,-7.075,4.59,-4.702,2.37,.38,.924);
        slab(0,-7.075,5.707,-5.135,2.37,.09,.078,2);
        for (double x:{-8.10,-7.105,-6.043})
            slab(0,x,5.228,-5.135,.06,.96,.06,2);
        // A small reading corner on the upper level keeps the passage free.
        furnish(site,origin,"villa.light",{-2.46,6.34,1.635});
        furnish(site,origin,"villa.side",{-4.35,4.78,.185},.08);
        furnish(site,origin,"villa.palm",{-.369,4.78,-1.77},.1);
        checkEntry("villa",site,origin,{-1.63,1.4,2.65});
        if (touring) {
            Vec start=origin+site.world({.84,1.4,-4.699});
            Body guest{orient(unit(start),site.x),start};
            Motion step;
            step.forward=1;
            for(int i=0;i<176;++i) {
                step.yaw=i<112 ? -1.57079632679 : 3.14159265359;
                move(guest,step,planet,blocks);
            }
            Vec end=site.local(guest.foot-origin);
            if (end.z<-.3 || fabs(end.y-4.78)>.05)
                throw std::runtime_error("Villa staircase obstructed: "+std::to_string(end.x)+
                    " "+std::to_string(end.y)+" "+std::to_string(end.z));
        }
    }
    tourStop("villa",site,origin,{4.7,.151,8.78},{.12,3.51,1.},{9.52,8.62,5.4},false);
    auto villaView = [&](std::string name, Vec eye, Vec focus, double hour) {
        if (roomsOnly && name!="inside-villa") return;
        if (touring && name!="inside-villa" && name!="villa" && name!="villa-6") return;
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
        villaView("inside-villa", {-.362,3.018,-.891}, {-4.438,2.411,1.036}, 16.84);
        villaView("villa-4", {-8.7,3.72,8.28}, {-2.27,2.6,2.1}, 16.12);
        villaView("villa-5", {6.6,3.21,11.49}, {-.24,3.57,.49}, 15.7);
        villaView("villa-6", {-5.7,3.03,14.75}, {-.35,3.34,.2}, 15.88);
    }
    blocks.clear();
}
