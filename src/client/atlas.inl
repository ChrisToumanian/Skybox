// Included inside Game. Browsing a map must never switch the camera,
// prediction world, or the server's nearby scene subscription.
bool atlasCapable=false;
int watchedMap=-1;
Planet mapHome;
std::optional<Planet> remotePlanet;
std::vector<UiState::TravelPin> localPins;
Vec entryPoint;
std::optional<Vec> localSpawn;
struct MapBatch {
    int slot=-1;
    bool players=false;
    std::vector<UiState::TravelPin> pins;
    std::optional<Vec> spawn;
} mapBatch;

const Planet& selectedPlanet() const {
    return remotePlanet ? *remotePlanet : planet;
}
void restoreLocalMap() {
    remotePlanet.reset();
    ui.remoteMap=ui.mapHasSpawn=ui.mapMenu=false;
    ui.mapShowSelf=true;
    ui.mapBody=planet.bodyIndex;
    ui.mapPlayers.clear();
    ui.travelPins=localPins;
    ui.setHome(localSpawn.value_or(entryPoint),localSpawn.has_value());
}
void stopMap() {
    if (watchedMap>=0 && net) net->sendLine("WATCHMAP",-1);
    watchedMap=-1;
    restoreLocalMap();
}
void resetMap() {
    watchedMap=-1;
    localPins.clear();
    localSpawn.reset();
    ui.mapBodies={};
    restoreLocalMap();
}
void selectMap(int slot) {
    ui.targetMap=ui.panning=ui.mapDragged=ui.mapMenu=false;
    ui.mapPlayers.clear();
    ui.mapBody=slot;
    if (slot==planet.bodyIndex) {
        restoreLocalMap();
        if (net) net->sendLine("SURVEY");
    } else {
        remotePlanet=visiting && visiting->bodyIndex==slot ? *visiting : bodyPlanet(mapHome,slot);
        ui.remoteMap=true;
        ui.mapHasSpawn=ui.sharedSpawn=false;
        ui.travelPins.clear();
    }
    const auto& p=selectedPlanet();
    ui.mapShowSelf=slot==cameraPlanet().bodyIndex;
    ui.mapAirless=p.lunar;
    ui.mapTitle=slot ? systemSpec(p).bodies[slot].name(slot) : ui.worldName;
    renderer->ui.prepareMap(p);
    renderer->ui.cached.clear();
    if (net && atlasCapable) {
        watchedMap=slot;
        net->sendLine("WATCHMAP",slot);
    }
    ui.mapZoom=(atlasCapable || skew || !ui.travelPins.empty() || (ui.sharedSpawn && ui.travelCapable))
        ? 1. : std::clamp(p.radius / 3400., 2., 128.);
    centerMap();
}
void openMap() {
    ui.mapBodies={};
    if (atlasCapable) {
        const auto spec=systemSpec(planet);
        for (int i=0;i<spec.count;++i)
            if (spec.bodies[i].kind!=2) ui.mapBodies[i]=spec.bodies[i].name(i);
    }
    selectMap(cameraPlanet().bodyIndex);
}
// The host serializes complete snapshots. Stage them to keep pins stable
// until the last row, and ignore in-flight replies for a previous selection.
bool receiveMap(const std::string& key,std::istringstream& data) {
    if (key=="ATLAS_BEGIN" || key=="ATLAS_PLAYERS") {
        mapBatch={};
        mapBatch.players=key=="ATLAS_PLAYERS";
        return bool(data>>mapBatch.slot) && mapBatch.slot>=0 && mapBatch.slot<mapBodyCount;
    }
    if (mapBatch.slot<0) return false;
    if (key=="ATLAS_END" || key=="ATLAS_DONE") {
        if ((key=="ATLAS_DONE")!=mapBatch.players) return false;
        if (ui.mapOpen() && mapBatch.slot==watchedMap) {
            if (mapBatch.players) ui.mapPlayers.swap(mapBatch.pins);
            else if (ui.remoteMap) {
                ui.travelPins.swap(mapBatch.pins);
                ui.mapHasSpawn=ui.sharedSpawn=mapBatch.spawn.has_value();
                if (mapBatch.spawn) ui.setHome(*mapBatch.spawn,true);
            }
        }
        mapBatch={};
        return true;
    }
    Vec foot;
    if (!(data>>foot) || !(foot.length()>0. && foot.length()<maxPlanetRadius*3.)) return false;
    if (key=="ATLAS_SPAWN" && !mapBatch.players) {
        mapBatch.spawn=foot;
        return true;
    }
    std::string name;
    if (!std::getline(data>>std::ws,name)) return false;
    name=travelName(name); // sendLine appends a separator after the final field.
    if (key!=(mapBatch.players ? "ATLAS_PLAYER" : "ATLAS_PIN") ||
        (mapBatch.players ? !validName(name) : name.empty()) ||
        mapBatch.pins.size()>=(mapBatch.players ? 64 : maxTravelPins)) return false;
    mapBatch.pins.push_back({name,foot});
    return true;
}

struct MapDestination {
    bool player=false;
    std::string name;
} pressedDestination;
MapDestination mapDestination() const {
    if (!ui.canUsePins()) return {};
    int id=travelPinAt(ui,win.w,win.h,ui.mx,ui.my);
    if (id<=-3) return {true,ui.mapPlayers.at(-3-id).name};
    if (id==-1) return {false,"Spawn"};
    if (id>=0) return {false,ui.travelPins.at(id).name};
    return {};
}
void releaseMapDestination() {
    const auto hit=mapDestination();
    if (hit.name.empty() && pressedDestination.name.empty()) {
        if (ui.canTeleport) chooseMapSpot(ui,win.w,win.h);
        return;
    }
    if (!net || hit.name!=pressedDestination.name || hit.player!=pressedDestination.player) return;
    if (ui.page==Page::Edit) saveEdit();
    if (hit.player) net->sendLine("TPPLAYER",hit.name);
    else if (atlasCapable) net->sendLine("TPPINTO",ui.mapBody,hit.name);
    else net->sendLine("TP",hit.name);
    closeMap();
}
