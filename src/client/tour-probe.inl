// Public map route through the four authored locations on a guest account.
// Find labels using the normal hit test and click through the window callback.
if (fs::exists(folder/"tour.probe")) {
    if (!ui.travelCapable || ui.canTeleport || ui.admin)
        throw std::runtime_error("Tour probe requires a guest with coordinate travel disabled");
    waitFor([&]{return ui.travelPins.size()==4 && ui.sharedSpawn;});
    if (previewsRequested || assets[tv].ready)
        throw std::runtime_error("Unrelated assets downloaded on join");
    ui.aa=2;
    auto settle=[&] {
        for (int i=0;i<36;++i) {
            network();
            simulate(tick);
            if (i%6==0) frame();
            Sleep(16);
        }
    };
    auto command=[&](const std::string& line) {
        keyDown(VK_RETURN);
        for(char c:line) character(c);
        keyDown(VK_RETURN);
    };
    auto clickPin=[&](const std::string& label) {
        int index=-1;
        if (label!="Spawn") {
            auto it=std::find_if(ui.travelPins.begin(),ui.travelPins.end(),
                                 [&](const auto& pin){return label==pin.name;});
            if (it==ui.travelPins.end()) throw std::runtime_error("Pin missing: "+label);
            index=int(it-ui.travelPins.begin());
        }
        keyDown('M');
        waitFor([&] {
            frame();
            return !renderer->ui.atlas.pixels.empty() && !renderer->ui.pendingDetail.valid();
        },20.);
        for (int y=0;y<win.h;y+=8)
            for (int x=0;x<win.w;x+=12) {
                if (travelPinAt(ui,win.w,win.h,x,y)!=index) continue;
                LPARAM here=MAKELPARAM(x,y);
                dispatch(WM_MOUSEMOVE,0,here);
                if (label=="Chalet") {
                    waitFor([&]{return !ui.settlements.empty();});
                    capture("tour-map");
                }
                dispatch(WM_LBUTTONDOWN,0,here);
                dispatch(WM_LBUTTONUP,0,here);
                if (ui.page!=Page::Play) throw std::runtime_error("Map did not close after selecting "+label);
                return;
            }
        throw std::runtime_error("No map hit for "+label);
    };
    settle();
    const Vec spawn=view.body.foot;
    command("/set tp Not Allowed");
    if (ui.chat.empty() || ui.chat.back().body.find(L"administrator")==std::wstring::npos)
        throw std::runtime_error("Missing guest denial");
    int trip=0;
    for (std::string name:{"Chalet","Desert Lookout","Villa","Manhattan","Spawn","Desert Lookout","Spawn"}) {
        ui.message.clear();
        if (trip<5) clickPin(name);
        else command(name=="Spawn"?"/tp spawn":"/tp Desert Lookout");
        waitFor([&]{return ui.message==name && regionReady && localModelsReady();},20.);
        settle();
        auto target=spawn;
        for (const auto& pin:ui.travelPins)
            if (pin.name==name) target=pin.foot;
        const double offset=(view.body.foot-target).length();
        report<<name<<" landing offset "<<offset<<" m, "<<blocks.size()<<" nearby objects"<<std::endl;
        if (offset>1.0) throw std::runtime_error("Bad landing: "+name);
        if (blocks.empty() || blockRows.size()!=blocks.size() || arrivingRegion)
            throw std::runtime_error("Incomplete region: "+name);
        for (size_t i=0;i<blocks.size();++i)
            if (blockRows.at(blocks[i].id)!=i || !blocks[i].withinReach(target,3000.))
                throw std::runtime_error("Stale object after travel: "+name);
        if (trip<5) capture("tour-"+name);
        ++trip;
    }
    report<<"PASS: tour markers, guest mouse travel, /tp with spaces and return to spawn"<<std::endl;
    return;
}
