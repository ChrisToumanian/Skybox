// Run against the isolated two-player fixture in tests/system_travel.py.
if (atlasProbe) {
    if (!atlasCapable || !ui.welcomeControls || planet.bodyIndex!=0)
        throw std::runtime_error("Expected a new player on Home with atlas support");
    capture("welcome");
    for (int k:{int('W'),int('M'),int('E'),VK_RETURN,VK_ESCAPE,VK_TAB}) {
        dispatch(WM_KEYDOWN,k,0);
        if (keys[k] || ui.page!=Page::Play || ui.chatting || ui.backpackOpen || !ui.welcomeControls)
            throw std::runtime_error("Input behind welcome guide");
        dispatch(WM_KEYUP,k,0);
    }
    mouseClick(WelcomeContinue);
    if (ui.welcomeControls || firstVisit()) throw std::runtime_error("Continue failed");
    controlsSeen.clear();
    loadProfile();
    if (firstVisit()) throw std::runtime_error("Welcome guide dismissal was not saved");
    const auto address=ui.address;
    ui.address="example.invalid:25565";
    if (!firstVisit()) throw std::runtime_error("Dismissal unexpectedly covered another server");
    ui.address=address;
    report<<"PASS: first join and per-server Continue"<<std::endl;
    auto command=[&](const std::string& text) {
        keyDown(VK_RETURN);
        for (char c:text) character(c);
        keyDown(VK_RETURN);
    };
    command("/SETSPAWN");
    waitFor([&] {return ui.sharedSpawn && !spawnCommand;});
    auto mapReady=[&] {
        waitFor([&] {
            frame();
            return !renderer->ui.atlas.pixels.empty();
        },30.);
    };
    keyDown('M');
    mapReady();
    mouseClick(MapSelector);
    if (!ui.mapMenu) throw std::runtime_error("No planet selector");
    capture("selector");
    mouseClick(MapBodyRow+1);
    if (!ui.remoteMap || ui.mapBody!=1 || planet.bodyIndex!=0 || !ui.mapAirless)
        throw std::runtime_error("Moon selection failed");
    waitFor([&] { return ui.mapPlayers.size()==1 && ui.travelPins.size()==1; });
    mapReady();
    if (ui.mapPlayers.front().name!="Luna" || ui.travelPins.front().name!="Lunar Base")
        throw std::runtime_error("Missing player or public marker");
    auto [x,y]=travelLabelCenter(ui,win.w,win.h,-3);
    const auto pos=MAKELPARAM(x,y);
    dispatch(WM_MOUSEMOVE,0,pos);
    capture("moon");
    const Vec friendAt=ui.mapPlayers.front().foot;
    const Vec pinAt=ui.travelPins.front().foot;
    dispatch(WM_LBUTTONDOWN,0,pos);
    dispatch(WM_LBUTTONUP,0,pos);
    if (ui.mapOpen()) throw std::runtime_error("Player label click ignored");
    waitFor([&] {return ui.page==Page::Play && regionReady && planet.bodyIndex==1;},25.);
    if ((view.body.foot-friendAt).length()>25 || ui.welcomeControls)
        throw std::runtime_error("Did not land near the friend");
    report<<"PASS: M, selector, Moon, click Luna, arrive beside player"<<std::endl;
    keyDown('M');
    mouseClick(MapSelector);
    mouseClick(MapBodyRow);
    if (!ui.remoteMap || ui.mapBody || ui.mapShowSelf || !ui.travelPins.empty())
        throw std::runtime_error("Home map has stale lunar data");
    mapReady();
    waitFor([&] {return ui.mapHasSpawn;});
    capture("home");
    keyDown(VK_ESCAPE);
    if (ui.remoteMap || watchedMap!=-1 || ui.mapOpen()) throw std::runtime_error("Close map");
    Sleep(550);
    command("/TP sPaWn");
    waitFor([&] {return ui.page==Page::Play && regionReady && planet.bodyIndex==0;},25.);
    keyDown('M');
    mouseClick(MapSelector);
    mouseClick(MapBodyRow+1);
    waitFor([&] {return !ui.travelPins.empty();});
    mapReady();
    auto pin=travelLabelCenter(ui,win.w,win.h,0);
    auto point=MAKELPARAM(pin.first,pin.second);
    Sleep(550);
    dispatch(WM_MOUSEMOVE,0,point);
    dispatch(WM_LBUTTONDOWN,0,point);
    dispatch(WM_LBUTTONUP,0,point);
    waitFor([&] {return ui.page==Page::Play && regionReady && planet.bodyIndex==1;},25.);
    if ((view.body.foot-pinAt).length()>5 || ui.welcomeControls)
        throw std::runtime_error("Cross-body map pin did not land at Lunar Base");
    report<<"PASS: /TP sPaWn returned to Home and clicking Lunar Base traveled to the Moon"<<std::endl;
    return;
}
