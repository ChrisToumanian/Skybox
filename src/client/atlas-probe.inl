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
    waitFor([&] {return ui.sharedSpawn && localSpawn;});
    const Vec homeSpawn=*localSpawn;
    if ((homeSpawn-view.body.foot).length()>1.)
        throw std::runtime_error("First visit missed the default Spawn");
    keyDown('Y');
    if (!skew) throw std::runtime_error("Slew unavailable");
    skew->eye=skew->axes.y*planet.radius*2.8;
    skew->pitch=-1.56;
    const Vec cameraBefore=skew->eye;
    dispatch(WM_KEYDOWN,'W',0);
    keyDown(VK_RETURN);
    for (char c:std::string("My way to the Moon")) {
        if (c>='a' && c<='z') dispatch(WM_KEYDOWN,c-'a'+'A',0);
        character(c);
        flyCamera(.03);
        if (c>='a' && c<='z') dispatch(WM_KEYUP,c-'a'+'A',0);
    }
    if (!ui.chatting || !skew || (skew->eye-cameraBefore).length()>.01 || ui.mapOpen())
        throw std::runtime_error("Typing moved the camera or opened the map");
    capture("space-chat");
    if (renderer->ui.chatTop<=0) throw std::runtime_error("Missing slew chat");
    keyDown(VK_RETURN);
    waitFor([&] {return !ui.chat.empty() && ui.chat.back().body==L"My way to the Moon";});
    character('/');
    if (!ui.chatting || ui.chatInput!=L"/") throw std::runtime_error("Slash in space");
    keyDown(VK_ESCAPE);
    if (!slewing()) throw std::runtime_error("Cancel did not restore slew controls");
    keyDown(VK_ESCAPE);
    if (ui.page!=Page::Paused) throw std::runtime_error("No pause menu while slewing");
    keyDown(VK_ESCAPE);
    keyDown('M');
    if (!ui.mapOpen() || !skew) throw std::runtime_error("No map while slewing");
    keyDown('M');
    keyDown('Y');
    if (skew) throw std::runtime_error("Failed to return from space");
    keyDown(VK_TAB);
    keyDown('Y');
    keyDown(VK_RETURN);
    character('x');
    if (!skew || !ui.chatting || !ui.toolsOpen) throw std::runtime_error("Slew chat from Build");
    toggleSkew(); // Forced return, as when the admin flag is revoked.
    if (ui.page!=Page::Play || !ui.chatting || ui.chatInput!=L"x")
        throw std::runtime_error("Lost draft on forced return");
    keyDown(VK_ESCAPE);
    if (ui.page!=Page::Build || ui.chatting) throw std::runtime_error("Build did not resume");
    keyDown(VK_TAB);
    report<<"PASS: slew chat entry, echo, camera focus, slash, Escape and M"<<std::endl;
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
    waitFor([&] {return localSpawn.has_value();});
    const Vec moonSpawn=*localSpawn;
    Sleep(550);
    command("/TP sPaWn");
    waitFor([&] {return regionReady && (view.body.foot-moonSpawn).length()<2.;},15.);
    if (planet.bodyIndex!=1) throw std::runtime_error("Spawn left the Moon");
    keyDown('M');
    mouseClick(MapSelector);
    mouseClick(MapBodyRow);
    if (!ui.remoteMap || ui.mapBody || ui.mapShowSelf || !ui.travelPins.empty())
        throw std::runtime_error("Home map has stale lunar data");
    mapReady();
    waitFor([&] {return ui.sharedSpawn;});
    auto clickSpawn=[&] {
        auto label=travelLabelCenter(ui,win.w,win.h,-1);
        if (label.first<0) throw std::runtime_error("Spawn label missing");
        auto xy=MAKELPARAM(label.first,label.second);
        Sleep(550);
        dispatch(WM_MOUSEMOVE,0,xy);
        dispatch(WM_LBUTTONDOWN,0,xy);
        dispatch(WM_LBUTTONUP,0,xy);
        if (ui.remoteMap || watchedMap!=-1 || ui.mapOpen()) throw std::runtime_error("Spawn click ignored");
    };
    capture("home");
    clickSpawn();
    waitFor([&] {return ui.page==Page::Play && regionReady && planet.bodyIndex==0;},25.);
    if ((view.body.foot-homeSpawn).length()>2.) throw std::runtime_error("Missed remote Spawn");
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
    waitFor([&] {return ui.sharedSpawn;});
    keyDown('M');
    mapReady();
    clickSpawn();
    waitFor([&] {return regionReady && (view.body.foot-moonSpawn).length()<2.;},15.);
    if (planet.bodyIndex!=1) throw std::runtime_error("Local click left the Moon");
    report<<"PASS: local /TP sPaWn, remote Home Spawn, global Lunar Base and local Moon Spawn clicks"<<std::endl;
    return;
}
