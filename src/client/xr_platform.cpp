#include "net.hpp"
#include "xr_platform.hpp"
#include <GL/gl.h>
#include <cstring>
#include <stdexcept>

namespace skybox::xr {
Platform::~Platform() { if (lib) FreeLibrary(lib); }

// Resolve only when VR is requested. Don't look in PATH or the working
// directory, which may contain files from a downloaded map or server pack.
void Platform::load() {
    lib=LoadLibraryExW((home()/L"openxr_loader.dll").c_str(),nullptr,
                       LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!lib) throw std::runtime_error("Cannot load engine/openxr_loader.dll. Install the VR runtime loader.");
    const auto proc=GetProcAddress(lib,"xrGetInstanceProcAddr");
    if (!proc) throw std::runtime_error("Invalid OpenXR loader");
    static_assert(sizeof(get)==sizeof(proc));
    std::memcpy(&get,&proc,sizeof get);
}
XrVersion Platform::glVersion() const {
    GLint major=0,minor=0;
    glGetIntegerv(0x821B,&major);
    glGetIntegerv(0x821C,&minor);
    return XR_MAKE_VERSION(major,minor,0);
}
void Platform::flush() const { glFlush(); }
}
