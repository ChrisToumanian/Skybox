#include "ui.hpp"
#include "solar.hpp"
#include <map>
#include <string_view>
#include "forms.hpp"
#include "environment.hpp"
#include <objidl.h>
#include <shlwapi.h>
#include <wrl/client.h>
using std::max;
using std::min;
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4458)
#endif
#include <gdiplus.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif
#include <stdexcept>
using namespace Gdiplus;

namespace skybox {
namespace {


// Draw the interaction beside a physical pointer tip. The dark outside stroke
// keeps the marks legible over both sunlit stone and shadowed interiors.
void paintCursor(Graphics& g, CursorGlyph glyph, float scale, bool pointer=true) {
    const Color light(255,251,252,254), edge(255,22,26,33);
    const Color ink=glyph==CursorGlyph::Edit ? Color(255,125,239,226) :
                    glyph==CursorGlyph::Trash ? Color(255,255,124,94) : light;
    if (pointer) g.Clear(Color(0,0,0,0));
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.ScaleTransform(scale,scale);
    auto saved=g.Save();
    g.TranslateTransform(20.5f,20.5f);
    if (glyph==CursorGlyph::Paddle) g.RotateTransform(41);
    for (bool outline : {true,false}) {
        Pen stroke(outline ? edge : ink,outline ? 4.8f : 2.2f);
        stroke.SetLineCap(LineCapRound,LineCapRound,DashCapRound);
        if (glyph==CursorGlyph::Edit) {
            stroke.SetLineJoin(LineJoinRound);
            for (float x : {-1.f,1.f}) for (float y : {-1.f,1.f}) {
                const PointF corner[]={{3.f*x,7.f*y},{7.f*x,7.f*y},{7.f*x,3.f*y}};
                g.DrawLines(&stroke,corner,3);
            }
        } else if (glyph==CursorGlyph::Trash) {
            stroke.SetLineJoin(LineJoinRound);
            const PointF handle[]={{-3,-5},{-3,-9},{3,-9},{3,-5}};
            g.DrawLines(&stroke,handle,4);
            g.DrawLine(&stroke,-8.f,-5.f,8.f,-5.f);
            const PointF bin[]={{-6,-1},{6,-1},{5,8},{-5,8}};
            SolidBrush fill(outline ? edge : ink);
            g.FillPolygon(&fill,bin,4);
            g.DrawPolygon(&stroke,bin,4);
            if (!outline) {
                Pen slit(edge,1.8f);
                slit.SetLineCap(LineCapRound,LineCapRound,DashCapRound);
                for (float x : {-2.f,2.f}) g.DrawLine(&slit,x,1.f,x,6.f);
            }
        } else if (glyph==CursorGlyph::Wheel) {
            g.DrawEllipse(&stroke,-8.5f,-8.5f,17.f,17.f);
            g.DrawLine(&stroke,0.f,1.f,0.f,8.5f);
            for (float side : {-1.f,1.f})
                g.DrawLine(&stroke,0.f,1.f,side*8.25f,-1.5f);
            g.DrawEllipse(&stroke,-1.f,0.f,2.f,2.f);
        } else if (glyph==CursorGlyph::Paddle) {
            g.DrawLine(&stroke,-2.4f,-10.f,2.4f,-10.f);
            g.DrawLine(&stroke,0.f,-10.f,0.f,4.f);
            GraphicsPath blade;
            blade.AddBezier(-2.1f,9.f,-3.2f,3.f,-2.2f,1.f,0.f,0.f);
            blade.AddBezier(0.f,0.f,2.2f,1.f,3.2f,3.f,2.1f,9.f);
            blade.CloseFigure();
            SolidBrush fill(outline ? edge : light);
            g.FillPath(&fill,&blade);
            g.DrawPath(&stroke,&blade);
        } else if (glyph==CursorGlyph::Seat) {
            for (float side : {-1.f,1.f})
                g.DrawLine(&stroke,6.f*side,-7.f,6.f*side,7.f);
            for (float y : {-7.f,-3.f,2.f})
                g.DrawLine(&stroke,-8.f,y,8.f,y);
        } else if (glyph==CursorGlyph::OpenDoor || glyph==CursorGlyph::CloseDoor) {
            // Door in perspective. The arrow points into the opening to
            // close it and away from the latch to open it.
            const PointF jamb[]={{-8,7},{-8,-8},{4,-8},{4,-5}};
            const PointF leaf[]={{-8,-8},{-2,-5},{-2,9},{-8,7}};
            g.DrawLines(&stroke,jamb,4);
            g.DrawLines(&stroke,leaf,4);
            g.DrawLine(&stroke,1.f,1.f,9.f,1.f);
            const bool open=glyph==CursorGlyph::OpenDoor;
            for (float y : {-2.f,4.f})
                g.DrawLine(&stroke,open?6.f:4.f,y,open?9.f:1.f,1.f);
        } else {
            g.DrawArc(&stroke,-8.f,-7.f,16.f,16.f,-48.f,276.f);
            g.DrawLine(&stroke,0.f,-9.f,0.f,-1.f);
        }
    }
    if (glyph==CursorGlyph::PowerOff) {
        Pen border(edge,4.6f), slash(light,2.f);
        g.DrawLine(&border,-7.f,8.f,7.f,-7.f);
        g.DrawLine(&slash,-7.f,8.f,7.f,-7.f);
    }
    g.Restore(saved);
    if (!pointer) return;
    const PointF arrow[]={{1.25f,1.25f},{2,15},{5.5f,11.5f},{8,16.5f},
                          {10.5f,15.3f},{8,10},{13,10}};
    Pen outline(edge,2.6f);
    outline.SetLineJoin(LineJoinRound);
    SolidBrush paper(light);
    g.DrawPolygon(&outline,arrow,int(std::size(arrow)));
    g.FillPolygon(&paper,arrow,int(std::size(arrow)));
}

HCURSOR makeCursor(CursorGlyph glyph) {
    const int side=std::clamp(GetSystemMetrics(SM_CXCURSOR),32,128);
    BITMAPINFO info{};
    info.bmiHeader={sizeof(BITMAPINFOHEADER),side,-side,1,32,BI_RGB};
    void* pixels=nullptr;
    auto color=CreateDIBSection(nullptr,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
    if (!color) return nullptr;
    HCURSOR result=nullptr;
    const BYTE clearMask[128*128/8]{};
    if (auto mask=CreateBitmap(side,side,1,1,clearMask)) {
        // A top-down premultiplied BGRA DIB preserves antialiased edges.
        {
            Bitmap image(side,side,side*4,PixelFormat32bppPARGB,static_cast<BYTE*>(pixels));
            Graphics g(&image);
            paintCursor(g,glyph,side/32.f);
        }
        DWORD tip=DWORD(MulDiv(side,1,32));
        ICONINFO icon{FALSE,tip,tip,mask,color};
        result=CreateIconIndirect(&icon);
        DeleteObject(mask);
    }
    DeleteObject(color);
    return result;
}
} // namespace
struct Ui::Brand {
    std::array<std::unique_ptr<Bitmap>, materialCount> icons;
    std::array<HCURSOR,size_t(CursorGlyph::Count)> cursors{};
    ~Brand() {
        for (auto cursor : cursors) if (cursor) {
            if (GetCursor()==cursor) SetCursor(LoadCursor(nullptr,IDC_ARROW));
            DestroyCursor(cursor);
        }
    }
    // Local equipment has no server pack. Cache its studio renders on
    // demand, using the same slot and dye indices as the worn outfit.
    std::array<std::unique_ptr<Bitmap>, garmentCount*8+1> equipment;
    Bitmap* gearIcon(int slot, int dye) {
        auto& bitmap=equipment.at(slot*8+dye);
        if (!bitmap) {
            auto file=home()/"assets"/"gear"/(std::to_string(slot)+"-"+std::to_string(dye)+".png");
            bitmap=std::make_unique<Bitmap>(file.c_str());
        }
        return bitmap->GetWidth() ? bitmap.get() : nullptr;
    }
    int pictured = -1;
    uint32_t picturedWardrobe = 0;
    Appearance picturedLook;
    int cardItem = 0, cardX = 0, cardY = 0;
    uint64_t cardOpened = 0;
    std::unique_ptr<Bitmap> portrait;
    std::unique_ptr<Bitmap> title;

    Brand() {
        auto logo = std::make_unique<Bitmap>((home() / "assets" / "skybox.png").c_str());
        if (logo->GetLastStatus() == Ok && logo->GetWidth() && logo->GetHeight())
            title = std::move(logo);
    }

