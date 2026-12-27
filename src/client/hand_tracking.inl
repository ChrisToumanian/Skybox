// Optional XR_EXT_hand_tracking. Keep the OpenGL controller path usable
// even if a runtime advertises the extension but has no hand cameras.
PFN_xrCreateHandTrackerEXT makeHand=nullptr;
PFN_xrDestroyHandTrackerEXT freeHand=nullptr;
PFN_xrLocateHandJointsEXT findJoints=nullptr;
XrHandTrackerEXT trackers[2]{};

bool hasJoints() {
    PFN_xrEnumerateInstanceExtensionProperties list=nullptr;
    loader.resolve(list,XR_NULL_HANDLE,"xrEnumerateInstanceExtensionProperties");
    uint32_t n=0;
    if (XR_FAILED(list(nullptr,0,&n,nullptr)) || !n) return false;
    std::vector<XrExtensionProperties> props(n,structure<XrExtensionProperties>(XR_TYPE_EXTENSION_PROPERTIES));
    if (XR_FAILED(list(nullptr,n,&n,props.data()))) return false;
    for (auto& p:props)
        if (!std::strcmp(p.extensionName,XR_EXT_HAND_TRACKING_EXTENSION_NAME)) return true;
    return false;
}
void initHands(XrSystemId system) {
    PFN_xrGetSystemProperties properties=nullptr;
    try {
        loader.resolve(properties,instance,"xrGetSystemProperties");
        loader.resolve(makeHand,instance,"xrCreateHandTrackerEXT");
        loader.resolve(freeHand,instance,"xrDestroyHandTrackerEXT");
        loader.resolve(findJoints,instance,"xrLocateHandJointsEXT");
    } catch (const std::runtime_error&) { return; }
    auto support=structure<XrSystemHandTrackingPropertiesEXT>(XR_TYPE_SYSTEM_HAND_TRACKING_PROPERTIES_EXT);
    auto props=structure<XrSystemProperties>(XR_TYPE_SYSTEM_PROPERTIES);
    props.next=&support;
    if (XR_FAILED(properties(instance,system,&props)) || !support.supportsHandTracking) return;
    for (int i=0;i<2;++i) {
        auto info=structure<XrHandTrackerCreateInfoEXT>(XR_TYPE_HAND_TRACKER_CREATE_INFO_EXT);
        info.hand=i ? XR_HAND_LEFT_EXT : XR_HAND_RIGHT_EXT;
        info.handJointSet=XR_HAND_JOINT_SET_DEFAULT_EXT;
        if (XR_FAILED(makeHand(session,&info,&trackers[i]))) trackers[i]=XR_NULL_HANDLE;
    }
}
bool optical(int i,HandMotion& h) {
    if (!trackers[i]) return false;
    auto info=structure<XrHandJointsLocateInfoEXT>(XR_TYPE_HAND_JOINTS_LOCATE_INFO_EXT);
    info.baseSpace=view;
    info.time=display;
    XrHandJointLocationEXT joints[XR_HAND_JOINT_COUNT_EXT]{};
    auto loc=structure<XrHandJointLocationsEXT>(XR_TYPE_HAND_JOINT_LOCATIONS_EXT);
    loc.jointCount=XR_HAND_JOINT_COUNT_EXT;
    loc.jointLocations=joints;
    if (XR_FAILED(findJoints(trackers[i],&info,&loc)) || !loc.isActive) return false;
    auto ok=[&](int n){return (joints[n].locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT)!=0;};
    auto pos=[&](int n){auto p=joints[n].pose.position; return Vec{p.x,p.y,p.z};};
    constexpr int w=XR_HAND_JOINT_WRIST_EXT, index=XR_HAND_JOINT_INDEX_PROXIMAL_EXT,
                  mid=XR_HAND_JOINT_MIDDLE_PROXIMAL_EXT, pinky=XR_HAND_JOINT_LITTLE_PROXIMAL_EXT;
    if (!ok(w) || !ok(index) || !ok(mid) || !ok(pinky)) return false;
    Vec back=pos(w)-pos(mid), wide=pos(index)-pos(pinky);
    if (back.length()<.025 || wide.length()<.018 || !(pos(w).length2()<2.25)) return false;
    Vec y=unit(back), x=cross(unit(wide),y);
    if (!(x.length2()>.25)) return false;
    h.valid=true;
    h.wrist=pos(w);
    h.axes={unit(x),y,unit(cross(x,y))};
    for (int k=0;k<4;++k) {
        int b=index+5*k;
        if (ok(b) && ok(b+1) && ok(b+3)) {
            Vec segment=unit(pos(b+1)-pos(b)), tip=unit(pos(b+3)-pos(b+1));
            h.curl[k+1]=smooth(.025,1.75,1.+dot(y,segment)*.56+dot(y,tip)*.44);
        }
    }
    if (ok(XR_HAND_JOINT_THUMB_TIP_EXT))
        h.curl[0]=1.-smooth(.018,.085,(pos(XR_HAND_JOINT_THUMB_TIP_EXT)-pos(index)).length());
    if (ok(index+3) && ok(pinky+3))
        h.spread=smooth(1.08,2.18,(pos(index+3)-pos(pinky+3)).length()/wide.length());
    return true;
}
void poseHands(StereoFrame& frame,const VrInput& input) {
    frame.focused=input.focused;
    frame.hands={};
    if (!input.focused) return;
    for (int i=0;i<2;++i) {
        auto& h=frame.hands[i];
        const double squeeze=i ? input.modifier : input.grip;
        const double pull=i ? input.brake : input.throttle;
        h.curl={.12+.82*squeeze,pull,squeeze,squeeze,squeeze};
        if (optical(i,h)) continue;
        auto loc=structure<XrSpaceLocation>(XR_TYPE_SPACE_LOCATION);
        constexpr auto valid=XR_SPACE_LOCATION_POSITION_VALID_BIT|XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
        if (XR_FAILED(xrLocateSpace(palms[i],view,display,&loc)) || (loc.locationFlags&valid)!=valid) continue;
        const auto gripPose=poseOf(loc.pose);
        if (!(gripPose.offset.length2()<2.25)) continue;
        placeControllerHand(h,gripPose,i!=0);
    }
}
