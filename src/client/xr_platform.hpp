#pragma once
#include <windows.h>
#include <unknwn.h>
#define XR_NO_PROTOTYPES
#define XR_USE_GRAPHICS_API_OPENGL
#define XR_USE_PLATFORM_WIN32
#include <openxr/openxr_platform.h>

namespace skybox::xr {
// All OS and GL driver calls live behind this boundary. The lifecycle test
// supplies its own in-process dispatch, never a replacement loader DLL.
struct Platform {
    HMODULE lib=nullptr;
    PFN_xrGetInstanceProcAddr get=nullptr;
    Platform()=default;
    Platform(const Platform&)=delete;
    Platform& operator=(const Platform&)=delete;
    ~Platform();
    void load();
    XrVersion glVersion() const;
    void flush() const;
};
}
