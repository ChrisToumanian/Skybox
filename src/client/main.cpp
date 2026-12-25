#include "renderer.hpp"
#include "visuals.hpp"
#include "sound.hpp"
#include <windowsx.h>
#include <shellapi.h>
#include <chrono>
#include <deque>
#include <map>
#include <fstream>
#include <sstream>
#include <thread>
#include <memory>
#include <stdexcept>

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
        AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
        hwnd = CreateWindow(wc.lpszClassName, L"Skybox", WS_OVERLAPPEDWINDOW, (sw - w) / 2,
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
    fs::path acquire() {
        for (int i = 1; i <= 64; ++i) {
            std::string name = i == 1 ? "profile" : "profile-" + std::to_string(i);
            auto guard = home() / (name + ".lock");
            lock = CreateFileW(guard.c_str(), GENERIC_WRITE | DELETE, 0, nullptr, OPEN_ALWAYS,
                               FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_TEMPORARY |
                                   FILE_FLAG_DELETE_ON_CLOSE, nullptr);
            if (lock != INVALID_HANDLE_VALUE)
                return home() / (name + ".txt");
            auto error = GetLastError();
            if (error != ERROR_SHARING_VIOLATION && error != ERROR_ACCESS_DENIED)
                break;
        }
        throw std::runtime_error("Cannot reserve a player profile. Check that world is writable.");
    }
    ~ProfileSlot() {
        if (lock != INVALID_HANDLE_VALUE)
            CloseHandle(lock);
    }
};

