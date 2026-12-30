// Included in Game. Change the compositor only between complete frames.
// The network connection, streamed world and edit history stay in place.
bool vrDispatch=false, vrDown=false, vrGrip=false, vrArmed=false, vrShift=false;
WorldPanel capturePlane{};
Pane capturedPane=Pane::None;
double vrScrollAt=0.,deleteSince=0.;
int vrScroll=0;
std::optional<double> recenteredYaw;
BuildPick deleteTarget{};
std::optional<Hit> vrContact;
TrackedPose dashboard;
#include "vr_carry.inl"

void releaseVR() {
    releaseProp();
    secondaryGrip=false;
    vrContact.reset();
    if (vrDown || vrShift) drop();
    capturedPane=ui.space.drag=ui.space.target=Pane::None;
    ui.space.canGrab=false;
    if (vrShift) {
        keys[VK_SHIFT]=false;
        editShift(false);
    }
    vrClickSent=vrDown=vrGrip=vrArmed=vrShift=turnHeld=false;
    ui.vrPointer=ui.vrPressed=false;
    vrScroll=0;
    deleteTarget={};
    ui.vrDelete=0;
    vr={};
}
void stopVR() {
    recenteredYaw.reset();
    ui.vrTyping=false;
    releaseVR();
    ui.space={};
    ui.floatingMap=false;
    if (ui.floatingSettings) {
        ui.floatingSettings=false;
        ui.page=Page::Settings;
    }
    if (!headset) return;
    glFlush();
    headset.reset();
    stereo={};
    rig={};
    presenting=ui.vrActive=false;
    gl::swapInterval(1);
    zoomSteps=ui.buildMode() ? std::max(1,desktopZoom) : desktopZoom;
    view.pitch=desktopPitch;
    orbit=0.;
    if (ui.inWorld) updateCamera(1.);
    syncCursor();
}
void vrFailure(const std::string& reason) {
    stopVR();
    // A temporarily unavailable headset should not erase the saved startup mode.
    std::ofstream(home()/"client.log",std::ios::app) << reason << '\n';
    ui.draftVR=false;
    ui.vrIssue=reason.find("loader")!=std::string::npos ? "OpenXR loader missing. Check the installation." :
        "Check your headset and OpenXR runtime, then retry.";
    if (ui.page==Page::Settings) {
        ui.graphicsPage=ui.keyPage=ui.vrPage=ui.controllerPage=false;
    } else reportFailure("VR unavailable. "+ui.vrIssue);
}
bool startVR() {
    if (headset) return true;
    try {
        auto candidate=std::make_unique<Headset>();
        candidate->open(win.dc,win.context);
        headset=std::move(candidate);
    } catch (const std::exception& e) {
        vrFailure(e.what());
        return false;
    }
    desktopZoom=zoomSteps;
    desktopPitch=view.pitch;
    clearInput();
    zoomSteps=0;
    zoom=orbit=0.;
    view.cameraOffset={};
    lastMount=boatId;
    snapYaw=boatId ? 0. : view.yaw;
    ui.vrIssue.clear();
    ui.vrActive=true;
    gl::swapInterval(0);
    syncCursor();
    return true;
}
void handleVR() {
    if (pendingVR) {
        pendingVR=false;
        if (ui.settingsOpen()) {
            if (!ui.draftVR) stopVR();
            else if (!startVR()) return;
            settings(true);
        }
    }
    if (!headset) return;
    try {
        presenting=headset->begin(stereo,vr);
        if (presenting && recenteredYaw) {
            for (auto& p:ui.space.panels) p.open=false;
            snapYaw=*recenteredYaw;
            rig={};
            recenteredYaw.reset();
        }
        if (headset->closing()) {
            stopVR();
        }
    } catch (const std::exception& e) {
        vrFailure(e.what());
    }
}
void resetHead() {
    if (!headset) return;
    // Keep travel direction when standing and align forward with a vehicle.
    // The runtime applies the new origin on the next valid frame. Keep
    // the current frame in its old coordinates to avoid a one-frame jump.
    recenteredYaw=boatId ? 0. : snapYaw;
    headset->recenter();
    ui.space.drag=capturedPane=Pane::None;
    ui.vrPointer=false;
}
Frame vrAxes() const {
    return compose(rigAxes(view.body.axes,snapYaw),stereo.head.axes);
}
void projectHandles(EditTool& edit) {
    if (!presenting) return edit.project(win.w,win.h,camera(),view.yaw,view.pitch,nullptr,viewScale*view.lens);
    auto& p=ui.space[Pane::Handles];
    Vec pivot=edit.preview.center;
    if (edit.source.id && (pivot-edit.pickedPoint).length2()>25.)
        pivot=edit.preview.closestPoint(edit.pickedPoint);
    if (!p.open) {
        const Vec ray=camera().eye()-pivot;
        const Vec normal=unit(ray), side=cross(view.body.axes.y,normal);
        Vec right=side.length2()<.0001 ? vrAxes().x : unit(side);
        p.axes={right,unit(cross(normal,right)),normal};
        p.pixel=std::max(.35,ray.length())*2*panelTangent/win.w;
        p.open=true;
    }
    p.center=pivot;
    p.w=p.h=int(ceil(310*headsetScale(win.w,win.h)));
    p.x=(win.w-p.w)/2; p.y=(win.h-p.h)/2;
    const Vec eye=p.center+p.axes.z*(win.w*p.pixel/(2*panelTangent));
    edit.project(win.w,win.h,camera(),view.yaw,view.pitch,&p.axes,panelTangent,&eye);
}
void preparePanels(const View* rendered=nullptr) {
    auto& space=ui.space;
    if (!presenting) { space.active=false; return; }
    auto& bar=space[Pane::Bar];
    const bool opening=!bar.open;
    const Vec eye=camera().eye();
    const Frame& axes=view.body.axes;
    layoutVR(ui,win.w,win.h,eye,vrAxes(),axes.y);
    if (!boatId || !bar.open) return;
    // Keep the vehicle controls in reach as the vehicle travels and turns.
    // A head turn or physical lean must not move the controls. Other panels
    // still have their usual world anchors.
    if (opening) {
        const Vec z=unit({0.,.26,.76});
        dashboard={{0.,-.26,-.76},{{1.,0.,0.},cross(z,{1.,0.,0.}),z}};
    }
    const Vec anchor=rendered ? rendered->eye() : eye-rigAxes(axes,snapYaw).world(stereo.head.offset);
    const auto pose=onPlanet(dashboard,anchor,axes);
    // The render frame can be between physics ticks. Carry the pointer on
    // the same interpolated plane as the buttons it hit.
    if (!opening && ui.vrPointer && space.target==Pane::Bar)
        space.cursor=pose.offset+pose.axes.world(bar.axes.local(space.cursor-bar.center));
    bar.pixel*=.70;
    bar.center=pose.offset;
    bar.axes=pose.axes;
}
void pointVR(double dt) {
    vrContact.reset();
    auto& space=ui.space;
    preparePanels();
    space.target=Pane::None;
    space.canGrab=false;
    if (!vr.aim.tracked || vr.aim.direction.length2()<.01) {
        if (vrClickSent) { drop(); vrClickSent=false; }
        space.drag=capturedPane=Pane::None;
        ui.hover=None;
        ui.vrPointer=false;
        return;
    }
    Vec eye=camera().eye();
    const auto axes=vrAxes();
    space.source=eye+axes.world(vr.aim.origin);
    Vec dir=unit(axes.world(vr.aim.direction));
    const double tau=.019*vrOptions.smoothing;
    if (ui.vrPointer && tau && dot(dir,space.direction)>.95)
        dir=unit(dir+(space.direction-dir)*exp(-dt/tau));
    space.direction=dir;
    ui.vrPointer=true;
    if (space.drag!=Pane::None) {
        space.pull(eye,view.body.axes.y);
        if (boatId && space.drag==Pane::Bar) {
            const auto& bar=space[Pane::Bar];
            const auto& base=view.body.axes;
            const Vec anchor=eye-rigAxes(base,snapYaw).world(stereo.head.offset);
            dashboard={base.local(bar.center-anchor),
                       {base.local(bar.axes.x),base.local(bar.axes.y),base.local(bar.axes.z)}};
        }
        return;
    }
    if (ui.page==Page::Edit && ui.edit.handle<0) projectHandles(ui.edit);
    double dist=201.,mx=-500,my=-500;
    if (capturedPane!=Pane::None && vrDown) {
        dist=capturePlane.distance(space.source,dir,mx,my,true);
        if (dist<=0.) return;
        space.target=capturedPane;
    } else {
        for (int i=1;i<paneCount;++i) {
            const Pane pane=Pane(i);
            if (ui.vrTyping && pane!=Pane::Keyboard) continue;
            double x=0,y=0;
            double d=space[pane].distance(space.source,dir,x,y);
            if (!(d>0 && d<dist)) continue;
            if (pane==Pane::Handles) {
                double s=headsetScale(win.w,win.h);
                if (ui.edit.hit(x/s,y/s,ui.mode)<0) continue;
            }
            dist=d; mx=x; my=y; space.target=pane;
        }
    }
    if (space.target==Pane::None) {
        dist=4.;
        if (ui.scene() && !boatId) {
            if (ui.page==Page::Build && ui.tool && ui.drag<0) vrContact=pointerContact(true);
            const Hit hit=vrContact ? *vrContact :
                pickSurface(planet,blocks,space.source,dir,ui.buildMode()?editReach:12.);
            if (hit.valid) dist=(hit.point-space.source).length();
        }
    }
    space.cursor=space.source+dir*dist;
    pointer(int(round(mx)),int(round(my)));
    if (space.target!=Pane::None && capturedPane==Pane::None) {
        const auto& p=space[space.target];
        const bool blank=ui.hover==None || ui.hover==PanelBody || ui.hover==PlayerBody ||
                         ui.hover==DockBody || ui.hover==MenuBody;
        // Only the visible capsule catches the ray above a panel. Keep
        // grabbing the title area and empty top edge of a strip as well.
        const bool strip=ui.hover==BarBody || ui.hover==UtilityBody || ui.hover==PaletteBody;
        space.canGrab=p.onRail(mx,my) || ((blank || strip) && my<p.y+p.rail+p.title);
        if (ui.hover==None || space.canGrab) ui.hover=DockBody;
    }
}
void vrEvent(UINT event,WPARAM wp=0) {
    // Reuse the same UI action handlers and validated build commands.
    // This dispatch is internal. Never move or capture the OS cursor.
    vrDispatch=true;
    dispatch(event,wp,MAKELPARAM(ui.mx,ui.my));
    vrDispatch=false;
}
void vrWheel(int direction) {
    if (ui.mapTarget() || (ui.space.target==Pane::Settings && (ui.audioPage || ui.graphicsPage)) || overDock(ui,win.w,win.h,ui.mx,ui.my) ||
        (ui.buildMode() && vr.modifier && (ui.tool || ui.sculpting()))) {
        vrEvent(WM_MOUSEWHEEL,MAKEWPARAM(0,direction*WHEEL_DELTA));
    } else if (ui.buildMode()) {
        const int count=ui.buildSlots()+int(ui.attached);
        int current=ui.tool ? ui.buildSlots() :
                    ui.sculpting() ? UiState::toolCount+ui.terrainTool : ui.mode;
        int next=(current+count-direction)%count;
        button(next==ui.buildSlots()? AttachedItem : UiState::buildButton(next));
    } else if (ui.page==Page::Play) {
        const int count=ui.barSlots();
        ui.vrSlot=(ui.vrSlot+count-direction)%count;
    }
}
void vrClicks(bool pointed) {
    const bool trigger=vr.throttle>(vrDown ? .26 : .63);
    bool pressed=trigger && !vrDown, released=!trigger && vrDown;
    vrDown=trigger;
    ui.vrPressed=trigger;
    if (released) capturedPane=Pane::None;
    if (ui.space.drag!=Pane::None) {
        if (!trigger) ui.space.drag=Pane::None;
        return;
    }
    if (released && vrClickSent) {
        vrClickSent=false;
        if (pointed) vrEvent(WM_LBUTTONUP);
        else drop();
    }
    if (!pressed || !pointed) return;
    if (ui.space.canGrab) {
        ui.space.beginDrag(ui.mx,ui.my);
        return;
    }
    if (ui.vrTyping) {
        const int id=ui.hover;
        const bool address=ui.page==Page::Welcome && ui.editing;
        if (address && (id==VrCaps || id==VrSpace))
            ui.selectAll=id==VrCaps;
        else if (id>=VrKey && id<VrCaps)
            character((!address && ui.vrCaps ? vrShiftKeys : vrKeys)[id-VrKey]);
        else if (id==VrCaps) ui.vrCaps=!ui.vrCaps;
        else if (id==VrSpace) character(' ');
        else if (id==VrErase) keyDown(VK_BACK);
        else if (id==VrClear) {
            if (ui.chatting) { ui.chatInput.clear(); ++ui.chatRevision; }
            else keyDown(VK_DELETE);
        } else if (id==VrDone) {
            ui.vrTyping=false;
            if (ui.page==Page::Welcome) ui.editing=ui.naming=ui.selectAll=false;
            if (ui.chatting || (ui.page==Page::Edit && ui.edit.dimension>=0)) keyDown(VK_RETURN);
        }
        return;
    }
    if (ui.space.target==Pane::None) {
        if (boatId) return; // Seated triggers are for UI only.
        if (ui.buildMode() && buildPointerFree()) {
            button(None);
            vrClickSent=true;
        } else if (ui.page==Page::Play && !ui.chatting) {
            if (const auto id=objectAtPointer(0,&pressedSeat)) objectAtPointer(id);
        }
    } else {
        const int id=ui.hover;
        if (ui.page==Page::Paused && ui.space.target!=Pane::Pause) play();
        vrClickSent=true;
        vrEvent(WM_LBUTTONDOWN);
        if (ui.edit.handle>=0 || ui.world.sliding || ui.graphicsSlider!=None || ui.panning || scrolling) {
            capturedPane=ui.space.target;
            capturePlane=ui.space[capturedPane];
        }
        if ((id==Name || id==Address || id==SeedInput || id==WorldNameInput ||
            (ui.page==Page::Edit && ui.edit.dimension>=0))) {
            ui.vrTyping=true;
            ui.vrCaps=vrClickSent=false;
        }
    }
}
bool vrClickSent=false;
void trackHead(double dt) {
    if (!presenting) {
        if (vrArmed || vrDown || vrShift) releaseVR();
        vr={};
        return;
    }
    if (vrOptions.leftHanded) vr.mirrorHands();
    if (boatId!=lastMount) {
        lastMount=boatId;
        vrDown=vrClickSent=false;
        ui.space.drag=capturedPane=Pane::None;
        ui.space[Pane::Bar].open=false;
        snapYaw=0.;
        ui.vrSlot=0;
        vrArmed=false;
    }
    // An inactive OpenXR action also reads as zero. Require a real release
    // with the pointer tracked before a trigger can press Continue.
    const bool lobbyUnavailable=(ui.page==Page::Welcome || ui.welcomeControls) &&
        (!vr.aim.tracked || vr.aim.direction.length2()<.01 || !vr.throttleActive);
    if (!vr.focused || lobbyUnavailable) {
        if (ui.micLive) {
            sound.microphone({},false);
            ui.micLive=false;
        }
        releaseVR();
        vrClickSent=false;
    } else if (!vrArmed) {
        // Opening the overlay, exiting a car or returning from the system
        // menu must not click, delete or accelerate with held controls.
        vrArmed=vr.throttle<.26 && vr.brake<.26 && !vr.grip && !vr.modifier &&
                (!boatId || (vr.moveX==0. && vr.moveY==0.));
        vr={};
    }
    if (vr.recenter) resetHead();
    const bool free=ui.inWorld && !ui.welcomeControls && (!boatId || ui.scene()) && !ui.chatting && !ui.help && !ui.worldInput() && !ui.vrTyping;
    if (fabs(vr.turnX)<.35) turnHeld=false;
    if (free && !turnHeld && fabs(vr.turnX)>.72 && fabs(vr.turnX)>fabs(vr.turnY)) {
        snapYaw=remainder(snapYaw+copysign(turnStep*vrOptions.turnDegrees/15.,vr.turnX),6.28318530718);
        turnHeld=true;
    }
    stereo.turn=snapYaw;
    rig.advance(stereo,dt,!boatId && walking>.12);
    if (ui.scene() || ui.page==Page::Paused || ui.page==Page::Settings) {
        zoomSteps=0;
        zoom=orbit=0.;
        view.cameraOffset={};
        view.yaw=remainder(snapYaw+headYaw(stereo.head.axes),6.28318530718);
        view.pitch=std::clamp(headPitch(stereo.head.axes),-1.56,1.56);
        syncCursor();
    }
    if (!vr.focused) return;
    pointVR(dt);
    const bool inside=ui.vrPointer;
    if (ui.welcomeControls) {
        vrClicks(inside && ui.space.target==Pane::Help);
        vrGrip=vr.grip;
        vr={};
        return;
    }
    if (ui.vrTyping) {
        releaseProp();
        if (vr.exit) {
            ui.vrTyping=false;
            if (ui.chatting || (ui.page==Page::Edit && ui.edit.dimension>=0)) keyDown(VK_ESCAPE);
        } else vrClicks(inside);
        vrGrip=vr.grip;
        vr={};
        return;
    }
    const bool grabbing=carryProp(free && (!vrDown || carried.id) && !ui.help,
        vr.grip && !vrGrip,vr.modifier && !secondaryGrip);
    secondaryGrip=vr.modifier;
    if (grabbing) {
        vrGrip=vr.grip;
        vr.modifier=false;
        return;
    }
    const bool undoPressed=ui.buildMode() && vr.modifier && vr.grip && (!vrGrip || !vrShift);
    bool shift=ui.buildMode() && vr.modifier;
    if (shift!=vrShift) {
        keys[VK_SHIFT]=vrShift=shift;
        editShift(shift);
    }
    if (vr.exit) {
        if (boatId && free && !vr.modifier) button(ActionSlot+ui.vehicleActions()-1);
        else if (ui.floatingMap && (!ui.floatingSettings || ui.mapTarget())) closeMap();
        else if (ui.page!=Page::Welcome && ui.page!=Page::Connecting) keyDown(VK_ESCAPE);
    } else if (vr.map && ui.mapOpen() && !vr.modifier) closeMap();
    else if (ui.scene() && !ui.chatting && !ui.help) {
        if (vr.pack && !boatId) togglePanel(vr.modifier);
        else if (vr.build && vr.modifier && ui.page==Page::Play) {
            keyDown(VK_RETURN);
            ui.vrTyping=ui.chatting;
            ui.vrCaps=false;
        }
        else if (vr.build) {
            if (boatId) ui.space.hidden=!ui.space.hidden;
            else if (ui.buildMode()) { setBuilding(false); ui.space.hidden=true; }
            else if (ui.space.hidden) ui.space.hidden=false;
            else setBuilding(true);
            ui.space[Pane::Bar].open=false;
        }
        else if (vr.map && vr.modifier && ui.canFly && !boatId) net->sendLine("FLY");
        else if (vr.map) panel(Page::Map);
        else if (!boatId && free && vr.jump) jumpPressed=true;
    }
    int scroll=fabs(vr.turnY)>.64 && fabs(vr.turnY)>fabs(vr.turnX) ? (vr.turnY>0 ? 1 : -1) : 0;
    if (!vrDown && scroll && !ui.vrTyping && (scroll!=vrScroll || now()>=vrScrollAt)) {
        vrWheel(scroll);
        vrScrollAt=now()+(scroll==vrScroll ? .15 : .39);
    }
    vrScroll=scroll;
    if (ui.vrSlot>=ui.barSlots()) ui.vrSlot=0;
    ui.vrDelete=0;
    if (undoPressed && !vrDown && vr.throttle<.26) {
        deleteTarget={};
        undoBuild();
    } else if (vr.grip && !vrGrip && !vrDown && (!boatId || vr.throttle<.26) && !ui.vrTyping) {
        if (inside && boatId && ui.space.target!=Pane::None) {
            if (ui.space.target==Pane::Bar && (isAction(ui.hover) || ui.hover==MicToggle))
                button(ui.hover);
        } else if (ui.menu() && inside && !ui.inVehicle && ui.space.target!=Pane::None) {
            if (isAction(ui.hover) || isHand(ui.hover) || isGarment(ui.hover) || ui.hover==Accessory)
                vrEvent(WM_RBUTTONDOWN);
        } else if (ui.buildMode() && inside && !vr.modifier) { deleteTarget=pickBuild(true); deleteSince=now(); }
        else if (ui.page==Page::Play && free && (boatId || ui.shortcuts[ui.vrSlot] || ui.quickAction(ui.vrSlot)!=UiState::Quick::Empty))
            button(ActionSlot+ui.vrSlot);
    }
    vrGrip=vr.grip;
    if (deleteTarget) {
        if (!ui.buildMode() || ui.space.target!=Pane::None || !vrGrip || !inside || vr.modifier || vr.throttle>.26 ||
            !deleteTarget.same(pickBuild(true))) deleteTarget={};
        else if (now()-deleteSince>=.55) { removePick(deleteTarget); deleteTarget={}; }
        else ui.vrDelete=float((now()-deleteSince)/.55);
    }
    vrClicks(inside);
    if (!free && boatId && ui.page==Page::Play && !ui.chatting && !ui.menu()) {
        releaseVR();
        return;
    }
    if (!free || ui.chatting || ui.help || ui.vrTyping || (boatId && !ui.scene())) {
        vr.moveX=vr.moveY=vr.throttle=vr.brake=0.;
        vr.up=vr.modifier=false;
    }
    // Exit is handled as a single contextual button above.
    vr.exit=false;
}
