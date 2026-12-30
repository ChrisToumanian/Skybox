#pragma once
#include "gl.hpp"
#include "editor.hpp"
#include "map.hpp"
#include "environment.hpp"
#include "wardrobe.hpp"
#include "seating.hpp"
#include "doors.hpp"
#include "xr.hpp"
#include "vr_panels.hpp"
#include <map>
#include <utility>
namespace skybox {
enum class CursorGlyph { Wheel, Paddle, Seat, PowerOn, PowerOff, OpenDoor, CloseDoor, Edit, Trash, Count };
CursorGlyph interactionGlyph(int slot, bool powered, bool passenger, bool isDoor);

enum class Page { Welcome, Connecting, Play, Paused, Settings, Build, Map, Edit, Environment };
using KeySet = std::array<int, 15>;
inline constexpr KeySet defaultKeys = {'E', VK_TAB, 'F', VK_SPACE, 'R', 'M', 'V', 'W',
                                       'S', 'A', 'D', VK_SHIFT, VK_CONTROL, 'P', 'Y'};
inline constexpr const char* actions[] = {"Backpack", "Play / Build", "Accessory", "Jump / Rise",
                                          "Finish", "Map", "Microphone", "Forward",
                                          "Back", "Left", "Right", "Sprint", "Dive", "Player gear", "Skew (admin)"};
inline bool bindable(int code) {
    return (code >= 'A' && code <= 'Z') || code == VK_SPACE || code == VK_CONTROL || code == VK_SHIFT ||
           code == VK_TAB;
}
inline std::string keyName(int code) {
    switch (code) {
    case VK_TAB:
        return "Tab";
    case VK_CONTROL:
        return "Ctrl";
    case VK_SPACE:
        return "Space";
    case VK_SHIFT:
        return "Shift";
    default:
        return std::string(1, char(code));
    }
}

inline constexpr int presetMinutes[] = {390, 720, 1110, 1320};
struct WorldControls {
    uint32_t seed = 0;
    int radius = defaultPlanetRadius, currentRadius = defaultPlanetRadius;
    bool solar=false, allBiomes=true, currentAll=true, systemEnabled=true;
    int bodyIndex=0;
    bool sizing = false, fromSettings = false;
    int minute = 0, weather = 0, weatherMask=63;
    bool weatherChanged = false, sent = false;
    bool changed = false, sliding = false, typing = false, confirm = false, waiting = false;
    bool naming = false;
    std::string input, status, name;
    bool valid() const {
        return !input.empty() && input.size() <= 10 && input.find_first_not_of("0123456789") == std::string::npos &&
               std::stoull(input) <= UINT32_MAX && (std::stoull(input) != seed || radius != currentRadius || allBiomes != currentAll);
    }
};
enum Button {
    None,
    Address,
    Name,
    Connect,
    OpenSettings,
    OpenWorld,
    Disconnect,
    Quit,
    ToggleTags,
    AntiAliasOff, AntiAliasStandard, AntiAliasHigh,
    ToggleVR,
    ApplySettings,
    CancelSettings,
    ClosePanel,
    MapView,
    Radar,
    InventoryTab,
    BuildingTab,
    DecorationsTab,
    FoliageTab,
    FunctionalTab,
    VehiclesTab,
    EquipmentTab,
    ClothingTab,
    DockBody,
    Accessory,
    ScrollTrack,
    PlayerClose, MenuBody, MenuClose, MenuButton, BackpackButton, UtilityBody, AttachedItem,
    Control = 40,
    SizeField = 45,
    Axis = 48,
    Garment = 60,
    KeyPanel = 70,
    Defaults,
    KeyboardTab,
    ControllerTab,
    VrTab, VrHand, VrTurn, VrSteady, VrReset,
    KeyButton = 80,
    Swatch = 100,
    Hand = 110,
    PanelBody = 120,
    BarBody,
    PaletteBody,
    PlayerBody,
    VariantBody, VariantSwatch = 130,
    TypeChoice = 140, SkinChoice = 142, HairChoice = 150,
    Item = 260,
    Teleport = 210,
    WorldBack, TimeBar, SeedInput, RandomSeed, SwitchSeed, WorldCancel, WorldConfirm,
    TimePreset = 220, WeatherChoice = 224, WorldNameInput = 230, SetSpawn, CircumferenceBar, DefaultCircumference,
    ActionSlot = 240,
    TerrainButton = 250,
    GridToggle = TerrainButton + int(TerrainTool::Clear) + 1, MapClose,
    WorldTab=7860, SolarTab, AllBiomes, BodyTravel,
    MapSelector=7880, MapDismiss, MapBodyRow,
    WelcomeContinue=7890,
    GeneralTab=7900, GraphicsTab, GroundDensityBar, TreeVisibilityBar,
    AudioTab=8000, MicSelect, SpeakerSelect, MicToggle, AudioUp, AudioDown, AudioRow,
    VrKey = 10000
};
inline constexpr int mapBodyCount=7;
inline bool isMapButton(int id) {
    return id==MapClose || id==MapView || id==Radar || id==Teleport ||
           (id>=MapSelector && id<MapBodyRow+mapBodyCount);
}
// Keep editing in the same handlers as the desktop fields. Only the
// physical arrangement of characters and special keys belongs to the panel.
inline constexpr char vrKeys[]="1234567890qwertyuiopasdfghjkl-zxcvbnm./:";
inline constexpr char vrShiftKeys[]="!@#$%^&*()QWERTYUIOPASDFGHJKL_ZXCVBNM,?+";
static_assert(sizeof(vrKeys)==41 && sizeof(vrShiftKeys)==sizeof(vrKeys));
enum { VrCaps=VrKey+40, VrSpace, VrErase, VrClear, VrDone };
struct UiState {
    struct ChatLine {
        std::wstring sender, body;
        bool adminCommand=false;
    };
    std::vector<ChatLine> chat;
    // One live line per speaker, independent of scrollback and the chat panel.
    struct Speech {
        std::wstring text;
        double until;
    };
    std::map<std::string, Speech> speech;
    double chatTime = 0;
    std::wstring chatInput;
    bool chatting = false, chatVisible = false;
    unsigned chatRevision = 0;
    int chatScroll = 0;
    WorldControls world;
    std::string worldName;
    bool canFly = false, canTeleport = false, targetMap = false, mapDragged = false;
    int mapDownX = 0, mapDownY = 0;
    double targetX = 0, targetY = 0;
    bool radar = false, spawnCapable = false, sharedSpawn = false;
    struct TravelPin {
        std::string name;
        Vec foot;
    };
    std::vector<TravelPin> travelPins, mapPlayers;
    // Same slots as the solar system. Unavailable bodies have no menu entry.
    std::array<std::string,mapBodyCount> mapBodies{};
    int mapBody=0;
    bool mapMenu=false, mapHasSpawn=false, mapShowSelf=true;
    // Occupied 16384 x 8192 map cells, independent of the local object list.
    std::vector<std::pair<int,int>> settlements;
    bool travelCapable = false, teleportPolicy = false;
    // Earlier servers always allow named pins, even with coordinates disabled.
    bool canUsePins() const { return travelCapable && (!teleportPolicy || canTeleport); }
    double homeX = .5, homeY = .5;
    void setHome(Vec point, bool shared) {
        auto n = unit(point);
        homeX = .5 + atan2(n.z, n.x)/(24.*solarRad);
        homeY = acos(std::clamp(n.y,-1.,1.))/(12.*solarRad);
        sharedSpawn = shared;
    }
    int solarMinute = 0, climate = 0;
    double weatherSecond = 0;
    cartography::radar::Band localWeather = cartography::radar::clear;
    Forecasts radarFronts;
    KeySet bindings = defaultKeys, draftKeys = defaultKeys;
    bool keyPage = false, controllerPage = false, admin = false, flying = false;
    int picking = -1;
    int physical(int logical) const {
        for (int i = 0; i < int(bindings.size()); ++i)
            if (defaultKeys[i] == logical)
                return bindings[i];
        return logical;
    }
    int logical(int code) const {
        for (int i = 0; i < int(bindings.size()); ++i)
            if (bindings[i] == code)
                return defaultKeys[i];
        // Clear has a fixed shortcut like 7-9. An explicit binding to C wins.
        return code != 'C' && bindable(code) ? 0 : code;
    }

