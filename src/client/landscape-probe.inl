// Invoked only by --probe on a scratch world. Send real input through the
// client and wait for the authoritative surface before inspecting each tool.
if (fs::exists(folder/"landscape.probe")) {
    ui.aa=2;
    waitFor([&]{return ui.terrainReady && ui.admin;});
    net->sendLine("GO","Meadow");
    waitFor([&]{return ui.message=="Meadow" && regionReady;});
    net->sendLine("ENV",840,0,1);
    auto settle=[&](double duration){
        double until=now()+duration;
        do {network();simulate(tick);frame();Sleep(9);} while(now()<until);
    };
    settle(.4);
    keyDown(VK_TAB);
    view.pitch=-.52;
    updateCamera(1.);
    dispatch(WM_MOUSEWHEEL,MAKEWPARAM(0,-7*WHEEL_DELTA),0);
    updateCamera(1.);
    mouseClick(TerrainButton);
    if (!ui.sculpting() || ui.terrainTool!=0) throw std::runtime_error("No raise brush");
    auto xy=MAKELPARAM(win.w*7/10,win.h*57/100);
    dispatch(WM_MOUSEMOVE,0,xy);
    auto radius=ui.brushRadius;
    auto zoomSetting=zoomSteps;
    dispatch(WM_MOUSEWHEEL,MAKEWPARAM(0,2*WHEEL_DELTA),0);
    if (zoomSteps!=zoomSetting || radius==ui.brushRadius) throw std::runtime_error("Brush wheel");
    dispatch(WM_MOUSEWHEEL,MAKEWPARAM(0,-2*WHEEL_DELTA),0);
    settle(.1);
    capture("raise");
    for (int mode=0;mode<UiState::terrainCount;++mode) {
        if(mode==1) keyDown('8');
        if(mode>=2) mouseClick(TerrainButton+mode);
        if(ui.terrainTool!=mode)throw std::runtime_error("Brush selection");
        dispatch(WM_MOUSEMOVE,0,xy);
        settle(.1);
        auto before=planet.terrain;
        for (int i=0;!view.brushCenter && i<10;++i) {
            xy=MAKELPARAM(win.w*(3+i%5)/10,win.h*(4+i/5)/10);
            dispatch(WM_MOUSEMOVE,0,xy);
            simulate(tick);
        }
        if(!view.brushCenter)throw std::runtime_error("Missing terrain cursor");
        dispatch(WM_LBUTTONDOWN,MK_LBUTTON,xy);
        if(!brushing)throw std::runtime_error("Terrain click did not start a stroke");
        settle(mode==0 ? 1.25 : .18);
        dispatch(WM_LBUTTONUP,0,xy);
        waitFor([&]{return planet.terrain!=before;});
        settle(.35);
        waitFor([&]{frame();return renderer->landscapeReady();},12.);
        capture(mode==0 ? "raised" : mode==1 ? "lower" : mode==2 ? "flatten" : "clear");
        report<<"PASS: terrain button "<<mode<<std::endl;
    }
    keyDown('2');
    if (ui.sculpting())throw std::runtime_error("Brush remained selected");
    keyDown(VK_TAB);
    net->sendLine("ENV",-1,0,3);
    waitFor([&]{return !view.fronts.empty() && view.fronts.back().kind==3 &&
                      now()-epoch >= view.fronts.back().started;});
    keyDown('M');
    if (!ui.radar) mouseClick(Radar);
    waitFor([&]{frame();return !renderer->ui.atlas.pixels.empty() && !renderer->ui.pendingDetail.valid();},20.);
    capture("weather");
    dispatch(WM_MOUSEMOVE,0,MAKELPARAM(win.w/2,win.h/2));
    // Include GPU completion and UI upload in this timed pan/zoom sweep.
    double peakZoom=0.;
    auto sweep=[&](bool zoom) {
        std::vector<double> times;
        for (int i=0;i<56;++i) {
            double start=now();
            if (zoom) dispatch(WM_MOUSEWHEEL,MAKEWPARAM(0,(i%28<14?1:-1)*WHEEL_DELTA),0);
            else {
                if (i%14==0) {pointer(win.w/2,win.h/2);button(MapView);}
                pointer(ui.mx+(i%28<14?10:-10),ui.my+((i%14)<7?4:-4));
                if (i%14==13) drop();
            }
            frame();
            peakZoom=std::max(peakZoom,ui.mapZoom);
            times.push_back((now()-start)*1000.);
            network();
        }
        std::sort(times.begin(),times.end());
        report<<(zoom?"Zoom":"Pan")<<" radar median "<<times[28]<<" ms, p95 "<<times[53]<<" ms"<<std::endl;
    };
    sweep(false);
    sweep(true);
    if (ui.mapZoom!=1. || peakZoom!=256.) throw std::runtime_error("Map zoom limits");
    for(int i=0;i<16;++i) dispatch(WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA),0);
    waitFor([&]{frame();return !renderer->ui.pendingDetail.valid();},20.);
    capture("weather-detail");
    mouseClick(Radar);
    if (ui.radar) throw std::runtime_error("Weather toggle stuck");
    capture("terrain-map");
    report<<"PASS: terrain brushes and local weather"<<std::endl;
    return;
}
