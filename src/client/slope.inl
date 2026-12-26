// Repeatable vehicle lighting and wheel contact check at a saved world pose.
// The plan provides the seed, a saved object row and eye offsets in metres.
if (std::ifstream plan{folder/"slope.plan"};plan) {
    planet=Planet{};
    planet.weather=1;
    planet.dayMinutes=0;
    ui.aa=2;
    view.seconds=.2;
    view.cameraOffset={};
    Block car;
    auto& p=car.center;
    auto& x=car.axes.x;
    auto& y=car.axes.y;
    if (!(plan>>planet.seed>>car.id>>p.x>>p.y>>p.z>>x.x>>x.y>>x.z>>y.x>>y.y>>y.z
              >>car.size>>car.finish) || car.finish!=110)
        throw std::runtime_error("Expected a saved SUV pose");
    car.axes.z=unit(cross(x,y));
    const int slot=car.finish/2;
    auto& asset=assets[slot];
    asset.kind=24;
    asset.color=0x20232B;
    asset.half={1.1495,.9245,2.522};
    asset.name="Midnight SUV";
    std::ifstream model{folder/"car.visual",std::ios::binary};
    asset.ready=renderer->furniture.load(slot,std::string(std::istreambuf_iterator<char>(model),{}));
    if (!asset.ready) throw std::runtime_error("SUV model failed to load");
    blocks={car};
    view.vehicleLights[car.id]=false;
    const auto site=orient(unit(p),x);
    double side,rise,along,hour;
    // Warm up the temporal tyre effects when replaying a moving saved pose.
    double speed=0;
    std::ifstream(folder/"speed.plan")>>speed;
    int shot=0;
    while (plan>>side>>rise>>along>>hour && shot<16) {
        auto delta=Vec{side,rise,along};
        auto ray=unit(delta*-1.);
        view.body={site,p+site.world(delta)-site.y*1.68};
        view.yaw=atan2(ray.x,-ray.z);
        view.pitch=asin(ray.y);
        localSky(hour);
        renderer->reset(planet,view.body,blocks);
        if (speed>0.) {
            for (int step=9;step>=0;--step) {
                blocks.front().center=p-car.axes.z*(speed*tick*step);
                view.seconds+=tick;
                draw();
            }
        } else draw();
        capture("slope-"+std::to_string(++shot));
    }
    return;
}
