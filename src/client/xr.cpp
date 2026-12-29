#include "xr.hpp"
#include "xr_platform.hpp"
#include <cstring>
#include <stdexcept>

namespace skybox {
namespace {
constexpr auto stereoType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
constexpr auto blendMode=XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
constexpr XrPosef identity{{0,0,0,1},{0,0,0}};

template<size_t N> void copyName(char (&dest)[N],const char* name) {
    const size_t length=std::strlen(name)+1;
    if (length>N) throw std::runtime_error("OpenXR name too long");
    std::memcpy(dest,name,length);
}

void check(XrResult result,const char* step) {
    if (XR_SUCCEEDED(result)) return;
    std::string reason="OpenXR "+std::string(step)+" failed ("+std::to_string(result)+").";
    if (result==XR_ERROR_RUNTIME_UNAVAILABLE || result==XR_ERROR_FORM_FACTOR_UNAVAILABLE)
        reason+=" Connect the headset and start the active OpenXR runtime before enabling VR.";
    if (result==XR_ERROR_EXTENSION_NOT_PRESENT || result==XR_ERROR_GRAPHICS_DEVICE_INVALID)
        reason+=" The active runtime needs desktop OpenGL support on the headset GPU.";
    throw std::runtime_error(reason);
}
template<class T> T structure(XrStructureType type) {
    T obj{};
    obj.type=type;
    return obj;
}

struct Loader : xr::Platform {
    template<class T> void resolve(T& fn,XrInstance instance,const char* name) {
        PFN_xrVoidFunction ptr=nullptr;
        check(get(instance,name,&ptr),name);
        if (!ptr) throw std::runtime_error(std::string("Missing OpenXR entry point ")+name);
        static_assert(sizeof(fn)==sizeof(ptr));
        std::memcpy(&fn,&ptr,sizeof fn);
    }
};

#define SKYBOX_XR_DISPATCH(F) \
    F(xrDestroyInstance) F(xrGetSystem) F(xrGetOpenGLGraphicsRequirementsKHR) \
    F(xrCreateSession) F(xrDestroySession) F(xrBeginSession) F(xrEndSession) F(xrPollEvent) \
    F(xrEnumerateViewConfigurationViews) F(xrEnumerateSwapchainFormats) F(xrCreateSwapchain) \
    F(xrEnumerateSwapchainImages) F(xrAcquireSwapchainImage) F(xrWaitSwapchainImage) \
    F(xrReleaseSwapchainImage) F(xrDestroySwapchain) F(xrCreateReferenceSpace) F(xrDestroySpace) \
    F(xrLocateViews) F(xrLocateSpace) F(xrWaitFrame) F(xrBeginFrame) F(xrEndFrame) \
    F(xrStringToPath) F(xrCreateActionSet) F(xrDestroyActionSet) F(xrCreateAction) \
    F(xrSuggestInteractionProfileBindings) F(xrAttachSessionActionSets) F(xrSyncActions) \
    F(xrGetActionStateBoolean) F(xrGetActionStateFloat) F(xrGetActionStateVector2f) F(xrCreateActionSpace)

struct EyeChain {
    XrSwapchain handle=XR_NULL_HANDLE;
    std::vector<XrSwapchainImageOpenGLKHR> images;
    bool ready=false;
};

TrackedPose poseOf(const XrPosef& pose) {
    const auto& q=pose.orientation;
    const Vec v{q.x,q.y,q.z};
    auto rotate=[&](Vec a) { return a+cross(v,cross(v,a)+a*q.w)*2.; };
    const auto& p=pose.position;
    return {{p.x,p.y,p.z},{rotate({1,0,0}),rotate({0,1,0}),rotate({0,0,1})}};
}
} // namespace

struct Headset::Impl {
    Loader loader;
#define XR_ENTRY(fn) PFN_##fn fn=nullptr;
    SKYBOX_XR_DISPATCH(XR_ENTRY)
#undef XR_ENTRY
    XrInstance instance=XR_NULL_HANDLE;
    XrSession session=XR_NULL_HANDLE;
    XrSpace local=XR_NULL_HANDLE,view=XR_NULL_HANDLE;
    XrActionSet actions=XR_NULL_HANDLE;
    XrAction move{},turn{},accelerate{},brake{},pack{},jump{},build{},leave{},center{},map{},grip{},modifier{};
    XrAction aim[2]{},palm[2]{};
    XrSpace hands[2]{},palms[2]{};
#include "hand_tracking.inl"
    EyeChain chains[2];
    XrCompositionLayerProjectionView projections[2]{};
    int width=0,height=0;
    XrTime display=0,spaceChange=0;
    bool running=false,focused=false,closing=false,inFrame=false,reset=true;
    TrackedPose origin;