    // The equipment panel is a cached GDI+ overlay. Project the actual
    // traveler into it once per change of clothes, with fixed studio light.
    Bitmap* dressingRoom(int outfit, uint32_t wardrobe, Appearance look) {
        if (pictured == outfit && picturedWardrobe == wardrobe && picturedLook.code()==look.code()) return portrait.get();
        Visitor player;
        player.foot = {0,1,0};
        player.forward = unit({.265,0,1});
        player.outfit = outfit;
        player.wardrobe = wardrobe;
        player.look = look;
        player.movement = 0;
        Mesh mesh;
        traveler(mesh, Chart{Frame{},player.foot}, player);
        constexpr int w=264, h=456;
        const Vec key=unit({-.59,.76,.73}), rim=unit({.89,.25,-.45});
        for (auto& v : mesh.vertices) {
            Vec n=v.normal, tint=v.material;
            tint.x-=5;
            // This thumbnail bypasses the scene shader. Sample the iris
            // in the same coordinates so the eyes still read at icon size.
            if (v.uv.z==7.f) {
                double r=std::hypot(v.uv.x,v.uv.y);
                Vec iris=Vec{.045,.089,.184}+Vec{.064,.44,.62}*
                    (smooth(.38,.62,r)*(1.-smooth(.73,1.,r))*smooth(-.56,.82,-v.uv.y));
                tint=iris+(tint-iris)*smooth(.89,1.07,r);
            }
            double shade=.56+.55*max(0.,dot(n,key))+.11*n.y;
            double glint=std::pow(max(0.,dot(n,rim)),3);
            v.material=tint*shade+Vec{.23,.183,.14}*glint+Vec{.017,.022,.034};
            v.pos={w*.5+v.pos.x*238.,441.-(v.pos.y-v.pos.z*.065)*238.,v.pos.z+.065*v.pos.y};
        }
        auto image=std::make_unique<Bitmap>(w,h,PixelFormat32bppPARGB);
        Rect bounds(0,0,w,h);
        BitmapData data{};
        std::vector<float> z(w*h,-10.f);
        if (image->LockBits(&bounds,ImageLockModeWrite,PixelFormat32bppPARGB,&data)!=Ok)
            return nullptr;
        auto pixel=[&](int x,int y) {
            return reinterpret_cast<DWORD*>(static_cast<BYTE*>(data.Scan0)+y*data.Stride)+x;
        };
        for(int y=0;y<h;y++) std::fill_n(pixel(0,y),w,0u);
        auto channel=[](double c) {return DWORD(std::clamp(c,0.,1.)*255.+.5);};
        for (size_t k=0;k<mesh.indices.size();k+=3) {
            const auto& a=mesh.vertices[mesh.indices[k]];
            const auto& b=mesh.vertices[mesh.indices[k+1]];
            const auto& c=mesh.vertices[mesh.indices[k+2]];
            Vec p=a.pos, q=b.pos, r=c.pos;
            Vec u=q-p, v=r-p;
            double det=u.x*v.y-u.y*v.x;
            if (fabs(det)<1.e-7) continue;
            int x0=max(0,int(min({p.x,q.x,r.x}))), x1=min(w-1,int(max({p.x,q.x,r.x})));
            int y0=max(0,int(min({p.y,q.y,r.y}))), y1=min(h-1,int(max({p.y,q.y,r.y})));
            for (int y=y0;y<=y1;y++) for (int x=x0;x<=x1;x++) {
                double dx=x+.5-p.x, dy=y+.5-p.y;
                double s=(dx*v.y-dy*v.x)/det, t=(dy*u.x-dx*u.y)/det;
                if (s<0. || t<0. || s+t>1.) continue;
                float depth=float(p.z+u.z*s+v.z*t);
                if (depth<=z[y*w+x]) continue;
                z[y*w+x]=depth;
                Vec color=Vec(a.material)*(1.-s-t)+Vec(b.material)*s+Vec(c.material)*t;
                *pixel(x,y)=0xff000000 | (channel(color.x)<<16) | (channel(color.y)<<8) | channel(color.z);
            }
        }
        image->UnlockBits(&data);
        pictured=outfit;
        picturedWardrobe=wardrobe;
        picturedLook=look;
        portrait=std::move(image);
        return portrait.get();
    }
};
namespace {
constexpr DWORD ivory = 0xfff7f8f9, muted = 0xffc6cace, accent = 0xffffc283, dark = 0xff191b1e;
constexpr const char* weatherNames[] = {"Auto","Clear","Rain","Storm","Fog","Dust"};
// Logarithmic steps give the original small worlds enough room on the
// track. Stable stops let another resolution reselect exactly the same save.
// Extend below 4 km without changing any existing seed/radius pairs.
constexpr int originalMinimum = 4000, smallSteps = 72, sizeSteps = smallSteps+256;
double sizePosition(int radius) {
    if (radius < originalMinimum)
        return smallSteps * std::log(double(radius)/minPlanetRadius) /
               (sizeSteps * std::log(double(originalMinimum)/minPlanetRadius));
    return (smallSteps + 256.*std::log(double(radius)/originalMinimum)/std::log(double(maxNewRadius)/originalMinimum))/sizeSteps;
}
int sizeAt(double position) {
    const int step = int(std::round(std::clamp(position,0.,1.)*sizeSteps));
    if (step == std::round(sizePosition(defaultPlanetRadius)*sizeSteps)) return defaultPlanetRadius;
    if (step < smallSteps)
        return int(std::round(minPlanetRadius*std::pow(double(originalMinimum)/minPlanetRadius,double(step)/smallSteps)));
    return int(std::round(originalMinimum*std::pow(double(maxNewRadius)/originalMinimum,double(step-smallSteps)/256.)));
}
std::string radiusKm(int radius) {
    auto metres=std::to_string(1000+radius%1000).substr(1);
    while (!metres.empty() && metres.back()=='0') metres.pop_back();
    return std::to_string(radius/1000)+(metres.empty() ? "" : "."+metres)+" km";
}
struct Layout {
    float s, W, H, L, Y;
    static bool enlarged(const UiState& a) {
        return a.vrActive && (a.page==Page::Settings || a.page==Page::Paused ||
                              (a.scene() && !a.help));
    }
    Layout(int w, int h, bool compact = false, bool enlarge = false) {
        s = float(uiScale(w, h));
        if (enlarge) s = float(headsetScale(w,h));
        else if (compact) s = std::min(s * .86f, h / 926.f);
        W = w / s;
        H = h / s;
        L = std::max(38.f, W * .078f);
        Y = H * .69f;
    }
    static constexpr float swatchStep = 26, paletteSide = 3*swatchStep+12, columnPitch = 66;
    static constexpr float gridTop = 64, rowPitch = 88, gridHeight = rowPitch * UiState::visibleRows - 3;
    static constexpr float bagFooter = gridTop + gridHeight + 9, bagHeight = bagFooter + 39;
    static_assert(68 + 43 * (ClothingTab - InventoryTab) + 40 <= bagFooter);
    static constexpr float guideWidth = 368;
    RectF keyboardKey(int id,bool address) const {
        const float x=W*.5f-280, y=H*.5f-88;
        const int i=id-VrKey;
        // Give the two address separators the space usually occupied by "./:".
        if (address && i>=37 && i<40) {
            if (vrKeys[i]=='/') return {};
            return {x+392+(vrKeys[i]==':' ? 84.f : 0.f),y+141,79,42};
        }
        if (i<40) return {x+56*(i%10),y+47*(i/10),51,42};
        return {x+112*(id-VrCaps),y+188,107,42};
    }
    RectF settingsPanel(const UiState& a) const {
        const float width = 456 + (a.keyPage && !a.controllerPage ? guideWidth : 0);
        const float height = a.keyPage ? 432.f : 494.f;
        return {(W - width) * .5f, (H - height) * .5f, width, height};
    }
    RectF welcomePanel(const UiState& a) const {
        const float width=a.space.active ? 704.f : 510.f;
        return {(W-width)*.5f,(H-454)*.5f,width,454};
    }
    static RectF helpPanel(const UiState& a) {
        if (!a.inVehicle) return {25, 25, 337 + guideWidth, 524};
        return {25, 25, 337, a.drivingCar ? 296.f : a.passenger ? 176.f : 216.f};
    }
    // Span whole inventory columns so no partial neighbor or cut-off
    // label peeks out from behind the expanded tile.
    static float cardInset(RectF tile) {
        return tile.Width==60 ? 2*columnPitch+4-paletteSide : 4;
    }
    static RectF previewPane(RectF tile, RectF body) {
        const float x = body.X<tile.X ? body.GetRight() : tile.X-4;
        const float right = body.X<tile.X ? tile.GetRight()+4 : body.X;
        return {x,body.Y,right-x,body.Height};
    }
    static RectF swatch(RectF body, int i) {
        return {body.X+6+swatchStep*(i%3),body.Y+6+swatchStep*(i/3),swatchStep,swatchStep};
    }
    static RectF inventorySlot(float x, float y, int cell) {
        return {x + 91 + columnPitch * (cell % UiState::columns),
                y + gridTop + rowPitch * (cell / UiState::columns), 60, rowPitch - 3};
    }
    RectF variantTile(const UiState& a) const {
        const float x=a.variantX/s, y=a.variantY/s;
        RectF tile;
        if (a.gear() && a.variantItem>=firstClothing && rect(PlayerBody,a).Contains(x,y))
            tile = rect(Garment+a.variantItem-firstClothing,a);
        else if (a.catalog())
            tile = rect(Item+a.variantItem,a);
        return tile.Contains(x,y) ? tile : RectF(x,y,0,0);
    }
    RectF rect(int id, const UiState& a) const {
        if (id==WelcomeContinue && a.welcomeControls) {
            const auto panel=welcomePanel(a);
            return {panel.X+28,panel.GetBottom()-78,panel.Width-56,50};
        }
        if (id == VariantBody) {
            const int count = a.variantCount();
            if (!count) return {};
            const auto tile = variantTile(a);
            const float gap=cardInset(tile);
            const float left=tile.X-gap-paletteSide, right=tile.GetRight()+gap;
            // Open toward the center of the screen, except in the first
            // backpack column where the left side contains the tab controls.
            const bool preferLeft = a.catalog() && left >= rect(PanelBody,a).X+57;
            const bool fitsRight = right+paletteSide <= W-6;
            const float x=preferLeft || !fitsRight ? left : right;
            const float y=tile.Y+(tile.Height-paletteSide)/2;
            return {std::clamp(x,6.f,max(6.f,W-paletteSide-6)),
                    std::clamp(y,6.f,max(6.f,H-paletteSide-6)),paletteSide,paletteSide};
        }
        if (a.gear()) {
            float x = 24, y = (H - 535) * .5f;
            if (id == PlayerClose) return {x+319, y+12, 34, 34};
            if (id == PlayerBody)
                return {x, y, 364, 535};
            if (id>=TypeChoice && id<SkinChoice)
                return {x+101+124*(id-TypeChoice),y+409,120,32};
            if (id>=SkinChoice && id<HairChoice+8)
                return {x+100+31*((id-SkinChoice)%8),y+(id<HairChoice ? 447 : 483),30,32};
            // Back and Accessory line up with the outer columns. Both
            // hand slots remain centered below the full-height portrait.
            if (id == Garment + garmentCount - 1)
                return {x + 18, y + 316, 78, 74};
            if (isGarment(id))
                return {x + 18 + 250 * ((id - Garment) / 3), y + 73 + 79 * ((id - Garment) % 3), 78, 73};
            if (isHand(id))
                return {x + 101 + 84 * (id - Hand), y + 316, 78, 74};
            if (id == Accessory)
                return {x + 268, y + 316, 78, 74};
        }
        const float toolsWidth = 6.f + 42 * (a.buildSlots() + int(a.canSnap));
        const float barTop = H - 56;
        if (a.inWorld) {
            const bool tools = a.toolsOpen && !a.inVehicle;
            const float width = tools ? toolsWidth + (a.attached ? 49.f : 0.f)
                                      : 6.f + 42 * a.barSlots();
            const float left = (W-width-a.utilityWidth())*.5f;
            if (a.utilityWidth()) {
                const float utility = left + width + 8;
                if (id == UtilityBody) return {utility,barTop,float(a.utilityWidth()-8),42};
                const float backpack = utility + 4 + (a.vrActive ? 42 : 0);
                if (id == MicToggle && a.voiceAvailable)
                    return {a.inVehicle ? utility + 1 : backpack + 42,barTop+4,40,34};
                if (!a.inVehicle && id == BackpackButton)
                    return {backpack,barTop+4,40,34};
                if (!a.inVehicle && a.vrActive && id == MenuButton)
                    return {utility+4,barTop+4,40,34};
            }
            if (!tools) {
                if (id == BarBody) return {left,H-56,width,42};
                if (isAction(id) && id < ActionSlot+a.barSlots())
                    return {left+4+42*(id-ActionSlot),H-52,40,34};
            }
        }
        if (a.toolsOpen && !a.inVehicle) {
            const float left = (W - toolsWidth - a.utilityWidth() + (a.attached ? 49.f : 0.f)) * .5f;
            if (id == AttachedItem && a.attached)
                return {left-49, barTop, 42, 42};
            if (id == BarBody)
                return {left, barTop, toolsWidth, 42};
            if (id == GridToggle && a.canSnap)
                return {left+4+42*a.buildSlots(),barTop+4,40,34};
            for (int i=0;i<a.buildSlots();++i)
                if (id==UiState::buildButton(i))
                    return {left+4+42*i,barTop+4,40,34};
            if (a.page == Page::Edit && a.mode == EditTool::stretchMode &&
                id >= SizeField && id < SizeField + a.edit.sizeHandles()) {
                if (a.edit.uniform()) return {W * .5f - 73, 29, 146, 27};
                return {W * .5f - 171 + 116 * (id - SizeField), 29, 111, 27};
            }
            if (a.showPalette()) {
                float cell = a.woodPalette() ? 54.f : 30.f, width = cell * a.colors();
                if (id == PaletteBody)
                    return {W * .5f - width * .5f - 6, barTop-55, width + 12, 46};
                if (id >= Swatch && id < Swatch + a.colors())
                    return {W * .5f - width * .5f + cell * (id - Swatch), barTop-53, cell, 42};
            }
        }
        if (a.catalog()) {
            float x = W-550, y = std::max(12.f, H-141-bagHeight);
            if (id == ClosePanel) return {x+481, y+10, 34, 34};
            if (id == PanelBody)
                return {x, y, 526, bagHeight};
            if (id >= InventoryTab && id <= ClothingTab)
                return {x + 10, y + 68 + 43 * (id - InventoryTab), 40, 40};
            if (id == ScrollTrack && a.overflow() > 0)
                return {x + 497, y + gridTop, 14, gridHeight};
            if (isItem(id)) {
                int index = id - Item, cell = -1;
                if (a.materialCategory() && index <= materialCount)
                    cell = a.buildRow(index - 1);
                if (a.category == EquipmentTab) {
                    if (index == flashlightItem) cell = 0;
                    if (index == backpackItem) cell = 1;
                }
                if (a.category == ClothingTab && index >= firstClothing && index < backpackItem)
                    cell = index - firstClothing;
                cell -= a.scroll * UiState::columns;
                if (cell >= 0 && cell < UiState::columns * UiState::visibleRows)
                    // Include the caption in each item's click and drag target.
                    return inventorySlot(x,y,cell);
            }
        }
        if (a.mapOpen() && isMapButton(id)) {
            float x = W * .5f - 420, y = H * .5f - 263;
            if (id == MapClose)
                return {x + 783, y + 13, 34, 34};
            if (id==MapSelector && !a.mapBodies[0].empty())
                return {x+584,y+11,186,37};
            if (a.mapMenu && id>=MapBodyRow && id<MapBodyRow+mapBodyCount) {
                const int slot=id-MapBodyRow;
                if (a.mapBodies[slot].empty()) return {};
                int row=0;
                for (int i=0;i<slot;++i) if (!a.mapBodies[i].empty()) ++row;
                return {x+584,y+58+38*row,186,38};
            }
            if (id == Teleport && a.targetMap && a.canTeleport) {
                float px = a.mapDownX / s, py = a.mapDownY / s;
                return {px + 130 <= x + 824 ? px + 11 : px - 121,
                        std::clamp(py - 17, y + 61, y + 428), 110, 34};
            }
            if (id == Radar && !a.mapAirless)
                return {x+714,y+475,106,37};
            if (id == MapView)
                return {x + 16, y + 60, 808, 404};
            return {};
        }
        if (a.environment()) {
            float x = W*.5f-213, y = H*.5f-184;
            if (id == DockBody) return {x-28,y-58,482,484};
            if (id == WorldBack) return {x+409,y-47,34,34};
            if (a.world.confirm) {
                if (id == WorldNameInput) return {x,y+95,426,38};
                if (id == WorldCancel) return {x,y+343,202,40};
                if (id == WorldConfirm) return {x+214,y+343,212,40};
                return {};
            }
            if (id==WorldTab) return {x,y,206,33};
            if (id==SolarTab) return {x+214,y,212,33};
            if (a.world.solar) {
                if (id>=BodyTravel && id<BodyTravel+7) return {x+334,y+82+44.f*(id-BodyTravel),92,31};
                return {};
            }
            if (id==AllBiomes) return {x+202,y+245,121,32};
            if (id == TimeBar) return {x,y+90,426,28};
            if (id >= TimePreset && id < TimePreset+4)
                return {x+108*(id-TimePreset),y+124,102,32};
            if (id >= WeatherChoice && id < WeatherChoice+6)
                return {x+72*(id-WeatherChoice),y+199,66,33};
            if (id == SetSpawn) return {x+314,y+56,112,30};
            if (id == CircumferenceBar) return {x-5,y+277,436,27};
            if (id == DefaultCircumference) return {x+332,y+246,94,30};
            if (id == SeedInput) return {x,y+347,182,36};
            if (id == RandomSeed) return {x+190,y+347,90,36};
            if (id == SwitchSeed) return {x+288,y+347,138,36};
            return {};
        }
        if (a.settingsOpen()) {
            const auto panel = settingsPanel(a);
            float x = panel.X + 32, y = panel.Y + 30;
            if (!a.keyPage) {
                if (a.inWorld && a.admin && !a.graphicsPage && !a.audioPage && id==OpenWorld)
                    return {x+247,y+1,145,35};
                if (a.graphicsPage && id==Defaults) return {x+294,y+1,98,35};
                y+=48;
                if (id==GeneralTab) return {x,y,80,35};
                if (id==GraphicsTab) return {x+86,y,87,35};
                if (id==AudioTab) return {x+179,y,68,35};
                if (id==VrTab) return {x+253,y,47,35};
                if (id==KeyPanel) return {x+306,y,86,35};
            } else if (id==KeyPanel) return {x+251,y+1,141,35};
            if (a.graphicsPage && id!=ApplySettings && id!=CancelSettings) {
                if (id==AntiAliasOff) return {x+134,y+53,72,38};
                if (id==AntiAliasStandard) return {x+212,y+53,94,38};
                if (id==AntiAliasHigh) return {x+312,y+53,80,38};
                if (id==GroundDensityBar || id==TreeVisibilityBar)
                    return {x,y+145+100*(id-GroundDensityBar),392,34};
                return {};
            }
            if (a.audioPage && id!=ApplySettings && id!=CancelSettings) {
                if (id==MicSelect || id==SpeakerSelect) return {x,y+92+78*(id-MicSelect),392,39};
                if (a.dropdown>=0) {
                    const float top=y+134+78*a.dropdown;
                    if (id>=AudioRow && id<AudioRow+4) return {x,top+32*(id-AudioRow),353,32};
                    if (id==AudioUp || id==AudioDown) return {x+354,top+64*(id-AudioUp),38,64};
                }
                return {};
            }
            if (a.keyPage && id != ApplySettings && id != CancelSettings) {
                if (id >= KeyboardTab && id <= VrTab)
                    return {x + (id-KeyboardTab)*133, y + 47, 126, 33};
                if (a.vrPage) {
                    if (id >= VrHand && id <= VrReset)
                        return {x,y + 101 + 48*(id-VrHand),392,38};
                    if (id==Defaults) return {x+143,y+1,98,35};
                    return {};
                }
                if (a.controllerPage) return {};
                if (id == Defaults)
                    return {x + 143, y + 1, 98, 35};
                if (id >= KeyButton && id < KeyButton + int(a.draftKeys.size())) {
                    int k = id - KeyButton;
                    return {x + 204 * (k / 8), y + 91 + 28 * (k % 8), 188, 26};
                }
                return {};
            }
            switch (id) {
            case Name:
                return {x, y + 87, 392, 45};
            case ToggleTags:
                return {x, y + 182, 392, 40};
            case ToggleVR:
                return {x, y + 244, 392, 49};
            case ApplySettings:
                return {x + 198, panel.GetBottom() - 76, 194, 46};
            case CancelSettings:
                return {x, panel.GetBottom() - 76, 186, 46};
            default:
                return {};
            }
        }
        if (a.page == Page::Paused) {
            const float height = 76.f + 46*(a.admin ? 4 : 3);
            const float x = (W-276)*.5f, y = (H-height)*.5f;
            if (id == MenuBody) return {x,y,276,height};
            if (id == MenuClose) return {x+230,y+12,34,34};
            if (id >= OpenSettings && id <= Quit && (id != OpenWorld || a.admin)) {
                int row = id-OpenSettings-(!a.admin && id > OpenWorld);
                return {x+16,y+68+46*row,244,38};
            }
            return {};
        }
        switch (id) {
        case Name:
            return {W - L - 204, 34, 204, 40};
        case Address:
            return {L, Y, 319, 56};
        case Connect:
            return {L + 328, Y, 138, 56};
        case OpenSettings:
            return {L, Y + 67, 138, 40};
        default:
            return {};
        }
    }
};
struct TravelBadge {
    int id;
    std::string_view name;
    PointF foot;
    RectF label;
};

// Both picking and painting use this projection. The dot stays on its
// geographic coordinate while the caption can move to avoid a neighbour.
std::vector<TravelBadge> travelLayout(const UiState& a, RectF view) {
    auto project=[&](double lon,double lat) {
        return PointF(view.X+view.Width*float(.5+a.mapZoom*std::remainder(lon-a.mapX,1.)),
                      view.Y+view.Height*float(.5+a.mapZoom*(lat-a.mapY)));
    };
    const auto player=project(a.playerX,a.playerY);
    std::vector<TravelBadge> marks;
    marks.reserve(a.travelPins.size()+a.mapPlayers.size()+1);
    auto add=[&](int id, PointF p, std::string_view name) {
        if (p.X<view.X || p.X>view.GetRight() || p.Y<view.Y || p.Y>view.GetBottom()) return;
        // Reserve room for the glyph and padding. Long names are also
        // shown in full in the map footer while the pointer is over them.
        float width=36;
        for (char c : name)
            width+=std::string_view("iIlj .'-").find(c)!=std::string_view::npos ? 4 :
                   std::string_view("MWmw").find(c)!=std::string_view::npos ? 12 :
                   c>='A' && c<='Z' ? 9.5f : 7.6f;
        marks.push_back({id,name,p,RectF(0,0,std::clamp(width,54.f,176.f),24)});
    };
    if (!a.remoteMap || a.mapHasSpawn)
        add(-1,project(a.homeX,a.homeY),a.sharedSpawn ? "Spawn" : "Entry");
    auto pinAt=[&](int id,const UiState::TravelPin& pin) {
        const Vec n=unit(pin.foot);
        add(id,project(.5+atan2(n.z,n.x)/(24*solarRad),acos(std::clamp(n.y,-1.,1.))/(12*solarRad)),pin.name);
    };
    for (int i=0;i<int(a.mapPlayers.size());++i) pinAt(-3-i,a.mapPlayers[i]);
    for (int i=0;i<int(a.travelPins.size());++i) pinAt(i,a.travelPins[i]);

    const RectF playerArea(player.X-13,player.Y-13,26,26);
    for (auto& mark : marks) {
        const auto p=mark.foot;
        const float width=mark.label.Width;
        float best=1.e9f;
        auto place=[&](float x,float y) {
            RectF r(std::clamp(x,view.X+5,view.GetRight()-5-width),
                    std::clamp(y,view.Y+5,view.GetBottom()-29),width,24);
            const float dx=p.X-std::clamp(p.X,r.X+12,r.GetRight()-12);
            const float dy=p.Y-(r.Y+12);
            float score=dx*dx+dy*dy;
            if (score>=best) return;
            auto margin=r;
            margin.Inflate(4,4);
            if (margin.Contains(p) || (a.mapShowSelf && margin.IntersectsWith(playerArea))) return;
            for (const auto& other : marks) {
                if (&other==&mark) break;
                if (margin.IntersectsWith(other.label)) return;
            }
            for (const auto& other : marks)
                if (margin.Contains(other.foot)) score+=2400;
            if (score<best) {
                best=score;
                mark.label=r;
            }
        };
        const float gap=a.mapShowSelf && std::hypot(p.X-player.X,p.Y-player.Y)<26 ? 18.f : 9.f;
        place(p.X-14,p.Y-gap-24);
        if (best<1100) continue;
        place(p.X-14,p.Y+gap);
        place(p.X+gap,p.Y-12);
        place(p.X-width-gap,p.Y-12);
        // Walk outward from the stack. Even destinations at exactly the
        // same coordinates keep independent click targets at every zoom.
        for (const auto& other : marks) {
            if (&other==&mark) break;
            const auto r=other.label;
            place(r.X,r.Y-29);
            place(r.X,r.GetBottom()+5);
            place(r.X-width-5,r.Y);
            place(r.GetRight()+5,r.Y);
        }
        if (best==1.e9f) {
            // A dense irregular group can leave no gaps along its edges.
            // Allow extra columns for players and leave room for the self dot.
            const int columns=std::max(4,(int(marks.size())+4+12)/13);
            const float stride=(view.Width-16)/columns;
            int cell=0;
            for (auto& entry : marks) {
                entry.label.Width=std::min(entry.label.Width,stride-5);
                do {
                    entry.label.X=view.X+8+stride*(cell%columns);
                    entry.label.Y=view.Y+9+30*(cell/columns);
                    ++cell;
                } while (a.mapShowSelf && entry.label.IntersectsWith(playerArea));
            }
            break;
        }
    }
    return marks;
}

int badgeAt(const UiState& a,const Layout& layout,const std::vector<TravelBadge>& marks,int mx,int my) {
    const float x=mx/layout.s, y=my/layout.s;
    if (a.mapMenu || !a.canUsePins() || !layout.rect(MapView,a).Contains(x,y) ||
        layout.rect(Teleport,a).Contains(x,y)) return -2;
    for (const auto& m : marks)
        if ((m.id!=-1 || a.sharedSpawn) && m.label.Contains(x,y)) return m.id;
    int closest=-2;
    float distance=8;
    for (const auto& m : marks) {
        if (m.id==-1 && !a.sharedSpawn) continue;
        const float d=std::hypot(x-m.foot.X,y-m.foot.Y);
        if (d<distance) {
            distance=d;
            closest=m.id;
        }
    }
    return closest;
}

struct Paint : Layout {
    Graphics& g;
    Ui::Brand* art = nullptr;
    Paint(int w, int h, Graphics& graphics, bool compact = false, bool enlarge=false)
        : Layout(w, h, compact, enlarge), g(graphics) {
        g.ScaleTransform(s, s);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    }
    void box(RectF r, float radius, DWORD fill, DWORD border = 0, float thickness = 1) {
        GraphicsPath path;
        float d = radius * 2;
        path.AddArc(r.X, r.Y, d, d, 180, 90);
        path.AddArc(r.GetRight() - d, r.Y, d, d, 270, 90);
        path.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0, 90);
        path.AddArc(r.X, r.GetBottom() - d, d, d, 90, 90);
        path.CloseFigure();
        SolidBrush brush{Color(fill)};
        g.FillPath(&brush, &path);
        if (border) {
            Pen pen(Color(border), thickness);
            g.DrawPath(&pen, &path);
        }
    }
    void label(const std::string& text, float x, float y, float size, DWORD tint = ivory,
               const wchar_t* face = L"Segoe UI", bool center = false, float maxWidth = 0) {
        std::wstring wide(text.begin(), text.end());
        Font font(face, size, FontStyleRegular, UnitPixel);
        SolidBrush brush{Color(tint)};
        StringFormat fmt(StringFormat::GenericTypographic());
        fmt.SetFormatFlags(StringFormatFlagsNoWrap);
        if (center)
            fmt.SetAlignment(StringAlignmentCenter);
        fmt.SetLineAlignment(StringAlignmentCenter);
        if (maxWidth>0) {
            fmt.SetTrimming(StringTrimmingEllipsisCharacter);
            g.DrawString(wide.c_str(),int(wide.size()),&font,RectF(x,y-size,maxWidth,2*size),&fmt,&brush);
        } else g.DrawString(wide.c_str(), int(wide.size()), &font, PointF(x, y), &fmt, &brush);
    }
    void line(float x, float y, float xx, float yy, DWORD tint, float w = 1.5f) {
        Pen pen(Color(tint), w);
        pen.SetStartCap(LineCapRound);
        pen.SetEndCap(LineCapRound);
        g.DrawLine(&pen, x, y, xx, yy);
    }
    void circle(float x, float y, float r, DWORD tint) {
        SolidBrush brush{Color(tint)};
        g.FillEllipse(&brush, x - r, y - r, r * 2, r * 2);
    }
    void poly(std::initializer_list<PointF> pts, DWORD tint) {
        SolidBrush brush{Color(tint)};
        g.FillPolygon(&brush, pts.begin(), int(pts.size()));
    }
    // A shallow bevel, with the light coming from above. Recesses reverse it.
    void matte(RectF r, DWORD top, DWORD bottom, DWORD edge, bool inset = false, float radius = 4) {
        GraphicsPath path;
        float d = radius * 2;
        path.AddArc(r.X, r.Y, d, d, 180, 90);
        path.AddArc(r.GetRight()-d, r.Y, d, d, 270, 90);
        path.AddArc(r.GetRight()-d, r.GetBottom()-d, d, d, 0, 90);
        path.AddArc(r.X, r.GetBottom()-d, d, d, 90, 90);
        path.CloseFigure();
        LinearGradientBrush brush(PointF(r.X, r.Y-1), PointF(r.X, r.GetBottom()+1),
                                  Color(top), Color(bottom));
        g.FillPath(&brush, &path);
        Pen outline(Color(edge), 1.f);
        g.DrawPath(&outline, &path);
        float a = r.X+radius, b = r.GetRight()-radius;
        line(a,r.Y+1,b,r.Y+1,inset ? 0x6b000000 : 0x25ffffff,1.f);
        line(a,r.GetBottom()+1,b,r.GetBottom()+1,inset ? 0x17ffffff : 0x47000000,1.f);
    }
    void surface(RectF r) {
        for (int n : {6, 3, 1})
            box({r.X-n, r.Y-n*.5f, r.Width+2*n, r.Height+2*n}, 5.f+n, 0x1e000000);
        matte(r, 0xff303235, 0xff1c1d1f, 0xff101112, false, 6);
    }
    void keycap(RectF r, bool over, bool on = false) {
        matte(r, on ? 0xff273b43 : over ? 0xff595c60 : 0xff404246,
                 on ? 0xff34535d : over ? 0xff424549 : 0xff303235,
                 on ? 0xff87dce8 : over ? 0xff8c9296 : 0xff161719, on);
    }
    void keyboard(const UiState& a) {
        const float x=W*.5f-300,y=H*.5f-164;
        const bool address=a.page==Page::Welcome && a.editing;
        box({x,y,600,328},16,0xff151a23,0xff657383);
        box({x+20,y+18,555,44},8,0xff090e14);
        std::string field=a.page==Page::Edit ? a.edit.input :
                          a.environment() ? (a.world.confirm ? a.world.name : a.world.input) :
                          a.settingsOpen() ? a.draft : a.naming ? a.player : a.address;
        std::wstring value=a.chatting ? a.chatInput : std::wstring(field.begin(),field.end());
        if (value.size()>39) value=L"..."+value.substr(value.size()-36);
        Font font(L"Consolas",19.f,FontStyleRegular,UnitPixel);
        SolidBrush ink{Color(a.selectAll ? accent : ivory)};
        if (address && a.selectAll && !value.empty())
            box({x+31,y+23,11.f*float(value.size())+8,34},4,0x885e687a);
        else value+=L"|";
        g.DrawString(value.c_str(),int(value.size()),&font,PointF(x+34,y+28),&ink);
        const char* special[]={address ? "Select all" : "Shift",address ? "End" : "Space",
                               "Delete","Clear",a.chatting ? "Send" : "Done"};
        for (int id=VrKey;id<=VrDone;++id) {
            RectF r=keyboardKey(id,address);
            if (!r.Width) continue;
            bool on=(id==VrCaps && (address ? a.selectAll : a.vrCaps)) || id==VrDone;
            keycap(r,a.hover==id,on);
            const auto key=id<VrCaps ? std::string(1,(!address && a.vrCaps ? vrShiftKeys : vrKeys)[id-VrKey]) :
                                       std::string(special[id-VrCaps]);
            label(key,r.X+r.Width/2,r.Y+20,id<VrCaps ? 21.f : 16.f,
                  on ? accent : ivory,L"Segoe UI Semibold",true);
        }
    }
    void categoryIcon(int id, float x, float y, DWORD ink, DWORD background = 0xff2b2d30) {
        auto state = g.Save();
        g.TranslateTransform(x,y);
        if (id == InventoryTab) {
            for (float left : {-10.f, 1.f})
                for (float top : {-10.f, 1.f})
                    box({left,top,9,9},2,ink);
        } else if (id == BuildingTab) {
            poly({{0,-11},{11,-5},{0,0},{-11,-5}}, ink);
            poly({{-11,-3},{-1,2},{-1,12},{-11,6}}, ink);
            poly({{11,-3},{1,2},{1,12},{11,6}}, ink);
        } else if (id == DecorationsTab) {
            poly({{-6,-11},{6,-11},{10,0},{-10,0}},ink);
            line(0,1,0,9,ink,2.4f);
            box({-7,8,14,3},1,ink);
            line(6,0,6,4,ink,1.25f);
            circle(6,5,1.5f,ink);
        } else if (id == FoliageTab) {
            // A pair of leaves on a common stem.
            poly({{0,1},{0,-4},{3,-9},{11,-12},{10,-5},{7,-1},{3,1}}, ink);
            poly({{-2,6},{-7,5},{-11,0},{-12,-5},{-5,-3},{-2,0}}, ink);
            line(-1,11,1,-2,ink,2.f);
            line(0,6,-4,2,ink,2.f);
        } else if (id == FunctionalTab) {
            box({-11,-9,22,6},1.5f,ink);
            box({-12,1,24,4},1,ink);
            for (float side : {-1.f,1.f}) {
                line(side*8,-4,side*8,1,ink,2);
                line(side*8,5,side*9,10,ink,2.5f);
            }
        } else if (id == VehiclesTab) {
            // Front view with an open windscreen, headlamps and two tyres.
            poly({{-11,0},{-8,-8},{-6,-10},{6,-10},{8,-8},{11,0}},ink);
            poly({{-8,-1},{-6,-7.5f},{6,-7.5f},{8,-1}},background);
            box({-12,-1,24,9},2,ink);
            for (float side : {-1.f,1.f}) {
                box({side*8-2,6,4,5},1,ink);
                circle(side*8,3,1.8f,background);
            }
            box({-4,3,8,2},1,background);
        } else if (id == EquipmentTab) {
            g.RotateTransform(42);
            box({-7,-12,14,4}, 1, ink);
            poly({{-7,-6},{7,-6},{4,-2},{-4,-2}},ink);
            box({-4,0,8,12},1,ink);
        } else {
            poly({{-5,-10},{-2,-7},{2,-7},{5,-10},{13,-5},{10,1},{7,-1},
                  {7,10},{-7,10},{-7,-1},{-10,1},{-13,-5}},ink);
        }
        g.Restore(state);
    }
    void controllerGuide(float x, float y) {
        label("DRIVING AND CAMERA", x, y + 12, 12, accent, L"Segoe UI Semibold");
        label("VEHICLE ACTIONS", x + 226, y + 12, 12, accent, L"Segoe UI Semibold");
        line(x + 211, y + 7, x + 211, y + 173, 0x35ffffff, 1);
        constexpr const char* controls[] = {"Left stick", "RT", "LT", "Right stick", "Press RS"};
        constexpr const char* functions[] = {"Steer", "Accelerate", "Brake / reverse", "Look around", "Switch view"};
        for (int i = 0; i < 5; ++i) {
            const float cy = y + 42 + i * 30;
            box({x, cy - 12, 85, 24}, 5, 0xff1b2025, 0xff515a62);
            label(controls[i], x + 42, cy, 13, 0xffa6e7f0, L"Segoe UI Semibold", true);
            label(functions[i], x + 96, cy, 14);
        }
        constexpr const char* buttons[] = {"A", "X", "B", "Y"};
        constexpr const char* commands[] = {"Horn", "Headlights", "Flip upright", "Exit vehicle"};
        constexpr DWORD colors[] = {0xff8cdc96, 0xff80c5fc, 0xffff8c84, 0xffffd577};
        for (int i = 0; i < 4; ++i) {
            const float cy = y + 42 + i * 40;
            circle(x + 239, cy + 1, 13, 0xff131517);
            circle(x + 239, cy, 12, colors[i]);
            label(buttons[i], x + 239, cy, 15, dark, L"Segoe UI Bold", true);
            label(commands[i], x + 264, cy, 14);
        }
        line(x, y + 187, x + 392, y + 187, 0x35ffffff, 1);
        label("To reverse, stop, release LT and press it again.", x, y + 207, 14, muted);
    }
    void buildingGuide(const KeySet& keys, RectF panel, bool compact, bool clear) {
        const float divider = panel.GetRight() - guideWidth, x = divider + 24;
        const float inset = compact ? 30.f : 18.f;
        const float title = panel.Y + (compact ? 47.f : 26.f);
        const float step = compact ? 16.f : 19.f, size = compact ? 13.f : 14.f;
        line(divider, panel.Y + inset, divider, panel.GetBottom() - inset, 0x35ffffff, 1);
        label("Building", x, title, compact ? 24.f : 17.f, ivory, L"Segoe UI Semibold");

        // Settings previews pending rebindings. The editor's Shift and Ctrl
        // modifiers, unlike Play's Sprint and Dive actions, are fixed keys.
        auto binding = [&](int logical) {
            for (size_t i = 0; i < defaultKeys.size(); ++i)
                if (defaultKeys[i] == logical) return keyName(keys[i]);
            return keyName(logical);
        };
        float y = title + 31;
        auto hint = [&](const std::string& key, const char* text) {
            label(key, x, y, size, accent, L"Segoe UI Semibold");
            label(text, x + 110, y, size, muted);
            y += step;
        };
        hint(binding(VK_TAB), "Switch between Play and Build");
        hint(binding('E'), "Pick an item from the backpack");
        hint("1", "Use the attached item");
        hint("Left click", "Place an item or select an object");
        hint("Ctrl + click", "Join matching pieces");
        hint("Right click", "Remove a placed object");
        hint("Right drag", "Turn without removing");

        const float gap = compact ? 5.f : 7.f;
        const float rule = y + (gap - step) * .5f;
        line(x, rule, panel.GetRight() - inset, rule, 0x25ffffff, 1);
        y += gap;
        if (compact) {
            hint("2 / 3 / 4", "Select / Move / Rotate");
            hint("5 / 6", "Stretch / Paint");
        } else {
            hint("2", "Select an object to edit");
            hint("3", "Move with arrows or the center");
            hint("4", "Rotate with the Turn or Tilt ring");
            hint("5", "Stretch a face or scale a prop");
            hint("6", "Paint with a swatch");
        }
        if (clear)
            hint(std::find(keys.begin(),keys.end(),'C')==keys.end() ? "7 / 8 / 9 / C" : "7 / 8 / 9 / Click",
                 "Raise / Lower / Flatten / Clear");
        else
            hint("7 / 8 / 9", "Raise / Lower / Flatten");
        hint("Terrain brush", "Drag to sculpt, wheel to resize");
        hint("0  /  Wheel on bar", "Grid snap / cycle tools");
        hint(binding('R'), "Change finish, glow or power");
        hint("Size field", "Enter a size in cm or %");
        hint("Enter / Esc", "Save and deselect");
        hint("Ctrl + Z", "Undo object edits or removals");

        y += gap;
        label("HOLD SHIFT", x, y, 12, ivory, L"Segoe UI Semibold");
        line(x + 86, y, panel.GetRight() - inset, y, 0x25ffffff, 1);
        y += step;
        hint("Mouse wheel", "Turn preview by 15 degrees");
        hint("Move", "Snap to 10 cm steps");
        hint("Rotate", "Snap to 15-degree steps");
        hint("Stretch", "Scale evenly from the base");
    }
    void settings(const UiState& a) {
        if (!a.space.active) {
            SolidBrush shade(Color(77,19,15,34));
            g.FillRectangle(&shade,0.f,0.f,W,H);
        }
        const auto panel = settingsPanel(a);
        float x = panel.X + 32, y = panel.Y + 30;
        surface(panel);
        label(a.keyPage ? "Controls" : "Settings", x, y + 17, 24, ivory, L"Segoe UI Semibold");
        bool reconnect = a.inWorld && a.draft != a.player;
        auto r = rect(KeyPanel, a);
        if (a.keyPage) {
            keycap(r,a.hover==KeyPanel);
            label("General",r.X+r.Width/2,r.Y+17,14,ivory,L"Segoe UI Semibold",true);
            for (int id : {KeyboardTab, ControllerTab, VrTab}) {
                r = rect(id, a);
                keycap(r, a.hover == id, id==(a.vrPage ? VrTab : a.controllerPage ? ControllerTab : KeyboardTab));
                label(id==VrTab ? "VR" : id==ControllerTab ? "Controller" : "Keyboard", r.X + r.Width / 2, r.Y + 16, 14, ivory,
                      L"Segoe UI Semibold", true);
            }
        } else {
            if (a.inWorld && a.admin && !a.graphicsPage && !a.audioPage) {
                auto world = rect(OpenWorld,a);
                keycap(world,a.hover==OpenWorld);
                label("World settings",world.X+world.Width/2,world.Y+17,14,ivory,L"Segoe UI Semibold",true);
            }
            const int selected=a.graphicsPage ? GraphicsTab : a.audioPage ? AudioTab : GeneralTab;
            for (int id : {GeneralTab,GraphicsTab,AudioTab,VrTab,KeyPanel}) {
                auto tab=rect(id,a);
                keycap(tab,a.hover==id,id==selected);
                auto name=id==GeneralTab ? "General" : id==GraphicsTab ? "Graphics" :
                          id==AudioTab ? "Audio" : id==VrTab ? "VR" : "Controls";
                label(name,tab.X+tab.Width*.5f,tab.Y+17,14,ivory,L"Segoe UI Semibold",true);
            }
            y+=48;
        }
        if (a.graphicsPage) {
            r=rect(Defaults,a);
            keycap(r,a.hover==Defaults);
            label("Defaults",r.X+r.Width/2,r.Y+17,14,ivory,L"Segoe UI Semibold",true);
            label("Anti-aliasing",x,y+72,16,ivory,L"Segoe UI Semibold");
            for (int id : {AntiAliasOff,AntiAliasStandard,AntiAliasHigh}) {
                auto choice=rect(id,a);
                const bool selected=id-AntiAliasOff==a.draftAA;
                keycap(choice,a.hover==id,selected);
                label(id==AntiAliasOff ? "Off" : id==AntiAliasStandard ? "Standard" : "High",
                      choice.X+choice.Width*.5f,choice.Y+19,14,selected ? accent : ivory,L"Segoe UI Semibold",true);
            }
            auto slider=[&](int id,const char* title,const char* detail,int value) {
                const auto bar=rect(id,a);
                const bool active=a.hover==id || a.graphicsSlider==id;
                const float mid=bar.Y+bar.Height/2, left=bar.X+10, right=bar.GetRight()-10;
                auto at=[&](int n) { return left+(right-left)*n/UiState::vegetationMax; };
                label(title,x,mid-44,16,ivory,L"Segoe UI Semibold");
                label(detail,x,mid-24,13,muted);
                label(std::to_string(value*100/UiState::vegetationMax)+"%",right-17,mid-44,16,accent,L"Segoe UI Semibold",true);
                line(left,mid,right,mid,0xff666a72,5);
                line(left,mid,at(value),mid,accent,5);
                const float middle=at(UiState::vegetationDefault);
                line(middle,mid-6,middle,mid+6,ivory,1);
                circle(at(value),mid,10,dark);
                circle(at(value),mid,active ? 8.f : 7.f,active ? accent : ivory);
                label("0%",x,mid+23,12,muted);
                label("50%",middle,mid+23,12,muted,L"Segoe UI",true);
                label("100%",right-5,mid+23,12,muted,L"Segoe UI",true);
            };
            slider(GroundDensityBar,"Ground vegetation","Density of grasses and other low plants.",
                   a.draftGroundDensity);
            slider(TreeVisibilityBar,"Distant tree visibility","How far away you can see trees.",
                   a.draftTreeVisibility);
            label("Higher values can reduce frame rate.",x,y+311,13,muted);
        } else if (a.audioPage) {
            auto device=[&](RectF b,const std::string& name) {
                const int count=MultiByteToWideChar(CP_UTF8,0,name.data(),int(name.size()),nullptr,0);
                std::wstring text(size_t(count),L' ');
                MultiByteToWideChar(CP_UTF8,0,name.data(),int(name.size()),text.data(),count);
                Font font(L"Segoe UI",14,FontStyleRegular,UnitPixel);
                SolidBrush brush{Color(ivory)};
                StringFormat fmt;
                fmt.SetTrimming(StringTrimmingEllipsisCharacter);
                fmt.SetFormatFlags(StringFormatFlagsNoWrap);
                fmt.SetLineAlignment(StringAlignmentCenter);
                g.DrawString(text.c_str(),count,&font,RectF(b.X+11,b.Y,b.Width-38,b.Height),&fmt,&brush);
            };
            for (int i=0;i<2;++i) {
                auto field=rect(MicSelect+i,a);
                label(i ? "SPEAKERS" : "MICROPHONE",x,field.Y-15,12,accent,L"Segoe UI Semibold");
                keycap(field,a.hover==MicSelect+i,a.dropdown==i);
                device(field,a.devices[i][a.selectedDevice[i]]);
                for (int d:{-1,1}) line(x+371+5*d,field.Y+17,x+371,field.Y+22,ivory,2);
            }
            label("Proximity voice",x,y+244,16,ivory,L"Segoe UI Semibold");
            label("Press "+keyName(a.physical('V'))+" or click the microphone to talk nearby.",x,y+268,14,muted);
            label(a.audioIssue.empty() ? "You join muted. Voices fade out by 138 feet." : a.audioIssue,
                  x,y+291,14,a.audioIssue.empty() ? muted : accent);
            if (a.dropdown>=0) {
                const auto& list=a.devices[a.dropdown];
                auto first=rect(AudioRow,a);
                box({x-2,first.Y-2,396,132},7,0xff1d202a,0xff626777);
                for (int j=0;j<4 && j+a.deviceScroll<int(list.size());++j) {
                    auto option=rect(AudioRow+j,a);
                    if (a.hover==AudioRow+j || a.selectedDevice[a.dropdown]==j+a.deviceScroll)
                        box(option,5,a.hover==AudioRow+j ? 0xff33606b : 0xff464854);
                    device(option,list[j+a.deviceScroll]);
                }
                for (int id:{AudioUp,AudioDown}) {
                    auto b=rect(id,a);
                    float ax=b.X+19, ay=b.Y+32;
                    bool enabled=id==AudioUp ? a.deviceScroll>0 : a.deviceScroll+4<int(list.size());
                    for (int d:{-1,1}) line(ax+6*d,ay,ax,ay+(id==AudioUp ? -6 : 6),
                                              enabled ? a.hover==id ? accent : ivory : 0xff5a6072,2);
                }
            }
        } else if (a.keyPage && a.vrPage) {
            r=rect(Defaults,a);
            keycap(r,a.hover==Defaults);
            label("Defaults",r.X+r.Width/2,r.Y+17,14,ivory,L"Segoe UI Semibold",true);
            const auto& v=a.draftControls;
            const bool left=v.leftHanded;
            const char* titles[]={"Pointer hand","Snap turn","Pointer smoothing"};
            std::string values[]={left?"Left":"Right",std::to_string(v.turnDegrees)+" degrees",
                                  v.smoothing==0?"Off":v.smoothing==1?"Light":"Steady"};
            for (int i=0;i<3;++i) {
                r=rect(VrHand+i,a);
                label(titles[i],x,r.Y+19,15,ivory,L"Segoe UI Semibold");
                keycap({x+248,r.Y,144,38},a.hover==VrHand+i);
                label(values[i],x+312,r.Y+19,14,ivory,L"Segoe UI Semibold",true);
                label(">",x+368,r.Y+17,20,accent);
            }
            r=rect(VrReset,a);
            keycap(r,a.hover==VrReset && a.vrActive);
            label("Reset head position",x+196,r.Y+19,15,a.vrActive ? ivory : muted,L"Segoe UI Semibold",true);
            label(a.vrActive ? "Face forward, then reset your seated or standing view." :
                  "Enable VR headset in General and save to start.",x,y+304,13,muted);
            line(x+412,y+3,x+412,y+366,0x45ffffff,1);
            label("VR CONTROLS",x+433,y+14,12,accent,L"Segoe UI Semibold");
            float cy=y+43;
            auto row=[&](const char* key,const char* act) {
                label(key,x+433,cy,13,0xffa6e7f0,L"Segoe UI Semibold");
                label(act,x+548,cy,13,ivory);
                cy+=23;
            };
            row(left?"Right stick":"Left stick","Walk / steer / gas / brake");
            row(left?"Left stick":"Right stick","Turn / cycle hotbar / scroll");
            row(left?"Press left stick":"Press right stick","Reset head position");
            row(left?"Press right stick":"Press left stick","World map");
            row(left?"Left trigger":"Right trigger","Place / use / drag / select");
            row(left?"Right trigger":"Left trigger","Descend / join pieces");
            row(left?"X  /  Y":"A  /  B","Jump or rise  /  back or exit");
            row(left?"A  /  B":"X  /  Y","Bag  /  Off, Play, Build");
            row(left?"Left grip":"Right grip","Grab prop / use slot / build delete");
            row(left?"Right grip":"Left grip","Sprint / snap or uniform scale");
            row("Both grips","Undo edit or deletion");
            row(left?"R grip + scroll":"L grip + scroll","Rotate placement / resize brush");
            row(left?"R grip + map":"L grip + map","Toggle flight if allowed");
            row(left?"R grip + bag":"L grip + bag","Outfit and equipment");
            row(left?"R grip + build":"L grip + build","Chat");
        } else if (a.keyPage && a.controllerPage) {
            controllerGuide(x, y + 91);
        } else if (a.keyPage) {
            for (int i = 0; i < int(a.draftKeys.size()); ++i) {
                int id = KeyButton + i;
                r = rect(id, a);
                bool active = i == a.picking;
                keycap(r, a.hover == id, active);
                label(actions[i], r.X + 10, r.Y + 13, 14, ivory);
                label(active ? "Press key" : keyName(a.draftKeys[i]), r.GetRight() - 39, r.Y + 13, 13,
                      accent, L"Segoe UI Semibold", true);
            }
            r = rect(Defaults, a);
            keycap(r,a.hover == Defaults);
            label("Defaults", r.X + 49, r.Y + 17, 13, ivory, L"Segoe UI Semibold", true);
            buildingGuide(a.draftKeys, panel, true, !a.inWorld || a.canClearScenery);
        } else {
            label("USERNAME", x + 1, y + 71, 12, accent, L"Segoe UI Semibold");
            label(std::to_string(a.draft.size()) + " / 16", x + 343, y + 71, 12, muted, L"Consolas");
            r = rect(Name, a);
            matte(r,0xff171819,0xff242629,a.naming ? 0xff92ddea : 0xff101112,true);
            if (a.selectAll && !a.draft.empty())
                box({r.X + 10, r.Y + 8, float(a.draft.size()) * 10.f + 9, 29}, 4, 0xff5e5868);
            label(a.draft + (a.naming && !a.selectAll ? "|" : ""), r.X + 15, r.Y + 22, 18, ivory,
                  L"Consolas");
            label("Letters, numbers, - and _     /     Blank for guest", x + 1, y + 151, 13, muted);
            auto toggle = [&](int id, bool on) {
                auto row = rect(id, a);
                float cy = row.Y + row.Height * .5f;
                box({row.GetRight() - 48, cy - 13, 48, 26}, 13, on ? accent : 0xff59545f,
                    a.hover == id ? ivory : 0);
                circle(row.GetRight() - (on ? 13.f : 35.f), cy, 9, on ? dark : ivory);
            };
            label("Show player names", x, y + 202, 15, ivory, L"Segoe UI Semibold");
            toggle(ToggleTags, a.draftTags);
            r = rect(ToggleVR, a);
            label("VR headset", x, r.Y + 14, 15, ivory, L"Segoe UI Semibold");
            label(a.vrIssue.empty() ? "Use OpenXR on this PC" : a.vrIssue,
                  x, r.Y + 35, 13, a.vrIssue.empty() ? muted : accent);
            toggle(ToggleVR, a.draftVR);
        }
        for (int id : {CancelSettings, ApplySettings}) {
            r = rect(id, a);
            bool apply = id == ApplySettings;
            keycap(r, a.hover == id, apply);
            label(apply ? (reconnect ? "Save and rejoin" : "Save") : "Cancel", r.X + r.Width * .5f,
                  r.Y + 22, 16, ivory, L"Segoe UI Semibold", true);
        }
    }
    void menu(const UiState& a, const Ui::Brand& brand) {
        LinearGradientBrush shade(PointF(0, 0), PointF(W * .82f, 0), Color(155, 19, 15, 34),
                                  Color(0, 20, 16, 29));
        shade.SetWrapMode(WrapModeTileFlipX);
        g.FillRectangle(&shade, 0.f, 0.f, W * .82f, H);
        LinearGradientBrush base(PointF(0, H + 2), PointF(0, -2), Color(152, 17, 15, 28),
                                 Color(0, 19, 15, 23));
        base.SetWrapMode(WrapModeTileFlipY);
        g.FillRectangle(&base, 0.f, 0.f, W, H);
        auto logo = brand.title.get();
        float center = Y - 106;
        if (logo) {
            // The PNG has about 4% clear space at either side. Align its white edge with the form.
            constexpr float width = 352.f;
            float height = width * logo->GetHeight() / logo->GetWidth();
            auto saved = g.Save();
            g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
            g.SetPixelOffsetMode(PixelOffsetModeHalf);
            g.DrawImage(logo, RectF(L - 14, center - height * .5f, width, height));
            g.Restore(saved);
        } else
            label("Skybox", L - 2, center, 60, ivory, L"Segoe UI Semibold");
        label("0.22.2", W - L - 89, H - 43, 13, ivory,
              L"Segoe UI Semibold");
        auto profile = rect(Name, a);
        std::string user = a.player.empty() && !a.naming ? "Guest" : a.player;
        float left = profile.GetRight() - float(user.size()) * 9.35f - 42;
        box({left, profile.Y, profile.GetRight() - left, 40}, 12, a.naming ? 0xda3e3749 : 0xa0181721,
            0x4fffffff);
        circle(left + 17, profile.Y + 20, 4, 0xff59e1d6);
        label(user + (a.naming && !a.selectAll ? "|" : ""), left + 30, profile.Y + 19, 16, ivory,
              L"Consolas");
        label("SERVER ADDRESS", L + 1, Y - 22, 12, muted, L"Segoe UI Semibold");
        RectF r = rect(Address, a);
        matte(r,0xff171819,0xff242629,a.editing ? 0xff92ddea : 0xff101112,true);
        std::string value = a.address;
        if (value.size() > 30)
            value = "..." + value.substr(value.size() - 27);
        if (a.editing && a.selectAll)
            box({L + 12, Y + 12, 295, 32}, 4, 0x885e687a);
        if (a.editing && !a.selectAll)
            value += "|";
        label(value, L + 18, Y + 27, 17, ivory, L"Consolas");
        r = rect(Connect, a);
        matte(r, a.hover == Connect ? 0xffa9ffef : 0xff71e9dd, 0xff54c9c3, 0xff213c40);
        bool joining = a.page == Page::Connecting;
        label(joining ? "Joining..." : "Continue", r.X + 16, Y + 27, 15, dark, L"Segoe UI Semibold");
        if (!joining) {
            line(r.X + 101, Y + 28, r.X + 118, Y + 28, dark, 1.9f);
            line(r.X + 111, Y + 21, r.X + 118, Y + 28, dark, 1.9f);
            line(r.X + 111, Y + 35, r.X + 118, Y + 28, dark, 1.9f);
        }
        r = rect(OpenSettings, a);
        keycap(r,a.hover == OpenSettings);
        label("Settings", r.X + r.Width * .5f, Y + 86, 15, ivory, L"Segoe UI Semibold", true);
        if (!a.message.empty())
            label(a.message, L + 1, Y + 131, 15, accent);
        label(a.vrActive ? "Select the address to type. Pull the trigger on Continue to join." :
              "Enter   Continue      /      F11   Fullscreen      /      Esc   Quit", L, H - 43, 13, muted);
    }
    void pause(const UiState& a) {
        SolidBrush dim(Color(62, 18, 16, 24));
        g.FillRectangle(&dim,0.f,0.f,W,H);
        panel(rect(MenuBody,a),a,"Menu",MenuClose);
        constexpr const char* titles[] = {"Settings","World settings","Disconnect","Quit"};
        for (int id=OpenSettings; id<=Quit; ++id) {
            auto r = rect(id,a);
            if (!r.Width) continue;
            keycap(r,a.hover==id);
            label(titles[id-OpenSettings],r.X+r.Width*.5f,r.Y+19,15,ivory,L"Segoe UI Semibold",true);
        }
    }
    void worldPanel(const UiState& a) {
        const auto& d = a.world;
        constexpr DWORD teal = 0xff60e0d1, soft = 0xffb2bac9;
        constexpr const wchar_t* bold = L"Segoe UI Semibold";
        auto bounds = rect(DockBody, a);
        panel(bounds,a,"World settings",WorldBack);
        float x = bounds.X+28, y = bounds.Y+58;
        auto button = [&](int id, const std::string& text, bool active = false, DWORD fill = 0) {
            auto r = rect(id, a);
            bool hover = id == a.hover;
            if (fill) matte(r, hover ? ivory : fill, fill, 0xff171819);
            else keycap(r,hover,active);
            label(text, r.X + r.Width/2, r.Y + r.Height/2, 13, fill ? dark : active ? teal : ivory, bold, true);
        };
        if (d.confirm) label("Regenerate solar system",x,y+15,18,ivory,bold);
        else {
            button(WorldTab,"World",!d.solar);
            button(SolarTab,"Solar System",d.solar);
        }
        if (d.solar && !d.confirm) {
            Planet home;
            home.seed=d.seed;
            home.radius=d.currentRadius;
            home.allBiomes=d.currentAll;
            const auto system=systemSpec(home);
            label("SEED  "+std::to_string(d.seed),x,y+61,12,soft,bold);
            label("SUN    "+radiusKm(system.sunRadius)+" radius",x+217,y+61,12,soft,bold);
            for(int i=0;i<system.count;++i) {
                const auto& b=system.bodies[i];
                const float top=y+82+44.f*i;
                bool here=d.bodyIndex==i;
                const DWORD color=0xff000000u|(int(b.tint.x*255)<<16)|(int(b.tint.y*255)<<8)|int(b.tint.z*255);
                circle(x+11,top+15,i==1 ? 6.f : b.kind==2 ? 11.f : 9.f,color);
                label(b.name(i),x+31,top+7,14,here?teal:ivory,bold);
                label(radiusKm(b.radius),x+159,top+7,12,soft,bold);
                std::string detail=b.kind==2 ? "Gas giant   /   Fatal descent" :
                    b.kind==1 ? "Airless   /   Cratered highlands" : !b.biomes ? "All biomes" : "";
                if(detail.empty()) {
                    for(int j=0;j<habitatCount;++j) if(b.biomes&(1<<j)) {
                        if(detail.size()+std::string(habitatNames[j]).size()>36) { detail+=" +"; break; }
                        if(!detail.empty()) detail+="  /  ";
                        detail+=habitatNames[j];
                    }
                }
                label(detail,x+31,top+26,11,soft);
                button(BodyTravel+i,here ? "Here" : b.kind==2 ? "Descend" : "Travel",here);
                line(x,top+37,x+426,top+37,0x1effffff,1);
            }
            label(d.status.empty() ? "Travel keeps separate terrain and builds on each world." : d.status,
                  x,y+405,13,d.status.empty()?soft:teal);
            return;
        }
        line(x, y + 47, x + 426, y + 47, 0x24ffffff, 1);
        if (d.confirm) {
            label("WORLD NAME", x, y+74,12,soft,bold);
            auto field=rect(WorldNameInput,a);
            box(field,5,0xff14151d,d.naming ? teal : 0x40ffffff);
            if (d.naming && a.selectAll)
                box({x+8,y+101,9.f*d.name.size()+4,25},2,0x80518ba0);
            label(d.name+(d.naming && !a.selectAll ? "|" : ""),x+10,y+114,16,ivory,L"Consolas");
            label(d.status,x,y+318,13,accent,bold);
            label("CURRENT SEED AND SIZE", x, y + 155, 11, soft, bold);
            label(std::to_string(d.seed), x, y + 179, 18, ivory, L"Consolas");
            label("SELECTED SEED AND SIZE", x + 218, y + 155, 11, soft, bold);
            label(d.input, x + 218, y + 179, 18, teal, L"Consolas");
            label(radiusKm(d.currentRadius), x, y + 203, 15, ivory, bold);
            label(radiusKm(d.radius), x + 218, y + 203, 15, teal, bold);
            label("Everyone connected will move to the selected planet.", x, y + 239, 15);
            label("Saves are separate for each seed, radius and biome mode.", x, y + 266, 14, soft);
            label(d.allBiomes ? "Home will use all biomes." : "Home will use seeded biomes and may be airless.", x, y + 287, 14, soft);
            button(WorldCancel, "Back");
            button(WorldConfirm, d.waiting ? "Switching..." : "Switch planet", false, accent);
            return;
        }
        auto two = [](int n) { return std::string(n < 10 ? "0" : "") + std::to_string(n); };
        label("LOCAL TIME", x, y + 73, 12, soft, bold);
        label(two(d.minute/60) + ":" + two(d.minute%60), x + 99, y + 72, 20, ivory, L"Consolas");
        auto r = rect(TimeBar, a);
        float mid = r.Y + r.Height/2;
        DWORD sky[] = {0xff565689,0xffcc8492,0xfff2b37c,0xff89cdda,0xff83dbef,
                       0xff8abddc,0xffffbe75,0xffaa7191,0xff555685};
        for (int i = 0; i < 8; ++i) {
            float left = x + r.Width * i / 8;
            LinearGradientBrush strip(PointF(left, mid), PointF(left + r.Width/8, mid),
                                      Color(sky[i]), Color(sky[i+1]));
            g.FillRectangle(&strip, left, mid-3, r.Width/8 + .3f, 6.f);
        }
        float thumb = x + r.Width * d.minute / 1439;
        circle(thumb, mid, 9, dark);
        circle(thumb, mid, 6.5f, ivory);
        static const char* times[] = {"Dawn", "Noon", "Dusk", "Night"};
        for (int i=0; i<4; ++i)
            button(TimePreset+i, times[i], d.minute == presetMinutes[i]);
        label("LOCAL WEATHER", x, y + 182, 12, soft, bold);
        for (int i=0; i<6; ++i) {
            if (d.weatherMask&(1<<i)) button(WeatherChoice+i, weatherNames[i], d.weather == i);
            else {
                const auto cell=rect(WeatherChoice+i,a);
                label(weatherNames[i],cell.X+cell.Width/2,cell.Y+cell.Height/2,13,0xff767783,bold,true);
            }
        }
        button(SetSpawn,"Set spawn");
        label("RADIUS", x, y+261, 12, soft, bold);
        label(radiusKm(d.radius), x+61, y+260, 18, teal, bold);
        button(DefaultCircumference, "Default", d.radius == defaultPlanetRadius);
        auto track = rect(CircumferenceBar, a);
        mid = track.Y + track.Height/2;
        thumb = x + 426*float(sizePosition(min(d.radius,maxNewRadius)));
        line(x, mid, x+426, mid, 0xff555864, 5);
        if (thumb > x) line(x, mid, thumb, mid, teal, 5);
        circle(thumb, mid, 9, dark);
        circle(thumb, mid, 6.5f, ivory);
        label(radiusKm(minPlanetRadius),x,y+311,11,soft,bold);
        label(radiusKm(maxNewRadius),x+362,y+311,11,soft,bold);
        const auto cb=rect(AllBiomes,a);
        box({cb.X+7,cb.Y+8,16,16},3,d.allBiomes ? teal : dark,a.hover==AllBiomes?ivory:soft);
        if(d.allBiomes) {
            line(cb.X+10,cb.Y+16,cb.X+14,cb.Y+20,dark,2);
            line(cb.X+14,cb.Y+20,cb.X+21,cb.Y+12,dark,2);
        }
        label("All Biomes",cb.X+30,y+261,13,d.allBiomes?teal:ivory,bold);
        label("SEED", x, y + 332, 12, soft, bold);
        auto field = rect(SeedInput, a);
        box(field, 5, 0xff14151d, d.typing ? teal : 0x40ffffff);
        if (d.typing && a.selectAll)
            box({field.X + 8,field.Y + 6,10.f*d.input.size()+4,24}, 2, 0x80518ba0);
        label(d.input + (d.typing && !a.selectAll ? "|" : ""), x+10, y+365, 17, ivory, L"Consolas");
        button(RandomSeed, "Random");
        button(SwitchSeed, "Regenerate", false, d.valid() ? accent : 0);
        label(d.status.empty() ? "Current seed   " + std::to_string(d.seed) + "     /     " + radiusKm(d.currentRadius) : d.status,
              x, y+406, 13, d.status.empty() ? soft : teal);
    }
    void clothingIcon(const UiState& a, float cx, float cy, int i, float scale, bool worn) {
        if (!art || !worn) return;
        if (auto* image=art->gearIcon(i,wardrobeIndex(a.wardrobe,i))) {
            auto saved=g.Save();
            g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
            const float half=24.f*scale;
            g.DrawImage(image,RectF(cx-half,cy-half,2*half,2*half));
            g.Restore(saved);
        }
    }
    void icon(const UiState& a, float x, float y, int id, float scale) {
        if (id < 0)
            return;
        if (id >= firstClothing) {
            clothingIcon(a, x, y, id - firstClothing, scale, true);
            return;
        }
        auto saved = g.Save();
        g.TranslateTransform(x, y);
        g.ScaleTransform(scale, scale);
        if (id == 0) {
            poly({{-8,-13},{12,2},{3,3},{8,12},{4,14},{-1,5},{-7,11}}, 0xffffffff);
        } else if (id == flashlightItem) {
            clothingIcon(a,0,0,garmentCount,1.f,true);
        } else if (art && art->icons[id-1]) {
            g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
            g.DrawImage(art->icons[id-1].get(),RectF(-24.f,-24.f,48.f,48.f));
        } else {
            // A neutral fallback for a third party pack with no artwork.
            DWORD color = 0xff000000 | assets[id-1].color;
            poly({{0,-16},{14,-4},{0,15},{-14,-4}},color);
            poly({{0,-16},{14,-4},{0,1},{-14,-4}},0x50ffffff);
            poly({{0,1},{14,-4},{0,15}},0x56000000);
        }
        g.Restore(saved);
    }
    std::string itemName(const UiState& a, int item) {
        if (item == flashlightItem) return "Flashlight";
        if (item >= firstClothing) return garments[item-firstClothing];
        if (!a.available(item-1)) return "Unavailable";
        return item == 1 ? a.labels[0] : materialName(item-1);
    }
    void backpack(float x, float y, DWORD ink) {
        box({x-4,y-11,8,6},2,0,ink,1.7f);
        box({x-9,y-8,18,18},5,ink);
        box({x-7,y+1,14,7},2,0,0xff362f2c,1.4f);
        line(x-6,y-4,x+6,y-4,0xff362f2c);
        line(x+3,y-4,x+3,y-2,0xff362f2c);
    }
    void tip(float x, float y, const std::string& title) {
        float width = 28 + 7.f*float(title.size());
        box({x-width/2,y-34,width,26},6,0xf51a1922,0x72eec99d);
        label(title,x,y-21,13,ivory,L"Segoe UI Semibold",true);
    }
    void utilities(const UiState& a) {
        box(rect(UtilityBody,a),12,0xf2191923,0x99e6c397);
        if (a.voiceAvailable) {
            const auto b=rect(MicToggle,a);
            float x=b.X+20,y=b.Y+17;
            bool hot=a.hover==MicToggle;
            DWORD color=a.micLive ? 0xff8ff3d3 : 0xffe3ddd6;
            DWORD background=hot ? 0xff454551 : a.micLive ? 0xff17433c : 0xff2a2a33;
            box(b,5,background);
            if (hot && a.space.active) {
                label(a.micLive ? "Mute" : "Unmute",x,y,a.micLive ? 12.f : 9.5f,color,L"Segoe UI Semibold",true);
            } else {
                box({x-3.6f,y-10,7.2f,13},3.6f,color);
                Pen pen(Color(color),1.8f);
                g.DrawArc(&pen,x-7,y-8,14.f,14.f,0.f,180.f);
                line(x,y+6,x,y+10,color,1.8f);
                line(x-4,y+10,x+4,y+10,color,1.8f);
                if (!a.micLive) {
                    line(x-9,y-9,x+9,y+9,background,4.5f);
                    line(x-9,y-9,x+9,y+9,0xffff978b,2);
                }
                if (hot) tip(x,b.Y,keyName(a.physical('V')) + (a.micLive ? "   Mute microphone" : "   Unmute microphone"));
            }
        }
        if (a.inVehicle) return;
        for (int id : {MenuButton, BackpackButton}) {
            auto r = rect(id,a);
            if (r.IsEmptyArea()) continue;
            bool pack = id==BackpackButton, active = pack && a.catalog(), over = id==a.hover;
            box(r,5,active ? 0xff514339 : over ? 0xff464450 : 0x10ffffff,active ? accent : 0);
            float x = r.X+20, y = r.Y+17;
            if (pack) {
                backpack(x+2,y,ivory);
                if (!a.vrActive)
                    label(keyName(a.physical('E')),r.X+4,r.Y+6,10,0xffddd6c7,L"Segoe UI Semibold");
            } else {
                for (int k=0;k<8;k++) {
                    float u=cosf(k*.78539816f), v=sinf(k*.78539816f);
                    line(x+7*u,y+7*v,x+9*u,y+9*v,ivory,3.4f);
                }
                circle(x,y,8.2f,ivory);
                circle(x,y,3.6f,0xff292932);
            }
            if (over && !a.showPalette()) tip(x,r.Y,pack ? "Backpack" : "Menu   Esc");
        }
    }
    void vehicleIcon(int slot, int count, float x, float y) {
        auto saved=g.Save();
        g.TranslateTransform(x,y);
        if (slot==count-1) {
            // An open door and an outward arrow. Exit is always last.
            line(-8,-8,-8,8,ivory,2);
            for (float side : {-1.f,1.f}) {
                line(-8,8*side,0,8*side,ivory,2);
                line(0,8*side,0,5*side,ivory,2);
                line(5,4*side,9,0,ivory,2);
            }
            line(-3,0,9,0,ivory,2);
        } else if (slot==0) {
            // The instrument-panel headlamp symbol.
            Pen lamp(Color(ivory),2.f);
            g.DrawBezier(&lamp,-1.f,-7.f,13.f,-7.f,13.f,7.f,-1.f,7.f);
            line(-1,-7,-1,7,ivory,2);
            for (float dy : {-5.f,0.f,5.f}) line(-10,dy,-4.5f,dy,ivory,1.8f);
        } else if (slot==2) {
            // Upright car under a rollover arrow.
            Pen arc(Color(ivory),1.9f);
            g.DrawArc(&arc,-9.f,-10.f,18.f,17.f,197.f,141.f);
            line(-9,-4,-10,-8,ivory,1.8f);
            line(-9,-4,-5,-5,ivory,1.8f);
            poly({{-8,4},{-5,2},{-3,-2},{3,-2},{5,2},{8,4},{8,7},{-8,7}},ivory);
            poly({{-3,2},{-2,0},{2,0},{3,2}},0xff2a2a33);
            for (float dx : {-5.f,5.f}) line(dx,6,dx,9,ivory,2.6f);
        } else {
            circle(-8,0,3.3f,ivory);
            poly({{-6,-1.6f},{-3,-1.6f},{3,-6},{3,6},{-3,1.6f},{-6,1.6f}},ivory);
            line(3,-6,3,6,ivory,2);
            for (float side : {-1.f,0.f,1.f}) line(6.5f,3*side,10,5*side,ivory,1.8f);
        }
        g.Restore(saved);
    }
    void quickIcon(UiState::Quick action, float x, float y, bool active) {
        using Quick=UiState::Quick;
        const DWORD ink=active ? accent : ivory;
        auto saved=g.Save();
        g.TranslateTransform(x,y);
        switch (action) {
        case Quick::Map:
            // Three folded panels, separated by the button background.
            poly({{-11,-6},{-5,-9},{-5,6},{-11,9}},ink);
            poly({{-3,-9},{3,-6},{3,9},{-3,6}},ink);
            poly({{5,-6},{11,-9},{11,6},{5,9}},ink);
            break;
        case Quick::Fly:
            line(-10,9,10,9,ink,2);
            g.TranslateTransform(0,-1);
            g.RotateTransform(active ? 19.f : -19.f);
            poly({{-10,-6},{-8,-6},{-5,-1},{-1,-1},{-5,-9},{-2,-9},
                  {4,-1},{9,-1},{11,1},{9,2.5f},{-8,2.5f}},ink);
            break;
        case Quick::Gear:
        case Quick::Build:
            g.ScaleTransform(.86f,.86f);
            categoryIcon(action==Quick::Gear ? ClothingTab : BuildingTab,0,0,ink);
            break;
        case Quick::Chat: {
            GraphicsPath bubble(FillModeAlternate);
            bubble.AddArc(-11,-9,9,9,180,90);
            bubble.AddArc(2,-9,9,9,270,90);
            bubble.AddArc(2,-3,9,9,0,90);
            bubble.AddLine(-1,6,-7,11);
            bubble.AddArc(-11,-3,9,9,90,90);
            bubble.CloseFigure();
            for (float dx : {-5.f,0.f,5.f}) bubble.AddEllipse(dx-1.5f,-3.f,3.f,3.f);
            SolidBrush fill{Color(ink)};
            g.FillPath(&fill,&bubble);
            break;
        }
        case Quick::Center: {
            Pen ring(Color(ink),2.f);
            g.DrawEllipse(&ring,-7.5f,-7.5f,15.f,15.f);
            circle(0,0,2.8f,ink);
            for (float side : {-1.f,1.f}) {
                line(0,side*7,0,side*10.5f,ink,2.3f);
                line(side*7,0,side*10.5f,0,ink,2.3f);
            }
            break;
        }
        case Quick::Empty: break;
        }
        g.Restore(saved);
    }
    void actionBar(const UiState& a) {
        box(rect(BarBody,a),12,0xf2191923,0x99e6c397);
        const int count=a.barSlots();
        for (int i=0; i<count; ++i) {
            auto r=rect(ActionSlot+i,a);
            const int item=a.inVehicle ? 0 : a.shortcuts[i];
            const bool over=a.scene() && a.hover==ActionSlot+i && r.Contains(a.mx/s,a.my/s);
            const bool hint=over && !a.dragging();
            const auto quick=a.quickAction(i);
            const bool active=quick==UiState::Quick::Map ? a.mapOpen() :
                              quick==UiState::Quick::Fly ? a.flying :
                              quick==UiState::Quick::Gear ? a.gear() :
                              a.inVehicle ? a.drivingCar && i==0 && a.headlights :
                              item==flashlightItem ? a.flash : item>=firstClothing && holds(a,item);
            const bool focused=a.vrActive && i==a.vrSlot;
            box(r,5,focused ? 0xff355561 : active ? 0xff514339 : over ? 0xff464450 : 0x10ffffff,
                focused ? 0xffa6e7f0 : active ? accent : 0);
            if (a.inVehicle) vehicleIcon(i,count,r.X+22,r.Y+18);
            else if (quick!=UiState::Quick::Empty) {
                constexpr const char* names[]={"","Map","Fly","Gear","Build","Chat","Center"};
                const char* title=quick==UiState::Quick::Fly && a.flying ? "Land" : names[int(quick)];
                // The VR panel ends at the bar's edge. Keep its hover text inside the slot.
                if (hint && a.space.active)
                    label(title,r.X+20,r.Y+20,quick==UiState::Quick::Center ? 11.f : 12.f,
                          active ? accent : ivory,L"Segoe UI Semibold",true);
                else {
                    const bool twoDigits=i>=9;
                    quickIcon(quick,r.X+(twoDigits ? 24 : 22),r.Y+(twoDigits ? 19 : 18),active);
                    if (hint) tip(r.X+20,r.Y,title);
                }
            }
            else if (item >= flashlightItem || a.available(item-1)) icon(a,r.X+22,r.Y+18,item,.60f);
            else if (item) label("?",r.X+21,r.Y+17,15,muted,L"Segoe UI",true);
            label(std::to_string(i+1),r.X+4,r.Y+6,10,0xffddd6c7,L"Segoe UI Semibold");
            if (hint && !a.space.active && quick==UiState::Quick::Empty) {
                if (a.inVehicle) {
                    tip(r.X+20,r.Y,i==count-1 ? "Exit vehicle" : i==1 ? "Horn" : i==2 ? "Right vehicle" :
                        a.headlights ? "Turn headlights off" : "Turn headlights on");
                } else {
                    std::string name = item ? itemName(a,item) : "Assign from backpack";
                    tip(r.X+20,r.Y,name+(i==9 ? "   [0]" : ""));
                }
            }
        }
    }
    void bar(const UiState& a) {
        box(rect(BarBody, a), 12, 0xf2191923, 0x99e6c397);
        if (a.attached) {
            auto r = rect(AttachedItem,a);
            box(r,12,0xf2191923,0x99e6c397);
            box({r.X+4,r.Y+4,34,34},5,a.tool ? 0xff514339 : a.hover==AttachedItem ? 0xff464450 : 0x10ffffff,
                a.tool ? accent : 0);
            icon(a,r.X+22,r.Y+22,a.material+1,.62f);
            label("1", r.X+7,r.Y+10,10,0xffddd6c7,L"Segoe UI Semibold");
            if (a.hover == AttachedItem && !a.showPalette()) {
                std::string name = itemName(a, a.material + 1);
                if (structural(a.material)) name += "    Ctrl + click to join";
                tip(r.X + 21, r.Y, name);
            }
        }
        constexpr const char* names[] = {"Select", "Move", "Rotate", "Stretch", "Paint", "Raise", "Lower", "Flatten", "Clear"};
        static_assert(std::size(names) == UiState::toolCount + UiState::terrainCount);
        const int selection=a.terrainTool<0 ? a.mode : UiState::toolCount+a.terrainTool;
        for (int i = 0; i < a.buildSlots(); ++i) {
            const int id=UiState::buildButton(i);
            auto r = rect(id, a);
            bool active = !a.tool && i == selection, over = a.hover == id;
            box(r, 5, active ? 0xff535660 : over ? 0xff464450 : 0x10ffffff);
            label(id==TerrainButton+int(TerrainTool::Clear) ? (a.logical('C')=='C' ? "C" : "") : std::to_string(i+2),r.X+4,r.Y+6,10,0xffddd6c7,L"Segoe UI Semibold");
            float x = r.X + 21, y = r.Y + 18;
            constexpr DWORD ink = 0xffffffff;
            if (over && !a.showPalette()) {
                box({x - 35, r.Y - 34, 70, 26}, 6, 0xf51a1922, 0x72eec99d);
                bool uniform = i == EditTool::stretchMode && a.page == Page::Edit && a.edit.uniform();
                label(uniform ? "Scale" : names[i], x, r.Y - 21, 13, ivory, L"Segoe UI Semibold", true);
            }
            auto miniature = g.Save();
            g.TranslateTransform(x, y);
            g.ScaleTransform(.64f, .64f);
            g.TranslateTransform(-x, -y);
            if (i == 0)
                icon(a, x, y, 0, 1.f);
            if (i == 1) {
                auto saved = g.Save();
                g.TranslateTransform(x, y);
                for (int j = 0; j < 4; j++) {
                    line(0, 0, 0, -10, ink, 2.6f);
                    poly({{-5, -7}, {0, -13}, {5, -7}}, ink);
                    g.RotateTransform(90);
                }
                g.Restore(saved);
            }
            if (i == 2) {
                Pen arc(Color(ink), 2.8f);
                g.DrawArc(&arc, x - 10, y - 10, 20.f, 20.f, -45.f, 305.f);
                poly({{x - 8, y - 10}, {x, y - 15}, {x, y - 5}}, ink);
            }
            if (i == EditTool::paintMode) {
                box({x - 13, y - 13, 21, 10}, 3, ink);
                line(x + 9, y - 8, x + 12, y - 8, ink, 2);
                line(x + 12, y - 8, x + 12, y, ink, 2);
                line(x + 12, y, x, y + 3, ink, 2);
                line(x, y + 5, x, y + 13, ink, 5);
            }
            if (i == EditTool::stretchMode) {
                box({x-13,y+6,7,7},1,ink);
                box({x+6,y-13,7,7},1,ink);
                line(x-6,y+6,x+6,y-6,ink,2.6f);
                for (float dir : {-1.f,1.f}) {
                    line(x+dir,y-dir*6,x+dir*6,y-dir*6,ink,2.6f);
                    line(x+dir*6,y-dir,x+dir*6,y-dir*6,ink,2.6f);
                }
            }
            if (id==TerrainButton+int(TerrainTool::Clear)) {
                poly({{x-12,y+2},{x-6,y-4},{x+3,y+5},{x,y+8},{x-6,y+8}},ink);
                poly({{x-4,y-6},{x+3,y-13},{x+12,y-4},{x+5,y+3}},ink);
                line(x-13,y+11,x+13,y+11,ink,2.5f);
                line(x+7,y+7,x+9,y+7,ink,2.6f);
                line(x+12,y+4,x+13,y+4,ink,2.6f);
            } else if (id==TerrainButton+int(TerrainTool::Flatten)) {
                poly({{x-14,y+11},{x-8,y+3},{x+8,y+3},{x+14,y+11}},ink);
                line(x-12,y-2,x+12,y-2,ink,2.6f);
                line(x-8,y-8,x+8,y-8,ink,2.6f);
            } else if (id>=TerrainButton) {
                const bool up=id==TerrainButton+int(TerrainTool::Raise);
                const float crest=y+(up ? 1 : 10), side=y+(up ? 9 : 4);
                poly({{x-14,y+13},{x-12,side},{x,crest},{x+12,side},{x+14,y+13}},ink);
                const float head=y+(up ? -13 : 1);
                line(x,head,x,head+(up ? 10 : -13),ink,2.8f);
                for (float dir : {-1.f,1.f}) line(x,head,x+dir*6,head+(up ? 6 : -6),ink,2.8f);
            }
            g.Restore(miniature);
        }
        if (a.canSnap) {
            const auto r=rect(GridToggle,a);
            const bool over=a.hover==GridToggle;
            box(r,5,a.gridSnap ? 0xff514339 : over ? 0xff464450 : 0x10ffffff,a.gridSnap ? accent : 0);
            label("0",r.X+4,r.Y+6,10,0xffddd6c7,L"Segoe UI Semibold");
            if (over && (a.space.active || a.showPalette())) {
                label("Snap",r.X+20,r.Y+20,12,a.gridSnap ? accent : ivory,L"Segoe UI Semibold",true);
            } else {
                const float x=r.X+22,y=r.Y+18;
                for (float d : {-9.f,-3.f,3.f,9.f}) {
                    line(x+d,y-9,x+d,y+9,0xffffffff,1.35f);
                    line(x-9,y+d,x+9,y+d,0xffffffff,1.35f);
                }
                if (over) tip(x,r.Y,a.gridSnap ? "Disable grid snap" : "Enable grid snap");
            }
        }
    }
    void panel(RectF r, const UiState& a, const std::string& heading, int closeButton = ClosePanel) {
        if (a.page == Page::Map && !a.space.active) {
            SolidBrush dim(Color(70, 18, 16, 24));
            g.FillRectangle(&dim, 0.f, 0.f, W, H);
        }
        surface(r);
        float top = 58;
        line(r.X+1,r.Y+top,r.GetRight()-1,r.Y+top,0xff141517,1);
        line(r.X+1,r.Y+top+1,r.GetRight()-1,r.Y+top+1,0x18ffffff,1);
        label(heading, r.X + 22, r.Y + top/2, 19, ivory, L"Segoe UI Semibold");
        closeIcon(a, closeButton);
    }
    void closeIcon(const UiState& a, int closeButton) {
        auto close = rect(closeButton, a);
        float cx = close.X + 17, cy = close.Y + 17;
        if (a.hover == closeButton)
            circle(cx, cy, 16, 0x30ffffff);
        line(cx - 5, cy - 5, cx + 5, cy + 5, ivory, 1.5f);
        line(cx - 5, cy + 5, cx + 5, cy - 5, ivory, 1.5f);
    }
    void itemTile(RectF r, bool filled, bool over=false, bool selected=false) {
        // Recess only the top edge. A single hairline catches the light at
        // the bottom of an empty cell and at the top of a populated tile.
        const DWORD base = selected ? 0xff1e343a : over ? 0xff34383b :
                           filled ? 0xff151719 : 0xff232528;
        box(r,4,base);
        line(r.X+4,r.Y+1,r.GetRight()-4,r.Y+1,
             selected ? 0xff87c8d2 : over ? 0x38ffffff : filled ? 0x18ffffff : 0x31000000,1);
        if (!filled && !over)
            line(r.X+4,r.GetBottom(),r.GetRight()-4,r.GetBottom(),0x0effffff,1);
    }
    void wear(const UiState& a) {
        auto body = rect(PlayerBody, a);
        panel(body,a,"Player",PlayerClose);
        line(body.X+18,body.Y+399,body.X+346,body.Y+399,0x21ffffff,1.f);
        label("Body",body.X+20,body.Y+425,14,muted);
        label("Skin",body.X+20,body.Y+463,14,muted);
        label("Hair",body.X+20,body.Y+499,14,muted);
        for (int i=0;i<2;i++) {
            const int id=TypeChoice+i;
            const auto r=rect(id,a);
            bool chosen=a.look.bodyType==i+1;
            box(r,7,chosen ? 0xfff4ca93 : a.hover==id ? 0xff424756 : 0xff191a23);
            label(i ? "Type 2" : "Type 1",r.X+60,r.Y+16,14,chosen ? dark : ivory,L"Segoe UI Semibold",true);
        }
        for (int id=SkinChoice;id<HairChoice+8;id++) {
            bool hair=id>=HairChoice;
            const int i=id-(hair ? HairChoice : SkinChoice);
            const auto r=rect(id,a);
            const float x=r.X+15, y=r.Y+16;
            const Vec c=hair ? hairPalette[i] : skinPalette[i];
            if ((hair ? a.look.hairColor : a.look.skinTone)==i)
                circle(x,y,14,ivory);
            else if (a.hover==id) circle(x,y,14,0x8cffffff);
            circle(x,y,12,dark);
            circle(x,y,10.5f,Color(255,BYTE(c.x*255),BYTE(c.y*255),BYTE(c.z*255)).GetValue());
        }
        const float center = body.X + 182;
        SolidBrush shadow(Color(0x890e101a));
        g.FillEllipse(&shadow, center-43, body.Y+280, 86.f, 14.f);
        if (art) {
            if (auto* model=art->dressingRoom(a.outfit,a.wardrobe,a.look)) {
                auto mode=g.GetInterpolationMode();
                g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
                g.DrawImage(model, RectF(center-66,body.Y+66,132,228));
                g.SetInterpolationMode(mode);
            }
        }

        for (int i = 0; i < garmentCount; ++i) {
            auto r = rect(Garment + i, a);
            bool worn = (a.outfit & (1 << i)) != 0 && (!a.dragging() || a.origin != Garment + i);
            bool target = a.dragging() && accepts(Garment + i, a.drag);
            itemTile(r,worn,a.hover == Garment+i,target);
            if (worn)
                circle(r.GetRight() - 10, r.Y + 10, 2.6f, accent);
            bool back = firstClothing + i == backpackItem;
            float cx = r.X + r.Width / 2, cy = r.Y + (back ? 26 : 22);
            clothingIcon(a, cx, cy, i, a.hover == Garment+i ? .83f : .75f, worn);
            label(back ? "Back" : garments[i], cx, r.Y + (back ? 57 : 56), 13,
                  worn ? ivory : 0xffaca7af, L"Segoe UI Semibold", true);
        }
        for (int i = 0; i < 3; ++i) {
            int id = i == 2 ? Accessory : Hand + i;
            auto r = rect(id, a);
            bool over = a.dragging() ? accepts(id, a.drag) : a.hover == id;
            float x = r.X + r.Width / 2, y = r.Y + 26;
            bool visible = !a.dragging() || a.origin != id;
            itemTile(r,visible && (i == 2 ? a.hasFlashlight : a.hands[i] > 0),
                     over,(a.dragging() && over) || (i == 2 && a.flash));
            if (i == 2)
                label(keyName(a.physical('F')), r.X + 6, r.Y + 10, 11, accent, L"Segoe UI Semibold");
            if (i == 2 && a.hasFlashlight && visible) {
                if (a.flash)
                    circle(x + 5, y - 6, 18, 0x33ffe7a0);
                icon(a, x, y, flashlightItem, .76f);
                circle(r.GetRight() - 10, r.Y + 10, 3, a.flash ? accent : 0xff74727d);
            } else if (i != 2 && a.hands[i] > 0 && visible)
                icon(a, x, y, a.hands[i], .76f);
            else {
                line(x - 8, y, x + 8, y, over ? accent : 0xff827e8a, 2);
                line(x, y - 8, x, y + 8, over ? accent : 0xff827e8a, 2);
            }
            label(i == 0            ? "Main hand"
                  : i == 1          ? "Off hand"
                  : a.hasFlashlight ? "Flashlight"
                                    : "Accessory",
                  x, r.Y + 57, 13, ivory, L"Segoe UI Semibold", true);
        }
    }
    void inventory(const UiState& a) {
        const auto bounds = rect(PanelBody, a);
        const float x = bounds.X, y = bounds.Y;
        constexpr const char* categories[] = {"Inventory", "Building", "Decorations", "Foliage", "Functional",
                                              "Vehicles", "Equipment", "Clothing"};
        static_assert(std::size(categories) == ClothingTab - InventoryTab + 1);
        constexpr DWORD cyan = 0xff92ddea, grey = 0xffc3c8cc;
        constexpr const wchar_t* bold = L"Segoe UI Semibold";
        box({x-4,y+1,bounds.Width+8,bounds.Height+6},10,0x48000000);
        box(bounds,7,0xff2b2d30);
        line(x+7,y+1,bounds.GetRight()-7,y+1,0x1affffff,1);
        backpack(x+32,y+28,0xffe0c4a6);
        label("Backpack",x+54,y+28,17,ivory,bold);
        label(categories[a.category-InventoryTab],x+158,y+29,14,grey,bold);
        closeIcon(a,ClosePanel);
        line(x+1,y+55,bounds.GetRight()-1,y+55,0x38000000,1);
        line(x+58,y+55,x+58,y+bagFooter,0x38000000,1);
        for (int id = InventoryTab; id <= ClothingTab; ++id) {
            auto r = rect(id,a);
            bool active = id == a.category, over = a.hover == id;
            DWORD background = active ? 0xff334a52 : over ? 0xff3b3e41 : 0xff2b2d30;
            if (active || over) box(r,5,background);
            categoryIcon(id, r.X+20, r.Y+21, active || over ? 0xffffffff : 0xffb4b7b9, background);
        }
        int count = a.items();
        const int filled=std::max(0,count-a.scroll*UiState::columns);
        for (int cell=filled; cell<UiState::columns*UiState::visibleRows; ++cell) {
            auto r = inventorySlot(x,y,cell);
            itemTile({r.X,r.Y,r.Width,r.Width},false);
        }
        std::string detail;
        for (int i=1; i<=lastItem; ++i) {
            auto r = rect(Item+i,a);
            if (!r.Width) continue;
            bool selected = a.attached && a.material == i-1, over = a.hover == Item+i;
            itemTile({r.X,r.Y,r.Width,r.Width},true,over,selected);
            float cx = r.X+r.Width/2;
            const float scale = 1.f;
            icon(a, cx, r.Y+r.Width/2, i, over ? 1.1f*scale : scale);
            if (i <= materialCount) {
                // Artwork can contain several materials. Mark just the finish,
                // preserving the pack artist's windows, trim and other details.
                const unsigned paint = i == 3 && a.canWood ? woodPaint(a.wood) : a.finishes[i-1];
                if (paint && paint < std::size(paints)) {
                    circle(r.GetRight()-10, r.Y+50, 7, dark);
                    circle(r.GetRight()-10, r.Y+50, 5.5f, paints[paint]);
                }
            }
            std::string name = itemName(a,i);
            bool equipped = i >= flashlightItem && holds(a,i);
            if (over || (selected && detail.empty())) {
                detail = name;
                if (equipped) detail += "    /    Equipped";
                if (selected && (display(i-1) || diffuser(i-1)))
                    detail += "    /    " + keyName(a.physical('R')) + (display(i-1) ? "   Power" : "   Glow");
            }
            // Wrap two-word labels below the square. The footer shows the full name.
            Font font(bold, a.category==FoliageTab && name.size()>=10 ? 10.f : 11.5f, FontStyleRegular, UnitPixel);
            SolidBrush text(Color(selected ? cyan : 0xffeff1f2));
            StringFormat format(StringFormat::GenericTypographic());
            format.SetAlignment(StringAlignmentCenter);
            format.SetFormatFlags(StringFormatFlagsNoWrap);
            format.SetLineAlignment(StringAlignmentCenter);
            format.SetTrimming(StringTrimmingEllipsisCharacter);
            std::wstring wide(name.begin(),name.end());
            auto caption = [&](const std::wstring& part, float top) {
                g.DrawString(part.c_str(),int(part.size()),&font,
                             RectF(r.X-1,top,r.Width+2,13),&format,&text);
            };
            auto split = wide.size() > 8 ? wide.find(L' ') : std::wstring::npos;
            caption(wide.substr(0,split), r.Y+60);
            if (split != std::wstring::npos)
                caption(wide.substr(split+1), r.Y+72);
            if (equipped) {
                float px = r.GetRight()-8, py = r.Y+8;
                line(px-4,py,px-1,py+3,cyan,1.7f);
                line(px-1,py+3,px+4,py-3,cyan,1.7f);
            }
        }
        if (a.overflow() > 0) {
            auto r = rect(ScrollTrack,a);
            float size = r.Height * UiState::visibleRows / a.rows();
            box({r.X+5, r.Y, 4, r.Height}, 2, 0xff141517);
            box({r.X+5, r.Y+(r.Height-size)*a.scroll/a.overflow(), 4, size}, 2,
                a.hover == ScrollTrack ? cyan : 0xff9da1a5);
        }
        line(x+1,y+bagFooter,bounds.GetRight()-1,y+bagFooter,0x38000000,1);
        if (detail.size()>36) detail=detail.substr(0,33)+"...";
        label(detail, x+17,y+bagFooter+20,13,cyan,bold);
        label(std::to_string(count)+(count==1 ? " item" : " items"),x+477,y+bagFooter+20,13,grey,bold,true);
        if (a.hover >= InventoryTab && a.hover <= ClothingTab && !a.dragging()) {
            auto tab = rect(a.hover,a);
            float cx = tab.GetRight()+56, cy = tab.Y+21;
            matte({cx-48,cy-15,96,30},0xff262729,0xff141517,0xff525659);
            label(categories[a.hover-InventoryTab],cx,cy,13,ivory,bold,true);
        }
    }
    void variants(const UiState& a, float lift) {
        static constexpr const char* colors[] = {"Original", "Ivory", "Charcoal", "Terracotta",
                                                "Amber", "Sage", "Teal", "Blue", "Plum"};
        static_assert(std::size(colors) == basicPaints);
        constexpr DWORD cyan = 0xff92ddea;
        const auto body = rect(VariantBody,a);
        const auto tile = variantTile(a);
        const int slot = a.variantItem - firstClothing, selected = a.variantIndex();
        const int hover = a.hover - VariantSwatch, count = a.variantCount();
        const bool wood = a.variantWood();
        // The extended tile is decorative. Its original button remains the
        // drag/click target. The square palette intercepts the full grid,
        // including its unused recesses, so they never click through.
        const auto stem=previewPane(tile,body);
        const RectF card = tile.Width ? RectF(min(stem.X,body.X),body.Y,
                                               stem.Width+body.Width,body.Height) : body;
        box({card.X-3,card.Y-1,card.Width+6,card.Height+5},9,0x64000000);
        box(card,7,0xff181c1f);
        line(card.X+7,card.Y+1,card.GetRight()-7,card.Y+1,0x31ffffff,1);
        if (tile.Width) {
            const bool gear = tile.Width > 70;
            const float cx=stem.X+stem.Width/2;
            const float scale = (gear ? .84f : 1.f) + .16f*lift;
            icon(a,cx,tile.Y+(gear ? 23.f : 30.f)-lift,a.variantItem,scale);
            const auto title = itemName(a,a.variantItem);
            std::wstring wide(title.begin(),title.end());
            Font font(L"Segoe UI Semibold",gear ? 13.f : 11.5f,FontStyleRegular,UnitPixel);
            StringFormat fmt(StringFormat::GenericTypographic());
            fmt.SetAlignment(StringAlignmentCenter);
            fmt.SetLineAlignment(StringAlignmentCenter);
            fmt.SetTrimming(StringTrimmingEllipsisCharacter);
            SolidBrush text{Color(ivory)};
            g.DrawString(wide.c_str(),int(wide.size()),&font,
                         RectF(stem.X+2,tile.Y+(gear ? 42.f : 58.f),stem.Width-4,30),&fmt,&text);
            if (slot>=0 && holds(a,a.variantItem)) {
                const float px=stem.GetRight()-10, py=tile.Y+9;
                line(px-4,py,px-1,py+3,cyan,1.7f);
                line(px-1,py+3,px+4,py-3,cyan,1.7f);
            }
        }
        for (int i=0; i<9; ++i) {
            auto r = swatch(body,i);
            const float cx=r.X+r.Width/2, cy=r.Y+r.Height/2;
            if (i >= count) {
                box({cx-10,cy-10,20,20},2,0xff303235);
                continue;
            }
            const DWORD tint = slot >= 0 ? 0xff000000 | wardrobeColor(slot,i) :
                               wood ? woodColor(i) : i ? paints[i] : 0xff565360;
            if (selected == i || hover == i)
                box({cx-12,cy-12,24,24},4,dark,selected == i ? cyan : ivory,1.6f);
            matte({cx-10,cy-10,20,20},tint,tint,0x9a08090b,false,2);
            if (wood) {
                for (float dy : {-5.f,0.f,5.f})
                    line(cx-8,cy+dy+1,cx+8,cy+dy-1,0x36542814,1.2f);
            } else if (slot < 0 && !i) {
                line(cx-6,cy+6,cx+6,cy-6,ivory,2);
            }
            if (selected == i && (i || wood || slot>=0)) {
                circle(cx,cy,7,0xb0141618);
                line(cx-4,cy,cx-1,cy+3,ivory,1.8f);
                line(cx-1,cy+3,cx+4,cy-3,ivory,1.8f);
            }
        }
        if (hover>=0 && hover<count) {
            std::string name = slot>=0 ? wardrobeName(slot,hover) : wood ? woodNames[hover] : colors[hover];
            const auto chip = swatch(body,hover);
            const float margin = 20 + 3.5f*float(name.size());
            tip(std::clamp(chip.X+chip.Width/2,margin,max(margin,W-margin)),
                body.Y<38 ? body.GetBottom()+42 : body.Y,name);
        }
    }
    void buildBar(const UiState& a) {
        bar(a);
        if (a.showPalette()) {
            box(rect(PaletteBody, a), 9, 0xf7191923, 0x80e6c397);
            bool wood = a.woodPalette();
            unsigned color = a.page == Page::Edit ? a.edit.preview.paint : woodPaint(a.wood);
            for (int i = 0; i < a.colors(); ++i) {
                auto r = rect(Swatch + i, a);
                float cx = r.X + r.Width / 2, cy = r.Y + 21;
                bool selected = color == (wood ? woodPaint(i) : unsigned(i));
                DWORD stroke = selected ? accent : a.hover == Swatch + i ? ivory : 0;
                if (wood) {
                    box({r.X + 1, r.Y + 1, r.Width - 2, 40}, 5, 0x13ffffff, stroke, 1.4f);
                    box({cx - 17, cy - 14, 34, 12}, 3, woodColor(i));
                    for (float dy : {-11.f, -7.f, -4.f})
                        line(cx - 14, cy + dy, cx + 14, cy + dy - .8f, 0x38602916, 1);
                    label(woodNames[i], cx, cy + 9, 11, selected ? accent : ivory, L"Segoe UI Semibold",
                          true);
                } else {
                    if (stroke)
                        circle(cx, cy, 13.5f, stroke);
                    circle(cx, cy, 12, dark);
                    circle(cx, cy, 10, i ? paints[i] : 0xff565360);
                    if (!i)
                        line(cx - 6, cy + 6, cx + 6, cy - 6, ivory, 2);
                }
            }
        }
    }
    void dragged(const UiState& a) {
        if (a.dragging()) {
            float cx = a.mx / s, cy = a.my / s;
            box({cx - 25, cy - 25, 50, 50}, 8, 0xcf221f28, accent);
            icon(a, cx, cy, a.drag, 1.1f);
        }
    }
    void editor(const UiState& a) {
        const auto& e = a.edit;
        float x = float(e.center.x), y = float(e.center.y);
        auto active = [&](int i) { return e.handle >= 0 ? e.handle == i : a.hover == Axis+i; };
        constexpr DWORD bright=0xffffffff, quiet=0xdde4e8ec, ink=0xff202329, shade=0x50111821;
        constexpr DWORD axisColor[]={0xffff6866,0xff61dc91,0xff64afff};
        constexpr DWORD axisLight[]={0xffffb4ad,0xffaff6c9,0xffafd8ff};
        constexpr const char* faceName[]={"X+","Y+","Z+","X-","Y-","Z-"};
        bool stretch = a.mode == EditTool::stretchMode;
        bool all = stretch && e.shiftDown && !e.uniform();
        if (e.visible && (a.mode == 0 || a.mode == 2)) {
            for (int i = 0; i < 2; ++i) {
                const auto& ring = e.rings[i];
                bool hot = active(i ? 5 : 3);
                // A quieter back arc makes the two planes read in depth.
                for (int half=0; half<2; ++half) {
                    std::array<PointF,49> arc;
                    for (int k=0; k<=48; ++k) {
                        auto v=ring.at((k+half*48)*3.141592653589793/48.);
                        arc[k]={x+float(v.x), y+float(v.y)};
                    }
                    bool nearSide = (ring.sign>0)==(half==1);
                    Pen stroke(Color(hot ? (nearSide ? bright : quiet) :
                                     (nearSide ? quiet : 0x91d5dbe0)), hot ? 3.f : 2.f);
                    g.DrawLines(&stroke,arc.data(),int(arc.size()));
                }
                auto pos=ring.at((i ? e.tilt : e.rotation)*ring.sign-.74);
                float px=x+float(pos.x), py=y+float(pos.y);
                circle(px,py+2,hot ? 7.f : 5.f,shade);
                circle(px,py,hot ? 7.f : 5.f,bright);
                if (e.shiftDown && (hot || a.mode==2)) {
                    // Align the ticks with the actual absolute snap angles.
                    Vec vertical=unit(e.source.center);
                    double base=i ? atan2(-dot(e.source.axes.z,vertical),dot(e.source.axes.y,vertical))
                                  : heading(e.source.axes.x,vertical);
                    for (int n=0;n<24;n++) {
                        auto v=ring.at((n*turnStep-base)*ring.sign-.74);
                        circle(x+float(v.x),y+float(v.y),n%6 ? 1.9f : 3.f,bright);
                    }
                }
            }
        }
        if (e.visible && (a.mode==0 || a.mode==1 || stretch)) {
            for (int i=0; i<(stretch ? e.faceCount() : 3); ++i) {
                auto d=stretch ? e.faceDirection(i) : e.directions[i];
                float dx=float(d.x), dy=float(d.y);
                // Keep the full pick radius for small displays. Both signs
                // use the same hue even as the camera crosses an axis.
                float tx=x+dx*117, ty=y+dy*117;
                bool hot=all || active(stretch ? EditTool::firstStretch+i : i);
                DWORD tint=stretch && e.uniform() ? (hot ? bright : quiet)
                                                  : (hot ? axisLight[i%3] : axisColor[i%3]);
                float width=hot ? 3.f : 2.f;
                float gap=stretch ? 8.f : 11.f;
                line(x+dx*8,y+dy*8+2,tx-dx*gap,ty-dy*gap+2,shade,width);
                line(x+dx*8,y+dy*8,tx-dx*gap,ty-dy*gap,tint,width);
                if (stretch) {
                    float r=hot ? 10.f : 9.f, halfWidth=e.uniform()?r:r+1.f;
                    box({tx-halfWidth,ty-r+1.5f,2*halfWidth,2*r},3.5f,shade);
                    box({tx-halfWidth,ty-r,2*halfWidth,2*r},3.5f,tint);
                    if (e.uniform()) {
                        line(tx-5,ty+5,tx+5,ty-5,ink,1.8f);
                        for (float c : {-5.f,5.f}) {
                            line(tx,ty-c,tx+c,ty-c,ink,1.8f);
                            line(tx+c,ty,tx+c,ty-c,ink,1.8f);
                        }
                    } else {
                        label(faceName[i],tx,ty,11.5f,ink,L"Segoe UI Bold",true);
                    }
                } else {
                    float r=hot ? 7.f : 5.5f;
                    float ax=tx-dx*12, ay=ty-dy*12;
                    poly({{tx,ty},{ax+dy*r,ay-dx*r},{ax-dy*r,ay+dx*r}},tint);
                }
            }
            if (stretch) box({x-5,y-5,10,10},2,all ? bright : quiet);
            else {
                circle(x,y+2,active(4) ? 10.f : 8.f,shade);
                circle(x,y,active(4) ? 10.f : 8.f,bright);
            }
        }
        if (stretch) {
            for (int i=0; i<e.sizeHandles(); ++i) {
                auto r=rect(SizeField+i,a);
                bool typing=e.dimension==i;
                bool hot=all || typing || a.hover==SizeField+i || active(EditTool::firstStretch+i) ||
                         active(EditTool::firstStretch+3+i);
                DWORD axisInk=e.uniform()?quiet:axisColor[i];
                box(r,6,hot ? (e.uniform()?bright:axisLight[i]) : 0xe3191b21);
                label(e.uniform() ? "Scale" : std::string(1,char('X'+i)),r.X+(e.uniform()?25:12),42,
                      13,hot ? ink : axisInk,L"Segoe UI Bold",true);
                label(typing ? e.input+"|" : e.uniform() ? e.percent() : e.centimetres(i),
                      r.GetRight()-57,42,13,hot ? ink : bright,L"Segoe UI Semibold",true);
                label(e.uniform() ? "%" : "cm",r.GetRight()-14,42,12,hot ? ink : muted,L"Segoe UI",true);
            }
        }
    }
    void homeIcon(float x, float y) {
        constexpr DWORD tint=0xffffe5ac;
        line(x-7,y,x,y-6,tint,2.2f);
        line(x,y-6,x+7,y,tint,2.2f);
        poly({{x-5,y},{x,y-4},{x+5,y},{x+5,y+6},{x+1.6f,y+6},{x+1.6f,y+1},
              {x-1.6f,y+1},{x-1.6f,y+6},{x-5,y+6}},tint);
    }
    void mapPin(float x,float y,DWORD color) {
        poly({{x-5,y},{x+5,y},{x,y+8}},color);
        circle(x,y-2,5.6f,color);
        circle(x,y-2,2.3f,dark);
    }
    void mapPerson(float x,float y,DWORD color) {
        circle(x,y-4,3.5f,color);
        box({x-6.5f,y+1,13,6},3,color);
    }
    // Draw last so that map labels and the coordinate prompt can't cover the menu.
    void mapSelector(const UiState& a,const Planet& planet) {
        const auto field=rect(MapSelector,a);
        if (field.Width<=0) return;
        const auto system=systemSpec(planet);
        auto showBody=[&](int i,RectF row) {
            const auto& tint=system.bodies[i].tint;
            const DWORD color=0xff000000u|(int(tint.x*255)<<16)|(int(tint.y*255)<<8)|int(tint.z*255);
            const float x=row.X+21, y=row.Y+row.Height*.5f, radius=i==1 ? 6.5f : 8.5f;
            circle(x,y,radius+1,dark);
            circle(x,y,radius,color);
            SolidBrush shade(Color(0x51000000));
            g.FillPie(&shade,x-radius,y-radius,2*radius,2*radius,-70.f,180.f);
            label(a.mapBodies[i],row.X+41,y,15,ivory,L"Segoe UI Semibold",false,row.Width-72);
        };
        keycap(field,a.hover==MapSelector,a.mapMenu);
        showBody(a.mapBody,field);
        const float x=field.GetRight()-20,y=field.Y+field.Height*.5f, d=a.mapMenu ? -2.5f : 2.5f;
        line(x-5,y-d,x,y+d,ivory,2);
        line(x,y+d,x+5,y-d,ivory,2);
        if (!a.mapMenu) return;
        auto menu=rect(MapBodyRow,a);
        for (int i=1;i<mapBodyCount;++i)
            if (!a.mapBodies[i].empty()) menu.Height+=rect(MapBodyRow+i,a).Height;
        menu.Inflate(4,4);
        surface(menu);
        for (int i=0;i<mapBodyCount;++i) {
            if (a.mapBodies[i].empty()) continue;
            auto row=rect(MapBodyRow+i,a);
            const bool current=a.mapBody==i;
            if (a.hover==MapBodyRow+i || current)
                box(row,4,a.hover==MapBodyRow+i ? 0xff47545e : 0xff2f464e);
            showBody(i,row);
            if (current) {
                const float cy=row.Y+row.Height*.5f;
                line(x-6,cy,x-2,cy+4,0xff8ae7db,2);
                line(x-2,cy+4,x+6,cy-5,0xff8ae7db,2);
            }
        }
    }
    void mapPanel(const UiState& a) {
        panel({W * .5f - 420, H * .5f - 263, 840, 526}, a, "Map",MapClose);
        const float header=H*.5f-234;
        const float left=W*.5f-420;
        const auto& title=a.worldName.empty() || a.mapBodies[0].empty() ? a.mapTitle : a.worldName;
        label(title,left+81,header,title.size()>27 ? 13.f : 15.f,muted,L"Segoe UI Semibold",false,219);
        if(a.mapAirless) {
            label("Airless surface",left+452,header,14,muted,L"Segoe UI Semibold");
            return;
        }
        // Only report local conditions when this map has a camera location.
        if (a.mapShowSelf) {
            label("Local",left+314,header,13,muted);
            circle(left+358,header,4.5f,a.localWeather.color);
            label(a.localWeather.name,left+370,header,14,ivory,L"Segoe UI Semibold");
            line(left+442,header-8,left+442,header+8,0x42ffffff,1);
        }
        label("Preset",left+459,header,13,muted);
        label(weatherNames[a.climate],left+505,header,14,ivory,L"Segoe UI Semibold");
        auto toggle=rect(Radar,a);
        keycap(toggle,a.hover==Radar,a.radar);
        float cloudX=toggle.X+23, cloudY=toggle.Y+18;
        DWORD ink = a.radar ? 0xff80e6d7 : ivory;
        circle(cloudX-7,cloudY+1,4.8f,ink);
        circle(cloudX,cloudY-2,7.f,ink);
        circle(cloudX+7,cloudY+1,5.f,ink);
        line(cloudX-7,cloudY+3.5f,cloudX+7,cloudY+3.5f,ink,5.f);
        label("Weather",toggle.X+42,cloudY,14,ink,L"Segoe UI Semibold");
    }
    void map(const UiState& a, cartography::RegionImage& globe, cartography::RegionImage& detail,
             Planet planet, const Blocks& blocks, const std::vector<TravelBadge>& marks, int hot,
             bool moving=false, bool viewportOnly=false) {
        auto r = rect(MapView, a);
        if (viewportOnly) g.Clear(Color(0xff244157));
        else {
            mapPanel(a);
            box(r, 5, 0xff244157);
        }
        if (!globe.pixels.empty() || !detail.pixels.empty()) {
            auto saved = g.Save();
            g.SetClip(r);
            // GDI+ bilinear scaling is particularly slow on a transformed
            // surface. A drag uses the fast sampler and refines on release.
            g.SetInterpolationMode(moving ? InterpolationModeNearestNeighbor : InterpolationModeBilinear);
            if (moving) g.SetPixelOffsetMode(PixelOffsetModeHalf);
            using namespace cartography;
            float w = float(r.Width * a.mapZoom), h = float(r.Height * a.mapZoom);
            float cx = W * .5f, cy = r.Y + r.Height * .5f;
            // A low resolution globe stays available during dragging. Overlay
            // the denser local survey as soon as it is ready.
            auto layer = [&](RegionImage& tile) {
                if (tile.pixels.empty() || tile.zoom > a.mapZoom * 1.1)
                    return;
                Bitmap pixels(width, height, width * 4, PixelFormat32bppARGB, (BYTE*)tile.pixels.data());
                // Bilinear samples at a wrapped longitude must read the
                // opposite edge of the atlas, never transparent black.
                ImageAttributes edges;
                edges.SetWrapMode(tile.zoom==1. ? WrapModeTileFlipY : WrapModeTileFlipXY);
                float tw = w / float(tile.zoom), th = h / float(tile.zoom);
                for (int i = -1; i <= 1; ++i) {
                    float left = cx + w * (i + float(tile.x - a.mapX)) - tw * .5f;
                    float top = cy + h * float(tile.y - a.mapY) - th * .5f;
                    if (left >= r.GetRight() || left + tw < r.X || top >= r.GetBottom() || top + th < r.Y)
                        continue;
                    auto clip = r;
                    clip.Intersect(RectF(left, top, tw, th));
                    // Keep the destination rectangle compact even when zooming
                    // into a large world.
                    g.DrawImage(&pixels, clip, (clip.X - left) * width / tw, (clip.Y - top) * height / th,
                                clip.Width * width / tw, clip.Height * height / th, UnitPixel, &edges);
                }
            };
            if (detail.pixels.empty() || !detail.covers(a.mapX,a.mapY,a.mapZoom*.77)) layer(globe);
            layer(detail);
            // Sample the same solar direction as the sky, in map coordinates.
            // Evaluate longitude once per column, latitude once per row.
            Vec sun = sunlight(a.solarMinute/60.);
            constexpr int nx=404, ny=202;
            std::array<double,nx> longitude;
            std::vector<uint32_t> twilight(nx*ny);
            for (int ix=0; ix<nx; ++ix) {
                double lon=(a.mapX-.5+((ix+.5)/nx-.5)/a.mapZoom)*24*solarRad;
                longitude[ix]=cos(lon)*sun.x+sin(lon)*sun.z;
            }
            for (int iy=0; iy<ny; ++iy) {
                double theta=(a.mapY+((iy+.5)/ny-.5)/a.mapZoom)*12*solarRad;
                double up=cos(theta)*sun.y, lateral=sin(theta);
                for (int ix=0; ix<nx; ++ix) {
                    double elevation=up+lateral*longitude[ix];
                    DWORD alpha = DWORD(151*(1-smooth(-.26,.025,elevation)));
                    twilight[iy*nx+ix]=elevation<0 ? (alpha<<24)|0x0c173c :
                        (DWORD(55*(1-smooth(0,.14,elevation)))<<24)|0xffbe78;
                }
            }
            Bitmap shade(nx,ny,4*nx,PixelFormat32bppARGB,reinterpret_cast<BYTE*>(twilight.data()));
            g.DrawImage(&shade,r);
            if (a.radar && !a.mapAirless && (a.climate!=1 || !a.radarFronts.empty())) {
                // Light, low-resolution forecast layer. Sample the same field
                // as the client sky without rebuilding the shaded terrain.
                planet.weather=a.climate;
                const int cols=moving ? 144 : 360, rows=cols/2;
                std::vector<uint32_t> pixels(cols*rows);
                std::array<Vec,360> axis;
                for (int ix=0;ix<cols;++ix) {
                    double lon=(a.mapX-.5+((ix+.5)/cols-.5)/a.mapZoom)*24*solarRad;
                    axis[ix]={cos(lon),0,sin(lon)};
                }
                for (int iy=0;iy<rows;++iy) {
                    double theta=(a.mapY+((iy+.5)/rows-.5)/a.mapZoom)*12*solarRad;
                    const double radial=sin(theta),up=cos(theta);
                    for (int ix=0;ix<cols;++ix) {
                        Vec n=axis[ix]*radial+Vec{0,up,0};
                        pixels[iy*cols+ix]=radar::at(planet,a.radarFronts,n,a.weatherSecond).pixel();
                    }
                }
                if (moving) pixels=radar::preview(pixels,cols,rows);
                const int scale=moving ? 3 : 1;
                Bitmap layerImage(scale*cols,scale*rows,4*scale*cols,
                                  moving ? PixelFormat32bppPARGB : PixelFormat32bppARGB,
                                  reinterpret_cast<BYTE*>(pixels.data()));
                g.DrawImage(&layerImage,r);
            }
            // A greyscale occupancy overlay. Count pieces per 24 m region,
            // then rasterize their projected footprints at the current zoom.
            // This runs only on a map repaint. A single loose prop stays hidden.
            using Cell = std::array<int,3>;
            auto cell = [](Vec p) { return Cell{int(floor(p.x/24)),int(floor(p.y/24)),int(floor(p.z/24))}; };
            std::map<Cell,unsigned> density;
            if (!a.remoteMap) for (const auto& b : blocks) if (!b.prop()) ++density[cell(b.center)];
            SolidBrush built(Color(232,141,143,146));
            auto mode=g.GetSmoothingMode();
            g.SetSmoothingMode(SmoothingModeNone);
            // The survey gives distant towns a silhouette without loading their
            // objects. Leave the immediate area to the precise polygons below.
            if (!a.remoteMap && !a.settlements.empty()) {
                const double vertical=cos(a.playerY*12*solarRad), horizontal=sin(a.playerY*12*solarRad);
                const double nearby=cos(600./planet.radius);
                const float side=std::clamp(roundf(w*s/16384.f),1.f,4.f);
                std::vector<RectF> dots;
                for (const auto& [ix,iy] : a.settlements) {
                    const double u=(ix+.5)/16384., v=(iy+.5)/8192.;
                    const float x=cx+w*float(std::remainder(u-a.mapX,1.)), y=cy+h*float(v-a.mapY);
                    if (!r.Contains(x,y)) continue;
                    const double theta=v*12*solarRad;
                    if (vertical*cos(theta)+horizontal*sin(theta)*cos((u-a.playerX)*24*solarRad)>=nearby)
                        continue;
                    dots.emplace_back(roundf(x*s-side*.5f)/s,roundf(y*s-side*.5f)/s,side/s,side/s);
                }
                SolidBrush farBuildings(Color(186,141,143,146));
                if (!dots.empty()) g.FillRectangles(&farBuildings,dots.data(),int(dots.size()));
            }
            if (!a.remoteMap) for (const auto& b : blocks) {
                if (b.prop()) continue;
                Vec n=unit(b.center), east=unit(Vec{-n.z,0,n.x}), north=cross(east,n);
                double dx=w/(2.*3.141592653589793*planet.radius*std::max(.001,hypot(n.x,n.z)));
                double dy=h/(3.141592653589793*planet.radius);
                double rx=b.support(east), ry=b.support(north);
                if (rx*ry<16 && density[cell(b.center)]<6) continue;
                float x=cx+w*float(std::remainder(.5+atan2(n.z,n.x)/(24*solarRad)-a.mapX,1.));
                float y=cy+h*float(acos(std::clamp(n.y,-1.,1.))/(12*solarRad)-a.mapY);
                if (x<r.X-rx*dx-1 || x>r.GetRight()+rx*dx+1 ||
                    y<r.Y-ry*dy-1 || y>r.GetBottom()+ry*dy+1) continue;
                if (rx*dx<.75 && ry*dy<.75) {
                    g.FillRectangle(&built,floorf(x),floorf(y),1.f,1.f);
                } else {
                    Vec size=b.halfExtents();
                    Vec ax[]={b.axes.x*size.x,b.axes.y*size.y,b.axes.z*size.z};
                    // Three upward faces form the silhouette of a tilted box.
                    for (int i=0;i<3;++i) {
                        Vec off=ax[i]*(dot(ax[i],n)<0?-1.:1.);
                        PointF corners[4];
                        for(int j=0;j<4;++j) {
                            Vec v=off+ax[(i+1)%3]*(j==1||j==2?1.:-1.)+ax[(i+2)%3]*(j>1?1.:-1.);
                            corners[j]={roundf(x+float(dot(v,east)*dx)),roundf(y-float(dot(v,north)*dy))};
                        }
                        g.FillPolygon(&built,corners,4);
                    }
                }
            }
            g.SetSmoothingMode(mode);
            for (int sign : {-1,1}) {
                double lon=atan2(sign*sun.z,sign*sun.x)/(24*solarRad);
                float sx=cx+w*float(std::remainder(.5+lon-a.mapX,1.));
                float sy=cy+h*float(acos(sign*sun.y)/(12*solarRad)-a.mapY);
                circle(sx,sy,13,sign>0 ? 0x65ffda83 : 0x88415172);
                circle(sx,sy,7,sign>0 ? 0xffffedaa : 0xffd9e9ff);
                if (sign<0) circle(sx+3,sy-2,6,0xff344260);
            }
            // At globe scale a local storm can be smaller than the player
            // dot. Mark its centre without enlarging the affected area.
            if (a.radar && !a.mapAirless && w*forecastRadius(planet)/(24*solarRad*planet.radius)<22) {
                for (const auto& f : a.radarFronts) {
                    if (!f.kind || frontStrength(f,a.weatherSecond)<=.03) continue;
                    const Vec n=frontCenter(planet,f,a.weatherSecond);
                    const auto reading=radar::at(planet,a.radarFronts,n,a.weatherSecond);
                    if (reading.opacity<10 && f.kind!=1) continue;
                    const float x=cx+w*float(std::remainder(.5+atan2(n.z,n.x)/(24*solarRad)-a.mapX,1.));
                    const float y=cy+h*float(acos(std::clamp(n.y,-1.,1.))/(12*solarRad)-a.mapY);
                    Pen outline(Color(0xc4191b1e),5.f), tint(Color(reading.band.color),2.5f);
                    g.DrawEllipse(&outline,x-15,y-15,30.f,30.f);
                    g.DrawEllipse(&tint,x-15,y-15,30.f,30.f);
                }
            }
            g.Restore(saved);
        } else
            label("Drawing map...", W * .5f, H * .5f, 17, ivory, L"Segoe UI Semibold", true);
        const auto pins=g.Save();
        g.SetClip(r);
        constexpr DWORD mint=0xff8ae7db, gold=0xffffe5ac, sky=0xff92caff;
        auto markerColor=[&](int id) { return id<=-3 ? sky : id==-1 ? gold : mint; };
        for (const auto& m : marks) {
            const auto p=m.foot;
            const auto b=m.label;
            const float x=std::clamp(p.X,b.X+10,b.GetRight()-10), y=b.Y+12;
            line(p.X,p.Y,x,y,0xcb151c22,3);
            line(p.X,p.Y,x,y,m.id==hot ? ivory : 0xaee5edf1,1);
            circle(p.X,p.Y,m.id==hot ? 6.f : 4.5f,dark);
            circle(p.X,p.Y,m.id==hot ? 4.5f : 3.f,markerColor(m.id));
        }
        if (a.mapShowSelf) {
            const float px=r.X+r.Width*float(.5+a.mapZoom*std::remainder(a.playerX-a.mapX,1.));
            const float py=r.Y+r.Height*float(.5+a.mapZoom*(a.playerY-a.mapY));
            circle(px,py,13,0x70ffffff);
            circle(px,py,8,0xff272534);
            circle(px,py,5.5f,accent);
        }
        Font face(L"Segoe UI Semibold",13,FontStyleRegular,UnitPixel);
        StringFormat fmt(StringFormat::GenericTypographic());
        fmt.SetFormatFlags(StringFormatFlagsNoWrap);
        fmt.SetLineAlignment(StringAlignmentCenter);
        fmt.SetTrimming(StringTrimmingEllipsisCharacter);
        SolidBrush text{Color(ivory)};
        for (const auto& m : marks) {
            const auto b=m.label;
            const bool active=hot==m.id;
            const DWORD markerInk=markerColor(m.id);
            box({b.X-1,b.Y+1,b.Width+2,b.Height+2},7,0x58000000);
            box(b,6,active ? 0xff34505a : 0xf219232b,active ? markerInk : 0x371e2629,active ? 1.6f : 1.f);
            if (m.id<=-3) mapPerson(b.X+14,b.Y+12,markerInk);
            else if (m.id==-1) homeIcon(b.X+14,b.Y+12);
            else mapPin(b.X+14,b.Y+12,markerInk);
            std::wstring wide(m.name.begin(),m.name.end());
            g.DrawString(wide.c_str(),int(wide.size()),&face,
                         RectF(b.X+26,b.Y,b.Width-31,b.Height),&fmt,&text);
        }
        g.Restore(pins);
        if (viewportOnly) return;
        if (a.targetMap && a.canTeleport) {
            auto b = rect(Teleport, a);
            circle(a.mapDownX / s, a.mapDownY / s, 6, dark);
            circle(a.mapDownX / s, a.mapDownY / s, 4, 0xff60e0d1);
            box(b, 6, a.hover == Teleport ? ivory : 0xff60e0d1, 0x9c151621);
            label("Teleport", b.X + 55, b.Y + 17, 14, dark, L"Segoe UI Semibold", true);
        }
        mapSelector(a,planet);
        float x = r.X + 17, y = r.GetBottom() + 30;
        for (const auto& m : marks) if (m.id==hot) {
            if (hot<=-3) mapPerson(x,y,sky);
            else if (hot==-1) homeIcon(x,y);
            else mapPin(x,y,mint);
            label("Teleport to "+std::string(m.name),x+15,y,14,ivory,L"Segoe UI Semibold",false,650);
            return;
        }
        if(a.mapAirless) {
            circle(x,y,5,0xff696f80);
            label("Basalt",x+12,y,13);
            circle(x+88,y,5,0xffbcb8ac);
            label("Highlands",x+100,y,13);
            circle(x+198,y,5,0xffeeeada);
            label("Impact rims",x+210,y,13);
        } else if (a.radar) {
            using namespace cartography::radar;
            auto legend=[&](Band band,float step) {
                circle(x,y,4.5f,band.color);
                if (band.color==clear.color) circle(x,y,2.5f,dark);
                label(band.name,x+11,y,13);
                x+=step;
            };
            legend(clear,67); legend(clouds,70); legend(light,80); legend(rain,61);
            legend(storm,69); legend(fog,56); legend(dust,60);
        } else for (auto row : {std::pair<DWORD, const char*>{0xff478a9c, "Ocean"},
                         {0xffe2bb85, "Desert"},
                         {0xffa1b16b, "Grassland"},
                         {0xff438267, "Forest"},
                         {0xffd0dbd8, "Highlands"}}) {
            circle(x, y, 4.5f, row.first);
            label(row.second, x + 11, y, 13);
            x += row.second[0] == 'G' ? 105 : 89;
        }
        if (!a.remoteMap || a.mapHasSpawn) {
            homeIcon(r.X+478,y);
            label(a.sharedSpawn ? "Spawn" : "Entry",r.X+491,y,13);
        }
        if (!a.travelPins.empty()) {
            mapPin(r.X+552,y,mint);
            label("Pin",r.X+565,y,13);
        }
        if (!a.mapPlayers.empty()) {
            mapPerson(r.X+606,y,sky);
            label(std::to_string(a.mapPlayers.size())+(a.mapPlayers.size()==1 ? " player" : " players"),r.X+619,y,13);
        }
    }
    float chatTop=0;
    void chat(const UiState& a) {
        if (!a.chatting && (!a.chatVisible || a.chat.empty())) return;
        constexpr float width=440, inset=10;
        const float bottom=W<1470?H-66:H-23;
        float top=bottom-6;
        Font body(L"Segoe UI",13.f,FontStyleRegular,UnitPixel);
        StringFormat fmt(StringFormat::GenericDefault());
        struct Line { std::wstring text; float y; DWORD color; };
        std::vector<Line> lines;
        auto row=[&](std::wstring text,DWORD tint) {
            RectF bounds,area(0,0,width-2*inset,300);
            g.MeasureString(text.c_str(),int(text.size()),&body,area,&fmt,&bounds);
            float height=std::ceil(bounds.Height)+2;
            if (!lines.empty() && bottom-top+height>(a.chatting?310:128)) return false;
            top-=height;
            lines.push_back({std::move(text),top,tint});
            return true;
        };
        if (a.chatting) {
            bool admin=_wcsicmp(a.chatInput.c_str(),L"/admin")==0 ||
                       _wcsnicmp(a.chatInput.c_str(),L"/admin ",7)==0 ||
                       _wcsicmp(a.chatInput.c_str(),L"/setspawn")==0 ||
                       _wcsicmp(a.chatInput.c_str(),L"/set tp")==0 ||
                       _wcsnicmp(a.chatInput.c_str(),L"/set tp ",8)==0;
            row(L">  "+a.chatInput+L"|",admin?0xffff7545:ivory);
            top-=4;
        }
        int count=0;
        for (auto i=a.chat.rbegin()+std::min(int(a.chat.size()),a.chatScroll);
             i!=a.chat.rend() && count<(a.chatting?12:4);++i,++count) {
            if (!row(i->sender.empty()?i->body:L"<"+i->sender+L">  "+i->body,
                     i->adminCommand?0xffff7545:i->sender.empty()?0xff9ee3ef:ivory)) break;
        }
        chatTop=top-5;
        box({22,chatTop,width,bottom-chatTop},3,a.chatting?0xc3101317:0x9f101317);
        if (a.chatScroll) box({22,chatTop,2,bottom-chatTop},1,0xff9ee3ef);
        for (const auto& line : lines) {
            SolidBrush ink{Color(line.color)};
            RectF area(22+inset,line.y,width-2*inset,300);
            g.DrawString(line.text.c_str(),int(line.text.size()),&body,area,&fmt,&ink);
        }
    }
    void play(const UiState& a) {
        if (!a.menu()) chat(a);
        float x = W * .5f, y = H * .5f;
        if (a.firstPerson && !a.vrActive && !a.inVehicle && !a.menu() && !a.chatting) {
            circle(x, y, 3.05f, 0x7b231920);
            circle(x, y, 1.95f, ivory);
            if (a.crosshairAction!=CursorGlyph::Count && !a.help) {
                auto state=g.Save();
                g.TranslateTransform(x+4.f,y-17.f);
                paintCursor(g,a.crosshairAction,.83f,false);
                g.Restore(state);
            }
        }
    }
    void welcome(const UiState& a) {
        const auto panel=welcomePanel(a);
        const float left=panel.X+28, top=panel.Y, keys=panel.X+482, vr=keys+32;
        const auto bold=L"Segoe UI Semibold";
        box(panel,14,0xcc000000,0x54ffffff);
        label("Basic controls",left,top+36,24,ivory,bold);
        if (a.space.active) {
            label("Keyboard",keys-68,top+37,14,muted,bold);
            label("VR controller",vr,top+37,14,muted,bold);
        }
        line(left,top+66,panel.GetRight()-28,top+66,0x44ffffff,1);
        auto bound=[&](int logical) {
            const int key=a.physical(logical);
            return key==VK_TAB ? std::string("TAB") : keyName(key);
        };
        // Keep the movement cluster aligned with the other keys, including
        // custom bindings such as Shift, Ctrl and Space.
        float y=top+94;
        auto row=[&](const char* action,std::initializer_list<std::string> buttons,const char* controller) {
            label(action,left,y,17,ivory,bold);
            float right=keys;
            for (auto it=buttons.end();it!=buttons.begin();) {
                const auto& text=*--it;
                const float width=std::max(33.f,20.f+10.f*text.size());
                box({right-width,y-15,width,30},6,0x24ffffff,0x73ffffff);
                label(text,right-width*.5f,y,15,ivory,bold,true);
                right-=width+5;
            }
            if (a.space.active) label(controller,vr,y,16,0xffa6e7f0,bold);
            y+=47;
        };
        const bool leftHanded=a.draftControls.leftHanded;
        row("Movement",{bound('W'),bound('A'),bound('S'),bound('D')},leftHanded ? "Right stick" : "Left stick");
        row("Inventory",{bound('E')},leftHanded ? "A" : "X");
        row("Chat",{"ENTER"},leftHanded ? "Right grip + B" : "Left grip + Y");
        row("Map",{bound('M')},leftHanded ? "Press right stick" : "Press left stick");
        row("Settings",{"ESC"},leftHanded ? "Y then Settings" : "B then Settings");
        row("Switch between Play & Build modes",{bound(VK_TAB)},leftHanded ? "B" : "Y");
        const auto next=rect(WelcomeContinue,a);
        box(next,8,a.hover==WelcomeContinue ? 0xffffdcad : accent);
        label("CONTINUE",next.X+next.Width*.5f,next.Y+25,17,dark,bold,true);
    }
    void help(const UiState& a) {
        const auto panel = helpPanel(a);
        surface(panel);
        const float x = panel.X + 20;
        label("Controls", x, panel.Y + 26, 17, ivory, L"Segoe UI Semibold");
        float y = panel.Y + 57;
        auto hint = [&](const std::string& key, const char* text) {
            label(key, x, y, 14, accent, L"Segoe UI Semibold");
            label(text, x + 109, y, 14, muted);
            y += 20;
        };
        auto bound = [&](int key, const char* text) { hint(keyName(a.physical(key)), text); };
        auto separate = [&] {
            line(x, y - 5, panel.X + 317, y - 5, 0x25ffffff, 1);
            y += 10;
        };
        if (a.inVehicle) {
            auto pair = [&](int first,int second) {
                return keyName(a.physical(first))+" / "+keyName(a.physical(second));
            };
            if (!a.passenger) {
                hint(pair('W','S'),a.drivingCar ? "Drive / reverse" : "Paddle / reverse");
                hint(pair('A','D'),"Steer");
            }
            if (a.drivingCar) {
                bound('S',"Brake, press again to reverse");
                hint("1","Toggle headlights");
                hint("2","Horn");
                hint("3","Right vehicle");
            }
            hint(std::to_string(a.vehicleActions()),"Exit vehicle");
            bound('M',"Map");
            hint("Left / right drag","Look around");
            hint("Wheel", "Distance / first person");
        } else {
            buildingGuide(a.bindings, panel, false, a.canClearScenery);
            bound('W', "Forward");
            bound('S', "Back");
            bound('A', "Left");
            bound('D', "Right");
            bound(VK_SPACE, "Jump / rise");
            bound(VK_SHIFT, "Sprint / slew boost / fly down");
            bound(VK_CONTROL, "Dive / descend in slew");
            separate();
            bound('E', "Backpack");
            bound('P', "Player gear");
            bound('F', "Use equipped accessory");
            bound('M', "Map");
            bound('V', "Mute / unmute microphone");
            bound('Y', "Slew / return   (Q / E to roll)");
            hint("1 - 0", "Actions in Play");
            hint("Left click", "Use a door, seat or object");
            hint("Left / right drag", "Orbit / turn");
            hint("Middle mouse", "Tap to run, hold and steer");
            hint("Wheel", "Distance / first person");
            separate();
            hint("Esc", "Close panel / open menu");
            hint("F11", "Toggle fullscreen");
        }
        const bool desktopPlay=a.page==Page::Play && !a.vrActive;
        hint("Enter", desktopPlay ? "World chat     /zoom 1-16" : "World chat");
        hint("F1 / F2", desktopPlay ? "Help / Photo (Shift hides UI)" : "Help / Photo");
    }
};
void upload(Bitmap& bitmap, int w, int h, const Rect* region=nullptr) {
    Rect rect(0, 0, w, h);
    BitmapData bits{};
    if (bitmap.LockBits(&rect, ImageLockModeRead, PixelFormat32bppPARGB, &bits) != Ok)
        throw std::runtime_error("Could not render the overlay");
    if (region)
        glTexSubImage2D(GL_TEXTURE_2D,0,region->X,region->Y,w,h,0x80E1,GL_UNSIGNED_BYTE,bits.Scan0);
    else
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, 0x80E1, GL_UNSIGNED_BYTE, bits.Scan0);
    bitmap.UnlockBits(&bits);
}
} // namespace
// A pane is anchored once per opening. Its GDI layout may change with
// resolution or tab without moving the anchor in planet coordinates.
void layoutVR(UiState& a,int w,int h,Vec eye,Frame axes,Vec up) {
    auto& space=a.space;
    space.active=true;
    Layout m(w,h,a.environment(),Layout::enlarged(a));
    const Vec look=axes.z*-1.;
    const Vec side=cross(look,up).length2()>.0001 ? unit(cross(look,up)) : axes.x;
    const Vec vertical=unit(cross(side,look));
    auto show=[&](Pane id,bool visible,RectF r,double dx=0.,double dy=0.,
                  double size=.00165,int title=0,double distance=1.55) {
        auto& p=space[id];
        if (!visible) { p.open=false; return; }
        p.rail=int(round(WorldPanel::railHeight*m.s));
        p.title=title*m.s;
        p.x=int(floor(r.X*m.s))-2;
        p.y=int(floor(r.Y*m.s))-2-p.rail;
        p.w=int(ceil(r.Width*m.s))+5;
        p.h=int(ceil(r.Height*m.s))+5+p.rail;
        p.pixel=size/m.s;
        if (!p.open) {
            p.open=true;
            p.axes={side,vertical,look*-1.};
            dy+=.5*p.rail*p.pixel;
            if (id==Pane::Map || id==Pane::Settings || id==Pane::Bag || id==Pane::Gear ||
                id==Pane::Chat || id==Pane::Measurements || id==Pane::Palette)
                p.center=space.freeCenter(id,eye,p.axes,distance,dx,dy);
            else p.center=eye+look*distance+side*dx+vertical*dy;
        }
    };
    if (a.welcomeControls) {
        // A single world-anchored panel keeps the hotbar and chat from
        // intercepting the pointer until the player has acknowledged the guide.
        for (int i=1;i<paneCount;++i) if (Pane(i)!=Pane::Help) space[Pane(i)].open=false;
        show(Pane::Help,true,m.welcomePanel(a),0,0,.0018,66,1.45);
        if (space.drag!=Pane::Help) space.drag=Pane::None;
        return;
    }
    auto bar=m.rect(BarBody,a);
    bar.Width+=a.utilityWidth();
    if (a.toolsOpen && a.attached && !a.inVehicle) { bar.X-=49; bar.Width+=49; }
    show(Pane::Bar,a.workspace() && !space.hidden,bar,0.,-.48,.0021,6);
    show(Pane::Bag,a.catalog(),m.rect(PanelBody,a),.32,.04,.0016,52);
    show(Pane::Gear,a.gear(),m.rect(PlayerBody,a),-.45,.04,.0016,52);
    // The bag normally occupies the right-hand side. Leave its tiles and
    // the tool strip exposed, and never re-anchor either one on Settings.
    const double sx=a.catalog() ? (a.gear() ? 0. : -.55) : (a.gear() ? .40 : 0.);
    show(Pane::Settings,a.settingsOpen(),m.settingsPanel(a),sx,.04,.0017,70,1.34);
    show(Pane::Pause,a.page==Page::Paused,m.rect(MenuBody,a),sx,.06,.00195,55,1.34);
    show(Pane::World,a.environment(),m.rect(DockBody,a),0,0,.0018,50);
    show(Pane::Lobby,a.page==Page::Welcome || a.page==Page::Connecting,{0,0,m.W,m.H},0,0,2./m.W,42);
    show(Pane::Map,a.mapOpen(),{m.W*.5f-420,m.H*.5f-263,840,526},0,.14,.00155,56,1.56);
    show(Pane::Keyboard,a.vrTyping,{m.W*.5f-300,m.H*.5f-164,600,328},0,-.17,.00135,60,1.06);
    show(Pane::Help,a.help && a.scene(),m.helpPanel(a),0,0,.0017,42);
    float height=a.chatting ? 331.f : 142.f;
    show(Pane::Chat,a.page==Page::Play && (a.chatting || (a.chatVisible && !a.chat.empty())),
         {22,m.H-(m.W<1470 ? 66.f : 23.f)-height,440,height},-.75,.66,.0013);
    show(Pane::Measurements,a.page==Page::Edit && a.mode==EditTool::stretchMode,
         {m.W*.5f-176,21,352,42},0,.38,.0019,40);
    show(Pane::Palette,a.showPalette(),m.rect(PaletteBody,a),0,-.29,.0019,8);
    if (a.page!=Page::Edit) space[Pane::Handles].open=false;
    if (!space[space.drag].open) space.drag=Pane::None;
}
bool overDock(const UiState& a, int w, int h, int x, int y) {
    if (a.space.active) return a.space.target==Pane::Bag || a.space.target==Pane::Gear;
    Layout m(w,h,true,Layout::enlarged(a));
    return (a.catalog() && m.rect(PanelBody,a).Contains(x/m.s,y/m.s)) ||
           (a.gear() && m.rect(PlayerBody,a).Contains(x/m.s,y/m.s)) ||
           (a.menu() && m.rect(VariantBody,a).Contains(x/m.s,y/m.s));
}
void scrollList(UiState& a, int w, int h, int y) {
    Layout m(w,h,true,Layout::enlarged(a));
    auto r = m.rect(ScrollTrack, a);
    if (r.Height > 0)
        a.scroll = std::clamp(int((y / m.s - r.Y) * a.rows() / r.Height) - UiState::visibleRows / 2, 0, a.overflow());
}
void panMap(UiState& a, int w, int h, int dx, int dy) {
    Layout m(w,h,a.environment(),Layout::enlarged(a));
    auto r = m.rect(MapView, a);
    a.mapX -= dx / (m.s * r.Width * a.mapZoom);
    a.mapX -= floor(a.mapX);
    double margin = .5 / a.mapZoom;
    a.mapY = std::clamp(a.mapY - dy / (m.s * r.Height * a.mapZoom), margin, 1. - margin);
}
int travelPinAt(const UiState& a, int w, int h, int x, int y) {
    if (!a.mapOpen() || a.mapMenu || !a.canUsePins()) return -2;
    Layout m(w,h,a.environment(),Layout::enlarged(a));
    return badgeAt(a,m,travelLayout(a,m.rect(MapView,a)),x,y);
}
std::pair<int,int> travelLabelCenter(const UiState& a,int w,int h,int id) {
    Layout m(w,h,a.environment(),Layout::enlarged(a));
    for (const auto& mark : travelLayout(a,m.rect(MapView,a))) if (mark.id==id) {
        const auto& b=mark.label;
        return {int((b.X+b.Width*.5f)*m.s),int((b.Y+b.Height*.5f)*m.s)};
    }
    return {-1,-1};
}
void chooseMapSpot(UiState& a, int w, int h) {
    Layout m(w,h,a.environment(),Layout::enlarged(a));
    auto r = m.rect(MapView, a);
    double x = a.mapDownX / m.s, y = a.mapDownY / m.s;
    a.targetX = a.mapX + ((x - r.X) / r.Width - .5) / a.mapZoom;
    a.targetX -= floor(a.targetX);
    a.targetY = std::clamp(a.mapY + ((y - r.Y) / r.Height - .5) / a.mapZoom, 0., 1.);
    a.targetMap = true;
}
void stepWorldSize(WorldControls& d, int direction) {
    d.radius = sizeAt((std::round(sizePosition(d.radius)*sizeSteps)+direction)/sizeSteps);
}
void changeWorldSlider(UiState& a, int w, int h, int x) {
    Layout m(w,h,true);
    if (a.world.sizing) {
        auto track = m.rect(CircumferenceBar,a);
        a.world.radius = sizeAt((x / m.s - track.X - 5) / (track.Width - 10));
        return;
    }
    auto r = m.rect(TimeBar,a);
    a.world.minute = std::clamp(int(round((x / m.s - r.X) * 1439 / r.Width)),0,1439);
    a.world.changed = true;
}
void changeVegetation(UiState& a,int w,int h,int x) {
    Layout m(w,h,false,Layout::enlarged(a));
    const auto bar=m.rect(a.graphicsSlider,a);
    const float fraction=std::clamp((x/m.s-bar.X-10)/(bar.Width-20),0.f,1.f);
    a.setVegetation(a.graphicsSlider,int(round(fraction*100))*UiState::vegetationMax/100);
}
void Ui::prepareMap(const Planet& p) {
    if ((pendingMap.valid() || !atlas.pixels.empty()) && mapPlanet.seed == p.seed &&
        mapPlanet.bodyIndex == p.bodyIndex && mapPlanet.systemSeed == p.systemSeed &&
        mapPlanet.radius == p.radius && mapPlanet.ocean == p.ocean && mapPlanet.continents == p.continents &&
        mapPlanet.climate == p.climate && mapPlanet.basin == p.basin &&
        mapPlanet.regional == p.regional && mapPlanet.earlyRelief == p.earlyRelief &&
        mapPlanet.weathered == p.weathered && mapPlanet.groupedRanges() == p.groupedRanges() &&
        mapPlanet.basinRanges() == p.basinRanges() && mapPlanet.lunar==p.lunar &&
        mapPlanet.biomeMask==p.biomeMask &&
        mapPlanet.terrain == p.terrain)
        return;
    vrMapKey.clear();
    atlas = {};
    detail = {};
    cancelMap=cancelDetail=true;
    pendingMap = {};
    pendingDetail = {};
    cancelMap=cancelDetail=false;
    lastZoom=0;
    mapPlanet = p;
    pendingMap = std::async(std::launch::async, cartography::make, p, .5, .5, 1., &cancelMap);
}
int hitButton(int w, int h, int x, int y, const UiState& a) {
    if (a.welcomeControls) {
        if (a.space.active && a.space.target!=Pane::Help) return None;
        Layout m(w,h,false,Layout::enlarged(a));
        return m.rect(WelcomeContinue,a).Contains(x/m.s,y/m.s) ? WelcomeContinue : DockBody;
    }
    if (a.space.active) {
        switch (a.space.target) {
        case Pane::None: return None;
        case Pane::Chat: case Pane::Help: return DockBody;
        case Pane::Handles: {
            const double s=headsetScale(w,h);
            int handle=a.edit.hit(x/s,y/s,a.mode);
            return handle<0 ? None : Axis+handle;
        }
        default: break;
        }
    }
    if (a.vrTyping) {
        Layout m(w,h,false,Layout::enlarged(a));
        for (int id=VrKey;id<=VrDone;++id)
            if (m.keyboardKey(id,a.page==Page::Welcome && a.editing).Contains(x/m.s,y/m.s)) return id;
        return DockBody;
    }
    if (a.help && a.scene() && !a.space.active) {
        const float scale = float(uiScale(w, h));
        if (Layout::helpPanel(a).Contains(x / scale, y / scale)) return DockBody;
    }
    const bool dock = overDock(a,w,h,x,y);
    Layout m(w, h, dock || a.environment(),Layout::enlarged(a));
    auto hit = [&](int id) { return m.rect(id, a).Contains(x / m.s, y / m.s); };
    if (a.environment() && !a.mapTarget()) {
        for (int id=WorldTab;id<BodyTravel+7;++id)
            if (hit(id)) return id;
        for (int id = WorldBack; id <= DefaultCircumference; ++id)
            if (hit(id)) return id;
        return DockBody;
    }
    if (a.mapTarget()) {
        for (int id : {MapClose,MapSelector}) if (hit(id)) return id;
        if (a.mapMenu) {
            for (int i=0;i<mapBodyCount;++i) if (hit(MapBodyRow+i)) return MapBodyRow+i;
            return MapDismiss;
        }
        for (int id : {Teleport,Radar,MapView}) if (hit(id)) return id;
        return a.space.active ? DockBody : None;
    }
    if (a.space.active && a.space.target==Pane::Pause) {
        if (hit(MenuClose)) return MenuClose;
        for (int id=OpenSettings;id<=Quit;++id) if (hit(id)) return id;
        return MenuBody;
    }
    if (a.settingsOpen() && (!a.space.active || a.space.target==Pane::Settings)) {
        if (a.admin && a.inWorld && hit(OpenWorld)) return OpenWorld;
        if (hit(GeneralTab)) return GeneralTab;
        if (hit(GraphicsTab)) return GraphicsTab;
        if (a.graphicsPage)
            for (int id : {AntiAliasOff,AntiAliasStandard,AntiAliasHigh,GroundDensityBar,TreeVisibilityBar,Defaults})
                if (hit(id)) return id;
        if (hit(AudioTab)) return AudioTab;
        if (a.audioPage) {
            if (a.dropdown>=0) {
                for (int i=AudioUp;i<AudioRow+4;++i) if (hit(i)) return i;
            }
            if (hit(MicSelect)) return MicSelect;
            if (hit(SpeakerSelect)) return SpeakerSelect;
        }
        if (hit(VrTab)) return VrTab;
        if (a.vrPage)
            for (int i=VrHand;i<=VrReset;++i) if (hit(i)) return i;
        if (hit(KeyPanel))
            return KeyPanel;
        if (a.keyPage) {
            if (hit(KeyboardTab)) return KeyboardTab;
            if (hit(ControllerTab)) return ControllerTab;
            if (hit(Defaults))
                return Defaults;
            for (int i = 0; i < int(a.draftKeys.size()); ++i)
                if (hit(KeyButton + i))
                    return KeyButton + i;
        }
        for (int id : {Name,ToggleTags,ToggleVR,ApplySettings,CancelSettings})
            if (hit(id)) return id;
        return a.space.active ? DockBody : None;
    }
    if (dock && hit(VariantBody)) {
        const auto body = m.rect(VariantBody,a);
        for (int i=0; i<a.variantCount(); ++i)
            if (m.swatch(body,i).Contains(x/m.s,y/m.s)) return VariantSwatch+i;
        return VariantBody;
    }
    if (dock && a.variantCount()) {
        const auto tile=m.variantTile(a), body=m.rect(VariantBody,a);
        if (tile.Width && !tile.Contains(x/m.s,y/m.s) &&
            m.previewPane(tile,body).Contains(x/m.s,y/m.s))
            return VariantBody;
    }
    if (dock && a.gear() && (!a.space.active || a.space.target==Pane::Gear)) {
        if (hit(PlayerClose)) return PlayerClose;
        for (int id=TypeChoice;id<HairChoice+8;id++)
            if (hit(id)) return id;
        for (int id : {int(Accessory), int(Hand), Hand + 1})
            if (hit(id))
                return id;
        for (int i = 0; i < garmentCount; i++)
            if (hit(Garment + i))
                return Garment + i;
        if (hit(PlayerBody))
            return PlayerBody;
    }
    if (dock && a.catalog() && (!a.space.active || a.space.target==Pane::Bag)) {
        for (int i = InventoryTab; i <= ClothingTab; ++i)
            if (hit(i))
                return i;
        if (hit(ClosePanel))
            return ClosePanel;
        for (int i = 1; i <= lastItem; ++i)
            if (hit(Item + i))
                return Item + i;
        if (hit(ScrollTrack))
            return ScrollTrack;
        if (hit(PanelBody))
            return PanelBody;
        return DockBody;
    }
    if (a.workspace()) {
        if (a.voiceAvailable && hit(MicToggle)) return MicToggle;
        if (!a.inVehicle)
            for (int id : {MenuButton,BackpackButton,UtilityBody})
                if (hit(id)) return id;
        if ((!a.toolsOpen || a.inVehicle) && hit(BarBody)) {
            if (a.inVehicle && a.drag > 0) return BarBody;
            for (int i=0; i<a.barSlots(); ++i)
                if (hit(ActionSlot+i)) return ActionSlot+i;
            return BarBody;
        }
    }
    if (a.page == Page::Paused && hit(MenuClose)) return MenuClose;
    if (a.workspace() && a.toolsOpen && !a.inVehicle) {
        if (hit(AttachedItem)) return AttachedItem;
        if (!a.canBuild())
            return None;
        if (hit(BarBody)) {
            if (a.canSnap && hit(GridToggle)) return GridToggle;
            for (int i=0;i<a.buildSlots();++i)
                if (hit(UiState::buildButton(i))) return UiState::buildButton(i);
            return BarBody;
        }
        if (a.showPalette()) {
            for (int i = 0; i < a.colors(); i++)
                if (hit(Swatch + i))
                    return Swatch + i;
            if (hit(PaletteBody))
                return PaletteBody;
        }
        if (a.page == Page::Edit) {
            for (int i = 0; i < a.edit.sizeHandles(); ++i)
                if (hit(SizeField+i))
                    return SizeField+i;
            int handle = a.edit.hit(x / m.s, y / m.s, a.mode);
            if (handle >= 0)
                return Axis + handle;
        }
    }
    if (a.page == Page::Welcome || a.page == Page::Paused)
        for (int i = Address; i <= CancelSettings; ++i) {
            if (a.page == Page::Welcome && i > OpenSettings)
                continue;
            if (a.page == Page::Paused && (i < OpenSettings || i > Quit))
                continue;
            if (hit(i))
                return i;
        }
    return None;
}
Ui::Ui() {
    GdiplusStartupInput info;
    if (GdiplusStartup(&gdip, &info, nullptr) != Ok)
        throw std::runtime_error("GDI+ unavailable");
    brand = std::make_unique<Brand>();
    glGenTextures(1, &tagAtlas);
    glBindTexture(GL_TEXTURE_2D, tagAtlas);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
}
void Ui::loadIcon(int slot, const std::string& png) {
    auto& icon = brand->icons.at(slot);
    icon.reset();
    cached.clear();
    if (png.size()<24 || png.size()>16384 || png.compare(0,8,"\x89PNG\r\n\x1a\n") ||
        png.compare(12,4,"IHDR") || png.compare(16,3,"\0\0\0",3) || png.compare(20,3,"\0\0\0",3) ||
        png[19]!=png[23] || BYTE(png[19])>128 || !png[19]) return;
    Microsoft::WRL::ComPtr<IStream> stream;
    stream.Attach(SHCreateMemStream(reinterpret_cast<const BYTE*>(png.data()),UINT(png.size())));
    if (!stream) return;
    Bitmap source(stream.Get());
    UINT size = BYTE(png[19]);
    if (source.GetLastStatus()!=Ok || source.GetWidth()!=size || source.GetHeight()!=size) return;
    auto copy=std::make_unique<Bitmap>(size,size,PixelFormat32bppPARGB);
    Graphics g(copy.get());
    // Asset exporters may record print DPI. Always map the full raster 1:1.
    g.SetCompositingMode(CompositingModeSourceCopy);
    if (g.DrawImage(&source,Rect(0,0,INT(size),INT(size)),0,0,INT(size),INT(size),UnitPixel)==Ok)
        icon=std::move(copy);
}
Ui::~Ui() {
    glDeleteTextures(paneCount,panelTextures.data());
    glDeleteTextures(GLsizei(actionTextures.size()),actionTextures.data());
    for (auto& entry : bubbles) glDeleteTextures(1, &entry.second.texture);
    glDeleteTextures(1, &tagAtlas);
    glDeleteTextures(1, &texture);
    brand.reset();
    GdiplusShutdown(gdip);
}
CursorGlyph interactionGlyph(int slot, bool powered, bool passenger, bool isDoor) {
    CursorGlyph glyph;
    if (slot<0 || slot>=materialCount) return CursorGlyph::Count;
    if (isDoor) glyph=powered ? CursorGlyph::CloseDoor : CursorGlyph::OpenDoor;
    else if (automobile(slot)) glyph=passenger ? CursorGlyph::Seat : CursorGlyph::Wheel;
    else if (canoe(slot)) glyph=passenger ? CursorGlyph::Seat : CursorGlyph::Paddle;
    else if (seating(slot)) glyph=CursorGlyph::Seat;
    else if (display(slot) || eventRole(slot)) glyph=powered ? CursorGlyph::PowerOff : CursorGlyph::PowerOn;
    else return CursorGlyph::Count;
    return glyph;
}
HCURSOR Ui::actionCursor(CursorGlyph glyph) {
    if (glyph==CursorGlyph::Count) return nullptr;
    auto& cursor=brand->cursors[size_t(glyph)];
    if (!cursor) cursor=makeCursor(glyph);
    return cursor ? cursor : LoadCursor(nullptr,IDC_HAND);
}
// Use the same vector glyph as the desktop cursor, once per action.
// Keep the VR dot and its hold timer independent of the bitmap.
GLuint Ui::actionTexture(CursorGlyph glyph) {
    if (glyph==CursorGlyph::Count) return 0;
    auto& tex=actionTextures[size_t(glyph)];
    if (!tex) {
        constexpr int side=104;
        Bitmap bitmap(side,side,PixelFormat32bppPARGB);
        {
            Graphics g(&bitmap);
            g.Clear(Color(0,0,0,0));
            g.TranslateTransform(side*.5f-20.5f*4,side*.5f-20.5f*4);
            paintCursor(g,glyph,4.f,false);
        }
        glGenTextures(1,&tex);
        glBindTexture(GL_TEXTURE_2D,tex);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812F);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
        upload(bitmap,side,side);
    }
    return tex;
}
void Ui::draw(int w, int h, const UiState& a, const Blocks& blocks) {
    glBindTexture(GL_TEXTURE_2D, texture);
    std::ostringstream key;
    key << a.space.active;
    if (a.space.active) {
        for (const auto& p:a.space.panels) key << p.open;
        key << '|' << int(a.space.canGrab ? a.space.target : Pane::None) << '|' << int(a.space.drag) << '|';
    }
    key << w << ':' << h << ':' << int(a.page) << a.hover << a.editing << a.selectAll << a.canBuild()
        << a.tool << a.help << a.welcomeControls << a.attached << a.address << '|' << a.message;
    key << '|' << a.naming << a.player << '|' << a.material << '|' << a.backpackOpen << a.playerOpen
        << a.slewing << a.canLand << a.toolsOpen << int(a.space.active ? CursorGlyph::Count : a.crosshairAction) << a.firstPerson << a.inVehicle << a.drivingCar << a.passenger << a.headlights;
    key << '|' << a.hasTerrainTools() << a.canClearScenery << '|' << a.terrainTool << '|' << a.canSnap << a.gridSnap;
    for (auto v : a.shortcuts) key << '|' << v;
    key << '|' << a.draft << '|' << a.draftTags << a.inWorld << a.draftVR << '|' << a.vrIssue << '|';
    key << '|' << a.audioPage << a.voiceAvailable << a.micLive << a.dropdown << '|' << a.deviceScroll
        << '|' << a.selectedDevice[0] << '|' << a.selectedDevice[1] << a.audioIssue << '|';
    key << a.floatingSettings << a.vrPage << a.vrActive << a.vrTyping << a.vrCaps << a.vrSlot << '|' << a.draftControls.leftHanded
        << a.draftControls.turnDegrees << a.draftControls.smoothing << '|';
    for (auto& l : a.labels)
        key << '|' << l;
    if (a.page == Page::Edit) {
        key << '|' << a.edit.center.x << '|' << a.edit.center.y << '|' << a.edit.rotation << '|'
            << a.edit.tilt << '|' << a.edit.handle << a.edit.shiftDown << a.edit.valid << '|' << a.edit.preview.paint << '|'
            << a.edit.preview.finish << '|' << a.edit.source.id;
        for (const auto& r : a.edit.rings)
            key << '|' << r.major.x << '|' << r.major.y << '|' << r.minor.x << '|' << r.minor.y;
        if (a.mode == EditTool::stretchMode) {
            auto value = a.edit.preview.stretch;
            key << '|' << a.edit.preview.size << '|' << value.x << '|' << value.y << '|' << value.z
                << '|' << a.edit.dimension << '|' << a.edit.input;
            for (Vec axis : a.edit.stretchDirections)
                key << '|' << axis.x << '|' << axis.y;
        }
    }
    key << '|' << a.scroll << '|' << a.wood << a.admin << a.flying << a.canWood
        << a.canFurnish << a.edit.visible;
    key << '|' << a.category << '|' << a.outfit << '|' << a.flash << a.hasFlashlight;
    // Quantize the short lift so the cached HUD goes idle after five updates.
    const int card = a.variantCount() ? a.variantItem : 0;
    int frame = 0;
    if (card) {
        const auto now = GetTickCount64();
        if (card!=brand->cardItem || a.variantX!=brand->cardX || a.variantY!=brand->cardY) {
            brand->cardX=a.variantX;
            brand->cardY=a.variantY;
            brand->cardOpened=now;
        }
        frame = int(min<uint64_t>(5,(now-brand->cardOpened)/16));
    }
    brand->cardItem=card;
    key << '|' << a.wardrobe << '|' << a.look.code() << '|' << card << '|' << a.variantX << '|' << a.variantY << '|' << frame << '|';
    if (a.catalog()) {
        for (size_t i=0; i<a.finishes.size(); ++i)
            if (a.finishes[i]) key << i << '=' << a.finishes[i] << ',';
    }
    key << a.aa << a.draftAA << a.mode << a.hasModel << a.keyPage << a.controllerPage << '|' << a.picking;
    key << '|' << a.graphicsPage << '|' << a.graphicsSlider << '|' << a.draftGroundDensity << '|' << a.draftTreeVisibility;
    for (auto v : a.hands)
        key << '|' << v;
    for (auto v : a.draftKeys)
        key << '|' << v;
    for (auto v : a.bindings)
        key << '|' << v;
    if (a.dragging())
        key << '|' << a.drag << '|' << a.origin << '|' << a.mx << '|' << a.my;
    key << '|' << a.chatRevision << '|' << a.chatting << a.chatVisible << a.chatScroll;
    key << '|' << a.flying << a.canFly << a.canTeleport << a.hasBlocks;
    if (a.environment()) {
        auto& d = a.world;
        key << '|' << d.input << '|' << d.radius << '|' << d.currentRadius << '|' << d.status << '|' << d.minute << '|' << d.weather
            << d.typing << d.confirm << d.waiting << d.name << d.naming << d.bodyIndex << d.solar << d.currentAll << d.allBiomes << d.weatherMask;
    }
    std::vector<TravelBadge> marks;
    int hotPin=-2;
    const auto now=GetTickCount64();
    bool movingMap=false;
    std::string panelKey;
    Rect mapRegion{};
    size_t mapKeyStart=0;
    if (a.mapOpen()) {
        if (lastZoom && (a.mapZoom!=lastZoom || a.mapX!=lastMapX || a.mapY!=lastMapY))
            mapMotionUntil=now+110;
        lastZoom=a.mapZoom;
        lastMapX=a.mapX;
        lastMapY=a.mapY;
        movingMap=now<mapMotionUntil;
        Layout layout(w,h,a.environment(),Layout::enlarged(a));
        const auto view=layout.rect(MapView,a);
        marks=travelLayout(a,view);
        if (a.mapTarget() && !a.panning) hotPin=badgeAt(a,layout,marks,a.mx,a.my);
        if (a.space.active) {
            // Only the suffix affects the map texture. Editing, chat and hover
            // in other panes should not rasterize the map again.
            mapKeyStart=static_cast<size_t>(key.tellp());
            const auto& p=a.space[Pane::Map];
            const int hover=isMapButton(a.hover) ? a.hover : None;
            key << "|map:" << w << ':' << h << ':' << layout.s << ':' << p.x << ':' << p.y
                << ':' << p.w << ':' << p.h << ':' << p.rail << ':' << a.canTeleport << ':' << hover
                << ':' << (a.space.drag==Pane::Map) << (a.space.target==Pane::Map && a.space.canGrab);
        }
        key << '|' << hotPin << '|' << a.travelCapable;
        key << '|' << a.radar << '|' << a.localWeather.color << '|' << a.climate;
        key << '|' << a.worldName << '|' << a.mapTitle << a.mapAirless << a.remoteMap << a.mapShowSelf
            << '|' << a.mapBody << a.mapMenu << a.mapHasSpawn << a.sharedSpawn << a.travelPins.empty()
            << '|' << a.mapPlayers.size();
        for (const auto& name : a.mapBodies) key << '|' << name;
        for (const auto& m : marks) if (m.id==hotPin) key << '|' << m.name;
        if (!a.space.active && !a.mapMenu && !a.targetMap && !a.dragging() && !a.menu() && !atlas.pixels.empty()) {
            panelKey=key.str();
            const int x=int(roundf(view.X*layout.s)),y=int(roundf(view.Y*layout.s));
            mapRegion={x,y,int(roundf(view.GetRight()*layout.s))-x,int(roundf(view.GetBottom()*layout.s))-y};
        }
        key << '|' << movingMap << '|' << buildRevision << '|' << a.targetMap << '|' << a.mapDownX << '|' << a.mapDownY;
        for (const auto& m : marks) {
            key << '|' << m.id << ':' << m.foot.X << ':' << m.foot.Y << ':' << m.name;
        }
        if (pendingMap.valid() &&
            pendingMap.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
            atlas = pendingMap.get();
        // Keep the previous survey visible during a wheel burst. Only the
        // newest viewport needs to finish, even if input outruns the worker.
        double zoom = a.mapZoom * .77;
        if (pendingDetail.valid()) {
            if (!detailRequest.covers(a.mapX,a.mapY,zoom)) cancelDetail=true;
            // Keep a cancelled request in its slot until the wheel settles,
            // avoiding repeated thread launches for intermediate zoom levels.
            if ((!movingMap || !cancelDetail) &&
                pendingDetail.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
                auto next=pendingDetail.get();
                if (!cancelDetail && !next.pixels.empty()) detail=std::move(next);
            }
        }
        if (!a.panning && !pendingDetail.valid() && a.mapZoom > 1.75 &&
            (detail.pixels.empty() || !detail.covers(a.mapX,a.mapY,zoom))) {
            cancelDetail=false;
            detailRequest={a.mapX,a.mapY,zoom,{}};
            pendingDetail =
                std::async(std::launch::async, cartography::make, mapPlanet, a.mapX, a.mapY, zoom, &cancelDetail);
        }
        key << '|' << detail.pixels.size() << '|' << detail.x << '|' << detail.y << '|' << detail.zoom;
        if (a.radar && (!a.climate || !a.radarFronts.empty())) {
            key << '|' << int(a.weatherSecond);
            for (const auto& f : a.radarFronts)
                key << '|' << f.kind << ':' << f.center << ':' << f.started << ':' << (f.started<=a.weatherSecond);
        }
        key << '|' << a.solarMinute << '|' << atlas.pixels.size() << '|' << a.mapX << '|' << a.mapY << '|' << a.mapZoom << '|'
            << a.playerX << '|' << a.playerY << '|' << a.homeX << '|' << a.homeY << a.sharedSpawn;
    } else {
        lastZoom=0;
        mapMotionUntil=0;
    }
    auto nextKey=key.str();
    if (nextKey == cached && (!mapKeyStart || !vrMapKey.empty()))
        return;
    // Explicit invalidations (e.g. a new settlement survey) include the map.
    if (cached.empty() || !mapKeyStart) vrMapKey.clear();
    // A marker tick or map zoom can leave every other pane on the GPU.
    const bool mapOnly=!vrMapKey.empty() && cached.size()==mapKeyStart+vrMapKey.size() &&
        cached.compare(0,mapKeyStart,nextKey,0,mapKeyStart)==0;
    // During a drag or wheel burst keep the surrounding HUD on the GPU.
    // A changed panel, teleport prompt or window size forces a full draw.
    const bool viewportOnly=!a.space.active && movingMap && !cached.empty() && !panelKey.empty() && panelKey==mapPanelKey &&
        mapRegion.X>=0 && mapRegion.Y>=0 && mapRegion.GetRight()<=w && mapRegion.GetBottom()<=h;
    mapPanelKey=std::move(panelKey);
    cached = std::move(nextKey);
    if (viewportOnly) {
        Bitmap tile(mapRegion.Width,mapRegion.Height,PixelFormat32bppPARGB);
        {
            Graphics g(&tile);
            Paint paint(w,h,g);
            g.TranslateTransform(float(-mapRegion.X),float(-mapRegion.Y),MatrixOrderAppend);
            paint.map(a,atlas,detail,mapPlanet,blocks,marks,hotPin,true,true);
        }
        upload(tile,mapRegion.Width,mapRegion.Height,&mapRegion);
        return;
    }
    if (a.space.active) {
        for (int i=1;i<paneCount;++i) {
            const auto pane=Pane(i);
            const auto& p=a.space[pane];
            if (!p.open || (mapOnly && pane!=Pane::Map)) continue;
            if (pane==Pane::Map) {
                if (!mapKeyStart || (panelTextures[i] && cached.compare(mapKeyStart,std::string::npos,vrMapKey)==0))
                    continue;
                vrMapKey.assign(cached,mapKeyStart,std::string::npos);
            }
            Bitmap layer(p.w,p.h,PixelFormat32bppPARGB);
            {
                Graphics g(&layer);
                // Keep other desktop controls outside the transparent grip band.
                if (p.rail) g.SetClip(Rect(0,p.rail,p.w,p.h-p.rail));
                Paint paint(w,h,g,a.environment(),Layout::enlarged(a));
                paint.art=brand.get();
                g.TranslateTransform(float(-p.x),float(-p.y),MatrixOrderAppend);
                switch (pane) {
                case Pane::Bar:
                    if (a.toolsOpen && !a.inVehicle) paint.bar(a);
                    else paint.actionBar(a);
                    if (a.utilityWidth()) paint.utilities(a);
                    break;
                case Pane::Gear: case Pane::Bag:
                    if (pane==Pane::Bag) paint.inventory(a);
                    else paint.wear(a);
                    if (card) paint.variants(a,1.f);
                    break;
                case Pane::Settings: paint.settings(a); break;
                case Pane::Pause: paint.pause(a); break;
                case Pane::World: paint.worldPanel(a); break;
                case Pane::Lobby: paint.menu(a,*brand); break;
                case Pane::Map: paint.map(a,atlas,detail,mapPlanet,blocks,marks,hotPin,movingMap); break;
                case Pane::Keyboard: paint.keyboard(a); break;
                case Pane::Help:
                    if (a.welcomeControls) paint.welcome(a);
                    else paint.help(a);
                    break;
                case Pane::Chat: paint.chat(a); chatTop=paint.chatTop; break;
                case Pane::Handles: case Pane::Measurements: paint.editor(a); break;
                case Pane::Palette: paint.buildBar(a); break;
                default: break;
                }
                if (p.rail) {
                    g.ResetTransform();
                    g.ResetClip();
                    const float scale=float(p.railScale());
                    g.ScaleTransform(scale,scale);
                    const float x=.5f*p.w/scale, y=WorldPanel::gripY;
                    const float half=float(p.gripHalfWidth()), radius=WorldPanel::gripRadius;
                    const bool held=a.space.drag==pane;
                    const bool hot=held || (a.space.target==pane && a.space.canGrab);
                    paint.box({x-half,y-radius,half*2,radius*2},radius,
                              held ? 0xff237686 : hot ? 0xff315d69 : 0xf51c1e29,
                              hot ? 0xffa6e7f0 : 0x997d8699,1.35f);
                    const float span=std::min(31.f,half*.5f);
                    for (int line=-1;line<=1;++line)
                        paint.line(x-span,y+line*6,x+span,y+line*6,hot ? 0xffffffff : 0xffc0c8d5,2.5f);
                    if (hot && half>46) for (float side : {-1.f,1.f}) for (float dy : {-6.f,6.f})
                        paint.line(x+side*(half-17),y,x+side*(half-23),y+dy,0xffbbf2fa,2.5f);
                }
            }
            auto& tex=panelTextures[i];
            if (!tex) glGenTextures(1,&tex);
            glBindTexture(GL_TEXTURE_2D,tex);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812F);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
            upload(layer,p.w,p.h);
        }
        return;
    }
    Bitmap bitmap(w, h, PixelFormat32bppPARGB);
    {
        Graphics g(&bitmap);
        Paint paint(w, h, g,false,Layout::enlarged(a));
        paint.art = brand.get();
        if (a.welcomeControls) paint.welcome(a);
        else if (a.slewing && a.scene()) {
            const float cx=paint.W*.5f,cy=paint.H*.5f;
            paint.circle(cx,cy,3,0x98081019);
            paint.circle(cx,cy,1.5f,ivory);
            if(a.canLand) {
                const float x=cx+19,y=cy-18;
                paint.circle(x,y,15,0xdb101721);
                paint.poly({{x-6,y-1},{x+6,y-1},{x,y+9}},0xff70f4db);
                paint.circle(x,y-3,6.7f,0xff70f4db);
                paint.circle(x,y-3,3,0xff16232c);
                paint.line(x-6,y+10,x+6,y+10,ivory,1.4f);
            }
        } else if (a.page == Page::Play) {
            paint.play(a);
            chatTop = paint.chatTop;
        } else if (a.page == Page::Edit && !a.inVehicle)
            paint.editor(a);
        if (!a.welcomeControls && !a.slewing && a.inWorld && a.page!=Page::Connecting) {
            if (a.inVehicle) paint.actionBar(a);
            else if (a.buildMode()) paint.buildBar(a);
            else if (a.toolsOpen) paint.bar(a);
            else paint.actionBar(a);
            if (a.utilityWidth()) paint.utilities(a);
        }
        if (a.page == Page::Map) paint.map(a,atlas,detail,mapPlanet,blocks,marks,hotPin,movingMap);
        else if (a.page == Page::Settings) paint.settings(a);
        else if (a.page == Page::Paused) paint.pause(a);
        else if (a.page == Page::Welcome || a.page == Page::Connecting) paint.menu(a,*brand);
        if (a.menu() || a.environment()) {
            auto saved = g.Save();
            g.ResetTransform();
            Paint dock(w,h,g,true,Layout::enlarged(a));
            dock.art = brand.get();
            if (a.catalog()) dock.inventory(a);
            if (a.gear()) dock.wear(a);
            if (a.environment()) dock.worldPanel(a);
            if (card) {
                const float remaining = 1.f - frame*.2f;
                dock.variants(a,1.f-remaining*remaining);
            }
            g.Restore(saved);
        }
        paint.dragged(a);
        if (a.help && a.scene()) paint.help(a);
        if (a.vrTyping) paint.keyboard(a);
    }
    upload(bitmap, w, h);
}
// Keep speech separate from the name atlas. A new message from one
// player should only rasterize that player's words, even in a crowd.
void Ui::Bubble::render(const std::wstring& line) {
    if (text == line) return;
    Font font(L"Segoe UI", 14.f, FontStyleRegular, UnitPixel);
    StringFormat fmt(StringFormat::GenericDefault());
    fmt.SetAlignment(StringAlignmentCenter);
    fmt.SetLineAlignment(StringAlignmentCenter);
    // Use the same wrapping rectangle for measuring and drawing. This
    // also lets GDI+ break a long word without splitting a surrogate pair.
    constexpr float wrap = 252.f;
    RectF bounds;
    {
        Bitmap scratch(1, 1, PixelFormat32bppPARGB);
        Graphics g(&scratch);
        Paint measure(2720, 1710, g);
        g.MeasureString(line.c_str(), int(line.size()), &font,
                        RectF(0, 0, wrap, 600.f), &fmt, &bounds);
    }
    width = std::max(40, int(ceilf(bounds.Width)) + 24);
    height = int(ceilf(bounds.Height)) + 18;
    Bitmap bitmap(width*2, height*2, PixelFormat32bppPARGB);
    {
        Graphics g(&bitmap);
        g.Clear(Color(0, 0, 0, 0));
        Paint paint(2720, 1710, g);
        float x = width*.5f, bottom = float(height) - 7.f;
        paint.box({1, 1, float(width)-2, bottom-1}, 9, 0xd91c1c27, 0x68ffeed7, 1);
        paint.poly({{x-4, bottom}, {x+4, bottom}, {x, bottom+5}}, accent);
        SolidBrush ink{Color(ivory)};
        g.DrawString(line.c_str(), int(line.size()), &font,
                     RectF(x-wrap*.5f, 1.f, wrap, bottom-1), &fmt, &ink);
    }
    if (!texture) {
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    } else {
        glBindTexture(GL_TEXTURE_2D, texture);
    }
    upload(bitmap, width*2, height*2);
    text = line;
}
// Render each short name once. Moving the camera or walking only moves
// quads, without rasterizing text or replacing the full-screen UI texture.
void Ui::drawTags(int w, int h, const TrackedPose& camera, const StereoEye* eye, double lens, double cameraFar,
                  const std::vector<Visitor>& people, const Visitor* self,
                  const UiState& state, gl::Program& shader) {
    for (auto it = bubbles.begin(); it != bubbles.end();) {
        if (!state.speech.count(it->first)) {
            glDeleteTextures(1, &it->second.texture);
            it = bubbles.erase(it);
        } else ++it;
    }
    constexpr int row = 68, width = 512, iconWidth = 48;
    const int count = int(people.size()) + (self ? 1 : 0), rows = count + 1;
    if (!count || w < 240 || h < 120)
        return;
    auto personAt = [&](int i) -> const Visitor& { return i < int(people.size()) ? people[i] : *self; };
    glBindTexture(GL_TEXTURE_2D, tagAtlas);
    bool changed = int(tagNames.size()) != count;
    for (int i = 0; !changed && i < count; ++i)
        changed = tagNames[i] != personAt(i).name;
    if (changed && (state.showTags || !state.speaking.empty())) {
        tagNames.clear();
        tagWidths.clear();
        Bitmap bitmap(width, row * rows, PixelFormat32bppPARGB);
        {
            Graphics g(&bitmap);
            g.Clear(Color(0, 0, 0, 0));
            Paint paint(2720, 1710, g); // 2x supersampled lettering
            for (int i = 0; i < count; ++i) {
                const auto& name = personAt(i).name;
                tagNames.push_back(name);
                std::wstring text(name.begin(), name.end());
                Font font(L"Segoe UI Semibold", 15.f, FontStyleRegular, UnitPixel);
                RectF bounds;
                g.MeasureString(text.c_str(), int(text.size()), &font, PointF(0.f, 0.f),
                                StringFormat::GenericTypographic(), &bounds);
                float length = std::min(250.f, ceilf(bounds.Width) + 28.f);
                tagWidths.push_back(int(length * 2));
                float y = i * row * .5f;
                // Keep the old size and baseline, with just a soft shadow
                // under the glyphs for contrast against snow and sky.
                paint.label(name, length * .5f, y + 14.2f, 15, 0xcd131522, L"Segoe UI Semibold", true);
                paint.label(name, length * .5f, y + 13.1f, 15, ivory, L"Segoe UI Semibold", true);
            }
            // One shared speaker glyph in the final row. Voice activity never
            // invalidates the atlas, even when several players speak at once.
            const float y = count * row * .5f + 14.f;
            constexpr DWORD mint = 0xff84edbb;
            paint.circle(12, y, 11, 0xe119232b);
            paint.poly({{4.5f,y-2.6f},{7.5f,y-2.6f},{12,y-6},{12,y+6},
                        {7.5f,y+2.6f},{4.5f,y+2.6f}}, mint);
            Pen wave(Color(mint), 1.8f);
            wave.SetStartCap(LineCapRound);
            wave.SetEndCap(LineCapRound);
            for (float r : {5.6f, 9.2f})
                g.DrawArc(&wave, 10.f-r, y-r, 2*r, 2*r, -42.f, 84.f);
        }
        upload(bitmap, width, row * rows);
    }
    // Match the scene's asymmetric projection and optical origin for each eye.
    const Vec principal = eye ? eye->projection() : Vec{};
    const double cx = w * .5 * (1. - principal.x), cy = h * .5 * (1. - principal.y);
    const double fy = h / (eye ? eye->top - eye->bottom : 2. * viewScale * lens);
    const double fx = eye ? w / (eye->right - eye->left) : fy;
    // In a headset a 15-unit name spans about 1.7 degrees at center,
    // independent of the runtime's render resolution.
    const double scale = eye ? fy / 500. : Layout(w, h).s;
    struct Caption {
        int i;
        double x, y, z, scale;
        Vec head;
        const Bubble* bubble;
        double opacity;
        bool speaking;
    };
    std::vector<Caption> captions;
    for (int i = 0; i < count; ++i) {
        const auto& person = personAt(i);
        const auto voice = state.speaking.find(person.name);
        const bool speaking = voice != state.speaking.end() && voice->second > state.chatTime;
        // In the headset and over the local avatar, only a live voice adds
        // a name. Keep ordinary overhead chat bubbles on the desktop.
        const bool named = speaking || (!eye && &person != self);
        const int label = state.showTags && named ? i : -1;
        auto said = eye ? state.speech.end() : state.speech.find(person.name);
        if (label < 0 && !speaking && said == state.speech.end()) continue;
        const bool seated=person.bench && person.vehicleScale>0.;
        const double size=seated ? person.vehicleScale : 1.;
        Vec vertical=seated ? person.seatUp : unit(person.foot);
        // Occupants share one hull origin. Separate their anchors at the
        // cushions, keeping the visibility test above enclosed cabin roofs.
        Vec head=person.foot-camera.offset;
        if (seated) head=head+person.seat+vertical*((person.enclosed ? 1.20 : .965)*size);
        else head=head+vertical*1.65;
        const Vec local = camera.axes.local(head);
        const double z = -local.z;
        if (z <= .38)
            continue;
        double x = cx + fx * local.x / z;
        double y = cy + fy * local.y / z;
        if (x < 0 || x >= w || y < 0 || y >= h)
            continue;
        const double s = scale * (1. - .22 * smooth(10., 85., z));
        // Match the OpenGL depth transform in scene.vert.
        const double q = .055 / (z - .36), end = .055 / cameraFar;
        double depth = (gl::reversedZ() ? q - end : 1. - q) / (1. - end);
        Vec anchor{x / w, y / h, depth};
        const Vec top = camera.axes.local(head + vertical * (.275*size));
        const double topZ = std::max(.1, -top.z);
        if (eye) x = cx + fx * top.x / topZ;
        double bottom = cy + fy * top.y / topZ + 4. * s;
        Bubble* bubble = nullptr;
        double opacity = 0.;
        if (said != state.speech.end()) {
            bubble = &bubbles[person.name];
            bubble->render(said->second.text);
            opacity = smooth(0., .35, said->second.until - state.chatTime);
        }
        captions.push_back({label, x, bottom, z, s, anchor, bubble, opacity, speaking});
    }
    std::sort(captions.begin(), captions.end(), [eye](const auto& a, const auto& b) {
        return eye ? a.z > b.z : a.z < b.z;
    });
    shader.use();
    shader.set("atlas", 0);
    shader.set("depthTex", 1);
    std::vector<RectF> placed;
    for (const auto& tag : captions) {
        const int i = tag.i;
        const Bubble* bubble = tag.bubble;
        double nw = i < 0 ? 0. : tagWidths[i] * tag.scale * .5;
        double nh = i < 0 && !tag.speaking ? 0. : row * tag.scale * .5;
        // Keep the name centered and stationary as the speaker turns on/off.
        const double iw = tag.speaking ? iconWidth * tag.scale * .5 : 0.;
        const double iconOffset = tag.speaking && i >= 0 ? nw * .5 + 2. * tag.scale : 0.;
        double bw = bubble ? bubble->width * tag.scale : 0.;
        double bh = bubble ? bubble->height * tag.scale : 0.;
        double tw = std::max({nw,bw,2.*iconOffset+iw}), th = nh+bh;
        double x = tag.x - tw * .5, y = tag.y;
        // Screen-edge clamping and overlap avoidance would move a caption
        // differently in each eye. Let VR captions clip at the view boundary.
        if (!eye) {
            if (tw > w-4 || th > h-4) continue;
            x = std::clamp(x, 2., w - tw - 2.);
            y = std::min(y, h - th - 2.);
            bool fits = false;
            RectF r;
            for (int j = 0; j < 3 && y + th < h; ++j, y += th + 2.) {
                r = RectF(float(x), float(y), float(tw), float(th));
                if (std::none_of(placed.begin(), placed.end(),
                                 [&](const RectF& b) { return b.IntersectsWith(r); })) {
                    fits = true;
                    break;
                }
            }
            if (!fits) continue;
            placed.push_back(r);
        }
        double fade = 1. - smooth(127., 180., tag.z);
        shader.set("head", tag.head);
        auto draw = [&](GLuint tex, double bottom, double dw, double dh, double alpha, Vec uv, double dx = 0.) {
            glBindTexture(GL_TEXTURE_2D, tex);
            shader.set("origin", Vec{(x + (tw-dw)*.5+dx)/w, bottom/h, 0});
            shader.set("extent", Vec{dw/w, dh/h, fade*alpha});
            shader.set("region", uv);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        };
        if (i >= 0)
            draw(tagAtlas, y, nw, nh, 1., {double(tagWidths[i])/width, 1./rows, double(i)/rows});
        if (tag.speaking)
            draw(tagAtlas, y, iw, nh, 1., {double(iconWidth)/width, 1./rows, double(count)/rows}, iconOffset);
        if (bubble)
            draw(bubble->texture, y+nh, bw, bh, tag.opacity, {1.,1.,0.});
    }
}
void Ui::screenshot(int w, int h, const fs::path& path, HCURSOR cursor, int x, int y) {
    std::vector<unsigned char> bytes(size_t(w) * h * 4);
    glReadPixels(0, 0, w, h, 0x80E1, GL_UNSIGNED_BYTE, bytes.data());
    Bitmap bitmap(w, h, -w * 4, PixelFormat32bppRGB, bytes.data() + size_t(h - 1) * w * 4);
    // Windows composites the hardware pointer after OpenGL. Only include
    // it when the input probe explicitly requests a cursor capture.
    if (cursor) {
        Graphics g(&bitmap);
        HDC dc=g.GetHDC();
        const int side=std::clamp(GetSystemMetrics(SM_CXCURSOR),32,128);
        const int tip=MulDiv(side,1,32);
        DrawIconEx(dc,x-tip,y-tip,cursor,side,side,0,nullptr,DI_NORMAL);
        g.ReleaseHDC(dc);
    }
    const CLSID png = {0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
    if (bitmap.Save(path.c_str(), &png) != Ok)
        throw std::runtime_error("Could not write PNG");
}
} // namespace skybox