class Game {
    Window win;
    Sound sound;
    std::unique_ptr<Renderer> renderer;
    Planet planet;
    Blocks blocks;
    View view;
    Vec previousFoot;
    UiState ui;
    Visuals visuals;
    std::string sessionName;
    std::unique_ptr<Channel> net;
    std::future<std::unique_ptr<Channel>> connecting;
    bool keys[256]{}, quit = false, snap = false, welcome = false, testing = false;
    double elapsed = 0, packetTime = 0, pingTime = 0, notice = 0;
    double epoch = now(), lastLook = 0;
    bool showPlayers = true, jump = false, checkFloor = true;
    struct Remote {
        Visitor shown, target;
        double received = 0;
    };
    std::map<uint32_t, Remote> nearby;
    double cell = 1, reach = 7;
    uint32_t sequence = 0;
    std::deque<Motion> pending;
    double pickYaw = 0, pickPitch = 0;
    bool turning = false, alt = false, scrolling = false;
    int wheel = 0;
    uint32_t continueId = 0;
    void clearPreview() {
        view.hit = {};
        view.fade = 0;
    }
    void clearInput() {
        std::fill_n(keys, 256, false);
        win.capture(false);
        ui.looking = alt = false;
        wheel = 0;
        continueId = 0;
        jump = false;
        drop();
        clearPreview();
        ui.hover = 0;
    }
    void play() {
        clearInput();
        ui.page = Page::Play;
        ui.tool = false;
        ui.mode = 0;
        ui.equipment = false;
        if (testing)
            return;
        if (GetForegroundWindow() == win.hwnd)
            win.capture(true);
        else
            ui.page = Page::Paused;
    }
    ProfileSlot profileSlot;
    fs::path profile;
    void loadProfile() {
        std::ifstream file(profile);
        std::string option;
        if (!std::getline(file, ui.player) || (!ui.player.empty() && !validName(ui.player))) {
            if (!ui.player.empty() || !fs::exists(profile))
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

        if (file >> value && value >= 0 && value < 64)
            ui.outfit = value;
        if (file >> value && (value == 0 || value == 1))
            ui.hasFlashlight = value != 0;
        KeySet loaded{};
        for (size_t i = 0; i < loaded.size(); ++i) {
            // Older profiles predate the flight binding.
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
        ui.bindings = loaded;
    }
    bool saveProfile() {
        std::ofstream file(profile);
        file << ui.player << '\n' << (ui.showTags ? "show_names" : "hide_names") << '\n';
        file << ui.aa;
        for (auto index : ui.hands)
            file << ' ' << index;
        file << ' ' << ui.outfit << ' ' << ui.hasFlashlight;
        for (auto code : ui.bindings)
            file << ' ' << code;
        file << '\n';
        file.close();
        return bool(file);
    }
    void menu(const std::string& problem = "") {
        clearInput();
        SetWindowTextW(win.hwnd, L"Skybox");
        net.reset();
        blocks.clear();
        pending.clear();
        sequence = 0;
        view = {};
        planet = {};
        epoch = now();
        nearby.clear();
        renderer->model.clear();
        renderer->furniture.clear();
        assets = {};
        visuals = {};
        auto hands = ui.hands;
        bool flashlight = ui.hasFlashlight;
        auto bindings = ui.bindings;
        int outfit = ui.outfit;
        int aa = ui.aa;
        bool showTags = ui.showTags;
        auto player = ui.player;
        auto address = ui.address;
        ui = {};
        ui.hands = hands;
        ui.hasFlashlight = flashlight;
        ui.outfit = outfit;
        ui.bindings = bindings;
        ui.aa = aa;
        ui.address = address;
        ui.player = player;
        ui.showTags = showTags;
        ui.message = problem;
        planet.weather = 1;
        view.body = destination(planet, Region::Island);
        view.pitch = -.092;
        view.yaw = -.012;
        renderer->reset(planet, view.body, blocks);
    }
    void connect(bool retry = false) {
        if (connecting.valid())
            return;
        clearInput();
        ui.editing = false;
        ui.naming = false;
        ui.selectAll = false;
        ui.message.clear();
        ui.page = Page::Connecting;
        welcome = false;
        connecting = std::async(std::launch::async, [address = ui.address, retry]() {
            auto channel = std::make_unique<Channel>();
            auto colon = address.find(':');
            std::string host = address.substr(0, colon);
            std::string portStr = colon == std::string::npos ? "25565" : address.substr(colon + 1);
            if (host.empty() || portStr.empty() || portStr.size() > 5 ||
                portStr.find_first_not_of("0123456789") != std::string::npos)
                throw std::runtime_error(
                    "Enter a hostname or IPv4 address, optionally followed by :port.");
            int port = std::stoi(portStr);
            if (port < 1 || port > 65535)
                throw std::runtime_error("Enter a port from 1 to 65535.");
            for (int i = 0;; i++) {
                try {
                    channel->connectTo(host, port);
                    break;
                } catch (const std::exception&) {
                    if (!retry || i >= 2)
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
    void assetChanged(int slot) {
        renderer->ui.cached.clear();
        ui.scroll = std::min(ui.scroll, ui.overflow());
        if (ui.tool && ui.material == slot && !assets[slot].ready) {
            ui.tool = false;
            clearPreview();
        }
        if (ui.inWorld)
            renderer->changed(blocks);
    }
    bool receive(const std::string& line) {
        std::istringstream data(line);
        std::string key;
        data >> key;
        if (key == "WELCOME" && !welcome) {
            Vec foot, east;
            int version;
            if (!(data >> version >> planet.seed >> planet.radius >> planet.walk >> planet.sprint >>
                  foot >> east >> ui.plugin) ||
                version != protocol || !(planet.radius >= 4000 && planet.radius <= 500000) ||
                !(planet.walk >= .5 && planet.sprint >= planet.walk && planet.sprint <= 20) ||
                !(fabs(foot.length() - planet.radius) < 500) || fabs(east.length() - 1) > .001 ||
                fabs(dot(east, unit(foot))) > .001)
                return false;
            if (ui.plugin) {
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
            view = {};
            view.body = {orient(unit(foot), east), foot};
            welcome = true;
        } else if (!welcome)
            return false;
        else if (key == "WORLD" && ui.page == Page::Connecting) {
            double seconds;
            Vec tint;
            if (!(data >> planet.ocean >> planet.hour >> planet.dayMinutes >> planet.weather >>
                  planet.avatars >> seconds >> tint) ||
                !(planet.hour >= 0 && planet.hour <= 24 && planet.dayMinutes >= 0 &&
                  planet.dayMinutes <= 1440 && planet.weather >= 0 && planet.weather <= 5 &&
                  seconds >= 0 && seconds < 1e9 && std::min({tint.x, tint.y, tint.z}) >= 0 &&
                  std::max({tint.x, tint.y, tint.z}) <= 255))
                return false;
            epoch = now() - seconds;
            view.seconds = seconds;
            planet.tile = tint / 255;
            std::string capability;
            ui.canEdit = bool(data >> capability) && capability == "EDIT";
            ui.canWear = bool(data >> capability) && capability == "WEAR";
            ui.canWood = bool(data >> capability) && capability == "WOOD";
            if (data >> capability && capability == "FLY")
                if (!(data >> ui.admin))
                    return false;
            ui.canFurnish = bool(data >> capability) && capability == "FURNITURE";
            if (!(data >> sessionName) || !validName(sessionName))
                return false;
            if (!ui.canFurnish)
                for (auto& item : ui.hands)
                    if (item > 6)
                        item = -1;
        } else if (key == "ASSET") {
            int slot;
            if (!visuals.announce(*net, renderer->furniture, data, slot))
                return false;
            assetChanged(slot);
        } else if (key == "CHUNK") {
            return visuals.begin(data);
        } else if (key == "TRI" && ui.page == Page::Connecting) {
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
            if (!(data >> name) || !validName(name) || ui.marks.size() >= 32)
                return false;
            ui.marks.push_back(name);
        } else if (key == "NOTE") {
            continueId = 0;
            message(line.substr(5, 80), 4);
        } else if (key == "FLIGHT") {
            bool allowed = false, enabled = false;
            if (!(data >> allowed >> enabled) || (enabled && !allowed))
                return false;
            if (ui.flying != enabled) {
                view.body.velocity = {};
                jump = false;
                checkFloor = true;
                message(enabled ? "Flying" : "Flight off", 1.35);
            }
            ui.admin = allowed;
            ui.flying = enabled;
        } else if (key == "PONG") {
            double t;
            if (!(data >> t) || !(t >= 0 && t < 1e9))
                return false;
            double estimate = now() - t - (now() - pingTime) * .5;
            if (fabs(estimate - epoch) > .1)
                epoch = estimate;
        } else if (key == "VISITOR") {
            Visitor other;
            if (!(data >> other.id >> other.foot >> other.forward >> other.stride >> other.name) ||
                !validName(other.name) || !other.id ||
                !(fabs(other.foot.length() - planet.radius) < 500 &&
                  fabs(other.forward.length() - 1) < .01 && fabs(other.stride) < 7))
                return false;
            int gear;
            if (data >> gear && gear >= 0 && gear < 64)
                other.outfit = gear;
            if (nearby.size() < 64 || nearby.count(other.id)) {
                auto& player = nearby[other.id];
                if ((other.foot - player.shown.foot).length2() > 9.)
                    player.shown = other;
                player.shown.name = other.name;
                player.shown.outfit = other.outfit;
                player.target = other;
                player.received = now();
            }
        } else if (key == "ARRIVE") {
            Vec foot, east;
            std::string name;
            if (!(data >> foot >> east >> name) || !validName(name) ||
                !(fabs(foot.length() - planet.radius) < 500 && fabs(east.length() - 1) < .001 &&
                  fabs(dot(unit(foot), east)) < .001))
                return false;
            view.body = {orient(unit(foot), east), foot};
            previousFoot = foot;
            elapsed = 0;
            pending.clear();
            nearby.clear();
            view.visitors.clear();
            view.yaw = 0;
            view.pitch = -.125;
            view.fade = 0;
            view.hit = {};
            renderer->reset(planet, view.body, blocks);
            checkFloor = true;
            message(name, 3);
        } else if (key == "BLOCK") {
            Block b;
            if (!(data >> b))
                return false;
            data >> std::ws;
            if (!data.eof() && (!(data >> b.paint) || b.paint >= std::size(paints)))
                return false;
            auto it = std::find_if(blocks.begin(), blocks.end(), [&](auto& o) { return o.id == b.id; });
            if (it != blocks.end()) {
                if (ui.page == Page::Edit && b.id == ui.edit.source.id)
                    endPreview();
                if (b.furniture() && b.finish != it->finish && ui.buildMode())
                    message(materialName(b.finish / 2) +
                                (b.finish % 2 ? "   Glow off" : "   Glow on"),
                            1.6);
                *it = b;
                if (continueId == b.id) {
                    continueId = 0;
                    if (ui.page == Page::Inventory && !ui.tool && ui.category == 0) {
                        auto v = view.body.axes.local(unit(b.center - view.body.eye()));
                        auto yaw = atan2(v.x, -v.z), pitch = asin(std::clamp(v.y, -1., 1.));
                        if (aim(view.body, yaw, pitch, planet, blocks, cell, reach).target == b.id)
                            selectObject(b, yaw, pitch);
                    }
                }
                checkFloor = true;
            } else if (blocks.size() < 16384) {
                if (ui.inWorld)
                    sound.edit(true, (b.center - view.body.eye()).length());
                blocks.push_back(b);
            } else
                return false;
            if (ui.page != Page::Connecting)
                renderer->changed(blocks);
        } else if (key == "DELETE") {
            checkFloor = true;
            uint32_t id;
            if (!(data >> id))
                return false;
            if (ui.page == Page::Edit && id == ui.edit.source.id)
                endPreview();
            if (continueId == id)
                continueId = 0;
            for (auto& o : blocks)
                if (o.id == id)
                    sound.edit(false, (o.center - view.body.eye()).length());
            blocks.erase(
                std::remove_if(blocks.begin(), blocks.end(), [&](auto& b) { return b.id == id; }),
                blocks.end());
            renderer->changed(blocks);
        } else if (key == "READY" && ui.page == Page::Connecting) {
            previousFoot = view.body.foot;
            elapsed = 0;
            renderer->reset(planet, view.body, blocks);
            checkFloor = true;
            ui.hasModel = !renderer->model.empty();
            ui.inWorld = true;
            std::wstring title = L"Skybox  |  ";
            title += std::wstring(sessionName.begin(), sessionName.end());
            SetWindowTextW(win.hwnd, title.c_str());
            if (ui.canWear)
                net->sendLine("WEAR", ui.outfit);
            play();
            if (saveProfile())
                message(keyName(ui.physical('E')) + "   Inventory      " + keyName(ui.physical(VK_TAB)) +
                            "   Map      F1   Controls",
                        5);
            else
                message("Could not save the player profile.", 6);
        } else if (key == "POSE") {
            Vec foot, east;
            uint32_t ack;
            if (!(data >> ack >> foot >> east) || ack > sequence ||
                !(fabs(foot.length() - planet.radius) < 500) || fabs(east.length() - 1) > .001 ||
                fabs(dot(east, unit(foot))) > .001)
                return false;
            Vec velocity;
            if (!(data >> velocity) || !(velocity.length() < 30))
                return false;
            while (!pending.empty() && pending.front().seq <= ack)
                pending.pop_front();
            view.body = {orient(unit(foot), east), foot, velocity};
            for (auto& input : pending)
                move(view.body, input, planet, blocks);
        } else if (key == "ERROR") {
            message("Server could not save the world.", 4);
        } else
            return false;
        return true;
    }
    void network() {
        if (connecting.valid() &&
            connecting.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            try {
                net = connecting.get();
                net->sendLine("HELLO", protocol, ui.player);
                packetTime = pingTime = now();
            } catch (const std::exception& e) {
                menu(e.what());
                return;
            }
        }
        if (!net)
            return;
        if (!net->pump() || now() - packetTime > 12) {
            menu("Connection lost. Check that the server is running.");
            return;
        }
        std::string line;
        for (;;) {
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
            if (!receive(line)) {
                menu("Incompatible server response.");
                return;
            }
        }
        if (now() - pingTime > 3) {
            net->sendLine("PING");
            pingTime = now();
        }
    }
    void simulate(double dt) {
        view.seconds = now() - epoch;
        sound.ambience(dt, ui.page == Page::Play || ui.buildMode(),
                       planet.ocean && view.body.eye().length() < planet.radius);
        view.visitors.clear();
        ui.overlap.clear();
        int overlapping = 0;
        for (auto i = nearby.begin(); i != nearby.end();) {
            auto& remote = i->second;
            if (now() - remote.received > .7)
                i = nearby.erase(i);
            else {
                auto& sample = remote.shown;
                auto& dest = remote.target;
                double weight = 1. - exp(-dt * 18.);
                sample.foot = sample.foot + (dest.foot - sample.foot) * weight;
                sample.forward = unit(sample.forward + (dest.forward - sample.forward) * weight);
                sample.stride += remainder(dest.stride - sample.stride, 6.283185307) * weight;
                if (planet.avatars && showPlayers) {
                    if ((sample.foot - view.body.foot).length2() > .32)
                        view.visitors.push_back(sample);
                    else if (ui.showTags && ++overlapping == 1)
                        ui.overlap = sample.name + " is here";
                }
                ++i;
            }
        }
        // Shared destinations put travelers at the same point, inside the camera.
        if (overlapping > 1)
            ui.overlap = std::to_string(overlapping) + " other players here";
        if (notice < now() && ui.buildMode())
            ui.message.clear();
        if (ui.page != Page::Play && ui.page != Page::Inventory) {
            view.fade = 0;
            return;
        }
        if (notice < now())
            ui.message.clear();
        if (planet.avatars && now() - lastLook > .25) {
            net->sendLine("LOOK", view.yaw);
            lastLook = now();
        }
        bool swimming = view.body.swimming(planet);
        elapsed += dt;
        while (elapsed >= tick) {
            elapsed -= tick;
            previousFoot = view.body.foot;
            Motion m;
            m.forward = keys[ui.physical('W')] - keys[ui.physical('S')];
            m.strafe = keys[ui.physical('D')] - keys[ui.physical('A')];
            m.sprint = keys[ui.physical(VK_SHIFT)];
            m.flying = ui.flying;
            m.vertical = ui.flying ? keys[ui.physical(VK_SPACE)] - keys[ui.physical(VK_SHIFT)]
                         : view.body.swimming(planet)
                             ? keys[ui.physical(VK_SPACE)] - keys[ui.physical(VK_CONTROL)]
                             : int(jump);
            jump = false;
            m.pitch = view.pitch;
            if (!m.forward && !m.strafe && !m.vertical && !view.body.swimming(planet) && !checkFloor &&
                view.body.velocity.length2() == 0)
                continue;
            checkFloor = false;
            m.seq = ++sequence;
            m.yaw = view.yaw;
            Body before = view.body;
            move(view.body, m, planet, blocks);
            if (!ui.flying)
                sound.movement(before, view.body, planet, blocks, m.sprint != 0);
            pending.push_back(m);
            net->sendLine("MOVE", m.seq, m.yaw, m.forward, m.strafe, m.sprint, m.vertical, m.pitch);
        }
        if (!ui.flying && !swimming && view.body.swimming(planet))
            message(keyName(ui.physical(VK_SPACE)) + "   Rise      " + keyName(ui.physical(VK_CONTROL)) +
                        "   Dive",
                    3);
        if (!canPoint() || !ui.tool) {
            clearPreview();
            return;
        }
        auto [yaw, pitch] = pointerAim();
        Hit current = aim(view.body, yaw, pitch, planet, blocks, cell, reach, ui.material);
        bool active = current.valid && (current.canPlace || current.target);
        if (active) {
            if (ui.material == 2)
                current.preview.paint = woodPaint(ui.wood);
            view.hit = current;
        }
        view.fade = std::clamp(view.fade + dt * (active ? 6. : -4.7), 0., 1.);
    }
    void draw() {
        if (ui.page == Page::Edit) {
            auto& e = ui.edit;
            if (e.handle < 0)
                e.project(win.w, win.h, view.body, view.yaw, view.pitch);
            if (renderer->editing.id != e.preview.id || renderer->editing.paint != e.preview.paint ||
                renderer->editing.finish != e.preview.finish ||
                (renderer->editing.center - e.preview.center).length2() > 1.e-14 ||
                (renderer->editing.axes.x - e.preview.axes.x).length2() > 1.e-14) {
                renderer->editing = e.preview;
                renderer->changed(blocks);
            }
        }
        // Interpolate fixed physics steps on high-refresh displays. Keep the
        // mouse orientation immediate and use the predicted pose for actions.
        View shown = view;
        if (ui.page == Page::Play && (previousFoot - view.body.foot).length2() < .25)
            shown.body.foot = previousFoot + (view.body.foot - previousFoot) * (elapsed / tick);
        renderer->draw(shown, blocks, win.w, win.h, ui);
    }
    // A single gate for picking, previews and every world action.
    bool canPoint() const {
        return ui.page == Page::Inventory && ui.category == 0 && ui.drag < 0 && ui.plugin && net &&
               !turning && ui.mx >= 0 && ui.my >= 0 && ui.mx < win.w && ui.my < win.h &&
               hitButton(win.w, win.h, ui.mx, ui.my, ui) == None;
    }
    std::pair<double, double> pointerAim() const {
        const auto& axes = view.body.axes;
        Vec f = axes.forward(view.yaw, view.pitch);
        Vec r = axes.world({cos(view.yaw), 0, sin(view.yaw)});
        Vec u = cross(r, f);
        Vec ray = axes.local(unit(f + r * ((2 * ui.mx - win.w) * viewScale / win.h) +
                                  u * ((win.h - 2 * ui.my) * viewScale / win.h)));
        return {atan2(ray.x, -ray.z), asin(std::clamp(ray.y, -1., 1.))};
    }
    void action(int key) {
        if (!canPoint() || (!ui.tool && key == 0))
            return;
        auto [yaw, pitch] = pointerAim();
        if (key == 0 && ui.material == 2 && ui.canWood)
            net->sendLine("ACT", key, yaw, pitch, ui.material, ui.wood);
        else
            net->sendLine("ACT", key, yaw, pitch, ui.material);
    }
    void settings(bool apply) {
        bool rejoin = apply && ui.inWorld && ui.player != ui.draft;
        clearInput();
        ui.naming = ui.editing = ui.selectAll = false;
        ui.page = ui.inWorld ? Page::Paused : Page::Welcome;
        if (!apply)
            return;
        ui.player = ui.draft;
        ui.showTags = ui.draftTags;
        ui.aa = ui.draftAA;
        ui.bindings = ui.draftKeys;
        ui.message.clear();
        if (rejoin) {
            // The server keys saved positions by username. Rejoin with the
            // selected profile and only write it after the server accepts it.
            menu();
            connect(true);
        } else if (!saveProfile()) {
            message("Could not save the player profile.", 6);
        }
    }
    void beginEdit() {
        if (!canPoint() || ui.tool)
            return;
        auto ray = pointerAim();
        pickYaw = ray.first;
        pickPitch = ray.second;
        auto hit = aim(view.body, pickYaw, pickPitch, planet, blocks, cell, reach);
        if (!hit.target)
            return;
        if (!ui.canEdit) {
            message("Update the server to edit objects.", 3);
            return;
        }
        for (const auto& object : blocks)
            if (object.id == hit.target) {
                selectObject(object, pickYaw, pickPitch);
                if (!alt)
                    aimLock(true);
                break;
            }
    }
    void selectObject(const Block& b, double yaw, double pitch) {
        continueId = 0;
        pickYaw = yaw;
        pickPitch = pitch;
        clearPreview();
        jump = false;
        ui.page = Page::Edit;
        ui.edit = {};
        ui.edit.preview = ui.edit.source = b;
        projectEdit();
    }
    void projectEdit() {
        auto& e = ui.edit;
        e.project(win.w, win.h, view.body, view.yaw, view.pitch);
        e.valid = canFit(e.preview, blocks, planet) && !e.preview.overlaps(view.body.foot) &&
                  (e.preview.center - view.body.eye()).length() <= reach + .5 * e.source.size;
        if (e.valid) {
            e.savedOffset = e.offset;
            e.savedRotation = e.rotation;
        }
    }
    void endPreview() {
        drop();
        renderer->editing = {};
        renderer->changed(blocks);
        ui.edit = {};
        ui.page = Page::Inventory;
        if (ui.looking)
            pointer(win.w / 2, win.h / 2);
    }
    void saveEdit(bool keepSelection = false) {
        if (!keepSelection)
            continueId = 0;
        if (ui.page != Page::Edit)
            return;
        const auto& e = ui.edit;
        // Keep the last valid pose if the drag ended inside an obstruction.
        bool changed = e.savedOffset.length2() > 1.e-12 || fabs(e.savedRotation) > 1.e-7 ||
                       e.preview.paint != e.source.paint || e.preview.finish != e.source.finish;
        if (!changed && keepSelection && e.valid) {
            drop();
            return;
        }
        if (changed) {
            if (keepSelection)
                continueId = e.source.id;
            if (e.preview.finish != e.source.finish)
                net->sendLine("EDIT", e.source.id, e.source.center, e.source.axes.x, e.savedOffset,
                              e.savedRotation, pickYaw, pickPitch, e.preview.paint,
                              1 - e.preview.finish % 2);
            else
                net->sendLine("EDIT", e.source.id, e.source.center, e.source.axes.x, e.savedOffset,
                              e.savedRotation, pickYaw, pickPitch, e.preview.paint);
        }
        endPreview();
    }
    void aimLock(bool lock) {
        if (!ui.buildMode())
            return;
        ui.looking = lock;
        if (!testing)
            win.capture(lock);
        if (lock) {
            ui.mx = win.w / 2;
            ui.my = win.h / 2;
            ui.hover = hitButton(win.w, win.h, ui.mx, ui.my, ui);
        } else if (!testing) {
            POINT mouse{};
            GetCursorPos(&mouse);
            ScreenToClient(win.hwnd, &mouse);
            pointer(mouse.x, mouse.y);
        }
    }
    void mouseDelta(int x, int y) {
        if (ui.looking && ui.edit.handle >= 0) {
            pointer(ui.mx + x, ui.my + y);
            return;
        }
        view.yaw = remainder(view.yaw + x * .00195, 6.28318530718);
        view.pitch = std::clamp(view.pitch - y * .00195, -1.553, 1.553);
        if (ui.looking) {
            if (ui.page == Page::Edit)
                ui.edit.project(win.w, win.h, view.body, view.yaw, view.pitch);
            pointer(win.w / 2, win.h / 2);
        }
    }
    void openInventory(bool building) {
        panel(Page::Inventory);
        if (building)
            ui.category = 0;
        ui.scroll = 0;
        ui.mode = 0;
        ui.tool = false;
        ui.message.clear();
        if (!testing) {
            POINT p{win.w / 2, win.h / 2};
            ClientToScreen(win.hwnd, &p);
            SetCursorPos(p.x, p.y);
        }
        pointer(win.w / 2, win.h / 2);
    }
    void centerMap() {
        auto n = view.body.axes.y;
        ui.playerX = ui.mapX = .5 + atan2(n.z, n.x) / 6.283185307179586;
        ui.playerY = ui.mapY = acos(std::clamp(n.y, -1., 1.)) / 3.141592653589793;
        panMap(ui, win.w, win.h, 0, 0);
    }
    void panel(Page page) {
        clearInput();
        ui.page = page;
        if (page == Page::Map)
            ui.equipment = false;
        ui.hover = hitButton(win.w, win.h, ui.mx, ui.my, ui);
        if (page == Page::Map) {
            renderer->ui.prepareMap(planet);
            ui.mapZoom = std::clamp(planet.radius / 3400., 2., 128.);
            centerMap();
        }
    }
    void pointer(int x, int y) {
        if (ui.page == Page::Edit && ui.edit.handle >= 0) {
            ui.edit.drag(x, y);
            projectEdit();
        }
        if (turning) {
            view.yaw = remainder(view.yaw + (x - ui.mx) * .004, 6.28318530718);
            view.pitch = std::clamp(view.pitch - (y - ui.my) * .004, -1.553, 1.553);
        }
        if (scrolling)
            scrollList(ui, win.w, win.h, y);
        if (ui.panning)
            panMap(ui, win.w, win.h, x - ui.mx, y - ui.my);
        ui.mx = x;
        ui.my = y;
        ui.hover = hitButton(win.w, win.h, x, y, ui);
    }
    void closeInventory() {
        saveEdit();
        ui.tool = false;
        ui.mode = 0;
        if (ui.equipment)
            panel(Page::Player);
        else
            play();
    }
    void toggleEquipment() {
        ui.equipment = !ui.equipment;
        if (ui.equipment && ui.looking)
            aimLock(false);
        if (ui.page == Page::Play)
            panel(Page::Player);
        else if (ui.page == Page::Player)
            play();
        else {
            drop();
            clearPreview();
            ui.hover = hitButton(win.w, win.h, ui.mx, ui.my, ui);
        }
    }
    void drop() {
        ui.origin = ui.drag = -1;
        ui.edit.handle = -1;
        ui.panning = turning = scrolling = false;
        if (GetCapture() == win.hwnd)
            ReleaseCapture();
    }
    void setEquipped(int slot, int item) {
        if (isHand(slot)) {
            ui.hands[slot - Hand] = item;
        } else if (slot == Accessory) {
            ui.hasFlashlight = item == flashlightItem;
            if (!ui.hasFlashlight)
                ui.flash = false;
        } else if (isGarment(slot)) {
            int bit = 1 << (slot - Garment);
            ui.outfit = item > 0 ? ui.outfit | bit : ui.outfit & ~bit;
            if (ui.canWear)
                net->sendLine("WEAR", ui.outfit);
        } else
            return;
        saveProfile();
    }
    void releaseItem() {
        const int id = ui.hover, item = ui.drag;
        if (ui.dragging()) {
            if (ui.equipment && accepts(id, item)) {
                if (isHand(id) && isHand(ui.origin)) {
                    std::swap(ui.hands[id - Hand], ui.hands[ui.origin - Hand]);
                    saveProfile();
                } else
                    setEquipped(id, item);
            } else if (ui.origin >= 0 && ui.buildMode() &&
                       (id == PanelBody || isItem(id) || (id >= BuildingTab && id <= ClothingTab))) {
                setEquipped(ui.origin, -1);
                button(item < flashlightItem    ? BuildingTab
                       : item == flashlightItem ? EquipmentTab
                                                : ClothingTab);
            }
        } else if (ui.origin == Accessory) {
            button(Accessory);
        } else if (isGarment(ui.origin)) {
            setEquipped(ui.origin, -1);
        } else if (ui.buildMode() && (isHand(ui.origin) || id == Item + item)) {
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
    void button(int id) {
        if (ui.equipment) {
            if (id == ClosePlayer) {
                toggleEquipment();
                return;
            }
            if (isGarment(id)) {
                int item = firstClothing + id - Garment;
                setEquipped(id, holds(ui, item) ? -1 : item);
                return;
            }
            if (id == Accessory) {
                if (ui.hasFlashlight)
                    ui.flash = !ui.flash;
                return;
            }
            if (ui.page == Page::Player)
                return;
        }
        if (ui.buildMode()) {
            if (id == ClosePanel) {
                closeInventory();
            } else if (id == ScrollTrack) {
                scrolling = true;
                scrollList(ui, win.w, win.h, ui.my);
                if (!testing)
                    SetCapture(win.hwnd);
            } else if (ui.showPalette() && id >= Swatch && id < Swatch + ui.colors()) {
                unsigned choice = id - Swatch;
                if (ui.page == Page::Edit)
                    ui.edit.preview.paint = ui.woodPalette() ? woodPaint(choice) : choice;
                else
                    ui.wood = choice;
            } else if (id >= Control && id < Control + 4 && ui.plugin) {
                if (ui.mode != id - Control)
                    saveEdit(true);
                if (ui.category != 0)
                    ui.scroll = 0;
                ui.category = 0;
                ui.mode = id - Control;
                if (!alt)
                    aimLock(true);
                ui.tool = false;

                clearPreview();
            } else if (id >= BuildingTab && id <= ClothingTab) {
                if (id != BuildingTab)
                    saveEdit();
                if (ui.category != id - BuildingTab) {
                    ui.scroll = 0;
                    ui.tool = false;
                }
                ui.category = id - BuildingTab;
                clearPreview();
            } else if (isItem(id) && id - Item >= flashlightItem) {
                int item = id - Item;
                int slot = item == flashlightItem ? Accessory : Garment + item - firstClothing;
                setEquipped(slot, holds(ui, item) ? -1 : item);
            } else if (isItem(id) && ui.plugin) {
                saveEdit();
                ui.category = 0;
                ui.material = id - Item - 1;
                ui.tool = ui.available(ui.material);
                if (!alt)
                    aimLock(true);
                clearPreview();
            } else if (ui.page == Page::Edit) {
                if (id >= Axis && id < Axis + 5) {
                    ui.edit.start(id - Axis, ui.mx, ui.my);
                    if (!testing)
                        SetCapture(win.hwnd);
                } else if (id == None && ui.looking && ui.mode == 3)
                    cycleColor();
                else if (id == None && ui.looking) {
                    saveEdit();
                    beginEdit();
                }
            } else if (id == None && canPoint()) {
                if (ui.tool)
                    action(0);
                else
                    beginEdit();
            }
            return;
        }
        if (ui.page == Page::Map) {
            if (id == ClosePanel)
                play();
            if (id == MapView) {
                ui.panning = true;
                if (!testing)
                    SetCapture(win.hwnd);
            }
            if (id == Recenter)
                centerMap();
            if (id == ZoomIn || id == ZoomOut) {
                ui.mapZoom = std::clamp(ui.mapZoom * (id == ZoomIn ? 1.5 : 1. / 1.5), 1., 256.);
                panMap(ui, win.w, win.h, 0, 0);
            }
            return;
        }
        if (ui.page == Page::Play)
            return;
        if (ui.page == Page::Travel)
            return;
        if (id == OpenSettings) {
            clearInput();
            ui.page = Page::Settings;
            ui.draft = ui.player;
            ui.draftTags = ui.showTags;
            ui.draftAA = ui.aa;
            ui.draftKeys = ui.bindings;
            ui.picking = -1;
            ui.keyPage = false;
            ui.naming = ui.selectAll = true;
            ui.editing = false;
            return;
        }
        if (ui.page == Page::Settings) {
            if (id == KeyPanel) {
                ui.picking = -1;
                ui.keyPage = !ui.keyPage;
                ui.naming = !ui.keyPage;
                return;
            }
            if (id == Defaults) {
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
            else if (id == AntiAlias)
                ui.draftAA = (ui.draftAA + 1) % 3;
            else if (id == ToggleTags)
                ui.draftTags = !ui.draftTags;
            else if (id == Name)
                ui.naming = ui.selectAll = true;
            return;
        }
        ui.editing = id == Address;
        ui.naming = id == Name;
        ui.selectAll = ui.editing || ui.naming;
        if (id == Connect)
            connect();
        if (id == Resume)
            play();
        if (id == Disconnect)
            menu();
        if (id == Quit)
            quit = true;
    }
    void keyDown(int key) {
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
        if (ui.page == Page::Play || ui.page == Page::Inventory || ui.page == Page::Map ||
            ui.page == Page::Edit || ui.page == Page::Player || (ui.page == Page::Travel && !ui.naming))
            key = ui.logical(key);
        if (key == VK_F11) {
            win.fullscreen();
            return;
        }
        if (key == 'Y' && ui.admin && (ui.page == Page::Play || ui.page == Page::Inventory)) {
            net->sendLine("FLY");
            return;
        }
        if (key == 'P' && (ui.page == Page::Play || ui.buildMode() || ui.page == Page::Player)) {
            toggleEquipment();
            return;
        }
        if ((key == 'E' || key == 'B') && (ui.page == Page::Play || ui.buildMode() ||
                                           ui.page == Page::Map || ui.page == Page::Player)) {
            if (ui.buildMode()) {
                if (key == 'B' && ui.category != 0)
                    button(BuildingTab);
                else
                    closeInventory();
            } else
                openInventory(key == 'B');
            return;
        }
        if ((ui.buildMode() || ui.page == Page::Player || ui.page == Page::Play) && key == 'F') {
            if (ui.hasFlashlight)
                ui.flash = !ui.flash;
            return;
        }
        if (ui.page == Page::Player) {
            if (key == VK_ESCAPE)
                play();
            if (key == VK_TAB)
                panel(Page::Map);
            return;
        }
        if (ui.buildMode()) {
            if (key == VK_TAB) {
                saveEdit();
                panel(Page::Map);
            } else if (key >= '1' && key <= '4')
                button(Control + key - '1');
            else if (key == VK_F2)
                snap = true;
            else if (ui.page == Page::Edit) {
                if (key == VK_ESCAPE || key == VK_RETURN)
                    saveEdit();
                else if (key == 'R' && ui.edit.preview.furniture())
                    ui.edit.preview.finish ^= 1;
                else if (key == 'R')
                    cycleColor();
            } else if (key == VK_ESCAPE)
                play();
            else if (key == 'R') {
                if (ui.showPalette())
                    cycleColor();
                else
                    action(2);
            } else if (key == VK_SPACE && !ui.flying && !view.body.swimming(planet) &&
                       view.body.velocity.length2() == 0)
                jump = true;
            return;
        }
        if (ui.page == Page::Map) {
            if (key == VK_ESCAPE || key == VK_TAB)
                play();
            return;
        }
        if (ui.page == Page::Travel) {
            if (ui.naming) {
                if (key == VK_ESCAPE)
                    ui.naming = false;
                if (key == VK_BACK && !ui.landmark.empty())
                    ui.landmark.pop_back();
                if (key == VK_RETURN && validName(ui.landmark)) {
                    net->sendLine("SAVE", ui.landmark);
                    ui.naming = false;
                    play();
                }
            } else if (key == 'M' || key == VK_ESCAPE)
                play();
            else if (key == VK_F3) {
                ui.naming = true;
                ui.landmark.clear();
            } else if (key >= '1' && key <= '6') {
                net->sendLine("GO", locations[key - '1']);
                play();
            } else if (!ui.marks.empty()) {
                int count = int(ui.marks.size());
                if (key == VK_DOWN)
                    ui.selected = (ui.selected + 1) % count;
                if (key == VK_UP)
                    ui.selected = (ui.selected + count - 1) % count;
                if (key == VK_RETURN) {
                    net->sendLine("GO", ui.marks[ui.selected]);
                    play();
                }
            }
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
            if (key == VK_F3) {
                ui.naming = true;
                ui.editing = false;
                ui.selectAll = true;
                return;
            }
            auto& input = ui.page == Page::Settings ? ui.draft : ui.naming ? ui.player : ui.address;
            if (key == VK_RETURN)
                connect();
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
            clearInput();
            ui.page = Page::Paused;
            break;
        case VK_TAB:
            panel(Page::Map);
            break;
        case VK_SPACE:
            if (!ui.flying && !view.body.swimming(planet) && view.body.velocity.length2() == 0)
                jump = true;
            break;
        case VK_F1:
            ui.help = !ui.help;
            break;
        case VK_F2:
            snap = true;
            break;
        case 'M':
            clearInput();
            ui.page = Page::Travel;
            ui.naming = false;
            break;
        case 'V':
            showPlayers = !showPlayers;
            message(showPlayers && planet.avatars ? "Other players visible" : "Other players hidden", 2);
            break;
        }
    }
    void character(WPARAM c) {
        if (ui.naming &&
            (ui.page == Page::Travel || ui.page == Page::Welcome || ui.page == Page::Settings)) {
            if (c >= 128 || !(isalnum(int(c)) || c == '-' || c == '_'))
                return;
            auto& input = ui.page == Page::Travel     ? ui.landmark
                          : ui.page == Page::Settings ? ui.draft
                                                      : ui.player;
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
    LRESULT dispatch(UINT msg, WPARAM wp, LPARAM lp) {
        switch (msg) {
        case WM_CLOSE:
            quit = true;
            return 0;
        case WM_GETMINMAXINFO:
            reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize = {760, 500};
            return 0;
        case WM_SIZE:
        case WM_MOVE:
            win.resize();
            if (ui.looking)
                aimLock(true);
            if (ui.page == Page::Edit)
                projectEdit();
            break;
        case WM_KILLFOCUS:
            clearInput();
            if (ui.page == Page::Play)
                ui.page = Page::Paused;
            break;
        case WM_SYSKEYDOWN:
            if (wp == VK_MENU && ui.buildMode()) {
                if (!alt) {
                    alt = true;
                    drop();
                    aimLock(false);
                }
                return 0;
            }
            break;
        case WM_SYSKEYUP:
        case WM_KEYUP:
            if (wp == VK_MENU && alt) {
                alt = false;
                if (ui.buildMode() && ui.category == 0 && !ui.equipment && ui.drag < 0 && !scrolling &&
                    ui.edit.handle < 0)
                    aimLock(true);
                return 0;
            }
            if (wp < 256)
                keys[wp] = false;
            break;
        case WM_KEYDOWN:
            if (wp < 256) {
                keys[wp] = true;
                if (!(lp & (1 << 30)) || wp == VK_BACK)
                    keyDown(int(wp));
            }
            return 0;
        case WM_CHAR:
            character(wp);
            return 0;
        case WM_INPUT:
            if (win.captured) {
                RAWINPUT raw{};
                UINT size = sizeof raw;
                if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), RID_INPUT, &raw, &size,
                                    sizeof(RAWINPUTHEADER)) != UINT(-1) &&
                    raw.header.dwType == RIM_TYPEMOUSE) {
                    mouseDelta(raw.data.mouse.lLastX, raw.data.mouse.lLastY);
                }
            }
            break;
        case WM_MOUSEMOVE:
            if (!win.captured)
                pointer(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
            break;
        case WM_CAPTURECHANGED:
            ui.edit.handle = -1;
            ui.panning = false;
            turning = scrolling = false;
            ui.drag = ui.origin = -1;
            return 0;
        case WM_MOUSEWHEEL:
            if (ui.page == Page::Map) {
                button(GET_WHEEL_DELTA_WPARAM(wp) > 0 ? ZoomIn : ZoomOut);
                return 0;
            }
            if (ui.buildMode() && ui.drag < 0) {
                wheel += GET_WHEEL_DELTA_WPARAM(wp);
                int n = wheel / WHEEL_DELTA;
                wheel %= WHEEL_DELTA;
                if (!n)
                    return 0;
                if (!ui.looking &&
                    (ui.hover == PanelBody || ui.hover == ScrollTrack || ui.hover == ClosePanel ||
                     (ui.hover >= BuildingTab && ui.hover <= ClothingTab) || isItem(ui.hover))) {
                    ui.scroll = std::clamp(ui.scroll - n, 0, ui.overflow());
                    pointer(ui.mx, ui.my);
                } else if (ui.category == 0 && ui.plugin) {
                    if (ui.tool)
                        button(Control + (n < 0 ? 0 : 3));
                    else
                        button(Control + ((ui.mode - n) % 4 + 4) % 4);
                }
            }
            return 0;
        case WM_LBUTTONDOWN:
            if (ui.looking) {
                pointer(win.w / 2, win.h / 2);
                button(ui.hover);
            } else if (!win.captured && ui.page != Page::Play && ui.page != Page::Connecting &&
                       !turning) {
                pointer(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
                int id = ui.hover;
                int item = -1;
                if (isItem(id))
                    item = id - Item;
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
                    if (!testing)
                        SetCapture(win.hwnd);
                } else
                    button(ui.hover);
            }
            return 0;
        case WM_LBUTTONUP:
            if (ui.drag > 0) {
                pointer(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
                releaseItem();
            } else if (!turning && (ui.buildMode() || ui.page == Page::Map)) {
                drop();
                if (ui.looking)
                    pointer(win.w / 2, win.h / 2);
            }
            return 0;
        case WM_MBUTTONDOWN:
            if (!ui.looking && ui.page == Page::Inventory && ui.drag < 0) {
                pointer(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
                if (ui.hover == None) {
                    turning = true;
                    if (!testing)
                        SetCapture(win.hwnd);
                }
            }
            return 0;
        case WM_MBUTTONUP:
            if (turning)
                drop();
            return 0;
        case WM_RBUTTONDOWN:
            if (ui.looking) {
                pointer(win.w / 2, win.h / 2);
                action(1);
                return 0;
            }
            if ((ui.page == Page::Inventory || ui.equipment) && ui.drag < 0) {
                pointer(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
                if (isHand(ui.hover) || isGarment(ui.hover) || ui.hover == Accessory)
                    setEquipped(ui.hover, -1);
                else
                    action(1);
            }
            return 0;
        }
        return DefWindowProc(win.hwnd, msg, wp, lp);
    }
    // Headless regression route using the actual networking, prediction and
    // rendering paths. Only run against the disposable loopback fixture.
    void probe(int port, const fs::path& folder) {
        testing = true;
        fs::create_directories(folder);
        std::ofstream report(folder / "probe.txt");
        report << "Audio device and 17 clips ready (muted test): " << sound.ready() << std::endl;
        report << glGetString(GL_RENDERER) << " / " << glGetString(GL_VERSION) << '\n';
        profile = folder / "probe-profile.txt";
        menu();
        ui.player = "Harbor";
        button(OpenSettings);
        for (char c : std::string("Mesa-7"))
            character(c);
        button(ToggleTags);
        button(ApplySettings);
        ui.player.clear();
        ui.showTags = true;
        loadProfile();
        if (ui.player != "Mesa-7" || ui.showTags)
            throw std::runtime_error("Profile did not persist");
        button(OpenSettings);
        button(ToggleTags);
        button(ApplySettings);
        ui.address = "127.0.0.1:" + std::to_string(port);
        connect(true);
        auto waitFor = [&](auto condition) {
            double end = now() + 8;
            while (!condition()) {
                network();
                if (now() > end || ui.page == Page::Welcome)
                    throw std::runtime_error("Probe timed out: " + ui.message);
                Sleep(2);
            }
        };
        waitFor([&]() { return ui.page == Page::Play; });
        waitFor([&]() { return assets[tv].ready && assets[litTable].ready; });
        if ((renderer->furniture.lightAt(tv, .14) - renderer->furniture.lightAt(tv, .76)).length() < .005)
            throw std::runtime_error("TV animation is static");
        report << "PASS: downloaded TV, animated light and table from the server" << std::endl;
        auto frame = [&]() {
            draw();
            glFinish();
            if (glGetError() != GL_NO_ERROR)
                throw std::runtime_error("Probe: OpenGL error");
        };
        auto capture = [&](std::string name) {
            frame();
            renderer->ui.screenshot(win.w, win.h, folder / (name + ".png"));
        };
        keyDown(VK_ESCAPE);
        button(OpenSettings);
        for (char c : std::string("Ranger_8"))
            character(c);
        capture("settings");
        keyDown(VK_ESCAPE);
        if (ui.player != "Mesa-7" || ui.page != Page::Paused)
            throw std::runtime_error("Cancel changed the profile");
        button(OpenSettings);
        for (char c : std::string("Ranger_8"))
            character(c);
        button(ApplySettings);
        waitFor([&]() { return ui.page == Page::Play; });
        if (ui.player != "Ranger_8")
            throw std::runtime_error("Failed to rejoin as a new user");
        report << "PASS: settings, save, cancel, username change and rejoin" << std::endl;
        const size_t existing = blocks.size();
        if (!ui.plugin || existing != 68 || renderer->model.size() != 3024)
            throw std::runtime_error("Probe needs the default pier and model, received " +
                                     std::to_string(existing) + " objects");
        capture("join");
        keyDown('M');
        capture("travel");
        keyDown('3');
        waitFor([&]() { return ui.message == "Meadow"; });
        waitFor([&]() { return nearby.size() == 2; });
        simulate(.02);
        view.yaw = 3.62;
        view.pitch = -.055;
        ui.message.clear();
        if (view.visitors.size() != 2 || view.visitors[0].name != "Scout" ||
            view.visitors[1].name != "Juniper")
            throw std::runtime_error("Visitor usernames missing");
        capture("players");
        keyDown(VK_ESCAPE);
        capture("paused");
        button(OpenSettings);
        button(AntiAlias);
        button(KeyPanel);
        capture("bindings");
        button(KeyButton);
        keyDown('G');
        if (ui.draftKeys[0] != 'G')
            throw std::runtime_error("Remap failed");
        button(Defaults);
        button(KeyButton + 14);
        keyDown('G');
        keyDown(VK_RETURN);
        loadProfile();
        if (ui.physical('P') != 'G')
            throw std::runtime_error("Binding not saved");
        if (ui.aa != 2)
            throw std::runtime_error("Anti-aliasing setting failed");
        keyDown(VK_ESCAPE);
        keyDown('P');
        if (ui.page != Page::Play)
            throw std::runtime_error("Old binding still active");
        keyDown('G');
        if (ui.page != Page::Player)
            throw std::runtime_error("Remapped player panel");
        keyDown('G');
        keyDown(VK_ESCAPE);
        button(OpenSettings);
        button(KeyPanel);
        button(Defaults);
        button(ApplySettings);
        keyDown(VK_ESCAPE);
        if (ui.buildMode())
            throw std::runtime_error("Bar defaults to hidden");
        keyDown('E');
        capture("inventory");
        if (!ui.admin || !ui.canWood || !ui.canFurnish)
            throw std::runtime_error("Server features");
        keyDown('P');
        capture("wear");
        button(Garment);
        if (ui.outfit != 62)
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
        auto locate = [&](int id) {
            for (int y = 10; y < win.h; y += 8)
                for (int x = 10; x < win.w; x += 8)
                    if (hitButton(win.w, win.h, x, y, ui) == id)
                        return MAKELPARAM(x + 3, y + 3);
            throw std::runtime_error("Missing button " + std::to_string(id));
        };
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
        auto mouseClick = [&](int id) {
            auto xy = locate(id);
            dispatch(WM_MOUSEMOVE, 0, xy);
            dispatch(WM_LBUTTONDOWN, 0, xy);
            dispatch(WM_LBUTTONUP, 0, xy);
        };
        mouseDrag(Hand, Hand + 1);
        if (ui.hands[0] != -1 || ui.hands[1] != 1)
            throw std::runtime_error("Hand swap");
        mouseDrag(Hand + 1, Hand);
        mouseClick(EquipmentTab);
        capture("equipment-hover");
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
        mouseDrag(Garment, PanelBody);
        if (ui.outfit != 62)
            throw std::runtime_error("Failed to store hat");
        mouseDrag(Item + firstClothing, Garment);
        if (ui.outfit != 63)
            throw std::runtime_error("Failed to equip hat");
        capture("clothing");
        mouseClick(BuildingTab);
        dispatch(WM_MOUSEWHEEL, MAKEWPARAM(0, -120), 0);
        if (ui.scroll != 1)
            throw std::runtime_error("Inventory scrolling");
        pointer(win.w / 2, win.h / 2);
        capture("scrolled");
        ui.scroll = ui.overflow();
        capture("furniture");
        ui.scroll = 1;
        keyDown('P');
        mouseClick(Item + 3);
        if (!ui.looking)
            throw std::runtime_error("No mouse-look on item");
        keyDown('R');
        capture("wood");
        if (ui.wood != 1)
            throw std::runtime_error("Wood selection");
        dispatch(WM_SYSKEYDOWN, VK_MENU, 0);
        mouseClick(Swatch + 5);
        if (ui.wood != 5)
            throw std::runtime_error("Wood stain");
        dispatch(WM_SYSKEYUP, VK_MENU, 0);
        if (!ui.looking)
            throw std::runtime_error("Alt release");
        keyDown('P');
        button(Control);
        aimLock(false);
        ui.scroll = 0;
        pointer(win.w / 2, win.h / 2);
        capture("workshop");
        keyDown('E');
        if (ui.page != Page::Player || ui.buildMode())
            throw std::runtime_error("Player mode should not be building");
        capture("player");
        keyDown('P');
        loadProfile();
        if (ui.aa != 2 || ui.hands[0] != 1 || ui.buildMode() || ui.tool)
            throw std::runtime_error("Profile or exit failed");
        keyDown('B');
        if (!ui.buildMode() || ui.category != 0)
            throw std::runtime_error("Blocks shortcut");
        keyDown('B');
        keyDown(VK_TAB);
        waitFor([&]() {
            frame();
            return !renderer->ui.atlas.pixels.empty() && !renderer->ui.detail.pixels.empty();
        });
        capture("map");
        double oldX = ui.mapX, oldZoom = ui.mapZoom;
        button(MapView);
        pointer(ui.mx + 80, ui.my);
        drop();
        button(ZoomIn);
        if (ui.mapX == oldX || ui.mapZoom <= oldZoom)
            throw std::runtime_error("Pan or zoom failed");
        waitFor([&]() {
            frame();
            return !renderer->ui.pendingDetail.valid();
        });
        capture("map-pan");
        keyDown(VK_TAB);
        ui.aa = 0;
        frame();
        ui.aa = 1;
        network();
        simulate(.02);
        report << "PASS: inventory click and drag, hand swap, clothing, accessory, incompatible slots, "
                  "keys, map, pan, zoom, AA modes"
               << std::endl;
        Vec meadow = view.body.foot;
        view.body.foot = view.visitors.front().foot;
        simulate(0);
        if (ui.overlap != "Scout is here" || view.visitors.size() != 1)
            throw std::runtime_error("Missing player at shared arrival point");
        view.body.foot = meadow;
        simulate(0);
        if (!ui.overlap.empty())
            throw std::runtime_error("Stale arrival hint");
        keyDown(VK_ESCAPE);
        button(OpenSettings);
        capture("tags-setting");
        button(ToggleTags);
        keyDown(VK_RETURN);
        keyDown(VK_ESCAPE);
        capture("without-tags");
        if (ui.showTags || ui.page != Page::Play)
            throw std::runtime_error("Failed to hide tags");
        keyDown('V');
        simulate(.01);
        if (!view.visitors.empty())
            throw std::runtime_error("Hidden players still visible");
        keyDown('V');
        ui.showTags = true;
        ui.message.clear();
        view.pitch = -.125;
        view.yaw = 0;
        report << "PASS: two nearby travelers, usernames and visibility toggles" << std::endl;
        Vec origin = view.body.foot;
        std::vector<double> renderTimes;
        keys['W'] = true;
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
            Sleep(2);
        }
        clearInput();
        waitFor([&]() { return pending.empty(); });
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
        button(Item + 1);
        view.pitch = 1.1;
        simulate(.4);
        if (view.fade != 0.)
            throw std::runtime_error("Grid visible without a target");
        for (int i = 0; i < 12 && !view.hit.canPlace; i++) {
            view.yaw = .5236 * i;
            view.pitch = -.7;
            simulate(.19);
        }
        if (!view.hit.canPlace || view.fade < .9)
            throw std::runtime_error("No building site");
        capture("placing");
        dispatch(WM_LBUTTONDOWN, 0, MAKELPARAM(win.w / 2, win.h / 2));
        waitFor([&]() { return blocks.size() == existing + 1; });
        if ((blocks.back().center - view.hit.preview.center).length() > .001)
            throw std::runtime_error("Server disagreed with preview");
        Vec aimLine = view.body.axes.local(unit(blocks.back().center - view.body.eye()));
        view.yaw = atan2(aimLine.x, -aimLine.z);
        view.pitch = asin(aimLine.y);
        simulate(.03);
        capture("placed");
        const LPARAM click = MAKELPARAM(win.w / 2, win.h / 2);
        keyDown('E');
        for (int i = '1'; i <= '4'; ++i)
            keyDown(i);
        keyDown('R');
        dispatch(WM_LBUTTONDOWN, 0, click);
        dispatch(WM_RBUTTONDOWN, 0, click);
        dispatch(WM_MOUSEWHEEL, MAKEWPARAM(0, 120), click);
        beginEdit();
        action(0);
        action(1);
        simulate(.1);
        capture("exploring");
        if (ui.page != Page::Play || ui.tool || ui.edit.source.id || renderer->editing.id || view.fade ||
            view.hit.target)
            throw std::runtime_error("Interaction outside build mode");
        report << "PASS: gameplay blocks selection, preview, placement and removal" << std::endl;
        keyDown('E');
        keyDown('1');
        dispatch(WM_LBUTTONDOWN, 0, click);
        button(Control + 3);
        button(Swatch + 2);
        mouseDelta(55, -12);
        if (!ui.looking || fabs(view.yaw - atan2(aimLine.x, -aimLine.z)) < .05)
            throw std::runtime_error("Looking while editing");
        mouseDelta(-55, 12);
        Sleep(190);
        frame();
        if (!renderer->editing.id)
            throw std::runtime_error("No paint preview");
        keyDown('E');
        waitFor([&]() { return blocks.back().paint == 2; });
        frame();
        if (ui.buildMode() || ui.edit.source.id || renderer->editing.id)
            throw std::runtime_error("Edit lingered");
        keyDown('P');
        dispatch(WM_LBUTTONDOWN, 0, click);
        dispatch(WM_RBUTTONDOWN, 0, click);
        if (ui.page != Page::Player || renderer->editing.id)
            throw std::runtime_error("Player window selected a block");
        keyDown('P');
        keyDown('E');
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
            button(hit);
            pointer(int(end.x), int(end.y));
            drop();
        };
        capture("editor");
        handleDrag({80, 0, 0}, {65, 47, 0}, 3);
        handleDrag(ui.edit.directions[0] * 113, ui.edit.directions[0] * 159, 0);
        if (!ui.edit.valid || ui.edit.rotation < .5 || ui.edit.offset.x < .06)
            throw std::runtime_error("Invalid editing preview");
        capture("editor-drag");
        auto changed = ui.edit.preview;
        Sleep(190);
        dispatch(WM_MOUSEWHEEL, MAKEWPARAM(0, 120), 0);
        waitFor([&]() {
            return ui.page == Page::Edit && (blocks.back().axes.x - changed.axes.x).length() < .00001;
        });
        if (ui.mode != 3 || !ui.looking)
            throw std::runtime_error("Wheel save");
        dispatch(WM_SYSKEYDOWN, VK_MENU, 0);
        mouseClick(Swatch + 6);
        dispatch(WM_SYSKEYUP, VK_MENU, 0);
        capture("paint");
        Sleep(190);
        keyDown(VK_ESCAPE);
        waitFor([&]() { return blocks.back().paint == 6; });
        if (ui.page != Page::Inventory || (blocks.back().center - changed.center).length() > .00001)
            throw std::runtime_error("Server disagreed with edit");
        report << "PASS: mouse-look, rotation ring, axis drag, paint, E, wheel and Escape autosave"
               << std::endl;
        pointer(win.w / 2, win.h / 2);
        button(Item + 1);
        simulate(.3);
        Sleep(190);
        action(2);
        waitFor([&]() { return blocks.back().finish == 1; });
        Sleep(190);
        action(1);
        waitFor([&]() { return blocks.size() == existing; });
        view.pitch = .96;
        simulate(.08);
        if (view.fade <= 0 || view.fade >= 1)
            throw std::runtime_error("Grid fade interrupted");
        simulate(.25);
        if (view.fade != 0)
            throw std::runtime_error("Grid did not fade");
        button(Item + 4);
        dispatch(WM_SYSKEYDOWN, VK_MENU, 0);
        view.pitch = -.56;
        pointer(win.w * 3 / 4, win.h * 3 / 5);
        simulate(.25);
        if (!view.hit.canPlace || !view.hit.preview.freePlaced())
            throw std::runtime_error("No site for lamp");
        auto lamp = view.hit.preview;
        EditTool marker;
        marker.preview = lamp;
        marker.preview.center = view.hit.point;
        marker.project(win.w, win.h, view.body, view.yaw, view.pitch);
        if ((marker.center * marker.scale - Vec{double(ui.mx), double(ui.my), 0}).length() > .05)
            throw std::runtime_error("Pointer ray misses projection");
        capture("lamp-preview");
        Sleep(190);
        dispatch(WM_LBUTTONDOWN, 0, MAKELPARAM(ui.mx, ui.my));
        waitFor([&]() { return blocks.size() == existing + 1; });
        if ((blocks.back().center - lamp.center).length() > .001)
            throw std::runtime_error("Off-center prop placement");
        keyDown('1');
        marker.preview = blocks.back();
        marker.project(win.w, win.h, view.body, view.yaw, view.pitch);
        LPARAM lampPixel =
            MAKELPARAM(int(marker.center.x * marker.scale), int(marker.center.y * marker.scale));
        dispatch(WM_LBUTTONDOWN, 0, lampPixel);
        if (ui.page != Page::Edit || ui.edit.source.id != blocks.back().id)
            throw std::runtime_error("Off-center selection");
        keyDown(VK_ESCAPE);
        Sleep(190);
        dispatch(WM_RBUTTONDOWN, 0, lampPixel);
        waitFor([&]() { return blocks.size() == existing; });
        report << "PASS: off-center lamp placement, selection and removal" << std::endl;
        ui.scroll = ui.overflow();
        auto pointAt = [&](Vec world) {
            marker.preview.center = world;
            marker.project(win.w, win.h, view.body, view.yaw, view.pitch);
            pointer(int(round(marker.center.x * marker.scale)),
                    int(round(marker.center.y * marker.scale)));
        };
        if (fs::exists(home() / "test-live")) {
            std::ofstream(home() / "ready-for-pack") << "ready";
            waitFor([&] { return assets[8].ready && assets[8].name == "Jade Cluster"; });
            ui.scroll = ui.overflow();
            mouseClick(Item + 9);
            pointAt(lamp.center - lamp.axes.y * .43);
            simulate(.03);
            if (!view.hit.canPlace || view.hit.preview.finish != 16 || !view.hit.preview.freePlaced())
                throw std::runtime_error("Missing downloaded prop");
            Sleep(190);
            action(0);
            waitFor([&] { return blocks.size() == existing + 1; });
            keyDown('1');
            pointAt(blocks.back().center);
            capture("live-jade");
            Sleep(190);
            action(1);
            waitFor([&] { return blocks.size() == existing; });
            report << "PASS: live OBJ added to inventory, placed, rendered and removed" << std::endl;
        }
        mouseClick(Item + litTable + 1);
        pointAt(lamp.center - lamp.axes.y * .43);
        simulate(.03);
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
        keyDown('1');
        pointAt(set.center);
        dispatch(WM_LBUTTONDOWN, 0, MAKELPARAM(ui.mx, ui.my));
        if (ui.page != Page::Edit || ui.edit.source.id != set.id)
            throw std::runtime_error("Cannot select TV");
        keyDown('R');
        capture("tv-glow");
        Sleep(190);
        keyDown(VK_ESCAPE);
        waitFor([&] { return blocks.back().finish == tv * 2 + 1; });
        for (auto& prop : {set, placedTable}) {
            size_t count = blocks.size();
            pointAt(prop.center);
            Sleep(190);
            action(1);
            waitFor([&] { return blocks.size() == count - 1; });
        }
        report << "PASS: TV placed on table through inventory, glow autosaved, both removed" << std::endl;
        keyDown('E');
        keyDown('M');
        keyDown('1');
        waitFor([&]() { return ui.message == "Cove"; });
        ui.message.clear();
        view.pitch = -.217;
        capture("pier");
        auto advance = [&](int frames) {
            auto begin = now();
            for (int j = 1; j <= frames; ++j) {
                network();
                if (ui.page != Page::Play && ui.page != Page::Inventory)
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
        keyDown('Y');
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
        keyDown('Y');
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
        advance(11);
        if (!view.hit.canPlace)
            throw std::runtime_error("Deck block placement");
        action(0);
        waitFor([&]() { return blocks.size() == existing + 1; });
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
        advance(3);
        capture("on-concrete");
        action(1);
        waitFor([&]() { return blocks.size() == existing; });
        advance(32);
        if (fabs(view.body.foot.length() - deck) > .02)
            throw std::runtime_error("Did not fall after deletion");
        report << "PASS: online concrete jump, landing and loss of support" << std::endl;
        keyDown('E');
        view.yaw = 1.1;
        view.pitch = -.43;
        capture("ceramic");
        double hour = planet.hour;
        planet.hour = 18.73;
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
        advance(15);
        if (!view.hit.canPlace)
            throw std::runtime_error("Underwater placement failed");
        action(0);
        waitFor([&]() { return blocks.size() > existing; });
        if (blocks.back().center.length() > planet.radius || blocks.back().finish != 2)
            throw std::runtime_error("Underwater material failed");
        capture("underwater");
        keyDown('E');
        view.pitch = -.09;
        capture("water-drift");
        view.yaw = .52;
        capture("water-turn");
        view.yaw = 0;
        keys[VK_SPACE] = true;
        advance(185);
        keys[VK_SPACE] = false;
        if (view.body.eye().length() <= planet.radius)
            throw std::runtime_error("Did not resurface");
        report << "PASS: pier traversal, swimming, diving, underwater build, resurfacing" << std::endl;
        report << "PASS: OpenGL client, loopback movement, prediction, preview, placement, change "
                  "finish, removal, fade\n";
    }
    void gallery(const fs::path& folder) {
        fs::create_directories(folder);
        auto capture = [&](std::string name) {
            draw();
            if (glGetError() != GL_NO_ERROR)
                throw std::runtime_error("OpenGL error in " + name);
            renderer->ui.screenshot(win.w, win.h, folder / (name + ".png"));
        };
        menu();
        capture("welcome");
        ui.page = Page::Play;
        planet.hour = 8.0;
        planet.weather = 1;
        for (int i = 0; i < 6; ++i) {
            view.body = destination(planet, Region(i));
            view.pitch = -.125;
            view.yaw = 0;
            renderer->reset(planet, view.body, {});
            capture(locations[i]);
        }
        view.body = destination(planet, Region::Coast);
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
        planet.hour = 6.53;
        view.pitch = -.18;
        renderer->reset(planet, view.body, {});
        capture("dawn");
        planet.hour = 0;
        renderer->reset(planet, view.body, {});
        capture("night");
        ui.flash = true;
        view.pitch = -.44;
        capture("flashlight");
        ui.flash = false;
        // The offline gallery uses the same visual payloads as a remote
        // player. The test harness supplies these without installing a server.
        for (int slot : {tv, litTable}) {
            std::ifstream stream(folder / (std::to_string(slot) + ".visual"), std::ios::binary);
            if (stream) {
                std::string bytes((std::istreambuf_iterator<char>(stream)), {});
                assets[slot].kind = slot == tv ? 1 : 2;
                assets[slot].ready = renderer->furniture.load(slot, bytes);
                if (!assets[slot].ready)
                    throw std::runtime_error("Invalid gallery fixture");
            }
        }
        // Compose a pair of free-placed props at dusk and compare identical
        // frames with and without their local lighting.
        planet.hour = 18.61;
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
        planet.hour = 9.2;
        renderer->reset(planet, view.body, blocks);
        capture("daylight");
        blocks.clear();
        view.seconds = 0;
        planet.dayMinutes = 45;
        view.body = destination(planet, Region::Desert);
        planet.hour = 6.95;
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
            if (weather == 2) {
                view.pitch = .69;
                capture("rain-up");
                view.pitch = -.17;
            }
        }
    }

public:
    int run(HINSTANCE instance, int argc, wchar_t** argv, bool hidden) {
        win.open(instance, callback, this, hidden);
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
        menu();
        if (argc > 1) {
            if (std::wstring(argv[1]) == L"--local" && argc > 2) {
                std::ifstream file{fs::path(argv[2])};
                std::string line, host = "127.0.0.1", port = "25565";
                while (std::getline(file, line)) {
                    line = line.substr(0, line.find('#'));
                    line.erase(std::remove_if(
                                   line.begin(), line.end(),
                                   [](unsigned char c) { return isspace(c) || c == '\'' || c == '"'; }),
                               line.end());
                    if (line.rfind("port:", 0) == 0)
                        port = line.substr(5);
                    if (line.rfind("bind:", 0) == 0 && line.substr(5) != "0.0.0.0")
                        host = line.substr(5);
                }
                ui.address = host + ":" + port;
                connect(true);
            } else {
                ui.address = fs::path(argv[1]).u8string();
                connect();
            }
        }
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
            double t = now(), dt = std::clamp(t - previous, 0., .12);
            previous = t;
            network();
            simulate(dt);
            if (!IsIconic(win.hwnd)) {
                draw();
                if (snap) {
                    snap = false;
                    fs::create_directories(home() / "photos");
                    auto name =
                        std::to_string(std::chrono::system_clock::now().time_since_epoch().count()) +
                        ".png";
                    renderer->ui.screenshot(win.w, win.h, home() / "photos" / name);
                    message("Photo saved to photos", 3);
                }
                SwapBuffers(win.dc);
            }
            if ((ui.page != Page::Play && !ui.buildMode()) || IsIconic(win.hwnd))
                std::this_thread::sleep_for(std::chrono::milliseconds(24));
        }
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