    ~Impl() {
        if (inFrame) finish(false);
        for (auto tracker:trackers) if (tracker) freeHand(tracker);
        for (auto hand:palms) if (hand) xrDestroySpace(hand);
        for (auto hand:hands) if (hand) xrDestroySpace(hand);
        for (auto& eye:chains) if (eye.handle) xrDestroySwapchain(eye.handle);
        if (view) xrDestroySpace(view);
        if (local) xrDestroySpace(local);
        if (session) xrDestroySession(session);
        if (actions) xrDestroyActionSet(actions);
        if (instance && xrDestroyInstance) xrDestroyInstance(instance);
    }
    void setup(HDC dc,HGLRC context) {
        loader.load();
        PFN_xrCreateInstance create=nullptr;
        loader.resolve(create,XR_NULL_HANDLE,"xrCreateInstance");
        auto info=structure<XrInstanceCreateInfo>(XR_TYPE_INSTANCE_CREATE_INFO);
        copyName(info.applicationInfo.applicationName,"Skybox");
        copyName(info.applicationInfo.engineName,"Skybox");
        info.applicationInfo.apiVersion=XR_MAKE_VERSION(1,0,0);
        const char* ext[]={XR_KHR_OPENGL_ENABLE_EXTENSION_NAME,XR_EXT_HAND_TRACKING_EXTENSION_NAME};
        info.enabledExtensionCount=hasJoints()?2:1;
        info.enabledExtensionNames=ext;
        check(create(&info,&instance),"instance creation");
#define XR_RESOLVE(fn) loader.resolve(fn,instance,#fn);
        SKYBOX_XR_DISPATCH(XR_RESOLVE)
#undef XR_RESOLVE
#undef SKYBOX_XR_DISPATCH
        auto choose=structure<XrSystemGetInfo>(XR_TYPE_SYSTEM_GET_INFO);
        choose.formFactor=XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
        XrSystemId system=XR_NULL_SYSTEM_ID;
        check(xrGetSystem(instance,&choose,&system),"headset discovery");
        auto requirements=structure<XrGraphicsRequirementsOpenGLKHR>(XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_KHR);
        check(xrGetOpenGLGraphicsRequirementsKHR(instance,system,&requirements),"graphics requirements");
        if (loader.glVersion()<requirements.minApiVersionSupported)
            throw std::runtime_error("The headset runtime requires a newer OpenGL context");

        auto gl=structure<XrGraphicsBindingOpenGLWin32KHR>(XR_TYPE_GRAPHICS_BINDING_OPENGL_WIN32_KHR);
        gl.hDC=dc;
        gl.hGLRC=context;
        auto start=structure<XrSessionCreateInfo>(XR_TYPE_SESSION_CREATE_INFO);
        start.systemId=system;
        start.next=&gl;
        check(xrCreateSession(instance,&start,&session),"session creation");
        if (info.enabledExtensionCount==2) initHands(system);
        auto space=structure<XrReferenceSpaceCreateInfo>(XR_TYPE_REFERENCE_SPACE_CREATE_INFO);
        space.poseInReferenceSpace=identity;
        space.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_LOCAL;
        check(xrCreateReferenceSpace(session,&space,&local),"local space");
        space.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_VIEW;
        check(xrCreateReferenceSpace(session,&space,&view),"head space");
        makeActions();
        makeEyes(system);
    }

