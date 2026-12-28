// Optional offline terrain study, with an ordinary server-supplied 4x4.
if (std::ifstream plan{folder/"dunes.plan"};plan) {
    planet=Planet{};
    planet.weather=1;
    planet.dayMinutes=0;
    ui.aa=2;
    view.seconds=.2;
    view.cameraOffset={};
    if (!(plan>>planet.seed)) throw std::runtime_error("Expected a planet seed");
    view.body=destination(planet,Region::Dunes);
    const auto base=view.body.foot;
    const auto site=view.body.axes;
    auto& car=assets[22];
    if (std::ifstream model{folder/"car.visual",std::ios::binary};model) {
        car.kind=24;
        car.color=0x79AA74;
        car.half={1.1,.93,2.16};
        car.name="Trail 4x4";
        car.ready=renderer->furniture.load(22,std::string(std::istreambuf_iterator<char>(model),{}));
        if (!car.ready) throw std::runtime_error("Trail model failed to load");
    }
    double yaw,pitch,hour,distance;
    int photo=0;
    while (plan>>yaw>>pitch>>hour>>distance && photo<30) {
        blocks.clear();
        view.yaw=yaw; view.pitch=pitch;
        view.body.foot=base;
        localSky(hour);
        view.vehicleLights.clear();
        view.seconds=.2;
        if (distance>0 && car.ready) {
            Vec axis=unit(base);
            Vec bow=site.forward(yaw+2.67);
            Vec course=unit(cross(bow,axis));
            Vec start=unit(base-course*14.+bow*.84);
            const auto axes=orient(start,bow);
            blocks.push_back({1,surface(planet,start)+start*car.half.y,axes,1.,44,3});
            view.body.foot=base-site.forward(yaw)*distance+axis*.91;
            view.vehicleLights[1]=automaticHeadlights(dot(sunlight(hourAt(planet,view.seconds)),axis));
        }
        renderer->reset(planet,view.body,blocks);
        if (!blocks.empty()) {
            auto& trail=blocks.front();
            auto driver=Body{orient(trail.axes.y,trail.axes.x*-1.),trail.center};
            driver.velocity=trail.axes.z*10.;
            // Run the normal suspension, track sampling and fade pass.
            for (int step=0;step<90;step++) {
                Motion control;
                control.strafe=step<9 ? -1 : step<19 ? 1 : 0;
                drive(driver,trail,control,planet,blocks);
                view.seconds+=tick;
                if (step%6==0) draw();
            }
        }
        draw();
        capture("sand-"+std::to_string(++photo));
    }
    return;
}
