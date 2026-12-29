// Exercise controller-only play against the test server without starting
// an installed headset. Use real UI layout, events, profiles and hit tests.
{
    const int oldZoom=zoomSteps;
    const auto oldYaw=view.yaw, oldPitch=view.pitch;
    const auto oldOrbit=orbit, oldZoomDistance=zoom;
    const auto oldOffset=view.cameraOffset;
    presenting=vrArmed=ui.vrActive=true;
    stereo={};
    snapYaw=view.yaw;
    auto input=[&](VrInput sample) {
        sample.focused=true;
        vr=sample;
        trackHead(1./80.);
    };
    auto aimAt=[&](LPARAM pos) {
        VrInput sample;
        const double x=GET_X_LPARAM(pos),y=GET_Y_LPARAM(pos);
        const auto& p=ui.space[ui.space.target];
        sample.aim={{},unit(vrAxes().local(p.point(x,y)-camera().eye())),true};
        ui.vrPointer=false;
        return sample;
    };
    auto trigger=[&](int id) {
        preparePanels();
        ui.space.target=ui.vrTyping ? Pane::Keyboard :
            id==MenuButton || id==GridToggle || id==BackpackButton || isAction(id) ? Pane::Bar :
            id==Radar || id==MapClose || id==MapView || id==Teleport ? Pane::Map :
            ui.settingsOpen() ? Pane::Settings : ui.page==Page::Paused ? Pane::Pause :
            ui.catalog() ? Pane::Bag : Pane::Bar;
        auto sample=aimAt(locate(id));
        input(sample);
        if (ui.hover!=id) throw std::runtime_error("VR pointer missed "+std::to_string(id));
        sample.throttle=.95; input(sample);
        sample.throttle=.05; input(sample);
    };
    auto mirrorFrame=[&](const char* path) {
        {
#include "stereo-gallery.inl"
        }
        fs::copy_file(folder/"left.png",folder/(std::string(path)+".png"),fs::copy_options::overwrite_existing);
    };
    // A real pair of eye buffers. Pose a relaxed left hand and a pointing
    // right hand, look down at the coat, then show a nearby observer's view.
    {
        const auto before=view;
        auto originalSpace=ui.space;
        auto savedRig=rig;
        auto bright=planet;
        bright.hour=wrapHour(10.5+atan2(view.body.foot.z,view.body.foot.x)/solarRad);
        bright.dayMinutes=0;
        renderer->environment(bright);
        ui.space.hidden=true;
        stereo.focused=true;
        // Forward controllers, thumbs up. Use the runtime grip conversion
        // before going on to the independently tracked finger examples.
        view.self.drawLight=0.;
        view.self.movement=0.;
        for (int i:{0,1}) {
            TrackedPose grip{{i?-.19:.19,-.14,-.59},{{1,0,0},{0,0,1},{0,-1,0}}};
            placeControllerHand(stereo.hands[i],grip,i!=0);
            stereo.hands[i].curl[0]=.12;
        }
        input({});
        mirrorFrame("vr-forward");
        rig=savedRig;
        stereo.hands={};
        const double angle=1.22;
        stereo.head.axes={{1,0,0},{0,cos(angle),-sin(angle)},{0,sin(angle),cos(angle)}};
        for (int i:{0,1}) {
            auto& h=stereo.hands[i];
            double side=i?-1.:1.;
            h.valid=true;
            const auto& eye=stereo.head.axes;
            h.wrist=eye.local({.26*side,i?-.42:-.34,i?-.30:-.38});
            Vec along=unit(Vec{.29*side,-.17,1.});
            Vec out=unit(cross(Vec{0,1.,i?.32:-.3},along));
            Vec normal=unit(out*.67+cross(along,out)*(.74*side));
            h.axes={eye.local(normal),eye.local(along),eye.local(cross(normal,along))};
            h.curl=i ? std::array<double,5>{.14,.05,.11,.18,.25} :
                       std::array<double,5>{.82,.03,.94,1.,1.};
            h.spread=i?.61:.04;
        }
        view.self.drawLight=0.;
        view.self.movement=0.;
        view.self.posture=0;
        view.self.restAmount=0.;
        input({});
        mirrorFrame("vr-hands");
        stereo.head.axes={{1,0,0},{0,0,-1},{0,1,0}};
        input({});
        mirrorFrame("vr-boots");
        stereo.head.axes={{1,0,0},{0,cos(angle),-sin(angle)},{0,sin(angle),cos(angle)}};
        stereo.head.offset.y=-.31;
        input({});
        mirrorFrame("vr-crouch");
        stereo.head.offset.y=0.;
        auto posed=rig.pose(view.body.axes,stereo);
        posed.head=rigAxes(view.body.axes,snapYaw+.44);
        presenting=ui.vrActive=false;
        view.cameraOffset=view.body.axes.forward(snapYaw)*2.41+view.body.axes.y*.09;
        view.yaw=snapYaw+3.14159265;
        view.pitch=-.31;
        view.self.tracking=posed;
        capture("vr-observer");
        view=before;
        renderer->environment(planet);
        presenting=ui.vrActive=true;
        ui.space=originalSpace;
        stereo={};
        rig=savedRig;
        input({});
    }
    VrInput right;
    right.turnY=-.95;
    input(right); input(right);
    if (ui.vrSlot!=1) throw std::runtime_error("VR hotbar debounce");
    right.turnY=0.; right.turnX=.92;
    input(right); input(right);
    if (fabs(remainder(snapYaw-oldYaw,6.28318530718)-2*turnStep)>.001)
        throw std::runtime_error("VR turn debounce");
    input({});
    VrInput action;
    action.jump=true; input(action);
    if (!jumpPressed) throw std::runtime_error("VR jump");
    jumpPressed=false;
    action={}; action.pack=true;
    input(action);
    if (!ui.catalog()) throw std::runtime_error("VR backpack");
    preparePanels();
    ui.space.target=Pane::Bag;
    const auto bag=ui.space[Pane::Bag];
    const auto bar=ui.space[Pane::Bar];
    stereo.head.offset={.28,.05,.10};
    input({});
    if ((bag.center-ui.space[Pane::Bag].center).length()>.0001) throw std::runtime_error("VR panel followed head");
    ui.space.target=Pane::Bag;
    auto grab=aimAt(MAKELPARAM(bag.x+bag.w/2,bag.y+bag.rail/2));
    grab.throttle=1.; input(grab);
    if (ui.space.drag!=Pane::Bag) throw std::runtime_error("VR grab");
    grab.aim.direction=unit(grab.aim.direction+Vec{.14,0,0});
    ui.vrPointer=false;
    input(grab);
    grab.throttle=0.; input(grab);
    if (ui.space.drag!=Pane::None || (ui.space[Pane::Bag].center-bag.center).length()<.1 ||
        (bar.center-ui.space[Pane::Bar].center).length()>.001) throw std::runtime_error("VR drag");
    stereo.head.offset={};
    trigger(BuildingTab);
    // Release on the same tile after moving more than the mouse drag threshold.
    ui.space.target=Pane::Bag;
    auto tile=locate(Item+1);
    auto select=aimAt(tile);
    select.throttle=.85; input(select);
    if (ui.drag!=1) throw std::runtime_error("VR block press");
    ui.space.target=Pane::Bag;
    auto drift=aimAt(MAKELPARAM(GET_X_LPARAM(tile)+18,GET_Y_LPARAM(tile)+21));
    drift.throttle=.90; input(drift);
    if (!ui.dragging() || ui.hover!=Item+1) throw std::runtime_error("VR tile drift");
    drift.throttle=.05; input(drift);
    if (!ui.tool || !ui.buildMode() || ui.material!=0 || !ui.firstPerson)
        throw std::runtime_error("VR inventory to build");
    mirrorFrame("vr-backpack");
    const Vec draggedBag=ui.space[Pane::Bag].center;
    trigger(MenuButton);
    preparePanels();
    if (!ui.settingsOpen() || !ui.space[Pane::Bar].open || !ui.space[Pane::Settings].open ||
        !ui.space[Pane::Bag].open || (ui.space[Pane::Bag].center-draggedBag).length()>.001 ||
        (ui.space[Pane::Bar].center-bar.center).length()>.001)
        throw std::runtime_error("VR settings hid or moved a panel");
    mirrorFrame("vr-workspace");
    trigger(GridToggle);
    if (!ui.gridSnap || !ui.settingsOpen() || !ui.tool) throw std::runtime_error("VR grid with settings");
    trigger(CancelSettings);
    if (ui.settingsOpen() || !ui.catalog() || !ui.tool) throw std::runtime_error("VR dismiss settings");
    trigger(GridToggle);
    if (ui.gridSnap || !ui.tool) throw std::runtime_error("VR grid off");
    report<<"PASS: controller tile drift, independent Settings and Build grid toggle"<<std::endl;
    input(action);
    action={}; action.build=true;
    input(action);
    if (ui.buildMode() || !ui.space.hidden) throw std::runtime_error("VR building toggle off");
    input(action);
    if (ui.buildMode() || ui.space.hidden) throw std::runtime_error("VR bar play");
    const bool wasAllowed=ui.canFly;
    ui.canFly=true;
    mirrorFrame("vr-bar");
    if (ui.quickAction(2)!=UiState::Quick::Fly) throw std::runtime_error("VR fly slot");
    ui.canFly=wasAllowed;
    trigger(BackpackButton);
    preparePanels();
    const Vec reopenedBag=ui.space[Pane::Bag].center;
    int mapSlot=0;
    while (mapSlot<ui.actionCount && ui.quickAction(mapSlot)!=UiState::Quick::Map) ++mapSlot;
    if (mapSlot>=ui.actionCount) throw std::runtime_error("VR map action");
    trigger(ActionSlot+mapSlot);
    preparePanels();
    const auto mapCenter=ui.space[Pane::Map].center;
    if (ui.page!=Page::Play || !ui.floatingMap || !ui.space[Pane::Map].open || !ui.catalog())
        throw std::runtime_error("VR bar map");
    trigger(MenuButton);
    preparePanels();
    const auto settingsCenter=ui.space[Pane::Settings].center;
    if (!ui.settingsOpen() || !ui.space[Pane::Bar].open || !ui.space[Pane::Settings].open ||
        !ui.space[Pane::Bag].open || !ui.space[Pane::Map].open ||
        (ui.space[Pane::Bag].center-reopenedBag).length()>.001 ||
        (ui.space[Pane::Map].center-mapCenter).length()>.001)
        throw std::runtime_error("VR concurrent panels");
    waitFor([&] {
        auto& map=renderer->ui.pendingMap;
        return !map.valid() || map.wait_for(std::chrono::seconds(0))==std::future_status::ready;
    },15.);
    const double priorClock=view.seconds;
    if (planet.dayMinutes>0) view.seconds=fmod(24.+9.35-planet.hour,24.)*planet.dayMinutes/.4;
    mirrorFrame("vr-panels");
    view.seconds=priorClock;
    if (renderer->ui.atlas.pixels.empty()) throw std::runtime_error("VR map still loading");
    ui.space.target=Pane::Map;
    const auto& mapPane=ui.space[Pane::Map];
    const auto mapPoint=MAKELPARAM(mapPane.x+mapPane.w/2,mapPane.y+mapPane.h/2);
    auto mapRay=aimAt(mapPoint);
    const auto beforeZoom=ui.mapZoom;
    mapRay.turnY=beforeZoom>128. ? -.93 : .93;
    input(mapRay);
    if (ui.hover!=MapView || ui.mapZoom==beforeZoom) throw std::runtime_error("VR map zoom");
    mapRay.turnY=0.;
    mapRay.throttle=.96;
    input(mapRay);
    const auto beforePan=ui.mapX;
    auto dragMap=aimAt(MAKELPARAM(GET_X_LPARAM(mapPoint)+52,GET_Y_LPARAM(mapPoint)));
    dragMap.throttle=.96;
    input(dragMap);
    dragMap.throttle=0.;
    input(dragMap);
    if (ui.mapX==beforePan || ui.panning || ui.targetMap) throw std::runtime_error("VR map pan");
    const bool radarBefore=ui.radar;
    trigger(Radar);
    if (ui.radar==radarBefore) throw std::runtime_error("VR map radar");
    trigger(Radar);
    trigger(MapClose);
    if (ui.mapOpen() || !ui.settingsOpen() || !ui.catalog()) throw std::runtime_error("VR close just map");
    trigger(ActionSlot+mapSlot);
    preparePanels();
    if (!ui.mapOpen() || (ui.space[Pane::Settings].center-settingsCenter).length()>.001)
        throw std::runtime_error("VR map moved settings");
    trigger(CancelSettings);
    if (!ui.mapOpen() || ui.settingsOpen() || !ui.catalog()) throw std::runtime_error("VR close just settings");
    report<<"PASS: Map, Settings, bag and bar coexist in either opening order"<<std::endl;
    VrInput back; back.map=true; input(back);
    if (ui.mapOpen() || !ui.catalog()) throw std::runtime_error("VR map toggle");
    trigger(BackpackButton);
    input(action);
    if (!ui.buildMode() || ui.menu() || !ui.tool) throw std::runtime_error("VR build");
    trigger(Control+1);
    if (ui.mode!=1) throw std::runtime_error("VR tool selection");
    input(back);
    if (!ui.floatingMap || !ui.buildMode() || ui.mode!=1) throw std::runtime_error("VR build map");
    input(back);
    if (ui.mapOpen() || !ui.buildMode() || ui.mode!=1) throw std::runtime_error("VR map lost tool");
    input(action);
    action={}; action.exit=true; input(action);
    if (ui.page!=Page::Paused) throw std::runtime_error("VR pause");
    trigger(OpenSettings);
    trigger(GraphicsTab);
    trigger(TreeVisibilityBar);
    if (ui.draftGroundDensity!=250 || ui.draftTreeVisibility>=250 || ui.graphicsSlider!=None)
        throw std::runtime_error("VR tree visibility slider");
    trigger(Defaults);
    trigger(AudioTab);
    trigger(MicSelect);
    if (!ui.audioPage || ui.dropdown!=0 || sound.capturing()) throw std::runtime_error("VR microphone dropdown");
    trigger(AudioRow);
    int compatible=0;
    for (size_t device=1;device<ui.devices[0].size();++device)
        compatible+=int(Sound::supportsMicrophone(ui.devices[0][device]));
    report<<"Input format supported by "<<compatible<<" of "<<ui.devices[0].size()-1
          <<" microphone endpoints (format query only)"<<std::endl;
    if (sound.capturing() || !sound.selectOutput("Default") ||
        sound.selectOutput("Skybox invalid endpoint for test") || !sound.ready())
        throw std::runtime_error("VR device selection");
    trigger(SpeakerSelect);
    mirrorFrame("vr-audio");
    if (ui.dropdown!=1 || ui.devices[1].empty()) throw std::runtime_error("VR speakers dropdown");
    trigger(AudioRow);
    trigger(AudioTab);
    trigger(Name);
    if (!ui.vrTyping) throw std::runtime_error("VR typing");
    trigger(VrKey+10); trigger(VrCaps); trigger(VrKey+11);
    if (ui.draft!="qW") throw std::runtime_error("VR keys");
    mirrorFrame("vr-typing");
    trigger(VrErase); trigger(VrDone);
    if (ui.draft!="q" || ui.vrTyping) throw std::runtime_error("VR field edit");
    ui.draft=ui.player;
    trigger(ToggleVR);
    if (!ui.draftVR || pendingVR) throw std::runtime_error("VR toggle");
    trigger(VrTab);
    if (!ui.vrPage) throw std::runtime_error("VR controls page");
    mirrorFrame("vr-controls");
    trigger(VrHand); trigger(VrTurn);
    if (!ui.draftControls.leftHanded || ui.draftControls.turnDegrees!=45)
        throw std::runtime_error("VR options");
    trigger(CancelSettings);
    if (ui.player!="Mesa-7" || pendingVR || preferVR || vrOptions.leftHanded)
        throw std::runtime_error("VR cancel");
    if (ui.page!=Page::Play || ui.settingsOpen()) throw std::runtime_error("VR resume");
    action={}; action.modifier=action.build=true;
    input(action);
    if (!ui.chatting || !ui.vrTyping) throw std::runtime_error("VR chat");
    trigger(VrKey+10);
    if (ui.chatInput!=L"q") throw std::runtime_error("VR chat input");
    action={}; action.exit=true; input(action);
    if (ui.chatting || ui.vrTyping || ui.page!=Page::Play) throw std::runtime_error("VR chat cancel");
    releaseVR();
    ui.space={};
    ui.attached=false;
    ui.variantItem=0;
    presenting=ui.vrActive=false;
    if (!fs::exists(home()/"openxr_loader.dll")) {
        panel(Page::Paused); button(OpenSettings);
        button(ToggleVR); button(ApplySettings);
        if (!pendingVR) throw std::runtime_error("VR switch not deferred");
        handleVR();
        if (presenting || !net || ui.page!=Page::Settings || ui.vrIssue.empty() || ui.draftVR)
            throw std::runtime_error("VR fallback on missing loader");
        ui.vrIssue.clear();
        button(CancelSettings); play();
    }
    zoomSteps=oldZoom; view.yaw=oldYaw; view.pitch=oldPitch;
    view.cameraOffset=oldOffset;
    zoom=oldZoomDistance; orbit=oldOrbit;
    syncCursor();
    report<<"PASS: controller pointing, typing, stepping, snap turns, play, building, settings and map"<<std::endl;
}