    void makeEyes(XrSystemId system) {
        auto config=structure<XrViewConfigurationView>(XR_TYPE_VIEW_CONFIGURATION_VIEW);
        XrViewConfigurationView desc[]{config,config};
        uint32_t count=0;
        check(xrEnumerateViewConfigurationViews(instance,system,stereoType,2,&count,desc),"stereo configuration");
        if (count!=2) throw std::runtime_error("This headset has no primary stereo view");
        width=int(std::min({std::max(desc[0].recommendedImageRectWidth,desc[1].recommendedImageRectWidth),
                            desc[0].maxImageRectWidth,desc[1].maxImageRectWidth}));
        height=int(std::min({std::max(desc[0].recommendedImageRectHeight,desc[1].recommendedImageRectHeight),
                             desc[0].maxImageRectHeight,desc[1].maxImageRectHeight}));
        check(xrEnumerateSwapchainFormats(session,0,&count,nullptr),"format count");
        std::vector<int64_t> formats(count);
        check(xrEnumerateSwapchainFormats(session,count,&count,formats.data()),"image formats");
        // The game already outputs display-encoded colors with GL_FRAMEBUFFER_SRGB
        // disabled. Store these bytes directly in the compositor's sRGB target.
        constexpr int64_t srgb=0x8C43;
        if (std::find(formats.begin(),formats.end(),srgb)==formats.end())
            throw std::runtime_error("OpenXR requires an sRGB OpenGL color swapchain for this renderer");
        auto create=structure<XrSwapchainCreateInfo>(XR_TYPE_SWAPCHAIN_CREATE_INFO);
        create.usageFlags=XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT|XR_SWAPCHAIN_USAGE_TRANSFER_SRC_BIT;
        create.format=srgb;
        create.width=uint32_t(width);
        create.height=uint32_t(height);
        create.sampleCount=create.mipCount=create.arraySize=create.faceCount=1;
        for (auto& eye:chains) {
            check(xrCreateSwapchain(session,&create,&eye.handle),"eye swapchain");
            check(xrEnumerateSwapchainImages(eye.handle,0,&count,nullptr),"image count");
            eye.images.resize(count,structure<XrSwapchainImageOpenGLKHR>(XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_KHR));
            check(xrEnumerateSwapchainImages(eye.handle,count,&count,
                  reinterpret_cast<XrSwapchainImageBaseHeader*>(eye.images.data())),"eye images");
        }
    }

