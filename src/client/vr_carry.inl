// A grab is a local preview followed by one normal, undoable edit. Never
// transmit a stream of edits while the controller is in motion.
Block carried{};
Vec handOffset{};
bool carriedByLeft=false,secondaryGrip=false;
void releaseProp(bool commit=false) {
    if (!carried.id) return;
    const auto original=carried;
    carried={};
    if (renderer->editing.id!=original.id) return;
    const auto preview=renderer->editing;
    const auto delta=original.axes.local(preview.center-original.center);
    if (commit && net && delta.length2()>.000004) {
        Vec aim=view.body.axes.local(unit(original.center-view.body.eye()));
        net->sendLine("EDIT",original.id,original.center,original.axes.x,original.axes.y,
            delta,0,0,atan2(aim.x,-aim.z),asin(std::clamp(aim.y,-1.,1.)),
            original.paint,-2,original.size,original.size,-1);
        awaitingEdit=original.id;
    } else {
        renderer->editing={};
        renderer->changed(blocks);
    }
}
bool carryProp(bool allow,bool primaryEdge,bool secondaryEdge) {
    if (!allow || ui.page!=Page::Play || !ui.canEdit || !net || boatId || ui.menu() ||
        ui.chatting || vr.exit || vr.build || vr.recenter || view.self.posture) {
        releaseProp();
        return false;
    }
    if (!carried.id && !(primaryEdge || secondaryEdge)) return false;
    const bool left=carried.id ? carriedByLeft : (vrOptions.leftHanded!=(!primaryEdge));
    const bool primary=left==vrOptions.leftHanded;
    const auto& hand=rig.fingers[left?1:0];
    if (!hand.valid) {releaseProp();return false;}
    const auto base=rigAxes(view.body.axes,snapYaw);
    Vec palm=view.eye()+base.world(hand.wrist-hand.axes.y*.075);
    if (!carried.id) {
        if (awaitingEdit || vrDown || ui.space.target!=Pane::None) return false;
        double best=.15*.15;
        const Block* target=nullptr;
        for (auto& b:blocks) {
            int slot=b.finish/2;
            if (!grabbable[slot] || !assets[slot].ready ||
                (assets[slot].kind!=0 && assets[slot].kind!=21) ||
                b.halfExtents().length2()>1.) continue;
            double dist=(b.closestPoint(palm)-palm).length2();
            if (dist<best) {best=dist;target=&b;}
        }
        if (!target) return false;
        const Vec eye=view.body.eye();
        if (pickSurface(planet,blocks,eye,unit(target->center-eye),3.,nullptr,true).target!=target->id)
            return false;
        carried=*target;
        carriedByLeft=left;
        handOffset=carried.center-palm;
        renderer->editing=carried;
    }
    auto row=blockRows.find(carried.id);
    if (row==blockRows.end() || !grabbable[carried.finish/2] ||
        (blocks[row->second].center-carried.center).length2()>1.e-8 ||
        blocks[row->second].finish!=carried.finish || blocks[row->second].paint!=carried.paint) {
        releaseProp();
        return true;
    }
    Block next=carried;
    next.center=palm+handOffset;
    if ((next.center-renderer->editing.center).length2()>1.e-6) {
        renderer->editing=next;
        renderer->changed(blocks);
    }
    if (!(primary ? vr.grip : vr.modifier)) releaseProp(true);
    return true;
}
