// A headless runtime linked only into HeadsetTests. Exercise the same dispatch
// table and swapchain/session code that the client calls, without any headset,
// window, runtime installation, global settings or simulated driver DLL.
#include "client/vr_panels.hpp"
#include "client/xr_platform.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <stdexcept>

namespace {
void require(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "%s\n", message);
        std::abort();
    }
}
#define CHECK(test) require(bool(test), #test)
static int state = 0, frame = 0, n = 0, begun = 0, ended = 0, submitted = 0, acquired = 0, released = 0,
           clean = 0, paused = 0, entered = 0;
static bool throwSecond = false;
std::map<XrPath, std::string> paths;
std::map<XrAction, std::string> actions;
std::map<std::string, std::map<std::string, std::string>> bindings;
int flushed = 0;
static XrResult XRAPI_CALL get(XrInstance, const char* name, PFN_xrVoidFunction* fn) {
    // Match each mock function's ABI to the official Khronos prototype.
#define mock(x, ...)                                                                                     \
    if (!std::strcmp(name, #x)) {                                                                        \
        PFN_##x p = __VA_ARGS__;                                                                         \
        static_assert(sizeof(p) == sizeof(*fn));                                                         \
        std::memcpy(fn, &p, sizeof p);                                                                   \
        return XR_SUCCESS;                                                                               \
    }
    mock(xrEnumerateInstanceExtensionProperties, [](const char*,uint32_t cap,uint32_t* count,XrExtensionProperties* p) {
        *count=throwSecond ? 0 : 1;
        if (cap) strcpy_s(p->extensionName,XR_EXT_HAND_TRACKING_EXTENSION_NAME);
        return XR_SUCCESS;
    });
    mock(xrGetSystemProperties, [](XrInstance,XrSystemId,XrSystemProperties* p) {
        static_cast<XrSystemHandTrackingPropertiesEXT*>(p->next)->supportsHandTracking=XR_TRUE;
        return XR_SUCCESS;
    });
    mock(xrCreateHandTrackerEXT, [](XrSession,auto* info,XrHandTrackerEXT* tracker) {
        *tracker=(XrHandTrackerEXT)(uintptr_t)info->hand;
        return XR_SUCCESS;
    });
    mock(xrDestroyHandTrackerEXT, [](XrHandTrackerEXT){clean++;return XR_SUCCESS;});
    mock(xrLocateHandJointsEXT, [](XrHandTrackerEXT hand, auto* info, XrHandJointLocationsEXT* loc) {
        CHECK(info->time==frame*100 && loc->jointCount==XR_HAND_JOINT_COUNT_EXT);
        if ((uintptr_t)hand!=XR_HAND_LEFT_EXT || frame!=1) return XR_SUCCESS;
        loc->isActive=XR_TRUE;
        auto& j=loc->jointLocations;
        for (int k:{1,7,12,22,8,10}) {
            j[k].locationFlags=XR_SPACE_LOCATION_POSITION_VALID_BIT;
            j[k].pose.position={-.3f,-.4f,-.45f};
        }
        j[1].pose.position.z=-.37f;
        j[7].pose.position.y=-.37f;
        j[22].pose.position.y=-.43f;
        j[8].pose.position={-.3f,-.37f,-.48f};
        j[10].pose.position={-.3f,-.37f,-.53f};
        return XR_SUCCESS;
    });
    mock(xrCreateInstance, [](auto* info, XrInstance* out) {
        CHECK(info->enabledExtensionCount == (throwSecond ? 1u : 2u));
        *out = (XrInstance)1ULL;
        return XR_SUCCESS;
    });
    mock(xrGetSystem, [](XrInstance, auto*, XrSystemId* out) {
        *out = 1;
        return XR_SUCCESS;
    });
    mock(xrGetOpenGLGraphicsRequirementsKHR, [](XrInstance, XrSystemId, auto* req) {
        req->minApiVersionSupported = XR_MAKE_VERSION(3, 2, 0);
        return XR_SUCCESS;
    });
    mock(xrCreateSession, [](XrInstance, auto* info, XrSession* out) {
        CHECK(info->next);
        *out = (XrSession)2ULL;
        return XR_SUCCESS;
    });
    mock(xrCreateReferenceSpace, [](XrSession, auto* info, XrSpace* out) {
        *out = (XrSpace)(uintptr_t)info->referenceSpaceType;
        return XR_SUCCESS;
    });
    mock(xrCreateActionSpace, [](XrSession, auto* info, XrSpace* out) {
        CHECK(info->action && info->poseInActionSpace.orientation.w==1.f);
        *out = (XrSpace)(uintptr_t)info->action;
        return XR_SUCCESS;
    });
    mock(xrCreateActionSet, [](XrInstance, auto*, XrActionSet* out) {
        *out = (XrActionSet)1ULL;
        return XR_SUCCESS;
    });
    mock(xrCreateAction, [](XrActionSet, auto* info, XrAction* out) {
        *out = (XrAction)(uintptr_t)++n;
        actions[*out] = info->actionName;
        return XR_SUCCESS;
    });
    mock(xrStringToPath, [](XrInstance, const char* path, XrPath* out) {
        *out = paths.size() + 1;
        paths[*out] = path;
        return XR_SUCCESS;
    });
    mock(xrSuggestInteractionProfileBindings, [](XrInstance, auto* info) {
        auto& profile = bindings[paths.at(info->interactionProfile)];
        for (uint32_t i = 0; i < info->countSuggestedBindings; ++i) {
            auto binding = info->suggestedBindings[i];
            profile[actions.at(binding.action)] = paths.at(binding.binding);
        }
        return XR_SUCCESS;
    });
    mock(xrAttachSessionActionSets, [](XrSession, auto*) { return XR_SUCCESS; });
    mock(xrEnumerateViewConfigurationViews,
         [](XrInstance, XrSystemId, XrViewConfigurationType, uint32_t cap, uint32_t* count, auto* d) {
             CHECK(cap == 2);
             *count = 2;
             for (int i = 0; i < 2; i++) {
                 d[i].maxImageRectWidth = 1800;
                 d[i].maxImageRectHeight = 1920;
                 d[i].recommendedImageRectWidth = 1500 + i * 80;
                 d[i].recommendedImageRectHeight = 1700;
             }
             return XR_SUCCESS;
         });
    mock(xrEnumerateSwapchainFormats, [](XrSession, uint32_t cap, uint32_t* count, int64_t* fmt) {
        *count = 1;
        if (cap)
            *fmt = 0x8C43;
        return XR_SUCCESS;
    });
    mock(xrCreateSwapchain, [](XrSession, auto* info, XrSwapchain* handle) {
        CHECK(info->width == 1580);
        *handle = (XrSwapchain)(uintptr_t)++n;
        return XR_SUCCESS;
    });
    mock(xrEnumerateSwapchainImages, [](XrSwapchain handle, uint32_t cap, uint32_t* count, auto* imgs) {
        *count = 1;
        if (cap)
            ((XrSwapchainImageOpenGLKHR*)imgs)->image = unsigned((uintptr_t)handle);
        return XR_SUCCESS;
    });
    mock(xrPollEvent, [](XrInstance, XrEventDataBuffer* event) {
        auto* e = reinterpret_cast<XrEventDataSessionStateChanged*>(event);
        e->type = XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED;
        if (state == 0) {
            e->state = XR_SESSION_STATE_READY;
            state++;
            return XR_SUCCESS;
        }
        if (state == 1) {
            e->state = XR_SESSION_STATE_FOCUSED;
            state++;
            return XR_SUCCESS;
        }
        if (frame == 4 && state == 2) {
            e->state = XR_SESSION_STATE_VISIBLE;
            state++;
            return XR_SUCCESS;
        }
        if (frame == 6 && state == 3) {
            e->state = XR_SESSION_STATE_STOPPING;
            state++;
            return XR_SUCCESS;
        }
        if (frame == 6 && state == 4) {
            e->state = XR_SESSION_STATE_EXITING;
            state++;
            return XR_SUCCESS;
        }
        return XR_EVENT_UNAVAILABLE;
    });
    mock(xrBeginSession, [](XrSession, auto*) {
        entered++;
        return XR_SUCCESS;
    });
    mock(xrEndSession, [](XrSession) {
        paused++;
        return XR_SUCCESS;
    });
    mock(xrWaitFrame, [](XrSession, auto*, XrFrameState* out) {
        frame++;
        out->shouldRender = frame != 2;
        out->predictedDisplayTime = 100 * frame;
        return XR_SUCCESS;
    });
    mock(xrBeginFrame, [](XrSession, auto*) {
        begun++;
        return XR_SUCCESS;
    });
    mock(xrEndFrame, [](XrSession, auto* out) {
        CHECK(out->displayTime == frame * 100);
        if (out->layerCount) {
            submitted++;
            auto* layer = (const XrCompositionLayerProjection*)out->layers[0];
            CHECK(layer->viewCount == 2);
            CHECK(layer->views[0].pose.position.y == 1.65f);
        }
        CHECK(acquired == released);
        ended++;
        return XR_SUCCESS;
    });
    mock(xrLocateSpace, [](XrSpace space, XrSpace, XrTime t, XrSpaceLocation* loc) {
        CHECK(t == frame * 100);
        loc->locationFlags = frame == 3 ? 0 : 3;
        loc->pose.position.y = 1.65f;
        loc->pose.position.x = frame * .125f;
        loc->pose.orientation.w = 1.f;
        auto action=actions.find((XrAction)(uintptr_t)space);
        if (action!=actions.end()) {
            if (action->second=="palm_right") loc->pose.position={.22f,-.28f,-.48f};
            if (action->second=="palm_left") loc->pose.position={-.22f,-.28f,-.48f};
            // Thumbs up, pointing forward. Aim stays identity while the grip
            // turns about X. Leave frame 1 unrotated to check wrist roll/pitch.
            if (frame==4 && (action->second=="palm_left" || action->second=="palm_right"))
                loc->pose.orientation={.70710678f,0,0,.70710678f};
        }
        return XR_SUCCESS;
    });
    mock(xrLocateViews, [](XrSession, auto*, XrViewState* out, uint32_t, uint32_t* count, XrView* v) {
        *count = 2;
        out->viewStateFlags = 3;
        for (int i = 0; i < 2; i++) {
            v[i].pose.position.y = 1.65f;
            v[i].pose.position.x = frame * .125f + (i ? .032f : -.032f);
            v[i].pose.orientation.w = 1;
            v[i].fov.angleLeft = -.8f;
            v[i].fov.angleRight = .9f;
            v[i].fov.angleUp = .8f;
            v[i].fov.angleDown = -.8f;
        }
        return XR_SUCCESS;
    });
    mock(xrSyncActions, [](XrSession, auto*) { return XR_SUCCESS; });
    mock(xrGetActionStateBoolean, [](XrSession, auto*, XrActionStateBoolean* s) {
        s->isActive = s->currentState = 1;
        s->changedSinceLastSync = frame == 1;
        return XR_SUCCESS;
    });
    mock(xrGetActionStateFloat, [](XrSession, auto*, XrActionStateFloat* s) {
        s->isActive = 1;
        s->currentState = .5f;
        return XR_SUCCESS;
    });
    mock(xrGetActionStateVector2f, [](XrSession, auto*, XrActionStateVector2f* s) {
        s->isActive = 1;
        s->currentState.x = .6f;
        s->currentState.y = .8f;
        return XR_SUCCESS;
    });
    mock(xrAcquireSwapchainImage, [](XrSwapchain, auto*, uint32_t* idx) {
        if (throwSecond && acquired % 2 == 1)
            return XR_ERROR_RUNTIME_FAILURE;
        acquired++;
        *idx = 0;
        return XR_SUCCESS;
    });
    mock(xrWaitSwapchainImage, [](XrSwapchain, auto*) { return XR_SUCCESS; });
    mock(xrReleaseSwapchainImage, [](XrSwapchain, auto*) {
        released++;
        return XR_SUCCESS;
    });
    mock(xrDestroySwapchain, [](XrSwapchain) {
        clean++;
        return XR_SUCCESS;
    });
    mock(xrDestroyActionSet, [](XrActionSet) {
        clean++;
        return XR_SUCCESS;
    });
    mock(xrDestroySession, [](XrSession) {
        clean++;
        return XR_SUCCESS;
    });
    mock(xrDestroyInstance, [](XrInstance) {
        clean++;
        return XR_SUCCESS;
    });
    mock(xrDestroySpace, [](XrSpace) {
        clean++;
        return XR_SUCCESS;
    });
    std::printf("Unexpected entry: %s\n", name);
    return XR_ERROR_FUNCTION_UNSUPPORTED;
}
#undef mock
} // namespace
namespace skybox::xr {
Platform::~Platform() = default;
void Platform::load() {
    get = &::get;
}
XrVersion Platform::glVersion() const {
    return XR_MAKE_VERSION(4, 5, 0);
}
void Platform::flush() const {
    ++flushed;
}
} // namespace skybox::xr
int main() {
    skybox::VrInput swap;
    swap.moveX=.4; swap.turnY=.85; swap.throttle=.75; swap.jump=true;
    swap.grip=true; swap.map=true; swap.throttleActive=true;
    swap.aim={{.2,-.3,-.5},{-.2,.3,-1.5},true};
    double x=0.,y=0.;
    skybox::WorldPanel panel;
    panel.center={0,0,-2};
    panel.w=600; panel.h=350; panel.x=240; panel.y=100;
    panel.open=true; panel.pixel=.002; panel.title=20;
    CHECK(panel.distance(swap.aim.origin,skybox::unit(swap.aim.direction),x,y)>1. &&
          fabs(x-540)<.001 && fabs(y-275)<.001);
    auto sample=panel.point(450,175);
    CHECK(panel.distance({},skybox::unit(sample),x,y)>0. && fabs(x-450)<.001 && fabs(y-175)<.001);
    CHECK(!panel.distance({},skybox::unit({0,-1,-.1}),x,y));
    for (int scale : {1,2}) {
        panel.rail=skybox::WorldPanel::railHeight*scale;
        panel.w=600*scale;
        auto hits=[&](double dx,double dy,bool captured=false) {
            const auto target=panel.point(panel.x+.5*panel.w+dx*scale,panel.y+dy*scale);
            return panel.distance({},skybox::unit(target),x,y,captured)>0.;
        };
        CHECK(hits(0,22) && panel.onRail(x,y));
        CHECK(hits(-90,22) && hits(90,22) && hits(0,4) && hits(0,40));
        CHECK(!hits(93,22) && !hits(87,5) && !hits(0,46));
        CHECK(hits(150,22,true)); // A captured drag can cross transparent pixels.
        CHECK(hits(150,52) && !panel.onRail(x,y));
        panel.w=48*scale; // A one-slot vehicle bar still has a compact grip.
        CHECK(hits(18,22) && !hits(23,22) && !hits(18,5));
    }
    {
        using skybox::Pane;
        skybox::VrWorkspace space;
        auto& bag=space[Pane::Bag];
        bag.w=bag.h=500; bag.pixel=.001; bag.open=true;
        bag.center={0,0,-1};
        auto& map=space[Pane::Map];
        map.w=map.h=600; map.pixel=.001;
        // A closer panel spans twice the width projected at the map's depth.
        auto center=space.freeCenter(Pane::Map,{},{},2.,0.,0.);
        CHECK(std::max(fabs(center.x),fabs(center.y))>.80 && center.z==-2.);
        CHECK(bag.center.x==0. && bag.center.y==0. && bag.center.z==-1.);
        bag.center.z=1.;
        center=space.freeCenter(Pane::Map,{},{},2.,.08,.12);
        CHECK(center.x==.08 && center.y==.12 && center.z==-2.);
    }
    swap.mirrorHands();
    CHECK(swap.turnX==.4 && swap.moveY==.85 && swap.brake==.75 && swap.pack && !swap.jump &&
          swap.modifier && !swap.grip && swap.recenter && !swap.aim.tracked &&
          !swap.throttleActive && swap.brakeActive);
    swap.mirrorHands();
    CHECK(swap.moveX==.4 && swap.turnY==.85 && swap.throttle==.75 && swap.jump && swap.grip && swap.map);
    swap.aim.direction.z=1.;
    CHECK(!panel.distance(swap.aim.origin,swap.aim.direction,x,y));
    skybox::StereoFrame f;
    skybox::VrInput v;
    {
        skybox::Headset h;
        h.open(nullptr, nullptr);
        const auto& touch = bindings.at("/interaction_profiles/oculus/touch_controller");
        const auto& index = bindings.at("/interaction_profiles/valve/index_controller");
        for (const auto* profile : {&touch, &index}) {
            CHECK(profile->at("move") == "/user/hand/left/input/thumbstick");
            CHECK(profile->at("turn") == "/user/hand/right/input/thumbstick");
            CHECK(profile->at("accelerate") == "/user/hand/right/input/trigger/value");
            CHECK(profile->at("brake") == "/user/hand/left/input/trigger/value");
            CHECK(profile->at("jump") == "/user/hand/right/input/a/click");
            CHECK(profile->at("point_right") == "/user/hand/right/input/aim/pose");
            CHECK(profile->at("palm_right")=="/user/hand/right/input/grip/pose");
            CHECK(profile->at("palm_left")=="/user/hand/left/input/grip/pose");
            CHECK(profile->at("map") == "/user/hand/left/input/thumbstick/click");
            CHECK(profile->at("exit") == "/user/hand/right/input/b/click");
            CHECK(profile->at("center") == "/user/hand/right/input/thumbstick/click");
        }
        CHECK(touch.at("backpack") == "/user/hand/left/input/x/click");
        CHECK(touch.at("build") == "/user/hand/left/input/y/click");
        CHECK(index.at("backpack") == "/user/hand/left/input/a/click");
        CHECK(index.at("build") == "/user/hand/left/input/b/click");
        // Frames 2 and 3 skip rendering on a runtime request and invalid tracking.
        // Input becomes unfocused on frame 5, after the user recenters at 4.
        for (int i = 1; i <= 6; i++) {
            bool shown = h.begin(f, v);
            if (i == 2 || i == 3) {
                CHECK(!shown);
                continue;
            }
            CHECK(shown);
            CHECK(f.width == 1580 && f.height == 1700 && f.eyes[0].texture != f.eyes[1].texture);
            CHECK(fabs(f.eyes[1].offset.x - f.eyes[0].offset.x - .064) < 1.e-6);
            CHECK(f.eyes[0].projection().x > 0.);
            if (i == 1)
                CHECK(v.pack && v.jump && v.exit && v.recenter && v.up && v.build &&
                      v.aim.tracked && v.alternate.tracked && v.focused && v.throttleActive && v.brakeActive &&
                      fabs(v.moveX - .6) < .00001 && v.throttle > .4);
            if (i==1) {
                CHECK(f.hands[0].valid && f.hands[1].valid);
                CHECK(fabs(f.hands[0].wrist.x-.235)<.001 && fabs(f.hands[1].wrist.x+.30)<.001);
                CHECK(f.hands[0].curl[1]>.4 && f.hands[1].curl[1]<.01);
                CHECK(f.hands[0].axes.y.y>.999 && f.hands[0].axes.z.z>.999);
            }
            if (i == 4) {
                CHECK(f.hands[1].valid && fabs(f.hands[1].wrist.x+.235)<.001);
                for (const auto& hand:f.hands) {
                    CHECK(hand.valid && hand.axes.y.z>.999 && hand.axes.z.y<-.999);
                    CHECK(fabs(hand.wrist.y+.28)<.001 && fabs(hand.wrist.z+.406)<.001);
                }
                CHECK(v.aim.direction.z<-.999 && v.alternate.direction.z<-.999);
                CHECK(!v.pack && v.up && fabs(f.head.offset.x - .375) < .001);
                h.recenter();
            }
            if (i == 5) {
                CHECK(!f.focused && !f.hands[0].valid && !f.hands[1].valid);
                CHECK(!v.up && v.moveX == 0 && fabs(f.head.offset.x) < .00001);
            }
            h.end();
        }
        CHECK(!h.begin(f, v) && h.closing());
    }
    CHECK(begun == 6 && ended == 6 && submitted == 4 && flushed == 4 && released == 8 && clean == 13 &&
          paused == 1 && entered == 1);
    std::printf("Six paced frames, four stereo submissions, two empty submissions, controller focus and "
                "recenter, eight released eyes, thirteen handles cleaned.\n");
    // Losing the right eye must release the left and close the partial frame.
    frame = state = 0;
    throwSecond = true;
    try {
        skybox::Headset h;
        h.open(nullptr, nullptr);
        h.begin(f, v);
        CHECK(false);
    } catch (const std::exception& e) {
        CHECK(std::strstr(e.what(), "eye acquisition") != nullptr);
    }
    CHECK(acquired == released && begun == ended && clean == 24);
    std::printf("Error cleanup passed.\n");
}