    XrPath path(const char* name) {
        XrPath value=XR_NULL_PATH;
        check(xrStringToPath(instance,name,&value),name);
        return value;
    }
    void makeActions() {
        auto set=structure<XrActionSetCreateInfo>(XR_TYPE_ACTION_SET_CREATE_INFO);
        copyName(set.actionSetName,"travel");
        copyName(set.localizedActionSetName,"Travel");
        check(xrCreateActionSet(instance,&set,&actions),"travel controls");
        auto add=[&](XrAction& action,const char* key,const char* label,XrActionType type=XR_ACTION_TYPE_BOOLEAN_INPUT) {
            auto info=structure<XrActionCreateInfo>(XR_TYPE_ACTION_CREATE_INFO);
            info.actionType=type;
            copyName(info.actionName,key);
            copyName(info.localizedActionName,label);
            check(xrCreateAction(actions,&info,&action),label);
        };
        add(move,"move","Walk and steer",XR_ACTION_TYPE_VECTOR2F_INPUT);
        add(turn,"turn","Snap turn",XR_ACTION_TYPE_VECTOR2F_INPUT);
        add(accelerate,"accelerate","Select and place",XR_ACTION_TYPE_FLOAT_INPUT);
        add(brake,"brake","Descend or dive",XR_ACTION_TYPE_FLOAT_INPUT);
        add(pack,"backpack","Backpack");
        add(jump,"jump","Jump and ascend");
        add(build,"build","Build");
        add(leave,"exit","Back or exit vehicle");
        add(center,"center","Recenter");
        add(map,"map","Map");
        add(grip,"grip","Hotbar action");
        add(modifier,"modifier","Sprint and snap");
        add(palm[0],"palm_right","Right hand",XR_ACTION_TYPE_POSE_INPUT);
        add(palm[1],"palm_left","Left hand",XR_ACTION_TYPE_POSE_INPUT);
        add(aim[0],"point_right","Right pointer",XR_ACTION_TYPE_POSE_INPUT);
        add(aim[1],"point_left","Left pointer",XR_ACTION_TYPE_POSE_INPUT);
        auto suggest=[&](const char* profile,std::initializer_list<XrActionSuggestedBinding> bindings) {
            auto info=structure<XrInteractionProfileSuggestedBinding>(XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING);
            info.interactionProfile=path(profile);
            info.countSuggestedBindings=uint32_t(bindings.size());
            info.suggestedBindings=bindings.begin();
            const auto result=xrSuggestInteractionProfileBindings(instance,&info);
            if (result!=XR_ERROR_PATH_UNSUPPORTED) check(result,profile);
        };
        for (bool index:{false,true}) {
            suggest(index ? "/interaction_profiles/valve/index_controller" : "/interaction_profiles/oculus/touch_controller",{
                {move,path("/user/hand/left/input/thumbstick")},
                {turn,path("/user/hand/right/input/thumbstick")},
                {accelerate,path("/user/hand/right/input/trigger/value")},
                {brake,path("/user/hand/left/input/trigger/value")},
                {jump,path("/user/hand/right/input/a/click")},
                {leave,path("/user/hand/right/input/b/click")},
                {pack,path(index ? "/user/hand/left/input/a/click" : "/user/hand/left/input/x/click")},
                {build,path(index ? "/user/hand/left/input/b/click" : "/user/hand/left/input/y/click")},
                {grip,path("/user/hand/right/input/squeeze/value")},
                {modifier,path("/user/hand/left/input/squeeze/value")},
                {palm[0],path("/user/hand/right/input/grip/pose")},
                {palm[1],path("/user/hand/left/input/grip/pose")},
                {aim[0],path("/user/hand/right/input/aim/pose")},
                {aim[1],path("/user/hand/left/input/aim/pose")},
                {map,path("/user/hand/left/input/thumbstick/click")},
                {center,path("/user/hand/right/input/thumbstick/click")}
            });
        }
        suggest("/interaction_profiles/microsoft/motion_controller",{
            {move,path("/user/hand/left/input/thumbstick")},
            {turn,path("/user/hand/right/input/thumbstick")},
            {accelerate,path("/user/hand/right/input/trigger/value")},
            {brake,path("/user/hand/left/input/trigger/value")},
            {jump,path("/user/hand/right/input/squeeze/click")},
            {leave,path("/user/hand/right/input/menu/click")},
            {pack,path("/user/hand/left/input/squeeze/click")},
            {build,path("/user/hand/left/input/menu/click")},
            {grip,path("/user/hand/right/input/trackpad/click")},
            {modifier,path("/user/hand/left/input/trackpad/click")},
            {palm[0],path("/user/hand/right/input/grip/pose")},
            {palm[1],path("/user/hand/left/input/grip/pose")},
            {aim[0],path("/user/hand/right/input/aim/pose")},
            {aim[1],path("/user/hand/left/input/aim/pose")},
            {map,path("/user/hand/left/input/thumbstick/click")},
            {center,path("/user/hand/right/input/thumbstick/click")}
        });
        suggest("/interaction_profiles/khr/simple_controller",{
            {accelerate,path("/user/hand/right/input/select/click")},
            {leave,path("/user/hand/right/input/menu/click")},
            {jump,path("/user/hand/left/input/select/click")},
            {center,path("/user/hand/left/input/menu/click")},
            {palm[0],path("/user/hand/right/input/grip/pose")},
            {palm[1],path("/user/hand/left/input/grip/pose")},
            {aim[0],path("/user/hand/right/input/aim/pose")},
            {aim[1],path("/user/hand/left/input/aim/pose")}
        });
        auto attach=structure<XrSessionActionSetsAttachInfo>(XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO);
        attach.countActionSets=1;
        attach.actionSets=&actions;
        check(xrAttachSessionActionSets(session,&attach),"input attachment");
        for (int i=0;i<2;++i) {
            auto space=structure<XrActionSpaceCreateInfo>(XR_TYPE_ACTION_SPACE_CREATE_INFO);
            space.action=aim[i];
            space.poseInActionSpace=identity;
            check(xrCreateActionSpace(session,&space,&hands[i]),"controller pointer");
            space.action=palm[i];
            check(xrCreateActionSpace(session,&space,&palms[i]),"controller grip");
        }
    }

