# OpenXR 1.1.65

The three generated C headers are unmodified from the Khronos Group's
[Windows SDK release](https://github.com/KhronosGroup/OpenXR-SDK-Source/releases/tag/release-1.1.65)
under Apache 2.0. The license is included here and in portable installs.

For a PC VR build, run `./tools/openxr.ps1` from PowerShell before
`./build.ps1`. The helper checks the upstream Windows archive's SHA-256 and
extracts only the x64 loader into the build cache. CMake installs that DLL
to `engine`. To build offline, place the official Windows zip for that
release at `build/openxr/loader.zip` before running the helper.

Only `--vr` loads the DLL. Connect a headset to an active Windows OpenXR
runtime with desktop OpenGL support. The loader does not include a runtime.
