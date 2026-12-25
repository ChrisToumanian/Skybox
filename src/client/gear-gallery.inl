// --gallery <folder> with a gear.plan marker. Render the same dye variations
// worn in play, so leather tabs, stitching and clasps keep their own colors.
if (fs::exists(folder/"gear.plan")) {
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
    view.seconds=.16;
    view.pitch=0;
    view.lens=.174/viewScale;
    view.cameraOffset=site.world({0,.94-1.68,3.});
    renderer->reset(planet,view.body,blocks);

    // Turn each model on the same studio stage. The hiking boots benefit
    // from a higher side view, while the pack is best seen from behind.
    struct Pose { double turn, lift, roll; };
    constexpr Pose angles[]={
        {2.49,.41,-.09}, {2.99,.15,-.018}, {2.91,.162,-.021},
        {3.14,.078,.17}, {3.03,.043,-.042}, {2.31,.43,-.034},
        {-.42,.19,-.05}, {-2.172,.067,.635}
    };
    static_assert(std::size(angles)==cloth::Count+1);
    for (int slot=0;slot<=cloth::Count;++slot) {
        const auto pose=angles[slot];
        auto turn=[&](Vec p) {
            double x=p.x*cos(pose.turn)+p.z*sin(pose.turn);
            double z=p.z*cos(pose.turn)-p.x*sin(pose.turn);
            double y=p.y*cos(pose.lift)-z*sin(pose.lift);
            return Vec{x*cos(pose.roll)-y*sin(pose.roll),x*sin(pose.roll)+y*cos(pose.roll),
                       p.y*sin(pose.lift)+z*cos(pose.lift)};
        };
        const std::string prefix="gear-"+std::to_string(slot)+"-";
        for (int color=0;color<(slot==cloth::Count ? 1 : 8);++color) {
            auto mesh=studioGear(slot,withWardrobeColor(0,slot,color));
            if (mesh.indices.empty()) throw std::runtime_error("Empty equipment mesh "+prefix);
            Vec lo{99,99,99},hi{-99,-99,-99};
            for (auto& vertex : mesh.vertices) {
                Vec p=turn(vertex.pos);
                vertex.pos=p;
                vertex.normal=turn(vertex.normal);
                lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
                hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
            }
            Vec center=(lo+hi)*.5;
            // Fit the projected bounds, accounting for perspective at the
            // ends of the torch, brim and toes. Leave a six percent border.
            double fitDistance=.001;
            for (const auto& vertex:mesh.vertices) {
                Vec p=Vec(vertex.pos)-center;
                fitDistance=std::max(fitDistance,p.z+std::max(fabs(p.x),fabs(p.y))/.153);
            }
            for (auto& vertex:mesh.vertices)
                vertex.pos=Vec{0,.94,0}+(Vec(vertex.pos)-center)*(3./fitDistance);
            view.studioGear=&mesh;
            capture(prefix+std::to_string(color));
            if (color==0) {
                view.studioMask=true;
                capture(prefix+"mask");
                view.studioMask=false;
            }
            view.studioGear=nullptr;
        }
    }
    return;
}