    void controls(VrInput& out) {
        if (!focused) return;
        const XrActiveActionSet active{actions,XR_NULL_PATH};
        auto sync=structure<XrActionsSyncInfo>(XR_TYPE_ACTIONS_SYNC_INFO);
        sync.countActiveActionSets=1;
        sync.activeActionSets=&active;
        const auto result=xrSyncActions(session,&sync);
        if (result==XR_SESSION_NOT_FOCUSED) return;
        check(result,"controller sync");
        auto read=structure<XrActionStateGetInfo>(XR_TYPE_ACTION_STATE_GET_INFO);
        auto button=[&](XrAction action,bool* held=nullptr) {
            read.action=action;
            auto state=structure<XrActionStateBoolean>(XR_TYPE_ACTION_STATE_BOOLEAN);
            check(xrGetActionStateBoolean(session,&read,&state),"button");
            const bool pressed=state.isActive && state.currentState;
            if (held) *held=pressed;
            return pressed && state.changedSinceLastSync;
        };
        auto trigger=[&](XrAction action,bool& available) {
            read.action=action;
            auto state=structure<XrActionStateFloat>(XR_TYPE_ACTION_STATE_FLOAT);
            check(xrGetActionStateFloat(session,&read,&state),"trigger");
            available=state.isActive!=XR_FALSE;
            return available ? std::clamp((state.currentState-.05)/.95,0.,1.) : 0.;
        };
        auto stick=[&](XrAction action) {
            read.action=action;
            auto state=structure<XrActionStateVector2f>(XR_TYPE_ACTION_STATE_VECTOR2F);
            check(xrGetActionStateVector2f(session,&read,&state),"stick");
            const auto p=state.currentState;
            const double r=std::hypot(p.x,p.y);
            if (!state.isActive || r<=.18) return Vec{};
            return Vec{p.x,p.y,0.}*(std::min(1.,(r-.18)/.82)/r);
        };
        const auto travel=stick(move);
        out.moveX=travel.x;
        out.moveY=travel.y;
        const auto rotation=stick(turn);
        out.turnX=rotation.x;
        out.turnY=rotation.y;
        out.throttle=trigger(accelerate,out.throttleActive);
        out.brake=trigger(brake,out.brakeActive);
        out.focused=true;
        out.pack=button(pack,&out.packHeld);
        out.jump=button(jump,&out.up);
        out.build=button(build);
        out.exit=button(leave);
        out.recenter=button(center);
        out.map=button(map);
        button(grip,&out.grip);
        button(modifier,&out.modifier);
        for(int i=0;i<2;++i) {
            auto loc=structure<XrSpaceLocation>(XR_TYPE_SPACE_LOCATION);
            check(xrLocateSpace(hands[i],view,display,&loc),"controller pose");
            constexpr auto valid=XR_SPACE_LOCATION_POSITION_VALID_BIT|XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
            if ((loc.locationFlags&valid)==valid) {
                auto pose=poseOf(loc.pose);
                (i ? out.alternate : out.aim)=VrAim{pose.offset,pose.axes.z*-1.,true};
            }
        }
    }

    void events() {
        while (!closing) {
            auto buffer=structure<XrEventDataBuffer>(XR_TYPE_EVENT_DATA_BUFFER);
            auto result=xrPollEvent(instance,&buffer);
            if (result==XR_EVENT_UNAVAILABLE) return;
            check(result,"event polling");
            if (buffer.type==XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) closing=true;
            if (buffer.type==XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING) {
                const auto& change=reinterpret_cast<const XrEventDataReferenceSpaceChangePending&>(buffer);
                if (change.referenceSpaceType==XR_REFERENCE_SPACE_TYPE_LOCAL) spaceChange=change.changeTime;
            }
            if (buffer.type!=XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) continue;
            auto state=reinterpret_cast<const XrEventDataSessionStateChanged&>(buffer).state;
            focused=state==XR_SESSION_STATE_FOCUSED;
            if (state==XR_SESSION_STATE_READY && !running) {
                auto begin=structure<XrSessionBeginInfo>(XR_TYPE_SESSION_BEGIN_INFO);
                begin.primaryViewConfigurationType=stereoType;
                check(xrBeginSession(session,&begin),"session start");
                running=reset=true;
            } else if (state==XR_SESSION_STATE_STOPPING && running) {
                check(xrEndSession(session),"session stop");
                running=false;
            } else if (state==XR_SESSION_STATE_EXITING || state==XR_SESSION_STATE_LOSS_PENDING) {
                closing=true;
            }
        }
    }