    Page page = Page::Welcome;
    bool backpackOpen = false, playerOpen = false, toolsOpen = false;
    static constexpr int actionCount = 10, toolCount = 5, terrainCount = GridToggle - TerrainButton;
    bool canClearScenery = false;
    static constexpr unsigned terrainColors[terrainCount] = {0xff84edbb,0xffffac81,0xff8edaff,0xffffd477};
    bool terrainReady = false;
    bool canSnap = false, gridSnap = false;
    int terrainTool = -1;
    double brushRadius = 8.;
    bool hasTerrainTools() const { return toolsOpen && !inVehicle && terrainReady && hasBlocks && labels[2]!="-"; }
    bool sculpting() const { return page == Page::Build && hasTerrainTools() && terrainTool >= 0; }
    int buildSlots() const { return toolCount + (hasTerrainTools() ? terrainCount-int(!canClearScenery) : 0); }
    static int buildButton(int slot) {
        return slot < toolCount ? Control+slot : TerrainButton+slot-toolCount;
    }
    std::array<int, actionCount> shortcuts{materialCount + 1};
    bool inVehicle = false, drivingCar = false, passenger = false, headlights = false;
    int vehicleActions() const { return inVehicle ? (drivingCar ? 4 : 1) : 0; }
    enum class Quick { Empty, Map, Fly, Gear, Build, Chat, Center };
    Quick quickAction(int slot) const {
        // Keep the user's bindings. Fill vacant slots only while wearing a headset.
        if (!vrActive || inVehicle || slot<0 || slot>=actionCount || shortcuts[slot]) return Quick::Empty;
        int free=0;
        for (int i=0;i<slot;++i) if (!shortcuts[i]) ++free;
        for (auto action : {Quick::Map,Quick::Fly,Quick::Gear,Quick::Build,Quick::Chat,Quick::Center}) {
            if (action==Quick::Fly && !canFly) continue;
            if (free--==0) return action;
        }
        return Quick::Empty;
    }
    int barSlots() const { return inVehicle ? vehicleActions() : actionCount; }
    bool firstPerson = false, slewing=false, canLand=false, mapAirless=false, remoteMap=false;
    std::string mapTitle;
    CursorGlyph crosshairAction = CursorGlyph::Count;
    bool buildMode() const { return page == Page::Build || page == Page::Edit; }
    bool scene() const { return page == Page::Play || buildMode(); }
    bool floatingSettings = false, floatingMap = false;
    bool mapOpen() const { return page==Page::Map || floatingMap; }
    bool mapTarget() const { return page==Page::Map || (floatingMap && space.target==Pane::Map); }
    bool settingsOpen() const { return page==Page::Settings || floatingSettings; }
    bool workspace() const { return scene() || (vrActive && inWorld && page==Page::Paused); }
    bool catalog() const { return workspace() && backpackOpen; }
    bool gear() const { return workspace() && playerOpen; }
    bool menu() const { return catalog() || gear(); }
    bool environment() const { return page == Page::Environment; }
    bool worldInput() const { return environment() && (world.typing || world.confirm); }
    std::string address = "127.0.0.1:25565", message;
    bool editing = false, selectAll = false, hasBlocks = true, tool = false, help = false;
    bool welcomeControls = false;
    std::array<std::string, 4> labels{"Concrete", "Place", "Remove", "Change finish"};
    int hover = 0, material = 0;
    bool naming = false;
    std::string player, draft;
    bool showTags = true, draftTags = true, inWorld = false;
    bool draftVR = false;
    bool vrPage=false, vrActive=false, vrPointer=false, vrPressed=false;
    bool vrTyping=false, vrCaps=false;
    VrWorkspace space;
    bool audioPage=false, voiceAvailable=false, micLive=false;
    std::map<std::string,double> speaking;
    std::array<std::vector<std::string>,2> devices;
    std::array<int,2> selectedDevice{};
    int dropdown=-1, deviceScroll=0;
    std::string audioIssue;
    int utilityWidth() const {
        if (inVehicle) return voiceAvailable ? 50 : 0;
        // Gap and padding, then backpack, optional VR settings and microphone.
        return 14 + 42 * (1 + int(vrActive) + int(voiceAvailable));
    }
    void scrollAudio(int amount) {
        if (dropdown>=0) deviceScroll=std::clamp(deviceScroll+amount,0,
            std::max(0,int(devices[dropdown].size())-4));
    }
    VrOptions draftControls;
    int vrSlot=0;
    float vrDelete=0;
    std::string vrIssue;
    EditTool edit;
    bool canFurnish = false, canEdit = false, canWood = false;
    unsigned wood = 0;
    uint32_t wardrobe = 0;
    // Raw client coordinates captured once on clicking the item, so the
    // palette stays still as the cursor moves from the tile onto a swatch.
    int variantItem = 0, variantX = 0, variantY = 0;
    std::array<unsigned, materialCount> finishes{};
    bool variantWood() const { return variantItem == 3 && canWood; }
    int variantCount() const;
    int variantIndex() const;
    void applyVariant(int choice);
    int scroll = 0;
    bool showPalette() const {
        return page == Page::Edit && mode == EditTool::paintMode;
    }
    bool woodPalette() const {
        return canWood && (page == Page::Edit ? edit.source.finish / 2 == 2 : material == 2);
    }
    int colors() const { return woodPalette() ? int(woodCount) : int(basicPaints); }
    bool canBuild() const { return hasBlocks || (canFurnish && std::any_of(
        assets.begin()+tv, assets.end(), [](const auto& asset) {return asset.ready;})); }
    bool available(int index) const {
        if (index < 0 || index >= materialCount) return false;
        if (index < tv && !hasBlocks) return false;
        if (index == 4)
            return hasModel;
        return index < tv || (canFurnish && assets[index].ready);
    }
    static Button materialTab(int slot) {
        if (foliage(slot)) return FoliageTab;
        if (vehicle(slot)) return VehiclesTab;
        if (aFrameCabin(slot)) return BuildingTab;
        if (seating(slot) || door(slot) || eventRole(slot)) return FunctionalTab;
        return building(slot) ? BuildingTab : DecorationsTab;
    }
    bool materialCategory() const { return category >= BuildingTab && category <= VehiclesTab; }
    int buildRow(int index) const {
        if (category == FoliageTab) {
            // Stable alphabetical order, even on servers with different pack histories.
            if (index >= 0 && (!available(index) || !foliage(index))) return -1;
            int row = 0;
            for (int n=tv; n<materialCount; ++n) {
                if (!foliage(n) || !available(n)) continue;
                if (index<0 || assets[n].name<assets[index].name ||
                    (assets[n].name==assets[index].name && n<index)) ++row;
            }
            return row;
        }
        constexpr int first[] = {0, 1, 2, 5, 3, 4};
        int row = 0;
        for (int n = 0; n < materialCount; ++n) {
            int slot = n < tv ? first[n] : n;
            if (!available(slot) || materialTab(slot) != category)
                continue;
            if (slot == index)
                return row;
            ++row;
        }
        return index < 0 ? row : -1;
    }
    static constexpr int columns = 6, visibleRows = 4;
    int items() const {
        if (materialCategory()) return buildRow(-1);
        switch (category) {
        case EquipmentTab: return 2;
        case ClothingTab: return 6;
        default: return 0;
        }
    }
    int rows() const { return (items() + columns - 1) / columns; }
    int overflow() const { return std::max(0, rows() - visibleRows); }
    Button category = InventoryTab;
    Appearance look;
    int outfit = 126; // Hat belongs in the backpack until equipped.
    bool flash = false, hasFlashlight = true, canWear = false, canShareLight = false;
    bool attached = false;
    int drag = -1, dragX = 0, dragY = 0, origin = -1;
    bool dragging() const {
        const int slop=vrActive ? 14 : 4;
        return drag > 0 && (abs(mx - dragX) > slop || abs(my - dragY) > slop);
    }
    std::array<int, 2> hands{-1, -1};
    static constexpr int defaultAA=2;
    int aa = defaultAA, draftAA = defaultAA;
    // The renderer uses percentages of the original density and range.
    // The two sliders display a normalized fraction of the available range.
    static constexpr int vegetationMax=500, vegetationDefault=vegetationMax/2;
    int groundDensity=vegetationDefault, treeVisibility=vegetationDefault;
    int draftGroundDensity=vegetationDefault, draftTreeVisibility=vegetationDefault;
    bool graphicsPage=false;
    int graphicsSlider=None;
    void setVegetation(int id,int value) {
        if (id==GroundDensityBar) draftGroundDensity=std::clamp(value,0,vegetationMax);
        if (id==TreeVisibilityBar) draftTreeVisibility=std::clamp(value,0,vegetationMax);
    }
    int mode = 0, mx = 0, my = 0;
    bool hasModel = true, panning = false;
    double mapX = .5, mapY = .5, mapZoom = 1., playerX = .5, playerY = .5;
};
inline bool isAction(int id) {
    return id >= ActionSlot && id < ActionSlot + UiState::actionCount;
}
// Item indices map to stable material IDs plus one. Player slots use the
// same indices for drag and drop, independently of their screen positions.
constexpr int flashlightItem = materialCount + 1, firstClothing = flashlightItem + 1,
              backpackItem = firstClothing + 6, lastItem = backpackItem;
inline constexpr const char* garments[] = {"Hat", "Shirt", "Jacket", "Gloves", "Pants", "Shoes", "Backpack"};
inline constexpr int garmentCount = int(std::size(garments));
static_assert(firstClothing + garmentCount - 1 == lastItem);
static_assert(garmentCount == cloth::Count);
inline int UiState::variantCount() const {
    if (variantItem >= firstClothing && variantItem <= lastItem) return menu() ? 8 : 0;
    if (!catalog() || !available(variantItem - 1)) return 0;
    return variantWood() ? int(woodCount) : int(basicPaints);
}
inline int UiState::variantIndex() const {
    const int count = variantCount();
    if (!count) return 0;
    if (variantItem >= firstClothing) return wardrobeIndex(wardrobe, variantItem - firstClothing);
    const unsigned index = variantWood() ? wood : finishes[variantItem - 1];
    return index < unsigned(count) ? int(index) : 0;
}
inline void UiState::applyVariant(int choice) {
    if (choice < 0 || choice >= variantCount()) return;
    if (variantItem >= firstClothing)
        wardrobe = withWardrobeColor(wardrobe, variantItem - firstClothing, choice);
    else if (variantWood())
        wood = unsigned(choice);
    else
        finishes[variantItem - 1] = unsigned(choice);
}
inline bool isItem(int id) {
    return id > Item && id <= Item + lastItem;
}
inline bool isHand(int id) {
    return id == Hand || id == Hand + 1;
}
inline bool isGarment(int id) {
    return id >= Garment && id < Garment + garmentCount;
}
inline bool holds(const UiState& a, int item) {
    if (item == flashlightItem)
        return a.hasFlashlight;
    if (item >= firstClothing)
        return (a.outfit & (1 << (item - firstClothing))) != 0;
    return a.hands[0] == item || a.hands[1] == item;
}
inline bool accepts(int id, int item) {
    if (item >= firstClothing)
        return isGarment(id) && id == Garment + item - firstClothing;
    if (item == flashlightItem)
        return id == Accessory;
    return isHand(id) && item > 0;
}
void chooseMapSpot(UiState&, int w, int h);
// -2 is empty space, -1 spawn, nonnegative values index travelPins.
// Player markers use -3-index into mapPlayers.
int travelPinAt(const UiState&, int w, int h, int x, int y);
std::pair<int,int> travelLabelCenter(const UiState&,int w,int h,int id);
void stepWorldSize(WorldControls&, int direction);
void changeWorldSlider(UiState&, int w, int h, int x);
void changeVegetation(UiState&, int w, int h, int x);
bool overDock(const UiState&, int w, int h, int x, int y);
void scrollList(UiState&, int w, int h, int y);
void panMap(UiState&, int w, int h, int dx, int dy);
int hitButton(int w, int h, int x, int y, const UiState&);
void layoutVR(UiState& state,int w,int h,Vec eye,Frame axes,Vec up);
struct Ui {
    struct Brand;
    std::unique_ptr<Brand> brand;
    ULONG_PTR gdip = 0;
    GLuint texture = 0, tagAtlas = 0;
    std::array<GLuint,paneCount> panelTextures{};
    std::array<GLuint,size_t(CursorGlyph::Count)> actionTextures{};
    std::vector<std::string> tagNames;
    std::vector<int> tagWidths;
    struct Bubble {
        GLuint texture = 0;
        int width = 0, height = 0;
        std::wstring text;
        void render(const std::wstring& line);
    };
    std::map<std::string, Bubble> bubbles;
    void drawTags(int w, int h, const TrackedPose& camera, const StereoEye* eye, double lens, double cameraFar,
                  const std::vector<Visitor>& people, const Visitor* self,
                  const UiState& state, gl::Program& shader);
    std::atomic_bool cancelMap{false}, cancelDetail{false};
    std::future<cartography::RegionImage> pendingMap, pendingDetail;
    cartography::RegionImage atlas, detail, detailRequest;
    double lastMapX=.5, lastMapY=.5, lastZoom=0;
    uint64_t mapMotionUntil=0;
    std::string mapPanelKey;
    std::string vrMapKey;
    Planet mapPlanet{};
    void prepareMap(const Planet&);
    std::string cached;
    float chatTop = 0;
    Ui();
    ~Ui();
    uint64_t buildRevision = 0;
    void draw(int w, int h, const UiState& state, const Blocks& blocks);
    void loadIcon(int slot, const std::string& png);
    HCURSOR actionCursor(CursorGlyph glyph);
    GLuint actionTexture(CursorGlyph glyph);
    void screenshot(int w, int h, const fs::path& path, HCURSOR cursor=nullptr, int x=0, int y=0);
};
} // namespace skybox
