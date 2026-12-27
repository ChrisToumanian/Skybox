// Revisit the piece placed on the multiplayer server. Use a tilted
// head frame and an offset hand to catch desktop-only projections.
{
    auto saved=std::make_unique<UiState>(ui);
    const int oldSteps=zoomSteps;
    const double zoomBeforeXR=zoom,oldOrbit=orbit,oldYaw=view.yaw,oldPitch=view.pitch;
    const auto offset=view.cameraOffset;
    ui.backpackOpen=ui.playerOpen=false;
    ui.vrActive=presenting=vrArmed=true;
    ui.tool=false;
    ui.mode=1;
    snapYaw=view.yaw;
    stereo={};
    const Vec f=Frame{}.forward(0.,view.pitch);
    stereo.head.axes={{1,0,0},cross({1,0,0},f),f*-1.};
    const double roll=.10;
    stereo.head.axes=compose(stereo.head.axes,Frame{{cos(roll),sin(roll),0},{-sin(roll),cos(roll),0},{0,0,1}});
    const auto cy=win.h*.5,cx=win.w*.5;
    const Vec buildTarget=blocks.back().center;
    auto sample=[&](double x,double y,bool trigger=false,bool grip=false,bool modifier=false) {
        vr={};
        vr.focused=true;
        vr.grip=grip;
        vr.modifier=modifier;
        vr.throttle=trigger ? 1. : 0.;
        Vec hand{.25,-.32,-.43};
        Vec target=vrAxes().local(buildTarget-view.body.eye());
        if (ui.page==Page::Edit) {
            const auto& plane=capturedPane==Pane::Handles ? capturePlane : ui.space[Pane::Handles];
            target=vrAxes().local(plane.point(x,y)-view.body.eye());
        }
        vr.aim={hand,unit(target-hand),true};
        ui.vrPointer=false;
        trackHead(.016);
    };
    sample(cx,cy);
    updateHandCursor();
    if (!ui.firstPerson || !pickBuild(false) || ui.crosshairAction!=CursorGlyph::Edit)
        throw std::runtime_error("VR build aim or edit icon");
    sample(cx,cy,false,true);
    updateHandCursor();
    if (!deleteTarget || ui.crosshairAction!=CursorGlyph::Trash) throw std::runtime_error("VR hold to remove or trash icon");
    sample(cx,cy);
    updateHandCursor();
    if (deleteTarget || ui.crosshairAction!=CursorGlyph::Edit) throw std::runtime_error("VR release did not cancel deletion");
    // Exercise the full replicated delete and undo, including starting
    // the two-grip chord with the pointer hand held over the exposed floor.
    const auto removedId=blocks.back().id;
    sample(cx,cy,false,true);
    Sleep(570);
    sample(cx,cy,false,true);
    waitFor([&]{return !blockRows.count(removedId);});
    sample(cx,cy);
    sample(cx,cy,false,true);
    sample(cx,cy,false,true,true);
    sample(cx,cy);
    waitFor([&]{return blockRows.count(removedId)!=0;});
    report<<"PASS: VR hold deleted placed object, two grips restored its original ID"<<std::endl;
    sample(cx,cy,true); sample(cx,cy);
    if (ui.page!=Page::Edit || ui.edit.source.id!=blocks.back().id)
        throw std::runtime_error("VR edit selection");
    const auto handleCenter=ui.edit.center*ui.edit.scale;
    auto along=ui.edit.directions[0]*ui.edit.scale;
    auto a=handleCenter+along*96,b=handleCenter+along*135;
    sample(a.x,a.y,true);
    if (ui.edit.handle!=0) throw std::runtime_error("VR handle hit");
    sample(b.x,b.y,true); sample(b.x,b.y);
    if (ui.edit.handle>=0 || ui.edit.offset.length()<.01) throw std::runtime_error("VR axis drag");
    sample(b.x,b.y,false,false,true); sample(b.x,b.y,false,true,true);
    sample(b.x,b.y);
    if (ui.edit.offset.length()>.00001) throw std::runtime_error("VR gesture undo");
    auto chooseTool=[&](int mode) {
        ui.space.target=Pane::Bar;
        LPARAM pos=locate(Control+mode);
        const auto& bar=ui.space[Pane::Bar];
        Vec target=vrAxes().local(bar.point(GET_X_LPARAM(pos),GET_Y_LPARAM(pos))-camera().eye());
        Vec hand{.23,-.36,-.32};
        for (double press:{0.,1.,0.}) {
            vr={}; vr.focused=true; vr.aim={hand,unit(target-hand),true}; vr.throttle=press;
            ui.vrPointer=false;
            trackHead(.016);
        }
        if (ui.mode!=mode || ui.page!=Page::Edit) throw std::runtime_error("VR tool change "+std::to_string(mode));
    };
    auto undoGesture=[&]() {
        sample(cx,cy,false,false,true); sample(cx,cy,false,true,true); sample(cx,cy);
    };
    chooseTool(EditTool::stretchMode);
    auto face=ui.edit.faceDirection(0)*ui.edit.scale;
    a=handleCenter+face*96; b=handleCenter+face*146;
    auto before=ui.edit.preview.stretch;
    sample(a.x,a.y,true);
    sample(b.x,b.y,true); sample(b.x,b.y);
    const Vec change=ui.edit.preview.stretch-before;
    if (change.x<.01 || fabs(change.y)+fabs(change.z)>.0001) throw std::runtime_error("VR anchored stretch");
    undoGesture();
    sample(a.x,a.y,true,false,true); sample(b.x,b.y,true,false,true); sample(b.x,b.y,false,false,true);
    const Vec scaled=ui.edit.preview.stretch;
    if (scaled.x<=before.x || fabs(scaled.x/before.x-scaled.y/before.y)>.001 ||
        fabs(scaled.z/before.z-scaled.x/before.x)>.001) throw std::runtime_error("VR uniform sizing");
    undoGesture();
    chooseTool(2);
    for (int ring:{0,1}) {
        const auto& ellipse=ui.edit.rings[ring];
        a=handleCenter+ellipse.at(.13)*ui.edit.scale;
        b=handleCenter+ellipse.at(.83)*ui.edit.scale;
        sample(a.x,a.y,true);
        sample(b.x,b.y,true); sample(b.x,b.y);
        if (fabs(ring ? ui.edit.tilt : ui.edit.rotation)<.3) throw std::runtime_error("VR rotate "+std::to_string(ring));
        undoGesture();
    }
    chooseTool(1);
    sample(handleCenter.x+along.x*96,handleCenter.y+along.y*96);
    report<<"PASS: trigger tool changes, one-face and uniform stretch, yaw, tilt, undo"<<std::endl;
    {
#include "stereo-gallery.inl"
    }
    if (hitButton(win.w,win.h,ui.mx,ui.my,ui)!=Axis ||
        (ui.edit.center*ui.edit.scale-handleCenter).length()>1.)
        throw std::runtime_error("Stereo editor projection moved during render");
    presenting=false;
    releaseVR();
    endPreview();
    ui=*saved;
    zoomSteps=oldSteps; zoom=zoomBeforeXR; orbit=oldOrbit; view.yaw=oldYaw; view.pitch=oldPitch;
    view.cameraOffset=offset;
    syncCursor();
    report<<"PASS: tracked controller target, delete cancellation, axis drag, undo and stereo editor"<<std::endl;
}