    bool locate(StereoFrame& frame) {
        auto pose=structure<XrSpaceLocation>(XR_TYPE_SPACE_LOCATION);
        check(xrLocateSpace(view,local,display,&pose),"head pose");
        constexpr auto valid=XR_SPACE_LOCATION_ORIENTATION_VALID_BIT|XR_SPACE_LOCATION_POSITION_VALID_BIT;
        if ((pose.locationFlags&valid)!=valid) return false;
        auto locateInfo=structure<XrViewLocateInfo>(XR_TYPE_VIEW_LOCATE_INFO);
        locateInfo.viewConfigurationType=stereoType;
        locateInfo.displayTime=display;
        locateInfo.space=local;
        auto state=structure<XrViewState>(XR_TYPE_VIEW_STATE);
        auto empty=structure<XrView>(XR_TYPE_VIEW);
        XrView views[]{empty,empty};
        uint32_t count=0;
        check(xrLocateViews(session,&locateInfo,&state,2,&count,views),"eye poses");
        constexpr auto visible=XR_VIEW_STATE_ORIENTATION_VALID_BIT|XR_VIEW_STATE_POSITION_VALID_BIT;
        if (count!=2 || (state.viewStateFlags&visible)!=visible) return false;

        // Calibrate the head, never either eye. Keep pitch and roll physical.
        // Submit untouched runtime poses so late reprojection stays in LOCAL.
        const auto head=poseOf(pose.pose);
        if (reset || (spaceChange && display>=spaceChange)) {
            origin={head.offset,rigAxes(Frame{},headYaw(head.axes))};
            reset=false;
            spaceChange=0;
        }
        auto relative=[&](TrackedPose p) {
            return TrackedPose{origin.axes.local(p.offset-origin.offset),
                {origin.axes.local(p.axes.x),origin.axes.local(p.axes.y),origin.axes.local(p.axes.z)}};
        };
        frame.head=relative(head);
        frame.width=width;
        frame.height=height;
        for (int i=0;i<2;++i) {
            const auto& src=views[i];
            auto& eye=frame.eyes[i];
            static_cast<TrackedPose&>(eye)=relative(poseOf(src.pose));
            eye.left=std::tan(src.fov.angleLeft);
            eye.right=std::tan(src.fov.angleRight);
            eye.top=std::tan(src.fov.angleUp);
            eye.bottom=std::tan(src.fov.angleDown);
            auto& layer=projections[i];
            layer.type=XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW;
            layer.pose=src.pose;
            layer.fov=src.fov;
            layer.subImage.swapchain=chains[i].handle;
            layer.subImage.imageRect.extent={width,height};
        }
        return true;
    }

    bool begin(StereoFrame& frame,VrInput& input) {
        input={};
        events();
        if (closing || !running) return false;
        auto wait=structure<XrFrameWaitInfo>(XR_TYPE_FRAME_WAIT_INFO);
        auto timing=structure<XrFrameState>(XR_TYPE_FRAME_STATE);
        check(xrWaitFrame(session,&wait,&timing),"frame wait");
        display=timing.predictedDisplayTime;
        auto start=structure<XrFrameBeginInfo>(XR_TYPE_FRAME_BEGIN_INFO);
        check(xrBeginFrame(session,&start),"frame start");
        inFrame=true;
        if (!timing.shouldRender || !locate(frame)) {
            check(finish(false),"idle frame");
            return false;
        }
        controls(input);
        poseHands(frame,input);
        for (int i=0;i<2;++i) {
            auto& eye=chains[i];
            uint32_t index=0;
            auto get=structure<XrSwapchainImageAcquireInfo>(XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO);
            check(xrAcquireSwapchainImage(eye.handle,&get,&index),"eye acquisition");
            auto block=structure<XrSwapchainImageWaitInfo>(XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO);
            block.timeout=XR_INFINITE_DURATION;
            check(xrWaitSwapchainImage(eye.handle,&block),"eye readiness");
            eye.ready=true;
            frame.eyes[i].texture=eye.images.at(index).image;
        }
        return true;
    }

    XrResult finish(bool submit) {
        auto release=structure<XrSwapchainImageReleaseInfo>(XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO);
        XrResult failed=XR_SUCCESS;
        if (submit) loader.flush();
        for (auto& eye:chains) if (eye.ready) {
            auto result=xrReleaseSwapchainImage(eye.handle,&release);
            if (XR_FAILED(result)) failed=result;
            eye.ready=false;
        }
        auto layer=structure<XrCompositionLayerProjection>(XR_TYPE_COMPOSITION_LAYER_PROJECTION);
        layer.space=local;
        layer.viewCount=2;
        layer.views=projections;
        const auto* header=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&layer);
        auto end=structure<XrFrameEndInfo>(XR_TYPE_FRAME_END_INFO);
        end.displayTime=display;
        end.environmentBlendMode=blendMode;
        if (submit && !XR_FAILED(failed)) {
            end.layerCount=1;
            end.layers=&header;
        }
        inFrame=false;
        auto result=xrEndFrame(session,&end);
        return XR_FAILED(failed) ? failed : result;
    }
};
Headset::Headset():impl(std::make_unique<Impl>()) {}
Headset::~Headset()=default;
void Headset::open(void* dc,void* ctx) {
    impl->setup(static_cast<HDC>(dc),static_cast<HGLRC>(ctx));
}
bool Headset::begin(StereoFrame& frame,VrInput& input) { return impl->begin(frame,input); }
void Headset::end() { check(impl->finish(true),"frame submission"); }
bool Headset::closing() const { return impl->closing; }
void Headset::recenter() { impl->reset=true; }
} // namespace skybox
