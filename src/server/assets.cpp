#include "assets.hpp"
#include "solar.hpp"
#include <stdexcept>

namespace skybox {
// Only use functions from the CPython stable C ABI. Keep the interpreter
// confined to the simulation thread. No installed interpreter or headers needed.
namespace {
struct PyObject;
void (*init)();
int (*finish)();
int (*execute)(const char*);
PyObject* (*module)(const char*);
PyObject* (*attr)(PyObject*, const char*);
const char* (*asText)(PyObject*);
void (*release)(PyObject*);
int (*binary)(PyObject*, char**, intptr_t*);
template <typename T> void load(HMODULE dll, T& fn, const char* name) {
    auto p = GetProcAddress(dll, name);
    if (!p)
        throw std::runtime_error(std::string("Missing Python export: ") + name);
    static_assert(sizeof p == sizeof fn);
    memcpy(&fn, &p, sizeof fn);
}
} // namespace
AssetHost::AssetHost() {
    dll = LoadLibraryExW((home() / L"runtime/python314.dll").c_str(), nullptr,
                         LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if (!dll)
        throw std::runtime_error("Missing runtime/python314.dll. Keep the engine folder beside SkyboxServer.exe.");
    load(dll, init, "Py_Initialize");
    load(dll, finish, "Py_FinalizeEx");
    load(dll, execute, "PyRun_SimpleString");
    load(dll, module, "PyImport_AddModule");
    load(dll, attr, "PyObject_GetAttrString");
    load(dll, release, "Py_DecRef");
    load(dll, asText, "PyUnicode_AsUTF8");
    load(dll, binary, "PyBytes_AsStringAndSize");
    init();
    if (execute("import sys; sys.dont_write_bytecode=True; import host") != 0)
        throw std::runtime_error("Cannot import runtime/host.py");
    std::istringstream config(run("host.world()"));
    if (!(config >> planet.seed >> planet.radius >> port >> bind >> maxPlayers >> planet.walk >>
          planet.sprint >> planet.ocean >> planet.dayMinutes >> planet.hour >> planet.weather >>
          planet.avatars >> allowFlight >> allowTeleport >> planet.climate >> planet.basin >> planet.weathered >> planet.allBiomes))
        throw std::runtime_error("Invalid world settings");
    homeDefaults=planet;
    planet=bodyPlanet(planet,0);
    name = run("host.world(True)");
    if (!name.empty() && !validWorldName(name))
        throw std::runtime_error("Invalid world_name in world.yaml");
    tool = "0";
}
AssetHost::~AssetHost() {
    finish();
    FreeLibrary(dll);
}
std::string AssetHost::run(const std::string& expr) {
    if (execute(("_ow_result=" + expr).c_str()) != 0)
        throw std::runtime_error("Python call failed");
    auto item = attr(module("__main__"), "_ow_result");
    if (!item)
        throw std::runtime_error("Missing asset result");
    auto str = asText(item);
    std::string result = str ? str : "deny";
    release(item);
    return result;
}
std::string AssetHost::diagnostics() { return run("host.objects.drain()"); }
std::string AssetHost::scanAssets() {
    auto result = run("host.objects.poll()");
    if (!result.empty()) {
        critters = run("host.objects.critters");
        growth = run("host.objects.growth");
        enabled = run("str(int(host.objects.blocks is not None))") == "1";
        allowClear = !enabled || run("str(int(host.objects.blocks.config['allow_remove']))")=="1";
        tool = enabled ? run("host.objects.blocks.tool") : "0";
        triangles = enabled ? run("host.objects.blocks.model") : "";
        palette = enabled ? run("host.objects.blocks.palette") : "255 255 255";
        size = 1;
        reach = 7;
        if (enabled) {
            std::istringstream input(tool);
            input >> enabled >> size >> reach;
        }
    }
    return result;
}
bool AssetHost::saveSeed(uint32_t current, uint32_t next, const std::string& newName, int radius, int allBiomes) {
    // Only the restricted filename alphabet is allowed into this expression.
    if (!validWorldName(newName) || (!name.empty() && !validWorldName(name))) return false;
    if (!radius) radius = int(planet.radius);
    auto result=run("host.save_seed(" + std::to_string(current) + "," + std::to_string(next) +
                    ",'" + name + "','" + newName + "'," +
                    std::to_string(int(planet.radius)) + "," + std::to_string(radius) + "," +
                    std::to_string(int(planet.allBiomes)) + "," +
                    std::to_string(allBiomes<0 ? int(planet.allBiomes) : allBiomes) + ")");
    if (result!="ok") return false;
    name=newName;
    return true;
}
std::string AssetHost::payload(int slot, bool icon) {
    std::string expr = icon ? "_ow_result=host.objects.thumbnail(" + std::to_string(slot) + ")"
                            : "_ow_result=host.objects.active[" + std::to_string(slot) + "].data";
    if (execute(expr.c_str()) != 0)
        throw std::runtime_error("Missing asset payload");
    auto obj = attr(module("__main__"), "_ow_result");
    char* data = nullptr;
    intptr_t length = 0;
    if (!obj || binary(obj, &data, &length) || length < 0 || length > 12 * 1024 * 1024)
        throw std::runtime_error("Invalid asset payload");
    std::string result(data, size_t(length));
    release(obj);
    return result;
}
void AssetHost::permissions() {
    std::istringstream input(run("host.permissions()"));
    input >> allowFlight >> allowTeleport;
}
bool AssetHost::setTeleport(bool allow) {
    return run(allow ? "host.set_teleport(True)" : "host.set_teleport(False)") == "ok";
}
std::string AssetHost::adminNames() {
    return run("host.admins()");
}
bool AssetHost::updateAdmin(const std::string& username, bool grant) {
    // validName permits only ASCII letters, digits, underscores and hyphens.
    if (!validName(username))
        return false;
    return run("host.update_admin('" + username + "'," + (grant ? "True" : "False") + ")") == "ok";
}
std::string AssetHost::action(uint32_t player, int key, size_t count, const Hit& h, int material,
                            int glow, bool restoring) {
    // Only typed numbers produced by the server are allowed into this call.
    std::ostringstream call;
    Vec p = h.preview.center;
    call << std::setprecision(16) << "host.action(" << player << ',' << key << ',' << count << ','
         << h.target << ',' << int(h.canPlace) << ',' << p.x << ',' << p.y << ',' << p.z << ','
         << material << ',' << int(planet.ocean && p.length() < planet.radius) << ',' << glow << ',' << int(restoring) << ')';
    return run(call.str());
}
} // namespace skybox
