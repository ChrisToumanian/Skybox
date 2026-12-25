#include "ui.hpp"
#include <objidl.h>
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
// The two original illustrations stay intact. Each contains a wordmark with a
// continuous white keyline. In the menu only, mask the area outside that line
// so the live planet remains visible behind the lettering.
struct Ui::Brand {
    static std::unique_ptr<Bitmap> wordmark(const wchar_t* name, Rect crop) {
        Bitmap source((home() / "assets" / name).c_str());
        if (source.GetLastStatus() != Ok || int(source.GetWidth()) < crop.GetRight() ||
            int(source.GetHeight()) < crop.GetBottom())
            return {};
        // Clone in source pixels. DrawImage's point overload rescales JPEGs
        // tagged with a different DPI before the menu transform is applied.
        std::unique_ptr<Bitmap> result(source.Clone(crop, PixelFormat32bppARGB));
        if (!result || result->GetLastStatus() != Ok)
            return {};
        BitmapData data{};
        Rect bounds(0, 0, crop.Width, crop.Height);
        if (result->LockBits(&bounds, ImageLockModeRead | ImageLockModeWrite, PixelFormat32bppARGB,
                             &data) != Ok)
            return {};
        // The white stars on the source illustration aren't part of the wordmark.
        // First walk from the outside up to the white edge, then retain only
        // the contiguous shape reached from the middle stroke of the S.
        auto flood = [&](POINT seed, BYTE alpha) {
            std::vector<POINT> pending{seed};
            while (!pending.empty()) {
                auto [x, y] = pending.back();
                pending.pop_back();
                if (x < 0 || y < 0 || x >= bounds.Width || y >= bounds.Height)
                    continue;
                auto p = static_cast<BYTE*>(data.Scan0) + y * data.Stride + 4 * x;
                if (p[3] != 255 || (alpha == 0 && p[2] > 162 && p[1] > 177 && p[0] > 170))
                    continue;
                p[3] = alpha;
                pending.push_back({x + 1, y});
                pending.push_back({x - 1, y});
                pending.push_back({x, y + 1});
                pending.push_back({x, y - 1});
            }
        };
        constexpr BYTE keep = 254;
        flood({0, 0}, 0);
        flood({bounds.Width / 10, bounds.Height * 2 / 5}, keep);
        for (int y = 0; y < bounds.Height; ++y) {
            auto row = static_cast<BYTE*>(data.Scan0) + y * data.Stride;
            for (int x = 0; x < bounds.Width; ++x)
                row[4 * x + 3] = row[4 * x + 3] == keep ? 255 : 0;
        }
        result->UnlockBits(&data);
        return result;
    }
    std::unique_ptr<Bitmap> title = wordmark(L"skybox.jpg", {243, 144, 515, 160});
    std::unique_ptr<Bitmap> compactLogo = wordmark(L"skybox-thumbnail.jpg", {13, 26, 197, 64});
};
namespace {
constexpr DWORD ivory = 0xfffff8e9, muted = 0xffebe0d6, accent = 0xffffc283, dark = 0xff221d28;
struct Layout {
    float s, W, H, L, Y;
    Layout(int w, int h) {
        s = float(uiScale(w, h));
        W = w / s;
        H = h / s;
        L = std::max(38.f, W * .078f);
        Y = H * .69f;
    }
    RectF rect(int id, const UiState& a) const {
        if (a.equipment) {
            float x = W - 392, y = H * .5f - 222;
            if (id == PlayerBody)
                return {x, y, 364, 409};
            if (id == ClosePlayer)
                return {x + 315, y + 17, 34, 34};
            if (id >= Garment && id < Garment + 6)
                return {x + 18 + 250 * ((id - Garment) / 3), y + 73 + 79 * ((id - Garment) % 3), 78, 73};
            if (id == Accessory || id == Hand || id == Hand + 1)
                return {x + 18 + 111 * (id == Accessory ? 2 : id - Hand), y + 316, 105, 74};
        }
        if (a.buildMode()) {
            if (id == BarBody)
                return {W * .5f - 87, H - 56, 174, 42};
            if (id >= Control && id < Control + 4)
                return {W * .5f - 83 + 42 * (id - Control), H - 52, 40, 34};
            if (a.showPalette()) {
                float cell = a.woodPalette() ? 54.f : 30.f, width = cell * a.colors();
                if (id == PaletteBody)
                    return {W * .5f - width * .5f - 6, H - 111, width + 12, 46};
                if (id >= Swatch && id < Swatch + a.colors())
                    return {W * .5f - width * .5f + cell * (id - Swatch), H - 109, cell, 42};
            }
            float x = 18, y = H * .5f - 176;
            if (id == PanelBody)
                return {x, y, 218, 298};
            if (id == ClosePanel)
                return {x + 177, y + 6, 34, 34};
            if (id >= BuildingTab && id <= ClothingTab)
                return {x + 12 + 66 * (id - BuildingTab), y + 48, 62, 31};
            if (id == ScrollTrack && a.overflow() > 0)
                return {x + 197, y + 89, 16, 196};
            if (isItem(id)) {
                int index = id - Item, cell = -1;
                if (a.category == 0 && a.plugin) {
                    constexpr int order[] = {1, 2, 3, 6, 4, 5, 7, 8};
                    int row = 0;
                    for (int item : order) {
                        if ((item == 5 && !a.hasModel) || (item > 6 && !a.canFurnish))
                            continue;
                        if (item == index)
                            cell = row;
                        ++row;
                    }
                }
                if (a.category == 1 && index == flashlightItem)
                    cell = 0;
                if (a.category == 2 && index >= firstClothing)
                    cell = index - firstClothing;
                cell -= a.scroll;
                if (cell >= 0 && cell < 5)
                    return {x + 12, y + 89 + 40 * cell, 183, 36};
            }
            return {};
        }
        if (a.page == Page::Map) {
            float x = W * .5f - 420, y = H * .5f - 263;
            if (id == ClosePanel)
                return {x + 783, y + 13, 34, 34};
            if (id == MapView)
                return {x + 16, y + 60, 808, 404};
            if (id == Recenter)
                return {x + 598, y + 475, 128, 37};
            if (id == ZoomIn)
                return {x + 787, y + 475, 37, 37};
            if (id == ZoomOut)
                return {x + 743, y + 475, 37, 37};
            return {};
        }
        if (a.page == Page::Settings) {
            float x = W * .5f - 196, y = H * .5f - 164;
            if (id == KeyPanel)
                return {x + 251, y + 1, 141, 35};
            if (a.keyPage && id != ApplySettings && id != CancelSettings) {
                if (id == Defaults)
                    return {x + 143, y + 1, 98, 35};
                if (id >= KeyButton && id < KeyButton + int(a.draftKeys.size())) {
                    int k = id - KeyButton;
                    return {x + 204 * (k / 8), y + 47 + 28 * (k % 8), 188, 26};
                }
                return {};
            }
            switch (id) {
            case Name:
                return {x, y + 87, 392, 45};
            case ToggleTags:
                return {x, y + 182, 392, 40};
            case AntiAlias:
                return {x, y + 231, 392, 40};
            case ApplySettings:
                return {x + 198, y + 282, 194, 46};
            case CancelSettings:
                return {x, y + 282, 186, 46};
            default:
                return {};
            }
        }
        switch (id) {
        case Name:
            return {W - L - 204, 34, 204, 40};
        case Address:
            return {L, Y, 319, 56};
        case Connect:
            return {L + 328, Y, 138, 56};
        case OpenSettings:
            return a.page == Page::Paused ? RectF(L, H * .45f + 44, 189, 37) : RectF(L, Y + 67, 138, 40);
        case Resume:
            return {L, H * .45f, 189, 37};
        case Disconnect:
            return {L, H * .45f + 88, 189, 37};
        case Quit:
            return {L, H * .45f + 132, 189, 37};
        default:
            return {};
        }
    }
};
struct Paint : Layout {
    Graphics& g;
    Paint(int w, int h, Graphics& graphics) : Layout(w, h), g(graphics) {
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
               const wchar_t* face = L"Segoe UI", bool center = false) {
        std::wstring wide(text.begin(), text.end());
        Font font(face, size, FontStyleRegular, UnitPixel);
        SolidBrush brush{Color(tint)};
        StringFormat fmt(StringFormat::GenericTypographic());
        fmt.SetFormatFlags(StringFormatFlagsNoWrap);
        if (center)
            fmt.SetAlignment(StringAlignmentCenter);
        fmt.SetLineAlignment(StringAlignmentCenter);
        g.DrawString(wide.c_str(), int(wide.size()), &font, PointF(x, y), &fmt, &brush);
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
    void settings(const UiState& a) {
        SolidBrush shade(Color(77, 19, 15, 34));
        g.FillRectangle(&shade, 0.f, 0.f, W, H);
        float x = W * .5f - 196, y = H * .5f - 164;
        box({x - 32, y - 30, 456, 388}, 10, 0xf41a1924, 0x50fff2df);
        label(a.keyPage ? "Controls" : "Settings", x, y + 17, 24, ivory, L"Segoe UI Semibold");
        bool reconnect = a.inWorld && a.draft != a.player;
        auto r = rect(KeyPanel, a);
        box(r, 7, a.hover == KeyPanel ? 0xff4c4652 : 0xff34323e, 0x52ffffff);
        label(a.keyPage ? "General" : "Key bindings", r.X + r.Width / 2, r.Y + 17, 14, ivory,
              L"Segoe UI Semibold", true);
        if (a.keyPage) {
            for (int i = 0; i < int(a.draftKeys.size()); ++i) {
                int id = KeyButton + i;
                r = rect(id, a);
                bool active = i == a.picking;
                box(r, 5, active ? 0xff594a41 : a.hover == id ? 0xff494550 : 0xff292732);
                label(actions[i], r.X + 10, r.Y + 13, 14, ivory);
                if (defaultKeys[i] == 'Y' && !active) {
                    label(a.admin ? "Enabled" : "Disabled", r.X + 49, r.Y + 13, 12,
                          a.admin ? 0xff90deae : 0xffbab4bf, L"Segoe UI Semibold");
                }
                label(active ? "Press key" : keyName(a.draftKeys[i]), r.GetRight() - 39, r.Y + 13, 13,
                      accent, L"Segoe UI Semibold", true);
            }
            r = rect(Defaults, a);
            box(r, 6, a.hover == Defaults ? 0xff5b5155 : 0xff393542);
            label("Defaults", r.X + 49, r.Y + 17, 13, ivory, L"Segoe UI Semibold", true);
        } else {
            label("USERNAME", x + 1, y + 71, 12, accent, L"Segoe UI Semibold");
            label(std::to_string(a.draft.size()) + " / 16", x + 343, y + 71, 12, muted, L"Consolas");
            r = rect(Name, a);
            box(r, 8, 0xff302c38, a.naming ? accent : 0x60ffffff, 1.1f);
            if (a.selectAll && !a.draft.empty())
                box({r.X + 10, r.Y + 8, float(a.draft.size()) * 10.f + 9, 29}, 4, 0xff5e5868);
            label(a.draft + (a.naming && !a.selectAll ? "|" : ""), r.X + 15, r.Y + 22, 18, ivory,
                  L"Consolas");
            label("Letters, numbers, - and _     /     Blank for guest", x + 1, y + 151, 13, muted);
            r = rect(ToggleTags, a);
            label("Show player names", x, y + 202, 15, ivory, L"Segoe UI Semibold");
            box({r.GetRight() - 48, r.Y + 7, 48, 26}, 13, a.draftTags ? accent : 0xff59545f,
                a.hover == ToggleTags ? ivory : 0);
            circle(r.GetRight() - (a.draftTags ? 13.f : 35.f), r.Y + 20, 9, a.draftTags ? dark : ivory);
            r = rect(AntiAlias, a);
            label("Anti-aliasing", x, r.Y + 18, 15, ivory, L"Segoe UI Semibold");
            box({r.GetRight() - 127, r.Y, 127, 36}, 8, a.hover == AntiAlias ? 0xff4f4854 : 0xff34323e,
                0x52ffffff);
            label(a.draftAA == 0   ? "Off"
                  : a.draftAA == 1 ? "Standard"
                                   : "High",
                  r.GetRight() - 65, r.Y + 18, 14, ivory, L"Segoe UI Semibold", true);
            label(">", r.GetRight() - 19, r.Y + 16, 21, accent);
        }
        for (int id : {CancelSettings, ApplySettings}) {
            r = rect(id, a);
            bool apply = id == ApplySettings;
            box(r, 9,
                apply ? (a.hover == id ? accent : ivory) : (a.hover == id ? 0x42ffffff : 0x16ffffff),
                apply ? 0 : 0x5effffff);
            label(apply ? (reconnect ? "Save and rejoin" : "Save") : "Cancel", r.X + r.Width * .5f,
                  r.Y + 22, 16, apply ? dark : ivory, L"Segoe UI Semibold", true);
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
        bool paused = a.page == Page::Paused;
        auto logo = paused ? brand.compactLogo.get() : brand.title.get();
        float width = paused ? 130.f : 328.f;
        float center = paused ? 54.f : Y - 106;
        if (logo) {
            float height = width * logo->GetHeight() / logo->GetWidth();
            auto saved = g.Save();
            g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
            g.SetPixelOffsetMode(PixelOffsetModeHalf);
            g.DrawImage(logo, RectF(L - 3, center - height * .5f, width, height));
            g.Restore(saved);
        } else
            label("Skybox", L - 2, center, paused ? 27.f : 60.f, ivory, L"Segoe UI Semibold");
        label("0.2.7", paused ? L + 142 : W - L - 36, paused ? 54 : H - 43, 13, ivory,
              L"Segoe UI Semibold");
        auto profile = rect(Name, a);
        std::string user = a.player.empty() && !a.naming ? "Guest" : a.player;
        float left = profile.GetRight() - float(user.size()) * 9.35f - 42;
        box({left, profile.Y, profile.GetRight() - left, 40}, 12, a.naming ? 0xda3e3749 : 0xa0181721,
            0x4fffffff);
        circle(left + 17, profile.Y + 20, 4, 0xff59e1d6);
        label(user + (a.naming && !a.selectAll ? "|" : ""), left + 30, profile.Y + 19, 16, ivory,
              L"Consolas");
        if (a.page == Page::Paused) {
            label("Paused", L - 2, H * .45f - 46, 37);
            for (int id : {Resume, OpenSettings, Disconnect, Quit}) {
                RectF r = rect(id, a);
                bool light = a.hover == id;
                box(r, 5, light ? ivory : 0xc41a1822, light ? 0 : 0x45ffffff);
                label(id == Resume         ? "Resume"
                      : id == OpenSettings ? "Settings"
                      : id == Disconnect   ? "Disconnect"
                                           : "Quit",
                      L + 14, r.Y + 18, 14, light ? dark : ivory, L"Segoe UI Semibold");
            }

            return;
        }
        label("SERVER ADDRESS", L + 1, Y - 22, 12, muted, L"Segoe UI Semibold");
        RectF r = rect(Address, a);
        box(r, 9, 0xbc171622, a.editing ? accent : 0x77ffffff, 1.25f);
        std::string value = a.address;
        if (value.size() > 30)
            value = "..." + value.substr(value.size() - 27);
        if (a.editing && a.selectAll)
            box({L + 12, Y + 12, 295, 32}, 4, 0x885e687a);
        if (a.editing && !a.selectAll)
            value += "|";
        label(value, L + 18, Y + 27, 17, ivory, L"Consolas");
        r = rect(Connect, a);
        box(r, 9, a.hover == Connect ? 0xffa9ffef : 0xff59e1d6);
        bool joining = a.page == Page::Connecting;
        label(joining ? "Joining..." : "Connect", r.X + 16, Y + 27, 15, dark, L"Segoe UI Semibold");
        if (!joining) {
            line(r.X + 101, Y + 28, r.X + 118, Y + 28, dark, 1.9f);
            line(r.X + 111, Y + 21, r.X + 118, Y + 28, dark, 1.9f);
            line(r.X + 111, Y + 35, r.X + 118, Y + 28, dark, 1.9f);
        }
        r = rect(OpenSettings, a);
        box(r, 8, a.hover == OpenSettings ? 0xd43c3542 : 0x90171622, 0x55ffffff);
        label("Settings", r.X + r.Width * .5f, Y + 86, 15, ivory, L"Segoe UI Semibold", true);
        if (!a.message.empty())
            label(a.message, L + 1, Y + 131, 15, accent);
        label("Enter   Connect      /      F11   Fullscreen      /      Esc   Quit", L, H - 43, 13,
              muted);
    }
    void travel(const UiState& a) {
        float y = H * .5f - 252;
        box({L - 30, y - 18, 405, 534}, 15, 0xe5181924, 0x48fff2df);
        label("Travel", L, y + 28, 36, ivory, L"Segoe UI Semibold");
        label("M    Close", L + 274, y + 30, 14, muted);
        for (int i = 0; i < 6; ++i) {
            float x = L + (i % 2) * 177.f, b = y + 85 + (i / 2) * 58.f;
            box({x, b - 21, 164, 44}, 7, 0x14ffffff, 0x33ffffff);
            label(std::to_string(i + 1), x + 15, b, 15, accent, L"Consolas");
            label(locations[i], x + 42, b, 17);
        }
        label("SHARED LANDMARKS", L, y + 262, 12, muted, L"Segoe UI Semibold");
        if (a.naming) {
            label("Name this spot", L, y + 307, 17);
            box({L, y + 339, 342, 45}, 7, 0x14ffffff, accent);
            label(a.landmark + "|", L + 16, y + 360, 18, ivory, L"Consolas");
            label("Enter   Save       Esc   Cancel", L, y + 463, 15, accent);
        } else {
            if (a.marks.empty())
                label("Save a place to come back with friends.", L, y + 307, 16);
            else {
                int start = std::clamp(a.selected - 1, 0, std::max(0, int(a.marks.size()) - 4));
                for (int i = start; i < std::min(int(a.marks.size()), start + 4); i++) {
                    float b = y + 300 + 32.f * (i - start);
                    if (a.selected == i)
                        box({L - 6, b - 15, 347, 31}, 7, 0x21ffffff);
                    label(a.marks[i], L + 8, b, 16, a.selected == i ? accent : ivory);
                }
                label("Up / Down   Select       Enter   Visit", L, y + 435, 14, muted);
            }
            label("F3    Save this location", L, y + 475, 16, accent, L"Segoe UI Semibold");
        }
    }
    void clothingIcon(float cx, float cy, int i, float scale, bool worn) {
        auto saved = g.Save();
        g.TranslateTransform(cx, cy);
        g.ScaleTransform(scale, scale);
        DWORD linen = worn ? 0xffe8d5ad : 0xff74717a, cloth = worn ? 0xff5c999a : 0xff565460;
        DWORD hide = worn ? 0xffb57450 : 0xff62606a;
        if (i == 0) {
            box({-10, -10, 20, 14}, 4, linen);
            box({-10, -3, 20, 5}, 1, hide);
            box({-17, 1, 34, 5}, 2, linen);
        } else if (i == 1 || i == 2) {
            poly({{-6, -12},
                  {-15, -7},
                  {-14, i == 2 ? 10.f : 0.f},
                  {-10, 0},
                  {-9, 12},
                  {9, 12},
                  {10, 0},
                  {14, i == 2 ? 10.f : 0.f},
                  {15, -7},
                  {6, -12}},
                 i == 1 ? linen : cloth);
            poly({{-6, -12}, {0, -5}, {6, -12}}, dark);
            if (i == 2)
                line(0, -6, 0, 11, linen);
        } else if (i == 3) {
            for (float side : {-1.f, 1.f}) {
                float c = side * 8;
                box({c - 5, -5, 10, 16}, 3, hide);
                for (int j = 0; j < 4; j++)
                    line(c - 4 + j * 2.6f, -2, c - 4 + j * 2.6f, j == 1 ? -12.f : -9.f, hide, 2);
                line(c, 6, c - side * 6, 0, hide, 3);
                line(c - 4, 9, c + 4, 9, linen, 2);
            }
        } else if (i == 4) {
            poly({{-10, -11}, {10, -11}, {9, 12}, {3, 12}, {0, -2}, {-3, 12}, {-9, 12}}, cloth);
            line(-9, -9, 9, -9, hide, 3);
        } else {
            for (float side : {-1.f, 1.f}) {
                box({side * 6 - 4, -9, 8, 16}, 2, hide);
                box({side * 10 - 8, 1, 16, 8}, 3, hide);
                line(side * 10 - 7, 9, side * 10 + 7, 9, linen, 2);
            }
        }
        g.Restore(saved);
    }
    void icon(float x, float y, int id, float scale) {
        if (id < 0)
            return;
        if (id >= firstClothing) {
            clothingIcon(x, y, id - firstClothing, scale, true);
            return;
        }
        auto saved = g.Save();
        g.TranslateTransform(x, y);
        g.ScaleTransform(scale, scale);
        if (id == 0) {
            poly({{-10, -15}, {10, 3}, {2, 3}, {8, 13}, {2, 16}, {-4, 5}, {-10, 12}}, ivory);
        } else if (id == flashlightItem) {
            g.RotateTransform(42);
            box({-5, -5, 10, 21}, 2, 0xff727d80, 0xffa5acab);
            line(-3, 0, -3, 13, 0xffb2bcbe, 1.4f);
            for (float v : {6.f, 9.f, 12.f})
                line(-4, v, 4, v, 0xff454a51, 1.3f);
            circle(1, 2, 1.8f, accent);
            poly({{-9, -10}, {9, -10}, {5, -3}, {-5, -3}}, 0xff919da2);
            box({-9, -14, 18, 7}, 2, 0xff54595d, 0xffb9bec7);
            line(-7, -13, 7, -13, 0xffffedbf, 3);
        } else if (id == tv + 1) {
            box({-13, 9, 4, 5}, 1, 0xff999080);
            box({9, 9, 4, 5}, 1, 0xff999080);
            box({-17, -12, 34, 23}, 3, 0xff82533d, 0xffecb07a, 1.4f);
            box({-15, -10, 30, 19}, 2, 0xff29252a);
            box({-13, -8, 20, 15}, 3, 0xff739ebb);
            box({-11, -6, 16, 10}, 2, 0xffb7d2d5);
            circle(11, -5, 2.1f, 0xffe3ca9a);
            circle(11, 0, 2.1f, 0xffe3ca9a);
            for (float y0 : {4.f, 6.f})
                line(9, y0, 13, y0, 0xff91867c, 1.f);
        } else if (id == litTable + 1) {
            GraphicsPath shell;
            shell.AddBezier(-12.f, 11.f, -19.f, -21.f, 18.f, -21.f, 13.f, 11.f);
            shell.AddBezier(13.f, 11.f, 12.f, 17.f, 8.f, 17.f, 7.f, 9.f);
            shell.AddBezier(7.f, 9.f, 6.f, -5.f, -5.f, -5.f, -6.f, 9.f);
            shell.AddBezier(-6.f, 9.f, -7.f, 17.f, -11.f, 17.f, -12.f, 11.f);
            LinearGradientBrush amber(PointF(-10, -12), PointF(9, 14), Color(0xffffbd74),
                                      Color(0xffee773e));
            g.FillPath(&amber, &shell);
            Pen edge(Color(0xffffca86), 1.2f);
            g.DrawPath(&edge, &shell);
        } else if (id == 4) {
            box({-7, 13, 14, 3}, 1, 0xffad7544);
            poly({{-5, 13}, {-3, 0}, {3, 0}, {5, 13}}, 0xff386166);
            line(-2, 2, -2, 11, 0xff79a1a0, 1.4f);
            line(-5, 11, 5, 11, accent, 1.4f);
            box({-7, -11, 14, 11}, 2, 0xffffd380);
            box({-4, -10, 6, 9}, 1, 0xfffff6cf);
            for (float dx : {-6.f, 0.f, 6.f})
                line(dx, -11, dx, 0, 0xff856044, 1);
            line(-7, 0, 7, 0, 0xffc5904d, 2.5f);
            poly({{-9, -11}, {-5, -14}, {0, -16}, {6, -14}, {9, -11}}, 0xff64868a);
            line(-9, -11, 9, -11, 0xffe8b061, 2);
            circle(0, -16, 1.7f, accent);
        } else if (id == 5) {
            LinearGradientBrush glaze(PointF(-11, 0), PointF(11, 0), Color(0xfff5ae75),
                                      Color(0xff833723));
            g.FillEllipse(&glaze, -11.f, -9.f, 22.f, 23.f);
            box({-6, -15, 12, 9}, 2, 0xfff3d6ae);
            line(-7, -14, 7, -14, 0xffa46438, 3);
            line(-6, -15, 6, -15, 0xffffcd84, 1.4f);
            line(-8, -7, 8, -7, 0xfff0cda7, 2);
            line(-10, -3, 10, -3, 0xffe7b075, 1);
            for (float dx : {-8.f, -4.f, 0.f, 4.f, 8.f}) {
                line(dx - 2, 0, dx, -2, ivory, 1);
                line(dx, -2, dx + 2, 0, ivory, 1);
            }
            line(-10, 2, 10, 2, accent, 1);
            line(-6, 13, 6, 13, 0xffc8824a, 3);
            line(-5, 15, 5, 15, 0xff88442d, 2);
            line(-6, 3, -5, 6, 0x96fff8cc, 2);
        } else {
            constexpr DWORD tones[][3] = {{0xffcac8bf, 0xff9d9d96, 0xff727678},
                                          {0xffffd3a0, 0xffdaa06c, 0xffa16b4f},
                                          {0xffda9c69, 0xffa96740, 0xff713e2a},
                                          {0xfffdfaf4, 0xffe7e7e9, 0xffa4abb5}};
            auto& t = tones[id == 6 ? 3 : id - 1];
            poly({{0, -15}, {15, -7}, {0, 1}, {-15, -7}}, t[0]);
            poly({{-15, -7}, {0, 1}, {0, 16}, {-15, 8}}, t[1]);
            poly({{15, -7}, {0, 1}, {0, 16}, {15, 8}}, t[2]);
            if (id == 1) {
                for (int j = 0; j < 52; ++j) {
                    uint32_t k = hash32(j + 41);
                    float u = (k % 100) * .01f, v = ((k >> 8) % 100) * .01f;
                    float dx = (u - .5f) * 26, dy = -7 + v * 7 - 3.5f;
                    if (j % 3 != 0) {
                        dx = (j % 3 == 1 ? -1 : 1) * (1 + u * 13);
                        dy = 1 - .53f * fabsf(dx) + v * 14;
                    } else
                        dx *= 1.f - std::abs(dy + 7) / 8;
                    circle(dx, dy, .31f + .4f * v, k & 1 ? 0x75212229 : 0x70fff6df);
                }
            } else {
                for (int j = 1; j <= 3; ++j) {
                    float q = 3.75f * j;
                    line(-15, -7 + q, 0, 1 + q, id == 6 ? 0x85615c5e : 0x5e743123, id == 6 ? .82f : 1.1f);
                    line(0, 1 + q, 15, -7 + q, id == 6 ? 0x85615c5e : 0x5e542918, .86f);
                    if (id == 6) {
                        line(-15 + q, -7 + q * .53f, -15 + q, 8 + q * .53f, 0x85615c5e, .75f);
                        line(q, 1 - q * .53f, q, 16 - q * .53f, 0x85615c5e, .75f);
                    }
                    if (id == 3 || id == 6)
                        line(-15 + q, -7 - q * .53f, q, 1 - q * .53f, 0x8b77432f, .87f);
                }
            }
            line(-14, -7, 0, .6f, 0x8dfff7e6, .9f);
            line(0, .6f, 14, -7, 0x60fff7e6, .9f);
        }
        g.Restore(saved);
    }
    void bar(const UiState& a) {
        if (!a.plugin)
            return;
        box(rect(BarBody, a), 12, 0xf2191923, 0x99e6c397);
        constexpr const char* names[] = {"Select", "Move", "Rotate", "Paint"};
        for (int i = 0; i < 4; ++i) {
            auto r = rect(Control + i, a);
            bool active = !a.tool && i == a.mode, over = a.hover == Control + i;
            box(r, 5, active ? 0xff514339 : over ? 0xff464450 : 0x10ffffff, active ? accent : 0);
            float x = r.X + 20, y = r.Y + 17;
            DWORD ink = active ? accent : ivory;
            if (over && !a.showPalette()) {
                box({x - 35, r.Y - 34, 70, 26}, 6, 0xf51a1922, 0x72eec99d);
                label(names[i], x, r.Y - 21, 13, ivory, L"Segoe UI Semibold", true);
            }
            auto miniature = g.Save();
            g.TranslateTransform(x, y);
            g.ScaleTransform(.72f, .72f);
            g.TranslateTransform(-x, -y);
            if (i == 0)
                icon(x, y, 0, .95f);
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
                g.DrawArc(&arc, x - 9, y - 9, 18.f, 18.f, -48.f, 292.f);
                poly({{x - 8, y - 14}, {x + 1, y - 10}, {x - 6, y - 4}}, ink);
            }
            if (i == 3) {
                box({x - 13, y - 13, 21, 10}, 3, ink);
                line(x + 9, y - 8, x + 12, y - 8, ivory, 2);
                line(x + 12, y - 8, x + 12, y, ivory, 2);
                line(x + 12, y, x, y + 3, ivory, 2);
                line(x, y + 5, x, y + 13, accent, 5);
            }
            g.Restore(miniature);
        }
    }
    void panel(RectF r, const UiState& a, const std::string& heading, int closeButton = ClosePanel) {
        if (a.page == Page::Map) {
            SolidBrush dim(Color(70, 18, 16, 24));
            g.FillRectangle(&dim, 0.f, 0.f, W, H);
        }
        bool compact = r.Width < 250;
        box(r, compact ? 7.f : 9.f, 0xf51b1b26, 0x67fff3df);
        label(heading, r.X + (compact ? 14 : 26), r.Y + (compact ? 23 : 33), compact ? 17.f : 20.f, ivory,
              L"Segoe UI Semibold");
        auto close = rect(closeButton, a);
        float cx = close.X + 17, cy = close.Y + 17;
        if (a.hover == closeButton)
            circle(cx, cy, 16, 0x30ffffff);
        line(cx - 5, cy - 5, cx + 5, cy + 5, ivory, 1.5f);
        line(cx - 5, cy + 5, cx + 5, cy - 5, ivory, 1.5f);
    }
    void wear(const UiState& a) {
        auto body = rect(PlayerBody, a);
        panel(body, a, "Player", ClosePlayer);
        // Same six layers and palette as the traveler in the world.
        float center = body.X + 182;
        auto pose = g.Save();
        g.TranslateTransform(center, body.Y + 80);
        DWORD leather = 0xff764d39, linen = 0xffebd4a7, neutral = 0xff938375;
        DWORD shirt = (a.outfit & 2) ? linen : neutral, coat = (a.outfit & 4) ? 0xff4b8585 : shirt;
        DWORD pants = (a.outfit & 16) ? 0xff535366 : neutral;
        SolidBrush shadow(Color(0x890e101a));
        g.FillEllipse(&shadow, -43.f, 200.f, 86.f, 14.f);
        for (float side : {-1.f, 1.f}) {
            line(12 * side, 114, 17 * side, 192, pants, 19);
            line(16 * side, 169, 17 * side, 191, 0x20000000, 18);
            line(17 * side, 190, 17 * side, 199, (a.outfit & 32) ? leather : neutral, 15);
            line(17 * side, 200, 25 * side, 200, (a.outfit & 32) ? leather : neutral, 13);
            if (a.outfit & 32)
                line(12 * side, 194, 22 * side, 194, 0xffffb876, 2);
            line(21 * side, 57, 35 * side, 116, coat, 17);
            line(35 * side, 115, 37 * side, 125, (a.outfit & 8) ? leather : neutral, 13);
            line(29 * side, 110, 40 * side, 107, shirt, 4);
        }
        poly({{-18, 43}, {18, 43}, {28, 53}, {20, 96}, {28, 125}, {-28, 125}, {-20, 96}, {-28, 53}},
             coat);
        poly({{0, 57}, {20, 48}, {26, 55}, {19, 96}, {27, 125}, {0, 125}}, 0x250e1721);
        line(0, 58, 0, 123, 0x71fff6da, 2);
        line(-20, 96, 20, 96, leather, 7);
        box({-5, 92, 10, 8}, 2, accent);
        box({-15, 12, 30, 34}, 12, 0xffa0694e);
        poly({{-15, 22}, {15, 17}, {15, 31}, {7, 42}, {-3, 42}}, 0xffc78963);
        poly({{-21, 43}, {-10, 38}, {11, 40}, {20, 46}, {-2, 65}}, shirt);
        poly({{-20, 44}, {17, 47}, {-7, 54}}, 0x577c3929);
        box({-15, 6, 30, 15}, 6, 0xff624439);
        if (a.outfit & 1) {
            box({-18, 0, 36, 16}, 5, linen);
            line(-16, 13, 16, 13, leather, 6);
            line(-29, 17, 29, 17, linen, 6);
            line(-15, 22, 15, 22, 0x4460382c, 4);
        }
        g.Restore(pose);

        for (int i = 0; i < 6; ++i) {
            auto r = rect(Garment + i, a);
            bool worn = (a.outfit & (1 << i)) != 0 && (!a.dragging() || a.origin != Garment + i);
            bool target = a.dragging() && accepts(Garment + i, a.drag);
            box(r, 8,
                a.hover == Garment + i ? 0xff49424a
                : worn                 ? 0xff36353f
                                       : 0xff252431,
                target ? accent
                : worn ? 0x67eec99d
                       : 0x2effffff,
                target ? 2.f : 1.f);
            if (worn)
                circle(r.GetRight() - 10, r.Y + 10, 2.6f, accent);
            float cx = r.X + r.Width / 2, cy = r.Y + 22;
            clothingIcon(cx, cy, i, .75f, worn);
            label(garments[i], cx, r.Y + 56, 13, worn ? ivory : 0xffaca7af, L"Segoe UI Semibold", true);
        }
        for (int i = 0; i < 3; ++i) {
            int id = i == 2 ? Accessory : Hand + i;
            auto r = rect(id, a);
            bool over = a.dragging() ? accepts(id, a.drag) : a.hover == id;
            float x = r.X + 52.5f, y = r.Y + 26;
            box(r, 8, over ? 0xff4b454e : 0xff302f3c, over || (i == 2 && a.flash) ? accent : 0x4dfff1d8,
                over ? 1.5f : 1.f);
            bool visible = !a.dragging() || a.origin != id;
            if (i == 2)
                label(keyName(a.physical('F')), r.X + 6, r.Y + 10, 11, accent, L"Segoe UI Semibold");
            if (i == 2 && a.hasFlashlight && visible) {
                if (a.flash)
                    circle(x + 5, y - 6, 18, 0x33ffe7a0);
                icon(x, y, flashlightItem, .76f);
                circle(r.GetRight() - 10, r.Y + 10, 3, a.flash ? accent : 0xff74727d);
            } else if (i != 2 && a.hands[i] > 0 && visible)
                icon(x, y, a.hands[i], .76f);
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
        auto bounds = rect(PanelBody, a);
        float x = bounds.X, y = bounds.Y;
        panel(bounds, a, "Inventory");
        if (a.looking) {
            box({x + 135, y + 13, 33, 21}, 5, 0x18ffffff, 0x66fff3df);
            label("Alt", x + 151, y + 23, 12, muted, L"Segoe UI Semibold", true);
            circle(W * .5f, H * .5f, 3.4f, 0xb91a1723);
            circle(W * .5f, H * .5f, 2.f, ivory);
        }
        for (int id : {BuildingTab, EquipmentTab, ClothingTab}) {
            auto r = rect(id, a);
            bool active = id - BuildingTab == a.category, over = a.hover == id;
            box(r, 6,
                active ? 0xff504238
                : over ? 0xff46404c
                       : 0xff302e3a,
                active ? accent
                : over ? ivory
                       : 0x28ffffff,
                1.2f);
            icon(r.X + 31, r.Y + 15,
                 id == BuildingTab    ? 1
                 : id == EquipmentTab ? flashlightItem
                                      : firstClothing + 1,
                 .66f);
        }
        for (int i = 1; i <= lastItem; ++i) {
            auto r = rect(Item + i, a);
            if (!r.Width)
                continue;
            bool selected = a.tool && a.material == i - 1, over = a.hover == Item + i;
            box(r, 6,
                selected ? 0xff514238
                : over   ? 0xff48424e
                         : 0xff302f3b,
                selected ? accent
                : over   ? ivory
                         : 0x26ffffff);
            icon(r.X + 22, r.Y + 18, i, .78f);
            std::string name = i == 1                ? a.labels[0]
                               : i == flashlightItem ? "Flashlight"
                               : i >= firstClothing  ? garments[i - firstClothing]
                                                     : materials[i - 1];
            label(name, r.X + 45, r.Y + 18, name.size() > 16 ? 10.f : 13.f, selected ? accent : ivory,
                  L"Segoe UI Semibold");
            if (selected && (i == tv + 1 || i == litTable + 1))
                label(keyName(a.physical('R')) + "   Glow", r.GetRight() - 54, r.Y + 18, 11, accent,
                      L"Segoe UI Semibold");
            else if (selected)
                circle(r.GetRight() - 13, r.Y + 18, 2.8f, accent);
            if (i >= flashlightItem && holds(a, i)) {
                float cx = r.GetRight() - 14, cy = r.Y + 18;
                line(cx - 4, cy, cx - 1, cy + 3, accent, 1.7f);
                line(cx - 1, cy + 3, cx + 4, cy - 3, accent, 1.7f);
            }
        }
        if (a.overflow() > 0) {
            auto r = rect(ScrollTrack, a);
            float size = r.Height * 5 / a.rows();
            box({r.X + 6, r.Y, 4, r.Height}, 2, 0x22ffffff);
            box({r.X + 6, r.Y + (r.Height - size) * a.scroll / a.overflow(), 4, size}, 2,
                a.hover == ScrollTrack ? accent : 0xaae0d6c5);
        }
        if (a.hover >= BuildingTab && a.hover <= ClothingTab && !a.dragging()) {
            auto tab = rect(a.hover, a);
            float cx = tab.X + tab.Width / 2, cy = tab.GetBottom() + 19;
            box({cx - 45, cy - 14, 90, 28}, 6, 0xff171620, 0x93eec99d);
            label(a.hover == BuildingTab    ? "Building"
                  : a.hover == EquipmentTab ? "Equipment"
                                            : "Clothing",
                  cx, cy, 13, ivory, L"Segoe UI Semibold", true);
        }
        if (!a.plugin && a.category == 0)
            label("No tools", x + 16, y + 120, 15, muted);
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
        if (a.page == Page::Inventory && !a.message.empty()) {
            float width = std::min(W - 32, 34 + float(a.message.size()) * 7.8f);
            box({W * .5f - width / 2, 25, width, 35}, 9, 0xbb17151d);
            label(a.message, W * .5f, 42, 14, ivory, L"Segoe UI Semibold", true);
        }
    }
    void dragged(const UiState& a) {
        if (a.dragging()) {
            float cx = a.mx / s, cy = a.my / s;
            box({cx - 25, cy - 25, 50, 50}, 8, 0xcf221f28, accent);
            icon(cx, cy, a.drag, 1.1f);
        }
    }
    void editor(const UiState& a) {
        auto& e = a.edit;
        float x = float(e.center.x), y = float(e.center.y);
        auto active = [&](int i) { return e.handle == i || a.hover == Axis + i; };
        DWORD gold = e.valid ? accent : 0xffff7660;
        if (e.visible && (a.mode == 0 || a.mode == 2)) {
            Pen border(Color(0xb31a1520), 8.f);
            Pen rotate(Color(active(3) ? ivory : gold), active(3) ? 5.f : 3.f);
            g.DrawEllipse(&border, x - 80, y - 80, 160.f, 160.f);
            g.DrawEllipse(&rotate, x - 80, y - 80, 160.f, 160.f);
            float angle = float(e.rotation) - .74f;
            float rx = x + 80 * cosf(angle), ry = y + 80 * sinf(angle);
            circle(rx, ry, 10, dark);
            circle(rx, ry, 7, gold);
        }
        if (e.visible && (a.mode == 0 || a.mode == 1)) {
            constexpr DWORD inks[] = {0xffff7667, 0xff8ae1a6, 0xff6ec4ff};
            for (int i = 0; i < 3; ++i) {
                auto d = e.directions[i];
                float dx = float(d.x), dy = float(d.y);
                float tx = x + dx * 124, ty = y + dy * 124;
                DWORD ink = active(i) ? ivory : inks[i];
                for (int pass = 0; pass < 2; pass++) {
                    float k = pass ? 9.f : 12.f;
                    DWORD color = pass ? ink : 0xd11b1721;
                    line(x, y, tx - dx * 10, ty - dy * 10, color, pass ? 5.f : 9.f);
                    float ax = tx - dx * 17, ay = ty - dy * 17;
                    poly({{tx + dx * (k - 9), ty + dy * (k - 9)},
                          {ax + dy * k, ay - dx * k},
                          {ax - dy * k, ay + dx * k}},
                         color);
                }
            }
            circle(x, y, 14, dark);
            circle(x, y, 10, active(4) ? gold : ivory);
            circle(x, y, 4, dark);
        }
        float cx = W * .5f;
        box({cx - 179, 23, 358, 39}, 10, 0xde191824);
        std::string title = materials[e.source.finish / 2];
        if (e.preview.furniture())
            title +=
                "    " + keyName(a.physical('R')) + (e.preview.finish % 2 ? "  Glow off" : "  Glow on");
        title += "     /     " + std::to_string(int(round(e.rotation * 57.29578))) + " deg";
        label(e.valid ? title : "Position blocked", cx, 42, 15, e.valid ? ivory : gold,
              L"Segoe UI Semibold", true);
    }
    void map(const UiState& a, cartography::RegionImage& globe, cartography::RegionImage& detail) {
        panel({W * .5f - 420, H * .5f - 263, 840, 526}, a, "World map");
        auto r = rect(MapView, a);
        box(r, 5, 0xff244157);
        if (!globe.pixels.empty() || !detail.pixels.empty()) {
            auto saved = g.Save();
            g.SetClip(r);
            g.SetInterpolationMode(InterpolationModeBilinear);
            using namespace cartography;
            float w = float(r.Width * a.mapZoom), h = float(r.Height * a.mapZoom);
            float cx = W * .5f, cy = r.Y + r.Height * .5f;
            // A low resolution globe stays available during dragging. Overlay
            // the denser local survey as soon as it is ready.
            auto layer = [&](RegionImage& tile) {
                if (tile.pixels.empty() || tile.zoom > a.mapZoom * 1.1)
                    return;
                Bitmap pixels(width, height, width * 4, PixelFormat32bppARGB, (BYTE*)tile.pixels.data());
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
                                clip.Width * width / tw, clip.Height * height / th, UnitPixel);
                }
            };
            layer(globe);
            layer(detail);
            float px = cx + w * float(std::remainder(a.playerX - a.mapX, 1.)),
                  py = cy + h * float(a.playerY - a.mapY);
            circle(px, py, 13, 0x70ffffff);
            circle(px, py, 8, 0xff272534);
            circle(px, py, 5.5f, accent);
            g.Restore(saved);
        } else
            label("Drawing map...", W * .5f, H * .5f, 17, ivory, L"Segoe UI Semibold", true);
        float x = r.X + 17, y = r.GetBottom() + 30;
        for (auto row : {std::pair<DWORD, const char*>{0xff478a9c, "Ocean"},
                         {0xffe2bb85, "Desert"},
                         {0xffa1b16b, "Grassland"},
                         {0xff438267, "Forest"},
                         {0xffd0dbd8, "Highlands"}}) {
            circle(x, y, 4.5f, row.first);
            label(row.second, x + 11, y, 13);
            x += row.second[0] == 'G' ? 105 : 89;
        }
        for (int id : {Recenter, ZoomOut, ZoomIn}) {
            auto b = rect(id, a);
            box(b, 7, a.hover == id ? 0x44ffffff : 0x1effffff);
            label(id == Recenter ? "My location"
                  : id == ZoomIn ? "+"
                                 : "-",
                  b.X + b.Width / 2, b.Y + 18, id == Recenter ? 14.f : 20.f, ivory, L"Segoe UI Semibold",
                  true);
        }
    }
    void play(const UiState& a) {
        float x = W * .5f, y = H * .5f;
        circle(x, y, 3.05f, 0x7b231920);
        circle(x, y, 1.95f, ivory);
        if (!a.overlap.empty()) {
            auto hint = a.overlap + "    /    Take a few steps apart";
            float width = std::min(W - 24, 36 + float(hint.size()) * 7.8f);
            box({x - width / 2, H - 170, width, 32}, 9, 0xd91c1c27);
            label(hint, x, H - 154, 14, ivory, L"Segoe UI Semibold", true);
        }
        if (a.help) {
            box({25, 25, 337, 468}, 12, 0xe51b1823, 0x50ffffff);
            label("Controls", 45, 51, 17, ivory, L"Segoe UI Semibold");
            int row = 0;
            auto hint = [&](std::string key, std::string text) {
                float h = 82 + row++ * 20.f;
                label(key, 45, h, 14, accent, L"Segoe UI Semibold");
                label(text, 154, h, 14, muted);
            };
            for (int i = 0; i < int(a.bindings.size()); ++i)
                hint(keyName(a.bindings[i]), actions[i]);
            hint("1 - 4", "Build controls");
            hint("Alt", "Hold for build pointer");
            hint("Right click", "Remove while building");
            hint("F1 / F2", "Help / Photo");
        }
        if (!a.message.empty()) {
            float width = std::min(W - 32, 34 + float(a.message.size()) * 7.8f);
            box({x - width / 2, 25, width, 35}, 9, 0xbb17151d);
            label(a.message, x, 42, 14, ivory, L"Segoe UI Semibold", true);
        }
    }
};
void upload(Bitmap& bitmap, int w, int h) {
    Rect rect(0, 0, w, h);
    BitmapData bits{};
    if (bitmap.LockBits(&rect, ImageLockModeRead, PixelFormat32bppPARGB, &bits) != Ok)
        throw std::runtime_error("Could not render the overlay");
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, 0x80E1, GL_UNSIGNED_BYTE, bits.Scan0);
    bitmap.UnlockBits(&bits);
}
} // namespace
void scrollList(UiState& a, int w, int h, int y) {
    Layout m(w, h);
    auto r = m.rect(ScrollTrack, a);
    if (r.Height > 0)
        a.scroll = std::clamp(int((y / m.s - r.Y) * a.rows() / r.Height) - 2, 0, a.overflow());
}
void panMap(UiState& a, int w, int h, int dx, int dy) {
    Layout m(w, h);
    auto r = m.rect(MapView, a);
    a.mapX -= dx / (m.s * r.Width * a.mapZoom);
    a.mapX -= floor(a.mapX);
    double margin = .5 / a.mapZoom;
    a.mapY = std::clamp(a.mapY - dy / (m.s * r.Height * a.mapZoom), margin, 1. - margin);
}
void Ui::prepareMap(const Planet& p) {
    if ((pendingMap.valid() || !atlas.pixels.empty()) && mapPlanet.seed == p.seed &&
        mapPlanet.radius == p.radius && mapPlanet.ocean == p.ocean)
        return;
    atlas = {};
    detail = {};
    pendingDetail = {};
    mapPlanet = p;
    pendingMap = std::async(std::launch::async, cartography::make, p, .5, .5, 1.);
}
int hitButton(int w, int h, int x, int y, const UiState& a) {
    Layout m(w, h);
    auto hit = [&](int id) { return m.rect(id, a).Contains(x / m.s, y / m.s); };
    if (a.page == Page::Settings) {
        if (hit(KeyPanel))
            return KeyPanel;
        if (a.keyPage) {
            if (hit(Defaults))
                return Defaults;
            for (int i = 0; i < int(a.draftKeys.size()); ++i)
                if (hit(KeyButton + i))
                    return KeyButton + i;
        }
    }
    if (a.equipment) {
        for (int id : {int(ClosePlayer), int(Accessory), int(Hand), Hand + 1})
            if (hit(id))
                return id;
        for (int i = 0; i < 6; i++)
            if (hit(Garment + i))
                return Garment + i;
        if (hit(PlayerBody))
            return PlayerBody;
    }
    if (a.buildMode()) {
        for (int i = BuildingTab; i <= ClothingTab; ++i)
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
        if (!a.plugin)
            return None;
        for (int i = 0; i < 4; ++i)
            if (hit(Control + i))
                return Control + i;
        if (hit(BarBody))
            return BarBody;
        if (a.showPalette()) {
            for (int i = 0; i < a.colors(); i++)
                if (hit(Swatch + i))
                    return Swatch + i;
            if (hit(PaletteBody))
                return PaletteBody;
        }
        if (a.page == Page::Edit) {
            int handle = a.edit.hit(x / m.s, y / m.s, a.mode);
            if (handle >= 0)
                return Axis + handle;
        }
    }
    if (a.page == Page::Map) {
        for (int i = ClosePanel; i <= ZoomOut; ++i)
            if (hit(i))
                return i;
    }
    if (a.page == Page::Welcome || a.page == Page::Paused || a.page == Page::Settings)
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
Ui::~Ui() {
    glDeleteTextures(1, &tagAtlas);
    glDeleteTextures(1, &texture);
    brand.reset();
    GdiplusShutdown(gdip);
}
void Ui::draw(int w, int h, const UiState& a) {
    glBindTexture(GL_TEXTURE_2D, texture);
    std::ostringstream key;
    key << w << ':' << h << ':' << int(a.page) << a.hover << a.editing << a.selectAll << a.plugin
        << a.tool << a.help << a.equipment << a.address << '|' << a.message;
    key << '|' << a.naming << a.player << '|' << a.material << '|' << a.selected << '|' << a.landmark;
    key << '|' << a.draft << '|' << a.draftTags << a.inWorld << '|' << a.overlap;
    for (auto& name : a.marks)
        key << '|' << name;
    for (auto& l : a.labels)
        key << '|' << l;
    if (a.page == Page::Edit)
        key << '|' << a.edit.center.x << '|' << a.edit.center.y << '|' << a.edit.rotation << '|'
            << a.edit.handle << a.edit.valid << '|' << a.edit.preview.paint << '|'
            << a.edit.preview.finish << '|' << a.edit.source.id;
    key << '|' << a.scroll << '|' << a.wood << a.looking << a.admin << a.flying << a.canWood
        << a.canFurnish << a.edit.visible;
    key << '|' << a.category << '|' << a.outfit << '|' << a.flash << a.hasFlashlight;
    key << a.aa << a.draftAA << a.mode << a.hasModel << a.keyPage << '|' << a.picking;
    for (auto v : a.hands)
        key << '|' << v;
    for (auto v : a.draftKeys)
        key << '|' << v;
    for (auto v : a.bindings)
        key << '|' << v;
    if (a.dragging())
        key << '|' << a.drag << '|' << a.origin << '|' << a.mx << '|' << a.my;
    if (a.page == Page::Map) {
        if (pendingMap.valid() &&
            pendingMap.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
            atlas = pendingMap.get();
        if (pendingDetail.valid() &&
            pendingDetail.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
            detail = pendingDetail.get();
        // Allow a little panning within the detailed image before updating it.
        double zoom = a.mapZoom * .77;
        if (!a.panning && !pendingDetail.valid() && a.mapZoom > 1.75 &&
            (detail.pixels.empty() || fabs(zoom - detail.zoom) > .01 ||
             fabs(remainder(a.mapX - detail.x, 1.)) * zoom > .105 ||
             fabs(a.mapY - detail.y) * zoom > .105)) {
            pendingDetail =
                std::async(std::launch::async, cartography::make, mapPlanet, a.mapX, a.mapY, zoom);
        }
        key << '|' << detail.pixels.size() << '|' << detail.x << '|' << detail.y << '|' << detail.zoom;
        key << '|' << atlas.pixels.size() << '|' << a.mapX << '|' << a.mapY << '|' << a.mapZoom << '|'
            << a.playerX << '|' << a.playerY;
    }
    if (key.str() == cached)
        return;
    cached = key.str();
    Bitmap bitmap(w, h, PixelFormat32bppPARGB);
    {
        Graphics g(&bitmap);
        Paint paint(w, h, g);
        if (a.buildMode() || a.page == Page::Player) {
            if (a.page == Page::Edit)
                paint.editor(a);
            if (a.buildMode())
                paint.inventory(a);
            if (a.equipment)
                paint.wear(a);
            paint.dragged(a);
        } else if (a.page == Page::Map)
            paint.map(a, atlas, detail);
        else if (a.page == Page::Settings)
            paint.settings(a);
        else if (a.page == Page::Play)
            paint.play(a);
        else if (a.page == Page::Travel)
            paint.travel(a);
        else
            paint.menu(a, *brand);
    }
    upload(bitmap, w, h);
}
// Render each short name once. Moving the camera or walking only moves
// quads, without rasterizing text or replacing the full-screen UI texture.
void Ui::drawTags(int w, int h, const Body& camera, double yaw, double pitch,
                  const std::vector<Visitor>& people, gl::Program& shader) {
    const int row = 68, width = 512, count = int(people.size());
    if (!count || w < 240 || h < 120)
        return;
    glBindTexture(GL_TEXTURE_2D, tagAtlas);
    bool changed = tagNames.size() != people.size();
    for (int i = 0; !changed && i < count; ++i)
        changed = tagNames[i] != people[i].name;
    if (changed) {
        tagNames.clear();
        tagWidths.clear();
        Bitmap bitmap(width, row * count, PixelFormat32bppPARGB);
        {
            Graphics g(&bitmap);
            g.Clear(Color(0, 0, 0, 0));
            Paint paint(2720, 1710, g); // 2x supersampled lettering
            for (int i = 0; i < count; ++i) {
                const auto& name = people[i].name;
                tagNames.push_back(name);
                std::wstring text(name.begin(), name.end());
                Font font(L"Segoe UI Semibold", 15.f, FontStyleRegular, UnitPixel);
                RectF bounds;
                g.MeasureString(text.c_str(), int(text.size()), &font, PointF(0.f, 0.f),
                                StringFormat::GenericTypographic(), &bounds);
                float length = std::min(250.f, ceilf(bounds.Width) + 28.f);
                tagWidths.push_back(int(length * 2));
                float y = i * row * .5f;
                paint.box({1, y + 1, length - 2, 26}, 9, 0xd91c1c27, 0x68ffeed7, 1);
                paint.label(name, length * .5f, y + 13.1f, 15, ivory, L"Segoe UI Semibold", true);
                float x = length * .5f;
                paint.poly({{x - 4, y + 27}, {x + 4, y + 27}, {x, y + 32}}, accent);
            }
        }
        upload(bitmap, width, row * count);
    }
    const Vec front = camera.axes.forward(yaw, pitch);
    const Vec right = camera.axes.world({cos(yaw), 0, sin(yaw)}), up = cross(right, front);
    const double focal = h / (2. * viewScale);
    const double scale = Layout(w, h).s;
    struct Caption {
        int i;
        double x, y, z, scale;
        Vec head;
    };
    std::vector<Caption> captions;
    for (int i = 0; i < count; ++i) {
        Vec vertical = unit(people[i].foot);
        Vec head = people[i].foot + vertical * 1.65 - camera.eye();
        double z = dot(head, front);
        if (z <= .38)
            continue;
        double x = w * .5 + focal * dot(head, right) / z;
        double y = h * .5 + focal * dot(head, up) / z;
        if (x < 0 || x >= w || y < 0 || y >= h)
            continue;
        const double s = scale * (1. - .22 * smooth(10., 85., z));
        // Match the OpenGL depth transform in scene.vert.
        double depth = (1. - .055 / (z - .36)) / (1. - .055 / 6500.);
        Vec anchor{x / w, y / h, depth};
        Vec top = head + vertical * .275;
        double bottom = h * .5 + focal * dot(top, up) / std::max(.1, dot(top, front)) + 4. * s;
        captions.push_back({i, x, bottom, z, s, anchor});
    }
    std::sort(captions.begin(), captions.end(), [](const auto& a, const auto& b) { return a.z < b.z; });
    shader.use();
    shader.set("atlas", 0);
    shader.set("depthTex", 1);
    std::vector<RectF> placed;
    for (const auto& tag : captions) {
        int i = tag.i;
        double tw = tagWidths[i] * tag.scale * .5, th = row * tag.scale * .5;
        double x = std::clamp(tag.x - tw * .5, 2., w - tw - 2.);
        double y = std::min(tag.y, h - th - 2.);
        // Stack close pairs. Skip obscured labels in a tightly packed crowd.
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
        if (!fits)
            continue;
        placed.push_back(r);
        shader.set("origin", Vec{x / w, y / h, 0});
        shader.set("extent", Vec{tw / w, th / h, 1. - smooth(127., 180., tag.z)});
        shader.set("head", tag.head);
        shader.set("region", Vec{double(tagWidths[i]) / width, 1. / count, double(i) / count});
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
}
void Ui::screenshot(int w, int h, const fs::path& path) {
    std::vector<unsigned char> bytes(size_t(w) * h * 4);
    glReadPixels(0, 0, w, h, 0x80E1, GL_UNSIGNED_BYTE, bytes.data());
    Bitmap bitmap(w, h, -w * 4, PixelFormat32bppRGB, bytes.data() + size_t(h - 1) * w * 4);
    const CLSID png = {0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
    if (bitmap.Save(path.c_str(), &png) != Ok)
        throw std::runtime_error("Could not write PNG");
}
} // namespace skybox
