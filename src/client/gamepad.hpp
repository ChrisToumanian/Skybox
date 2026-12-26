#pragma once
#include <windows.h>
#include <Xinput.h>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace skybox {
struct VehiclePad {
    double steer = 0., throttle = 0., brake = 0., lookX = 0., lookY = 0.;
    bool lights = false, horn = false, exit = false, rightVehicle = false, firstPerson = false;

    static VehiclePad read(const XINPUT_GAMEPAD& pad, WORD previous) {
        VehiclePad result;
        auto trigger = [](BYTE value) {
            constexpr double dead = XINPUT_GAMEPAD_TRIGGER_THRESHOLD;
            return std::max(0., value - dead) / (255. - dead);
        };
        result.throttle = trigger(pad.bRightTrigger);
        result.brake = trigger(pad.bLeftTrigger);
        // Steering uses a single axis. For the camera preserve the direction
        // of diagonal stick movement and limit its total speed.
        constexpr double left = XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE;
        constexpr double right = XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE;
        double x = pad.sThumbLX;
        result.steer = std::copysign(std::clamp((std::abs(x) - left) / (32767. - left), 0., 1.), x);
        double length = std::hypot(double(pad.sThumbRX), double(pad.sThumbRY));
        if (length > right) {
            double scale = std::min(1., (length - right) / (32767. - right)) / length;
            result.lookX = pad.sThumbRX * scale;
            result.lookY = pad.sThumbRY * scale;
        }
        const auto pressed = pad.wButtons & ~previous;
        result.lights = (pressed & XINPUT_GAMEPAD_X) != 0;
        result.horn = (pressed & XINPUT_GAMEPAD_A) != 0;
        result.exit = (pressed & XINPUT_GAMEPAD_Y) != 0;
        result.rightVehicle = (pressed & XINPUT_GAMEPAD_B) != 0;
        result.firstPerson = (pressed & XINPUT_GAMEPAD_RIGHT_THUMB) != 0;
        return result;
    }
};

class Gamepad {
    HMODULE module = nullptr;
    decltype(&XInputGetState) state = nullptr;
    DWORD slot = XUSER_MAX_COUNT;
    ULONGLONG retry = 0;
    WORD previous = 0;
    bool active = false;

  public:
    Gamepad() {
        for (auto name : {L"xinput1_4.dll", L"xinput9_1_0.dll"}) {
            module = LoadLibraryExW(name, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
            if (!module) continue;
            if (auto fn = GetProcAddress(module, "XInputGetState")) {
                std::memcpy(&state, &fn, sizeof state);
                break;
            }
            FreeLibrary(module);
            module = nullptr;
        }
    }
    ~Gamepad() {
        if (module) FreeLibrary(module);
    }
    Gamepad(const Gamepad&) = delete;
    Gamepad& operator=(const Gamepad&) = delete;

    VehiclePad poll(bool enabled) {
        if (!enabled || !state) {
            active = false;
            return {};
        }
        XINPUT_STATE sample{};
        if (slot == XUSER_MAX_COUNT || state(slot, &sample) != ERROR_SUCCESS) {
            active = false;
            slot = XUSER_MAX_COUNT;
            // Poll empty controller slots infrequently. Keep a connected
            // controller selected until it is unplugged.
            const auto now = GetTickCount64();
            if (now < retry) return {};
            for (slot = 0; slot < XUSER_MAX_COUNT; ++slot)
                if (state(slot, &sample) == ERROR_SUCCESS) break;
            if (slot == XUSER_MAX_COUNT) {
                retry = now + 1000;
                return {};
            }
        }
        // A button held while entering the car or switching back to the
        // game must be released before it can trigger an action.
        auto input = VehiclePad::read(sample.Gamepad, active ? previous : sample.Gamepad.wButtons);
        previous = sample.Gamepad.wButtons;
        active = true;
        return input;
    }
};
} // namespace skybox
