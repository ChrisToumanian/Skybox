#include "renderer.hpp"
#include "skew.hpp"
#include "basin.hpp"
#include "venue.hpp"
#include "car_entry.hpp"
#include "wheels.hpp"
#include "gamepad.hpp"
#include "xr.hpp"
#include "avatar_rig.hpp"
#include "avatar_motion.hpp"
#include "wildlife_view.hpp"
#include "seating.hpp"
#include "ocean.hpp"
#include "doors.hpp"
#include "visuals.hpp"
#include "sound.hpp"
#include "voice.hpp"
#include "mammal_mesh.hpp"
#include "fish_mesh.hpp"
#include "fauna_mesh.hpp"
#include <windowsx.h>
#include <shellapi.h>
#include <chrono>
#include <deque>
#include <map>
#include <fstream>
#include <sstream>
#include <thread>
#include <memory>
#include <optional>
#include <stdexcept>
#include <unordered_map>

namespace skybox {
using Clock = std::chrono::steady_clock;
static double now() {
    return std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
}

struct Window {
    HWND hwnd = nullptr;
    HDC dc = nullptr;
    HGLRC context = nullptr;
    int w = 1440, h = 864;
    bool captured = false, full = false;
    RECT previous{};
    void resize() {
        RECT r;
        GetClientRect(hwnd, &r);
        w = std::max(1L, r.right);
        h = std::max(1L, r.bottom);
        if (captured)
            clip();
    }
    void clip() {
        RECT r;
        GetClientRect(hwnd, &r);
        MapWindowPoints(hwnd, nullptr, reinterpret_cast<POINT*>(&r), 2);
        ClipCursor(&r);
    }
    void capture(bool on) {
        if (on == captured)
            return;
        captured = on;
        if (on) {
            clip();
            ShowCursor(FALSE);
        } else {
            ClipCursor(nullptr);
            ShowCursor(TRUE);
        }
    }
    void fullscreen() {
        if (!full) {
            GetWindowRect(hwnd, &previous);
            MONITORINFO info{};
            info.cbSize = sizeof info;
            GetMonitorInfo(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &info);
            auto r = info.rcMonitor;
            SetWindowLongPtr(hwnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
            SetWindowPos(hwnd, HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top,
                         SWP_FRAMECHANGED);
        } else {
            SetWindowLongPtr(hwnd, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
            SetWindowPos(hwnd, nullptr, previous.left, previous.top, previous.right - previous.left,
                         previous.bottom - previous.top, SWP_FRAMECHANGED | SWP_NOZORDER);
        }
        full = !full;
    }
    void open(HINSTANCE instance, WNDPROC handler, void* owner, bool hidden) {
        WNDCLASS wc{};
        wc.style = CS_OWNDC | CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = handler;
        wc.hInstance = instance;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.lpszClassName = L"Skybox";
        wc.hIcon = LoadIcon(instance, MAKEINTRESOURCE(101));
        RegisterClass(&wc);
        int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
        if (!hidden) {
            w = std::min(w, sw - 72);
            h = std::min(h, sh - 125);
        }
        RECT r{0, 0, w, h};
        // A framed window is clamped to the monitor's working height by
        // Windows, which changes the aspect ratio of tall gallery captures.
        DWORD style=hidden ? WS_POPUP : WS_OVERLAPPEDWINDOW;
        AdjustWindowRect(&r, style, FALSE);
        hwnd = CreateWindow(wc.lpszClassName, L"Skybox", style, (sw - w) / 2,
                            std::max(0, (sh - h - 54) / 2), r.right - r.left, r.bottom - r.top, nullptr,
                            nullptr, instance, owner);
        if (!hwnd)
            throw std::runtime_error("Window creation failed");
        dc = GetDC(hwnd);
        PIXELFORMATDESCRIPTOR fmt{};
        fmt.nSize = sizeof fmt;
        fmt.nVersion = 1;
        fmt.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
        fmt.iPixelType = PFD_TYPE_RGBA;
        fmt.cColorBits = 32;
        fmt.cDepthBits = 24;
        int pixel = ChoosePixelFormat(dc, &fmt);
        if (!pixel || !SetPixelFormat(dc, pixel, &fmt))
            throw std::runtime_error("No OpenGL pixel format");
        context = wglCreateContext(dc);
        if (!context || !wglMakeCurrent(dc, context))
            throw std::runtime_error("OpenGL is unavailable");
        gl::start();
        if (!hidden) {
            RAWINPUTDEVICE rid{1, 2, 0, hwnd};
            if (!RegisterRawInputDevices(&rid, 1, sizeof rid))
                throw std::runtime_error("Mouse input failed");
            ShowWindow(hwnd, SW_SHOW);
            UpdateWindow(hwnd);
        }
        resize();
    }
    ~Window() {
        capture(false);
        if (context) {
            wglMakeCurrent(nullptr, nullptr);
            wglDeleteContext(context);
        }
        if (dc)
            ReleaseDC(hwnd, dc);
        if (hwnd)
            DestroyWindow(hwnd);
    }
};

// Each running window owns a different profile. Windows releases the lock
// even after a crash. The next launch reuses the lowest available number.
class ProfileSlot {
    HANDLE lock = INVALID_HANDLE_VALUE;

public:
    fs::path shared;
    fs::path acquire() {
        for (int i = 1; i <= 64; ++i) {
            std::string name = i == 1 ? "profile" : "profile-" + std::to_string(i);
            auto guard = home() / (name + ".lock");
            lock = CreateFileW(guard.c_str(), GENERIC_WRITE | DELETE, 0, nullptr, OPEN_ALWAYS,
                               FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_TEMPORARY |
                                   FILE_FLAG_DELETE_ON_CLOSE, nullptr);
            if (lock != INVALID_HANDLE_VALUE) {
                auto profilePath=home()/(name+".txt");
                auto oldPath=home().parent_path()/"world"/(name+".txt");
                if (!fs::exists(profilePath) && fs::is_regular_file(oldPath))
                    fs::copy_file(oldPath,profilePath,fs::copy_options::skip_existing);
                // A fresh portable installation can inherit the same window's
                // settings. An existing or explicitly copied profile always wins.
                wchar_t local[32768];
                auto length = GetEnvironmentVariableW(L"LOCALAPPDATA", local, DWORD(std::size(local)));
                if (length && length < std::size(local))
                    shared = fs::path(local) / "Skybox" / "Profiles" / (name + ".txt");
                return profilePath;
            }
            auto error = GetLastError();
            if (error != ERROR_SHARING_VIOLATION && error != ERROR_ACCESS_DENIED)
                break;
        }
        throw std::runtime_error("Cannot reserve a player profile. Check that engine is writable.");
    }
    static bool store(const fs::path& path, const std::string& contents) {
        auto temporary = path;
        temporary += "." + std::to_string(GetCurrentProcessId()) + ".tmp";
        std::ofstream file(temporary);
        file << contents;
        file.close();
        if (file && MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING))
            return true;
        DeleteFileW(temporary.c_str());
        return false;
    }
    ~ProfileSlot() {
        if (lock != INVALID_HANDLE_VALUE)
            CloseHandle(lock);
    }
};

class Game {
    Window win;
    Sound sound;
    std::array<std::string,2> audioDevices{"Default","Default"};
    bool outputFallback = false;
    std::unique_ptr<Renderer> renderer;
    std::unique_ptr<Headset> headset;
    StereoFrame stereo;
    VrInput vr;
    VrOptions vrOptions;
    bool preferVR=false, pendingVR=false, vrModeEdited=false;
    int desktopZoom=followSteps;
    double desktopPitch=0.;
    bool presenting=false,turnHeld=false;
    AvatarRig rig;
    bool motionCapable=false, styleCapable=false;
    std::array<bool,materialCount> grabbable{};
    double nextMotion=0.;
    double snapYaw=0.;
    uint32_t lastMount=0;
    Planet planet;
    Blocks blocks;
    // The simulation needs a contiguous vector. Index it by stable server ID
    // so a packet full of additions or evictions costs one lookup per object.
    using ObjectRows = std::unordered_map<uint32_t, size_t>;
    ObjectRows blockRows;
    // Keep authoritative positions for picking and collision. Ease only the
    // rendered position of a loose hull between the host's 65 ms updates.
    struct HullSample { Vec start; double time; };
    std::unordered_map<uint32_t,HullSample> rolling;
    struct Landing {
        Blocks pieces;
        ObjectRows rows;
    };
    std::optional<Landing> arrivingRegion;
    bool regionReady = false, objectsDirty = false;
    void clearRegion() {
        blocks.clear();
        blockRows.clear();
        rolling.clear();
        arrivingRegion.reset();
        regionReady = objectsDirty = false;
    }
    View view;
    std::optional<SkewCamera> skew;
    // The detached camera may visit other seeded landscapes without moving
    // the avatar or mutating its network simulation until a landing is chosen.
    std::optional<Planet> visiting;
    double gasDive=-1.;
    const Planet& cameraPlanet() const {return visiting ? *visiting : planet;}
    bool slewing() const { return skew && ui.scene() && !ui.menu() && !ui.chatting; }
    std::optional<Vec> landingPoint() const {
        if (!slewing() || !ui.canTeleport || (legacyHello && visiting) || gasDive>=0.) return {};
        const auto& p=cameraPlanet();
        constexpr double range=152.4;
        if(skew->eye.length()>p.radius+p.altitudeLimit()+range) return {};
        const auto point=pickSurface(p,{},skew->eye,skew->viewAxes().z*-1.,range);
        if(!point.valid || (point.point-skew->eye).length()>range ||
           (p.ocean && point.point.length()<p.radius-.1)) return {};
        return unit(point.point);
    }
    void landCamera(double x,double y) {
        if(!net) return;
        if(visiting) net->sendLine("ORBIT",visiting->systemSeed,visiting->bodyIndex,x,y);
        else net->sendLine("TELEPORT",x,y);
    }
    void flyCamera(double dt) {
        if(!slewing()) return;
        const auto& p=cameraPlanet();
        const double time=view.seconds;
        auto down=[&](int key){ return skew->held[ui.physical(key)]; };
        // Cancel the spinning surface frame in deep space so a world
        // remains in the sights on a long flight. No horizon correction.
        if(gasDive<0. && skew->attitude && p.dayMinutes>0. && p.bodyIndex!=1) {
            const auto band=orbitBand(p);
            const auto frame=skew->viewAxes();
            const double amount=smooth(band.end,band.end+p.radius,skew->eye.length()-p.radius);
            const double a=.4*solarRad*std::min(dt,.2)*amount/p.dayMinutes;
            auto spin=[&](Vec v){return Vec{cos(a)*v.x-sin(a)*v.z,v.y,sin(a)*v.x+cos(a)*v.z};};
            skew->eye=spin(skew->eye);
            skew->axes=orient(unit(skew->eye),spin(skew->axes.x));
            skew->setViewAxes({spin(frame.x),spin(frame.y),spin(frame.z)});
        }
        if (gasDive<0.)
            skew->move(p,time,dt,down('W')-down('S'),down('D')-down('A'),
                       down(VK_SPACE)-down(VK_CONTROL),down(VK_SHIFT),down('E')-down('Q'));
        const auto sys=solarSystem(p,time);
        const auto& gas=sys.giant;
        if(gasDive>=0.) {
            const double diveTime=std::max(0.,now()-gasDive);
            const Vec back=unit(gas.center)*-1.;
            skew->eye=(gas.center+back*(gas.radius*gasDiveRange(diveTime)))*p.radius;
            skew->axes=northFrame(unit(skew->eye));
            Vec x=unit(cross({0.,1.,0.},back));
            skew->setViewAxes({x,cross(back,x),back});
        }
        const Vec eye=skew->eye/p.radius;
        if ((eye-gas.center).length()<=gas.radius*gasRespawn) {
            if(net && !legacyHello) net->sendLine("ORBIT",p.bodyIndex ? p.systemSeed : p.seed,gas.index);
            toggleSkew();
            return;
        }
        // Enter a neighbouring sphere's frame well above its cloud shell.
        // Rotation is transferred with the eye, including any accumulated roll.
        for(int i=0;i<=sys.count;++i) {
            const auto& body=sys.other(i);
            if(body.kind==2 || (eye-body.center).length()>body.radius*3.6) continue;
            const Frame camera=skew->viewAxes();
            const auto target=body.index==planet.bodyIndex ? planet : bodyPlanet(planet,body.index);
            skew->eye=body.axes.local(eye-body.center)*p.radius;
            skew->axes=northFrame(unit(skew->eye));
            skew->setViewAxes({body.axes.local(camera.x),body.axes.local(camera.y),body.axes.local(camera.z)});
            if(body.index==planet.bodyIndex) visiting.reset();
            else visiting=target;
            Body anchor{skew->axes,skew->axes.y*target.radius};
            renderer->reset(target,anchor,visiting ? emptySurface : blocks);
            break;
        }
    }
    const Blocks emptySurface{};
    WildlifeView wildlife;
    bool wildCapable=false,analogCapable=false,adminCapable=false;
    bool terrainCapable=false;
    Vec previousFoot;
    UiState ui;
    Visuals visuals;
    size_t iconBytes = 0;
    int iconSlot = 0;
    bool previewsRequested=false, previewsReady=false, fullCatalogProbe=false;
    std::vector<std::pair<int,int>> survey;
    void requestPreviews() {
        if (!previewsRequested) net->sendLine("PREVIEWS");
        previewsRequested=true;
    }
    void requestInventory() {
        if (!ui.inWorld || ui.page==Page::Connecting) return;
        if (ui.catalog() || ui.toolsOpen || fullCatalogProbe) requestPreviews();
        for (int item : ui.shortcuts) if (item>0 && item<=materialCount) {
            requestPreviews();
            visuals.need(*net,renderer->furniture,item-1);
        }
        if (fullCatalogProbe || ui.catalog())
            for (int slot=tv;slot<materialCount;++slot)
                if (fullCatalogProbe || UiState::materialTab(slot)==ui.category)
                    visuals.need(*net,renderer->furniture,slot);
    }
    std::string sessionName;
    std::unique_ptr<Channel> net;
    std::future<std::unique_ptr<Channel>> connecting;
    bool keys[256]{}, quit = false, welcome = false, testing = false;
    enum class Photo { Off, Frame, Scene };
    Photo snap = Photo::Off;
    double elapsed = 0, packetTime = 0, pingTime = 0, notice = 0;
    double epoch = now(), lastLook = 0;
    bool checkFloor = true;
    bool jumpPressed = false;
    uint32_t boatId = 0;
    CarEntry carEntry;
    std::vector<std::string> landmarks;
    show::Director director;
    void dance(int style) {
        if (!net || (style && (boatId || restGoal || ui.flying || view.body.swimming(planet)))) return;
        if (style && !show::hasPad()) {
            chatLine(L"",L"This server needs the Dance Emotes pack.");
            return;
        }
        if (style) { setFlashlight(false); finishMiddleWalk(); }
        view.self.dance=style;
        net->sendLine("DANCE",style);
    }
    int restGoal = 0;
    void rest(int goal,uint32_t seat=0) {
        if (boatId || goal==restGoal) return;
        if (goal && view.self.dance) dance(0);
        if (goal) {
            if ((ui.flying && !seat) || view.body.swimming(planet) || view.body.velocity.length2()>.001) return;
            if (seat && ui.flying) ui.flying=false;
            setFlashlight(false);
            finishMiddleWalk();
        }
        restGoal=goal;
        view.self.seatId=goal==1 ? nearbySeat(view.body.foot,blocks,seat).id : 0;
        if (net) {
            if (view.self.seatId) net->sendLine("REST",goal,view.self.seatId);
            else net->sendLine("REST",goal);
        }
    }
    struct Remote {
        Visitor shown, target;
        AvatarMotion motion;
        double motionTime=0.;
        CarEntry entry;
        Vec velocity{}; // Estimated between network snapshots for swim poses.
        double received = 0;
    };
    std::map<uint32_t, Remote> nearby;
    double cell = 1, reach = 7;
    uint32_t sequence = 0;
    std::deque<Motion> pending;
    double pickYaw = 0, pickPitch = 0;
    std::optional<Vec> pickOffset;
    bool cameraBuild=false;
    bool turning = false, scrolling = false;
    UINT cameraButton = 0;
    HCURSOR handHover = nullptr;
    bool targetedRemove = false, canTurn = false, canUndo = false;
    uint32_t strokeId = 0;
    bool brushing = false;
    double nextDab = 0, lastBrushRadius = 0;
    Vec brushDirection{}, brushRay{}, brushFoot{}, lastBrushDirection{};
    std::optional<Vec> brushRock;
    std::optional<int> bearing;
    int turnWheel = 0;
    struct BuildPick {
        uint32_t object = 0;
        double yaw = 0, pitch = 0;
        Vec point{};
        explicit operator bool() const { return object!=0; }
        bool same(const BuildPick& other) const {
            return *this && object==other.object;
        }
    } pressedBuild;
    int pressedSeat = 0;
    bool braking = false;
    Gamepad gamepad;
    VehiclePad pad;
    double steering() const {
        int digital=keys[ui.physical('D')]-keys[ui.physical('A')];
        return digital ? digital : analogCapable ? pad.steer : std::round(pad.steer);
    }
    double driveInput() const {
        int digital=forwardInput();
        const double analog=pad.throttle-pad.brake;
        return digital ? digital : analogCapable ? analog : std::round(analog);
    }
    void vehicleZoom(int steps) {
        if (!steps || !zoomSteps) {
            view.yaw=orbit=0.;
            view.pitch=steps ? -.235 : -.15;
        }
        zoomSteps=steps;
        updateCamera(1.);
        syncCursor();
    }
    uint32_t pressedObject = 0;
    LPARAM objectDown = 0;
    int turnX = 0, turnY = 0;
    double orbit = 0;
    struct KeyboardTurn {
        int direction = 0;
        double held = 0;
        double step(int side) {
            if (side != direction) held = 0;
            direction = side;
            if (!side) return 0.;
            // A tap makes a fine adjustment. Only a sustained press reaches
            // full speed. Release stops immediately, reversal starts gently.
            constexpr double ramp = .22, radians = 3.14159265359 / 180.;
            double speed = mix(24., 72., smooth(0., ramp, held + .5*tick));
            held = std::min(ramp, held + tick);
            return side * speed * radians * tick;
        }
    } keyTurn;
    struct MiddleWalk {
        bool held = false, latched = false, dragged = false;
        int dragX = 0, dragY = 0;
        DWORD pressedAt = 0;
        LPARAM pressedPoint = 0;
        bool active() const { return held || latched; }
        void motion(int dx, int dy) {
            if (!held || dragged) return;
            dragX += dx;
            dragY += dy;
            dragged = std::abs(dragX)>3 || std::abs(dragY)>3;
        }
    } middleWalk;
    bool sprintInput() const {
        return keys[ui.physical(VK_SHIFT)] || (middleWalk.latched && !middleWalk.held) ||
               (presenting && vr.modifier && ui.page==Page::Play && !ui.menu());
    }
    bool strafing() const {
        return ui.firstPerson || cameraButton == WM_RBUTTONDOWN || (!cameraButton && middleWalk.dragged);
    }
    int forwardInput() const {
        return int(middleWalk.active() || keys[ui.physical('W')]) - keys[ui.physical('S')];
    }
    void finishMiddleWalk(bool tap = false) {
        const bool release = middleWalk.held && !cameraButton && ui.drag < 0;
        const bool latch = tap && !middleWalk.dragged && !middleWalk.latched;
        middleWalk = {};
        middleWalk.latched = latch;
        if (release && GetCapture() == win.hwnd) ReleaseCapture();
    }
    double facing() const { return view.yaw - orbit; }
    double gazeYaw() const {
        return view.self.driving && !view.self.vehicleSeat ? view.yaw : facing();
    }
    static constexpr int followSteps = 4;
    int wheel = 0, zoomSteps = followSteps;
    double zoom = 0, stride = 0, walking = 0;
    // Resolve the surface under the boots in the local tangent frame.
    // Distance-based sampling keeps stationary cameras and menus cheap.
    Vec lastStance{}, supportNormal{};
    Vec footing(const Body& body) {
        const Vec up = body.axes.y;
        if (ui.flying || body.swimming(planet)) return up;
        if ((body.foot-lastStance).length2() < .0081 && supportNormal.length2() > .5)
            return supportNormal;
        lastStance = body.foot;
        return supportNormal=surfaceNormal(body);
    }
    Vec surfaceNormal(const Body& body) {
        const Vec up=body.axes.y;
        double radius = body.foot.length();
        double floor = walkRadius(planet,up);
        // Honor platforms independently of the hillside beneath them.
        if (fabs(radius-floor) > .09) return up;
        auto grade = [&](Vec v) {
            double a = walkRadius(planet,unit(body.foot+v*.237)) - floor;
            double b = walkRadius(planet,unit(body.foot-v*.237)) - floor;
            // A drop on just one side is a ledge, not a continuous slope.
            return (a*b > .001 || fabs(a+b) > .183) ? 0. : std::clamp((a-b)/.474,-1.55,1.55);
        };
        return unit(up-body.axes.x*grade(body.axes.x)-body.axes.z*grade(body.axes.z));
    }
    void updateSwimPose(Visitor& v, Vec velocity, bool active, double dt) {
        const double w = 1. - exp(-17.*dt);
        v.swim = mix(v.swim, active ? 1. : 0., w);
        if (!active && v.swim < .001) v.swim = 0.;
        if (!v.swim) return;
        v.waterDepth = planet.radius - v.foot.length();
        Vec up = unit(v.foot);
        double rise = dot(velocity, up);
        double inclination = atan2(rise, std::max(.30, (velocity - up*rise).length()));
        v.swimPitch = mix(v.swimPitch, active ? inclination * v.movement : 0., w);
        v.stroke = fmod(v.stroke + dt*(3.1 + 1.6*v.movement + 1.5*v.sprint), 6.28318530718);
    }
    void updateOutfitPose(double dt) {
        auto& v=view.self;
        const auto& b=view.body;
        const bool onLand=!boatId && !ui.flying && !b.swimming(planet);
        const bool inAir=onLand && b.velocity.length2()>.001;
        const double w=1.-exp(-14.*dt);
        Vec slope=footing(b);
        if (v.groundNormal.length2()<.5 || (v.foot-b.foot).length2()>4.) v.groundNormal=slope;
        v.groundNormal=unit(v.groundNormal+(slope-v.groundNormal)*w);
        v.lift=onLand ? dot(b.velocity,b.axes.y) : 0.;
        v.air=mix(v.air,inAir ? 1. : 0.,w);
        v.sprint=mix(v.sprint,walking*double(sprintInput()),w);
        double side=strafing() ? keys[ui.physical('D')]-keys[ui.physical('A')] : 0.;
        double forward=forwardInput();
        double length=std::hypot(side,forward);
        if(length>0.) {
            v.strafe=mix(v.strafe,side/length,w);
            v.advance=mix(v.advance,forward/length,w);
        }
        v.foot=b.foot;
        v.forward=b.axes.forward(gazeYaw(),view.pitch);
        v.stride=stride;
        v.name=sessionName;
        v.outfit=ui.outfit;
        v.wardrobe=ui.wardrobe;
        v.look=ui.look;
        v.movement=walking;
        updateSwimPose(v,b.velocity,!boatId && !ui.flying && b.swimming(planet),dt);
    }
    void updateCamera(double dt) {
        double target = zoomSteps ? std::min(24., 2.8*std::pow(1.22,zoomSteps-1)) : 0.;
        if (boatId && !zoomSteps) {
            zoom=0.;
            view.cameraOffset={};
            updateOutfitPose(dt);
            return;
        }
        if (view.self.driving) {
            const double speed=view.body.velocity.length();
            target=std::min(24.,std::max(5.7*std::max(1.,view.self.vehicleScale),target+1.47)+.075*speed);
            if (!cameraButton && !middleWalk.dragged && !pad.lookX && !pad.lookY && speed>1.) {
                view.yaw=std::remainder(view.yaw,6.28318530718)*exp(-3.8*dt);
                orbit=0.;
                view.pitch=mix(view.pitch,-.235,1.-exp(-2.4*dt));
            }
        }
        const auto& body = view.body;
        Vec forward = body.axes.forward(view.yaw,view.pitch);
        Vec right = body.axes.world({cos(view.yaw),0,sin(view.yaw)});
        Vec back = unit(cross(right,forward)*(view.self.driving ? .087 : .10) - forward);
        double desired = mix(zoom,target,1-std::exp(-14*dt));
        if (std::abs(desired-target) < .01) desired = target;
        zoom = cameraRoom(planet,blocks,view.pivot(),back,desired,boatId);
        view.cameraOffset = zoom >= .85 ? back*zoom : Vec{};
        updateOutfitPose(dt);
    }
    uint32_t continueId = 0;
    std::deque<EditTool> previewHistory;
    uint32_t awaitingEdit = 0;
    void finishSubmittedEdit(uint32_t id=0) {
        if (!awaitingEdit || (id && awaitingEdit!=id)) return;
        if (renderer->editing.id==awaitingEdit) {
            renderer->editing={};
            renderer->changed(blocks);
        }
        awaitingEdit=0;
    }
    void clearPreview() {
        view.hit = {};
        view.fade = 0;
        view.brushCenter.reset();
    }
    void releaseControls() {
        std::fill_n(keys, 256, false);
        if (skew) skew->held.fill(false);
        keyTurn = {};
        middleWalk = {};
        win.capture(false);
        wheel = turnWheel = 0;
        ui.edit.shiftDown = false;
        jumpPressed = false;
        drop();
        clearPreview();
        ui.hover = 0;
    }
    void clearInput() {
        if (ui.floatingSettings) {
            ui.floatingSettings=ui.graphicsPage=ui.audioPage=ui.keyPage=ui.vrPage=false;
            ui.naming=ui.editing=ui.selectAll=false;
            ui.picking=ui.dropdown=-1;
        }
        ui.vrTyping=false;
        finishSubmittedEdit();
        releaseControls();
        ui.chatting = false;
        ui.chatScroll = 0;
        ui.chatInput.clear();
        ++ui.chatRevision;
        continueId = 0;
        if (!ui.floatingMap) ui.targetMap = false;
    }
    void syncCursor() {
        ui.firstPerson = zoomSteps == 0;
        if (testing) return;
        bool lock = !ui.welcomeControls && !headset && (slewing() || (ui.firstPerson && ui.page == Page::Play && !ui.menu() && !ui.chatting)) &&
                    GetForegroundWindow() == win.hwnd;
        if (win.captured == lock) return;
        win.capture(lock);
        if (!lock && GetForegroundWindow() == win.hwnd) {
            POINT p{win.w / 2, win.h / 2};
            ClientToScreen(win.hwnd, &p);
            SetCursorPos(p.x, p.y);
            pointer(win.w / 2, win.h / 2);
        }
    }
    void play() {
        clearInput();
        ui.page = ui.toolsOpen ? Page::Build : Page::Play;
        syncCursor();
    }
    void toggleSkew() {
        if (skew) {
            skew.reset();
            gasDive=-1.;
            if(visiting) {
                visiting.reset();
                renderer->reset(planet,view.body,blocks);
            }
        } else {
            if (!ui.admin || !ui.inWorld || headset || arrivingRegion) return;
            director.selected=0;
            skew.emplace(view.pivot(),view.body.axes,view.yaw,view.pitch);
        }
        resetStorm();
        releaseControls();
        syncCursor();
    }
    ProfileSlot profileSlot;
    fs::path profile;
    std::string lastServer;
    std::vector<std::string> controlsSeen;
    bool atlasProbe=false;
    std::string controlsKey() const {
        std::string key=ui.address;
        const auto colon=key.find(':');
        const int port=colon==std::string::npos ? 25565 : std::stoi(key.substr(colon+1));
        key=key.substr(0,colon)+":"+std::to_string(port)+"/"+ui.player;
        for (char& c:key) if (c>='A' && c<='Z') c=char(c-'A'+'a');
        return key;
    }
    bool firstVisit() const {
        return std::find(controlsSeen.begin(),controlsSeen.end(),controlsKey())==controlsSeen.end();
    }
    void dismissControls() {
        controlsSeen.push_back(controlsKey());
        ui.welcomeControls=false;
        ui.hover=None;
        ui.space[Pane::Help].open=false;
        clearInput();
        syncCursor();
        if (!saveProfile()) reportFailure("Could not remember the controls guide.");
    }
    int preferredZoom = followSteps;
    bool preferFullscreen = false, preferSnap = false;
    double saveViewAt = 0.;
    void loadProfile() {
        controlsSeen.clear();
        auto source = profile;
        if (!fs::exists(profile) && !profileSlot.shared.empty())
            source = profileSlot.shared;
        std::ifstream file(source);
        std::string option;
        if (!std::getline(file, ui.player) || (!ui.player.empty() && !validName(ui.player))) {
            if (!ui.player.empty() || !fs::exists(source))
                ui.player =
                    "Walker" +
                    std::to_string(hash32(GetTickCount() ^ GetCurrentProcessId()) % 90000 + 10000);
        }
        if (std::getline(file, option))
            ui.showTags = option != "hide_names";
        int value;
        if (file >> value)
            ui.aa = std::clamp(value, 0, 2);
        for (int& slot : ui.hands)
            if (file >> value && (value == -1 || (value >= 1 && value <= materialCount)))
                slot = value;

        if (file >> value && value >= 0 && value < 128)
            ui.outfit = value;
        if (file >> value && (value == 0 || value == 1))
            ui.hasFlashlight = value != 0;
        // The first entry in legacy profiles was the old B shortcut.
        // The Tab and M slots now control building and the world map.
        std::string format;
        if (!(file >> format)) return;
        // Older outfits included the backpack in the jacket mesh.
        if (format != "keys3" && format != "keys4") {
            if (ui.outfit & 4) ui.outfit |= 64;
            if (format != "keys2" && format.find_first_not_of("0123456789") != std::string::npos) return;
        }
        KeySet loaded{};
        for (size_t i = 0; i < loaded.size(); ++i) {
            if (!(file >> loaded[i])) {
                if (i != loaded.size() - 1)
                    return;
                loaded[i] = 'Y';
                while (std::find(loaded.begin(), loaded.begin() + i, loaded[i]) != loaded.begin() + i)
                    loaded[i] = loaded[i] == 'Z' ? 'A' : loaded[i] + 1;
            }
            if (!bindable(loaded[i]) ||
                std::find(loaded.begin(), loaded.begin() + i, loaded[i]) != loaded.begin() + i)
                return;
        }
        if (format != "keys4") {
            // Don't silently turn a custom hide-players key into a live mic.
            // Restore V for voice once, keeping the rest of the layout intact.
            const auto mic = loaded.begin() + (std::find(defaultKeys.begin(),defaultKeys.end(),'V') - defaultKeys.begin());
            auto previous = std::find(loaded.begin(),loaded.end(),'V');
            if (previous != loaded.end()) std::iter_swap(previous,mic);
            else *mic = 'V';
        }
        ui.bindings = loaded;
        if (file >> format && (format == "actions" || format == "actions2" || format == "actions3" || format == "actions4" || format == "actions5")) {
            auto slots = ui.shortcuts;
            for (auto& item : slots)
                if (!(file >> item) || item < 0 || item > lastItem) return;
            // Inventory shortcuts follow the last material slot in each release.
            const int previous = format=="actions" ? 64 : format=="actions2" ? 96 : format=="actions3" ? 128 : format=="actions4" ? 192 : materialCount;
            for (auto& item : slots) {
                if (item>previous) item+=materialCount-previous;
                if (item>lastItem) return;
            }
            ui.shortcuts = slots;
            // Optional records are independent so an older or damaged setting
            // cannot prevent subsequent preferences from loading.
            while (std::getline(file, option)) {
                std::istringstream row(option);
                if (!(row >> format)) continue;
                if (format == "wardrobe") {
                    uint32_t choice;
                    if (row >> choice && choice <= wardrobeMask) ui.wardrobe = choice;
                } else if (format == "appearance") {
                    Appearance saved;
                    if (row >> saved.bodyType >> saved.skinTone >> saved.hairColor && saved.valid()) ui.look=saved;
                } else if (format == "openxr") {
                    VrOptions stored;
                    bool enabled;
                    if (row >> enabled >> stored.leftHanded >> stored.turnDegrees >> stored.smoothing && stored.valid()) {
                        preferVR = enabled;
                        vrOptions = stored;
                    }
                } else if (format == "audio") {
                    std::string mic, out;
                    if (row >> std::quoted(mic) >> std::quoted(out) && !mic.empty() && !out.empty())
                        audioDevices = {mic, out};
                } else if (format == "controls_seen") {
                    std::string key;
                    if (row>>std::quoted(key) && key.size()<=288 && !key.empty())
                        controlsSeen.push_back(key);
                } else if (format == "server") {
                    std::string address;
                    if (row >> address && address.size() <= 259 && validAddress(address))
                        lastServer = address;
                } else if (format == "vegetation" || format == "vegetation2") {
                    int ground,trees;
                    if (row >> ground >> trees) {
                        // Move legacy defaults to the middle, preserving custom values.
                        auto setting=[&](int value) {
                            return format=="vegetation" && value==100 ? UiState::vegetationDefault :
                                   std::clamp(value,0,UiState::vegetationMax);
                        };
                        ui.groundDensity=setting(ground);
                        ui.treeVisibility=setting(trees);
                    }
                } else if (format == "view" || format == "view2") {
                    int steps;
                    bool full, radar, snapGrid;
                    double radius;
                    if (!(row >> full)) continue;
                    // Discard the old avatar visibility flag, including saved "hidden".
                    if (format == "view") {
                        bool ignored;
                        if (!(row >> ignored)) continue;
                    }
                    if (row >> radar >> snapGrid >> steps >> radius &&
                        steps >= 0 && steps <= 12 && radius >= minBrushRadius && radius <= maxBrushRadius) {
                        preferFullscreen = full;
                        ui.radar = radar;
                        preferSnap = snapGrid;
                        preferredZoom = steps;
                        ui.brushRadius = radius;
                    }
                }
            }
        }
    }
    bool saveProfile() {
        std::ostringstream file;
        file << ui.player << '\n' << (ui.showTags ? "show_names" : "hide_names") << '\n';
        file << ui.aa;
        for (auto index : ui.hands)
            file << ' ' << index;
        file << ' ' << ui.outfit << ' ' << ui.hasFlashlight;
        file << " keys4";
        for (auto code : ui.bindings)
            file << ' ' << code;
        file << "\nactions5";
        for (auto item : ui.shortcuts) file << ' ' << item;
        file << "\nwardrobe " << ui.wardrobe;
        file << "\nappearance " << ui.look.bodyType << ' ' << ui.look.skinTone << ' ' << ui.look.hairColor;
        file << "\nopenxr " << preferVR << ' ' << vrOptions.leftHanded << ' '
             << vrOptions.turnDegrees << ' ' << vrOptions.smoothing;
        file << "\naudio " << std::quoted(audioDevices[0]) << ' ' << std::quoted(audioDevices[1]);
        for (const auto& key:controlsSeen) file << "\ncontrols_seen " << std::quoted(key);
        if (!lastServer.empty()) file << "\nserver " << lastServer;
        file << "\nvegetation2 " << ui.groundDensity << ' ' << ui.treeVisibility;
        file << "\nview2 " << preferFullscreen << ' ' << ui.radar << ' '
             << preferSnap << ' ' << preferredZoom << ' ' << ui.brushRadius;
        file << '\n';
        saveViewAt = 0.;
        auto contents = file.str();
        if (!ProfileSlot::store(profile, contents)) return false;
        if (!profileSlot.shared.empty()) {
            std::error_code error;
            fs::create_directories(profileSlot.shared.parent_path(), error);
            if (!error) ProfileSlot::store(profileSlot.shared, contents);
        }
        return true;
    }
    void menu(const std::string& problem = "") {
        skew.reset(); visiting.reset(); gasDive=-1.;
        atlasCapable=false;
        mapBatch={};
        resetMap();
        clearInput();
        sound.microphone({},false);
        sound.silenceVoices();
        net.reset();
        zoomSteps = headset ? 0 : preferredZoom;
        ui.toolsOpen = false;
        pendingEnvironment = false;
        nextAdmin = 0;
        orbit = zoom = stride = walking = 0;
        lastStance = supportNormal = {};
        transition = 0;
        updatingTools = false;
        clearRegion();
        pending.clear();
        sequence = 0;
        view = {};
        director={};
        carEntry={};
        boatId = 0;
        restGoal = 0;
        resetStorm();
        planet = {};
        terrainCapable=false;
        epoch = now();
        nearby.clear();
        renderer->newGarden();
        renderer->model.clear();
        renderer->furniture.clear();
        assets = {};
        visuals = {};
        previewsRequested=previewsReady=false;
        survey.clear();
        spawnCommand=false;
        iconBytes=0;
        for (int i=0;i<materialCount;++i) renderer->ui.loadIcon(i,{});
        auto hands = ui.hands;
        auto shortcuts = ui.shortcuts;
        bool flashlight = ui.hasFlashlight;
        auto bindings = ui.bindings;
        int outfit = ui.outfit;
        auto wardrobe = ui.wardrobe;
        auto look = ui.look;
        int aa = ui.aa;
        const int ground=ui.groundDensity, trees=ui.treeVisibility;
        bool showTags = ui.showTags;
        auto player = ui.player;
        auto address = ui.address;
        bool radar = ui.radar;
        double brushRadius = ui.brushRadius;
        ui = {};
        ui.radar = radar;
        ui.brushRadius = brushRadius;
        ui.vrActive=bool(headset);
        ui.hands = hands;
        ui.shortcuts = shortcuts;
        ui.hasFlashlight = flashlight;
        ui.outfit = outfit;
        ui.wardrobe = wardrobe;
        ui.look = look;
        ui.bindings = bindings;
        ui.aa = aa;
        ui.groundDensity=ground;
        ui.treeVisibility=trees;
        ui.address = address;
        ui.player = player;
        ui.showTags = showTags;
        ui.message = problem;
        planet.weather = 1;
        view.body = destination(planet, Region::Island);
        planet.hour = wrapHour(6.55 + atan2(view.body.foot.z,view.body.foot.x)/solarRad);
        view.pitch = -.092;
        view.yaw = -.012;
        renderer->reset(planet, view.body, blocks);
    }
    static bool validAddress(const std::string& address) {
        const auto colon = address.find(':');
        if (address.empty() || colon == 0 || address.find_first_of(" \r\n\t") != std::string::npos)
            return false;
        if (colon == std::string::npos) return true;
        const auto port = address.substr(colon + 1);
        if (port.empty() || port.size() > 5 || port.find_first_not_of("0123456789") != std::string::npos)
            return false;
        const int number = std::stoi(port);
        return number > 0 && number <= 65535;
    }
    // Launch arguments are suggestions for the address field. Only a user
    // action in the lobby may start the first connection, including in VR.
    std::string initialAddress(int argc, const wchar_t* const* argv) const {
        const bool local = argc > 1 && std::wstring(argv[1]) == L"--local";
        if (!local) {
            if (argc > 1) return fs::path(argv[1]).u8string();
            if (!lastServer.empty()) return lastServer;
        }
        std::ifstream file{local && argc > 2 ? fs::path(argv[2]) : home().parent_path() / "world.yaml"};
        std::string line, host = "127.0.0.1", port = "25565";
        while (std::getline(file, line)) {
            line = line.substr(0, line.find('#'));
            line.erase(std::remove_if(line.begin(), line.end(),
                       [](unsigned char c) { return isspace(c) || c == '\'' || c == '"'; }), line.end());
            if (line.rfind("port:", 0) == 0) port = line.substr(5);
            if (local && line.rfind("bind:", 0) == 0 && line.substr(5) != "0.0.0.0")
                host = line.substr(5);
        }
        const auto address = host + ":" + port;
        return validAddress(address) ? address : "127.0.0.1:25565";
    }
    bool legacyHello=false;
    void connect(bool retry = false,bool legacy=false) {
        if (connecting.valid())
            return;
        clearInput();
        ui.editing = false;
        ui.naming = false;
        ui.selectAll = false;
        ui.message.clear();
        ui.page = Page::Connecting;
        welcome = false;
        legacyHello=legacy;
        connecting = std::async(std::launch::async, [address = ui.address, retry]() {
            auto channel = std::make_unique<Channel>();
            auto colon = address.find(':');
            std::string host = address.substr(0, colon);
            std::string portStr = colon == std::string::npos ? "25565" : address.substr(colon + 1);
            if (!validAddress(address))
                throw std::runtime_error(
                    "Enter a hostname or IPv4 address, optionally followed by a port from 1 to 65535.");
            int port = std::stoi(portStr);
            for (int i = 0;; i++) {
                try {
                    channel->connectTo(host, port);
                    break;
                } catch (const std::exception&) {
                    if (!retry || i >= 9)
                        throw;
                    std::this_thread::sleep_for(std::chrono::milliseconds(350));
                }
            }
            return channel;
        });
    }
    void message(const std::string& s, double duration) {
        ui.message = s;
        notice = now() + duration;
    }
    void reportFailure(const std::string& text) {
        if (ui.inWorld) chatLine(L"",std::wstring(text.begin(),text.end()),true);
        else message(text,6);
    }
    void assetChanged(int slot) {
        renderer->ui.cached.clear();
        ui.scroll = std::min(ui.scroll, ui.overflow());
        if (ui.material == slot && !assets[slot].ready) {
            ui.attached = ui.tool = false;
            clearPreview();
        }
        if (ui.inWorld)
            renderer->changed(blocks, slot);
    }
    uint32_t transition = 0;
    bool updatingTools = false;
    bool readTools(std::istream& data) {
        if (!(data >> ui.hasBlocks)) return false;
        cell = 1.;
        reach = 7.;
        if (ui.hasBlocks) {
            if (!(data >> cell >> reach) || !(cell >= .25 && cell <= 4 && reach >= 2 && reach <= 12))
                return false;
            data >> std::ws;
            for (auto& label : ui.labels) {
                std::getline(data, label, '|');
                while (!label.empty() && label.back() == ' ')
                    label.pop_back();
                if (label.empty() || label.size() > 24)
                    return false;
            }
        }
        return true;
    }
    // Only an explicit trip to the generated lookout changes the camera.
    // Preserve ordinary spawns, saved positions, custom pins and VR views.
    void frameBasin() {
        if (headset || !basin::available(planet)) return;
        const auto site=basin::lookout(planet);
        if ((view.body.axes.y-site.axes.y).length2()>1.e-16 ||
            (view.body.axes.x-site.axes.x).length2()>1.e-16) return;
        zoomSteps=0;
        zoom=0.;
        view.cameraOffset={};
        view.lens=1./basin::magnification;
        view.pitch=basin::pitch;
    }
    bool addFoliageRule(std::istream& data) {
        FoliageRule r;
        if (!(data>>r.species>>r.biomes>>r.spawnrate>>r.size>>r.color>>r.card) ||
            !(((r.species>=0 && r.species<16) || (r.species>=34 && r.species<=41) ||
               (r.species>=44 && r.species<=53)) &&
              r.biomes>=1 && r.biomes<=habitatBits && r.spawnrate>=0 &&
              r.spawnrate<=((r.species<16 || (r.species>=44 && r.species<=50)) ? 100 : 2000) &&
              r.size>=.25 && r.size<=3. && r.color<=0xffffff && r.card>=0 && r.card<8 &&
              planet.foliageRules.size()<materialCount)) return false;
        if (!(data>>r.silhouette) || !r.assignLayer(planet.foliageRules.size())) return false;
        planet.foliageRules.push_back(std::move(r));
        return true;
    }
    bool receive(const std::string& line) {
        std::istringstream data(line);
        std::string key;
        data >> key;
        if (atlasCapable && key.rfind("ATLAS_",0)==0) return receiveMap(key,data);
        if (key=="SYSTEM") {
            Planet home;
            int index=0;
            if (!(data>>home.seed>>home.radius>>index>>home.allBiomes>>home.ocean) ||
                home.radius<minPlanetRadius || home.radius>maxPlanetRadius || index<0) return false;
            const auto spec=systemSpec(home);
            if(index>=spec.count || spec.bodies[index].kind==2) return false;
            const auto target=bodyPlanet(home,index);
            planet.systemSeed=target.systemSeed;
            planet.homeRadius=target.homeRadius;
            planet.bodyIndex=index;
            planet.allBiomes=target.allBiomes;
            planet.biomeMask=target.biomeMask;
            planet.lunar=target.lunar;
            planet.ocean=target.ocean;
            return true;
        }
        if ((key == "WELCOME" || key == "WELCOME_BASIN" || key == "WELCOME_RELIEF" ||
             key == "WELCOME_RELIEF2" || key == "WELCOME_RELIEF3" || key == "WELCOME_RANGES2" || key == "WELCOME_RANGES3") && !welcome) {
            planet.legacyRanges = key == "WELCOME_RELIEF3";
            planet.oldGroupedRanges = key == "WELCOME_RANGES2";
            planet.weathered = planet.legacyRanges || planet.oldGroupedRanges || key == "WELCOME_RANGES3";
            planet.regional = key == "WELCOME_BASIN";
            planet.earlyRelief = key == "WELCOME_RELIEF";
            planet.basin = planet.regional || planet.earlyRelief || planet.weathered || key == "WELCOME_RELIEF2";
            Vec foot, east;
            int version;
            if (!(data >> version >> planet.seed >> planet.radius >> planet.walk >> planet.sprint >>
                  foot >> east) || !readTools(data) ||
                version != protocol || !(planet.radius >= minPlanetRadius && planet.radius <= maxPlanetRadius) ||
                !(planet.walk >= .5 && planet.sprint >= planet.walk && planet.sprint <= 20) ||
                !(fabs(foot.length() - planet.radius) < planet.altitudeLimit()) || fabs(east.length() - 1) > .001 ||
                fabs(dot(east, unit(foot))) > .001)
                return false;
            view = {};
            restGoal = 0;
            orbit = 0;
            view.pitch = -.32;
            ui.attached = false;
            resetStorm();
            view.body = {orient(unit(foot), east), foot};
            welcome = true;
        } else if (!welcome)
            return false;
        else if (key == "SPAWN_OK" || key == "WORLD_ERROR" || key == "WORLD_OK") {
            auto& d = ui.world;
            nextAdmin = now() + .26;
            if (pendingEnvironment) {
                pendingEnvironment = false;
                if (key == "WORLD_ERROR") {
                    d.status = line.substr(12, 80);
                    if (!ui.environment()) message(d.status, 3);
                }
            } else {
                d.sent = d.waiting = d.confirm = false;
                d.status = key == "SPAWN_OK" ? "Spawn set here." : key == "WORLD_ERROR" ? line.substr(12, 80) : "";
                if (spawnCommand) {
                    chatLine(L"",std::wstring(d.status.begin(),d.status.end()),true);
                    spawnCommand=false;
                } else if (!ui.environment()) message(d.status,3);
            }
        } else if (key == "TPPIN" && ui.travelCapable) {
            Vec point;
            std::string label;
            if (!(data >> point) || !(fabs(point.length()-planet.radius)<planet.altitudeLimit()) ||
                !std::getline(data >> std::ws,label)) return false;
            label=travelName(label);
            if (label.empty() || !_stricmp(label.c_str(),"Spawn")) return false;
            auto& pins = localPins;
            auto it=std::find_if(pins.begin(),pins.end(),[&](const auto& pin) {
                return !_stricmp(pin.name.c_str(),label.c_str());
            });
            if (it!=pins.end()) *it={label,point};
            else if (pins.size()<maxTravelPins) pins.push_back({label,point});
            else return false;
            if (!ui.remoteMap) ui.travelPins=pins;
            renderer->ui.cached.clear();
        } else if (key == "SPAWN" && ui.spawnCapable) {
            Vec homePoint;
            if (!(data >> homePoint) || !(fabs(homePoint.length()-planet.radius)<planet.altitudeLimit())) return false;
            localSpawn=homePoint;
            if (!ui.remoteMap) ui.setHome(homePoint);
        } else if (key == "ENV") {
            if (!(data >> planet.hour >> planet.dayMinutes >> planet.weather) ||
                !(planet.hour >= 0 && planet.hour < 24 && planet.dayMinutes >= 0 &&
                  planet.dayMinutes <= 1440 && planet.weather >= 0 && planet.weather <= 5))
                return false;
            int count = 0;
            view.fronts.clear();
            if (data >> count) {
                if (count < 0 || count > int(forecastLimit)) return false;
                view.fronts.assign(count,Forecast{});
                for (auto& f : view.fronts)
                    if (!(data >> f.center >> f.kind) || !(fabs(f.center.length()-1.) < .0001) ||
                        f.kind < 0 || f.kind > 5) return false;
                std::string tag;
                if (data >> tag && tag == "START")
                    for (auto& f : view.fronts)
                        if (!(data >> f.started) || !(f.started>=0 && f.started<1e9)) return false;
            }
            if(visiting) { visiting->dayMinutes=planet.dayMinutes; visiting->hour=planet.hour; }
            renderer->environment(cameraPlanet());
            resetStorm();
            auto& d = ui.world;
            if (!d.weatherChanged) d.weather = weatherChoice(planet,view.fronts,view.body.foot,now()-epoch);
            if (!d.changed && !d.sliding)
                d.minute = localMinute();
        } else if (key == "PLANET" || key == "PLANET_BASIN" || key == "PLANET_RELIEF" ||
                   key == "PLANET_RELIEF2" || key == "PLANET_RELIEF3" || key == "PLANET_RANGES2" || key == "PLANET_RANGES3") {
            planet.legacyRanges = key == "PLANET_RELIEF3";
            planet.oldGroupedRanges = key == "PLANET_RANGES2";
            planet.weathered = planet.legacyRanges || planet.oldGroupedRanges || key == "PLANET_RANGES3";
            planet.regional = key == "PLANET_BASIN";
            planet.earlyRelief = key == "PLANET_RELIEF";
            planet.basin = planet.regional || planet.earlyRelief || planet.weathered || key == "PLANET_RELIEF2";
            Vec foot, east;
            if (!(data >> transition >> planet.seed >> foot >> east >> planet.continents >> std::quoted(ui.worldName)) || !transition)
                return false;
            planet.climate=false;
            if (data>>std::ws && !data.eof() && !(data>>planet.climate)) return false;
            // Older servers only sent a new seed. Read the new radius before
            // validating the arrival, since its altitude is relative to that planet.
            if (data>>std::ws && !data.eof()) {
                int radius;
                if (!(data >> radius) || radius < minPlanetRadius || radius > maxPlanetRadius) return false;
                planet.radius = radius;
            }
            if (!(fabs(foot.length() - planet.radius) < planet.altitudeLimit() && fabs(east.length() - 1) < .001 &&
                  fabs(dot(unit(foot), east)) < .001) || !visuals.open(ui.worldName))
                return false;
            if (planet.basin && !(planet.ocean && planet.continents && planet.climate)) return false;
            skew.reset();
            visiting.reset();
            gasDive=-1.;
            renderer->newGarden();
            planet.terrain.reset();
            ui.terrainReady=false;
            ui.terrainTool=-1;
            // Leave the connection, profile, permissions and asset cache in place.
            clearInput();
            sequence = 0;
            pending.clear();
            nearby.clear();
            ui.speech.clear();
            clearRegion();
            view = {};
            landmarks.clear();
            resetMap();
            ui.settlements.clear();
            survey.clear();
            carEntry={};
            boatId = 0;
            ui.inVehicle=ui.passenger=ui.drivingCar=false;
            view.vehicleLights.clear();
            restGoal = 0;
            resetStorm();
            view.body = {orient(unit(foot), east), foot};
            view.seconds = now() - epoch;
            renderer->editing = {};
            ui.page = Page::Connecting;
            ui.world = {};
            spawnCommand = false;
            ui.inWorld = ui.flying = ui.floatingMap = ui.targetMap = ui.attached = ui.tool = false;
            ui.playerOpen = ui.backpackOpen = false;
            ui.toolsOpen = pendingEnvironment = false;
            // Material slots are local to each server's asset registry.
            ui.finishes.fill(0);
            ui.variantItem=0;
            ui.edit = {};
            ui.scroll = 0;
            orbit = 0;
            view.pitch = -.32;
            ui.message = "Loading seed " + std::to_string(planet.seed);
        } else if (key == "TOOLS") {
            Vec tint;
            if (!(data >> tint) || !(std::min({tint.x,tint.y,tint.z}) >= 0 &&
                std::max({tint.x,tint.y,tint.z}) <= 255) || !readTools(data))
                return false;
            planet.tile = tint / 255;
            renderer->model.clear();
            updatingTools = true;
            if (ui.tool && ui.material < tv) {
                ui.tool = false;
                clearPreview();
            }
        } else if (key == "TOOLS_READY" && updatingTools) {
            updatingTools = false;
            if (!ui.hasTerrainTools() && ui.terrainTool>=0) {
                drop();
                clearPreview();
                ui.terrainTool=-1;
            }
            ui.hasModel = !renderer->model.empty();
            if (!ui.available(ui.material)) ui.attached = ui.tool = false;
            ui.scroll = std::min(ui.scroll, ui.overflow());
            renderer->reloadModels(cameraPlanet(),visiting ? emptySurface : blocks);
            renderer->ui.cached.clear();
        } else if (key == "WORLD" && ui.page == Page::Connecting) {
            double seconds;
            Vec tint;
            if (!(data >> planet.ocean >> planet.hour >> planet.dayMinutes >> planet.weather >>
                  planet.avatars >> seconds >> tint >> planet.continents >> std::quoted(ui.worldName)) ||
                !visuals.open(ui.worldName) ||
                !(planet.hour >= 0 && planet.hour <= 24 && planet.dayMinutes >= 0 &&
                  planet.dayMinutes <= 1440 && planet.weather >= 0 && planet.weather <= 5 &&
                  seconds >= 0 && seconds < 1e9 && std::min({tint.x, tint.y, tint.z}) >= 0 &&
                  std::max({tint.x, tint.y, tint.z}) <= 255))
                return false;
            epoch = now() - seconds;
            landmarks.clear();
            view.seconds = seconds;
            planet.tile = tint / 255;
            std::string capability;
            ui.canEdit = bool(data >> capability) && capability == "EDIT";
            ui.canWear = bool(data >> capability) && capability == "WEAR";
            ui.canWood = bool(data >> capability) && capability == "WOOD";
            if (data >> capability && capability == "FLY")
                if (!(data >> ui.admin >> ui.canFly >> ui.canTeleport))
                    return false;
            ui.canFurnish = bool(data >> capability) && capability == "FURNITURE";
            if (!(data >> sessionName) || !validName(sessionName))
                return false;
            ui.spawnCapable = bool(data >> capability) && capability == "SPAWN";
            ui.canShareLight = bool(data >> capability) && capability == "FLASH";
            ui.travelCapable = bool(data >> capability) && capability == "TP";
            targetedRemove = bool(data >> capability) && capability == "TARGET";
            canTurn = bool(data >> capability) && capability == "TURN";
            canUndo = bool(data >> capability) && capability == "UNDO_DELETE";
            wildCapable = bool(data >> capability) && capability == "WILD";
            analogCapable = bool(data >> capability) && capability == "ANALOG";
            adminCapable = bool(data >> capability) && capability == "ADMIN";
            terrainCapable = bool(data >> capability) && capability == "TERRAIN";
            ui.voiceAvailable=terrainCapable && bool(data >> capability) && capability=="VOICE";
            ui.canSnap=ui.voiceAvailable && bool(data >> capability) && capability=="SNAP";
            grabbable={};
            motionCapable=ui.canSnap && bool(data>>capability) && capability=="XRPOSE";
            planet.climate=false;
            styleCapable=false;
            if (motionCapable && data>>capability && capability=="CLIMATE") {
                if (!(data>>planet.climate)) return false;
                styleCapable=bool(data>>capability) && capability=="STYLE";
            }
            cameraBuild=styleCapable && bool(data>>capability) && capability=="CAMERA";
            ui.teleportPolicy=cameraBuild && bool(data>>capability) && capability=="TPPOLICY";
            ui.canClearScenery=ui.teleportPolicy && bool(data>>capability) && capability=="CLEAR";
            atlasCapable=ui.canClearScenery && !legacyHello && bool(data>>capability) && capability=="ATLAS";
            if (planet.basin && !(planet.ocean && planet.continents && planet.climate)) return false;
            ui.gridSnap = ui.canSnap && preferSnap;
            planet.foliageRules.clear();
            bearing.reset();
            resetMap();
            if (!ui.canFurnish)
                for (auto& item : ui.hands)
                    if (item > 6)
                        item = -1;
        } else if (key=="TERRAIN" && terrainCapable && ui.inWorld) {
            int tool;
            TerrainEdit edit;
            if (!(data>>tool>>edit.center>>edit.radius>>edit.level) || tool<0 || tool>=UiState::terrainCount-int(!ui.canClearScenery))
                return false;
            edit.tool=TerrainTool(tool);
            if (!applyTerrain(planet,edit)) return false;
            // Once the outcrop is gone keep the stroke on the same patch
            // of ground, even if the ray now looks through to a distant hill.
            if (brushRock && (unit(edit.center)-brushDirection).length()*planet.radius <= edit.radius)
                brushRock.reset();
            if (ui.terrainReady) {
                renderer->updateTerrain(planet,edit.center);
                if ((unit(edit.center)-unit(view.body.foot)).length()*planet.radius < edit.radius+10.)
                    checkFloor=true;
            }
        } else if (key=="SURVEY") {
            survey.clear();
        } else if (key=="TOWN") {
            unsigned code;
            while (data>>code) {
                if (code>=(1u<<27) || survey.size()>=4096) return false;
                survey.emplace_back(code%16384,code/16384);
            }
            if (!data.eof()) return false;
        } else if (key=="SURVEY_END") {
            ui.settlements.swap(survey);
            renderer->ui.cached.clear();
        } else if (key=="PREVIEWS_OK") {
            previewsReady=true;
        } else if (key == "ICON") {
            if (!(data >> iconSlot >> iconBytes) || iconSlot<0 || iconSlot>=materialCount || iconBytes>16384)
                return false;
            if (!iconBytes) renderer->ui.loadIcon(iconSlot,{});
        } else if (key == "ASSET") {
            int slot;
            if (!visuals.announce(renderer->furniture, data, slot)) return false;
            if (ui.inWorld && (ui.material==slot || std::any_of(blocks.begin(),blocks.end(),
                    [slot](const Block& b){return b.finish/2==slot;})))
                visuals.need(*net,renderer->furniture,slot);
            assetChanged(slot);
        } else if (key == "CHUNK") {
            return visuals.begin(data);
        } else if (key == "TRI" && (ui.page == Page::Connecting || updatingTools)) {
            if (renderer->model.size() >= 3072)
                return false;
            for (int i = 0; i < 3; ++i) {
                Vec v;
                if (!(data >> v) || !(std::max({fabs(v.x), fabs(v.y), fabs(v.z)}) <= .50001))
                    return false;
                renderer->model.push_back(v);
            }
        } else if (key == "MARK") {
            std::string name;
            if (!(data >> name) || !validName(name)) return false;
            if (landmarks.size()<64) landmarks.push_back(name);
        } else if (key == "PRESENCE") {
            std::string name,action;
            if (!(data >> name >> action) || !validName(name) || (action!="joined" && action!="left"))
                return false;
            if (action == "left") ui.speech.erase(name);
            std::string noticeText=name+" "+action;
            chatLine(L"",std::wstring(noticeText.begin(),noticeText.end()));
        } else if (key=="XRGRAB" && motionCapable) {
            grabbable={};
            for (int slot;data>>slot;)
                if (slot>litTable && slot<materialCount) grabbable[slot]=true;
        } else if (key=="XRPOSE" && motionCapable) {
            uint32_t id;
            std::string packet;
            if (!(data>>id>>packet)) return true;
            auto it=nearby.find(id);
            if (it!=nearby.end() && motion::decode(packet,it->second.motion))
                it->second.motionTime=now();
        } else if (key=="VOICE" && ui.voiceAvailable) {
            Vec pos;
            std::string sender,encoded;
            if (!(data>>sender>>pos>>encoded) || !validName(sender) || !ui.inWorld ||
                ui.page==Page::Connecting || sender==sessionName) return true;
            const Vec delta=pos-view.body.foot;
            const double meters=delta.length();
            const float level=voice::gain(meters);
            if (level>0.) {
                Vec right=presenting ? vrAxes().x : view.body.axes.world({cos(view.yaw),0,sin(view.yaw)});
                float pan=float(dot(right,delta)/std::max(1.,meters));
                if (sound.hear(sender,voice::decode(encoded),level,pan))
                    ui.speaking[sender]=now()+.24;
            }
        } else if (key == "CHAT") {
            std::string sender, text;
            if (!(data >> sender) || !validName(sender)) return false;
            std::getline(data, text);
            auto body = chatText(text);
            if (body.empty()) return false;
            // chatText has validated UTF-8. Count code points, so an
            // emoji encoded as a surrogate pair uses just one character.
            auto length = std::count_if(body.begin(), body.end(),
                                        [](wchar_t c) { return !IS_LOW_SURROGATE(c); });
            if (length < 100)
                ui.speech[sender] = {body, now() + 4.5 + .035 * length};
            else
                ui.speech.erase(sender);
            chatLine({sender.begin(),sender.end()},std::move(body));
        } else if (key == "NOTE") {
            const auto note=line.substr(5,80);
            if (note=="Could not update that object.") {
                finishSubmittedEdit();
                continueId=0;
            }
            chatLine(L"",std::wstring(note.begin(),note.end()),true);
            message(note,4);
        } else if (key == "FLIGHT") {
            bool allowed = false, enabled = false;
            if (!(data >> allowed >> enabled >> ui.canFly >> ui.canTeleport) || (enabled && !ui.canFly))
                return false;
            if (ui.flying != enabled) {
                view.body.velocity = {};
                view.body.jumpGrace = view.body.jumpBuffer = 0;
                jumpPressed = false;
                checkFloor = true;
                message(enabled ? "Flying" : "Flight off", 1.35);
            }
            ui.admin = allowed;
            if (skew && !ui.admin) toggleSkew();
            if (!ui.canTeleport) ui.targetMap = false;
            if (!allowed) {
                if (ui.environment()) panel(Page::Paused);
                pendingEnvironment = spawnCommand = false;
                ui.world = {};
            }
            ui.flying = enabled;
        } else if (key == "PONG") {
            double t;
            if (!(data >> t) || !(t >= 0 && t < 1e9))
                return false;
            double estimate = now() - t - (now() - pingTime) * .5;
            if (fabs(estimate - epoch) > .1)
                epoch = estimate;
        } else if (key == "LIGHTS") {
            uint32_t id;
            int mode;
            if (!(data>>id>>mode) || !id || mode < -1 || mode > 1) return false;
            if (mode<0) view.vehicleLights.erase(id);
            else if (blockRows.count(id)) view.vehicleLights[id]=mode!=0;
        } else if (key == "HORN") {
            Vec at;
            if (!(data>>at) || !((at-view.body.foot).length2()<110.*110.)) return true;
            sound.horn(at);
        } else if (key == "VISITOR") {
            Visitor other;
            if (!(data >> other.id >> other.foot >> other.forward >> other.stride >> other.name) ||
                !validName(other.name) || !other.id ||
                !(fabs(other.foot.length() - planet.radius) < planet.altitudeLimit() &&
                  fabs(other.forward.length() - 1) < .01 && fabs(other.stride) < 7))
                return false;
            data >> std::ws;
            if (!data.eof()) {
                int64_t gear;
                if (!(data >> gear) || !readGear(gear,other,styleCapable)) return false;
            }
            // A snapshot can already be in flight when we opt in.
            if (ui.canShareLight && data >> other.lightOn >> other.posture &&
                (other.posture<0 || other.posture>3)) return false;
            if (other.posture==1 && (data >> other.seatId) && !(data>>std::ws).eof()) {
                if (!(data>>other.vehicleSeat) || other.vehicleSeat<0 || other.vehicleSeat>3) return false;
            }
            if (!other.posture && planet.ocean) {
                bool swimming;
                // Older servers provide position only. With the new server,
                // use its movement state even while a jumper is still submerged.
                other.swim = (ui.canShareLight && (data >> swimming))
                    ? swimming : other.foot.length() < planet.radius - 1.12;
                int style;
                if ((data >> style) && style>=0 && style<=3) other.dance=style;
            }
            if (nearby.size() < 64 || nearby.count(other.id)) {
                auto& player = nearby[other.id];
                auto* mount=other.seatId ? hull(blocks,other.seatId) : nullptr;
                if (other.seatId!=player.target.seatId) {
                    player.entry={};
                    if (mount && player.received>0 && (mount->center-player.target.foot).length2()<64.)
                        player.entry.begin(*mount,player.target.foot,true,view.seconds,other.vehicleSeat);
                }
                if ((other.foot - player.shown.foot).length2() > (mount ? 100. : 9.))
                    player.shown = other;
                player.shown.name = other.name;
                player.shown.outfit = other.outfit;
                player.shown.wardrobe = other.wardrobe;
                player.shown.look = other.look;
                const double received = now(), interval = received - player.received;
                Vec displacement = other.foot - player.target.foot;
                if (displacement.length2() > (mount ? 100. : 9.) || interval > .4)
                    player.velocity = {};
                else if (interval > .04)
                    player.velocity = displacement / interval;
                if (!mount && !other.swim && (other.foot-view.body.foot).length2()<22.*22.) {
                    other.groundNormal=displacement.length2()<.000001 && player.target.groundNormal.length2()>.5 ?
                        player.target.groundNormal : surfaceNormal({northFrame(unit(other.foot)),other.foot});
                }
                player.target = other;
                player.received = received;
            }
        } else if (key == "REGION" && ui.inWorld && !arrivingRegion) {
            // A large landing may span several reads. Keep the old floor,
            // scenery and camera together until the new position arrives.
            arrivingRegion.emplace();
            regionReady = false;
        } else if (key == "ARRIVE" && arrivingRegion) {
            if (skew) toggleSkew();
            Vec foot, east;
            std::string name;
            if (!(data >> foot >> east) || !std::getline(data >> std::ws,name) ||
                (name=travelName(name)).empty() ||
                !(fabs(foot.length() - planet.radius) < planet.altitudeLimit() && fabs(east.length() - 1) < .001 &&
                  fabs(dot(unit(foot), east)) < .001))
                return false;
            resetStorm();
            if (ui.page == Page::Edit) endPreview();
            finishSubmittedEdit();
            pressedObject = continueId = 0;
            blocks.swap(arrivingRegion->pieces);
            blockRows.swap(arrivingRegion->rows);
            arrivingRegion.reset();
            objectsDirty = false;
            view.body = {orient(unit(foot), east), foot};
            previousFoot = foot;
            elapsed = 0;
            jumpPressed = false;
            finishMiddleWalk();
            pending.clear();
            nearby.clear();
            ui.speech.clear();
            view.visitors.clear();
            orbit = view.yaw = 0;
            view.self = {};
            carEntry={};
            boatId = 0;
            ui.inVehicle=ui.passenger=ui.drivingCar=false;
            view.vehicleLights.clear();
            restGoal = 0;
            lastStance = supportNormal = {};
            view.pitch = zoomSteps ? -.32 : -.125;
            if (name=="Basin") frameBasin();
            view.fade = 0;
            view.hit = {};
            if (brushing) drop();
            view.brushCenter.reset();
            renderer->reset(planet, view.body, blocks);
            checkFloor = true;
            if (ui.vrActive) {
                // A teleport changes local up as well as position. Spawn the
                // open workspace at the destination on the next tracked frame.
                drop();
                releaseVR();
                for (auto& p:ui.space.panels) p.open=false;
                if (ui.floatingMap) centerMap();
            }
            message(name, 3);
        } else if (key == "STREAMED" && ui.inWorld && !arrivingRegion) {
            regionReady = true;
        } else if (key == "BLOCK" || (key == "LOAD" && ui.inWorld && !arrivingRegion)) {
            Block b;
            if (!(data >> b))
                return false;
            data >> std::ws;
            if (!data.eof()) {
                if (!(data >> b.paint) || b.paint >= std::size(paints)) return false;
                data >> std::ws;
                if (!data.eof()) {
                    if (!(data >> b.stretch) || !validStretch(b.stretch)) return false;
                    std::string extra;
                    if (data >> extra) b.loftOpen=extra=="LOFT";
                }
            }
            visuals.need(*net,renderer->furniture,b.finish/2);
            auto& pieces = arrivingRegion ? arrivingRegion->pieces : blocks;
            auto& rows = arrivingRegion ? arrivingRegion->rows : blockRows;
            const auto [row, added] = rows.try_emplace(b.id, pieces.size());
            const bool liveEdit = key == "BLOCK" && ui.inWorld && !arrivingRegion;
            if (added) {
                if (pieces.size() >= 16384) return false;
                pieces.push_back(b);
                if (liveEdit)
                    sound.edit(true, (b.center - view.body.eye()).length());
            } else {
                if (arrivingRegion || !ui.inWorld) return false;
                auto& previous = pieces[row->second];
                if (liveEdit && vehicle(b.finish/2) && boatId!=b.id &&
                    (b.center-previous.center).length2()<16. && (b.center-view.body.foot).length2()<90.*90.)
                    rolling[b.id]={previous.center,now()};
                if (liveEdit && automobile(b.finish/2) &&
                    ((b.center-previous.center).length2()>1.e-9 ||
                     (b.axes.y-previous.axes.y).length2()>1.e-9)) {
                    if (!renderer->inMotion(b.id)) objectsDirty=true;
                    renderer->vehicleMotion(b.id);
                }
                if (ui.page == Page::Edit && b.id == ui.edit.source.id)
                    endPreview();
                if (liveEdit && b.furniture() && b.finish != previous.finish && ui.buildMode())
                    message(materialName(b.finish / 2) +
                                (display(b.finish / 2) ? (b.finish % 2 ? "   Off" : "   On")
                                                       : (b.finish % 2 ? "   Glow off" : "   Glow on")),
                            1.6);
                previous = b;
                finishSubmittedEdit(b.id);
                if (continueId == b.id) {
                    continueId = 0;
                    if (ui.page == Page::Build && !ui.tool && !ui.sculpting()) {
                        // A length edit can put the midpoint well out of reach.
                        // Prefer the selected contact, then try the new bounds.
                        const Vec eye=buildOffset() ? aimCamera().eye() : view.body.eye();
                        for (Vec point : {eye + view.body.axes.forward(pickYaw, pickPitch),
                                          b.center, b.closestPoint(eye)}) {
                            auto v = view.body.axes.local(unit(point - eye));
                            auto yaw = atan2(v.x, -v.z), pitch = asin(std::clamp(v.y, -1., 1.));
                            auto hit=pickSurfaceFrom(view.body,eye,view.body.axes.forward(yaw,pitch),
                                                    planet,blocks,editReach,nullptr,true);
                            if (hit.target == b.id) {
                                selectObject(b, yaw, pitch, hit.point);
                                break;
                            }
                        }
                    }
                }
                checkFloor = true;
            }
            if (ui.inWorld && !arrivingRegion && !canoe(b.finish/2) && !renderer->inMotion(b.id))
                objectsDirty = true;
        } else if (key == "CLEARED" && ui.page == Page::Connecting) {
            uint64_t id;
            unsigned count = 0;
            while (data >> id)
                if (++count > 48 || !renderer->removePlant(id, false)) return false;
            if (!count || !data.eof()) return false;
        } else if (wildCapable && key.rfind("WILD",0)==0) {
            return wildlife.packet(key,data,planet);
        } else if (wildCapable && key=="GROWTH_RESET") {
            planet.foliageRules.clear();
        } else if (wildCapable && key=="GROWTH") {
            return addFoliageRule(data);
        } else if (wildCapable && key=="GROWTH_END") {
            renderer->updateGrowth(planet);
        } else if (key == "RESTORE_PLANT" && canUndo) {
            uint64_t id;
            Vec point;
            if (!(data>>id>>point) || !renderer->restorePlant(id,point)) return false;
            double d=(point-view.body.eye()).length();
            if (d<22.) sound.edit(true,d);
        } else if (key == "UPROOT") {
            uint64_t id;
            Vec point;
            if (!(data>>id>>point)) return false;
            double d=(point-view.body.eye()).length();
            if (!renderer->removePlant(id,true)) return false;
            if (d<22.) sound.edit(false,d);
        } else if ((key == "DELETE" || key == "DROP") && ui.inWorld && !arrivingRegion) {
            uint32_t id;
            if (!(data >> id) || !id)
                return false;
            const auto row = blockRows.find(id);
            if (row == blockRows.end()) return true;
            if (ui.page == Page::Edit && id == ui.edit.source.id)
                endPreview();
            finishSubmittedEdit(id);
            if (continueId == id) continueId = 0;
            if (pressedObject == id) pressedObject = 0;
            if (pressedBuild.object == id) pressedBuild = {};
            if (key=="DROP" && view.hit.target == id) clearPreview();
            view.vehicleLights.erase(id);
            rolling.erase(id);
            auto& piece = blocks[row->second];
            if (key == "DELETE") {
                sound.edit(false, (piece.center - view.body.eye()).length());
                checkFloor = true;
            }
            if (row->second != blocks.size()-1) {
                piece = blocks.back();
                blockRows.at(piece.id) = row->second;
            }
            blocks.pop_back();
            blockRows.erase(row);
            objectsDirty = true;
        } else if (ui.page==Page::Connecting &&
                   ((key=="READY" && !ui.inWorld) || (key=="TERRAIN_READY" && terrainCapable && ui.inWorld))) {
            ui.inWorld = true;
            if (transition) {
                net->sendLine("SYNC", transition);
                transition = 0;
            }
            // LOAD and STREAMED can already arrive. Stay on the loading
            // screen until the first landscape and collision agree.
            if (key=="READY" && terrainCapable) {
                net->sendLine(ui.canClearScenery ? "WATCHTERRAIN CLEAR" : "WATCHTERRAIN");
                return true;
            }
            ui.terrainReady=terrainCapable;
            previousFoot = view.body.foot;
            elapsed = 0;
            renderer->reset(planet, view.body, blocks);
            checkFloor = true;
            ui.hasModel = !renderer->model.empty();
            if (!planet.bodyIndex) {
                mapHome=planet;
                mapHome.terrain.reset();
                mapHome.foliageRules.clear();
            }
            restoreLocalMap();
            wildlife={};
            view.wildlife=&wildlife;
            if (ui.voiceAvailable) net->sendLine("VOICE ON");
            if (motionCapable) net->sendLine("XRPOSE ON");
            if (wildCapable) net->sendLine("WATCHWILD FISH BIOMES");
            if (canUndo && !ui.canClearScenery) net->sendLine("WATCHPLANTS");
            if (ui.spawnCapable) net->sendLine("WATCHSPAWN");
            if (ui.travelCapable) net->sendLine("WATCHTP");
            if (ui.canShareLight)
                net->sendLine("FLASH", int(ui.flash));
            shareOutfit();
            updateCamera(1.);
            ui.welcomeControls=(!testing || atlasProbe) && firstVisit();
            if (ui.welcomeControls) {
                ui.draftControls=vrOptions;
                vrArmed=false;
            }
            play();
            if (!planet.avatars) playerVisibilityNotice();
            lastServer = ui.address;
            if (!saveProfile()) reportFailure("Could not save the player profile.");
        } else if (key == "POSE") {
            Vec foot, east;
            uint32_t ack;
            if (!(data >> ack >> foot >> east) || ack > sequence ||
                !(fabs(foot.length() - planet.radius) < planet.altitudeLimit()) || fabs(east.length() - 1) > .001 ||
                fabs(dot(east, unit(foot))) > .001)
                return false;
            Vec velocity;
            if (!(data >> velocity) || !(velocity.length() < 30))
                return false;
            while (!pending.empty() && pending.front().seq <= ack)
                pending.pop_front();
            int grace = 0, buffered = 0;
            data >> std::ws;
            if (!data.eof() && (!(data >> grace) || grace<0 || grace>Body::graceTicks)) return false;
            data >> std::ws;
            if (!data.eof() && (!(data >> buffered) || buffered<0 || buffered>Body::bufferTicks)) return false;
            const Vec previousPosition=view.body.foot;
            const bool rollingExit=boatId && view.body.velocity.length2()>.0025;
            view.body = {orient(unit(foot), east), foot, velocity, grace, buffered};
            uint32_t riding=0;
            data >> std::ws;
            if (!data.eof() && (!(data >> riding) || !riding)) return false;
            int seat=0;
            if (riding && !(data>>std::ws).eof() && (!(data>>seat) || seat<0 || seat>3)) return false;
            if (riding && !(data>>std::ws).eof()) {
                auto& motion=view.body.carMotion;
                if (!(data>>motion.airTicks>>motion.tipTicks>>motion.pitch>>motion.roll) ||
                    motion.airTicks<0 || motion.airTicks>600 || motion.tipTicks< -120 || motion.tipTicks>120 ||
                    !(fabs(motion.pitch)<=1.21 && fabs(motion.roll)<=3.142)) return false;
            }
            if (boatId!=riding || seat!=view.self.vehicleSeat) {
                carEntry={};
                // An exit from a moving car finishes beside the door immediately.
                // Playing the stationary exit arc would drag the player after it.
                if (auto* car=hull(blocks,riding ? riding : boatId); car && !headset && !ui.flying && !rollingExit)
                    carEntry.begin(*car,riding ? previousPosition : foot,riding!=0,view.seconds,
                                   riding ? seat : view.self.vehicleSeat);
                boatId=riding;
                previousFoot=foot;
                finishMiddleWalk();
                keyTurn={};
                jumpPressed=false;
                restGoal=riding ? 1 : 0;
                view.self.seatId=riding;
                view.self.vehicleSeat=seat;
                ui.inVehicle=riding!=0;
                ui.passenger=seat!=0;
                auto* mount=riding ? hull(blocks,riding) : nullptr;
                view.self.driving=mount && automobile(mount->finish/2);
                ui.drivingCar=view.self.driving && !seat;
                view.self.vehicleScale=mount ? mount->size : 0.;
                if (riding) {
                    ui.playerOpen=ui.backpackOpen=ui.toolsOpen=false;
                    if (ui.scene()) play();
                    zoomSteps=headset ? 0 : std::max(1,zoomSteps);
                }
                ui.hover=hitButton(win.w,win.h,ui.mx,ui.my,ui);
                if (view.self.driving) {
                    view.self.restAmount=1.;
                    view.self.posture=1;
                }
                if (riding) {
                    view.yaw=orbit=0.;
                    view.pitch=-.22;
                    ui.flash=false;
                    checkFloor=false;
                } else {
                    view.self.posture=0;
                    view.self.restAmount=0.;
                    view.self.sitOn({});
                    checkFloor=true;
                }
            }
            if (riding) {
                auto* boat=hull(blocks,riding);
                if (!boat) return false;
                boat->center=foot;
                boat->axes=view.self.driving ? chassis(view.body) : orient(view.body.axes.y,east*(-1.));
            }
            for (auto& input : pending)
                predict(input);
        } else if (key == "ERROR") {
            reportFailure("Server could not save the world.");
        } else
            return false;
        return true;
    }
    void network() {
        if (connecting.valid() &&
            connecting.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            try {
                net = connecting.get();
                if(legacyHello) net->sendLine("HELLO",protocol,ui.player);
                else net->sendLine("HELLO", protocol, ui.player.empty() ? "-" : ui.player, "SYSTEM");
                packetTime = pingTime = now();
            } catch (const std::exception& e) {
                menu(e.what());
                return;
            }
        }
        if (!net)
            return;
        sendWorldChanges();
        if (!net->pump() || now() - packetTime > 12) {
            if(!legacyHello && !welcome && ui.page==Page::Connecting && net->in.empty()) {
                net.reset();
                return connect(false,true);
            }
            menu("Connection lost. Check that the server is running.");
            return;
        }
        std::string line;
        for (;;) {
            if (iconBytes) {
                if (net->in.size()<iconBytes) break;
                auto png=net->in.substr(0,iconBytes);
                net->in.erase(0,iconBytes);
                iconBytes=0;
                renderer->ui.loadIcon(iconSlot,png);
                visuals.cacheIcon(png);
                continue;
            }
            if (visuals.remaining) {
                if (net->in.empty())
                    break;
                packetTime = now();
                if (!visuals.consume(*net, renderer->furniture)) {
                    menu("Invalid object download.");
                    return;
                }
                if (!visuals.remaining && assets[visuals.chunk].ready)
                    assetChanged(visuals.chunk);
                continue;
            }
            if (!net->line(line))
                break;
            packetTime = now();
            if ((line == "BUSY " || line == "BUSY") && ui.page == Page::Connecting) {
                menu("Name already in use. Choose another username.");
                ui.naming = ui.selectAll = true;
                return;
            }
            if (line == "RESTART " || line == "SHUTDOWN ") {
                menu(line == "RESTART " ? "Server restarting. Choose Continue when it's ready." : "Server stopped.");
                return;
            }
            if (!receive(line)) {
                if (atlasProbe) throw std::runtime_error("Invalid test reply: "+line.substr(0,96));
                menu("Incompatible server response.");
                return;
            }
        }
        requestInventory();
        // Reconcile static batches once per network frame. The renderer
        // keeps unchanged meshes and schedules visible work first.
        if (objectsDirty) {
            renderer->changed(blocks);
            objectsDirty = false;
        }
        if (now() - pingTime > 3) {
            net->sendLine("PING");
            pingTime = now();
        }
    }
    double lastStorm = -1, nextStorm = 0, nextWindCheck = 0;
    bool underRoof = false, closedCabin = false;
    std::optional<Vec> weatherEye;
    // Use the same presented camera as the rain and dust, including while
    // the character enters a car or switches to a passenger's viewpoint.
    void weatherCamera(const View& shown) {
        const Vec eye=shown.self.ownEyes ? shown.self.eyeAnchor : shown.eye();
        if (!weatherEye || (eye-*weatherEye).length2()>4. || closedCabin!=shown.insideCabin()) {
            nextWindCheck=0;
            underRoof=false;
        }
        weatherEye=eye;
        closedCabin=shown.insideCabin();
    }
    Vec stormOrigin;
    std::vector<Strike> thunderQueue;
    void resetStorm() {
        lastStorm = -1;
        nextStorm = 0;
        nextWindCheck = 0;
        underRoof = closedCabin = false;
        weatherEye.reset();
        thunderQueue.clear();
        view.flashes.clear();
    }
    void updateStorm() {
        double t = view.seconds;
        Vec ear = weatherEye.value_or(view.eye());
        if (lastStorm < 0) lastStorm = t;
        if (t >= nextStorm || (ear-stormOrigin).length2()>2500) {
            view.flashes = strikes(planet,view.fronts,ear,t);
            nextStorm = t+4;
            stormOrigin = ear;
        }
        for (const auto& strike : view.flashes)
            if (strike.time > lastStorm && strike.time <= t)
                thunderQueue.push_back(strike);
        lastStorm = std::max(lastStorm,t);
        auto end = std::remove_if(thunderQueue.begin(),thunderQueue.end(),[&](const Strike& strike) {
            if (t < strike.arrival(ear)) return false;
            Vec right = view.body.axes.world({cos(view.yaw),0,sin(view.yaw)});
            if (t-strike.time < 5)
                sound.thunder(strike.distance(ear),dot(unit(strike.ground-ear),right),strike.seed,closedCabin);
            return true;
        });
        thunderQueue.erase(end,thunderQueue.end());
    }
    static void seatRider(Visitor& rider,const Block& boat) {
        rider.vehicleScale=boat.size;
        rider.sitOn({boat.id,boat.axes.world(seatOffset(boat,rider.vehicleSeat)),boat.axes.z,boat.axes.y});
    }
    void predict(const Motion& m) {
        if (boatId) {
            if (ui.passenger) return;
            if (auto* boat=hull(blocks,boatId)) drive(view.body,*boat,m,planet,blocks);
            return;
        }
        std::vector<Body> copies;
        if (planet.avatars && !m.flying && !view.body.swimming(planet) && (m.forward || m.strafe)) {
            for (const auto& pair : nearby) {
                const auto seat=pair.second.target.seatId;
                if (seat && hull(blocks,seat)) continue;
                Vec foot = pair.second.target.foot;
                if ((foot-view.body.foot).length2()<5. && now()-pair.second.received<.7)
                    copies.push_back({northFrame(unit(foot)), foot});
            }
        }
        std::vector<Body*> contacts;
        for (auto& copy : copies) contacts.push_back(&copy);
        moveAmong(view.body,m,planet,blocks,contacts);
    }
#include "vr_controls.inl"
    void simulate(double dt) {
        syncCursor();
        ui.chatTime = now();
        for (auto it=ui.speaking.begin();it!=ui.speaking.end();) {
            if (it->second<=ui.chatTime) it=ui.speaking.erase(it);
            else ++it;
        }
        if (ui.micLive) {
            for (const auto& packet:sound.capture()) {
                if (net && ui.inWorld && ui.voiceAvailable && ui.page!=Page::Connecting && net->out.size()<4096) {
                    net->sendLine("VOICE",voice::encode(packet));
                    ui.speaking[sessionName]=ui.chatTime+.24;
                }
            }
            if (!sound.capturing()) {
                ui.micLive=false;
                ui.audioIssue="Microphone disconnected. Choose a device.";
            }
        }
        ui.chatVisible = ui.chatTime < chatUntil;
        for (auto it = ui.speech.begin(); it != ui.speech.end();) {
            if (it->second.until <= ui.chatTime) it = ui.speech.erase(it);
            else ++it;
        }
        view.seconds = now() - epoch;
        view.self.clock = view.seconds;
        if(skew) flyCamera(dt);
        pad=gamepad.poll(!ui.welcomeControls && !skew && !testing && boatId && ui.page==Page::Play && !ui.chatting && !ui.menu() &&
                          !carEntry.active(view.seconds) && GetForegroundWindow()==win.hwnd);
        if (presenting && boatId) {
            pad.lookX=pad.lookY=0.;
            pad.firstPerson=false;
            if (!carEntry.active(view.seconds)) {
                if (vr.moveX) pad.steer=vr.moveX;
                // Drive with the travel stick. Both triggers stay available
                // for pointing at the cockpit and floating panels.
                if (vr.moveY) {
                    pad.throttle=std::max(0.,vr.moveY);
                    pad.brake=std::max(0.,-vr.moveY);
                }
                pad.exit|=vr.exit;
            }
        }
        if (boatId) {
            if (pad.firstPerson) vehicleZoom(zoomSteps ? 0 : followSteps);
            if (pad.exit) button(ActionSlot+ui.vehicleActions()-1);
            else if (ui.drivingCar) {
                if (pad.horn) button(ActionSlot+1);
                if (pad.lights) button(ActionSlot);
                if (pad.rightVehicle) button(ActionSlot+2);
            }
            if (pad.lookX || pad.lookY) {
                view.yaw=remainder(view.yaw+pad.lookX*dt*2.75*view.lens,6.28318530718);
                view.pitch=std::clamp(view.pitch+pad.lookY*dt*1.98*view.lens,-1.51,1.51);
            }
        }
        view.self.useLight(ui.flash,dt);
        // The orbital pass skips local weather updates. Fade out its last
        // rain and wind and avoid queuing thunder from distant regions.
        const bool inOrbit=planet.lunar || visiting || (skew && skew->eye.length()-planet.radius>=orbitBand(planet).end);
        if (ui.inWorld) {
            pruneForecasts(view.fronts,view.seconds);
            if (inOrbit) {
                if (lastStorm>=0.) resetStorm();
            } else updateStorm();
        }
        const bool audible=!inOrbit && (ui.page==Page::Play || ui.buildMode());
        bool submerged = planet.ocean && view.body.eye().length() < planet.radius;
        const Vec ear=weatherEye.value_or(view.eye());
        const double level=ear.length()-planet.radius;
        const bool earUnderwater=planet.ocean && (level < -ocean::crestLimit ||
            (level < ocean::crestLimit && level < ocean::Sea(planet,view.seconds).height(ear,sample(planet,unit(ear)))));
        const double dust = audible && !earUnderwater ? renderer->localDust() : 0.;
        const double rain = audible && !earUnderwater ? renderer->localRain() : 0.;
        if (!closedCabin && (dust>.01 || rain>.01) && view.seconds>=nextWindCheck) {
            nextWindCheck = view.seconds+.18;
            const auto roof=pickSurface(planet,blocks,ear,unit(ear),30.,nullptr,true);
            underRoof=roof.valid && roof.target!=boatId;
        } else if(dust<=.01 && rain<=.01) underRoof=false;
        sound.ambience(dt,audible,earUnderwater,dust,dustGust(view.seconds),underRoof || closedCabin,rain);
        // A held S stops the car. Reverse requires releasing it and pressing
        // again from rest, including after a correction from the host.
        if (!ui.drivingCar || !(keys[ui.physical('S')] || pad.brake>0.)) braking=false;
        else if (keys[ui.physical('W')] || pad.throttle>0. ||
                 dot(view.body.velocity,view.body.axes.forward(0.))>.01) braking=true;
        int throttle=ui.passenger ? 0 : driveInput()>0 ? 1 : driveInput()<0 ? -1 : 0;
        sound.motor(dt,audible && view.self.driving,view.body,throttle,braking);
        sound.television(dt, audible, submerged, view.body.eye(),
                         view.body.axes.world({cos(view.yaw),0,sin(view.yaw)}), blocks);
        if (ui.inWorld && view.wildlife) sound.wildlife(*view.wildlife,view.seconds);
        view.visitors.clear();
        for (auto i = nearby.begin(); i != nearby.end();) {
            auto& remote = i->second;
            if (now() - remote.received > .7)
                i = nearby.erase(i);
            else {
                auto& sample = remote.shown;
                auto& dest = remote.target;
                if (now()-remote.motionTime<.34)
                    motion::interpolate(sample.tracking,remote.motion,dt);
                else sample.tracking={};
                sample.clock=view.seconds;
                sample.dance=dest.dance;
                sample.useLight(dest.lightOn,dt);
                sample.seatId=dest.seatId;
                sample.vehicleSeat=dest.vehicleSeat;
                sample.restToward(dest.posture,dt);
                if (sample.posture==1 && dest.posture==1)
                    sample.sitOn(dest.seatId ? nearbySeat(dest.foot,blocks,dest.seatId) : BenchSeat{});
                else if (!sample.posture) sample.sitOn({});
                double weight = 1. - exp(-dt * 18.);
                // Moving hulls replicate more often than visitor poses. Keep
                // the seated group on a common, smoothly followed centre.
                auto* mount=dest.seatId ? hull(blocks,dest.seatId) : nullptr;
                const Vec goal=mount ? mount->center : dest.foot;
                Vec travel = goal - sample.foot;
                const bool afloat = dest.swim > .5;
                // Use snapshot-to-snapshot speed. Differentiating the
                // eased position would make the stroke pulse on each packet.
                Vec velocity = remote.velocity;
                double motion = afloat ? smooth(.46,2.68,velocity.length()) : smooth(.005,.085,travel.length());
                sample.movement = mix(sample.movement, motion, weight);
                sample.foot = sample.foot + travel * weight;
                Vec slope=dest.groundNormal.length2()>.5 ? dest.groundNormal : unit(goal);
                sample.groundNormal=sample.groundNormal.length2()<.5 ? slope :
                    unit(sample.groundNormal+(slope-sample.groundNormal)*weight);
                sample.forward = unit(sample.forward + (dest.forward - sample.forward) * weight);
                sample.stride += remainder(dest.stride - sample.stride, 6.283185307) * weight;
                sample.sprint = mix(sample.sprint, afloat ? smooth(3.2,5.1,velocity.length()) : 0., weight);
                updateSwimPose(sample, velocity, afloat, dt);
                if (planet.avatars) {
                    if ((boatId && sample.seatId==boatId) || (sample.foot - view.body.foot).length2() > .32)
                        view.visitors.push_back(sample);
                }
                ++i;
            }
        }
        if (notice < now() && ui.buildMode())
            ui.message.clear();
        if (ui.page != Page::Play && ui.page != Page::Build &&
            !(presenting && ui.inWorld && !boatId && ui.page!=Page::Connecting && ui.page!=Page::Welcome)) {
            if (ui.page == Page::Edit && ui.edit.handle < 0) updateCamera(dt);
            view.fade = 0;
            return;
        }
        if (notice < now())
            ui.message.clear();
        if (motionCapable && planet.avatars && presenting && stereo.focused && now()>=nextMotion) {
            auto sample=rig.pose(view.body.axes,stereo);
            if (sample.offset.length2()>4.) sample.offset=unit(sample.offset)*2.;
            if (net->out.size()<4096) net->sendLine("XRPOSE",motion::encode(sample));
            nextMotion=now()+.04;
        }
        if (planet.avatars && now() - lastLook > .25) {
            net->sendLine("LOOK", gazeYaw(), view.pitch);
            lastLook = now();
        }
        if (carEntry.active(view.seconds)) {
            previousFoot=view.body.foot;
            keyTurn={};
            jumpPressed=false;
            updateCamera(dt);
            return;
        }
        carEntry={};
        bool swimming = view.body.swimming(planet);
        // The host accepts analog vehicles but validates integer walking
        // commands. Quantize the stick in the same frame as keyboard movement.
        const bool stick=!boatId && std::hypot(vr.moveX,vr.moveY)>.28;
        const int walkInput = ui.passenger ? 0 : stick ? int(std::round(vr.moveY/std::hypot(vr.moveX,vr.moveY))) : forwardInput();
        const int sideInput = ui.passenger ? 0 : stick ? int(std::round(vr.moveX/std::hypot(vr.moveX,vr.moveY))) :
                                                    keys[ui.physical('D')] - keys[ui.physical('A')];
        if (walkInput || sideInput || jumpPressed || swimming || ui.flying || boatId || restGoal ||
            view.body.velocity.length2()>.001 || ui.flash) {
            if (view.self.dance) dance(0);
            director.selected=0;
        }
        if (ui.page!=Page::Play) director.selected=0;
        // Approaching the seat usually leaves the camera pointing into the
        // bench. Walk out on the seated side and let follow mode catch up.
        if (!boatId && restGoal==1 && view.self.bench && view.self.restAmount>.65 && walkInput>0 &&
            zoomSteps && !strafing()) {
            Vec exitDir=view.body.axes.local(view.self.seatFront);
            orbit=remainder(view.yaw-atan2(exitDir.x,-exitDir.z),6.28318530718);
        }
        if (walkInput || sideInput || jumpPressed || swimming || ui.flying ||
            view.body.velocity.length2()>.001) rest(0);
        // Bench use is a seated pose relative to a nearby world object.
        // Keep the last contact during the stand-up if the seat is removed.
        BenchSeat contact;
        if (restGoal==1 && view.self.seatId) {
            contact=nearbySeat(view.body.foot,blocks,view.self.seatId);
            if (!contact.id) rest(0);
        }
        view.self.restToward(restGoal,dt);
        if (view.self.posture==1 && restGoal==1) view.self.sitOn(contact);
        if (!view.self.posture) view.self.sitOn({});
        // Stand up in place before spending movement ticks. Keep a jump
        // press buffered and let gravity take over if support disappears.
        if (!boatId && view.self.restAmount>0. && !swimming && !ui.flying &&
            !checkFloor && view.body.velocity.length2()<=.001) {
            previousFoot=view.body.foot;
            walking=0.;
            elapsed=0.;
            keyTurn={};
            clearPreview();
            updateCamera(dt);
            return;
        }
        const int strafeInput = (boatId || strafing()) ? sideInput : 0;
        // Using right-click to sidestep is camera control, never a delete click.
        if (cameraButton == WM_RBUTTONDOWN && strafeInput) turning = true;
        elapsed += dt;
        while (elapsed >= tick) {
            elapsed -= tick;
            previousFoot = view.body.foot;
            if (ui.passenger) continue; // driven entirely by the host's hull updates
            Motion m;
            m.forward = boatId && !ui.passenger ? driveInput() : walkInput;
            m.strafe = boatId && !ui.passenger ? steering() : strafeInput;
            m.sprint = view.self.driving ? braking : sprintInput();
            if (braking) m.forward=analogCapable && !keys[ui.physical('S')] ? -pad.brake : 0.;
            m.flying = ui.flying;
            // Turn on the fixed movement tick so prediction and the server
            // both follow the same arc at any render rate. A held left drag
            // orbits independently, so let the player turn beneath it.
            const double angle = keyTurn.step((boatId || strafing()) ? 0 : sideInput);
            if (angle != 0.) {
                if (cameraButton == WM_LBUTTONDOWN)
                    orbit = remainder(orbit - angle, 6.28318530718);
                else
                    view.yaw = remainder(view.yaw + angle, 6.28318530718);
            }
            m.vertical = ui.flying ? keys[ui.physical(VK_SPACE)] -
                                      (keys[ui.physical(VK_SHIFT)] && !(ui.tool && ui.buildMode() && keys[VK_SHIFT]))
                         : view.body.swimming(planet)
                             ? keys[ui.physical(VK_SPACE)] - (keys[ui.physical(VK_CONTROL)] && !joining())
                             : int(jumpPressed);
            if (presenting && !boatId && (m.flying || swimming))
                m.vertical=int(vr.up)-int(vr.brake>.5 && !joining());
            m.waterJump = jumpPressed && !m.flying && !boatId && view.body.swimming(planet);
            jumpPressed = false;
            m.pitch = view.pitch;
            // An in-place turn still sends its facing to the server.
            if (angle == 0. && !m.forward && !m.strafe && !m.vertical && !view.body.swimming(planet) && !checkFloor &&
                !view.body.jumpBuffer && !view.body.carMotion.airTicks && !view.body.carMotion.tipTicks &&
                view.body.velocity.length2() == 0 && !(ui.drivingCar &&
                    wheelSlip(view.body.carMotion.pitch,view.body.carMotion.roll)>.15))
                continue;
            checkFloor = false;
            m.seq = ++sequence;
            if (orbit && cameraButton != WM_LBUTTONDOWN && (m.forward || m.strafe)) {
                double correction = orbit*(1.-exp(-9.*tick));
                view.yaw -= correction;
                orbit -= correction;
            }
            m.yaw = gazeYaw();
            Body before = view.body;
            predict(m);
            if (!boatId && !ui.flying && !swimming && (m.forward || m.strafe)) {
                Vec delta = view.body.foot-before.foot;
                double distance = (delta-before.axes.y*dot(delta,before.axes.y)).length();
                if (before.velocity.length2()<.001 && view.body.velocity.length2()<.001)
                    distance=std::min(delta.length(),distance*1.8);
                stride = std::remainder(stride+distance*2.73,6.28318530718);
            }
            if (!boatId && !ui.flying)
                sound.movement(before, view.body, planet, blocks, m.sprint != 0);
            pending.push_back(m);
            net->sendLine("MOVE", m.seq, m.yaw, m.forward, m.strafe, m.sprint, m.vertical, m.pitch, int(m.waterJump));
        }
        if (boatId) {
            if (auto* boat=hull(blocks,boatId)) seatRider(view.self,*boat);
            auto lights=view.vehicleLights.find(boatId);
            ui.headlights=lights!=view.vehicleLights.end() ? lights->second :
                automaticHeadlights(dot(sunlight(hourAt(planet,view.seconds)),unit(view.body.foot)));
        }
        bool onFoot = !boatId && !ui.flying && !swimming && view.body.velocity.length2() < .001;
        bool moving = walkInput || strafeInput;
        bool afloat = !boatId && !ui.flying && view.body.swimming(planet);
        double effort = afloat ? smooth(.46,2.68,view.body.velocity.length()) : (onFoot && moving ? 1. : 0.);
        walking = mix(walking, effort, 1-std::exp(-15*dt));
        updateCamera(dt);
        if (skew) return;
        if (ui.sculpting()) {
            updateBrush();
            return;
        }
        if (!canPoint() || !ui.tool) {
            clearPreview();
            return;
        }
        double yaw, pitch;
        Hit current;
        if (!pointerAim(yaw,pitch,true,current)) {
            view.fade = std::max(0., view.fade - dt * 4.7);
            if (!view.fade) view.hit = {};
            return;
        }
        bool active = current.valid && current.preview.center.length2()>1.;
        if (active) {
            current.preview.paint = ui.material==2 && ui.canWood ? woodPaint(ui.wood) : ui.finishes[ui.material];
            view.hit = current;
        }
        view.fade = std::clamp(view.fade + dt * (active ? 6. : -4.7), 0., 1.);
    }
    void draw(const fs::path* scenePhoto=nullptr) {
        ui.slewing=skew.has_value();
        ui.canLand=landingPoint().has_value();
        if (!ui.mapOpen() && (watchedMap>=0 || ui.remoteMap)) stopMap();
        if (ui.mapOpen()) {
            if (ui.floatingMap && now()>=mapMarkerAt) {
                mapMarkerAt=now()+.20;
                updateMapMarker();
            }
            const auto& focus=selectedPlanet();
            ui.solarMinute=int(hourAt(focus,view.seconds)*60) % 1440;
            ui.climate=focus.lunar ? 1 : focus.weather;
            const Vec here=ui.mapShowSelf && skew ? unit(skew->eye)*focus.radius : view.body.foot;
            ui.localWeather=ui.remoteMap ? cartography::radar::at(focus,{},here,view.seconds).band :
                cartography::radar::at(planet,view.fronts,here,view.seconds).band;
            if (ui.radar) {
                ui.weatherSecond=view.seconds;
                ui.radarFronts=ui.remoteMap || planet.lunar ? Forecasts{} : view.fronts;
            }
        }
        if (ui.environment() && !pendingEnvironment) {
            if (!ui.world.changed && !ui.world.sliding) ui.world.minute = localMinute();
            if (!ui.world.weatherChanged)
                ui.world.weather = weatherChoice(planet,view.fronts,view.body.foot,view.seconds);
        }
        if (ui.page == Page::Edit) {
            auto& e = ui.edit;
            if (e.handle < 0) e.shiftDown = keys[VK_SHIFT];
            if (e.handle < 0)
                projectHandles(e);
            if (renderer->editing.id != e.preview.id || renderer->editing.paint != e.preview.paint ||
                renderer->editing.finish != e.preview.finish || renderer->editing.size != e.preview.size ||
                (renderer->editing.stretch - e.preview.stretch).length2() > 1.e-14 ||
                (renderer->editing.center - e.preview.center).length2() > 1.e-14 ||
                (renderer->editing.axes.x - e.preview.axes.x).length2() > 1.e-14 ||
                (renderer->editing.axes.y - e.preview.axes.y).length2() > 1.e-14) {
                renderer->editing = e.preview;
                renderer->changed(blocks);
            }
        }
        // Interpolate fixed physics steps on high-refresh displays. Keep the
        // mouse orientation immediate and use the predicted pose for actions.
        View shown = view;
        if (ui.drivingCar && ui.page==Page::Play && !carEntry.active(view.seconds)) {
            shown.throttle=braking ? 0 : driveInput()>0 ? 1 : driveInput()<0 ? -1 : 0;
            shown.steeringInput=steering();
        }
        if ((ui.page == Page::Play || ui.page == Page::Build) && (previousFoot - view.body.foot).length2() < .25)
            shown.body.foot = previousFoot + (view.body.foot - previousFoot) * (elapsed / tick);
        shown.self.foot = shown.body.foot;
        shown.self.outfit = ui.outfit;
        shown.self.wardrobe = ui.wardrobe;
        shown.self.look = ui.look;
        // Draw each hull at the same interpolated pose as its passenger.
        // Never feed presentation interpolation back into prediction.
        std::vector<std::pair<Block*,Block>> poses;
        auto alignHull=[&](Visitor& rider,Vec bow) {
            if (auto* boat=hull(blocks,rider.seatId)) {
                rider.driving=automobile(boat->finish/2);
                if (std::none_of(poses.begin(),poses.end(),[&](const auto& pose){return pose.first==boat;})) {
                    poses.emplace_back(boat,*boat);
                    boat->center=rider.foot;
                    // The car already has full pitch and roll from chassis()
                    // or the remote hull. Uprighting it here loses bank and
                    // flips the driver's seat at the top of a rollover.
                    if (!rider.driving) {
                        Vec up=unit(rider.foot);
                        boat->axes=orient(up,cross(up,bow));
                    }
                }
                rider.foot=boat->center;
                seatRider(rider,*boat);
                if (rider.driving) {
                    rider.enclosed=!openCar(boat->finish/2);
                    rider.posture=1;
                    rider.restAmount=1.;
                    rider.movement=rider.air=rider.drawLight=0.;
                    rider.outfit&=~64;
                }
            }
        };
        if (boatId) alignHull(shown.self,shown.body.axes.forward(0.));
        for (bool passengers : {false,true})
            for (auto& other:shown.visitors)
                if (other.seatId && (other.vehicleSeat>0)==passengers && other.bench)
                    alignHull(other,other.seatFront);
        const double stamp=now();
        for (auto i=rolling.begin(); i!=rolling.end();) {
            const double t=(stamp-i->second.time)/.065;
            auto row=blockRows.find(i->first);
            if (t>=1. || row==blockRows.end() || boatId==i->first) { i=rolling.erase(i); continue; }
            Block& hull=blocks[row->second];
            if (std::none_of(poses.begin(),poses.end(),[&](const auto& pose){return pose.first==&hull;})) {
                poses.emplace_back(&hull,hull);
                hull.center=i->second.start+(hull.center-i->second.start)*t;
            }
            ++i;
        }
        if (carEntry.active(shown.seconds))
            if (auto* car=hull(blocks,carEntry.id)) carEntry.show(*car,shown,shown.seconds,shown.self);
        for (auto& other:shown.visitors) {
            auto it=nearby.find(other.id);
            if (it==nearby.end()) continue;
            const auto& entry=it->second.entry;
            if (entry.active(shown.seconds))
                if (auto* car=hull(blocks,entry.id)) entry.show(*car,shown,shown.seconds,other);
        }
        if (boatId && !zoomSteps && shown.self.driving && !carEntry.active(shown.seconds)) {
            if (auto* car=hull(blocks,boatId)) {
                // The cab follows the actual sprung chassis. Do not bank
                // the simulation frame used to predict the next input.
                shown.cockpit=true;
                // Keep the headset's horizon independent of suspension,
                // road camber and rollovers. Keep the eye in the seat.
                if (!shown.stereo && !presenting)
                    shown.body.axes={car->axes.x*-1.,car->axes.y,car->axes.z*-1.};
                shown.cameraOffset=driverEye(*car,shown.self.vehicleSeat)-shown.pivot();
            }
        }
        // Move the whole water frame together, including empty boats. The
        // poses vector restores mean-sea transforms after both eyes draw.
        if (planet.ocean && !shown.studio) {
            const ocean::Sea sea(planet,shown.seconds);
            const Vec listener=skew ? skew->eye : shown.eye();
            for (auto& boat:blocks) {
                if (!canoe(boat.finish/2) || boat.id==renderer->editing.id) continue;
                double fade=1.-smooth(68.,122.,(boat.center-listener).length());
                if (fade<=0.) continue;
                if (std::none_of(poses.begin(),poses.end(),[&](const auto& pose){return pose.first==&boat;}))
                    poses.emplace_back(&boat,boat);
                boat=sea.floatHull(boat,planet,fade);
            }
            auto buoy=[&](Visitor& who) {
                if (who.bench && who.seatId) {
                    if (auto* boat=hull(blocks,who.seatId); boat && canoe(boat->finish/2)) {
                        who.foot=boat->center;
                        seatRider(who,*boat);
                    }
                } else if (who.swim>.001 || who.air>.001) {
                    double fade=1.-smooth(68.,122.,(who.foot-listener).length());
                    if (fade<=0.) return;
                    const auto up=unit(who.foot);
                    // Remain in the wave frame through a surface jump.
                    if (who.swim<=.001 && sample(planet,up).height> -1.12) return;
                    who.foot=who.foot+up*(fade*sea.swimmer(who.foot,planet));
                }
            };
            const Vec start=shown.self.foot;
            buoy(shown.self);
            shown.body.foot=shown.body.foot+(shown.self.foot-start);
            for (auto& other:shown.visitors) buoy(other);
        }
        show::danceClock(shown.self,blocks);
        for(auto& other:shown.visitors) show::danceClock(other,blocks);
        preparePanels(&shown);
        if (presenting) {
            shown.stereo=&stereo;
            if (ui.inWorld && !shown.studio && !carEntry.active(shown.seconds)) {
                shown.self.tracking=rig.pose(shown.body.axes,stereo);
                shown.self.ownEyes=true;
                shown.self.eyeAnchor=shown.eye()+shown.self.tracking.offset;
            }
        }
        else {
            director.play(shown,blocks);
            if (director.selected) shown.cockpit=false;
        }
        // Only the presentation copy leaves the player. Detached controls
        // never touch character prediction, streaming requests or voice.
        if (skew) {
            shown.skew=true;
            shown.viewAxes=skew->viewAxes();
            shown.cockpit=false;
            shown.cameraOffset={};
            shown.body={skew->axes,skew->eye-skew->axes.y*1.68};
            shown.yaw=skew->yaw;
            shown.pitch=skew->pitch;
            shown.lens=1.;
        }
        if(visiting) {
            shown.remoteCamera=true;
            shown.visitors.clear();
            shown.fronts.clear();
            shown.wildlife=nullptr;
            shown.flashes.clear();
            shown.self={};
            renderer->draw(shown,emptySurface,win.w,win.h,ui,scenePhoto);
        } else {
            weatherCamera(shown);
            renderer->draw(shown,blocks,win.w,win.h,ui,scenePhoto);
        }
        for (auto& pose:poses) *pose.first=pose.second;
    }
    // Build-only picking, previews and edits.
    bool buildPointerFree() const {
        return ui.buildMode() && !view.self.restAmount && (presenting ? ui.vrPointer : zoomSteps!=0) && ui.drag < 0 && net &&
               !ui.help && !ui.chatting && ui.edit.handle < 0 && ui.edit.dimension < 0 &&
               (testing || presenting || GetForegroundWindow() == win.hwnd) &&
               !ui.worldInput() && !scrolling && !ui.world.sliding &&
               (presenting ? ui.space.target==Pane::None :
                (ui.mx >= 0 && ui.my >= 0 && ui.mx < win.w && ui.my < win.h &&
                 hitButton(win.w, win.h, ui.mx, ui.my, ui) == None));
    }
    bool canPoint() const {
        return ui.page==Page::Build && !cameraButton && ui.canBuild() && buildPointerFree();
    }
    Body camera() const {
        Body result = view.body;
        result.foot = result.foot + (view.eye()-result.eye());
        if (presenting && ui.firstPerson && view.self.driving && !carEntry.active(view.seconds)) {
            for (const auto& car:blocks) if (car.id==boatId) {
                result.foot=result.foot+(driverEye(car,view.self.vehicleSeat)-result.eye());
                break;
            }
        }
        if (presenting && ui.firstPerson)
            result.foot=result.foot+rigAxes(view.body.axes,snapYaw).world(stereo.head.offset);
        return result;
    }
    // The screen ray starts at the follow camera. A controller points
    // from its tracked hand, independently of the headset view.
    Body aimCamera() const {
        Body c=camera();
        if (presenting && ui.space.active) c.foot=c.foot+(ui.space.source-c.eye());
        return c;
    }
    Vec cursorRay() const {
        if (presenting) return ui.space.direction;
        const auto& axes = view.body.axes;
        Vec f = axes.forward(view.yaw, view.pitch);
        Vec r = axes.world({cos(view.yaw), 0, sin(view.yaw)});
        Vec u = cross(r, f);
        const double slope = viewScale * view.lens;
        return unit(f + r * ((2 * ui.mx - win.w) * slope / win.h) +
                    u * ((win.h - 2 * ui.my) * slope / win.h));
    }
    // Send the orbit offset in the avatar's frame alongside the original
    // ray. The host can reconstruct the visible face and cap player reach
    // independently of zoom. Older hosts still expect an eye-space ray.
    std::optional<Vec> buildOffset() const {
        if (!cameraBuild || presenting || boatId || view.self.bench) return {};
        return view.body.axes.local(aimCamera().eye()-view.body.eye());
    }
    template<class... Args> void sendBuild(const std::optional<Vec>& offset,const Args&... args) {
        if(offset) net->sendLine(args...,"CAMERA",*offset);
        else net->sendLine(args...);
    }
    void updateBrush(bool press=false) {
        view.brushCenter.reset();
        if (!canPoint()) return;
        // Keep a still stroke on its original patch as the surface rises
        // into the camera ray or drops away. Turning or walking retargets it.
        const Vec ray=cursorRay(), foot=unit(view.body.foot)*planet.radius;
        if (!brushing || (brushRay-ray).length2()>1.e-10 || (brushFoot-foot).length2()>.0004) {
            const Hit hit=pickSurfaceFrom(view.body,aimCamera().eye(),ray,planet,blocks,editReach);
            if (!hit.valid || hit.target) return;
            brushDirection=unit(hit.point);
            brushRock=hit.outcrop ? std::optional<Vec>(hit.point) : std::nullopt;
            brushRay=ray;
            brushFoot=foot;
        }
        const Vec point=brushRock ? *brushRock : surface(planet,brushDirection);
        const auto offset=buildOffset();
        if (!terrainVisibleFrom(view.body,offset ? aimCamera().eye() : view.body.eye(),planet,blocks,point)) return;
        view.brushCenter=point;
        if (press) {
            ++strokeId;
            brushing=true;
            if (!testing && !vrDispatch) SetCapture(win.hwnd);
        }
        const double t=now();
        if (brushing && (press || t>=nextDab)) {
            // A single flatten stamp levels its core completely. Repeating
            // it in place would only steepen the blended edge.
            const bool clearing=ui.terrainTool==int(TerrainTool::Clear);
            if (!press && (clearing || ui.terrainTool==int(TerrainTool::Flatten)) &&
                ui.brushRadius==lastBrushRadius &&
                (brushDirection-lastBrushDirection).length()*planet.radius<(clearing ? .25 : .04)*ui.brushRadius) return;
            sendBuild(offset,"SCULPT",ui.terrainTool,point,ui.brushRadius,strokeId);
            nextDab=t+.125;
            lastBrushDirection=brushDirection;
            lastBrushRadius=ui.brushRadius;
        }
    }
    double pointerRange(bool placing) const {
        if (placing && ui.canSnap) return placementReach;
        return (ui.material<tv || building(ui.material)) ? reach : 7.;
    }
    bool snapping() const { return ui.canSnap && ui.gridSnap && !joining(); }
    // Fallback for interaction keys, tracked controllers and older hosts.
    Hit pointerContact(bool placing) const {
        const Body camera=aimCamera();
        const double range=pointerRange(placing)+(camera.eye()-view.body.eye()).length();
        const Vec dir=cursorRay();
        if (!placing || !canoe(ui.material)) return pickSurface(planet,blocks,camera.eye(),dir,range);
        const Vec ray=camera.axes.local(dir);
        return aim(camera,atan2(ray.x,-ray.z),asin(std::clamp(ray.y,-1.,1.)),
                   planet,blocks,cell,range,ui.material);
    }
    bool pointerAim(double& yaw,double& pitch,bool placing,Hit& hit) const {
        if (placing && buildOffset()) {
            const Vec direction=cursorRay(), local=view.body.axes.local(direction);
            yaw=atan2(local.x,-local.z);
            pitch=asin(std::clamp(local.y,-1.,1.));
            const int item=ui.material;
            const double size=!structural(item) && (item<tv || building(item)) ? cell : 1.;
            hit=aimFrom(view.body,aimCamera().eye(),direction,planet,blocks,size,placementReach,
                        item,joining(),joining() ? std::nullopt : bearing,snapping() ? cell : 0.);
            return hit.valid;
        }
        const Hit contact=placing && presenting && vrContact ? *vrContact : pointerContact(placing);
        if (!contact.valid) return false;
        const double limit=pointerRange(placing);
        Vec delta=contact.point-view.body.eye();
        if (delta.length2()>limit*limit || delta.length2()<1.e-8) return false;
        const Vec ray=view.body.axes.local(unit(delta));
        yaw=atan2(ray.x,-ray.z);
        pitch=asin(std::clamp(ray.y,-1.,1.));
        const int item=placing ? ui.material : 0;
        const double size=!structural(item) && (item<tv || building(item)) ? cell : 1.;
        const bool join=placing && joining();
        hit=aim(view.body,yaw,pitch,planet,blocks,size,limit,item,join,
                placing && !join ? bearing : std::nullopt,placing && snapping() ? cell : 0.);
        return hit.valid && hit.target==contact.target && (hit.point-contact.point).length2()<.0025;
    }
    // Use the hit on the door, or project through the open top onto
    // the cushion plane. The vehicle's frame works at any yaw and size.
    int pickedSeat(const Block& b,Vec point,Vec ray) const {
        const int slot=b.finish/2;
        Vec p=b.axes.local(point-b.center), dir=b.axes.local(ray);
        const auto h=b.halfExtents();
        const bool side=std::abs(p.x)>.98*h.x;
        if (dir.y<-.12 && (!side || canoe(slot) || (openCar(slot) && p.y>0.))) {
            Vec floor=p+dir*((seatOffset(b,0).y-p.y)/dir.y);
            if (std::abs(floor.x)<h.x && std::abs(floor.z)<h.z) p=floor;
        }
        if (automobile(slot) && (std::abs(p.z)>.72*h.z || std::abs(p.x)<.055*b.size))
            return 0; // hood, trunk and centreline are a shortcut to drive
        double nearest=1e10;
        int chosen=0;
        for (int i=0;i<vehicleSeats(slot);++i) {
            Vec d=seatOffset(b,i)-p;
            double dist=d.x*d.x+d.z*d.z;
            if (dist<nearest) { nearest=dist; chosen=i; }
        }
        return chosen;
    }
    uint32_t objectAtPointer(uint32_t pressed=0,int* seatOut=nullptr,CursorGlyph* cursor=nullptr) {
        if (ui.page!=Page::Play || boatId || (!presenting && ui.firstPerson && ui.menu()) || ui.chatting || ui.help ||
            cameraButton || middleWalk.held || ui.drag>=0 || restGoal || view.self.posture ||
            carEntry.active(view.seconds) ||
            (!testing && !presenting && GetForegroundWindow()!=win.hwnd)) return 0;
        if (!ui.firstPerson && (ui.mx<0 || ui.my<0 || ui.mx>=win.w || ui.my>=win.h ||
            hitButton(win.w,win.h,ui.mx,ui.my,ui)!=None)) return 0;
        auto interactive = [&](const Block& b) {
            const int type=b.finish/2;
            if (hasDoor(b)) return assets[type].ready && b.withinReach(view.body.eye(),actionReach+doorway(b).leafWidth());
            return assets[type].ready && (vehicle(type) ||
                   (!view.body.swimming(planet) && (seating(type) || display(type) || eventRole(type)))) &&
                   b.withinReach(view.body.eye(),vehicle(type) ? vehicleReach : actionReach);
        };
        if (std::none_of(blocks.begin(),blocks.end(),interactive)) return 0;
        const auto& axes=view.body.axes;
        if (presenting && (!ui.vrPointer || ui.hover!=None)) return 0;
        const Vec ray=ui.firstPerson && !presenting ? axes.forward(view.yaw,view.pitch) : cursorRay();
        Vec local=axes.local(ray);
        // Hit-test the visible deck, then express the contact in the
        // host's water-relative frame for its independent reach check.
        Body from=aimCamera();
        std::vector<std::pair<Block*,Block>> floats;
        if (planet.ocean) {
            const ocean::Sea sea(planet,view.seconds);
            if (view.self.swim>.001)
                from.foot=from.foot+axes.y*sea.swimmer(view.body.foot,planet);
            for(auto& boat:blocks) if(canoe(boat.finish/2) && boat.withinReach(from.eye(),zoom+vehicleReach+15.)) {
                floats.emplace_back(&boat,boat);
                boat=sea.floatHull(boat,planet);
            }
        }
        Hit contact=aim(from,atan2(local.x,-local.z),asin(std::clamp(local.y,-1.,1.)),
                        planet,blocks,cell,zoom+vehicleReach+12.);
        for (const auto& [deck,still]:floats) {
            if (deck->id==contact.target)
                contact.point=still.center+still.axes.world(deck->axes.local(contact.point-deck->center));
            *deck=still;
        }
        uint32_t id=contact.target;
        if (!id) return 0;
        auto it=std::find_if(blocks.begin(),blocks.end(),[&](const Block& b){return b.id==id;});
        if (it==blocks.end() || !interactive(*it)) return 0;
        // Recheck from the player's eyes just as the server does. A third
        // person camera can see a car around a corner the player can't.
        const int slot=it->finish/2;
        const bool entrance=hasDoor(*it);
        const bool loft=entrance && doorHit(*it,contact.point,true);
        if (entrance && ((!loft && !doorHit(*it,contact.point)) || doorBlocked(*it,view.body.foot,loft))) return 0;
        const double limit=vehicle(slot) ? vehicleReach : actionReach;
        double yaw=0.,pitch=0.;
        auto visible=[&](Vec point) {
            Vec delta=point-view.body.eye();
            if (delta.length2()<1e-8) return false;
            Vec d=axes.local(unit(delta));
            yaw=atan2(d.x,-d.z);
            pitch=asin(std::clamp(d.y,-1.,1.));
            const Hit actual=aim(view.body,yaw,pitch,planet,blocks,cell,limit);
            return actual.target==id && (!entrance || doorHit(*it,actual.point,loft));
        };
        if (!visible(contact.point)) {
            if (entrance) {
                auto d=doorway(*it,loft);
                auto jamb=[&](double sign) {
                    return visible(it->center+it->axes.world({sign*.51*d.width,d.bottom()+d.height*.54,d.hinge()}));
                };
                if (!jamb(1.) && !jamb(-1.)) return 0;
            } else if (!visible(it->center) && !visible(it->closestPoint(view.body.eye()))) return 0;
        }
        int seat=0;
        if (entrance) {
            if (pressed==id && net) net->sendLine("DOOR",id,yaw,pitch,int(!doorOpen(*it,loft)));
        } else if (vehicle(slot)) {
            if (automobile(slot) && flooded(planet,*it)) return 0;
            if (canoe(slot) && (!planet.ocean || fabs(it->center.length()-planet.radius-canoeFreeboard*it->size)>.15)) return 0;
            seat=pickedSeat(*it,contact.point,ray);
            for (const auto& peer:nearby)
                if (peer.second.target.seatId==id && peer.second.target.vehicleSeat==seat) return 0;
            if (pressed==id && seat==pressedSeat && net) net->sendLine("BOARD",id,yaw,pitch,seat);
        } else if (eventRole(slot)==show::Camera) {
            if (pressed==id) director.toggle(id,view.seconds);
        } else if (eventRole(slot)==show::Pad) {
            if (pressed==id) dance(view.self.dance ? 0 : 1+show::cue(*it)%3);
        } else if (display(slot) || eventRole(slot)) {
            if (pressed==id && net) net->sendLine("POWER",id,yaw,pitch);
        } else {
            if (!nearbySeat(view.body.foot,blocks,id).id) return 0;
            if (pressed==id) rest(1,id);
        }
        if (seatOut) *seatOut=seat;
        if (cursor) *cursor=interactionGlyph(slot,entrance ? doorOpen(*it,loft) : it->finish%2==0,seat!=0,entrance);
        return id;
    }
    BuildPick pickBuild(bool removing) const {
        if (ui.sculpting() || !buildPointerFree() || (!removing && (!ui.canBuild() || !ui.canEdit))) return {};
        const Vec eye=view.body.eye(), origin=aimCamera().eye(), ray=cursorRay();
        const double limit=editReach;
        const Block* preview=ui.page==Page::Edit ? &ui.edit.preview : nullptr;
        const bool fromCamera=buildOffset().has_value();
        auto contact=pickSurfaceFrom(view.body,origin,ray,planet,blocks,limit,preview,true);
        const bool clearing=!ui.hasBlocks || ui.labels[2]!="-";
        if (!contact.target) return {};
        auto row=blockRows.find(contact.target);
        if (row==blockRows.end()) return {};
        const auto& piece=blocks[row->second];
        const int slot=piece.finish/2;
        if ((slot<tv && !ui.hasBlocks) || (!clearing && (slot<tv || (building(slot) && !door(slot))))) return {};
        if (vehicle(slot) && (boatId==piece.id || std::any_of(nearby.begin(),nearby.end(),
            [&](const auto& peer) { return peer.second.target.seatId==piece.id; }))) return {};
        // Aim at the object on the server, including when its unsaved
        // preview has moved away from the originally selected face.
        const bool selected=preview && preview->id==piece.id;
        const Vec source=fromCamera ? origin : eye;
        Vec delta=(selected ? ui.edit.pickedPoint : contact.point)-source;
        if (delta.length2()<1.e-8) return {};
        const Vec direction=unit(delta);
        const double range=editReach;
        auto actual=pickSurfaceFrom(view.body,source,direction,planet,blocks,range,nullptr,true);
        if (actual.target!=piece.id || (!selected && (actual.point-contact.point).length2()>=.0025)) return {};
        auto local=view.body.axes.local(direction);
        return {piece.id,atan2(local.x,-local.z),asin(std::clamp(local.y,-1.,1.)),actual.point};
    }
    void removePick(const BuildPick& target) {
        if (target.object && targetedRemove)
            sendBuild(buildOffset(),"ACT",1,target.yaw,target.pitch,ui.material,"TARGET",target.object);
        else if (target.object)
            net->sendLine("ACT",1,target.yaw,target.pitch,ui.material);
    }
    bool overPress(int x,int y) const {
        return abs(x-GET_X_LPARAM(objectDown))<=3 && abs(y-GET_Y_LPARAM(objectDown))<=3;
    }
    void updateHandCursor() {
        if (skew) {
            handHover=nullptr;
            ui.crosshairAction=CursorGlyph::Count;
            return;
        }
        CursorGlyph glyph=CursorGlyph::Count;
        const bool blocked=presenting && (!ui.vrPointer || ui.space.target!=Pane::None ||
            ui.space.drag!=Pane::None || ui.vrTyping || carried.id);
        if (!blocked && presenting && deleteTarget) glyph=CursorGlyph::Trash;
        else if (!blocked && ui.buildMode()) {
            if (!cameraButton && pickBuild(false)) glyph=CursorGlyph::Edit;
            if (cameraButton==WM_RBUTTONDOWN && pressedBuild) {
                if (turning || !overPress(ui.mx,ui.my) || !buildPointerFree() ||
                    !pressedBuild.same(pickBuild(false)))
                    pressedBuild={};
                else glyph=CursorGlyph::Trash;
            }
        } else if (!blocked) objectAtPointer(0,nullptr,&glyph);
        ui.crosshairAction=(presenting || ui.firstPerson) ? glyph : CursorGlyph::Count;
        HCURSOR hand=(presenting || ui.firstPerson) ? nullptr : renderer->ui.actionCursor(glyph);
        if (hand==handHover) return;
        handHover=hand;
        POINT pos;
        if (GetCursorPos(&pos) && WindowFromPoint(pos)==win.hwnd &&
            ScreenToClient(win.hwnd,&pos) && pos.x>=0 && pos.y>=0 && pos.x<win.w && pos.y<win.h)
            SetCursor(hand ? hand : LoadCursor(nullptr,IDC_ARROW));
    }
    bool joining() const {
        return ui.page == Page::Build && ui.tool && structural(ui.material) &&
               (keys[VK_CONTROL] || (presenting && vr.brake>.5));
    }
    void action(int key) {
        if (ui.sculpting()) return;
        if (key==1) {
            if (!cameraButton) removePick(pickBuild(true));
            return;
        }
        if (!canPoint() || (!ui.tool && key == 0)) return;
        double yaw, pitch;
        Hit hit;
        if (!pointerAim(yaw,pitch,key==0,hit)) return;
        auto send = [&](auto... options) {
            auto commit=[&](auto... args) {
                auto offset=key==0 ? buildOffset() : std::nullopt;
                if (key==0 && snapping()) sendBuild(offset,"ACT",key,yaw,pitch,ui.material,args...,"SNAP");
                else sendBuild(offset,"ACT",key,yaw,pitch,ui.material,args...);
            };
            if (key==0 && bearing && !joining()) commit(options...,"TURN",*bearing);
            else commit(options...);
        };
        if (key == 0 && ui.material == 2 && ui.canWood)
            send(ui.wood);
        else if (key == 0 && ui.finishes[ui.material])
            send(joining() ? "JOIN PAINT" : "PAINT",ui.finishes[ui.material]);
        else if (key == 0 && joining())
            send("JOIN");
        else
            send();
    }
    void chooseAudio() {
        ui.audioPage=true;
        ui.dropdown=-1;
        ui.audioIssue.clear();
        ui.naming=ui.editing=ui.selectAll=false;
        for (int i=0;i<2;++i) {
            auto& list=ui.devices[i];
            // Reopening Audio in the same edit keeps the uncommitted selection.
            auto selected = list.empty() ? audioDevices[i] : list[ui.selectedDevice[i]];
            list=Sound::devices(i==0);
            if (list.empty()) list.emplace_back("Default");
            auto choice=std::find(list.begin(),list.end(),selected);
            ui.selectedDevice[i]=int(choice-list.begin());
            if (choice==list.end()) {
                list.push_back(selected);
                ui.audioIssue="Device offline. Choose Default or reconnect it.";
            }
        }
    }
    void toggleMic() {
        if (!ui.inWorld || !net) return;
        if (!ui.voiceAvailable) {
            chatLine(L"",L"This server does not support voice chat.");
            return;
        }
        ui.audioIssue.clear();
        if (!sound.microphone(audioDevices[0],!ui.micLive)) {
            ui.audioIssue="Check your microphone and Windows permissions.";
            reportFailure(ui.audioIssue);
        }
        ui.micLive=sound.capturing();
        if (!ui.micLive) ui.speaking.erase(sessionName);
        if (ui.audioIssue.empty()) chatLine(L"",ui.micLive ? L"Microphone on." : L"Microphone muted.");
    }
    void settings(bool apply) {
        if (apply && !ui.devices[0].empty()) {
            auto out=ui.devices[1][ui.selectedDevice[1]];
            auto mic=ui.devices[0][ui.selectedDevice[0]];
            ui.audioIssue.clear();
            if (out!=audioDevices[1] || outputFallback) {
                if (sound.selectOutput(out)) outputFallback=false;
                else if (out!=audioDevices[1]) {
                    ui.audioPage=true;
                    ui.graphicsPage=ui.keyPage=false;
                    ui.audioIssue="Speaker unavailable. Choose a different output.";
                    return;
                }
            }
            if (ui.micLive && mic!=audioDevices[0] && !sound.microphone(mic,true)) {
                ui.micLive=false;
                ui.audioPage=true;
                ui.graphicsPage=ui.keyPage=false;
                ui.audioIssue="Microphone unavailable. Voice muted.";
                return;
            }
            audioDevices={mic,out};
        }
        ui.audioPage=false;
        ui.dropdown=-1;
        // VR may be submitting a frame when a controller clicks Save.
        // Switch only between frames, with no acquired eye images.
        pendingVR=apply && vrModeEdited && ui.draftVR!=bool(headset);
        if (pendingVR) { if(skew) toggleSkew(); return; }
        bool rejoin = apply && ui.inWorld && ui.player != ui.draft;
        const bool floating=ui.floatingSettings;
        if (floating && ui.page==Page::Edit) saveEdit();
        clearInput();
        ui.naming = ui.editing = ui.selectAll = false;
        if (!floating) ui.page = ui.inWorld ? Page::Paused : Page::Welcome;
        syncCursor();
        if (!apply)
            return;
        preferVR=ui.draftVR;
        if (vrOptions.leftHanded!=ui.draftControls.leftHanded) releaseVR();
        vrOptions=ui.draftControls;
        ui.vrIssue.clear();
        ui.player = ui.draft;
        ui.showTags = ui.draftTags;
        ui.aa = ui.draftAA;
        ui.groundDensity=ui.draftGroundDensity;
        ui.treeVisibility=ui.draftTreeVisibility;
        renderer->setVegetation({ui.groundDensity,ui.treeVisibility});
        ui.bindings = ui.draftKeys;
        ui.message.clear();
        if (rejoin) {
            // The server keys saved positions by username. Rejoin with the
            // selected profile and only write it after the server accepts it.
            menu();
            connect(true);
        } else if (!saveProfile()) {
            reportFailure("Could not save the player profile.");
        }
    }
    void beginEdit() {
        if (!canPoint() || ui.tool)
            return;
        if (!ui.canEdit) {
            reportFailure("Update the server to edit objects.");
            return;
        }
        auto hit=pickBuild(false);
        if (hit.object) selectObject(blocks[blockRows.at(hit.object)],hit.yaw,hit.pitch,hit.point);
    }
    void selectObject(const Block& b, double yaw, double pitch, Vec point) {
        finishSubmittedEdit();
        continueId = 0;
        pickYaw = yaw;
        pickPitch = pitch;
        pickOffset = buildOffset();
        clearPreview();
        jumpPressed = false;
        ui.page = Page::Edit;
        previewHistory.clear();
        ui.edit = {};
        ui.space[Pane::Handles].open=false;
        ui.edit.preview = ui.edit.source = b;
        ui.edit.pickedPoint = point;
        ui.edit.savedStretch=b.stretch;
        ui.edit.savedSize=b.size;
        projectEdit();
    }
    void projectEdit() {
        auto& e = ui.edit;
        projectHandles(e);
        e.valid = canBuildAt(e.preview, blocks, planet) && !e.preview.overlaps(view.body.foot) &&
                  e.preview.withinReach(view.body.eye(), editReach);
        if (e.valid) {
            e.savedOffset = e.offset;
            e.savedRotation = e.rotation;
            e.savedTilt = e.tilt;
            e.savedStretch=e.preview.stretch;
            e.savedSize=e.preview.size;
        }
    }
    // Store one pose per gesture, independent of how many mouse events
    // arrive. Once saved, the server owns undo including conflicts.
    void rememberPreview() {
        if (previewHistory.size()==32) previewHistory.pop_front();
        auto& pose=previewHistory.emplace_back(ui.edit);
        pose.handle=pose.dimension=-1;
        pose.input.clear();
    }
    void undoBuild() {
        if (ui.drag>=0 || ui.sculpting()) return;
        if (ui.page==Page::Edit) {
            auto& e=ui.edit;
            if (e.dimension>=0 && !e.input.empty()) {
                e.input.clear();
                return;
            }
            if (e.handle>=0) drop();
            while (!previewHistory.empty()) {
                auto pose=std::move(previewHistory.back());
                previewHistory.pop_back();
                if ((e.offset-pose.offset).length2()<1.e-14 && fabs(e.rotation-pose.rotation)<1.e-8 &&
                    fabs(e.tilt-pose.tilt)<1.e-8 && (e.preview.stretch-pose.preview.stretch).length2()<1.e-14 &&
                    fabs(e.preview.size-pose.preview.size)<1.e-8 && e.preview.paint==pose.preview.paint &&
                    e.preview.finish==pose.preview.finish) continue;
                e=std::move(pose);
                e.shiftDown=keys[VK_SHIFT];
                projectEdit();
                return;
            }
        }
        if (canUndo && net) net->sendLine("UNDO_DELETE");
    }
    void finishDimension() {
        auto& e = ui.edit;
        if (e.dimension < 0) return;
        if (!e.input.empty() && e.input != ".") {
            // Centimetres for construction pieces, percent for props.
            const double value = std::stod(e.input);
            if (value > 0.) {
                rememberPreview();
                e.resize(e.dimension, value / 100.);
                projectEdit();
            }
        }
        e.dimension = -1;
        e.input.clear();
    }
    void endPreview(bool holdPose=false) {
        drop();
        // Keep drawing exactly the pose sent to the server while the next
        // tool waits for the authoritative BLOCK or a rejection.
        if (holdPose) {
            auto& e=ui.edit;
            auto pose=transformed(e.source,e.savedOffset,e.savedRotation,e.savedTilt);
            pose.paint=e.preview.paint;
            pose.finish=e.preview.finish;
            pose.stretch=e.savedStretch;
            pose.size=e.savedSize;
            renderer->editing=pose;
            awaitingEdit=pose.id;
        } else renderer->editing={};
        renderer->changed(blocks);
        ui.edit = {};
        ui.page = Page::Build;
    }
    void saveEdit(bool keepSelection = false) {
        if (!keepSelection)
            continueId = 0;
        if (ui.page != Page::Edit)
            return;
        finishDimension();
        const auto& e = ui.edit;
        // Keep the last valid pose if the drag ended inside an obstruction.
        bool changed = e.savedOffset.length2() > 1.e-12 || fabs(e.savedRotation) > 1.e-7 ||
                       fabs(e.savedTilt) > 1.e-7 || (e.savedStretch-e.source.stretch).length2()>1.e-14 ||
                       fabs(e.savedSize-e.source.size) > 1.e-7 ||
                       e.preview.paint != e.source.paint || e.preview.finish != e.source.finish;
        if (!changed && keepSelection && e.valid) {
            drop();
            return;
        }
        if (changed) {
            if (keepSelection)
                continueId = e.source.id;
            if (!e.source.prop())
                sendBuild(pickOffset,"EDIT", e.source.id, e.source.center, e.source.axes.x, e.source.axes.y,
                              e.savedOffset, e.savedRotation, e.savedTilt, pickYaw, pickPitch, e.preview.paint,
                              -1,e.source.stretch,e.savedStretch);
            else
                sendBuild(pickOffset,"EDIT", e.source.id, e.source.center, e.source.axes.x, e.source.axes.y,
                              e.savedOffset, e.savedRotation, e.savedTilt, pickYaw, pickPitch, e.preview.paint,
                              -2, e.source.size, e.savedSize,
                              e.preview.finish == e.source.finish ? -1 : 1 - e.preview.finish % 2);
        }
        endPreview(changed && keepSelection);
    }
    void mouseDelta(int x, int y) {
        view.yaw = remainder(view.yaw + x * .00195 * view.lens, 6.28318530718);
        view.pitch = std::clamp(view.pitch - y * .00195 * view.lens, -1.553, 1.553);
    }
    void setBuilding(bool enabled) {
        if (enabled) ui.space.hidden=false;
        middleWalk = {};
        saveEdit();
        drop();
        clearPreview();
        ui.help = false;
        ui.mode = 0;
        ui.terrainTool = -1;
        ui.tool = enabled && presenting && ui.attached && ui.available(ui.material);
        ui.toolsOpen = enabled;
        bearing.reset();
        turnWheel=0;
        ui.page = enabled ? Page::Build : Page::Play;
        if (enabled && !zoomSteps && !presenting) {
            zoomSteps = followSteps;
            updateCamera(1.);
        }
        syncCursor();
        pointer(ui.mx,ui.my);
    }
    void togglePanel(bool player) {
        middleWalk = {};
        saveEdit();
        drop();
        clearPreview();
        ui.help = false;
        auto& open = player ? ui.playerOpen : ui.backpackOpen;
        open = !open;
        ui.variantItem=0;
        syncCursor();
        pointer(ui.mx,ui.my);
    }
    void openWorld() {
        const bool fromSettings = ui.settingsOpen();
        if (!ui.admin || !ui.inWorld || (ui.page != Page::Paused && !fromSettings)) return;
        ui.floatingSettings = false;
        ui.naming = false;
        panel(Page::Environment);
        ui.world.typing = ui.world.naming = ui.selectAll = false;
        if (!ui.world.waiting) ui.world.confirm = false;
        if (!pendingEnvironment && !worldDirty() && !ui.world.waiting) {
            auto& d = ui.world;
            d = {};
            d.name = ui.worldName;
            d.systemEnabled=!legacyHello;
            d.bodyIndex=planet.bodyIndex;
            d.weatherMask=climateProfile(planet).modes;
            d.solar=d.bodyIndex!=0;
            d.seed=planet.bodyIndex ? planet.systemSeed : planet.seed;
            d.currentRadius=int(planet.bodyIndex ? planet.homeRadius : planet.radius);
            d.radius=std::min(d.currentRadius,maxNewRadius);
            d.allBiomes=d.currentAll=planet.allBiomes;
            d.input=std::to_string(d.seed);
            d.minute = localMinute();
            d.weather = weatherChoice(planet,view.fronts,view.body.foot,now()-epoch);
        }
        ui.world.fromSettings = fromSettings;
        syncCursor();
        pointer(ui.mx,ui.my);
    }
#include "atlas.inl"
    double mapMarkerAt=0.;
    void updateMapMarker() {
        if (!ui.mapShowSelf) {
            ui.playerX=ui.playerY=.5;
            return;
        }
        const Vec n=skew ? unit(skew->eye) : view.body.axes.y;
        ui.playerX=.5+atan2(n.z,n.x)/6.283185307179586;
        ui.playerY=acos(std::clamp(n.y,-1.,1.))/3.141592653589793;
    }
    void centerMap() {
        updateMapMarker();
        ui.mapX=ui.playerX;
        ui.mapY=ui.playerY;
        panMap(ui,win.w,win.h,0,0);
    }
    void closeMap() {
        stopMap();
        ui.targetMap=ui.panning=ui.mapDragged=false;
        if (ui.page==Page::Map) play();
        ui.floatingMap=false;
        ui.space[Pane::Map].open=false;
    }
    void panel(Page page) {
        if (page==Page::Map && presenting && ui.inWorld) {
            if (ui.floatingMap) return closeMap();
            ui.floatingMap=true;
            ui.targetMap=false;
        } else {
            clearInput();
            ui.help=false;
            ui.page=page;
            ui.hover=hitButton(win.w,win.h,ui.mx,ui.my,ui);
        }
        if (page==Page::Map) {
            openMap();
            ui.hover=hitButton(win.w,win.h,ui.mx,ui.my,ui);
        }
    }
    void mapButton(int id) {
        if (id==MapClose) return closeMap();
        if (id==MapSelector || id==MapDismiss) {
            ui.targetMap=false;
            ui.mapMenu=id==MapSelector && !ui.mapMenu;
            return;
        }
        if (id>=MapBodyRow && id<MapBodyRow+mapBodyCount) {
            int slot=id-MapBodyRow;
            if (atlasCapable && ui.mapMenu && !ui.mapBodies[slot].empty() && slot!=ui.mapBody)
                selectMap(slot);
            ui.mapMenu=false;
            return;
        }
        if (id==Teleport && ui.targetMap && ui.canTeleport && net) {
            if (ui.page==Page::Edit) saveEdit();
            if (ui.remoteMap) net->sendLine("ORBIT",selectedPlanet().systemSeed,ui.mapBody,ui.targetX,ui.targetY);
            else net->sendLine("TELEPORT",ui.targetX,ui.targetY);
            return closeMap();
        }
        if (id==MapView) {
            ui.targetMap=false;
            pressedDestination=mapDestination();
            ui.mapDownX=ui.mx;
            ui.mapDownY=ui.my;
            ui.mapDragged=false;
            ui.panning=true;
            if (!testing && !vrDispatch) SetCapture(win.hwnd);
        }
        if (id==Radar && !ui.mapAirless) {
            ui.radar=!ui.radar;
            saveViewAt=now()+.5;
        }
    }
    void mouseMotion(int dx, int dy) {
        if (slewing()) return skew->look(dx,dy);
        // Track the gesture even while another button or first person owns
        // the camera. Each raw delta is applied to the view exactly once.
        middleWalk.motion(dx,dy);
        if (ui.firstPerson) return mouseDelta(dx,dy);
        // Relative input keeps a held drag turning past the window edges.
        // The pointer itself remains visible and free to use on release.
        if (cameraButton) {
            turnX += dx;
            turnY += dy;
            if (!turning && std::abs(turnX)<=3 && std::abs(turnY)<=3) return;
            turning = true;
            dx = turnX;
            dy = turnY;
            turnX = turnY = 0;
        } else if (!middleWalk.dragged) {
            // Ignore click jitter. Once steering begins use only fresh
            // deltas, with no wait for the tap timer or accumulated jump.
            return;
        }
        double angle = dx*.004*view.lens;
        if (cameraButton == WM_LBUTTONDOWN) orbit = remainder(orbit+angle,6.28318530718);
        else orbit = 0;
        view.yaw = remainder(view.yaw + angle,6.28318530718);
        view.pitch = std::clamp(view.pitch-dy*.004*view.lens,-1.553,1.553);
    }
    void pointer(int x, int y) {
        if (ui.page == Page::Edit && ui.edit.handle >= 0) {
            ui.edit.drag(x, y);
            projectEdit();
        }
        if (testing && (cameraButton || middleWalk.held)) mouseMotion(x-ui.mx,y-ui.my);
        if (scrolling)
            scrollList(ui, win.w, win.h, y);
        if (ui.environment() && ui.world.sliding)
            changeWorldSlider(ui, win.w, win.h, x);
        if (ui.graphicsSlider!=None)
            changeVegetation(ui,win.w,win.h,x);
        if (ui.panning) {
            if (ui.mapDragged)
                panMap(ui, win.w, win.h, x - ui.mx, y - ui.my);
            else if (abs(x - ui.mapDownX) > (presenting ? 14 : 4) || abs(y - ui.mapDownY) > (presenting ? 14 : 4)) {
                ui.mapDragged = true;
                panMap(ui, win.w, win.h, x - ui.mapDownX, y - ui.mapDownY);
            }
        }
        ui.mx = x;
        ui.my = y;
        if (ui.dragging()) ui.variantItem=0;
        ui.hover = hitButton(win.w, win.h, x, y, ui);
    }
    void drop() {
        brushing=false;
        ui.origin = ui.drag = -1;
        ui.edit.handle = -1;
        pressedObject = 0;
        pressedBuild = {};
        ui.panning = turning = scrolling = ui.world.sliding = false;
        ui.graphicsSlider=None;
        cameraButton = 0;
        if (!middleWalk.held && GetCapture() == win.hwnd)
            ReleaseCapture();
    }
    void shareOutfit() {
        if (!ui.canWear) return;
        if (styleCapable)
            net->sendLine("WEAR", ui.outfit, ui.wardrobe, ui.look.bodyType, ui.look.skinTone, ui.look.hairColor);
        else net->sendLine("WEAR", ui.outfit, ui.wardrobe);
    }
    void setFlashlight(bool on) {
        if (boatId || ui.flash == on || (on && !ui.hasFlashlight)) return;
        if (on) rest(0);
        ui.flash = on;
        if (ui.canShareLight) net->sendLine("FLASH", int(on));
    }
    void expandItem(int item) {
        ui.variantItem = item;
        ui.variantX = ui.mx;
        ui.variantY = ui.my;
    }
    void setEquipped(int slot, int item) {
        if (isHand(slot)) {
            ui.hands[slot - Hand] = item;
        } else if (slot == Accessory) {
            ui.hasFlashlight = item == flashlightItem;
            if (!ui.hasFlashlight)
                setFlashlight(false);
        } else if (isGarment(slot)) {
            int bit = 1 << (slot - Garment);
            ui.outfit = item > 0 ? ui.outfit | bit : ui.outfit & ~bit;
            shareOutfit();
        } else
            return;
        saveProfile();
    }
    void releaseItem() {
        const int id = ui.hover, item = ui.drag;
        // A trigger squeeze can move the laser many pixels without ever
        // leaving a tile. Preserve drops onto a different slot or panel.
        const bool sameTile=vrDispatch && (ui.origin<0 ? id==Item+item : isAction(id) && id==ui.origin);
        if (ui.dragging() && !sameTile) {
            if (isAction(id)) {
                auto& target = ui.shortcuts[id-ActionSlot];
                if (isAction(ui.origin)) std::swap(target,ui.shortcuts[ui.origin-ActionSlot]);
                else target = item;
                saveProfile();
            } else if (ui.gear() && accepts(id, item)) {
                if (isHand(id) && isHand(ui.origin)) {
                    std::swap(ui.hands[id - Hand], ui.hands[ui.origin - Hand]);
                    saveProfile();
                } else
                    setEquipped(id, item);
            } else if (ui.origin >= 0 && ui.catalog() &&
                       (id == PanelBody || isItem(id) || (id >= InventoryTab && id <= ClothingTab))) {
                if (isAction(ui.origin)) {
                    ui.shortcuts[ui.origin-ActionSlot] = 0;
                    saveProfile();
                } else setEquipped(ui.origin, -1);
                button(item < flashlightItem    ? UiState::materialTab(item-1)
                       : item == flashlightItem || item == backpackItem ? EquipmentTab
                                                : ClothingTab);
            }
        } else if (ui.origin == Accessory) {
            button(Accessory);
        } else if (isGarment(ui.origin)) {
            setEquipped(ui.origin, -1);
            expandItem(firstClothing+ui.origin-Garment);
        } else if (isAction(ui.origin) && ui.origin == id) {
            button(id);
        } else if (isHand(ui.origin) || (ui.catalog() && id == Item + item)) {
            button(Item + item);
        }
        drop();
    }
    void cycleColor() {
        if (!ui.showPalette())
            return;
        unsigned current = ui.page == Page::Edit ? (ui.woodPalette() ? woodIndex(ui.edit.preview.paint)
                                                                     : ui.edit.preview.paint)
                                                 : ui.wood;
        button(Swatch + (current + 1) % ui.colors());
    }
    bool pendingEnvironment = false;
    double nextAdmin = 0;
    int localMinute() const {
        return int(localHour(planet, now() - epoch, view.body.foot)*60+.00001) % 1440;
    }
    bool worldDirty() const {
        const auto& d = ui.world;
        return d.changed || d.weatherChanged;
    }
    // Keep the most recent slider position, including changes queued while
    // the server acknowledges the last update. Closing the window never drops it.
    void sendWorldChanges() {
        if (!net || !ui.admin || !ui.inWorld || pendingEnvironment || now() < nextAdmin) return;
        auto& d = ui.world;
        if (worldDirty()) {
            net->sendLine("ENV", d.changed ? d.minute : -1, !d.changed && planet.dayMinutes == 0, d.weatherChanged ? d.weather : -1);
            d.changed = d.weatherChanged = false;
            pendingEnvironment = true;
        } else if (d.waiting && !d.sent) {
            if (d.confirm && legacyHello) net->sendLine("REGENERATE",d.seed,d.input,std::quoted(d.name),d.currentRadius,d.radius);
            else if (d.confirm) net->sendLine("REGENERATE", d.seed, d.input, std::quoted(d.name),
                                         d.currentRadius, d.radius, int(d.currentAll), int(d.allBiomes));
            else net->sendLine("SETSPAWN");
            d.sent = true;
        }
    }
    void worldButton(int id) {
        auto& d = ui.world;
        if (!ui.admin || id == WorldBack || id == WorldCancel) {
            if (d.waiting) return;
            if (d.confirm && ui.admin)
                d.confirm = false;
            else if (d.fromSettings && ui.admin) {
                ui.floatingSettings = presenting;
                panel(presenting ? Page::Play : Page::Settings);
            } else
                panel(Page::Paused);
            d.typing = d.naming = d.sliding = ui.selectAll = false;
            return;
        }
        if (d.waiting || !net)
            return;
        if (id == WorldNameInput && d.confirm) {
            d.naming=ui.selectAll=true;
            return;
        }
        d.naming=false;
        d.sizing = id == CircumferenceBar || id == DefaultCircumference;
        d.typing = ui.selectAll = id == SeedInput;
        if (d.typing) std::fill_n(keys,256,false);
        d.status.clear();
        if (!d.systemEnabled && (id==SolarTab || id==AllBiomes)) {
            d.status="Update the server to use solar systems.";
        } else if (id==WorldTab || id==SolarTab) {
            d.solar=id==SolarTab;
        } else if(id==AllBiomes) {
            d.allBiomes=!d.allBiomes;
        } else if(id>=BodyTravel && id<BodyTravel+7 && d.solar) {
            const int dest=id-BodyTravel;
            const auto system=systemSpec(planet);
            if(dest>=system.count || dest==planet.bodyIndex) return;
            if(system.bodies[dest].kind==2) {
                if(headset) { d.status="Use desktop mode for a gas giant descent."; return; }
                if(skew) toggleSkew();
                play();
                toggleSkew();
                if(skew) gasDive=now();
                return;
            }
            d.waiting=d.sent=true;
            d.status="Travelling to "+system.bodies[dest].name(dest)+"...";
            net->sendLine("ORBIT",d.seed,dest);
        } else if (id == SetSpawn) {
            d.waiting = true;
        } else if (id == DefaultCircumference) {
            d.radius = defaultPlanetRadius;
        } else if (id == TimeBar || id == CircumferenceBar) {
            d.sliding = true;
            if (!testing && !vrDispatch) SetCapture(win.hwnd);
            changeWorldSlider(ui, win.w, win.h, ui.mx);
        } else if (id >= TimePreset && id < TimePreset + 4) {
            d.minute = presetMinutes[id - TimePreset];
            d.changed = true;
        } else if (id >= WeatherChoice && id < WeatherChoice + 6) {
            if(!(d.weatherMask&(1<<(id-WeatherChoice)))) return;
            d.weather = id - WeatherChoice;
            d.weatherChanged = true;
        } else if (id == RandomSeed) {
            d.input = std::to_string(hash32(GetTickCount() ^ d.seed));
        } else if (id == SwitchSeed) {
            if(planet.bodyIndex) d.status="Return home to regenerate the system.";
            else if (!d.valid())
                d.status = "Change the size or enter a new seed from 0 to 4294967295.";
            else
                d.confirm = true;
        } else if (id == WorldConfirm && d.confirm && d.valid()) {
            if (!validWorldName(d.name)) {
                d.status="Choose a valid world name.";
                return;
            }
            d.waiting = true;
        }
    }
    void worldKey(int key) {
        auto& d = ui.world;
        if (key == VK_ESCAPE) {
            worldButton(WorldBack);
            return;
        }
        if (d.waiting) return;
        if (d.confirm) {
            if (d.naming && key=='A' && keys[VK_CONTROL]) ui.selectAll=true;
            if (d.naming && (key==VK_BACK || key==VK_DELETE)) {
                if (ui.selectAll || key==VK_DELETE) d.name.clear();
                else if (!d.name.empty()) d.name.pop_back();
                ui.selectAll=false;
            }
            if (key==VK_RETURN) d.naming=ui.selectAll=false;
            return;
        }
        if (key == VK_RETURN) {
            if (d.typing) worldButton(SwitchSeed);
            return;
        }
        if (!d.typing) {
            if (key == VK_LEFT || key == VK_RIGHT) {
                if (d.sizing)
                    stepWorldSize(d, key == VK_LEFT ? -1 : 1);
                else {
                    d.minute = (d.minute + (key == VK_LEFT ? 1439 : 1)) % 1440;
                    d.changed = true;
                }
                d.status.clear();
            }
            return;
        }
        if (key == 'A' && keys[VK_CONTROL]) ui.selectAll = true;
        if (key == VK_BACK || key == VK_DELETE) {
            if (ui.selectAll || key == VK_DELETE) d.input.clear();
            else if (!d.input.empty()) d.input.pop_back();
            ui.selectAll = false;
            d.status.clear();
        }
        if (key == 'V' && keys[VK_CONTROL] && OpenClipboard(win.hwnd)) {
            HANDLE data = GetClipboardData(CF_UNICODETEXT);
            auto str = data ? static_cast<const wchar_t*>(GlobalLock(data)) : nullptr;
            if (str) {
                auto length = wcsnlen(str, std::min<size_t>(11, GlobalSize(data) / sizeof(wchar_t)));
                if (length && length <= 10 && std::all_of(str, str + length, [](wchar_t c) {
                        return c >= L'0' && c <= L'9'; })) {
                    d.input.clear();
                    for (size_t i = 0; i < length; ++i) d.input += char(str[i]);
                    ui.selectAll = false;
                    d.status.clear();
                } else d.status = "Paste a numeric seed of up to 10 digits.";
                GlobalUnlock(data);
            }
            CloseClipboard();
        }
    }
    void openSettings() {
        const bool floating=presenting && ui.inWorld;
        if (floating && ui.page==Page::Paused) play();
        if (!floating) clearInput();
        ui.floatingSettings=floating;
        if (!floating) ui.page=Page::Settings;
        ui.draft = ui.player;
        ui.draftTags = ui.showTags;
        ui.draftAA = ui.aa;
        ui.draftGroundDensity=ui.groundDensity;
        ui.draftTreeVisibility=ui.treeVisibility;
        ui.graphicsPage=false;
        vrModeEdited=false;
        ui.draftVR=preferVR || bool(headset);
        ui.draftControls=vrOptions;
        ui.draftKeys = ui.bindings;
        ui.picking = -1;
        ui.audioPage=false;
        ui.dropdown=-1;
        ui.devices={};
        ui.keyPage = ui.controllerPage = ui.vrPage = false;
        ui.naming = ui.selectAll = true;
        ui.editing = false;
    }
    void settingsButton(int id) {
        if (id == OpenWorld) return openWorld();
        if (id==GeneralTab || id==GraphicsTab) {
            ui.graphicsPage=id==GraphicsTab;
            ui.audioPage=ui.keyPage=ui.vrPage=ui.controllerPage=false;
            ui.dropdown=ui.picking=-1;
            ui.naming=ui.editing=ui.selectAll=false;
            return;
        }
        if (ui.graphicsPage) {
            if (id>=AntiAliasOff && id<=AntiAliasHigh) {
                ui.draftAA=id-AntiAliasOff;
                return;
            }
            if (id==GroundDensityBar || id==TreeVisibilityBar) {
                ui.graphicsSlider=id;
                if (!testing && !vrDispatch) SetCapture(win.hwnd);
                changeVegetation(ui,win.w,win.h,ui.mx);
                return;
            }
            if (id==Defaults) {
                ui.draftAA=UiState::defaultAA;
                ui.draftGroundDensity=ui.draftTreeVisibility=UiState::vegetationDefault;
                return;
            }
            if (id==KeyPanel || id==VrTab || id==AudioTab) ui.graphicsPage=false;
        }
        if (id==AudioTab) {
            if (ui.audioPage) { ui.audioPage=false; ui.dropdown=-1; }
            else chooseAudio();
            return;
        }
        if (ui.audioPage) {
            if (id==MicSelect || id==SpeakerSelect) {
                int i=id-MicSelect;
                ui.dropdown=ui.dropdown==i ? -1 : i;
                ui.deviceScroll=0;
                ui.scrollAudio(ui.selectedDevice[i]);
                return;
            }
            if (id==AudioUp || id==AudioDown) return ui.scrollAudio(id==AudioUp ? -1 : 1);
            if (id>=AudioRow && id<AudioRow+4 && ui.dropdown>=0) {
                int index=ui.deviceScroll+id-AudioRow;
                if (index<int(ui.devices[ui.dropdown].size())) ui.selectedDevice[ui.dropdown]=index;
                ui.dropdown=-1;
                return;
            }
            ui.dropdown=-1;
            if (id==KeyPanel || id==VrTab) ui.audioPage=false;
        }
        if (id==KeyboardTab || id==ControllerTab || id==VrTab) {
            ui.picking=-1;
            ui.keyPage=true;
            ui.naming=false;
            ui.controllerPage=id==ControllerTab;
            ui.vrPage=id==VrTab;
            return;
        }
        if (id==VrHand) { ui.draftControls.leftHanded=!ui.draftControls.leftHanded; return; }
        if (id==VrTurn) {
            auto& step=ui.draftControls.turnDegrees;
            step=step==60 ? 15 : step+15;
            return;
        }
        if (id==VrSteady) {
            ui.draftControls.smoothing=(ui.draftControls.smoothing+1)%3;
            return;
        }
        if (id==VrReset) { resetHead(); return; }
        if (id == KeyPanel) {
            ui.picking = -1;
            ui.keyPage = !ui.keyPage;
            ui.vrPage=ui.controllerPage=false;
            ui.naming = !ui.keyPage;
            return;
        }
        if (id == Defaults) {
            if (ui.vrPage) { ui.draftControls={}; return; }
            ui.draftKeys = defaultKeys;
            ui.picking = -1;
            return;
        }
        if (id >= KeyButton && id < KeyButton + int(defaultKeys.size())) {
            ui.picking = id - KeyButton;
            return;
        }
        if (id == CancelSettings || id == ApplySettings)
            settings(id == ApplySettings);
        else if (id == ToggleTags)
            ui.draftTags = !ui.draftTags;
        else if (id == ToggleVR) {
            vrModeEdited=true;
            ui.draftVR=!ui.draftVR;
            ui.vrIssue.clear();
        }
        else if (id == Name)
            ui.naming = ui.selectAll = true;
    }
    void button(int id) {
        if (ui.welcomeControls) {
            if (id==WelcomeContinue) dismissControls();
            return;
        }
        if (id==OpenSettings) return openSettings();
        if (ui.mapTarget() && isMapButton(id))
            return mapButton(id);
        if (ui.page==Page::Settings || (ui.floatingSettings && ui.space.target==Pane::Settings && !isAction(id)))
            return settingsButton(id);
        if (id==GridToggle && ui.canSnap && ui.buildMode() && !ui.inVehicle) {
            preferSnap=ui.gridSnap=!ui.gridSnap;
            saveViewAt=now()+.5;
            clearPreview();
            return;
        }
        if (id==MicToggle && ui.scene()) return toggleMic();
        if (ui.menu()) {
            if (id == VariantBody) return;
            if (id>=VariantSwatch && id<VariantSwatch+ui.variantCount()) {
                ui.applyVariant(id-VariantSwatch);
                if (ui.variantItem>=firstClothing)
                    setEquipped(Garment+ui.variantItem-firstClothing,ui.variantItem);
                else clearPreview();
                return;
            }
        }
        if (ui.page == Page::Edit) {
            finishDimension();
            if (id >= SizeField && id < SizeField + ui.edit.sizeHandles()) {
                ui.edit.dimension = id - SizeField;
                return;
            }
        }
        if (id == OpenWorld) return openWorld();
        if (ui.scene() && ui.vrActive && id == MenuButton) {
            if (ui.floatingSettings) return settings(false);
            return openSettings();
        }
        if (!ui.inVehicle && ui.scene() && id == BackpackButton) return togglePanel(false);
        if (ui.page == Page::Play && isAction(id)) {
            if (ui.inVehicle) {
                int slot=id-ActionSlot;
                if (slot==ui.vehicleActions()-1) net->sendLine("ASHORE");
                else if (slot==0 && ui.drivingCar) net->sendLine("LIGHTS",int(!ui.headlights));
                else if (slot==1 && ui.drivingCar) net->sendLine("HORN");
                else if (slot==2 && ui.drivingCar) net->sendLine("RIGHT_CAR");
                return;
            }
            using Quick=UiState::Quick;
            switch (ui.quickAction(id-ActionSlot)) {
            case Quick::Map: return panel(Page::Map);
            case Quick::Gear: return togglePanel(true);
            case Quick::Build: return setBuilding(true);
            case Quick::Fly: net->sendLine("FLY"); return;
            case Quick::Chat:
                keyDown(VK_RETURN);
                ui.vrTyping=ui.chatting;
                ui.vrCaps=false;
                return;
            case Quick::Center: return resetHead();
            default: break;
            }
            int item = ui.shortcuts[id-ActionSlot];
            if (!item) {
                if (!ui.catalog()) togglePanel(false);
                return;
            }
            if (item == flashlightItem) {
                if (!ui.hasFlashlight) setEquipped(Accessory,item);
                setFlashlight(!ui.flash);
                return;
            }
            if (item < flashlightItem && !ui.available(item-1)) return;
            id = Item + item;
        }
        if (ui.environment()) {
            if (id >= WorldBack) {
                worldButton(id);
                return;
            }
            if (ui.world.confirm) return;
            ui.world.typing = ui.selectAll = false;
        }
        if (ui.gear()) {
            if (id == PlayerClose) return togglePanel(true);
            if (id >= TypeChoice && id < HairChoice+8) {
                if (id < SkinChoice) ui.look.bodyType=1+id-TypeChoice;
                else if (id < HairChoice) ui.look.skinTone=id-SkinChoice;
                else ui.look.hairColor=id-HairChoice;
                shareOutfit();
                if (!saveProfile()) reportFailure("Could not save the player profile.");
                return;
            }
            if (isGarment(id)) {
                int item = firstClothing + id - Garment;
                setEquipped(id, holds(ui, item) ? -1 : item);
                expandItem(item);
                return;
            }
            if (id == Accessory) {
                setFlashlight(!ui.flash);
                return;
            }
        }
        if (ui.buildMode() || (ui.scene() && ui.menu()) || isItem(id)) {
            if (id == AttachedItem && ui.attached)
                id = Item + ui.material + 1;
            if (id == ClosePanel) {
                togglePanel(false);
            } else if (id == ScrollTrack) {
                scrolling = true;
                scrollList(ui, win.w, win.h, ui.my);
                if (!testing && !vrDispatch)
                    SetCapture(win.hwnd);
            } else if (ui.showPalette() && id >= Swatch && id < Swatch + ui.colors()) {
                unsigned choice = id - Swatch;
                rememberPreview();
                ui.edit.preview.paint = ui.woodPalette() ? woodPaint(choice) : choice;
            } else if (id>=TerrainButton && id<TerrainButton+ui.buildSlots()-UiState::toolCount) {
                saveEdit();
                drop();
                clearPreview();
                ui.tool=false;
                ui.terrainTool=id-TerrainButton;
                if (ui.terrainTool==int(TerrainTool::Clear))
                    ui.brushRadius=std::max(ui.brushRadius,minClearRadius);
                wheel=0;
            } else if (id >= Control && id < Control + UiState::toolCount && ui.canBuild()) {
                if (brushing) drop();
                ui.terrainTool=-1;
                if (ui.mode != id - Control)
                    saveEdit(true);
                ui.mode = id - Control;
                ui.tool = false;

                clearPreview();
            } else if (id >= InventoryTab && id <= ClothingTab) {
                if (ui.category != id) ui.scroll = 0;
                ui.category = static_cast<Button>(id);
                ui.variantItem=0;
                clearPreview();
            } else if (isItem(id) && id - Item >= flashlightItem) {
                int item = id - Item;
                int slot = item == flashlightItem ? Accessory : Garment + item - firstClothing;
                // Selecting a worn item from the bag opens its palette
                // without taking it off. A second click stows it.
                bool inBag=ui.catalog() && ui.hover==Item+item && item>=firstClothing;
                if (!inBag || !holds(ui,item) || ui.variantItem==item)
                    setEquipped(slot, holds(ui,item) ? -1 : item);
                if (inBag && holds(ui,item)) expandItem(item);
                else ui.variantItem=0;
            } else if (isItem(id) && ui.canBuild()) {
                if (brushing) drop();
                ui.terrainTool=-1;
                if (!ui.buildMode()) setBuilding(true);
                else saveEdit();
                if (ui.material != id-Item-1) {
                    bearing.reset();
                    turnWheel=0;
                }
                ui.material = id - Item - 1;
                if (ui.catalog() && ui.hover==id) expandItem(ui.material+1);
                else ui.variantItem=0;
                ui.attached = ui.tool = ui.available(ui.material);
                clearPreview();
            } else if (ui.page == Page::Edit) {
                if (id >= Axis && id < Axis + EditTool::handleCount) {
                    rememberPreview();
                    ui.edit.start(id - Axis, ui.mx, ui.my, keys[VK_SHIFT]);
                    if (!testing && !vrDispatch)
                        SetCapture(win.hwnd);
                } else if (id == None) {
                    saveEdit();
                    beginEdit();
                }
            } else if (id == None && canPoint()) {
                if (ui.sculpting())
                    updateBrush(true);
                else if (ui.tool)
                    action(0);
                else
                    beginEdit();
            }
            return;
        }
        if (ui.page == Page::Play)
            return;
        ui.editing = id == Address;
        ui.naming = id == Name;
        ui.selectAll = ui.editing || ui.naming;
        if (id == Connect && ui.page == Page::Welcome && !ui.vrTyping)
            connect();
        if (id == MenuClose)
            play();
        if (id == Disconnect)
            menu();
        if (id == Quit)
            quit = true;
    }
    double chatUntil = 0;
    bool spawnCommand=false;
    void chatLine(std::wstring sender, std::wstring text, bool adminCommand=false) {
        ui.chat.push_back({std::move(sender),std::move(text),adminCommand});
        if (ui.chat.size()>200) ui.chat.erase(ui.chat.begin());
        if (ui.chatScroll) ui.chatScroll=std::min(ui.chatScroll+1,int(ui.chat.size())-1);
        chatUntil = now()+9;
        ui.chatVisible = true;
        ++ui.chatRevision;
    }
    void playerVisibilityNotice() {
        ui.chatScroll = 0;
        if (!planet.avatars) {
            chatLine(L"", L"This server has player avatars turned off.");
        } else {
            const double stamp = now();
            const auto count = std::count_if(nearby.begin(),nearby.end(),[&](const auto& entry) {
                return stamp - entry.second.received <= .7;
            });
            chatLine(L"", L"Player visibility on. " + (count == 0
                ? std::wstring(L"No nearby avatar updates yet.")
                : L"Receiving updates for " + std::to_wstring(count) +
                    (count == 1 ? L" nearby player." : L" nearby players.")));
        }
    }
    void opticalZoom(const std::wstring& command) {
        if (presenting) {
            chatLine(L"",L"Optical zoom is available on the desktop. VR uses the headset's field of view.");
            return;
        }
        const auto start=command.find_first_not_of(L' ',5);
        if (start!=std::wstring::npos) {
            const auto arg=command.substr(start);
            std::wistringstream number(arg);
            double magnification=1.;
            if (arg!=L"reset" && (!(number>>magnification) || !number.eof() ||
                                  !(magnification>=1. && magnification<=16.))) {
                chatLine(L"",L"Use /zoom 1 to /zoom 16, for example /zoom 3.5, or /zoom reset.");
                return;
            }
            // The projection stores the tangent of the half-angle. Leave
            // camera distance, collision, interaction reach and VR alone.
            view.lens=1./magnification;
            director.selected=0;
        }
        std::wostringstream status;
        status<<L"Optical zoom "<<1./view.lens<<L"x    /zoom 1-16    /zoom reset";
        chatLine(L"",status.str());
    }
    void chatKey(int key) {
        auto& draft = ui.chatInput;
        if (key == VK_BACK) {
            if (!draft.empty()) draft.pop_back();
            if (!draft.empty() && IS_HIGH_SURROGATE(draft.back())) draft.pop_back();
            ++ui.chatRevision;
        }
        if (key == 'V' && GetKeyState(VK_CONTROL) < 0 && OpenClipboard(win.hwnd)) {
            HANDLE data = GetClipboardData(CF_UNICODETEXT);
            auto str = data ? static_cast<const wchar_t*>(GlobalLock(data)) : nullptr;
            if (str) {
                auto limit = std::min<size_t>(chatLimit,GlobalSize(data)/sizeof(wchar_t));
                for (size_t i=0; i<limit && str[i]; ++i)
                    character(chatChar(str[i]) ? str[i] : L' ');
                GlobalUnlock(data);
            }
            CloseClipboard();
        }
        if (key != VK_ESCAPE && key != VK_RETURN) return;
        std::wstring text = draft;
        play();
        size_t start = text.find_first_not_of(L' ');
        if (key == VK_ESCAPE || start == std::wstring::npos) return;
        text = text.substr(start,text.find_last_not_of(L' ')-start+1);
        if (text.front() == L'/') {
            const auto original=text;
            CharLowerBuffW(text.data(),DWORD(text.size()));
            if (text == L"/quit") quit = true;
            else if (text == L"/fly") {
                if (ui.canFly && net) net->sendLine("FLY");
                else chatLine(L"",L"Flight isn't enabled for you on this server.");
            }
            else if (text==L"/dance" || text==L"/cheer" || text==L"/bounce") {
                int style=text==L"/dance" ? 1 : text==L"/cheer" ? 2 : 3;
                dance(view.self.dance==style ? 0 : style);
            }
            else if (text == L"/sit") rest(1);
            else if (text == L"/sleep") rest(2);
            else if (text == L"/kneel") rest(3);
            else if (text == L"/disconnect") menu();
            else if (text==L"/orbit" || text.rfind(L"/orbit ",0)==0) {
                if (!ui.canTeleport || legacyHello) return chatLine(L"",L"System travel unavailable.");
                const auto sys=systemSpec(planet);
                if (text.size()==8 && text[7]>=L'0' && text[7]<L'0'+sys.count) {
                    int slot=int(text[7]-L'0');
                    if(sys.bodies[slot].kind==2) return chatLine(L"",L"Gas giant. No landing surface.");
                    if(net) net->sendLine("ORBIT",sys.bodies[0].seed,slot);
                    return;
                }
                std::string list;
                for (int i=0;i<sys.count;++i) if(sys.bodies[i].kind!=2)
                    list+="  "+std::to_string(i)+" "+sys.bodies[i].name(i);
                chatLine(L"",L"/orbit <number>"+std::wstring(list.begin(),list.end()));
            }
            else if (text == L"/admin" || text.rfind(L"/admin ",0) == 0) {
                if (!ui.admin)
                    chatLine(L"",L"Administrator access required.",true);
                else if (!adminCapable)
                    chatLine(L"",L"This server doesn't support /admin.",true);
                else if (net) {
                    std::string args;
                    for (size_t i = 6; i < original.size(); ++i) {
                        if (original[i] > 127) {
                            chatLine(L"",L"Use letters A-Z, numbers, underscores or hyphens in a username.",true);
                            return;
                        }
                        args += char(original[i]);
                    }
                    net->sendLine("ADMIN",args);
                }
            }
            else if (text==L"/tp" || text.rfind(L"/tp ",0)==0 ||
                     text==L"/set tp" || text.rfind(L"/set tp ",0)==0) {
                const bool set=text[1]==L's';
                if (set && !ui.admin) {
                    chatLine(L"",L"/set tp requires administrator access.",true);
                    return;
                }
                if (!ui.travelCapable) {
                    chatLine(L"",L"This server doesn't support named teleports.");
                    return;
                }
                if (!ui.canUsePins()) {
                    chatLine(L"",L"Only admins can teleport on this server.");
                    return;
                }
                std::string arg;
                for (wchar_t c : original.substr(set ? 7 : 3))
                    arg.push_back(c<128 ? static_cast<char>(c) : '?');
                const auto name=travelName(arg);
                if (name.empty()) {
                    chatLine(L"",set ? L"/set tp <name>   Example: /set tp Desert Lookout"
                                     : L"/tp <name>   Example: /tp Spawn",set);
                } else if (net) net->sendLine(set ? "SETTP" : "TP",name);
            }
            else if (text.compare(0,4,L"/go ")==0) {
                if (!ui.canTeleport) {
                    chatLine(L"",L"Teleportation is disabled.");
                    return;
                }
                auto it=std::find_if(landmarks.begin(),landmarks.end(),[&](const std::string& name){
                    return _wcsicmp(std::wstring(name.begin(),name.end()).c_str(),text.c_str()+4)==0;
                });
                if (it!=landmarks.end() && net) net->sendLine("GO",*it);
                else chatLine(L"",L"Unknown destination. Type /help to see the list.");
            }
            else if (text == L"/showplayers") playerVisibilityNotice();
            else if (text == L"/zoom" || text.rfind(L"/zoom ",0)==0) opticalZoom(text);
            else if (text == L"/clear") {
                ui.chat.clear();
                ui.speech.clear();
                ++ui.chatRevision;
            } else if (text == L"/help") {
                chatLine(L"", L"/help   Show commands       /clear   Clear chat\n"
                              L"/showplayers   Check nearby avatar updates\n"
                              L"/zoom 1-16   Optical zoom      /zoom reset   Normal view\n"
                              L"/fly   Toggle character flight with permission\n"
                              L"Shift+F2   Save a desktop photo without the interface\n"
                              L"/sit   Sit down      /kneel   Kneel      /sleep   Lie down\n"
                              L"/dance   /cheer   /bounce   Move to stop\n"
                              L"/disconnect   Leave world      /quit   Exit Skybox");
                if (ui.canUsePins()) {
                    chatLine(L"",L"/tp <name>   Visit a player, shared marker or Spawn");
                    chatLine(L"",L"/set tp <name>   Create a uniquely named public marker   (admin)",true);
                } else if (ui.teleportPolicy)
                    chatLine(L"",L"Only admins can teleport on this server.");
                if (ui.canTeleport && !landmarks.empty()) {
                    std::wstring names=L"/go   ";
                    for (const auto& name:landmarks) names+=std::wstring(name.begin(),name.end())+L"   ";
                    chatLine(L"",names);
                }
                chatLine(L"", L"/setspawn   Set the starting point for new players   (admin)",true);
                if (ui.admin && adminCapable) {
                    chatLine(L"", L"/admin list     /admin set Name     /admin unset Name",true);
                    if (ui.teleportPolicy)
                        chatLine(L"", L"/admin teleport [on|off]   Allow everyone or only admins",true);
                }
            } else if (text == L"/setspawn") {
                if (!ui.admin) chatLine(L"", L"/setspawn requires administrator access.",true);
                else if (!spawnCommand && net && !ui.world.waiting) {
                    spawnCommand = ui.world.waiting = true;
                }
            }
            else chatLine(L"", L"Unknown command. Type /help for commands.");
            return;
        }
        char buffer[chatLimit*3];
        int bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), int(text.size()),
                                        buffer, sizeof buffer, nullptr, nullptr);
        if (bytes && net) net->sendLine("CHAT", std::string(buffer,bytes));
        else chatLine(L"",L"Message could not be sent.");
    }
    void editShift(bool held) {
        if (ui.page != Page::Edit || ui.edit.shiftDown == held) return;
        auto& e=ui.edit;
        e.shiftDown=held;
        // A change of constraint starts at the current pose. A release must
        // not replay all of the mouse travel with a different scale factor.
        if (e.handle>=0) {
            e.start(e.handle,ui.mx,ui.my,held);
            if (held && e.handle<EditTool::firstStretch) {
                e.drag(ui.mx,ui.my);
                projectEdit();
            }
        }
    }
    void keyDown(int key) {
        if (ui.welcomeControls) return;
        if (slewing() && key!=VK_F11 && key!=VK_RETURN) {
            if (ui.logical(key)=='Y') toggleSkew();
            else if (key==VK_ESCAPE) panel(Page::Paused);
            else if (ui.logical(key)=='M') panel(Page::Map);
            else if (key==VK_F2) snap=Photo::Scene;
            else if (key==ui.physical('V')) toggleMic();
            return;
        }
        if (ui.floatingSettings && !ui.chatting && ui.edit.dimension<0) {
            if (key==VK_ESCAPE) return settings(false);
            if (ui.vrTyping && (key==VK_BACK || key==VK_DELETE)) {
                if (key==VK_DELETE || ui.selectAll) ui.draft.clear();
                else if (!ui.draft.empty()) ui.draft.pop_back();
                ui.selectAll=false;
                return;
            }
        }
        if (ui.scene() && !ui.chatting && (key == VK_F1 || (ui.help && key == VK_ESCAPE))) {
            finishMiddleWalk();
            if (brushing) drop();
            ui.help = !ui.help;
            pointer(ui.mx,ui.my);
            return;
        }
        if (ui.buildMode() && key==VK_SHIFT) {
            editShift(true);
            return;
        }
        if (ui.buildMode() && key=='Z' && keys[VK_CONTROL] && !ui.chatting && !ui.environment()) {
            undoBuild();
            return;
        }
        if (ui.page == Page::Edit && ui.edit.dimension >= 0) {
            if ((key >= '0' && key <= '9') || (key >= VK_NUMPAD0 && key <= VK_NUMPAD9) ||
                key == VK_DECIMAL || key == VK_OEM_PERIOD || key == VK_OEM_COMMA)
                return; // WM_CHAR enters a length instead of switching tools.
            if (key == VK_BACK || key == VK_DELETE) {
                auto& text = ui.edit.input;
                if (key == VK_DELETE) text.clear();
                else if (!text.empty()) text.pop_back();
                return;
            }
            finishDimension();
            if (key == VK_RETURN) return;
        }
        if (ui.chatting) {
            chatKey(key);
            return;
        }
        if (ui.environment() && key != VK_F11) {
            worldKey(key);
            return;
        }
        if ((ui.page == Page::Play || slewing()) && key == VK_RETURN) {
            clearInput();
            // Keep the draft visible if admin access ends mid-slew. Closing
            // chat restores Build via play() when toolsOpen is still set.
            ui.page = Page::Play;
            ui.chatting = true;
            ui.help = false;
            ui.playerOpen = ui.backpackOpen = false;
            syncCursor();
            return;
        }
        if (ui.page == Page::Settings && ui.keyPage) {
            if (ui.picking >= 0) {
                if (key == VK_ESCAPE) {
                    ui.picking = -1;
                    return;
                }
                if (!bindable(key))
                    return;
                auto it = std::find(ui.draftKeys.begin(), ui.draftKeys.end(), key);
                if (it != ui.draftKeys.end())
                    std::swap(*it, ui.draftKeys[ui.picking]);
                else
                    ui.draftKeys[ui.picking] = key;
                ui.picking = -1;
            } else if (key == VK_ESCAPE || key == VK_RETURN)
                settings(key == VK_RETURN);
            return;
        }
        if (ui.scene() && key == ui.physical('V')) {
            if (!ui.settingsOpen() && !ui.vrTyping && (key==VK_CONTROL || !keys[VK_CONTROL]))
                toggleMic();
            return;
        }
        if (ui.scene() || ui.page == Page::Map)
            key = ui.logical(key);
        if (ui.page == Page::Play && (key == 'W' || key == 'S'))
            finishMiddleWalk();
        if (key == VK_F11) {
            win.fullscreen();
            preferFullscreen=win.full;
            saveViewAt=now()+.5;
            return;
        }
        if (key == 'Y' && (ui.page == Page::Play || ui.page == Page::Build))
            return toggleSkew();
        if (boatId && (key=='P' || key=='E' || key==VK_TAB || key=='Y') && ui.scene()) return;
        if (ui.scene() && (key == 'P' || key == 'E')) {
            togglePanel(key == 'P');
            return;
        }
        if (ui.scene() && key == VK_TAB) {
            setBuilding(!ui.buildMode());
            return;
        }
        if (ui.scene() && key == 'M') {
            if (!presenting) saveEdit();
            panel(Page::Map);
            return;
        }
        if (ui.scene() && key == 'F') {
            setFlashlight(!ui.flash);
            return;
        }
        if (ui.scene() && ui.menu() && key == VK_ESCAPE) {
            togglePanel(ui.gear());
            return;
        }
        if (ui.page == Page::Play && key >= '0' && key <= '9') {
            int index = key == '0' ? 9 : key-'1';
            if (ui.inVehicle || ui.shortcuts[index]) button(ActionSlot+index);
            return;
        }
        if (key == VK_SPACE && (ui.page == Page::Play || ui.page == Page::Build)) {
            if (boatId) return;
            if (!ui.flying) jumpPressed = true;
            return;
        }
        if (ui.buildMode()) {
            if (key == '0' && ui.canSnap)
                button(GridToggle);
            else if (key == '1' && ui.attached)
                button(AttachedItem);
            else if (key=='C' && ui.hasTerrainTools() && ui.canClearScenery)
                button(TerrainButton+int(TerrainTool::Clear));
            else if (key >= '2' && key <= '9' && key < '2'+ui.buildSlots())
                button(UiState::buildButton(key-'2'));
            else if (key == VK_F2)
                snap = Photo::Frame;
            else if (ui.page == Page::Edit) {
                if (key == VK_ESCAPE || key == VK_RETURN)
                    saveEdit();
                else if (key == 'R' && ui.edit.preview.furniture()) {
                    rememberPreview();
                    ui.edit.preview.finish ^= 1;
                } else if (key == 'R')
                    cycleColor();
            } else if (key == VK_ESCAPE)
                panel(Page::Paused);
            else if (key == 'R') {
                if (ui.page==Page::Build && ui.tool && ui.material==2 && ui.canWood)
                    ui.wood=(ui.wood+1)%woodCount;
                else
                    action(2);
            }
            return;
        }
        if (ui.page == Page::Map) {
            if (key==VK_ESCAPE && ui.mapMenu) ui.mapMenu=false;
            else if (key==VK_ESCAPE || key=='M') closeMap();
            return;
        }
        if (ui.page == Page::Settings) {
            if (key == VK_ESCAPE || key == VK_RETURN) {
                settings(key == VK_RETURN);
                return;
            }
            if (key == VK_TAB || key == VK_F3) {
                ui.selectAll = true;
                return;
            }
        }
        if (ui.page == Page::Welcome || ui.page == Page::Settings) {
            if (ui.vrTyping && (key == VK_RETURN || key == VK_ESCAPE)) {
                ui.vrTyping = false;
                return;
            }
            if (key == VK_F3) {
                ui.naming = true;
                ui.editing = false;
                ui.selectAll = true;
                return;
            }
            auto& input = ui.page == Page::Settings ? ui.draft : ui.naming ? ui.player : ui.address;
            if (key == VK_RETURN)
                button(Connect);
            else if (key == VK_ESCAPE)
                quit = true;
            else if (key == VK_TAB) {
                ui.editing = true;
                ui.naming = false;
                ui.selectAll = true;
            } else if (ui.editing || ui.naming) {
                if (key == 'A' && keys[VK_CONTROL])
                    ui.selectAll = true;
                if (key == VK_BACK || key == VK_DELETE) {
                    if (ui.selectAll || key == VK_DELETE)
                        input.clear();
                    else if (!input.empty())
                        input.pop_back();
                    ui.selectAll = false;
                }
                if (key == 'V' && keys[VK_CONTROL] && OpenClipboard(win.hwnd)) {
                    auto handle = GetClipboardData(CF_UNICODETEXT);
                    auto str = handle ? static_cast<const wchar_t*>(GlobalLock(handle)) : nullptr;
                    if (str) {
                        for (int i = 0; i < 128 && str[i]; ++i)
                            character(str[i]);
                        GlobalUnlock(handle);
                    }
                    CloseClipboard();
                }
            }
            return;
        }
        if (ui.page == Page::Connecting) {
            if (key == VK_ESCAPE)
                quit = true;
            return;
        }
        if (ui.page == Page::Paused) {
            if (key == VK_F3)
                button(OpenSettings);
            if (key == VK_ESCAPE || key == VK_RETURN)
                play();
            return;
        }
        switch (key) {
        case VK_ESCAPE:
            panel(Page::Paused);
            break;
        case VK_F2:
            snap = keys[VK_SHIFT] && !presenting ? Photo::Scene : Photo::Frame;
            break;
        }
    }
    void character(WPARAM c) {
        if (ui.page == Page::Edit && ui.edit.dimension >= 0) {
            auto& text = ui.edit.input;
            size_t dot = text.find('.');
            if (c == '.' || c == ',') {
                if (dot == std::string::npos) text += '.';
            } else if (c >= '0' && c <= '9' &&
                       (dot == std::string::npos ? text.size() < 6 : text.size() < dot + 3))
                text += char(c);
            return;
        }
        if ((ui.page == Page::Play || slewing()) && c == '/' && !ui.chatting && !ui.worldInput())
            keyDown(VK_RETURN);
        if (ui.chatting) {
            if (chatChar(wchar_t(c)) && ui.chatInput.size() < chatLimit) {
                ui.chatInput += wchar_t(c);
                ++ui.chatRevision;
            }
            return;
        }
        if (ui.environment() && ui.world.naming && ui.world.confirm && !ui.world.waiting) {
            if (c<128 && (isalnum(int(c)) || c==' ' || c=='-' || c=='_')) {
                if (ui.selectAll) ui.world.name.clear();
                ui.selectAll=false;
                if (ui.world.name.size()<32) ui.world.name+=char(c);
                ui.world.status.clear();
            }
            return;
        }
        if (ui.environment() && ui.world.typing && c >= '0' && c <= '9') {
            if (ui.selectAll) ui.world.input.clear();
            ui.selectAll = false;
            if (ui.world.input.size() < 10)
                ui.world.input += char(c);
            ui.world.status.clear();
            return;
        }
        if (ui.naming && (ui.page == Page::Welcome || ui.page == Page::Settings || (ui.floatingSettings && ui.vrTyping))) {
            if (c >= 128 || !(isalnum(int(c)) || c == '-' || c == '_'))
                return;
            auto& input = ui.settingsOpen() ? ui.draft : ui.player;
            if (ui.selectAll) {
                input.clear();
                ui.selectAll = false;
            }
            if (input.size() < 16)
                input.push_back(char(c));
            return;
        }
        if (ui.page != Page::Welcome || !ui.editing || c >= 128 ||
            !(isalnum(int(c)) || c == '.' || c == '-' || c == ':'))
            return;
        if (ui.selectAll) {
            ui.selectAll = false;
            ui.address.clear();
        }
        if (ui.address.size() < 128)
            ui.address.push_back(char(c));
    }
    static LRESULT CALLBACK callback(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        auto game = reinterpret_cast<Game*>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            game = static_cast<Game*>(reinterpret_cast<CREATESTRUCT*>(lp)->lpCreateParams);
            SetWindowLongPtr(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(game));
        }
        if (game && game->win.hwnd) {
            try {
                return game->dispatch(msg, wp, lp);
            } catch (const std::exception& e) {
                game->quit = true;
                MessageBoxA(hwnd, e.what(), "Skybox", MB_OK | MB_ICONERROR);
                return 0;
            }
        }
        return DefWindowProc(hwnd, msg, wp, lp);
    }
    void beginTurn(UINT button) {
        if (brushing) drop();
        cameraButton = button;
        turning = button == WM_RBUTTONDOWN && middleWalk.dragged;
        if (button==WM_RBUTTONDOWN && ui.buildMode() && !turning) {
            objectDown=MAKELPARAM(ui.mx,ui.my);
            pressedBuild=pickBuild(true);
        }
        turnX = turnY = 0;
        clearPreview();
        if (!testing && GetCapture() != win.hwnd) SetCapture(win.hwnd);
    }
    LRESULT dispatch(UINT msg, WPARAM wp, LPARAM lp) {
        if (ui.welcomeControls) {
            // Keep the simulation and network running, but never start a
            // movement, chat, inventory or world action behind the guide.
            if (msg==WM_KEYDOWN || msg==WM_KEYUP || msg==WM_CHAR || msg==WM_INPUT) return 0;
            if (msg>=WM_MOUSEFIRST && msg<=WM_MOUSELAST) {
                if (msg==WM_MOUSEMOVE || msg==WM_LBUTTONDOWN) {
                    pointer(GET_X_LPARAM(lp),GET_Y_LPARAM(lp));
                    if (msg==WM_LBUTTONDOWN) button(ui.hover);
                }
                return 0;
            }
        }
        if (slewing() && msg>=WM_MOUSEFIRST && msg<=WM_MOUSELAST) {
            if (msg==WM_LBUTTONDOWN) if(auto hit=landingPoint())
                landCamera(.5+atan2(hit->z,hit->x)/6.283185307179586,
                           acos(std::clamp(hit->y,-1.,1.))/3.141592653589793);
            return 0;
        }
        switch (msg) {
        case WM_CLOSE:
            quit = true;
            return 0;
        case WM_GETMINMAXINFO:
            reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize = {760, 500};
            return 0;
        case WM_SIZE:
            ui.variantItem=0;
            [[fallthrough]];
        case WM_MOVE:
            win.resize();
            if (ui.page == Page::Edit)
                projectEdit();
            break;
        case WM_KILLFOCUS:
            releaseControls();
            break;
        case WM_SETFOCUS:
            syncCursor();
            break;
        case WM_SETCURSOR:
            if (LOWORD(lp)==HTCLIENT && handHover) {
                SetCursor(handHover);
                return TRUE;
            }
            break;
        case WM_MOUSEACTIVATE:
            // A click to regain focus must not start walking or edit the world.
            if (LOWORD(lp) == HTCLIENT && (ui.buildMode() || HIWORD(lp) == WM_MBUTTONDOWN ||
                (ui.page==Page::Play && HIWORD(lp)==WM_LBUTTONDOWN && ui.hover==None)))
                return MA_ACTIVATEANDEAT;
            break;
        case WM_KEYUP:
            if (wp < 256) {
                if (skew) {
                    skew->held[wp]=false;
                    return 0;
                }
                keys[wp] = false;
                if (wp==ui.physical('S')) braking=false;
                if (wp==VK_SHIFT) {
                    turnWheel=0;
                    editShift(false);
                }
                const int key = ui.logical(int(wp));
                if (key == 'A' || key == 'D') keyTurn = {};
            }
            break;
        case WM_KEYDOWN:
            if (wp < 256) {
                // A held key must not transfer to the other pose on Y.
                if (!(lp & (1 << 30))) {
                    if (slewing()) skew->held[wp]=true;
                    else if (!ui.chatting && (!ui.worldInput() || wp == VK_CONTROL)) keys[wp] = true;
                }
                if (!(lp & (1 << 30)) || wp == VK_BACK)
                    keyDown(int(wp));
            }
            return 0;
        case WM_CHAR:
            character(wp);
            return 0;
        case WM_INPUT:
            if (win.captured || cameraButton || middleWalk.held) {
                RAWINPUT raw{};
                UINT size = sizeof raw;
                if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), RID_INPUT, &raw, &size,
                                    sizeof(RAWINPUTHEADER)) != UINT(-1) &&
                    raw.header.dwType == RIM_TYPEMOUSE) {
                    mouseMotion(raw.data.mouse.lLastX,raw.data.mouse.lLastY);
                }
            }
            break;
        case WM_MOUSEMOVE:
            if (!win.captured && !presenting)
                pointer(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
            break;
        case WM_CAPTURECHANGED:
            brushing=false;
            if (middleWalk.held) middleWalk = {};
            pressedObject = 0;
            pressedBuild = {};
            ui.world.sliding = false;
            ui.graphicsSlider=None;
            ui.edit.handle = -1;
            ui.panning = false;
            turning = scrolling = false;
            cameraButton = 0;
            ui.drag = ui.origin = -1;
            return 0;
        case WM_MOUSEWHEEL:
            if (ui.settingsOpen() && ui.graphicsPage && (!presenting || ui.space.target==Pane::Settings)) {
                const int id=ui.graphicsSlider!=None ? ui.graphicsSlider : ui.hover;
                const int value=id==GroundDensityBar ? ui.draftGroundDensity : ui.draftTreeVisibility;
                ui.setVegetation(id,value+5*GET_WHEEL_DELTA_WPARAM(wp)/WHEEL_DELTA);
                return 0;
            }
            if (ui.settingsOpen() && ui.audioPage && (!presenting || ui.space.target==Pane::Settings)) {
                ui.scrollAudio(-GET_WHEEL_DELTA_WPARAM(wp)/WHEEL_DELTA);
                return 0;
            }
            if (!vrDispatch || !ui.mapTarget()) ui.variantItem=0;
            if (!testing && !vrDispatch && GetForegroundWindow() != win.hwnd) return 0;
            if (ui.chatting) {
                POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
                ScreenToClient(win.hwnd,&p);
                double scale=uiScale(win.w,win.h);
                if (p.x>=22*scale && p.x<=462*scale && p.y>=renderer->ui.chatTop*scale &&
                    p.y<=win.h-(win.w/scale<1470 ? 66 : 23)*scale && !ui.chat.empty()) {
                    wheel+=GET_WHEEL_DELTA_WPARAM(wp);
                    ui.chatScroll=std::clamp(ui.chatScroll+wheel/WHEEL_DELTA,0,int(ui.chat.size())-1);
                    wheel%=WHEEL_DELTA;
                }
                return 0;
            }
            if (ui.mapTarget()) {
                if (ui.mapMenu) return 0;
                ui.targetMap = false;
                // Zooming out clamps the latitude at the poles. Recover the
                // player's latitude on the way back in unless they panned away.
                const double margin=.5/ui.mapZoom;
                if (ui.mapY==std::clamp(ui.playerY,margin,1.-margin)) ui.mapY=ui.playerY;
                ui.mapZoom = std::clamp(ui.mapZoom*std::pow(1.5,GET_WHEEL_DELTA_WPARAM(wp)/double(WHEEL_DELTA)),1.,selectedPlanet().largeWorld() ? 32768. : 256.);
                panMap(ui, win.w, win.h, 0, 0);
                return 0;
            }
            if (ui.scene() && ui.drag < 0 && ui.edit.handle < 0 && !ui.world.sliding) {
                if (ui.tool && canTurn && (keys[VK_SHIFT] || (GET_KEYSTATE_WPARAM(wp)&MK_SHIFT)) && canPoint()) {
                    // A fixed compass bearing stays put across surfaces and
                    // successive placements, including a turn back to zero.
                    if (!joining() && view.hit.valid) {
                        turnWheel += GET_WHEEL_DELTA_WPARAM(wp);
                        int n=turnWheel/WHEEL_DELTA;
                        turnWheel%=WHEEL_DELTA;
                        if (n) {
                            const Frame& f=view.hit.preview.axes;
                            int start=bearing.value_or(int(std::round(heading(f.x,f.y)/turnStep)));
                            bearing=int(std::remainder(double(start+n),24.));
                        }
                    }
                    return 0;
                }
                wheel += GET_WHEEL_DELTA_WPARAM(wp);
                int n = wheel / WHEEL_DELTA;
                wheel %= WHEEL_DELTA;
                if (!n) return 0;
                if (overDock(ui, win.w, win.h, ui.mx, ui.my) || (vrDispatch && ui.catalog())) {
                    if (ui.catalog() && !isHand(ui.hover) && !isGarment(ui.hover) && ui.hover != Accessory &&
                        ui.hover != PlayerBody && ui.hover != PlayerClose &&
                        !(ui.hover>=TypeChoice && ui.hover<HairChoice+8)) {
                        ui.scroll = std::clamp(ui.scroll - n, 0, ui.overflow());
                        pointer(ui.mx, ui.my);
                    }
                } else if (ui.sculpting()) {
                    ui.brushRadius=std::clamp(ui.brushRadius+n,
                        ui.terrainTool==int(TerrainTool::Clear) ? minClearRadius : minBrushRadius,maxBrushRadius);
                    saveViewAt=now()+.5;
                } else if (ui.buildMode() && (ui.hover == BarBody || ui.hover == AttachedItem || ui.hover == GridToggle ||
                                               (ui.hover >= Control && ui.hover < Control+UiState::toolCount) ||
                                               (ui.hover >= TerrainButton && ui.hover < TerrainButton+UiState::terrainCount))) {
                    constexpr int count=UiState::toolCount;
                    button(Control + (ui.tool ? (n < 0 ? 0 : count-1) : ((ui.mode - n) % count + count) % count));
                } else {
                    if (headset || vrDispatch) return 0;
                    if (boatId) {
                        if (!carEntry.active(view.seconds)) vehicleZoom(std::clamp(zoomSteps-n,0,12));
                        return 0;
                    }
                    zoomSteps = std::clamp(zoomSteps - n, 0, 12);
                    preferredZoom=zoomSteps;
                    saveViewAt=now()+.5;
                    if (!zoomSteps && ui.buildMode()) setBuilding(false);
                    if (!zoomSteps) { orbit=0; updateCamera(1.); }
                    syncCursor();
                }
            }
            return 0;
        case WM_LBUTTONDOWN:
            if (win.captured && ui.firstPerson) {
                pressedObject=objectAtPointer(0,&pressedSeat);
                return 0;
            }
            if (!win.captured && !ui.chatting && ui.page != Page::Connecting && !cameraButton) {
                pointer(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
                int id = ui.hover;
                if ((!vrDispatch || ui.space.target==Pane::Bag) &&
                    id!=VariantBody && !(id>=VariantSwatch && id<VariantSwatch+ui.variantCount()) &&
                    !(isItem(id) && id-Item==ui.variantItem))
                    ui.variantItem=0;
                int item = -1;
                if (isItem(id))
                    item = id - Item;
                else if (!ui.inVehicle && isAction(id))
                    item = ui.shortcuts[id-ActionSlot];
                else if (isHand(id))
                    item = ui.hands[id - Hand];
                else if (id == Accessory && ui.hasFlashlight)
                    item = flashlightItem;
                else if (isGarment(id) && (ui.outfit & (1 << (id - Garment))))
                    item = firstClothing + id - Garment;
                if (item > 0) {
                    ui.origin = isItem(id) ? -1 : id;
                    ui.drag = item;
                    ui.dragX = ui.mx;
                    ui.dragY = ui.my;
                    if (!testing && !vrDispatch)
                        SetCapture(win.hwnd);
                } else if (ui.page == Page::Play && !ui.firstPerson && id == None && !ui.worldInput()) {
                    pressedObject=objectAtPointer(0,&pressedSeat);
                    objectDown=lp;
                    beginTurn(WM_LBUTTONDOWN);
                } else
                    button(ui.hover);
                if (!vrDispatch && ui.page == Page::Build && !ui.tool && !ui.sculpting() && id == None && !ui.worldInput() && !cameraButton)
                    beginTurn(WM_LBUTTONDOWN);
            }
            return 0;
        case WM_LBUTTONUP:
            if (win.captured && ui.firstPerson && pressedObject) {
                objectAtPointer(pressedObject);
                pressedObject=0;
                return 0;
            }
            if (cameraButton == WM_LBUTTONDOWN) {
                // Left drag always orbits, even when it starts on a prop.
                // Confirm a click on the same object after releasing capture.
                const auto target=pressedObject;
                bool click=target && !turning && std::abs(GET_X_LPARAM(lp)-GET_X_LPARAM(objectDown))<=3 &&
                           std::abs(GET_Y_LPARAM(lp)-GET_Y_LPARAM(objectDown))<=3;
                drop();
                if (click) {
                    pointer(GET_X_LPARAM(lp),GET_Y_LPARAM(lp));
                    objectAtPointer(target);
                }
                return 0;
            }
            if (ui.graphicsSlider!=None) {
                pointer(GET_X_LPARAM(lp),GET_Y_LPARAM(lp));
                drop();
                return 0;
            }
            if (ui.world.sliding || ui.edit.handle >= 0)
                pointer(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
            if (ui.mapTarget() && ui.panning && !ui.mapDragged) {
                pointer(GET_X_LPARAM(lp),GET_Y_LPARAM(lp));
                if (!ui.mapDragged && ui.hover==MapView) releaseMapDestination();
            }
            if (ui.drag > 0) {
                pointer(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
                releaseItem();
            } else if (!cameraButton && (ui.scene() || ui.page == Page::Map || ui.environment())) {
                drop();
            }
            return 0;
        case WM_MBUTTONDOWN:
            if (ui.page == Page::Play) {
                const int x=GET_X_LPARAM(lp), y=GET_Y_LPARAM(lp);
                if (!ui.chatting && !ui.help && !ui.menu() && ui.drag < 0 && !middleWalk.held &&
                    (testing || GetForegroundWindow() == win.hwnd) &&
                    (ui.firstPerson || (x>=0 && x<win.w && y>=0 && y<win.h &&
                                        hitButton(win.w,win.h,x,y,ui) == None))) {
                    if (testing && !cameraButton) pointer(x,y);
                    middleWalk.held = true;
                    middleWalk.pressedAt = DWORD(GetMessageTime());
                    middleWalk.pressedPoint = lp;
                    if (!testing && GetCapture() != win.hwnd) SetCapture(win.hwnd);
                }
                return 0;
            }
            [[fallthrough]]; // Keep middle drag as an alternate camera control while building.
        case WM_RBUTTONDOWN:
            ui.variantItem=0;
            if (ui.mapTarget()) ui.targetMap = false;
            if (ui.scene() && !win.captured && !ui.chatting && !cameraButton && ui.drag < 0 &&
                ui.edit.handle < 0 && !ui.world.sliding && !scrolling) {
                pointer(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
                if (msg == WM_RBUTTONDOWN && middleWalk.held && !ui.firstPerson)
                    beginTurn(msg);
                else if (msg == WM_RBUTTONDOWN && !ui.inVehicle && isAction(ui.hover)) {
                    ui.shortcuts[ui.hover-ActionSlot] = 0;
                    saveProfile();
                } else if (msg == WM_RBUTTONDOWN && (isHand(ui.hover) || isGarment(ui.hover) || ui.hover == Accessory))
                    setEquipped(ui.hover, -1);
                else if (!ui.firstPerson && !ui.worldInput() &&
                         (ui.hover == None || (ui.hover >= Axis && ui.hover < Axis + EditTool::handleCount)))
                    beginTurn(msg);
            }
            return 0;
        case WM_MBUTTONUP:
            if (middleWalk.held) {
                // Also catch fast drags whose move messages were coalesced.
                const auto start = middleWalk.pressedPoint;
                const bool nearStart = std::abs(GET_X_LPARAM(lp)-GET_X_LPARAM(start)) <= 3 &&
                                       std::abs(GET_Y_LPARAM(lp)-GET_Y_LPARAM(start)) <= 3;
                finishMiddleWalk(nearStart && DWORD(GetMessageTime()) - middleWalk.pressedAt < 220);
                return 0;
            }
            [[fallthrough]];
        case WM_RBUTTONUP:
            if (cameraButton == UINT(msg == WM_RBUTTONUP ? WM_RBUTTONDOWN : WM_MBUTTONDOWN)) {
                pointer(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
                const auto pressed=pressedBuild;
                bool remove = !turning && msg == WM_RBUTTONUP && pressed && overPress(ui.mx,ui.my);
                if (turning) updateCamera(0);
                drop();
                if (remove) {
                    auto target=pickBuild(true);
                    if (pressed.same(target)) removePick(target);
                }
            }
            return 0;
        }
        return DefWindowProc(win.hwnd, msg, wp, lp);
    }
    // Port zero exercises desktop and headset startup entirely offline.
    // Positive ports use a disposable loopback fixture for gameplay.
    void probe(int port, const fs::path& folder) {
        testing = true;
        fs::create_directories(folder);
        std::ofstream report(folder / "probe.txt");
        report << "Audio device, 37 clips and CRT noise ready (muted test): " << sound.ready() << std::endl;
        report << glGetString(GL_RENDERER) << " / " << glGetString(GL_VERSION) << '\n';
        profile = folder / "probe-profile.txt";
        menu();
        auto locate = [&](int id) {
            for (int y = 10; y < win.h; y += 8)
                for (int x = 10; x < win.w; x += 8)
                    if (hitButton(win.w, win.h, x, y, ui) == id)
                        return MAKELPARAM(x + 3, y + 3);
            throw std::runtime_error("Missing button " + std::to_string(id));
        };
        if (port == 0) {
            View vehicle;
            vehicle.self.enclosed=true;
            vehicle.cameraOffset={0.,2.,6.};
            weatherCamera(vehicle);
            if (closedCabin || (*weatherEye-vehicle.eye()).length2()>1.e-8)
                throw std::runtime_error("Exterior weather listener");
            vehicle.cockpit=true;
            weatherCamera(vehicle);
            if (!closedCabin) throw std::runtime_error("Closed cockpit weather listener");
            vehicle.cockpit=false;
            weatherCamera(vehicle);
            if (closedCabin) throw std::runtime_error("Chase camera kept cabin muffling");
            vehicle.cockpit=true;
            vehicle.self.enclosed=false;
            weatherCamera(vehicle);
            if (closedCabin) throw std::runtime_error("Open vehicle muffled the weather");
            resetStorm();
            report << "PASS: closed cockpit, exterior camera and open vehicle weather" << std::endl;
            const wchar_t* plain[] = {L"Skybox.exe"};
            const wchar_t* direct[] = {L"Skybox.exe", L"test.example:12345"};
            const auto yaml = folder / "probe-world.yaml";
            const wchar_t* local[] = {L"Skybox.exe", L"--local", yaml.c_str()};
            std::ofstream(yaml) << "bind: 0.0.0.0\nport: 25565\n";
            lastServer = "remembered.example:4567";
            ui.address = initialAddress(2, direct);
            if (ui.address != "test.example:12345" || !saveProfile())
                throw std::runtime_error("Direct launch hint or profile save failed");
            lastServer.clear();
            loadProfile();
            if (initialAddress(1, plain) != "remembered.example:4567")
                throw std::runtime_error("An unjoined address replaced the saved server");
            ui.address = initialAddress(3, local);
            if (ui.address != "127.0.0.1:25565" || ui.page != Page::Welcome || connecting.valid() || net)
                throw std::runtime_error("Local launch skipped Continue");
            draw();
            renderer->ui.screenshot(win.w, win.h, folder / "welcome.png");
            report << "PASS: last joined server, direct and local address hints stay offline" << std::endl;
#include "vr-lobby-probe.inl"
            button(OpenSettings);
            if (ui.aa!=2 || ui.draftAA!=2)
                throw std::runtime_error("New profiles should start with High anti-aliasing");
            button(GraphicsTab);
            auto chooseAA=[&](int id) {
                const auto pos=locate(id);
                dispatch(WM_LBUTTONDOWN,0,pos);
                dispatch(WM_LBUTTONUP,0,pos);
                if (ui.draftAA!=id-AntiAliasOff || ui.graphicsSlider!=None)
                    throw std::runtime_error("Graphics anti-aliasing hit target");
            };
            chooseAA(AntiAliasStandard);
            chooseAA(AntiAliasHigh);
            chooseAA(AntiAliasOff);
            button(Defaults);
            if (ui.draftAA!=2 || ui.draftGroundDensity!=250 || ui.draftTreeVisibility!=250)
                throw std::runtime_error("Graphics defaults should be High with both sliders at midpoint");
            draw();
            renderer->ui.screenshot(win.w,win.h,folder / "graphics.png");
            chooseAA(AntiAliasStandard);
            for (int id : {GroundDensityBar,TreeVisibilityBar}) {
                const auto pos=locate(id);
                dispatch(WM_LBUTTONDOWN,0,pos);
                dispatch(WM_MOUSEMOVE,0,MAKELPARAM(0,GET_Y_LPARAM(pos)));
                if ((id==GroundDensityBar ? ui.draftGroundDensity : ui.draftTreeVisibility)!=0)
                    throw std::runtime_error("Graphics slider minimum");
                dispatch(WM_LBUTTONUP,0,MAKELPARAM(win.w-1,GET_Y_LPARAM(pos)));
            }
            button(ApplySettings);
            ui.groundDensity=ui.treeVisibility=0;
            ui.aa=0;
            loadProfile();
            if (ui.aa!=1 || ui.groundDensity!=500 || ui.treeVisibility!=500 || net || connecting.valid())
                throw std::runtime_error("Graphics range or profile round trip");
            button(OpenSettings);
            button(GraphicsTab);
            chooseAA(AntiAliasOff);
            button(CancelSettings);
            if (ui.aa!=1) throw std::runtime_error("Cancel changed anti-aliasing");
            report << "PASS: Graphics anti-aliasing selection, High default, persistence and cancel" << std::endl;
            report << "PASS: graphics midpoint, minimum, maximum and save" << std::endl;
            return;
        }
        ui.player = "Harbor";
        button(OpenSettings);
        for (char c : std::string("Mesa-7"))
            character(c);
        button(ToggleTags);
        button(GraphicsTab);
        ui.setVegetation(GroundDensityBar,145);
        ui.setVegetation(TreeVisibilityBar,120);
        button(VrTab);
        button(VrHand);
        button(VrTurn);
        button(VrSteady);
        button(ApplySettings);
        ui.player.clear();
        ui.showTags = true;
        ui.groundDensity=ui.treeVisibility=UiState::vegetationDefault;
        vrOptions={};
        loadProfile();
        if (ui.player != "Mesa-7" || ui.showTags || !vrOptions.leftHanded ||
            ui.groundDensity!=145 || ui.treeVisibility!=120 ||
            vrOptions.turnDegrees!=45 || vrOptions.smoothing!=2 || preferVR)
            throw std::runtime_error("Profile did not persist");
        button(OpenSettings);
        button(GraphicsTab);
        button(Defaults);
        button(GeneralTab);
        button(VrTab);
        button(Defaults);
        button(KeyPanel);
        button(ToggleTags);
        button(ApplySettings);
        if (ui.groundDensity!=250 || ui.treeVisibility!=250)
            throw std::runtime_error("Graphics defaults did not apply");
        atlasProbe=fs::exists(folder/"atlas.probe");
        ui.address = "127.0.0.1:" + std::to_string(port);
        connect(true);
        auto waitFor = [&](auto condition,double timeout=8.) {
            double end = now() + timeout;
            while (!condition()) {
                network();
                if (now() > end || ui.page == Page::Welcome)
                    throw std::runtime_error("Probe timed out: " + ui.message);
                Sleep(2);
            }
        };
        waitFor([&]() { return ui.page == Page::Play && regionReady; });
        const auto localModelsReady=[&]() {
            return std::all_of(blocks.begin(),blocks.end(),[](const Block& b) {
                const auto& a=assets[b.finish/2];
                return !a.bytes || a.ready;
            });
        };
        waitFor(localModelsReady,20.);
        if (!atlasProbe && !fs::exists(folder/"tour.probe") && !fs::exists(folder/"landscape.probe") && !fs::exists(folder/"biomes.probe")) {
            fullCatalogProbe=true;
            waitFor([&]() { return previewsReady && assets[tv].ready && assets[litTable].ready &&
                std::all_of(assets.begin()+tv,assets.end(),[](const auto& a){return !a.bytes || a.ready;}); },20.);
            if ((renderer->furniture.lightAt(tv, .14) - renderer->furniture.lightAt(tv, .76)).length() < .005)
                throw std::runtime_error("TV animation is static");
            report << "PASS: downloaded TV, animated light and table from the server" << std::endl;
        }
        auto frame = [&]() {
            draw();
            glFinish();
            if (glGetError() != GL_NO_ERROR)
                throw std::runtime_error("Probe: OpenGL error");
        };
        auto capture = [&](std::string name) {
            // Keep the test socket alive during long batches of PNG captures,
            // just as the interactive loop pumps it between ordinary frames.
            if (net && now()-packetTime>2.) network();
            frame();
            renderer->ui.screenshot(win.w, win.h, folder / (name + ".png"));
        };
        EditTool marker;
        auto pointAt = [&](Vec world) {
            updateCamera(.6);
            marker.preview.center = world;
            marker.project(win.w, win.h, camera(), view.yaw, view.pitch);
            pointer(int(round(marker.center.x * marker.scale)),
                    int(round(marker.center.y * marker.scale)));
            return MAKELPARAM(ui.mx,ui.my);
        };
        auto mouseClick = [&](int id) {
            auto xy = locate(id);
            dispatch(WM_MOUSEMOVE, 0, xy);
            dispatch(WM_LBUTTONDOWN, 0, xy);
            dispatch(WM_LBUTTONUP, 0, xy);
        };
#include "atlas-probe.inl"
#include "biome-probe.inl"
#include "landscape-probe.inl"
#include "tour-probe.inl"
        if (fs::exists(folder/"drive.probe")) {
            ui.aa=2;
            auto settle=[&](int ticks) {
                for (int i=0;i<ticks;++i) {
                    network();
                    simulate(tick);
                    if (i%6==0) frame();
                    Sleep(16);
                }
            };
            auto travel=[&](std::string destination) {
                Vec before=view.body.foot;
                keyDown(VK_RETURN);
                for(char c : "/go "+destination) character(c);
                keyDown(VK_RETURN);
                waitFor([&](){return regionReady && (view.body.foot-before).length()>20.;});
                settle(36);
            };
            settle(36);
            capture("overlook");
            travel("Garage");
            capture("garage");
            auto trail=std::find_if(blocks.begin(),blocks.end(),[&](const Block& b) {
                return openCar(b.finish/2) && b.withinReach(view.body.eye(),4.);
            });
            if (trail==blocks.end()) throw std::runtime_error("Garage car missing");
            Block testCar=*trail;
            for (int slot=tv;slot<materialCount;++slot) {
                if (!assets[slot].ready || !vehicle(slot)) continue;
                Block demo=testCar;
                demo.finish=2*slot;
                for (double size:{.25,1.,4.}) {
                    demo.size=size;
                    for (int seat=0;seat<vehicleSeats(slot);++seat) {
                        Vec p=seatOffset(demo,seat);
                        Vec top{p.x,demo.halfExtents().y,p.z};
                        if (pickedSeat(demo,demo.center+demo.axes.world(top),demo.axes.y*-1.)!=seat)
                            throw std::runtime_error("Wrong seat through roof");
                        if (!automobile(slot)) continue;
                        Vec door{copysign(demo.halfExtents().x,p.x),p.y,p.z};
                        if (pickedSeat(demo,demo.center+demo.axes.world(door),demo.axes.x*(seat%2 ? 1.:-1.))!=seat)
                            throw std::runtime_error("Wrong seat through door");
                    }
                }
            }
            report<<"PASS: scaled doors and seat positions"<<std::endl;
            {
                const auto oldSteps=zoomSteps;
                const auto before=view;
                const auto oldZoom=zoom, oldOrbit=orbit;
                presenting=ui.vrActive=vrArmed=true;
                ui.space.hidden=true;
                stereo={};
                Vec point=testCar.center+testCar.axes.world(seatOffset(testCar,0));
                Vec local=view.body.axes.local(unit(point-view.body.eye()));
                snapYaw=atan2(local.x,-local.z);
                const Vec f=Frame{}.forward(0.,asin(local.y));
                stereo.head.axes={{1,0,0},cross({1,0,0},f),f*-1.};
                vr={}; vr.focused=true;
                const Vec hand{.09,-.11,-.18};
                vr.aim={hand,unit(vrAxes().local(point-view.body.eye())-hand),true};
                trackHead(.016);
                updateHandCursor();
                if (ui.crosshairAction!=CursorGlyph::Wheel)
                    throw std::runtime_error("Missing VR driver icon");
#include "stereo-gallery.inl"
                fs::copy_file(folder/"left.png",folder/"vr-wheel.png",fs::copy_options::overwrite_existing);
                vr.aim={};
                trackHead(.016);
                updateHandCursor();
                if (ui.crosshairAction!=CursorGlyph::Count) throw std::runtime_error("Stale VR driver icon");
                report<<"PASS: VR driver wheel icon and tracking loss"<<std::endl;
                releaseVR();
                presenting=ui.vrActive=false;
                ui.space={};
                stereo={};
                rig={};
                view=before;
                zoomSteps=oldSteps;
                zoom=oldZoom; orbit=oldOrbit;
                syncCursor();
            }
            auto clickSeat=[&](int seat) {
                Vec point=testCar.center+testCar.axes.world(seatOffset(testCar,seat));
                Vec local=view.body.axes.local(unit(point-view.body.eye()));
                view.yaw=atan2(local.x,-local.z);
                view.pitch=-.68;
                auto xy=pointAt(point);
                int index=-1;
                updateHandCursor();
                uint32_t target=objectAtPointer(0,&index);
                report<<"Clicked "<<target<<" seat "<<index<<" expected "<<testCar.id<<" seat "<<seat<<std::endl;
                if (target!=testCar.id || index!=seat || !handHover)
                    throw std::runtime_error("Seat picking");
                dispatch(WM_LBUTTONDOWN,0,xy);
                dispatch(WM_LBUTTONUP,0,xy);
                waitFor([&](){return view.self.driving;});
                if (view.self.vehicleSeat!=seat || ui.vehicleActions()!=(seat ? 1 : 4))
                    throw std::runtime_error("Wrong seat or action bar");
            };
            keyDown('F');
            settle(12);
            if (!ui.flash || boatId) throw std::runtime_error("F must only use the flashlight");
            keyDown('F');
            clickSeat(0);
            view.yaw=1.24;
            view.pitch=-.32;
            while (view.seconds<carEntry.start+carEntry.walkTime+.34) settle(1);
            capture("opening");
            while (carEntry.active(view.seconds)) settle(1);
            settle(18);
            Vec parked=view.body.foot;
            if (!openCar(hull(blocks,boatId)->finish/2))
                throw std::runtime_error("Expected the open car");
            view.yaw=2.30;
            view.pitch=-.31;
            zoomSteps=3;
            settle(34);
            keyDown('F');
            if (ui.flash || !boatId) throw std::runtime_error("F toggled while driving");
            bool wasLit=ui.headlights;
            keyDown('1');
            waitFor([&](){return view.vehicleLights.count(boatId)!=0;});
            keyDown('2');
            settle(6);
            if (ui.headlights==wasLit) throw std::runtime_error("Headlight toggle");
            capture("driver");
            dispatch(WM_MOUSEWHEEL,MAKEWPARAM(0,5*WHEEL_DELTA),0);
            settle(6);
            if (!ui.firstPerson || zoomSteps!=0) throw std::runtime_error("Driver zoom");
            capture("cockpit");
            // Use the controller ray and the actual cockpit panel layout,
            // including the trigger press and release paths.
            auto vehicleTrigger=[&](int slot,double trigger) {
                preparePanels();
                ui.space.target=Pane::Bar;
                const auto pos=locate(ActionSlot+slot);
                const Vec target=ui.space[Pane::Bar].point(GET_X_LPARAM(pos),GET_Y_LPARAM(pos));
                const Vec hand{.16,-.18,-.24};
                vr={};
                vr.focused=true;
                vr.aim={hand,unit(vrAxes().local(target-camera().eye())-hand),true};
                vr.throttle=trigger;
                ui.vrPointer=false;
                trackHead(.016);
                if (ui.space.target!=Pane::Bar || ui.hover!=ActionSlot+slot)
                    throw std::runtime_error("VR vehicle bar pointer missed slot "+std::to_string(slot));
                simulate(0.);
                if (driveInput()!=0.) throw std::runtime_error("VR vehicle click affected speed");
            };
            {
                // Drive and cycle the bar with the sticks. Keep a held
                // stick from re-engaging after the runtime loses focus.
                presenting=ui.vrActive=true;
                vrArmed=false;
                lastMount=boatId;
                stereo={};
                snapYaw=0;
                auto stick=[&](double speed,double steer,bool focused=true) {
                    vr={};
                    vr.focused=focused;
                    vr.moveY=speed; vr.moveX=steer;
                    vr.turnY=speed>0 ? -.95 : 0;
                    trackHead(.016);
                    simulate(0.);
                };
                stick(0.,0.);
                stick(.88,-.7);
                if (driveInput()<.8 || steering()>-.6 || ui.vrSlot!=1)
                    throw std::runtime_error("VR stick or vehicle hotbar");
                stick(.88,0.,false);
                stick(.88,0.);
                stick(.88,0.);
                if (driveInput()!=0.) throw std::runtime_error("VR held stick after focus loss");
                stick(0.,0.);
                stick(-.93,.75);
                if (driveInput()>-.8 || steering()<.6) throw std::runtime_error("VR reverse control");
                stick(0.,0.);
                for (bool right:{true,false}) {
                    vr={}; vr.focused=true;
                    vr.aim={{},{0.,1.,0.},true};
                    (right ? vr.throttle : vr.brake)=.9;
                    trackHead(.016);
                    simulate(0.);
                    if (driveInput()!=0.) throw std::runtime_error("VR trigger became a pedal");
                    stick(0.,0.);
                }
                const Vec bar=ui.space[Pane::Bar].center;
                stereo.head.offset={.05,.01,.07};
                stick(0.,0.);
                if ((bar-ui.space[Pane::Bar].center).length()>.001)
                    throw std::runtime_error("Vehicle bar moved with the headset");
                stereo.head.offset={};
                vehicleTrigger(1,.31);
                vehicleTrigger(1,.95);
                if (!vrClickSent) throw std::runtime_error("VR vehicle button not dispatched");
                vehicleTrigger(1,0.);
                stereo.focused=true;
                for (int i:{0,1}) {
                    auto& h=stereo.hands[i];
                    h.valid=true;
                    h.wrist={i?-.18:.18,-.27,-.34};
                    h.axes={{1,0,0},{0,0,1},{0,-1,0}};
                    h.curl={.91,.78,.94,.93,.89};
                }
                rig.advance(stereo,.016,false);
#include "stereo-gallery.inl"
                rig={};
                presenting=ui.vrActive=false;
                releaseVR();
                report<<"PASS: VR stick driving, vehicle hotbar, trigger isolation and focus loss"<<std::endl;
            }
            for (int key : {'A','D'}) {
                keys[ui.physical(key)]=true;
                settle(20);
                capture(key=='A' ? "cockpit-left" : "cockpit-right");
                keys[ui.physical(key)]=false;
            }
            dispatch(WM_MOUSEWHEEL,MAKEWPARAM(0,-3*WHEEL_DELTA),0);
            if (ui.firstPerson) throw std::runtime_error("Leaving driver zoom");
            view.yaw=2.30;
            view.pitch=-.31;
            settle(16);
            for (int key : {'A','D'}) {
                keys[ui.physical(key)]=true;
                settle(21);
                capture(key=='A' ? "steer-left" : "steer-right");
                keys[ui.physical(key)]=false;
            }
            settle(20);
            view.yaw=0.;
            zoomSteps=followSteps;
            keys[ui.physical('W')]=true;
            settle(204);
            report<<"Chase camera "<<zoom<<" m, speed "<<view.body.velocity.length()<<" m/s, yaw "
                  <<view.yaw<<", pitch "<<view.pitch<<std::endl;
            if (zoom<7. || zoom>9.) throw std::runtime_error("Unexpected chase camera obstruction");
            capture("avenue");
            keys[ui.physical('W')]=false;
            keys[ui.physical('S')]=true;
            settle(121);
            keys[ui.physical('S')]=false;
            waitFor([&](){return pending.empty();});
            double metres=(view.body.foot-parked).length();
            if (!view.self.driving || metres<25. || view.body.velocity.length()>.3)
                throw std::runtime_error("Driving or braking failed");
            keyDown('3');
            settle(4);
            if (!boatId) throw std::runtime_error("Righting an upright car must not exit");
            {
                const int oldZoom=zoomSteps;
                const double oldPitch=view.pitch;
                presenting=ui.vrActive=vrArmed=true;
                stereo={};
                ui.space={};
                vr={}; vr.focused=true;
                trackHead(.016);
                vehicleTrigger(3,.95);
                vehicleTrigger(3,0.);
                waitFor([&](){return !boatId;});
                presenting=ui.vrActive=false;
                releaseVR();
                ui.space={};
                zoomSteps=oldZoom;
                view.pitch=oldPitch;
                syncCursor();
                report<<"PASS: tracked VR vehicle Exit click and server dismount"<<std::endl;
            }
            while (carEntry.active(view.seconds)) settle(1);
            settle(32);
            capture("parked");
            if (ui.inVehicle) throw std::runtime_error("Vehicle bar stuck");
            // Re-aim at the open car where the server left it.
            auto* parkedCar=hull(blocks,testCar.id);
            if (!parkedCar) throw std::runtime_error("Car gone after dismount");
            testCar=*parkedCar;
            clickSeat(1);
            if (!carEntry.active(view.seconds) || carEntry.seatIndex!=1)
                throw std::runtime_error("Passenger entry did not start");
            view.yaw=-1.24;
            view.pitch=-.32;
            while (view.seconds<carEntry.start+carEntry.walkTime+.34) settle(1);
            capture("passenger-opening");
            while (carEntry.active(view.seconds)) settle(1);
            settle(18);
            capture("passenger");
            mouseClick(ActionSlot);
            waitFor([&](){return !boatId;});
            travel("Lookout");
            report<<"PASS: left-click driver and passenger, headlights, horn, "<<metres<<" m, S brake, exit, return to lookout"<<std::endl;
            // Start a fresh car in the real continental sand field. Query
            // both the predicted state and the last acknowledged pose.
            const int model=testCar.finish/2;
            travel("Dunes");
            if (sample(planet,unit(view.body.foot)).dune<.9)
                throw std::runtime_error("Expected dune landing");
            double duneBearing=atan2(dot(view.body.axes.x,duneWind(view.body.axes.y)),
                                 -dot(view.body.axes.z,duneWind(view.body.axes.y)));
            net->sendLine("ACT",0,duneBearing,-.37,model,"PAINT",3);
            waitFor([&](){
                for (const auto& b:blocks) if (b.finish/2==model) {
                    testCar=b;
                    return true;
                }
                return false;
            });
            settle(18);
            clickSeat(0);
            while (carEntry.active(view.seconds)) settle(1);
            settle(10);
            Vec launch=view.body.foot;
            view.yaw=0.;
            view.pitch=-.22;
            zoomSteps=followSteps;
            keys[ui.physical('W')]=true;
            int air=0;
            for (int i=0;i<560;++i) {
                settle(1);
                const auto& motion=view.body.carMotion;
                if (motion.airTicks>air) {
                    air=motion.airTicks;
                    if (air==10) capture("crest");
                }
                if (i==92) capture("dune-drive");
                if (!boatId || ui.page!=Page::Play) throw std::runtime_error("Lost desert vehicle");
            }
            keys[ui.physical('W')]=false;
            keys[ui.physical('S')]=true;
            // This route can end midway through a jump. Keep S held,
            // but measure the braking budget from actual tyre contact.
            int flight=0;
            const double takeoffSpeed=dot(view.body.velocity,view.body.axes.forward(0.));
            while (view.body.carMotion.airTicks && flight<90) {
                settle(1);
                ++flight;
            }
            if (view.body.carMotion.airTicks) throw std::runtime_error("Dune landing timeout");
            // The first impact can be followed by a suspension rebound.
            // Allow its small loss, but not a full stop or braking in flight.
            if (flight>15 && dot(view.body.velocity,view.body.axes.forward(0.))<.90*takeoffSpeed)
                throw std::runtime_error("Dune landing lost forward momentum");
            report<<"Airborne for "<<flight<<" ticks after braking input"<<std::endl;
            // The long-travel 4x4 can hop again while it slows. Brakes do
            // nothing in flight, so budget only the ticks spent on the sand.
            for (int grounded=0,brakingTicks=0;grounded<170 && brakingTicks<300;++brakingTicks) {
                settle(1);
                grounded+=!view.body.carMotion.airTicks;
            }
            waitFor([&](){return pending.empty();});
            report<<"Sand drive "<<(view.body.foot-launch).length()<<" m, airborne "<<air<<" ticks, speed after S "<<view.body.velocity.length()<<std::endl;
            if ((view.body.foot-launch).length()<85 || view.body.velocity.length()>.3 || air<3)
                throw std::runtime_error("Dune drive, launch or stop failed");
            keys[ui.physical('S')]=false;
            settle(4);
            keys[ui.physical('S')]=true;
            settle(25);
            if (dot(view.body.velocity,view.body.axes.forward(0.))>=-.3)
                throw std::runtime_error("Fresh S did not reverse");
            keys[ui.physical('S')]=false;
            report<<"PASS: dune crest, held brake, reverse on fresh press"<<std::endl;
            const Vec release=view.body.foot;
            keyDown('4');
            waitFor([&](){return !boatId;});
            if (carEntry.active(view.seconds)) throw std::runtime_error("Moving exit followed the car");
            const Vec exitPoint=view.body.foot;
            settle(65);
            auto* loose=hull(blocks,testCar.id);
            if (!loose || (loose->center-release).length()<.15 || (view.body.foot-exitPoint).length()>.25)
                throw std::runtime_error("Driver and coasting hull did not separate");
            view.pitch=-.93;
            zoomSteps=2;
            keys[ui.physical('W')]=true;
            settle(84);
            keys[ui.physical('W')]=false;
            // Look back at the trail so the camera can see several prints.
            orbit=2.76;
            view.yaw+=orbit;
            zoomSteps=3;
            view.pitch=-1.04;
            settle(12);
            capture("footprints");
            report<<"PASS: moving exit, independent coast and walk on sand"<<std::endl;
            return;
        }
#include "vr-probe.inl"
        keyDown(VK_ESCAPE);
        button(OpenSettings);
        for (char c : std::string("Ranger_8"))
            character(c);
        capture("settings");
        mouseClick(GraphicsTab);
        auto densityBar=locate(GroundDensityBar);
        dispatch(WM_LBUTTONDOWN,0,densityBar);
        dispatch(WM_MOUSEMOVE,0,MAKELPARAM(0,GET_Y_LPARAM(densityBar)));
        if (ui.draftGroundDensity!=0 || ui.draftTreeVisibility!=250)
            throw std::runtime_error("Ground vegetation minimum or slider independence");
        dispatch(WM_LBUTTONUP,0,MAKELPARAM(win.w-1,GET_Y_LPARAM(densityBar)));
        auto treeBar=locate(TreeVisibilityBar);
        dispatch(WM_LBUTTONDOWN,0,treeBar);
        dispatch(WM_LBUTTONUP,0,MAKELPARAM(win.w-1,GET_Y_LPARAM(treeBar)));
        if (ui.graphicsSlider!=None || ui.draftGroundDensity!=500 || ui.draftTreeVisibility!=500)
            throw std::runtime_error("Vegetation slider release");
        dispatch(WM_MOUSEMOVE,0,treeBar);
        dispatch(WM_MOUSEWHEEL,MAKEWPARAM(0,-WHEEL_DELTA),treeBar);
        if (ui.draftTreeVisibility!=495 || ui.draftGroundDensity!=500)
            throw std::runtime_error("Tree visibility wheel adjustment");
        capture("graphics");
        keyDown(VK_ESCAPE);
        if (ui.player != "Mesa-7" || ui.page != Page::Paused || ui.groundDensity!=250 || ui.treeVisibility!=250)
            throw std::runtime_error("Cancel changed the profile");
        report << "PASS: independent vegetation sliders, wheel, bounds, defaults, persistence and cancel" << std::endl;
        button(OpenSettings);
        for (char c : std::string("Ranger_8"))
            character(c);
        button(ApplySettings);
        waitFor([&]() { return ui.page == Page::Play && regionReady; });
        if (ui.player != "Ranger_8")
            throw std::runtime_error("Failed to rejoin as a new user");
        report << "PASS: settings, save, cancel, username change and rejoin" << std::endl;
        if (!ui.canBuild() || renderer->model.size() != 3024)
            throw std::runtime_error("Probe needs the default building tools and model");
        capture("join");
        if (!zoomSteps || ui.firstPerson || !view.cameraOffset.length2())
            throw std::runtime_error("Expected a third-person spawn");
        const double initialYaw = facing();
        keys[ui.physical('W')] = keys[ui.physical('D')] = true;
        simulate(tick);
        const double tap = remainder(facing() - initialYaw, 6.28318530718);
        if (pending.empty() || pending.back().strafe || pending.back().forward != 1 ||
            tap < .006 || tap > .008 || fabs(pending.back().yaw-facing()) > .00001)
            throw std::runtime_error("Expected a gentle W+D tap while walking");
        simulate(2*tick);  // Two more steps at 30 fps.
        const double arc = remainder(facing()-initialYaw,6.28318530718);
        if (arc <= 3*tap) throw std::runtime_error("Turn did not ease up to speed");
        dispatch(WM_KEYUP,ui.physical('D'),0);
        simulate(tick);
        if (fabs(remainder(facing()-initialYaw,6.28318530718)-arc) > .00001)
            throw std::runtime_error("Turn drifted after release");
        keys[ui.physical('A')] = true;
        for (int i=0; i<6; ++i) simulate(.5*tick);  // Same three steps at 120 fps.
        if (pending.back().strafe || fabs(remainder(facing()-initialYaw,6.28318530718)) > .00001)
            throw std::runtime_error("Unequal left and right turns at different frame rates");
        KeyboardTurn heldTurn;
        for (int i=0; i<14; ++i) heldTurn.step(1);
        if (fabs(heldTurn.step(1)/tick - 6.28318530718/5.) > .00001 ||
            fabs(heldTurn.step(-1)+tap) > .00001 || heldTurn.step(0) != 0.)
            throw std::runtime_error("Held turn speed, reversal or release");
        dispatch(WM_KEYUP,ui.physical('W'),0);
        dispatch(WM_KEYUP,ui.physical('A'),0);
        const Vec stationaryFoot = view.body.foot;
        const double walkBlend = walking, restingStride = stride;
        const auto beforeTurn = sequence;
        keys[ui.physical('A')] = true;
        simulate(tick);
        if (pending.back().seq != beforeTurn+1 || pending.back().forward || pending.back().strafe ||
            fabs(remainder(pending.back().yaw-initialYaw,6.28318530718)+tap) > .00001 ||
            cross(view.body.axes.y, stationaryFoot).length() > .001 ||
            walking > walkBlend || stride != restingStride)
            throw std::runtime_error("Turning in place must send facing without walking");
        dispatch(WM_KEYUP,ui.physical('A'),0);
        keys[ui.physical('S')] = keys[ui.physical('D')] = true;
        simulate(tick);
        if (pending.back().forward != -1 || pending.back().strafe ||
            fabs(remainder(facing()-initialYaw,6.28318530718)) > .00001)
            throw std::runtime_error("Expected D to turn while walking backwards");
        beginTurn(WM_LBUTTONDOWN);
        dispatch(WM_KILLFOCUS,0,0);
        dispatch(WM_SETFOCUS,0,0);
        if (ui.page != Page::Play || cameraButton || keys[ui.physical('D')] || keys[ui.physical('S')])
            throw std::runtime_error("Lost focus while steering");
        const auto playCenter = MAKELPARAM(win.w/2,win.h/2);
        const auto lookRight = MAKELPARAM(win.w/2+32,win.h/2);
        dispatch(WM_RBUTTONDOWN,0,playCenter);
        keys[ui.physical('A')] = true;
        simulate(tick);
        if (pending.back().forward || pending.back().strafe != -1 || view.self.strafe >= 0. ||
            fabs(remainder(facing()-initialYaw,6.28318530718)) > .00001)
            throw std::runtime_error("Right mouse + A should sidestep without turning");
        keys[ui.physical('W')] = true;
        dispatch(WM_MOUSEMOVE,MK_RBUTTON,lookRight);
        const double mouseHeading = facing();
        simulate(tick);
        if (pending.back().forward != 1 || pending.back().strafe != -1 ||
            remainder(mouseHeading-initialYaw,6.28318530718) < .1 ||
            fabs(remainder(pending.back().yaw-mouseHeading,6.28318530718)) > .00001)
            throw std::runtime_error("Keyboard turn fought right-drag steering");
        dispatch(WM_MOUSEMOVE,MK_RBUTTON,playCenter);
        dispatch(WM_RBUTTONUP,0,playCenter);
        dispatch(WM_KEYUP,ui.physical('W'),0);
        dispatch(WM_KEYUP,ui.physical('A'),0);
        if (strafing()) throw std::runtime_error("Right mouse release left sidestepping active");

        auto middleTap = [&](LPARAM at) {
            dispatch(WM_MBUTTONDOWN,MK_MBUTTON,at);
            dispatch(WM_MBUTTONUP,0,at);
        };
        middleTap(playCenter);
        simulate(tick);
        if (!middleWalk.latched || pending.back().forward != 1 || !pending.back().sprint)
            throw std::runtime_error("Middle tap did not start auto-run");
        middleTap(playCenter);
        if (forwardInput() || sprintInput()) throw std::runtime_error("Second middle tap did not stop");
        const auto nudge = MAKELPARAM(win.w/2+2,win.h/2);
        dispatch(WM_MBUTTONDOWN,MK_MBUTTON,playCenter);
        dispatch(WM_MOUSEMOVE,MK_MBUTTON,nudge);
        if (middleWalk.dragged || fabs(facing()-initialYaw) > .00001)
            throw std::runtime_error("Middle click jitter changed the heading");
        dispatch(WM_MOUSEMOVE,MK_MBUTTON,MAKELPARAM(win.w/2+4,win.h/2));
        if (!middleWalk.dragged || fabs(facing()-initialYaw-.008) > .00001)
            throw std::runtime_error("Middle steering delayed or accumulated click jitter");
        dispatch(WM_MOUSEMOVE,MK_MBUTTON,nudge);
        dispatch(WM_MBUTTONUP,0,nudge);
        if (forwardInput() || strafing() || fabs(facing()-initialYaw) > .00001)
            throw std::runtime_error("Fast middle drag toggled auto-run");
        dispatch(WM_MBUTTONDOWN,MK_MBUTTON,playCenter);
        dispatch(WM_MBUTTONUP,0,lookRight);
        if (forwardInput()) throw std::runtime_error("Coalesced drag toggled auto-run");
        dispatch(WM_MBUTTONDOWN,MK_MBUTTON,playCenter);
        middleWalk.pressedAt -= 300;
        dispatch(WM_MOUSEMOVE,MK_MBUTTON,lookRight);
        simulate(tick);
        if (pending.back().forward != 1 || pending.back().sprint || !strafing() ||
            fabs(pending.back().yaw-mouseHeading) > .00001)
            throw std::runtime_error("Middle walk did not follow the mouse");
        dispatch(WM_RBUTTONDOWN,MK_MBUTTON|MK_RBUTTON,lookRight);
        dispatch(WM_MOUSEMOVE,MK_MBUTTON|MK_RBUTTON,playCenter);
        dispatch(WM_RBUTTONUP,MK_MBUTTON,playCenter);
        if (!forwardInput() || !strafing() || fabs(facing()-initialYaw) > .00001)
            throw std::runtime_error("Right mouse interrupted middle steering");
        dispatch(WM_MOUSEMOVE,MK_MBUTTON,lookRight);
        dispatch(WM_RBUTTONDOWN,MK_MBUTTON|MK_RBUTTON,lookRight);
        dispatch(WM_MBUTTONUP,MK_RBUTTON,lookRight);
        if (forwardInput() || cameraButton != WM_RBUTTONDOWN || fabs(facing()-mouseHeading) > .00001)
            throw std::runtime_error("Middle release interrupted right mouse steering");
        dispatch(WM_MOUSEMOVE,MK_RBUTTON,playCenter);
        dispatch(WM_RBUTTONUP,0,playCenter);
        if (fabs(facing()-initialYaw) > .00001)
            throw std::runtime_error("Overlapping camera drags applied a delta twice");
        middleTap(playCenter);
        dispatch(WM_MBUTTONDOWN,MK_MBUTTON,playCenter);
        middleWalk.pressedAt -= 300; // Emulate a long press without waiting.
        simulate(tick);
        if (!middleWalk.held || pending.back().forward != 1 || pending.back().sprint)
            throw std::runtime_error("Middle hold did not switch from auto-run to walking");
        keys[ui.physical(VK_SHIFT)] = true;
        simulate(tick);
        if (!middleWalk.held || pending.back().forward != 1 || !pending.back().sprint)
            throw std::runtime_error("Middle hold with Shift did not sprint");
        dispatch(WM_MBUTTONUP,0,playCenter);
        dispatch(WM_KEYUP,ui.physical(VK_SHIFT),0);
        if (forwardInput()) throw std::runtime_error("Long middle press latched after release");
        for (int key : {'W','S'}) {
            middleTap(playCenter);
            dispatch(WM_KEYDOWN,ui.physical(key),0);
            dispatch(WM_KEYUP,ui.physical(key),0);
            if (forwardInput()) throw std::runtime_error("Movement key did not cancel automatic walking");
        }
        middleTap(playCenter);
        keyDown('E');
        middleTap(playCenter);
        if (forwardInput()) throw std::runtime_error("Middle walk active with backpack open");
        keyDown('E');
        dispatch(WM_MBUTTONDOWN,MK_MBUTTON,playCenter);
        dispatch(WM_KILLFOCUS,0,0);
        dispatch(WM_SETFOCUS,0,0);
        dispatch(WM_MBUTTONUP,0,playCenter);
        if (forwardInput()) throw std::runtime_error("Middle walk survived focus loss");
        report << "PASS: right-drag steering, lateral steps, middle tap, hold and cancellation" << std::endl;
        dispatch(WM_MOUSEWHEEL,MAKEWPARAM(0,24*WHEEL_DELTA),0);
        dispatch(WM_MBUTTONDOWN,MK_MBUTTON,playCenter);
        dispatch(WM_MOUSEMOVE,MK_MBUTTON,lookRight);
        if (fabs(facing()-initialYaw-32*.00195) > .00001)
            throw std::runtime_error("Middle hold changed first-person sensitivity");
        dispatch(WM_MOUSEMOVE,MK_MBUTTON,playCenter);
        dispatch(WM_MBUTTONUP,0,playCenter);
        if (forwardInput()) throw std::runtime_error("First-person middle drag toggled auto-run");
        report << "PASS: middle drag steering, mouse handover and first-person sensitivity" << std::endl;
        keys[ui.physical('D')] = true;
        simulate(tick);
        if (pending.back().forward || pending.back().strafe != 1 ||
            fabs(remainder(facing()-initialYaw,6.28318530718)) > .001)
            throw std::runtime_error("Expected D alone to sidestep in first person");
        keys[ui.physical('W')] = true;
        simulate(tick);
        if (!ui.firstPerson || pending.back().strafe != 1 ||
            fabs(remainder(facing()-initialYaw,6.28318530718)) > .001)
            throw std::runtime_error("Expected first-person W+D to strafe");
        dispatch(WM_KILLFOCUS,0,0);
        dispatch(WM_SETFOCUS,0,0);
        if (ui.page != Page::Play || !ui.firstPerson || keys[ui.physical('W')])
            throw std::runtime_error("Lost focus in first person");
        dispatch(WM_MOUSEWHEEL,MAKEWPARAM(0,-followSteps*WHEEL_DELTA),0);
        waitFor([&] { return pending.empty(); });
        report << "PASS: gentle turns at 30/60/120 fps, release, strafing and focus changes" << std::endl;
        net->sendLine("GO", "Meadow");
        waitFor([&]() { return ui.message == "Meadow" && regionReady; });
        const size_t existing = blocks.size();
        waitFor([&]() { return nearby.size() == 2; });
        keyDown(VK_ESCAPE);
        button(OpenWorld);
        button(TimePreset + 1);
        waitFor([&] { return !worldDirty() && !pendingEnvironment; });
        keyDown(VK_ESCAPE);
        keyDown(VK_ESCAPE);
        simulate(.02);
        setBuilding(true);
        view.pitch=-.72;
        updateCamera(1.);
        auto meadow=MAKELPARAM(win.w/2,win.h/2);
        dispatch(WM_MOUSEMOVE,0,meadow);
        dispatch(WM_RBUTTONDOWN,0,meadow);
        if (pressedBuild) throw std::runtime_error("Seed foliage stole a delete click");
        dispatch(WM_RBUTTONUP,0,meadow);
        keyDown('C');
        if (ui.terrainTool!=int(TerrainTool::Clear)) throw std::runtime_error("Missing Clear tool");
        simulate(tick);
        capture("before-clearing");
        auto oldTerrain=planet.terrain;
        dispatch(WM_LBUTTONDOWN,MK_LBUTTON,meadow);
        dispatch(WM_LBUTTONUP,0,meadow);
        waitFor([&]{frame();return planet.terrain!=oldTerrain && renderer->landscapeReady();},15.);
        capture("after-clearing");
        keyDown('2');
        report << "PASS: circular clearing in Build mode" << std::endl;
        setBuilding(false);
        view.yaw = 3.62;
        view.pitch = -.20;
        updateCamera(1.);
        ui.message.clear();
        if (view.visitors.size() != 2 || view.visitors[0].name != "Scout" ||
            view.visitors[1].name != "Juniper")
            throw std::runtime_error("Visitor usernames missing");
        capture("players");
        if (fs::exists(home() / "test-live")) {
            const auto lines = ui.chat.size();
            const double previousUntil = chatUntil;
            auto encodedVoice=voice::encode(Sound::voiceProbe());
            std::ofstream(home() / "voice-probe.tmp") << encodedVoice;
            fs::rename(home()/"voice-probe.tmp",home()/"ready-for-chat");
            waitFor([&] { return ui.chat.size() >= lines + 2; });
            if (ui.chat[lines].sender != L"Scout" || ui.chat[lines].body != L"Heading up to the lookout?" ||
                ui.chat[lines+1].sender != L"Juniper" ||
                ui.chat[lines+1].body != L"Sure, let\u2019s take the forest trail.")
                throw std::runtime_error("Missing conversation in chat");
            if (!ui.voiceAvailable || ui.micLive || sound.capturing()) throw std::runtime_error("Voice startup state");
            if (!ui.speaking.count("Scout")) throw std::runtime_error("No voice from nearby live player");
            ui.speaking.clear();
            const std::string speech=Sound::voiceProbe();
            auto talk=[&](double metres) {
                std::ostringstream frame;
                frame<<std::setprecision(17)<<"VOICE Scout "<<view.body.foot+view.body.axes.x*metres<<" "<<voice::encode(speech);
                return receive(frame.str()) && ui.speaking.count("Scout");
            };
            if (speech.empty() || talk(43.) || !talk(30.48) || !talk(2.) ||
                voice::gain(30.48)>.1f || voice::gain(30.48)<.03f)
                throw std::runtime_error("Proximity audio");
            report<<"PASS: synthetic voice, quiet gate, Opus playback, attenuation and cutoff"<<std::endl;
            capture("talking");
            const auto& bubbles = renderer->ui.bubbles;
            for (size_t i = 0; i < view.visitors.size(); ++i) {
                const auto& name = view.visitors[i].name;
                auto it = bubbles.find(name);
                if (it == bubbles.end() || !it->second.texture ||
                    it->second.text != ui.chat[lines+i].body)
                    throw std::runtime_error("Missing speech bubble for " + name);
            }

            // Use the same packet handler without waiting for the server's chat cooldown.
            // 98 letters and a tree are 99 code points, but 100 UTF-16 units.
            const auto packet = "CHAT Scout " + std::string(98, 'x') + u8"\U0001F332";
            const auto body = std::wstring(98, L'x') + L"\U0001F332";
            if (!receive(packet) || !ui.speech.count("Scout") || ui.speech.at("Scout").text != body)
                throw std::runtime_error("99-character speech did not replace Scout's bubble");
            capture("talking-long");
            if (!receive(packet + "!") || ui.chat.back().body != body + L"!" ||
                ui.speech.count("Scout") || !ui.speech.count("Juniper"))
                throw std::runtime_error("100-character message should appear only in chat");
            if (!receive("CHAT " + sessionName + " I'll meet you there.")) throw std::runtime_error("Local speech");
            ui.speaking[sessionName]=now()+.25;
            capture("talking-local");
            if (!bubbles.count(sessionName) || bubbles.count("Scout"))
                throw std::runtime_error("Local speech or retired texture");
            ui.speech.clear();
            ui.chat.resize(lines);
            chatUntil = previousUntil;
            ui.chatVisible = now() < chatUntil;
            ++ui.chatRevision;
            report << "PASS: two live speech bubbles and the Unicode length limit" << std::endl;
        }
        keyDown(VK_F1);
        if (!ui.help) throw std::runtime_error("F1 did not show controls");
        capture("controls");
        keyDown(VK_F1);
        if (ui.help) throw std::runtime_error("F1 did not hide controls");
        dispatch(WM_MOUSEWHEEL, MAKEWPARAM(0,-3*WHEEL_DELTA), 0);
        updateCamera(.5);
        if (zoom < 1 || dot(view.self.forward,view.body.axes.forward(view.yaw,view.pitch)) < .9999)
            throw std::runtime_error("Follow camera");
        capture("third-person");
        dispatch(WM_MOUSEWHEEL,MAKEWPARAM(0,-24*WHEEL_DELTA),0);
        updateCamera(1);
        if (zoomSteps != 12 || zoom>24) throw std::runtime_error("Camera limit");
        capture("third-person-wide");
        dispatch(WM_MOUSEWHEEL,MAKEWPARAM(0,24*WHEEL_DELTA),0);
        updateCamera(1);
        if (view.cameraOffset.length2() || zoom) throw std::runtime_error("First person return");
        report << "PASS: follow camera, orbit direction, zoom limit and first-person return" << std::endl;
        {
            const auto lines=ui.chat.size();
            const double previousUntil=chatUntil;
            auto command=[&](const std::string& text) {
                for (char c:text) character(c);
                keyDown(VK_RETURN);
            };
            command("/zoom 4.5");
            command("/zoom 0");
            command("/zoom 16x");
            if (view.lens!=1./4.5 || zoomSteps || view.cameraOffset.length2())
                throw std::runtime_error("Optical zoom changed camera distance or accepted invalid input");
            const int mx=ui.mx, my=ui.my;
            ui.mx=win.w/4;
            ui.my=win.h/3;
            EditTool target;
            target.preview.center=view.eye()+cursorRay()*5.;
            projectHandles(target);
            if (fabs(target.center.x*target.scale-ui.mx)>.01 || fabs(target.center.y*target.scale-ui.my)>.01)
                throw std::runtime_error("Zoomed cursor and edit handles disagree");
            ui.mx=mx;
            ui.my=my;
            keys[VK_SHIFT]=true;
            keyDown(VK_F2);
            keys[VK_SHIFT]=false;
            if (snap!=Photo::Scene) throw std::runtime_error("Clean photo shortcut");
            const auto photo=folder/"zoom.png";
            draw(&photo);
            snap=Photo::Off;
            command("/zoom reset");
            if (view.lens!=1. || !fs::exists(photo)) throw std::runtime_error("Optical zoom reset or photo");
            ui.chat.resize(lines);
            chatUntil=previousUntil;
            ui.chatVisible=now()<chatUntil;
            ++ui.chatRevision;
            report<<"PASS: optical zoom, cursor projection, clean photo and reset"<<std::endl;
        }
        keyDown(VK_ESCAPE);
        bool wasAdmin=ui.admin;
        ui.admin=false;
        capture("guest-menu");
        button(OpenWorld);
        if (ui.page!=Page::Paused || ui.toolsOpen) throw std::runtime_error("Guest menu changed mode");
        ui.admin=wasAdmin;
        button(OpenSettings);
        mouseClick(GraphicsTab);
        mouseClick(AntiAliasStandard);
        mouseClick(AntiAliasHigh);
        button(KeyPanel);
        capture("bindings");
        mouseClick(ControllerTab);
        if (!ui.controllerPage) throw std::runtime_error("Controller tab");
        capture("controller");
        mouseClick(KeyboardTab);
        XINPUT_GAMEPAD samplePad{};
        samplePad.sThumbLX=-32768;
        samplePad.bRightTrigger=255;
        samplePad.sThumbRY=26500;
        samplePad.wButtons=XINPUT_GAMEPAD_A|XINPUT_GAMEPAD_RIGHT_THUMB;
        auto axes=VehiclePad::read(samplePad,0);
        if (axes.steer!=-1 || axes.throttle!=1 || axes.lookY<=.1 || !axes.horn || !axes.firstPerson ||
            VehiclePad::read(samplePad,samplePad.wButtons).horn)
            throw std::runtime_error("Gamepad axis or button mapping");
        report<<"PASS: controller tab, synthetic stick, trigger and button edges"<<std::endl;
        button(KeyButton);
        keyDown('G');
        if (ui.draftKeys[0] != 'G')
            throw std::runtime_error("Remap failed");
        button(Defaults);
        button(KeyButton + 13);
        keyDown('G');
        keyDown(VK_RETURN);
        loadProfile();
        if (ui.physical('P') != 'G')
            throw std::runtime_error("Binding not saved");
        if (ui.aa != 2)
            throw std::runtime_error("Anti-aliasing setting failed");
        keyDown(VK_ESCAPE);
        keyDown('P');
        if (ui.page != Page::Play || ui.menu())
            throw std::runtime_error("Old binding still active");
        keyDown('G');
        if (!ui.gear())
            throw std::runtime_error("Remapped player panel");
        keyDown('G');
        keyDown(VK_ESCAPE);
        button(OpenSettings);
        button(KeyPanel);
        button(Defaults);
        button(ApplySettings);
        keyDown(VK_ESCAPE);
        if (ui.buildMode())
            throw std::runtime_error("Default mode should be Play");
        // Rejoining as Ranger_8 starts a fresh thumbnail stream. Capture
        // the backpack after the last vehicle icons have arrived.
        waitFor([&]() { return previewsReady; },20.);
        keyDown('E');
        capture("inventory");
        if (!ui.catalog() || ui.category != InventoryTab || ui.items() || ui.overflow())
            throw std::runtime_error("Backpack should start on an empty Inventory tab");
        if (!ui.admin || !ui.canWood || !ui.canFurnish)
            throw std::runtime_error("Server features");
        keyDown('P');
        capture("wear");
        if (ui.outfit != 126) throw std::runtime_error("New players should start without a hat");
        button(Garment);
        if (ui.outfit != 127)
            throw std::runtime_error("Hat toggle");
        button(Garment);
        keyDown('F');
        if (!ui.flash)
            throw std::runtime_error("Flashlight");
        button(Accessory);
        keyDown('P');
        button(EquipmentTab);
        capture("equipment");
        button(BuildingTab);
        capture("building-materials");
        button(Item + 1);
        capture("selected");
        if (!ui.tool || ui.material != 0)
            throw std::runtime_error("Failed to select concrete");
        keyDown('P');
        auto concrete = locate(Item + 1), mainHand = locate(Hand);
        dispatch(WM_LBUTTONDOWN, 0, concrete);
        dispatch(WM_MOUSEMOVE, 0, mainHand);
        capture("drag");
        dispatch(WM_LBUTTONUP, 0, mainHand);
        auto mouseDrag = [&](int source, int target) {
            auto from = locate(source), to = locate(target);
            dispatch(WM_LBUTTONDOWN, 0, from);
            dispatch(WM_MOUSEMOVE, 0, to);
            dispatch(WM_LBUTTONUP, 0, to);
        };
        middleTap(locate(ClothingTab));
        if (forwardInput()) throw std::runtime_error("Backpack click started automatic walking");
        mouseDrag(Hand, Hand + 1);
        if (ui.hands[0] != -1 || ui.hands[1] != 1)
            throw std::runtime_error("Hand swap");
        mouseDrag(Hand + 1, Hand);
        mouseClick(EquipmentTab);
        capture("equipment-hover");
        mouseDrag(Garment+6,PanelBody);
        ui.outfit=127;
        loadProfile();
        if (ui.outfit!=62 || ui.category!=EquipmentTab)
            throw std::runtime_error("Backpack stow and reload");
        capture("pack-stowed");
        mouseDrag(Item+backpackItem,Garment+6);
        if (ui.outfit!=126) throw std::runtime_error("Backpack equip");
        keyDown('F');
        mouseDrag(Accessory, PanelBody);
        keyDown('F');
        ui.hasFlashlight = true;
        loadProfile();
        if (ui.hasFlashlight || ui.flash)
            throw std::runtime_error("Flashlight not stowed");
        capture("stored");
        mouseDrag(Item + flashlightItem, Garment);
        if (ui.hasFlashlight)
            throw std::runtime_error("Flashlight in hat slot");
        mouseDrag(Item + flashlightItem, Accessory);
        keyDown('F');
        if (!ui.hasFlashlight || !ui.flash)
            throw std::runtime_error("Flashlight failed to equip");
        keyDown('F');
        mouseClick(ClothingTab);
        dispatch(WM_MOUSEMOVE,0,locate(Item+firstClothing));
        if (ui.variantCount()) throw std::runtime_error("Hover opened a color card");
        mouseClick(Item+firstClothing);
        mouseClick(VariantSwatch+4);
        mouseClick(PanelBody); // Hat swatches cover the neighboring jacket.
        mouseClick(Item+firstClothing+cloth::Jacket);
        if (!holds(ui,firstClothing+cloth::Jacket))
            throw std::runtime_error("Choosing a jacket color removed it");
        mouseClick(VariantSwatch+2);
        dispatch(WM_MOUSEMOVE,0,locate(Item+firstClothing+cloth::Jacket));
        frame();
        Sleep(100);
        capture("clothing-options");
        // Eight dyes leave the lower-right square recessed. Pressing it must
        // neither change the jacket nor select the item under the palette.
        auto last=locate(VariantSwatch+7), prev=locate(VariantSwatch+6);
        auto blank=MAKELPARAM(2*GET_X_LPARAM(last)-GET_X_LPARAM(prev)+4,GET_Y_LPARAM(last)+4);
        dispatch(WM_MOUSEMOVE,0,blank);
        if (ui.hover!=VariantBody) throw std::runtime_error("Empty swatch should be inert");
        dispatch(WM_LBUTTONDOWN,0,blank);
        dispatch(WM_LBUTTONUP,0,blank);
        if (ui.variantItem!=firstClothing+cloth::Jacket || ui.variantIndex()!=2)
            throw std::runtime_error("Empty swatch changed garment");
        report<<"PASS: hover, click, 3x3 swatches, inactive cells, clothing and backpack"<<std::endl;
        ui.wardrobe=0;
        loadProfile();
        if (!holds(ui,firstClothing) || wardrobeIndex(ui.wardrobe,0)!=4 || wardrobeIndex(ui.wardrobe,cloth::Jacket)!=2)
            throw std::runtime_error("Hat color was not saved");
        mouseClick(VariantSwatch);
        mouseClick(PanelBody);
        mouseClick(Item+firstClothing);
        mouseClick(Item+firstClothing);
        mouseDrag(Item + firstClothing, Garment);
        ui.outfit=126;
        loadProfile();
        if (ui.outfit != 127)
            throw std::runtime_error("Failed to equip and persist hat");
        mouseDrag(Garment, PanelBody);
        if (ui.outfit != 126)
            throw std::runtime_error("Failed to store hat");
        capture("clothing");
        mouseClick(InventoryTab);
        if (ui.category != InventoryTab || ui.items() || ui.scroll)
            throw std::runtime_error("Expected empty Inventory after changing tabs");
        mouseClick(BuildingTab);
        auto itemAt=[&](int index) {
            for (int i=0;i<materialCount;++i) if (ui.buildRow(i)==index) return Item+i+1;
            throw std::runtime_error("Missing building material");
        };
        auto savedAssets = assets;
        if (ui.buildRow(3)>=0 || ui.buildRow(tv)>=0) throw std::runtime_error("Decoration on Building tab");
        pointer(win.w/2,win.h/2);
        capture("materials");
        ui.scroll=ui.overflow();
        capture("building-materials");
        ui.scroll=0;
        // Exercise an overflowing grid even with a minimal test server.
        for (int i=8;i<materialCount;++i) {
            assets[i].kind=3;
            assets[i].ready=i<8+UiState::columns*UiState::visibleRows+1-4;
        }
        auto firstItem = locate(Item+1), sixthItem = locate(itemAt(5)), seventhItem = locate(itemAt(6));
        if (GET_Y_LPARAM(firstItem) != GET_Y_LPARAM(sixthItem) ||
            GET_X_LPARAM(firstItem) != GET_X_LPARAM(seventhItem) ||
            GET_Y_LPARAM(firstItem) >= GET_Y_LPARAM(seventhItem))
            throw std::runtime_error("Expected six inventory columns");
        int extraItem=itemAt(UiState::columns*UiState::visibleRows)-Item;
        dispatch(WM_MOUSEMOVE,0,firstItem); // Wheel events route to the hovered panel.
        dispatch(WM_MOUSEWHEEL, MAKEWPARAM(0, -120), 0);
        if (ui.scroll != 1 || ui.overflow() != 1 || !locate(Item+extraItem))
            throw std::runtime_error("Inventory scrolling");
        assets = savedAssets;
        ui.scroll = 0;
        pointer(win.w / 2, win.h / 2);
        capture("scrolled");
        mouseClick(DecorationsTab);
        if (ui.buildRow(3)<0 || ui.buildRow(tv)<0 || ui.buildRow(0)>=0)
            throw std::runtime_error("Wrong decoration assortment");
        pointer(win.w/2,win.h/2);
        capture("furniture");
        mouseClick(FunctionalTab);
        for (int slot=tv;slot<materialCount;++slot) {
            if (vehicle(slot) && ui.buildRow(slot)>=0)
                throw std::runtime_error("Vehicle still listed under Functional");
            if (assets[slot].ready && seating(slot) &&
                (ui.buildRow(slot)<0 || interactionGlyph(slot,false,false,false)!=CursorGlyph::Seat))
                throw std::runtime_error("Missing functional seat or cursor");
        }
        pointer(win.w/2,win.h/2);
        capture("functional");
        mouseClick(VehiclesTab);
        int boats=0, cars=0;
        for (int slot=tv;slot<materialCount;++slot) {
            if ((ui.buildRow(slot)>=0)!=(ui.available(slot) && vehicle(slot)))
                throw std::runtime_error("Wrong Vehicles assortment");
            if (!ui.available(slot)) continue;
            boats+=canoe(slot);
            cars+=automobile(slot);
        }
        if (!boats || !cars || ui.items()!=boats+cars || ui.scroll)
            throw std::runtime_error("Missing boats or cars on Vehicles tab");
        pointer(win.w/2,win.h/2);
        capture("vehicles");
        mouseClick(itemAt(0));
        if (!ui.tool || !vehicle(ui.material) || !ui.catalog())
            throw std::runtime_error("Vehicle did not attach to the build bar");
        mouseClick(FoliageTab);
        if (ui.items()!=54 || ui.overflow()!=5 || ui.buildRow(0)>=0)
            throw std::runtime_error("Wrong foliage assortment");
        pointer(win.w/2,win.h/2);
        capture("foliage");
        mouseClick(itemAt(0));
        if (!ui.tool || !foliage(ui.material) || !ui.catalog())
            throw std::runtime_error("Foliage did not attach to the build bar");
        pointer(win.w/2,win.h/2);
        ui.scroll=ui.overflow();
        capture("foliage-last");
        mouseClick(BuildingTab);
        keyDown('P');
        mouseClick(Item + 3);
        if (!ui.catalog() || !ui.buildMode() || ui.firstPerson || canPoint())
            throw std::runtime_error("Backpack closed on selection");
        keyDown('R');
        capture("wood");
        if (ui.wood != 1)
            throw std::runtime_error("Wood selection");
        if (ui.showPalette()) throw std::runtime_error("Wood palette outside Paint");
        mouseClick(VariantSwatch + 5);
        if (ui.wood != 5)
            throw std::runtime_error("Wood stain");
        keyDown('2');
        if (ui.tool || !ui.attached) throw std::runtime_error("Lost item on tool switch");
        if (GET_X_LPARAM(locate(AttachedItem)) >= GET_X_LPARAM(locate(Control)))
            throw std::runtime_error("Placement slot should come first");
        for (int i=0; i<UiState::toolCount; ++i) {
            keyDown('2'+i);
            if (ui.mode!=i || ui.tool) throw std::runtime_error("Build key order");
        }
        keyDown('1');
        if (!ui.tool || ui.material != 2) throw std::runtime_error("Item shortcut");
        keyDown('E');
        if (ui.menu() || !ui.buildMode()) throw std::runtime_error("E hid build controls");
        keyDown(VK_F1);
        if (!ui.help || canPoint()) throw std::runtime_error("Missing build help or click through");
        capture("build-help");
        keyDown(VK_ESCAPE);
        if (ui.help || !ui.buildMode() || !ui.tool || ui.material != 2)
            throw std::runtime_error("Build help changed the selected item");
        keyDown('E');
        mouseClick(BuildingTab);
        if (!ui.catalog() || canPoint()) throw std::runtime_error("Inventory input leaked");
        mouseClick(Item + 1);
        mouseClick(VariantSwatch+3);
        if (ui.finishes[0]!=3 || ui.variantIndex()!=3) throw std::runtime_error("Pick finish before placing");
        dispatch(WM_MOUSEMOVE,0,locate(Item+1));
        frame();
        Sleep(100);
        capture("workshop");
        mouseClick(PanelBody);
        if (ui.variantCount() || ui.finishes[0]!=3)
            throw std::runtime_error("Dismiss color card without losing selection");
        dispatch(WM_KILLFOCUS,0,0);
        dispatch(WM_SETFOCUS,0,0);
        if (!ui.buildMode() || !ui.catalog() || ui.category != BuildingTab || !ui.tool)
            throw std::runtime_error("Lost backpack or build selection on focus change");
        keyDown('P');
        if (!ui.gear() || !ui.buildMode())
            throw std::runtime_error("Player window hid build tools");
        capture("player");
        keyDown('P');
        mouseClick(ClosePanel);
        keyDown(VK_ESCAPE);
        if (!ui.toolsOpen || ui.page != Page::Paused) throw std::runtime_error("Build lost during pause");
        capture("paused");
        mouseClick(MenuClose);
        if (!ui.buildMode()) throw std::runtime_error("Build lost after menu");
        keyDown(VK_TAB);
        mouseClick(BackpackButton);
        mouseDrag(Item+1,ActionSlot+3);
        mouseDrag(ActionSlot+3,ActionSlot+9);
        mouseClick(ClosePanel);
        ui.shortcuts[9]=0;
        loadProfile();
        if (ui.shortcuts[9]!=1 || ui.shortcuts[3]) throw std::runtime_error("Shortcut layout");
        keyDown('1');
        if (!ui.flash) throw std::runtime_error("Flashlight action key");
        mouseClick(ActionSlot);
        if (ui.flash) throw std::runtime_error("Flashlight action click");
        capture("actions");
        keyDown('0');
        if (!ui.tool || !ui.buildMode() || ui.material!=0) throw std::runtime_error("Tenth action");
        keyDown(VK_TAB);
        dispatch(WM_RBUTTONDOWN,0,locate(ActionSlot+9));
        if (ui.shortcuts[9]) throw std::runtime_error("Clear action");
        for (int y=win.h-4; y>=win.h*3/4; y-=8)
            for (int x=4; x<win.w; x+=8)
                if (hitButton(win.w,win.h,x,y,ui)==MenuButton)
                    throw std::runtime_error("Desktop settings hotbar target");
        keyDown(VK_ESCAPE);
        if (ui.page != Page::Paused || ui.toolsOpen) throw std::runtime_error("Desktop pause menu");
        keyDown(VK_ESCAPE);
        report << "PASS: persistent bars, backpack, Player, shortcuts, gear and Escape" << std::endl;
        loadProfile();
        if (ui.aa != 2 || ui.hands[0] != 1 || ui.buildMode() || ui.tool)
            throw std::runtime_error("Profile or exit failed");
        keyDown(VK_TAB);
        if (!ui.buildMode() || ui.category != BuildingTab)
            throw std::runtime_error("Build shortcut");
        keyDown('M');
        keyDown('M');
        if (!ui.buildMode()) throw std::runtime_error("Map hid build tools");
        keyDown(VK_TAB);
        keyDown('M');
        // The system map starts at globe scale. Zoom in to request detail.
        if (ui.mapZoom<=1.75) dispatch(WM_MOUSEWHEEL,MAKEWPARAM(0,3*WHEEL_DELTA),0);
        waitFor([&]() {
            frame();
            return !renderer->ui.atlas.pixels.empty() && !renderer->ui.detail.pixels.empty();
        });
        capture("map");
        double oldX = ui.mapX, oldZoom = ui.mapZoom;
        button(MapView);
        pointer(ui.mx + 80, ui.my);
        drop();
        dispatch(WM_MOUSEWHEEL, MAKEWPARAM(0,WHEEL_DELTA), 0);
        if (ui.mapX == oldX || ui.mapZoom <= oldZoom)
            throw std::runtime_error("Pan or zoom failed");
        waitFor([&]() {
            frame();
            return !renderer->ui.pendingDetail.valid();
        });
        capture("map-pan");
        ui.mapZoom = 1;
        ui.mapX = ui.mapY = .5;
        capture("map-day-night");
        mouseClick(Radar);
        if (!ui.radar || ui.targetMap || ui.panning) throw std::runtime_error("Weather toggle");
        int preset=planet.weather;
        planet.weather=0;
        capture("map-radar");
        planet.weather=preset;
        mouseClick(Radar);
        keyDown('M');
        ui.aa = 0;
        frame();
        ui.aa = 1;
        network();
        simulate(.02);
        report << "PASS: inventory click and drag, hand swap, clothing, accessory, incompatible slots, "
                  "keys, map, pan, zoom, AA modes"
               << std::endl;
        auto dragStart = MAKELPARAM(win.w/2,win.h/2);
        auto dragEnd = MAKELPARAM(win.w/2+48,win.h/2);
        double heading = facing();
        dispatch(WM_LBUTTONDOWN,0,dragStart);
        dispatch(WM_MOUSEMOVE,0,dragEnd);
        dispatch(WM_LBUTTONUP,0,dragEnd);
        if (fabs(remainder(heading-facing(),6.28318530718))>.001 || fabs(orbit)<.1)
            throw std::runtime_error("Left drag changed character facing");
        dispatch(WM_RBUTTONDOWN,0,dragEnd);
        dispatch(WM_MOUSEMOVE,0,dragStart);
        dispatch(WM_RBUTTONUP,0,dragStart);
        if (orbit || fabs(facing()-view.yaw)>.001)
            throw std::runtime_error("Right drag failed to steer");
        keyDown(VK_ESCAPE);
        button(OpenSettings);
        capture("tags-setting");
        button(ToggleTags);
        keyDown(VK_RETURN);
        keyDown(VK_ESCAPE);
        capture("without-tags");
        if (ui.showTags || ui.page != Page::Play)
            throw std::runtime_error("Failed to hide tags");
        // Exercise the real keyboard path without opening a recording device.
        const auto mic = audioDevices[0];
        audioDevices[0] = "Skybox missing test microphone";
        const auto beforeMic = ui.chat.size();
        keys[VK_CONTROL] = true;
        keyDown('V');
        keys[VK_CONTROL] = false;
        keyDown(VK_RETURN);
        keyDown('V');
        keyDown(VK_ESCAPE);
        if (ui.chat.size()!=beforeMic || ui.micLive || !ui.audioIssue.empty())
            throw std::runtime_error("Paste or chat typing activated the microphone");
        keyDown('V');
        if (ui.audioIssue.empty() || ui.micLive || sound.capturing())
            throw std::runtime_error("V did not select the microphone");
        audioDevices[0] = mic;
        ui.micLive = true;
        dispatch(WM_KEYDOWN,'V',1 << 30);
        if (!ui.micLive) throw std::runtime_error("Key repeat changed the microphone");
        keyDown('V');
        if (ui.micLive || ui.chat.back().body!=L"Microphone muted.")
            throw std::runtime_error("V did not mute the microphone");
        for (int attempt=0; attempt<2; ++attempt) {
            keyDown(VK_RETURN);
            for (char c : std::string("/showplayers")) character(c);
            keyDown(VK_RETURN);
            network();
            simulate(.01);
            if (ui.showTags || view.visitors.size()!=2 ||
                ui.chat.back().body.find(L"2 nearby players")==std::wstring::npos)
                throw std::runtime_error("Show players command or nearby count failed");
        }
        ui.showTags = true;
        ui.message.clear();
        view.pitch = -.125;
        view.yaw = 0;
        report << "PASS: V controls the mic, chat and paste are safe, avatars remain visible, /showplayers" << std::endl;
        Vec origin = view.body.foot;
        std::vector<double> renderTimes;
        keys['W'] = true;
        pointer(win.w/2, win.h/2);
        if (!zoomSteps) dispatch(WM_MOUSEWHEEL,MAKEWPARAM(0,-4*WHEEL_DELTA),0);
        bool walked = false;
        double start = now(), previous = start;
        while (now() - start < 5.5) {
            keys[VK_SHIFT] = now() - start > .8;
            double t = now();
            network();
            simulate(std::min(.1, t - previous));
            previous = t;
            view.yaw = sin((t - start) * 1.4) * .6;
            double before = now();
            frame();
            renderTimes.push_back((now() - before) * 1000.);
            if (!walked && walking>.9 && std::abs(std::sin(stride))>.88 && zoom>2) {
                capture("walking");
                walked = true;
            }
            Sleep(2);
        }
        clearInput();
        waitFor([&]() { return pending.empty(); });
        if (!walked) throw std::runtime_error("Walking animation");
        dispatch(WM_MOUSEWHEEL,MAKEWPARAM(0,20*WHEEL_DELTA),0);
        updateCamera(1);
        double distance = (origin - view.body.foot).length();
        std::sort(renderTimes.begin(), renderTimes.end());
        report << "Moved " << distance << " m. " << renderTimes.size()
               << " frames. Median / p95 / worst ms: " << renderTimes[renderTimes.size() / 2] << " / "
               << renderTimes[renderTimes.size() * 95 / 100] << " / " << renderTimes.back() << '\n'
               << std::flush;
        if (!(distance > 4))
            throw std::runtime_error("Probe: movement failed");
        capture("walk");
        keyDown('E');
        if (!ui.firstPerson || !ui.catalog()) throw std::runtime_error("First-person inventory");
        mouseClick(Item + 1);
        if (!ui.catalog() || ui.firstPerson || !ui.buildMode()) throw std::runtime_error("Third-person build");
        auto aimAhead = [&]() {
            auto h = aim(view.body,view.yaw,view.pitch,planet,blocks,cell,7.);
            return pointAt(h.valid ? h.point : view.body.eye()+view.body.axes.forward(view.yaw,view.pitch)*3);
        };
        pointer(win.w/2,win.h/2);
        view.pitch = 1.1;
        simulate(.4);
        if (view.fade != 0.)
            throw std::runtime_error("Preview visible without a target");
        // Later steps use the same block for short-range interactions.
        // On downhill sites the editor can reach far beyond that radius.
        auto withinArm = [&]() {
            return view.hit.canPlace && (view.hit.preview.center-view.body.eye()).length()<reach-.9;
        };
        for (int i = 0; i < 12 && !withinArm(); i++) {
            view.yaw = .5236 * i;
            view.pitch = -.7;
            aimAhead();
            simulate(.19);
        }
        if (!withinArm() || view.fade < .9)
            throw std::runtime_error("No building site");
        if (!cameraBuild || !buildOffset())
            throw std::runtime_error("Build camera not negotiated");
        if (view.hit.preview.paint!=3) throw std::runtime_error("Missing inventory paint on preview");
        if (cross(view.hit.preview.center - view.hit.point, view.hit.normal).length() > .0001)
            throw std::runtime_error("Building preview shifted away from cursor");
        capture("placing");
        keyDown('0');
        simulate(.19);
        if (!ui.gridSnap || !ui.tool || view.hit.gridStep!=cell || !view.hit.canPlace)
            throw std::runtime_error("Missing snapped preview");
        capture("placing-grid");
        mouseClick(GridToggle);
        aimAhead();
        simulate(.19);
        if (ui.gridSnap || view.hit.gridStep!=0. || !ui.tool) throw std::runtime_error("Grid did not disengage");
        const int beforeZoom=zoomSteps;
        const auto beforePlacementTurn=view.hit.preview.axes.x;
        dispatch(WM_KEYDOWN,VK_SHIFT,0);
        for (int i=0;i<2;i++) dispatch(WM_MOUSEWHEEL,MAKEWPARAM(MK_SHIFT,60),0);
        dispatch(WM_KEYUP,VK_SHIFT,0);
        simulate(.03);
        if (!bearing || zoomSteps!=beforeZoom || (view.hit.preview.axes.x-beforePlacementTurn).length()<.1 ||
            view.hit.preview.paint!=3 || !view.hit.canPlace)
            throw std::runtime_error("Shift + wheel placement turn");
        report<<"PASS: two half-detents set one compass turn without zooming"<<std::endl;
        // Place the preview with a tracked controller in first person.
        // The earlier wheel input and yaw must survive the mode switch.
        {
            const double z=zoom, oldOrbit=orbit, oldYaw=view.yaw, oldPitch=view.pitch;
            const auto offset=view.cameraOffset;
            const bool bag=ui.backpackOpen;
            ui.backpackOpen=false;
            const Vec direction=view.body.axes.local(unit(view.hit.point-view.body.eye()));
            const Vec f=Frame{}.forward(0.,asin(direction.y));
            const Vec hand{.21,-.32,-.36};
            const Vec target=f*(view.hit.point-view.body.eye()).length();
            snapYaw=atan2(direction.x,-direction.z);
            stereo={};
            ui.space={};
            presenting=ui.vrActive=vrArmed=true;
            // Select directly from the VR bag. Keep it open while placing.
            const auto expected=view.hit;
            ui.tool=false;
            ui.backpackOpen=true;
            ui.variantItem=0;
            // Settle the first-person view before spawning the world-space bag.
            vr={}; vr.focused=true;
            trackHead(.016);
            ui.space.target=Pane::Bag;
            const auto tile=locate(Item+1);
            for (double value : {0.,.4,.8,.92,.05}) {
                ui.vrPointer=false;
                const Vec tilePoint=ui.space[Pane::Bag].point(GET_X_LPARAM(tile)+10,GET_Y_LPARAM(tile)+18);
                vr={};
                vr.focused=true;
                vr.throttle=value;
                vr.aim={hand,unit(vrAxes().local(tilePoint-camera().eye())-hand),true};
                trackHead(.016);
                if (value==.8 && ui.drag!=1)
                    throw std::runtime_error("VR selection press: "+std::to_string(ui.hover)+" on pane "+std::to_string(int(ui.space.target)));
            }
            if (!ui.tool || !ui.catalog()) throw std::runtime_error("Controller block selection");
            ui.vrPointer=false;
            for (double trigger : {0.,.2,.5,.8,.95,.3,0.}) {
                vr={};
                vr.focused=true;
                vr.throttle=trigger;
                vr.aim={hand,unit(target-hand),true};
                trackHead(.016);
                if (!canPoint() || ui.space.target!=Pane::None) throw std::runtime_error("VR placement ray");
                if (trigger==.5) {
                    simulate(.18);
                    if (!view.hit.canPlace || (view.hit.preview.center-expected.preview.center).length()>.001)
                        throw std::runtime_error("VR hand ray changed preview");
                }
            }
            releaseVR();
            presenting=ui.vrActive=false;
            ui.space={};
            ui.backpackOpen=bag;
            zoomSteps=beforeZoom; zoom=z; orbit=oldOrbit;
            view.cameraOffset=offset;
            view.yaw=oldYaw; view.pitch=oldPitch;
            syncCursor();
        }
        waitFor([&]() { return blocks.size() == existing + 1; });
        if ((blocks.back().center - view.hit.preview.center).length() > .001)
            throw std::runtime_error("Server disagreed with VR controller placement");
        report<<"PASS: controller-only block selection and gradual trigger placed one replicated block"<<std::endl;
        if (blocks.back().paint!=3) throw std::runtime_error("Server lost placement paint");
        Vec aimLine = view.body.axes.local(unit(blocks.back().center - view.body.eye()));
        view.yaw = atan2(aimLine.x, -aimLine.z);
        view.pitch = asin(aimLine.y);
        pointAt(blocks.back().center);
        simulate(.03);
        capture("placed");
#include "vr-build-probe.inl"
        LPARAM click = pointAt(blocks.back().center);
        keyDown('E');
        keyDown(VK_TAB);
        for (int i = '1'; i <= '5'; ++i)
            keyDown(i);
        keyDown('R');
        dispatch(WM_LBUTTONDOWN, 0, click);
        dispatch(WM_LBUTTONUP, 0, click);
        dispatch(WM_RBUTTONDOWN, 0, click);
        dispatch(WM_RBUTTONUP, 0, click);
        dispatch(WM_MOUSEWHEEL, MAKEWPARAM(0, 120), click);
        beginEdit();
        action(0);
        action(1);
        simulate(.1);
        capture("exploring");
        if (ui.page != Page::Play || ui.tool || ui.edit.source.id || renderer->editing.id || view.fade ||
            view.hit.target)
            throw std::runtime_error("Interaction outside build mode");
        report << "PASS: free-position block preview agrees with cursor and server" << std::endl;
        keyDown(VK_TAB);
        click = pointAt(blocks.back().center);
        keyDown('2');
        updateHandCursor();
        const auto selectCursor=renderer->ui.actionCursor(CursorGlyph::Edit);
        const auto trashCursor=renderer->ui.actionCursor(CursorGlyph::Trash);
        if (!selectCursor || !trashCursor || trashCursor==selectCursor || handHover!=selectCursor)
            throw std::runtime_error("Build hover lost the editable object");
        auto cursorShot=[&](const char* file) {
            frame();
            renderer->ui.screenshot(win.w,win.h,folder/file,handHover,ui.mx,ui.my);
        };
        cursorShot("build-hover.png");
        auto savedYaw=view.yaw;
        dispatch(WM_RBUTTONDOWN,0,click);
        updateHandCursor();
        if (handHover!=trashCursor || pressedBuild.object!=blocks.back().id)
            throw std::runtime_error("Right hold missed the target");
        cursorShot("build-trash.png");
        dispatch(WM_MOUSEMOVE,MK_RBUTTON,MAKELPARAM(ui.mx+12,ui.my));
        updateHandCursor();
        if (handHover || pressedBuild) throw std::runtime_error("Right drag kept trash cursor");
        dispatch(WM_RBUTTONUP,0,click);
        view.yaw=savedYaw;
        click=pointAt(blocks.back().center);
        dispatch(WM_RBUTTONDOWN,0,click);
        dispatch(WM_CAPTURECHANGED,0,0);
        dispatch(WM_RBUTTONUP,0,click);
        updateHandCursor();
        if (handHover!=selectCursor || pressedBuild) throw std::runtime_error("Capture cancellation lost hover");
        report << "PASS: build hover, trash on hold, drag and capture cancellation" << std::endl;
        dispatch(WM_LBUTTONDOWN, 0, click);
        button(Control + EditTool::paintMode);
        button(Swatch + 2);
        auto dragAt = MAKELPARAM(win.w*3/4,win.h/3);
        dispatch(WM_RBUTTONDOWN, 0, dragAt);
        dispatch(WM_MOUSEMOVE, 0, MAKELPARAM(win.w*3/4+30,win.h/3));
        if (ui.firstPerson || fabs(view.yaw - atan2(aimLine.x, -aimLine.z)) < .05)
            throw std::runtime_error("Looking while editing");
        dispatch(WM_RBUTTONUP, 0, dragAt);
        Sleep(190);
        frame();
        if (!renderer->editing.id)
            throw std::runtime_error("No paint preview");
        keyDown('E');
        waitFor([&]() { return blocks.back().paint == 2; });
        frame();
        if (!ui.buildMode() || !ui.catalog() || ui.edit.source.id || renderer->editing.id)
            throw std::runtime_error("Edit lingered");
        keyDown(VK_TAB);
        keyDown('E');
        keyDown('P');
        dispatch(WM_LBUTTONDOWN, 0, click);
        dispatch(WM_LBUTTONUP, 0, click);
        dispatch(WM_RBUTTONDOWN, 0, click);
        dispatch(WM_RBUTTONUP, 0, click);
        if (!ui.gear() || renderer->editing.id)
            throw std::runtime_error("Player window selected a block");
        keyDown('P');
        keyDown(VK_TAB);
        click = pointAt(blocks.back().center);
        dispatch(WM_LBUTTONDOWN, 0, click);
        if (ui.page != Page::Edit)
            throw std::runtime_error("Could not select block");
        auto handleDrag = [&](Vec from, Vec to, int expected) {
            auto& e = ui.edit;
            Vec begin = (e.center + from) * e.scale, end = (e.center + to) * e.scale;
            ui.mx = int(begin.x);
            ui.my = int(begin.y);
            int hit = hitButton(win.w, win.h, ui.mx, ui.my, ui);
            if (hit != Axis + expected)
                throw std::runtime_error("Wrong handle: " + std::to_string(hit));
            dispatch(WM_LBUTTONDOWN, 0, MAKELPARAM(ui.mx,ui.my));
            dispatch(WM_MOUSEMOVE, 0, MAKELPARAM(int(end.x),int(end.y)));
            dispatch(WM_LBUTTONUP, 0, MAKELPARAM(int(end.x),int(end.y)));
        };
        capture("editor");
        keyDown('5');
        dispatch(WM_KEYDOWN,VK_SHIFT,0);
        if (!ui.edit.shiftDown) throw std::runtime_error("Shift stretch");
        capture("stretch-all");
        dispatch(WM_KEYUP,VK_SHIFT,0);
        for (int axis : {2,0,1}) {
            auto dir=ui.edit.stretchDirections[axis];
            handleDrag(dir*124.,dir*(axis==2?58.:151.),EditTool::firstStretch+axis);
        }
        auto undoGesture=[&]() {
            dispatch(WM_KEYDOWN,VK_CONTROL,0);
            dispatch(WM_KEYDOWN,'Z',0);
            dispatch(WM_KEYUP,'Z',0);
            dispatch(WM_KEYUP,VK_CONTROL,0);
        };
        auto dragged=ui.edit.preview.stretch;
        undoGesture();
        if (ui.edit.preview.stretch.y!=1. || ui.edit.preview.stretch.x!=dragged.x ||
            ui.edit.preview.stretch.z!=dragged.z) throw std::runtime_error("Undo single stretch face");
        handleDrag(ui.edit.stretchDirections[1]*124.,ui.edit.stretchDirections[1]*151.,EditTool::firstStretch+1);
        if (!ui.edit.valid || dragged.z>=.96 || dragged.x<=1.01 || dragged.y<=1.01)
            throw std::runtime_error("Invalid wall preview");
        auto typeDimension = [&](int axis, std::string value) {
            mouseClick(SizeField+axis);
            for (char ch : value) {
                auto code = ch == '.' ? VK_OEM_PERIOD : int(ch);
                dispatch(WM_KEYDOWN, code, 0);
                dispatch(WM_CHAR, ch, 0);
                dispatch(WM_KEYUP, code, 0);
            }
            keyDown(VK_RETURN);
            if (ui.page != Page::Edit || !ui.edit.valid ||
                (ui.edit.uniform() ? ui.edit.percent() : ui.edit.centimetres(axis)) != value)
                throw std::runtime_error("Dimension field rejected " + value);
        };
        Vec base = ui.edit.preview.center - ui.edit.preview.axes.y * ui.edit.preview.halfExtents().y;
        typeDimension(1, "1956.25");
        if ((ui.edit.preview.center - ui.edit.preview.axes.y * ui.edit.preview.halfExtents().y - base)
                .length() > .00001 || !ui.edit.visible)
            throw std::runtime_error("Resizing a tall wall moved the foot or lost its handles");
        typeDimension(1, "126.25");
        typeDimension(2, "12.5");
        auto shape=ui.edit.preview.stretch;
        report << "PASS: continuous stretch, typed dimensions and anchored 19.5625 m wall" << std::endl;
        capture("stretch");
        Sleep(150);
        keyDown('4');
        waitFor([&]() { return ui.page==Page::Edit && (blocks.back().stretch-shape).length()<.0001; });
        if (ui.page != Page::Edit || ui.mode != 2 ||
            ui.edit.hit(ui.edit.center.x, ui.edit.center.y, ui.mode) >= 0)
            throw std::runtime_error("Rotate tool did not isolate rotation rings");
        capture("rotation");
        keyDown('2');
        auto turnRing = [&](int i, double radians) {
            auto ring = ui.edit.rings[i];
            for (int k = 0; k < 36; ++k) {
                double angle = k * .174532925;
                auto start = ring.at(angle);
                if (ui.edit.rings[1-i].distance(start) < 12.) continue;
                handleDrag(start, ring.at(angle + ring.sign * radians), i ? 5 : 3);
                return;
            }
            throw std::runtime_error("Rotation rings overlap");
        };
        turnRing(0, .64);
        turnRing(1, .39);
        handleDrag(ui.edit.directions[0] * 113, ui.edit.directions[0] * 159, 0);
        if (!ui.edit.valid || ui.edit.rotation < .5 || ui.edit.tilt < .3 || ui.edit.offset.x < .06)
            throw std::runtime_error("Invalid editing preview");
        undoGesture();
        if (fabs(ui.edit.offset.x)>.001 || ui.edit.tilt<.3) throw std::runtime_error("Undo move");
        undoGesture();
        if (fabs(ui.edit.tilt)>.001 || ui.edit.rotation<.5) throw std::runtime_error("Undo tilt");
        turnRing(1,.39);
        handleDrag(ui.edit.directions[0] * 113, ui.edit.directions[0] * 159, 0);
        report << "PASS: Ctrl+Z reverses individual preview gestures" << std::endl;
        capture("editor-drag");
        auto changed = ui.edit.preview;
        Sleep(190);
        auto bar = locate(Control);
        pointer(GET_X_LPARAM(bar),GET_Y_LPARAM(bar));
        dispatch(WM_MOUSEWHEEL, MAKEWPARAM(0, 120), 0);
        if (renderer->editing.id!=changed.id || (renderer->editing.center-changed.center).length()>.00001)
            throw std::runtime_error("Tool switch lost pending edit");
        waitFor([&]() {
            return ui.page == Page::Edit && (blocks.back().axes.x - changed.axes.x).length() < .00001 &&
                   (blocks.back().axes.y - changed.axes.y).length() < .00001;
        });
        if (ui.mode != EditTool::paintMode || ui.firstPerson)
            throw std::runtime_error("Wheel save");
        keyDown('5');
        if (ui.mode!=EditTool::stretchMode) throw std::runtime_error("Stretch shortcut");
        keyDown('6');
        if (ui.mode!=EditTool::paintMode) throw std::runtime_error("Paint shortcut");
        mouseClick(Swatch + 6);
        capture("paint");
        Sleep(190);
        keyDown(VK_ESCAPE);
        waitFor([&]() { return blocks.back().paint == 6; });
        if (ui.page != Page::Build || (blocks.back().center - changed.center).length() > .00001)
            throw std::runtime_error("Server disagreed with edit");
        report << "PASS: mouse-look, two rotation rings, axis drag, paint, E, wheel and Escape autosave"
               << std::endl;
        pointAt(blocks.back().center);
        button(Item + 1);
        simulate(.3);
        Sleep(190);
        action(2);
        waitFor([&]() { return blocks.back().finish == 1; });
        Sleep(190);
        action(1);
        waitFor([&]() { return blocks.size() == existing; });
        Sleep(190);
        dispatch(WM_KEYDOWN,VK_CONTROL,0);
        dispatch(WM_KEYDOWN,'Z',0);
        dispatch(WM_KEYUP,'Z',0);
        dispatch(WM_KEYUP,VK_CONTROL,0);
        waitFor([&]() { return blocks.size()==existing+1 && blocks.back().id==changed.id; });
        if ((blocks.back().center-changed.center).length()>.00001)
            throw std::runtime_error("Ctrl + Z changed the pose");
        report<<"PASS: Ctrl + Z recovered the edited object"<<std::endl;
        Sleep(190);
        action(1);
        waitFor([&]() { return blocks.size()==existing; });
        view.pitch = .96;
        simulate(.08);
        if (view.fade <= 0 || view.fade >= 1)
            throw std::runtime_error("Preview fade interrupted");
        simulate(.25);
        if (view.fade != 0)
            throw std::runtime_error("Preview did not fade");
        button(Item + 4);
        view.pitch = -.56;
        pointer(win.w*57/100, win.h*3/5);
        simulate(.25);
        if (!view.hit.canPlace || !view.hit.preview.prop())
            throw std::runtime_error("No site for lamp");
        auto lamp = view.hit.preview;
        marker.preview = lamp;
        marker.preview.center = view.hit.point;
        marker.project(win.w, win.h, camera(), view.yaw, view.pitch);
        if ((marker.center * marker.scale - Vec{double(ui.mx), double(ui.my), 0}).length() > .05)
            throw std::runtime_error("Pointer ray misses projection");
        capture("lamp-preview");
        Sleep(190);
        dispatch(WM_LBUTTONDOWN, 0, MAKELPARAM(ui.mx, ui.my));
        waitFor([&]() { return blocks.size() == existing + 1; });
        if ((blocks.back().center - lamp.center).length() > .001)
            throw std::runtime_error("Off-center prop placement");
        keyDown('2');
        marker.preview = blocks.back();
        marker.project(win.w, win.h, camera(), view.yaw, view.pitch);
        LPARAM lampPixel =
            MAKELPARAM(int(marker.center.x * marker.scale), int(marker.center.y * marker.scale));
        dispatch(WM_LBUTTONDOWN, 0, lampPixel);
        if (ui.page != Page::Edit || ui.edit.source.id != blocks.back().id)
            throw std::runtime_error("Off-center selection");
        dispatch(WM_LBUTTONUP, 0, lampPixel);
        keyDown('5');
        if (!ui.edit.uniform() || ui.edit.sizeHandles()!=1)
            throw std::runtime_error("Lamp needs one scale handle");
        auto diagonal = ui.edit.stretchDirections[0];
        handleDrag(diagonal*124., diagonal*95., EditTool::firstStretch);
        if (!ui.edit.valid || ui.edit.preview.size >= lamp.size || ui.edit.preview.stretched())
            throw std::runtime_error("Uniform drag distorted the lamp");
        typeDimension(0, "112.5");
        const auto scaled = ui.edit.preview;
        const Vec lampFoot = lamp.center - lamp.axes.y * lamp.halfExtents().y;
        if ((scaled.center-scaled.axes.y*scaled.halfExtents().y-lampFoot).length() > .00001)
            throw std::runtime_error("Scaling moved the lamp base");
        capture("scale");
        Sleep(150);
        keyDown(VK_ESCAPE);
        waitFor([&]() { return fabs(blocks.back().size-1.125)<.00001; });
        if (blocks.back().stretched() || (blocks.back().center-scaled.center).length() > .00001)
            throw std::runtime_error("Server disagreed with uniform scaling");
        report << "PASS: uniform lamp drag, typed percentage, anchored base and server save" << std::endl;
        keyDown('2');
        Sleep(190);
        dispatch(WM_RBUTTONDOWN, 0, lampPixel);
        dispatch(WM_RBUTTONUP, 0, lampPixel);
        waitFor([&]() { return blocks.size() == existing; });
        report << "PASS: off-center lamp placement, selection and removal" << std::endl;
        ui.scroll = ui.overflow();
        if (fs::exists(home() / "test-live")) {
            std::ofstream(home() / "ready-for-pack") << "ready";
            int vase = -1;
            waitFor([&] {
                for (int i=tv;i<materialCount;++i)
                    if (assets[i].ready && assets[i].name=="Celadon Vase") { vase=i; return true; }
                return false;
            });
            keyDown('E');
            mouseClick(DecorationsTab);
            ui.scroll=std::min(ui.overflow(),ui.buildRow(vase)/UiState::columns);
            mouseClick(Item + vase + 1);
            pointAt(lamp.center - lamp.axes.y * .43);
            simulate(.03);
            if (!view.hit.canPlace || view.hit.preview.finish != 2*vase || !view.hit.preview.prop())
                throw std::runtime_error("Missing downloaded prop");
            Sleep(190);
            action(0);
            waitFor([&] { return blocks.size() == existing + 1; });
            keyDown('2');
            pointAt(blocks.back().center);
            capture("live-vase");
            if (motionCapable) {
                if (!grabbable[vase] || grabbable[0]) throw std::runtime_error("Prop capability");
                const Block original=blocks.back();
                const auto savedView=view;
                auto savedUI=std::make_unique<UiState>(ui);
                const int savedZoomSteps=zoomSteps;
                const auto savedDistance=zoom,savedOrbit=orbit,savedSnap=snapYaw;
                const auto savedStereo=stereo;
                const auto savedRig=rig;
                ui.page=Page::Play;
                ui.toolsOpen=ui.backpackOpen=ui.playerOpen=false;
                presenting=vrArmed=ui.vrActive=true;
                vrGrip=secondaryGrip=false;
                stereo={};
                stereo.focused=true;
                snapYaw=0.;
                zoomSteps=0;
                zoom=orbit=0.;
                ui.space={};
                ui.space.hidden=true;
                const Vec lift=view.body.axes.y*.22;
                // Move the simulated head along its line of sight to the
                // test prop, without changing the server's actual pick ray.
                view.body.foot=original.center-unit(original.center-view.body.eye())*.64-view.body.axes.y*1.68;
                auto reachVase=[&](bool held, Vec center) {
                    auto& h=stereo.hands[0];
                    h.valid=true;
                    h.wrist=view.body.axes.local(center-view.body.eye())+h.axes.y*.075;
                    vr={};
                    vr.focused=true;
                    vr.grip=held;
                    trackHead(.016);
                };
                reachVase(true,original.center);
                if (carried.id!=original.id) throw std::runtime_error("Grab on touch");
                reachVase(true,original.center+lift);
                if ((renderer->editing.center-original.center-lift).length()>.001)
                    throw std::runtime_error("Hand transport");
                Sleep(200);
                reachVase(false,original.center+lift);
                if (carried.id || awaitingEdit!=original.id) throw std::runtime_error("Drop on release");
                view=savedView;
                ui=*savedUI;
                stereo=savedStereo;
                rig=savedRig;
                presenting=false;
                zoomSteps=savedZoomSteps;
                zoom=savedDistance;
                orbit=savedOrbit;
                snapYaw=savedSnap;
                releaseVR();
                waitFor([&]{return !awaitingEdit;});
                if ((blocks.back().center-original.center-lift).length()>.001)
                    throw std::runtime_error("Grab replication");
                undoBuild();
                waitFor([&]{return (blocks.back().center-original.center).length()<.001;});
                pointAt(blocks.back().center);
                report<<"PASS: opt-in Play grip moved a vase, release replicated, undo restored it"<<std::endl;
            }
            Sleep(190);
            action(1);
            waitFor([&] { return blocks.size() == existing; });
            report << "PASS: live OBJ added to inventory, placed, rendered and removed" << std::endl;
        }
        if (!ui.menu()) keyDown('E');
        mouseClick(DecorationsTab);
        ui.scroll=0;
        mouseClick(Item + litTable + 1);
        // The probe invokes action() directly, bypassing the outside click
        // that normally dismisses the color card over the neighboring TV.
        mouseClick(PanelBody);
        pointAt(lamp.center - lamp.axes.y * .43);
        simulate(.03);
        // A downhill meadow can put the lamp site beyond the shorter
        // Play interaction range. Find a reachable tabletop for the TV.
        for(int i=0;i<8;++i) {
            const auto& table=view.hit.preview;
            Vec screen=table.center+table.axes.y*(table.halfExtents().y+assets[tv].half.y);
            if(view.hit.canPlace && (screen-view.body.eye()).length()<actionReach-.15) break;
            pointer(ui.mx,ui.my+win.h/40);
            simulate(.03);
        }
        if (!view.hit.canPlace || view.hit.preview.finish != litTable * 2)
            throw std::runtime_error("No site for table");
        Sleep(190);
        action(0);
        waitFor([&] { return blocks.size() == existing + 1; });
        Block placedTable = blocks.back();
        Vec top = placedTable.center + placedTable.axes.y * placedTable.halfExtents().y;
        mouseClick(Item + tv + 1);
        pointAt(top);
        simulate(.03);
        if (!view.hit.canPlace || view.hit.target != placedTable.id || view.hit.preview.finish != tv * 2)
            throw std::runtime_error("Cannot put TV on table");
        Sleep(190);
        action(0);
        waitFor([&] { return blocks.size() == existing + 2; });
        Block set = blocks.back();
        if (fabs(dot(set.center - top, placedTable.axes.y) - set.halfExtents().y) > .0001)
            throw std::runtime_error("TV not flush with tabletop");
        keyDown('2');
        pointAt(set.center);
        dispatch(WM_LBUTTONDOWN, 0, MAKELPARAM(ui.mx, ui.my));
        if (ui.page != Page::Edit || ui.edit.source.id != set.id)
            throw std::runtime_error("Cannot select TV");
        keyDown('R');
        capture("tv-glow");
        Sleep(190);
        keyDown(VK_ESCAPE);
        waitFor([&] { return blocks.back().finish == tv * 2 + 1; });
        if (ui.menu()) keyDown('E');
        keyDown(VK_TAB);
        for (int power : {1, 0}) {
            Sleep(150);
            auto pos = pointAt(set.center);
            updateHandCursor();
            if (!handHover || objectAtPointer()!=set.id)
                throw std::runtime_error("TV did not show a hand at " + std::to_string((set.center-view.body.eye()).length()) + " m");
            dispatch(WM_LBUTTONDOWN, 0, pos);
            dispatch(WM_LBUTTONUP, 0, pos);
            waitFor([&] { return blocks.back().finish == tv*2 + 1 - power; });
            simulate(.13);
            if ((sound.receiverLevel() > .002) != bool(power))
                throw std::runtime_error("TV power and audio mismatch");
            capture(power ? "tv-on" : "tv-off");
        }
        sound.television(.3,true,false,set.center+set.axes.z*12.,set.axes.x,blocks);
        if (sound.receiverLevel() > .0001) throw std::runtime_error("Static outside TV range");
        report << "PASS: TV hand cursor, left-click power on/off and localized receiver noise" << std::endl;
        keyDown(VK_TAB);
        for (auto& prop : {set, placedTable}) {
            size_t count = blocks.size();
            pointAt(prop.center);
            Sleep(190);
            action(1);
            waitFor([&] { return blocks.size() == count - 1; });
        }
        report << "PASS: TV placed on table through inventory, glow autosaved, both removed" << std::endl;
        if (ui.menu()) keyDown('E');
        keyDown(VK_TAB);
        net->sendLine("GO","Cove");
        waitFor([&]() { return ui.message == "Cove" && regionReady; });
        const size_t pierCount = blocks.size();
        if (pierCount != 68 || blockRows.size() != pierCount)
            throw std::runtime_error("Expected the test pier at Cove, received " +
                                     std::to_string(pierCount) + " objects");
        ui.message.clear();
        view.pitch = -.217;
        capture("pier");
        auto advance = [&](int frames) {
            auto begin = now();
            for (int j = 1; j <= frames; ++j) {
                network();
                if (ui.page != Page::Play && ui.page != Page::Build)
                    throw std::runtime_error("Lost server");
                simulate(tick);
                if (j % 8 == 0)
                    frame();
                double wait = begin + j * tick - now();
                if (wait > 0)
                    Sleep(DWORD(wait * 1000));
            }
            waitFor([&]() { return pending.empty(); });
        };
        updateCamera(1.);
        const auto startEye=view.eye();
        const double startYaw=view.yaw, startPitch=view.pitch;
        const bool adminBefore=ui.admin;
        ui.admin=false;
        keyDown(ui.physical('Y'));
        if (skew) throw std::runtime_error("Non-admin detached the camera");
        ui.admin=adminBefore;
        keyDown(ui.physical('Y'));
        if (!skew) throw std::runtime_error("Admin failed to detach camera");
        const Vec startCamera=skew->eye;
        mouseMotion(200,-70);
        dispatch(WM_KEYDOWN,ui.physical('W'),0);
        dispatch(WM_KEYDOWN,ui.physical(VK_SPACE),0);
        dispatch(WM_KEYDOWN,ui.physical(VK_SHIFT),0);
        advance(20);
        if (!skew || (skew->eye-startCamera).length()<2. || skew->yaw==startYaw ||
            skew->pitch==startPitch || view.yaw!=startYaw || view.pitch!=startPitch ||
            (view.eye()-startEye).length()>.01 || ui.flying)
            throw std::runtime_error("Detached keyboard/mouse leaked to player");
        keyDown(ui.physical('Y'));
        dispatch(WM_KEYDOWN,ui.physical('W'),LPARAM(1)<<30);
        if (skew || keys[ui.physical('W')] || (view.eye()-startEye).length()>.01)
            throw std::runtime_error("Detached camera failed to restore player");
        dispatch(WM_KEYUP,ui.physical('W'),0);
        dispatch(WM_KEYUP,ui.physical(VK_SHIFT),0);
        dispatch(WM_KEYUP,ui.physical(VK_SPACE),0);
        report << "PASS: admin Skew controls and exact return" << std::endl;
        auto toggleFlight=[&] {
            keyDown(VK_RETURN);
            for (char c:std::string("/fly")) character(c);
            keyDown(VK_RETURN);
        };
        toggleFlight();
        waitFor([&]() { return ui.flying; });
        double startHeight = view.body.foot.length();
        keys[VK_SPACE] = true;
        advance(32);
        keys[VK_SPACE] = false;
        double elevated = view.body.foot.length();
        advance(13);
        if (elevated - startHeight < 3.9 || fabs(view.body.foot.length() - elevated) > .01)
            throw std::runtime_error("Flight rise and hover");
        capture("flight");
        keys[VK_SHIFT] = true;
        advance(23);
        keys[VK_SHIFT] = false;
        if (view.body.foot.length() > elevated - 2.8)
            throw std::runtime_error("Shift descent");
        toggleFlight();
        waitFor([&]() { return !ui.flying; });
        advance(34);
        if (fabs(view.body.foot.length() - startHeight) > .01)
            throw std::runtime_error("Landing after flight");
        report << "PASS: admin flight, hover, Shift descent and landing" << std::endl;
        keys['W'] = keys[VK_SHIFT] = true;
        dispatch(WM_KEYDOWN, VK_SPACE, 0);
        advance(47);
        dispatch(WM_KEYDOWN, VK_SPACE, LPARAM(1) << 30);
        advance(18);
        if (dot(view.body.velocity, view.body.axes.y) > 0.)
            throw std::runtime_error("Repeated jump on held space");
        dispatch(WM_KEYUP, VK_SPACE, 0);
        advance(83);
        report << "PASS: held Space during sprint produces one jump" << std::endl;
        keys['W'] = keys[VK_SHIFT] = false;
        report << "Deck altitude " << view.body.foot.length() - planet.radius << " m." << std::endl;
        if (fabs(view.body.foot.length() - planet.radius - .66) > .06)
            throw std::runtime_error("Deck collision");
        view.yaw = 0;
        view.pitch = -.71;
        keyDown('E');
        button(Item + 1);
        keyDown('E');
        aimAhead();
        advance(11);
        if (!view.hit.canPlace)
            throw std::runtime_error("Deck block placement");
        action(0);
        waitFor([&]() { return blocks.size() == pierCount + 1; });
        double deck = view.body.foot.length();
        keys['W'] = true;
        advance(34);
        keyDown(VK_SPACE);
        advance(25);
        keys['W'] = false;
        if (view.body.foot.length() < deck + 1.02)
            throw std::runtime_error("Jump missed");
        advance(18);
        if (fabs(view.body.foot.length() - deck - 1.) > .02)
            throw std::runtime_error("Failed to land on block");
        view.pitch = -1.48;
        pointAt(blocks.back().center);
        advance(3);
        capture("on-concrete");
        action(1);
        waitFor([&]() { return blocks.size() == pierCount; });
        advance(32);
        if (fabs(view.body.foot.length() - deck) > .02)
            throw std::runtime_error("Did not fall after deletion");
        // The server can start falling before DELETE reaches the client.
        // Use a fresh jump on the deck for a reproducible landing time.
        keyDown(VK_SPACE);
        advance(38);
        if (dot(view.body.velocity, view.body.axes.y)>=0.) throw std::runtime_error("Expected descent");
        dispatch(WM_KEYDOWN,VK_SPACE,0);
        dispatch(WM_KEYUP,VK_SPACE,0);
        advance(9);
        if (dot(view.body.velocity, view.body.axes.y)<=0.) throw std::runtime_error("Lost buffered jump");
        advance(45);
        if (fabs(view.body.foot.length() - deck) > .02)
            throw std::runtime_error("Buffered jump did not land");
        report << "PASS: online concrete jump, fall, buffered jump and landing" << std::endl;
        dispatch(WM_MOUSEWHEEL, MAKEWPARAM(0,20*WHEEL_DELTA),0);
        if (ui.buildMode() || !ui.firstPerson) throw std::runtime_error("First-person build leaked");
        view.yaw = 1.1;
        view.pitch = -.43;
        capture("ceramic");
        double hour = planet.hour;
        planet.hour = wrapHour(18.73 + atan2(view.body.foot.z,view.body.foot.x)/solarRad);
        renderer->reset(planet, view.body, blocks);
        capture("lamps");
        planet.hour = hour;
        renderer->reset(planet, view.body, blocks);
        view.yaw = 0.;
        view.pitch = -.07;
        keys['W'] = keys[VK_SHIFT] = true;
        advance(263);
        keys['W'] = keys[VK_SHIFT] = false;
        if (!view.body.swimming(planet))
            throw std::runtime_error("Did not swim");
        capture("ocean");
        keys[VK_CONTROL] = true;
        advance(120);
        keys[VK_CONTROL] = false;
        if (view.body.eye().length() >= planet.radius)
            throw std::runtime_error("Did not dive");
        view.pitch = -.86;
        keyDown('E');
        button(Item + 2);
        keyDown('E');
        aimAhead();
        advance(15);
        if (!view.hit.canPlace)
            throw std::runtime_error("Underwater placement failed");
        action(0);
        waitFor([&]() { return blocks.size() > pierCount; });
        if (blocks.back().center.length() > planet.radius || blocks.back().finish != 2)
            throw std::runtime_error("Underwater material failed");
        capture("underwater");
        keyDown(VK_TAB);
        view.pitch = -.09;
        capture("water-drift");
        view.yaw = .52;
        capture("water-turn");
        view.yaw = 0;
        keys[VK_SPACE] = true;
        advance(185);
        keys[VK_SPACE] = false;
        if (view.body.eye().length() <= planet.radius || view.self.swim < .98)
            throw std::runtime_error("Did not resurface");
        keyDown(VK_SPACE);
        keys[VK_SPACE] = true;
        advance(27);
        if (view.body.foot.length() < planet.radius+.87 || view.self.swim > .08)
            throw std::runtime_error("Surface press did not launch");
        advance(69);
        keys[VK_SPACE] = false;
        if (!view.body.atSurface(planet) || view.self.swim < .98)
            throw std::runtime_error("Swim did not resume after a single jump");
        report << "PASS: tap at surface for one jump, blend out and resume swimming" << std::endl;
        report << "PASS: pier traversal, swimming, diving, underwater build, resurfacing" << std::endl;
        keyDown('M');
        auto location = MAKELPARAM(win.w / 2 + 80, win.h / 2 - 38);
        dispatch(WM_MOUSEMOVE, 0, location);
        dispatch(WM_LBUTTONDOWN, 0, location);
        dispatch(WM_LBUTTONUP, 0, location);
        if (!ui.targetMap || !ui.canTeleport)
            throw std::runtime_error("No map teleport option");
        waitFor([&] { frame(); return !renderer->ui.pendingDetail.valid(); });
        capture("map-teleport");
        double tx = ui.targetX, ty = ui.targetY;
        ui.message.clear();
        mouseClick(Teleport);
        waitFor([&] { return ui.message == "Teleported" && regionReady; });
        centerMap();
        if (fabs(remainder(ui.playerX-tx, 1.)) > 1e-6 || fabs(ui.playerY-ty) > 1e-6)
            throw std::runtime_error("Map projection missed clicked point");
        keyDown(VK_ESCAPE);
        mouseClick(OpenWorld);
        if (!ui.environment()) throw std::runtime_error("World menu");
        mouseClick(SetSpawn);
        waitFor([&] { return !ui.world.waiting; });
        if (ui.world.status!="Spawn set here.") throw std::runtime_error("Set Spawn button");
        if (!ui.sharedSpawn || fabs(ui.homeX-ui.playerX)>1.e-5 || fabs(ui.homeY-ui.playerY)>1.e-5)
            throw std::runtime_error("Spawn marker missed position");
        keyDown(VK_ESCAPE);
        keyDown(VK_ESCAPE);
        keyDown('M');
        capture("map-spawn");
        keyDown('M');
        Sleep(300);
        keyDown(VK_RETURN);
        for (char c : std::string("/set tp Desert Lookout")) character(c);
        keyDown(VK_RETURN);
        waitFor([&] { return ui.travelPins.size()==1; });
        if (ui.travelPins.front().name!="Desert Lookout")
            throw std::runtime_error("Wrong shared teleport label");
        report << "PASS: /set tp shared a multiword destination" << std::endl;
        Sleep(300);
        keyDown(VK_ESCAPE);
        mouseClick(OpenWorld);
        double dayLength = planet.dayMinutes;
        auto slider=locate(TimeBar);
        dispatch(WM_LBUTTONDOWN,0,slider);
        network();
        dispatch(WM_MOUSEMOVE,0,slider+104);
        dispatch(WM_LBUTTONUP,0,slider+136);
        int finalMinute = ui.world.minute;
        keyDown(VK_ESCAPE);
        waitFor([&]{ return !worldDirty() && !pendingEnvironment; });
        if (std::abs(localMinute()-finalMinute)>1)
            throw std::runtime_error("Slider lost its last position on close");
        mouseClick(OpenWorld);
        mouseClick(TimePreset + 2);
        mouseClick(WeatherChoice + 2);
        waitFor([&] { return !worldDirty() && !pendingEnvironment; });
        // The server can acknowledge the new forecast a few milliseconds
        // ahead of the local estimate of its clock. Wait for the start.
        if (view.fronts.empty() || !view.fronts.back().moving() || view.fronts.back().kind != 2)
            throw std::runtime_error("Missing timed rainfall");
        const double rainStart = view.fronts.back().started;
        waitFor([&] { return now()-epoch >= rainStart; });
        if (fabs(localHour(planet,now()-epoch,view.body.foot)-18.5) > .03 || planet.dayMinutes != dayLength ||
            weatherChoice(planet,view.fronts,view.body.foot,now()-epoch) != 2 || planet.weather != 1)
            throw std::runtime_error("Live sky settings");
        simulate(0);
        capture("admin-world");
        mouseClick(WeatherChoice+3);
        waitFor([&]{ return !worldDirty() && !pendingEnvironment; });
        if (view.fronts.empty() || !view.fronts.back().moving() || view.fronts.back().kind!=3)
            throw std::runtime_error("Missing timed storm");
        double stormStart=view.fronts.back().started;
        keyDown(VK_ESCAPE);
        keyDown(VK_ESCAPE);
        keyDown('M');
        mouseClick(Radar);
        view.seconds=stormStart+2;
        capture("storm-globe");
        dispatch(WM_MOUSEWHEEL,MAKEWPARAM(0,10*WHEEL_DELTA),0);
        if (std::abs(ui.mapY-ui.playerY)*ui.mapZoom>.5)
            throw std::runtime_error("Map zoom lost the local storm");
        waitFor([&] { frame(); return !renderer->ui.pendingDetail.valid(); });
        capture("storm-local");
        if (ui.localWeather.color!=cartography::radar::storm.color)
            throw std::runtime_error("Map missed the local storm");
        view.seconds=stormStart+showerLifetime+2;
        capture("storm-passed");
        if (ui.localWeather.color!=cartography::radar::clear.color)
            throw std::runtime_error("Map retained an expired storm");
        mouseClick(Radar);
        keyDown('M');
        simulate(0);
        report << "PASS: spawn pin, live time slider, local storm and automatic dispersal" << std::endl;
        keyDown(VK_ESCAPE);
        mouseClick(OpenWorld);
        mouseClick(SeedInput);
        for (char c : std::string("4294967296")) character(c);
        mouseClick(SwitchSeed);
        if (ui.world.confirm) throw std::runtime_error("Overflow accepted");
        mouseClick(SeedInput);
        for (char c : std::string("973121")) character(c);
        mouseClick(SwitchSeed);
        if (!ui.world.confirm) throw std::runtime_error("Seed needs confirmation");
        mouseClick(WorldNameInput);
        for (char c : std::string("Emerald Coast")) character(c);
        if (ui.world.name!="Emerald Coast") throw std::runtime_error("World name field");
        capture("admin-seed");
        mouseClick(WorldCancel);
        if (ui.world.confirm || planet.seed == 973121)
            throw std::runtime_error("Canceled seed switched");
        mouseClick(SwitchSeed);
        Sleep(270); // Respect the server limit on successive admin actions.
        mouseClick(WorldConfirm);
        waitFor([&] { return (ui.page == Page::Play && planet.seed==973121 && regionReady) || !ui.world.status.empty(); });
        if (planet.seed != 973121 || ui.worldName!="Emerald Coast") throw std::runtime_error("Planet switch failed: " + ui.world.status);
        simulate(.01);
        frame();
        keyDown('M');
        waitFor([&] { return ui.sharedSpawn; });
        if (renderer->ui.mapPlanet.seed != 973121 || ui.targetMap || ui.flying || !localSpawn ||
            (view.body.foot-*localSpawn).length()>3. || !ui.travelPins.empty() || ui.playerOpen || ui.backpackOpen)
            throw std::runtime_error("Stale state after planet switch");
        waitFor([&] { frame(); return !renderer->ui.atlas.pixels.empty(); });
        ui.mapZoom=1.;
        ui.mapX=ui.mapY=.5;
        capture("new-planet");
        keyDown('M');
        if (std::none_of(ui.chat.begin(),ui.chat.end(),[](const auto& item) {
                return item.body==L"Ranger_8 joined";
            })) throw std::runtime_error("Missing join notice");
        for (int slot=tv;slot<materialCount;++slot) if (bench(slot) && assets[slot].ready) {
            // Keep the player between two reachable benches. This client-only
            // fixture never creates an object in the host's journal.
            auto frameAxes=view.body.axes;
            Block seat{0xf0000000u,view.body.foot+frameAxes.y*.204-frameAxes.z*.62,frameAxes,1,slot*2};
            blocks.push_back(seat);
            view.yaw=orbit=0.;
            view.pitch=-.55;
            zoomSteps=followSteps;
            syncCursor();
            blocks.back().center=view.body.foot+frameAxes.y*.204-frameAxes.z*4.8;
            auto seatClick=pointAt(blocks.back().center);
            if (objectAtPointer()) throw std::runtime_error("Distant bench interactive");
            dispatch(WM_LBUTTONDOWN,0,seatClick);
            dispatch(WM_LBUTTONUP,0,seatClick);
            if (restGoal) throw std::runtime_error("Distant bench sat");
            Block closer=seat;
            closer.id++;
            closer.center=view.body.foot+frameAxes.y*.204+frameAxes.z*.57;
            blocks.back()=closer;
            blocks.push_back(seat);
            if (nearbySeat(view.body.foot,blocks).id!=closer.id)
                throw std::runtime_error("Default seat should be closest");
            seatClick=pointAt(seat.center+frameAxes.x*.48);
            if (objectAtPointer()!=seat.id) throw std::runtime_error("Nearby bench not interactive");
            zoomSteps=0;
            syncCursor();
            view.pitch=atan2(.204-1.68,.62);
            updateCamera(.6);
            updateHandCursor();
            if (ui.crosshairAction!=CursorGlyph::Seat) throw std::runtime_error("No first-person seat glyph");
            renderer->changed(blocks);
            capture("first-person-seat");
            view.pitch=.41;
            updateHandCursor();
            if (ui.crosshairAction!=CursorGlyph::Count) throw std::runtime_error("Stale first-person glyph");
            zoomSteps=followSteps;
            view.pitch=-.55;
            syncCursor();
            seatClick=pointAt(seat.center+frameAxes.x*.48);
            keyDown('R');
            if (restGoal) throw std::runtime_error("R still sits");
            dispatch(WM_LBUTTONDOWN,0,seatClick);
            dispatch(WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(ui.mx+28,ui.my));
            dispatch(WM_MOUSEMOVE,MK_LBUTTON,seatClick);
            dispatch(WM_LBUTTONUP,0,seatClick);
            if (restGoal) throw std::runtime_error("Orbit triggered a sit");
            dispatch(WM_LBUTTONDOWN,0,seatClick);
            dispatch(WM_LBUTTONUP,0,seatClick);
            for(int i=0;i<45;++i) simulate(.02);
            if (!view.self.bench || view.self.seatId!=seat.id || view.self.restAmount<.99)
                throw std::runtime_error("Click should choose the pointed bench");
            keyDown('R');
            if (!restGoal) throw std::runtime_error("R still stands");
            blocks.pop_back();
            for(int i=0;i<35;++i) simulate(.02);
            if (restGoal || view.self.bench || view.self.posture)
                throw std::runtime_error("Removed seat switched to neighboring bench");
            blocks.back()=seat;
            seatClick=pointAt(seat.center+frameAxes.x*.48);
            dispatch(WM_LBUTTONDOWN,0,seatClick);
            dispatch(WM_LBUTTONUP,0,seatClick);
            for(int i=0;i<45;++i) simulate(.02);
            Vec startFoot=view.body.foot;
            keys[ui.physical('W')]=true;
            simulate(.08);
            if (restGoal || !view.self.posture || view.self.restAmount>=1. ||
                (view.body.foot-startFoot).length()>.001)
                throw std::runtime_error("Walk should start the stand animation in place");
            for (int i=0;i<30;++i) simulate(.02);
            keys[ui.physical('W')]=false;
            if (view.self.posture || view.self.bench || dot(view.body.foot-startFoot,frameAxes.z)<.05)
                throw std::runtime_error("Did not walk away from bench");
            blocks.pop_back();
            renderer->changed(blocks);
            report<<"PASS: bench reach, orbit, exact seat selection, removal and walk away holding W"<<std::endl;
            break;
        }
        for (auto command : {"/sit","/sleep","/kneel"}) {
            keyDown(VK_RETURN);
            for (char c : std::string(command)) character(c);
            keyDown(VK_RETURN);
            for (int i=0;i<80;++i) simulate(.02);
            if (!restGoal || view.self.restAmount<.99) throw std::runtime_error(command);
            keys[ui.physical('W')]=true;
            simulate(.04);
            keys[ui.physical('W')]=false;
            if (restGoal || view.self.restAmount>=1. || view.self.restAmount<=0.)
                throw std::runtime_error("Stand transition");
            for (int i=0;i<60;++i) simulate(.02);
            if (view.self.posture || view.self.restAmount) throw std::runtime_error("Stand on movement");
        }
        keyDown(VK_RETURN);
        for (char c : std::string("Meet at the pier?")) {
            dispatch(WM_KEYDOWN, WPARAM(toupper(c)), 0);
            dispatch(WM_CHAR, c, 0);
        }
        if (!ui.chatting || keys['W'] || keys['E'] || ui.page != Page::Play)
            throw std::runtime_error("Chat leaked gameplay input");
        character(0x2600);
        keyDown(VK_RETURN);
        waitFor([&] { return !ui.chat.empty() && !ui.chat.back().sender.empty(); });
        if (ui.chat.back().body != L"Meet at the pier?\u2600" || !ui.speech.count(sessionName) ||
            ui.speech.at(sessionName).text != ui.chat.back().body)
            throw std::runtime_error("Chat echo or local speech bubble");
        auto beforeHelp=ui.chat.size();
        character('/');
        for (char c : std::string("help")) character(c);
        keyDown(VK_RETURN);
        keyDown(VK_RETURN);
        for (char c : std::string("On my way")) character(c);
        capture("chat");
        keyDown(VK_ESCAPE);
        const bool listsDestinations=ui.canTeleport && !landmarks.empty();
        if (ui.chat.size()!=beforeHelp+4+listsDestinations+(ui.admin && adminCapable)*(1+ui.teleportPolicy) ||
            (listsDestinations && ui.chat[beforeHelp+3].body.find(L"/go ")!=0) ||
            ui.chat[beforeHelp+1].body.find(L"/tp ")!=0 ||
            ui.chat[beforeHelp+2].body.find(L"/set tp ")!=0 || !ui.chat[beforeHelp+2].adminCommand ||
            !ui.chat.back().adminCommand || ui.chatting || ui.page!=Page::Play)
            throw std::runtime_error("Command help or chat cancel");
        for (char c : std::string("/admin list")) character(c);
        keyDown(VK_RETURN);
        waitFor([&] { return ui.chat.back().body.find(L"Admins: ")==0; });
        if (!ui.chat.back().adminCommand || ui.chat.back().body.find(L"Ranger_8")==std::wstring::npos)
            throw std::runtime_error("Private admin list");
        Sleep(300);
        for (char c : std::string("/setspawn")) character(c);
        keyDown(VK_RETURN);
        waitFor([&] { return !spawnCommand; });
        if (ui.chat.back().body!=L"Spawn set here.") throw std::runtime_error("Spawn command failed");
        for (int i=0;i<14;++i) chatLine(L"Scout",std::to_wstring(i));
        keyDown(VK_RETURN);
        frame();
        POINT hover{int(78*uiScale(win.w,win.h)),win.h-int(80*uiScale(win.w,win.h))};
        ClientToScreen(win.hwnd,&hover);
        dispatch(WM_MOUSEWHEEL,MAKEWPARAM(0,3*WHEEL_DELTA),MAKELPARAM(hover.x,hover.y));
        if (ui.chatScroll!=3) throw std::runtime_error("Chat wheel");
        chatLine(L"Scout",L"Another message");
        if (ui.chatScroll!=4) throw std::runtime_error("Unstable scrollback");
        keyDown(VK_ESCAPE);
        for (char c : std::string("/quit")) character(c);
        keyDown(VK_RETURN);
        if (!quit) throw std::runtime_error("/quit did not exit");
        report << "PASS: chat, Unicode echo, slash commands and focus" << std::endl;
        report << "PASS: teleport, world menu, dusk and rain, seed validation, switch and refreshed map" << std::endl;
        report << "PASS: OpenGL client, loopback movement, prediction, preview, placement, change "
                  "finish, removal, fade\n";
    }
    void gallery(const fs::path& folder) {
        fs::create_directories(folder);
        const bool benchmark=fs::exists(folder/"benchmark.plan");
        std::ofstream frameCosts;
        if (benchmark) {
            frameCosts.open(folder/"frames.tsv");
            frameCosts<<"scene\twidth\theight\tmean_ms\tp95_ms\n";
        }
        auto capture = [&](std::string name) {
            draw();
            if (glGetError() != GL_NO_ERROR)
                throw std::runtime_error("OpenGL error in " + name);
            renderer->ui.screenshot(win.w, win.h, folder / (name + ".png"));
            if (benchmark && name!="welcome") {
                // Wait for lazy shader compilation and nearby geometry, then
                // time completed frames without readback, file I/O or vsync.
                const auto saved=view.seconds;
                std::array<double,60> costs{};
                double total=0;
                for (int i=0;i<8;++i) draw();
                glFinish();
                for (auto& cost:costs) {
                    view.seconds+=tick;
                    auto begin=now();
                    draw();
                    glFinish();
                    cost=(now()-begin)*1000.;
                    total+=cost;
                }
                view.seconds=saved;
                std::sort(costs.begin(),costs.end());
                frameCosts<<name<<'\t'<<(view.stereo?view.stereo->width:win.w)<<'\t'
                          <<(view.stereo?view.stereo->height:win.h)<<'\t'<<total/costs.size()<<'\t'<<costs[56]<<std::endl;
            }
            if ((name=="lodge" || name=="villa-3") && fs::exists(folder/"motion.plan")) {
                auto saved=view;
                for (int sample=1;sample<=6;++sample) {
                    view.seconds+=tick;
                    if(sample>=4) view.body.foot=view.body.foot+view.body.axes.x*(2.8*tick);
                    draw();
                    renderer->ui.screenshot(win.w, win.h,folder/(name+"-frame"+std::to_string(sample)+".png"));
                }
                view=saved;
            }
        };
        if (std::ifstream plan{folder/"basin.plan"};plan) {
            // The offline camera uses the same seed, surface, sun and zoom
            // as /go Basin. Each row is x, depth, lift, yaw, pitch, hour, zoom.
            planet=Planet{};
            planet.basin=planet.climate=true;
            planet.study=fs::exists(folder/"reference.plan");
            planet.regional=planet.study || fs::exists(folder/"legacy-basin.plan");
            planet.weathered=!planet.regional && fs::exists(folder/"weathered.plan");
            planet.weather=1;
            planet.dayMinutes=0;
            view={};
            view.seconds=.2;
            ui.page=Page::Play;
            ui.aa=2;
            if (!(plan>>planet.seed)) throw std::runtime_error("Missing basin seed");
            // Replay validated server foliage records for offline LOD comparisons.
            if (std::ifstream growth{folder/"growth.plan"};growth) {
                for (std::string rule; std::getline(growth,rule);) {
                    std::istringstream row(rule);
                    if (!rule.empty() && !addFoliageRule(row))
                        throw std::runtime_error("Invalid gallery plant recipe");
                }
            }
            Frame site;
            // Survey an arbitrary unedited location on a procedural planet.
            // Only the camera moves. Never insert a basin to frame the shot.
            if (std::ifstream location{folder/"location.plan"};location) {
                Vec up,right;
                if (!(location>>up.x>>up.y>>up.z>>right.x>>right.y>>right.z)
                    || cross(unit(up),unit(right)).length2()<.9 || planet.study)
                    throw std::runtime_error("Invalid survey frame");
                site=orient(unit(up),unit(right));
            } else if (fs::exists(folder/"cabin.visual")) {
                site=northFrame(unit(destination(planet,Region::Forest).foot));
            } else {
                if(!basin::available(planet)) throw std::runtime_error("No suitable dry catchment");
                site=basin::lookout(planet).axes;
            }
            // A disposable builder's site for checking actual downloaded
            // glazing, exterior, loft and entry, without editing a save.
            if (std::ifstream cabin{folder/"cabin.visual",std::ios::binary};cabin) {
                constexpr int slot=litTable+1;
                auto& a=assets[slot];
                a.kind=25;
                a.name="A-Frame Cabin";
                a.half={4.,4.2,6.};
                a.ready=renderer->furniture.load(slot,std::string(std::istreambuf_iterator<char>(cabin),{}));
                if (!a.ready) throw std::runtime_error("Invalid cabin asset");
                const Vec ground=surface(planet,site.y);
                if (!fs::exists(folder/"location.plan")) {
                    applyTerrain(planet,{TerrainTool::Flatten,ground,14.,ground.length()-planet.radius});
                    applyTerrain(planet,{TerrainTool::Clear,ground,7.5});
                }
                if (UiState::materialTab(slot)!=BuildingTab) throw std::runtime_error("Missing cabin in Building");
                blocks={{1,ground+site.y*(a.half.y-.05),site,1.,slot*2+int(fs::exists(folder/"open.plan"))}};
                blocks.back().loftOpen=fs::exists(folder/"loft-open.plan");
            }
            double x,z,lift,magnification,localTime;
            // Optional weather replay uses the game's own dynamic field and
            // server-time shower controls. It never changes the terrain.
            std::ifstream skies{folder/"weather.plan"};
            // Offline material test with separately editable, flush cubes.
            if (fs::exists(folder/"concrete.plan")) {
                const Vec origin=surface(planet,site.y);
                for(int row=0;row<2;++row) for(int i=0;i<3;++i) for(int j=0;j<=1-row;++j) {
                    Block block;
                    block.id=uint32_t(blocks.size()+1);
                    block.axes=site;
                    block.center=origin+site.world({double(i-1),j+.5,double(row)});
                    blocks.push_back(block);
                }
                renderer->changed(blocks);
            }
            if (std::ifstream quality{folder/"vegetation.plan"}; quality) {
                if (!(quality>>ui.groundDensity>>ui.treeVisibility) ||
                    ui.groundDensity<0 || ui.groundDensity>UiState::vegetationMax ||
                    ui.treeVisibility<0 || ui.treeVisibility>UiState::vegetationMax)
                    throw std::runtime_error("Invalid gallery vegetation settings");
                renderer->setVegetation({ui.groundDensity,ui.treeVisibility});
            }
            Vec meshCenter{};
            int index=0;
            while (plan>>x>>z>>lift>>view.yaw>>view.pitch>>localTime>>magnification && index<32) {
                auto up=basin::axis(site,planet.radius,x,z);
                view.body={orient(up,site.x),surface(planet,up)+up*lift};
                if(skies.is_open()){
                    int kind;
                    double east,depth;
                    if(!(skies>>planet.weather>>view.seconds>>kind>>east>>depth) ||
                       planet.weather<0 || planet.weather>5 || kind<0 || kind>5 || view.seconds<0.)
                        throw std::runtime_error("Invalid gallery forecast");
                    view.fronts.clear();
                    if(kind) view.fronts.push_back({basin::axis(site,planet.radius,east,depth),kind,0.});
                    view.flashes=strikes(planet,view.fronts,view.body.eye(),view.seconds);
                }
                planet.hour=wrapHour(localTime+std::atan2(up.z,up.x)/solarRad);
                previousFoot=view.body.foot;
                view.lens=1./std::clamp(magnification,1.,16.);
                if(!index || (view.body.foot-meshCenter).length()>14.) {
                    meshCenter=view.body.foot;
                    renderer->reset(planet,view.body,blocks);
                } else renderer->environment(planet);
                fs::path file=folder/("basin-"+std::to_string(++index)+".png");
                draw(&file);
                if (glGetError()!=GL_NO_ERROR) throw std::runtime_error("OpenGL error in basin gallery");
                if (benchmark) capture("benchmark-"+std::to_string(index));
                if (index==1 && fs::exists(folder/"stream.plan")) {
                    // Walk one ordinary update across the same seed. Verify
                    // the asynchronous upload and both sides of the handover.
                    auto saved=view;
                    auto previous=renderer->streamStats().landscapes;
                    view.body.foot=view.body.foot+view.body.axes.x*10.5;
                    double start=now();
                    do {
                        view.seconds=saved.seconds+now()-start;
                        draw();
                        glFinish();
                        if (now()-start>20.) throw std::runtime_error("Landscape upload timeout");
                    } while(renderer->streamStats().landscapes==previous);
                    view.seconds+=.15;
                    auto shot=folder/"handover.png";
                    draw(&shot);
                    view.seconds+=.2;
                    shot=folder/"settled.png";
                    draw(&shot);
                    glFinish();
                    auto stats=renderer->streamStats();
                    size_t hidden=renderer->occludedStands();
                    if (!stats.reused || glGetError()!=GL_NO_ERROR)
                        throw std::runtime_error("Invalid streamed landscape");
                    std::ofstream(folder/"stream.txt")<<stats.reused<<" reused, "<<stats.sampled
                        <<" sampled, "<<stats.cards<<" instances, "<<hidden<<"/"<<stats.queries
                        <<" queried groups hidden"<<std::endl;
                    view=saved;
                    renderer->reset(planet,view.body,blocks);
                }
            }
            return;
        }
        menu();
        capture("welcome");
        ui.page = Page::Play;
        auto localSky = [&](double time) {
            planet.hour = wrapHour(time + atan2(view.body.foot.z,view.body.foot.x)/solarRad);
        };
        const bool sculpt=fs::exists(folder/"sculpt.plan");
        if (sculpt || fs::exists(folder/"portrait.plan")) {
            // Same mesh, materials and camera as play, at a repeatable
            // distance and time. Include the view uphill from below the jaw.
            ui.aa=2;
            ui.outfit=126;
            view={};
            planet=Planet{};
            planet.weather=1;
            planet.ocean=false;
            planet.dayMinutes=0;
            auto site=orient({1,0,0},{0,.69,.724});
            view.body={site,site.y*(planet.radius+410.)};
            previousFoot=view.body.foot;
            view.seconds=.16;
            view.lens=.34;
            // Keep the entire hood in frame and the face at a constant
            // scale around the turn. Check both sides of the swept part.
            if (sculpt) {
                const int wide=win.w;
                win.w=win.h;
                view.pitch=0.;
                view.self.movement=0.;
                ui.outfit=62;
                ui.look={2,1,5};
                ui.wardrobe=withWardrobeColor(0,cloth::Jacket,1);
                localSky(9.6);
                renderer->reset(planet,view.body,{});
                auto portrait=[&](const char* name,double turn,bool close=false) {
                    view.lens=(close?.157:.269)/(1.9*viewScale);
                    view.cameraOffset=site.forward(0.,0.)*(-1.9)-site.y*(close?.089:.203);
                    view.self.forward=site.forward(turn,-.016);
                    capture(name);
                };
                portrait("front",3.14159);
                portrait("quarter",3.76);
                portrait("profile",4.71);
                portrait("back",.1);
                portrait("face",3.08,true);
                view.self.clock=2.93;
                portrait("blink",2.67,true);
                view.self.clock=0.;
                ui.wardrobe=0;
                ui.look={};
                ui.outfit=126;
                portrait("default",2.65);
                portrait("pack",-.29);
                ui.outfit|=1;
                ui.look={2,5,1};
                portrait("hat",3.53);
                ui.look={1,1,5};
                ui.wardrobe=withWardrobeColor(0,cloth::Jacket,1);
                ui.outfit=62;
                portrait("male-front",3.14159);
                portrait("male-quarter",3.76);
                portrait("male-profile",4.71);
                portrait("male-back",.1);
                ui.look={1,0,0};
                portrait("male",3.55);
                ui.wardrobe=0;
                view.lens=.54/(2.45*viewScale);
                view.cameraOffset=site.forward(0.,0.)*(-2.45)-site.y*.468;
                auto outfit=[&](const char* name,int items,double turn) {
                    ui.outfit=items;
                    view.self.forward=site.forward(turn,-.016);
                    capture(name);
                };
                ui.look={2,1,5};
                view.self.clock=1.56;
                outfit("tee",50,3.14159);
                outfit("tee-side",50,4.37);
                outfit("tee-back",50,0.);
                outfit("hoodie",54,3.44);
                ui.look={1,3,1};
                outfit("short-tee",50,2.8);
                outfit("short-hoodie",54,3.19);
                win.w=wide;
                ui.showTags=false;
                view.lens=.378/(2.65*viewScale);
                view.cameraOffset=site.forward(0.,0.)*(-2.65)+site.x*.285-site.y*.307;
                ui.look={2,1,5};
                ui.wardrobe=withWardrobeColor(0,cloth::Jacket,1);
                view.self.clock=.6;
                Visitor other;
                other.foot=view.body.foot+site.x*.57;
                other.look={1,0,0};
                other.outfit=50;
                other.wardrobe=withWardrobeColor(0,cloth::Shirt,4);
                other.movement=0.;
                other.forward=site.forward(3.46,-.016);
                view.visitors.push_back(other);
                outfit("pair",54,2.9);
                view.visitors.front().outfit=54;
                view.visitors.front().wardrobe=ui.wardrobe;
                outfit("hoods",54,2.9);
                view.visitors.front().outfit=50;
                view.visitors.front().wardrobe=withWardrobeColor(0,cloth::Shirt,4);
                outfit("shirts",50,2.9);
                win.w=win.h;
                view.lens=.944/(3.4*viewScale);
                view.cameraOffset=site.forward(0.,0.)*(-3.4)+site.x*.35-site.y*.85;
                view.visitors.front().foot=view.body.foot+site.x*.7;
                outfit("both",54,2.9);
                return;
            }
            auto shot=[&](std::string name,double turn,double pitch,double hour) {
                localSky(hour);
                view.pitch=pitch;
                view.cameraOffset=site.forward(0.,pitch)*(-.97)-site.y*.077;
                view.self.forward=site.forward(turn,-.016);
                renderer->reset(planet,view.body,{});
                capture(name);
            };
            shot("front",3.14159,0.,9.6);
            shot("quarter",2.47,0.,9.6);
            shot("profile",1.58,.04,9.6);
            shot("back",-.26,0.,9.6);
            if (fs::exists(folder/"styles.plan")) {
                ui.look={1,4,1};
                shot("short-front",3.14159,0.,9.6);
                shot("short-quarter",2.47,0.,9.6);
                shot("short-back",-.26,0.,9.6);
                ui.outfit|=1;
                shot("short-hat",2.89,-.02,11.5);
                ui.outfit=126;
                ui.look={2,6,4};
                shot("long-quarter",2.47,0.,9.6);
                return;
            }
            shot("uphill",2.29,.52,17.92);
            shot("dusk",3.52,.04,17.6);
            ui.outfit|=1;
            shot("hat",2.89,-.02,11.5);
            ui.outfit=126;
            planet.ocean=true;
            planet.seed=973121;
            Vec n=unit({7685.76682909,31421.11998969,31426.43987404});
            view.body={northFrame(n),surface(planet,n)};
            previousFoot=view.body.foot;
            view.yaw=5.2264;
            view.pitch=-.17;
            view.lens=.35;
            localSky(16.6);
            renderer->reset(planet,view.body,{});
            view.self.forward=view.body.axes.forward(view.yaw+2.10);
            view.cameraOffset=view.body.axes.forward(view.yaw,view.pitch)*(-1.36)-n*.084;
            view.seconds=view.self.clock=.65;
            capture("inhale");
            view.seconds=view.self.clock=1.68;
            capture("exhale");
            view.cameraOffset={};
            view.self={};
            view.yaw=0.;
            view.pitch=-.312;
            view.lens=.48;
            planet.seed=3081991;
            view.body=destination(planet,Region::Meadow);
            view.body.axes=northFrame(unit(view.body.foot));
            auto f=view.body.axes;
            auto ground=view.body.foot;
            view.body.foot=ground-f.y*.87;
            previousFoot=view.body.foot;
            localSky(9.1);
            renderer->reset(planet,view.body,{});
            view.wildlife=&wildlife;
            wildlife.models.emplace_back();
            auto rabbit=[&](unsigned id,double x,double z,double yaw,unsigned coat) {
                Vec at=surface(planet,unit(ground+f.x*x-f.z*z));
                wildlife.animals[id]={0,coat,at,at,0.,0.,1.,yaw};
            };
            rabbit(1,-.30,1.78,.67,0xeae5dc);
            rabbit(2,.43,2.32,-1.16,0xb49984);
            rabbit(3,-.49,3.45,-.27,0x998379);
            capture("rabbits");
            return;
        }
#include "slope.inl"
#include "dunes.inl"
#include "canal.inl"
#include "catalog.inl"
#include "collection.inl"
#include "gear-gallery.inl"
#include "wild-gallery.inl"
#include "climb-gallery.inl"
#include "starters.inl"
        planet.weather = 1;
        for (int i = 0; i < int(std::size(locations)); ++i) {
            view.body = destination(planet, Region(i));
            localSky(8);
            view.pitch = -.125;
            view.yaw = 0;
            renderer->reset(planet, view.body, {});
            capture(locations[i]);
            if (Region(i)==Region::Forest) {
                localSky(14.5);
                renderer->environment(planet);
            if(visiting) { visiting->dayMinutes=planet.dayMinutes; visiting->hour=planet.hour; }
                for (int j=0;j<6;j++) {
                    view.yaw=j*1.0472;
                    view.pitch=.025;
                    capture("woods-"+std::to_string(j));
                }
            }
        }
        view.body = destination(planet, Region::Coast);
        localSky(8);
        Motion m;
        m.forward = 1;
        for (int j = 0; j < 565; j++)
            move(view.body, m, planet, {});
        renderer->reset(planet, view.body, {});
        capture("swim");
        m.forward = 0;
        m.vertical = -1;
        for (int j = 0; j < 120; j++)
            move(view.body, m, planet, {});
        view.pitch = -.37;
        capture("dive");
        view.body = destination(planet, Region::Island);
        localSky(6.53);
        view.pitch = -.18;
        renderer->reset(planet, view.body, {});
        capture("dawn");
        localSky(0);
        renderer->reset(planet, view.body, {});
        capture("night");
        view.pitch = .86;
        capture("night-stars");
        auto moon = view.body.axes.local(sunlight(hourAt(planet,view.seconds)) * -1.);
        view.yaw = atan2(moon.x,-moon.z);
        view.pitch = asin(moon.y);
        capture("moon");
        view.yaw = 0;
        ui.flash = true;
        view.pitch = -.44;
        view.self.useLight(true,1.);
        capture("flashlight");
        ui.flash = false;
        view.self.useLight(false,1.);
        // The offline gallery uses the same visual payloads as a remote
        // player. The test harness supplies these without installing a server.
        for (int slot=tv;slot<=22;++slot) {
            std::ifstream stream(folder / (std::to_string(slot) + ".visual"), std::ios::binary);
            if (stream) {
                std::string bytes((std::istreambuf_iterator<char>(stream)), {});
                assets[slot].kind=slot-5;
                assets[slot].ready = renderer->furniture.load(slot, bytes);
                if (!assets[slot].ready)
                    throw std::runtime_error("Invalid gallery fixture");
            }
        }
        // Compose a pair of free-placed props at dusk and compare identical
        // frames with and without their local lighting.
        localSky(18.61);
        planet.dayMinutes = 0;
        view.pitch = -.53;
        auto axes = view.body.axes;
        auto onGround = [&](double x, double z, double height) {
            Vec up = unit(view.body.foot + axes.world({x, 0, z}));
            return up * (walkRadius(planet, up) + height - .022);
        };
        Block table{1, onGround(0, -1.96, .4162), axes, 1, litTable * 2};
        Block set{2, table.center + axes.y * (table.halfExtents().y + .3233), axes, 1, tv * 2};
        set = transformed(set, {}, .24);
        blocks = {table, set};
        view.seconds = .16;
        renderer->reset(planet, view.body, blocks);
        capture("studio");
        view.seconds = .68;
        capture("studio-blue");
        blocks.back().finish++;
        renderer->changed(blocks);
        capture("studio-off");
        blocks.pop_back();
        renderer->changed(blocks);
        view.pitch = -.66;
        capture("table");
        // Check the screen's light without the table's amber spill.
        set.center = onGround(-.54, -1.72, set.halfExtents().y);
        table.center = onGround(.66, -1.99, table.halfExtents().y);
        blocks = {table, set};
        view.pitch = -.72;
        view.seconds = .14;
        renderer->changed(blocks);
        capture("screen-warm");
        // Optional one-loop capture in the hidden graphics test.
        if (fs::is_directory(folder / "frames")) {
            for (int i = 0; i < 126; i++) {
                view.seconds = (i + .5) / 25.;
                capture("frames/tv-" + std::to_string(i));
            }
        }
        view.seconds = .76;
        capture("screen-blue");
        blocks.back().finish++;
        renderer->changed(blocks);
        capture("screen-off");
        localSky(9.2);
        renderer->reset(planet, view.body, blocks);
        capture("daylight");
        blocks.clear();
        if (assets[17].ready) {
            view.yaw=0.;
            view.pitch=-.086;
            for (int i=0;i<10;++i) {
                Block panel{uint32_t(i+1),view.body.foot+axes.world({(i%5-2)*1.25,1.95-1.18*(i/5),-4.}),
                            axes,1.,(8+i)*2};
                panel.stretch={1.23,1.16,.13};
                blocks.push_back(panel);
            }
            renderer->changed(blocks);
            capture("surfaces");
            blocks.clear();
        }
        view.seconds = 0;
        planet.dayMinutes = 45;
        view.body = destination(planet, Region::Desert);
        localSky(6.95);
        view.pitch = -.92;
        renderer->reset(planet, view.body, {});
        capture("sand");
        view.pitch = -.192;
        renderer->reset(planet, view.body, {});
        capture("strata");
        view.yaw = .69;
        view.pitch = -.18;
        capture("ridge");
        view.yaw = 1.32;
        view.pitch = -.16;
        capture("gulch");
        view.yaw = -1.95;
        view.pitch = -.17;
        capture("wash");
        view.yaw = 0;
        for (int weather = 2; weather <= 5; ++weather) {
            planet.weather = weather;
            renderer->reset(planet, view.body, {});
            capture("weather" + std::to_string(weather));
            if (weather == 3) {
                Vec ground = surface(planet,unit(view.body.foot+view.body.axes.forward(0)*400));
                if (ground.length()<planet.radius) ground = unit(ground)*planet.radius;
                view.flashes = {{ground,-.04,71577}};
                view.pitch = .34;
                capture("storm");
                view.flashes.clear();
                view.pitch = -.17;
            }
            if (weather == 2) {
                view.pitch = .69;
                capture("rain-up");
                view.pitch = -.17;
            }
        }
        // Repeatable outdoor cameras for comparing geometry, shading and frame cost.
        planet.seed = 973121;
        planet.weather = 1;
        ui.flash = false;
        view.seconds = 0;
        std::ofstream timings(folder / "landscapes.txt");
        timings << win.w << 'x' << win.h << '\n';
        auto vista = [&](std::string name, Vec dir, double yaw, double pitch, double hour) {
            dir = unit(dir);
            view.body = {northFrame(dir), surface(planet,dir)};
            view.yaw = yaw;
            view.pitch = pitch;
            zoomSteps = 5;
            localSky(hour);
            updateCamera(1);
            glFinish();
            double start = now();
            renderer->reset(planet,view.body,{});
            glFinish();
            timings << name << " mesh + upload ms " << (now()-start)*1000;
            capture(name);
            for (int j=0; j<6; ++j) draw();
            glFinish();
            start = now();
            for (int j=0; j<48; ++j) {
                view.seconds += .016;
                draw();
            }
            glFinish();
            timings << " average frame ms " << (now()-start)*1000/48 << '\n';
            view.seconds = 0;
        };
        vista("divide",{.0829,.8294,.5518},.2,-.12,12.2);
        vista("arete",{7685.76682909,31421.11998969,31426.43987404},5.2264,-.12,12.6);
        planet.weather=2;
        view.fronts.clear();
        vista("snow",{7685.76682909,31421.11998969,31426.43987404},5.2264,-.12,12.6);
        view.seconds=1.75;
        capture("snow-later");
        view.seconds=0;
        planet.weather=1;
        vista("cirque",{7790.07523463,31400.9074965,31404.79165419},3.9698,-.12,11.2);
        vista("glacial", {-.2147315502311,-.9419525128906,.2581004161068},1.36,-.09,7.65);
        vista("icefall", {-.2147315502311,-.9419525128906,.2581004161068},2.1,.025,16.);
        vista("icefields", {-.2147315502311,-.9419525128906,.2581004161068},2.49,-.094,10.2);
        vista("moraine", {-.2155509015796,-.9419522622124,.2574174518971},1.67,-.123,11.25);
        vista("inlet", {-.2143381063433,-.9425218834462,.2563428863731},1.83,-.106,13.15);
        vista("lake",{-.43238508084,-.83640810421,.33684510546},-.72,-.087,8.35);
        vista("mesas",{.6740821018803,-.3124075088254,.6693391280615},.84,-.18,7.08);
        vista("overlook",{.65404329659,-.33190102731,.6797566287},0,-.18,6.83);
        view.yaw=-2.47;
        updateCamera(1);
        capture("joshua");
        view.yaw=-1.04;
        updateCamera(1);
        capture("bluffs");
        view.yaw=-2.06;
        updateCamera(1);
        capture("sunrise");
        view.yaw=1.52;
        updateCamera(1);
        capture("spires");
        if (assets[18].ready) {
            Vec up=view.body.axes.y;
            auto seatFrame=orient(up,view.body.axes.x);
            view.yaw=3.14159;
            view.pitch=-.51;
            view.cameraOffset=view.body.axes.forward(view.yaw,-.055)*(-2.18);
            assets[18].half={.95,.24,.215};
            Block benchProp{1,view.body.foot+up*.203-seatFrame.z*.55,seatFrame,1,36};
            benchProp=transformed(benchProp,{},.34);
            blocks={benchProp};
            renderer->changed(blocks);
            capture("bench");
            view.self.posture=1;
            view.self.restAmount=1.;
            view.self.sitOn(nearbySeat(view.body.foot,blocks));
            if(!view.self.bench) throw std::runtime_error("No bench contact");
            view.self.forward=benchProp.axes.z;
            view.cameraOffset=view.body.axes.forward(view.yaw,-.071)*(-2.48);
            view.pitch=-.21;
            capture("bench-sit");
            view.self.posture=0;
            view.self.restAmount=0.;
            view.self.sitOn({});
            blocks.clear();
            renderer->changed(blocks);
        }
        view.yaw=3.14159;
        view.pitch = -.12;
        zoomSteps = 1;
        updateCamera(1);
        view.self.forward = view.body.axes.forward(view.yaw+2.81,-.025);
        capture("explorer");
        auto expedition=[&](const char* name,double angle,double move,double speed=0.) {
            zoomSteps=2;
            view.pitch=-.26;
            view.yaw=3.14;
            updateCamera(1);
            view.self.forward=view.body.axes.forward(view.yaw+angle,-.016);
            view.self.movement=move;
            view.self.stride=.98;
            view.self.sprint=speed;
            capture(name);
        };
        expedition("field-front",2.82,0.);
        expedition("field-back",-.36,0.);
        expedition("field-side",-1.44,0.);
        expedition("trail",1.4,1.);
        expedition("run",.56,1.,1.);
        expedition("run-front",2.42,1.,1.);
        ui.outfit=0;
        capture("base-layers");
        ui.outfit=127;
        zoomSteps=1;
        updateCamera(1);
        view.cameraOffset=view.body.axes.forward(view.yaw,-.09)*(-1.19);
        view.pitch=-.21;
        view.self.forward=view.body.axes.forward(view.yaw+2.81,-.024);
        capture("head");
        ui.outfit &= ~1;
        capture("hair");
        ui.outfit=126;
        view.self.forward=view.body.axes.forward(view.yaw+2.08,-.22);
        view.cameraOffset=view.body.axes.forward(view.yaw,-.09)*(-1.64);
        view.pitch=-.32;
        capture("profile");
        ui.flash=true;
        view.self.useLight(true,.24);
        capture("drawing");
        view.self.useLight(true,.30);
        capture("lantern");
        view.self.forward=view.body.axes.forward(view.yaw-.51,-.22);
        view.cameraOffset=view.body.axes.forward(view.yaw,-.18)*(-2.36);
        capture("pack");
        ui.outfit &= ~64;
        capture("no-pack");
        ui.outfit=126;
        localSky(19.8);
        renderer->reset(planet, view.body, {});
        view.self.forward=view.body.axes.forward(view.yaw,-.22);
        view.cameraOffset=view.body.axes.forward(view.yaw,-.34)*(-4.7);
        capture("torch");
        view.cameraOffset={};
        capture("torch-first");
        ui.flash=false;
        view.self.useLight(false,1.);
        capture("torch-off");
        view.self.movement=view.self.sprint=view.self.clock=0.;
        localSky(7.08);
        renderer->reset(planet,view.body,{});
        view.cameraOffset=view.body.axes.forward(view.yaw,.012)*(-.79);
        view.pitch=-.06;
        view.self.forward=view.body.axes.forward(view.yaw+3.01,-.025);
        ui.outfit &= ~1;
        capture("portrait");
        ui.outfit=126;
        for (int p=1;p<=3;++p) {
            const std::string name=p==1?"sit":p==2?"sleep":"kneel";
            view.self.posture=p;
            view.self.restAmount=1.;
            view.self.forward=view.body.axes.forward(view.yaw+2.80,-.025);
            view.pitch=p==2?-.39:-.26;
            view.cameraOffset=view.body.axes.forward(view.yaw,p==2?-.44:-.22)*(-2.33);
            capture(name);
            view.self.forward=view.body.axes.forward(view.yaw+1.52,-.025);
            capture(name+"-side");
            view.self.restAmount=p==2?.70:.55;
            capture(name+"-rise");
        }
        view.self.posture=0;
        view.self.restAmount=0.;
        // Optional orbit for checking the wrist and beam between stills.
        if (GetEnvironmentVariableW(L"SKYBOX_LIGHT_SEQUENCE",nullptr,0)) {
            localSky(17.88);
            renderer->reset(planet,view.body,{});
            for (int i=0; i<144; ++i) {
                double t=i/30., orbitPhase=smooth(.36,4.32,t);
                view.seconds=view.self.clock=t;
                view.yaw=3.14+2.12*orbitPhase;
                view.pitch=-.253-.086*orbitPhase;
                view.cameraOffset=view.body.axes.forward(view.yaw,-.063-.252*orbitPhase)
                                  *(-1.94-2.53*orbitPhase);
                view.self.forward=view.body.axes.forward(5.25,-.12-.197*smooth(.82,3.,t));
                ui.flash=i>=18 && i<115;
                view.self.useLight(ui.flash,1./30.);
                capture("draw-"+std::to_string(1000+i));
            }
        }
        view.cameraOffset={};
        localSky(0.);
        auto skyView=[&](Vec target) {
            auto q=view.body.axes.local(target);
            view.yaw=atan2(q.x,-q.z);
            view.pitch=asin(q.y);
        };
        Meteor meteor;
        for(int i=0;i<2600;++i) {
            view.seconds=i*.01;
            meteor=meteorAt(planet,view.body.axes.y,view.seconds);
            if (meteor.energy>.94) break;
        }
        renderer->reset(planet,view.body,{});
        skyView(meteor.head);
        capture("meteor");
        skyView(eveningPlanet(hourAt(planet,view.seconds),view.seconds));
        capture("planet");
        view.pitch=.28;
        view.yaw=-2.38;
        localSky(16.6);
        planet.weather=0;
        renderer->reset(planet,view.body,{});
        capture("stormheads");
        // A repeated span built from the actual streamed meshes, viewed
        // from the bank and then from the walking surface.
        if (assets[19].ready && assets[20].ready && assets[21].ready && assets[22].ready) {
            planet.seed=3081991;
            planet.weather=1;
            planet.radius=12750.;
            Vec bank=unit({-.40039106487028,.41851455549657,-.81518866651197});
            view.body={northFrame(bank),surface(planet,bank)};
            double heading=1.3094855;
            Frame shore=orient(bank,cross(view.body.axes.forward(heading),bank));
            Vec start=bank*(planet.radius+1.87);
            auto member=[&](int slot,double x,double y,double z) {
                blocks.push_back({uint32_t(blocks.size()+1),start+shore.world({x,y,z}),shore,1.,2*slot});
            };
            for (int i=0;i<16;++i) {
                double z=-1.-i*2.;
                member(19,0.,-.12,z);
                for(double side:{-1.,1.}) {
                    member(20,side*.94,.54,z);
                    double bed=sample(planet,unit(start+shore.world({side*.91,0,z}))).height;
                    double length=std::clamp(1.93-bed,.18,10.);
                    member(21,side*.91,-.24-length*.5,z);
                    blocks.back().stretch.y=length*.5;
                }
            }
            member(22,0.,-.36,-6.);
            blocks.back().stretch.z=6.;
            localSky(14.35);
            view.body.foot=start+shore.world({-3.45,.64,-.6});
            view.yaw=heading+.49;
            view.pitch=-.22;
            renderer->reset(planet,view.body,blocks);
            capture("bridge");
            view.body.foot=start+shore.world({0.,0.,-1.2});
            view.yaw=heading;
            view.pitch=-.19;
            capture("bridge-walk");
            view.body.foot=start+shore.world({3.15,.34,-.9});
            view.yaw=heading-.48;
            view.pitch=-.18;
            localSky(7.);
            renderer->environment(planet);
            if(visiting) { visiting->dayMinutes=planet.dayMinutes; visiting->hour=planet.hour; }
            capture("bridge-dawn");
            // Warm pier lights mark the far bank and the long span at dusk.
            for (double z : {-1.,-10.,-21.,-31.}) {
                for (double x : {-.94,.94}) {
                    member(2,x,1.11,z);
                    blocks.back().stretch={.31,.14,.31};
                    member(3,x,1.65,z);
                }
            }
            auto crossing=[&](const char* name, Vec eye, Vec focus, double hour) {
                view.body.foot=start+shore.world(eye)-bank*1.68;
                skyView(unit(shore.world(focus-eye)));
                localSky(hour);
                renderer->reset(planet,view.body,blocks);
                capture(name);
            };
            crossing("bridge-dusk",{4.54,2.34,1.95},{0.,.43,-6.95},18.08);
            crossing("lanterns",{-6.8,2.02,-1.8},{0.,.13,-9.8},18.33);
            crossing("river",{10.1,1.94,-3.02},{0.,.33,-11.5},18.49);
            crossing("lit-span",{.36,1.38,.23},{0.,.74,-11.7},18.29);
        }
        if (assets[22].ready) {
            lodgings();
#include "harbour.inl"
        }
    }

public:
    int run(HINSTANCE instance, int argc, wchar_t** argv, bool hidden) {
        if (hidden && argc == 3 && GetEnvironmentVariableW(L"SKYBOX_WIDE_GALLERY", nullptr, 0)) {
            win.w = 2304;
            win.h = 1296;
        }
        if (hidden && argc == 3 && fs::exists(fs::path(argv[2])/"city.plan")) {
            // The city gallery switches between portrait and landscape views.
            // Allocate a drawable large enough for both before creating WGL.
            win.w = 1920;
            win.h = 1280;
        }
        if (hidden && argc==3 && fs::exists(fs::path(argv[2])/"basin.plan")) {
            win.w=2400;
            win.h=1514;
        }
        if (hidden && argc==4 && (fs::exists(fs::path(argv[3])/"drive.probe") ||
                                 fs::exists(fs::path(argv[3])/"landscape.probe") ||
                                 fs::exists(fs::path(argv[3])/"biomes.probe") ||
                                 fs::exists(fs::path(argv[3])/"tour.probe"))) {
            win.w=1600;
            win.h=900;
        }
        win.open(instance, callback, this, hidden);
        const bool forceVR=!hidden && argc>1 && std::wstring(argv[1])==L"--vr";
        if (forceVR) {
            ++argv;
            --argc;
        }
        renderer = std::make_unique<Renderer>();
        if (!hidden || argc == 4)
            sound.start(hidden);
        if (hidden) {
            if (argc == 4)
                probe(std::stoi(argv[2]), argv[3]);
            else
                gallery(argv[2]);
            return 0;
        }
        profile = profileSlot.acquire();
        loadProfile();
        renderer->setVegetation({ui.groundDensity,ui.treeVisibility});
        outputFallback = audioDevices[1]!="Default" && !sound.selectOutput(audioDevices[1]);
        if (preferFullscreen && !win.full) win.fullscreen();
        menu();
        ui.address = initialAddress(argc, argv);
        if (forceVR || preferVR) startVR();
        double previous = now();
        while (!quit) {
            MSG msg;
            while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_QUIT)
                    quit = true;
                TranslateMessage(&msg);
                DispatchMessage(&msg);
            }
            if (quit)
                break;
            handleVR();
            double t = now(), dt = std::clamp(t - previous, 0., .12);
            previous = t;
            if (saveViewAt && t>=saveViewAt && !saveProfile())
                reportFailure("Could not save the player profile.");
            network();
            trackHead(dt);
            if (quit) break;
            simulate(dt);
            updateHandCursor();
            if (presenting || !IsIconic(win.hwnd)) {
                fs::path photo;
                if (snap!=Photo::Off) {
                    fs::create_directories(home() / "photos");
                    auto name = std::to_string(std::chrono::system_clock::now().time_since_epoch().count()) + ".png";
                    photo = home() / "photos" / name;
                }
                const bool clean=snap==Photo::Scene && !presenting;
                draw(clean ? &photo : nullptr);
                if (presenting) {
                    try { headset->end(); }
                    catch (const std::exception& e) { vrFailure(e.what()); }
                }
                if (snap!=Photo::Off) {
                    snap = Photo::Off;
                    if (!clean) renderer->ui.screenshot(win.w, win.h, photo);
                    message("Photo saved to photos", 3);
                }
                if (!IsIconic(win.hwnd)) SwapBuffers(win.dc);
            }
            if (headset && !presenting) std::this_thread::sleep_for(std::chrono::milliseconds(16));
            else if (!headset && ((ui.page != Page::Play && !ui.buildMode()) || IsIconic(win.hwnd)))
                std::this_thread::sleep_for(std::chrono::milliseconds(24));
        }
        if (saveViewAt) saveProfile();
        return 0;
    }
};
} // namespace skybox

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    SetProcessDPIAware();
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    bool hidden = (argc == 3 && std::wstring(argv[1]) == L"--gallery") ||
                  (argc == 4 && std::wstring(argv[1]) == L"--probe");
    int status = 1;
    try {
        skybox::Network network;
        skybox::Game game;
        status = game.run(instance, argc, argv, hidden);
    } catch (const std::exception& e) {
        std::ofstream(skybox::home() / "client.log") << e.what() << '\n';
        if (!hidden)
            MessageBoxA(nullptr, e.what(), "Skybox", MB_OK | MB_ICONERROR);
    }
    LocalFree(argv);
    return status;
}
