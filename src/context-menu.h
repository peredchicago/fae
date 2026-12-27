#pragma once
#include "i18n.h"
// Native context menu: one component for every right click (web pages through
// WebView2's ContextMenuRequested, tabs, the tab list, the address field),
// painted with Direct2D on the piece's colour (DESIGN.md « Menus »): 34 DIP rows with an icon, their
// shortcut in small quiet type, 1 DIP separators, and four more shapes laid out in a grid (Shape): a plate of buttons
// (Cell), a folder's tiles (Tile), the four sides of a split (Side), what plays now (Media) and a stepper (Step). The
// shell is rounded, edged and lifted by Windows (NativeUI::ConfigurePopup); before Windows 11 the window region cuts it.
//
// Track() is modal like TrackPopupMenu: it runs its own message loop and
// returns the chosen id (0 = dismissed). It opens instantly (a right click is a
// high-frequency gesture: no entrance motion), hover fills fade in 120 ms on the
// shared interaction tweens, and it closes at once. Submenus open after a short
// hover, at once from Right / Enter.
// A level taller than the screen keeps 8 DIP from its edges and scrolls inside (QA Fenêtres 2): wheel, keys, UIA Scroll.
#include <d2d1_1.h>
#include <d2d1effects.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "chrome.h"
#include "native-ui.h"
#include "attached.h"
#include "accessibility.h"
#include "viewport-scrollbar.h"   // the page's overlay bar: shown, held, hidden (a scrolling menu's bar, QA Fenêtres 2)
#include <functional>

namespace NativeChrome {
namespace ContextMenu {

// Layout glyph drawn before a label (split view block, design p-7-0 "V2"): an 18 x 14
// outline with the part the dragged site will take filled in.
enum class Glyph { None, Blank, Right, Left, Top, Bottom, StartRow, EndRow, StartColumn, EndColumn };
enum class Kind { Command, Header, Note, Section };  // Header / Note / Section: read-only rows, never focused
// How an item is laid out. Row: a line of its own. The others flow in `columns` while they follow one another:
// Cell a button of a plate (icon and label; `tall`: the icon above), Side the same with a layout glyph, Tile a folder's
// site (28 DIP image, its name under it), Button one wide plate, Media a picture, two lines and a sound button (`alt`),
// Step « − 100 % + » (`step`; the menu stays open; it continues a plate of cells).
enum class Shape { Row, Cell, Side, Tile, Button, Media, Step };
struct Item {
    int id = 0;                       // returned by Track(); 0 is never returned for an item
    std::wstring description;         // optional second line (choice menus: what the option does)
    std::wstring label, shortcut;     // label may carry '&' mnemonics ("&&" is a literal '&')
    bool enabled = true, checked = false, separator = false;
    bool danger = false;              // destructive command (#FF7B6E label); its label always says what it does
    std::wstring icon;                // optional 16 DIP glyph (assets/icons name) in a leading column, white 70%
    std::shared_ptr<const FaviconImage> image; // optional site icon in the same column (wins over `icon`)
    FolderStyle::Look look;           // #138: a favorites folder's icon and colour, in the same column (wins over `icon`; 18 DIP, plain 16)
    bool folderName = false;          // #138: a folder's name too long for the row fades over 24 DIP, never « … »
    std::wstring help;                // UI Automation help text (e.g. a bookmark's address)
    bool nameTip = false;             // QA Fenêtres 14: a favourite's row; a name cut by the row shows whole in a tooltip (a link's with `help`)
    std::vector<Item> children;       // non-empty: a submenu
    Kind kind = Kind::Command;
    Glyph glyph = Glyph::None;
    std::wstring second;              // a quieter word (50 %) after the label (homonyms: "GitHub  Issues"); header: "· affiché"
    std::vector<std::shared_ptr<const FaviconImage>> icons;  // site icons: one (16, header 14) or a group's three (12)
    bool siteIcon = false;            // reserve the icon slot even without an image (generic globe)
    std::wstring accessible;          // read by assistive tech when the row is highlighted ("À droite, Avec YouTube")
    int tag = 0;                      // caller data for the highlight callback (e.g. which tab it designates)
    Shape shape = Shape::Row; int columns = 1; bool tall = false;
    int alt = 0;                      // Media: the id its sound button returns (0: no button); `altIcon` its glyph
    std::wstring altIcon;
    float progress = -1;              // Media: 0..1 on the picture's lower edge (a download); -1 none
    std::function<std::wstring(int dir)> step;   // Step: -1, +1, or 0 (back to the default); returns the text to show
    mutable std::wstring value;       // Step: the text shown
};
// How a menu ended: the chosen id plus the gesture, so a bookmark row can open in a
// new tab (Ctrl / Shift) or ask for its own context menu (right click, Menu key).
// `keyboard`: chosen with Entrée / Espace / a mnemonic / UIA Invoke (not a pointer): the focus ring
// of whatever the choice opens follows it.
// `drag`: a row of a menu that opted in (TrackChoice's `draggable`) was dragged past the system threshold; the menu
// closed and the host now owns that drag (the button is still down). Never set for menus that did not opt in.
struct Choice { int id = 0; bool ctrl = false, shift = false, context = false, keyboard = false; int drag = 0; };
inline Item Separator() { Item item; item.separator = true; return item; }
inline Item Header(std::wstring label, std::wstring second, std::vector<std::shared_ptr<const FaviconImage>> icons, int tag = 0) {
    Item item; item.kind = Kind::Header; item.label = std::move(label); item.second = std::move(second); item.icons = std::move(icons); item.siteIcon = true; item.enabled = false; item.tag = tag; return item;
}
inline Item Note(std::wstring text, bool indent = true) { Item item; item.kind = Kind::Note; item.label = std::move(text); item.enabled = false; item.glyph = indent ? Glyph::Blank : Glyph::None; return item; }
inline Item Section(std::wstring label) { Item item; item.kind = Kind::Section; item.label = std::move(label); item.enabled = false; return item; }
inline Item Command(int id, std::wstring label, std::wstring shortcut = L"", bool enabled = true, bool checked = false) {
    Item item; item.id = id; item.label = std::move(label); item.shortcut = std::move(shortcut); item.enabled = enabled; item.checked = checked; return item;
}
// A command in a grid; the icon's name is one of src/fae-icons.h.
inline Item Cell(int id, std::wstring label, const wchar_t* icon, int columns, bool tall = false) { Item item = Command(id, std::move(label)); item.icon = icon; item.shape = Shape::Cell; item.columns = columns; item.tall = tall; return item; }
inline Item With(Item item, const wchar_t* icon) { item.icon = icon; return item; }
// Drops mnemonic markers ("&Back" -> "Back", "R&&D" -> "R&D") and reports the access key.
inline std::wstring Plain(const std::wstring& label, wchar_t* mnemonic = nullptr) {
    std::wstring out; out.reserve(label.size()); if (mnemonic) *mnemonic = 0;
    for (size_t i = 0; i < label.size(); ++i) {
        if (label[i] == L'&' && i + 1 < label.size()) {
            ++i; if (label[i] != L'&' && mnemonic && !*mnemonic) *mnemonic = static_cast<wchar_t>(towlower(label[i]));
        }
        out += label[i];
    }
    return out;
}

namespace Layout {
inline constexpr float pad = 8, padWide = 12, row = 34, separator = 17, padLeft = 10, padRight = 10, shortcutGap = 16;
inline float &rowRadius = Design::Radius::r8;
inline constexpr float radius = NativeUI::windowCornerRadius, text = 14, line = 20, trailing = 16, minWidth = 208, maxWidth = 460;
inline constexpr float submenuDelayMs = 200;
// Leading icon column (only when a row of the level has one).
inline constexpr float icon = 18, iconGap = 10, keySize = 12;
// The grid. Cells: one plate of 38 (62 `tall`) DIP buttons 1 DIP apart, 14 / 4 at the plate's corners. Sides: 62, 6 apart.
// Tiles: 72, 4 apart. Media: a 112 x 63 picture, 10 between two. A level with cells takes at least `wide`, with sides
// `sides`, with tiles `tiles`.
inline constexpr float cell = 38, tall = 62, cellGap = 1, cellIcon = 18, cellIconGap = 8, cellText = 13; inline float &plateSharp = Design::Radius::panel; inline float &plate = Design::Radius::panel;
inline constexpr float sideGap = 6, sideW = 40, sideH = 26, tile = 72, tileGap = 4, tileIcon = 28, tileText = 12, button = 34;
inline constexpr float mediaW = 112, mediaH = 63, mediaGap = 10, mediaInset = 12, part = 32, stepValue = 52;
inline constexpr float wide = 392, sides = 296, tiles = 362, section = 26;
// Described choices: title line + wrapped description, 7/8 DIP padding.
inline constexpr float describedWidth = 288, describedTop = 8, describedBottom = 9, descriptionLine = 18;
// Opening: fades in, slides 6 DIP away from its anchor and comes into focus (blur 3 DIP to 0), 180 ms ease-out.
inline constexpr float enterSlide = 6, enterBlur = 3, enterMs = 180;
// QA Fenêtres 2: a level that fits neither under nor over its anchor
// takes the side with more room, 8 DIP from the work area's edge, and scrolls inside. The favorites grid's viewport
// (sidebar.h): a 32 DIP canvas fade at the bottom while more is below, and at the top once scrolled (in
// 120 ms, the hover tween); its 3 DIP #FFFFFF33 bar radius 2, here 3 from the right edge and 4 from the ends, as tall as
// view x view / content, shown while and just after a scroll (the page's overlay bar: 100 ms in, 800 ms held, 200 ms out).
// The rows then end 4 before the bar (right margin 10). The wheel glides 160 ms (the drawers' scroll), at once with
// reduced motion (the fades stay).
inline constexpr float screenMargin = 8, scrollFade = Sidebar::Complete::fade, barWidth = Sidebar::Complete::barWidth, barRight = 3,
                       barEnd = Sidebar::Complete::barInset, barRadius = 2, barAlpha = Sidebar::Complete::barAlpha, scrollRight = 12;
inline constexpr int fadeInMs = 120;
// Split block (design "V2"): 28 DIP header and reason rows in 13 DIP text, glyph 18 x 14 then 10 DIP to the label.
inline constexpr float header = 28, small = 12, glyphW = 18, glyphH = 14, glyphGap = 10, headerIcon = 14, miniIcon = 12, headerGap = 8;
// Glyph ink, opaque grey on the #171717 menu (#8A8A8A outline and fill, the same on
// the highlighted row). Disabled keeps the former 32 % white over #171717 (0x61).
inline constexpr unsigned glyphInk = 0x8A, glyphInkDisabled = 0x61;
}
// CLSID_D2D1GaussianBlur (d2d1effects.h declares it extern; dxguid is not linked).
inline constexpr GUID BlurEffect{0x1feb6d69, 0x2fe6, 0x4ac9, {0x8c, 0x58, 0x1d, 0x7f, 0x93, 0xe7, 0xa6, 0xa5}};

// 18 x 14, radius 2, 1.5 DIP inset outline, the destination half (or a 6 DIP end) filled.
// One opaque ink for the outline and the fill (user clean-up for c-bu5dzt):
// the fill overlaps the outline on three sides, so a translucent ink doubled its alpha there.
inline void PaintLayoutGlyph(ID2D1RenderTarget* t, ID2D1SolidColorBrush* brush, Glyph g, float x, float cy, bool enabled) {
    if (g == Glyph::None || g == Glyph::Blank) return;
    const float ink = (enabled ? Layout::glyphInk : Layout::glyphInkDisabled) / 255.f;
    brush->SetColor(Design::Tone(ink, 1));
    const D2D1_RECT_F box{x, cy - Layout::glyphH / 2, x + Layout::glyphW, cy + Layout::glyphH / 2};
    t->DrawRoundedRectangle(NativeUI::Rounded({box.left + .75f, box.top + .75f, box.right - .75f, box.bottom - .75f}, 1.25f, 1.25f), brush, 1.5f);
    const float w = Layout::glyphW, h = Layout::glyphH; D2D1_RECT_F fill = box;
    switch (g) {
    case Glyph::Right: fill.left = box.right - w / 2; break;
    case Glyph::Left: fill.right = box.left + w / 2; break;
    case Glyph::Top: fill.bottom = box.top + h / 2; break;
    case Glyph::Bottom: fill.top = box.bottom - h / 2; break;
    case Glyph::StartRow: fill.right = box.left + 6; break;
    case Glyph::EndRow: fill.left = box.right - 6; break;
    case Glyph::StartColumn: fill.bottom = box.top + 5; break;
    case Glyph::EndColumn: fill.top = box.bottom - 5; break;
    default: break;
    }
    t->PushAxisAlignedClip(box, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    t->FillRoundedRectangle(NativeUI::Rounded(fill, 2, 2), brush); t->PopAxisAlignedClip();
}

class Menu {
    struct Level {
        HWND hwnd = nullptr; Chrome chrome; Motion::State motion;
        const std::vector<Item>* items = nullptr;
        std::vector<float> tops, heights; std::vector<D2D1_RECT_F> boxes;   // each item where it is laid out (content DIP); tops / heights are its top and height
        std::vector<std::vector<std::wstring>> descriptions; // wrapped lines
        float pad = Layout::pad, x = -1;   // the shell's inset; the pointer (DIP) over an item with parts, -1 none
        float width = Layout::minWidth, height = 0;
        int hover = -1, pressed = -1, child = -1; // child: index whose submenu is open
        bool keyboard = false;
        UINT dpi = 96;
        // Opening motion: final window position and the direction it arrives from.
        bool entering = false; Motion::Time opened{}; POINT final{}; int fromX = 0, fromY = 0;
        ID2D1Effect* blur = nullptr;
        bool icons = false;               // the level reserves the icon column
        Accessibility::Bridge uia;        // Menu + MenuItem tree for screen readers
        int announced = -2;               // last row reported as focused
        // QA Fenêtres 2: `view` DIP of the `height` are shown (the same unless it scrolls); the content's offset, its fades, its bar.
        float view = 0; Downloads::Lane scroll; Motion::Tween topFade, bottomFade, bar;
        bool Scrolls() const { return view + .5f < height; }
        float MaxScroll() const { return std::max(0.f, height - view); }
        float Offset() const { return Scrolls() ? std::clamp(scroll.Value(Motion::Now()), 0.f, MaxScroll()) : 0.f; }
    };
    HINSTANCE instance_ = nullptr; HWND owner_ = nullptr; std::wstring root_;
    const Item* highlighted_ = nullptr;
    std::vector<std::unique_ptr<Level>> levels_; int depth_ = 0; // open levels
    int result_ = 0; bool done_ = false, reduced_ = false; Choice choice_; bool keyedChoice_ = false;
    float atLeast_ = 0;   // DIP: the control a right-aligned list drops from
    bool outside_ = false; HWND outsideOn_ = nullptr;   // the last Track() was dismissed by a press or an activation elsewhere (on that window; null: another app)
    int tipLevel_ = -1;                   // QA Fenêtres 14: the level whose row's name tooltip is shown (-1 none)
    std::function<bool(int)> draggable_; POINT pressAt_{}; int drag_ = 0;   // opt-in row drag (bookmark menus only)   // the input that drives the current pick (keyboard vs pointer)
    std::function<void(int)> background_; // middle click on a row: open in the background, menu stays
    bool contextRows_ = false;            // right click on a row returns it with context = true
    static constexpr UINT InvokeMessage = WM_APP + 40; // UIA actions are posted, never run inside the provider call
    static constexpr UINT ScrollMessage = WM_APP + 41; // UIA Scroll / ScrollItem (QA Fenêtres 2), posted the same way
    static constexpr UINT_PTR FrameTimer = 1, SubmenuTimer = 2, BarTimer = 3;

    static bool Selectable(const Item& item) { return !item.separator && item.enabled && item.kind == Kind::Command; }
    // QA Fenêtres 14: whether a row's name overflows the box Paint gives it
    // (cut with « … », a folder's faded). The same arithmetic as PaintContent.
    bool NameCut(Level& l, size_t i) {
        const Item& item = (*l.items)[i]; if (item.separator || item.kind != Kind::Command || item.label.empty()) return false;
        if (item.shape == Shape::Tile) return l.chrome.TextWidth(Plain(item.label), Layout::tileText) > l.boxes[i].right - l.boxes[i].left - 7.5f;
        const float right = RowRight(l); float tail = right - Layout::padRight;
        if (!item.children.empty() || item.checked) tail -= Layout::trailing + Layout::shortcutGap;
        if (!item.shortcut.empty()) tail -= KeysWidth(l, item.shortcut) + Layout::shortcutGap;
        float textLeft = l.pad + Layout::padLeft + (l.icons ? Layout::icon + Layout::iconGap : 0.f);
        if (item.glyph != Glyph::None || item.siteIcon || !item.icons.empty()) textLeft += Lead(item);
        const float labelRight = std::max(textLeft + 8, std::min(tail + Layout::shortcutGap - 8, right - Layout::padRight));
        return l.chrome.TextWidth(Plain(item.label), Layout::text) > labelRight - textLeft + .5f;
    }
    // The highlighted row's name tooltip (host-drawn), or none: only a nameTip row whose name is cut. The target is the
    // menu's width at the row's height where it comes to rest (screen px): the host places the tip beside the menu.
    void NameTip(int index, int row) {
        if (!onNameTip || index < 0 || index >= depth_) return;
        Level& l = *levels_[index];
        const bool show = row >= 0 && row < static_cast<int>(l.items->size()) && (*l.items)[row].nameTip && (*l.items)[row].enabled && NameCut(l, static_cast<size_t>(row));
        if (!show) { if (tipLevel_ == index) HideNameTip(); return; }
        const Item& item = (*l.items)[row]; std::wstring name = Plain(item.label); name.erase(0, std::min(name.size(), name.find_first_not_of(L' ')));   // « Déplacer vers » indents with spaces
        const float off = l.Scrolls() ? std::clamp(l.scroll.Target(), 0.f, l.MaxScroll()) : 0.f;
        RECT w{}; GetWindowRect(l.hwnd, &w); OffsetRect(&w, l.final.x - w.left, l.final.y - w.top);   // its resting place, even mid-entrance
        const RECT r{w.left, w.top + Px(l, l.tops[row] - off), w.right, w.top + Px(l, l.tops[row] - off + l.heights[row])};
        tipLevel_ = index; onNameTip(r, name, item.folderName ? std::wstring() : item.help, l.keyboard);
    }
    void HideNameTip() { if (tipLevel_ < 0) return; tipLevel_ = -1; if (onNameTip) onNameTip(RECT{}, L"", L"", false); }
    Level* LevelOf(HWND hwnd) { for (int i = 0; i < depth_; ++i) if (levels_[i]->hwnd == hwnd) return levels_[i].get(); return nullptr; }
    int IndexOf(HWND hwnd) const { for (int i = 0; i < depth_; ++i) if (levels_[i]->hwnd == hwnd) return i; return -1; }
    float Scale(const Level& l) const { return l.dpi / 96.f; }
    int Px(const Level& l, float dip) const { return static_cast<int>(std::lround(dip * Scale(l))); }
    // ---- QA Fenêtres 2: a level taller than the screen scrolls ---------------------------------------------------
    // The rows' right edge: the shell's inset, 12 while a bar may show.
    float RowRight(const Level& l) const { return l.width - (l.Scrolls() ? Layout::scrollRight : l.pad); }
    static bool Animating(const Level& l, Motion::Time now) { return l.scroll.Moving(now) || l.topFade.Moving(now) || l.bottomFade.Moving(now) || l.bar.Moving(now); }
    // The content to `target` (clamped), from where it is on screen; the bar shows, then leaves after the hold. A submenu
    // stands by its row: it closes when that row moves.
    void ScrollTo(int index, float target) {
        Level& l = *levels_[index]; if (!l.Scrolls()) return;
        target = std::clamp(target, 0.f, l.MaxScroll()); if (target == l.scroll.Target()) return;
        const auto now = Motion::Now(); const auto glide = reduced_ ? Motion::Milliseconds(0) : Downloads::DrawerMotion::scroll;
        l.scroll.Set(target, now, Motion::Milliseconds(0), glide);
        l.topFade.Set(target > .5f ? 1.f : 0.f, now, Motion::Milliseconds(Layout::fadeInMs), false, Motion::Curve::EaseOut);
        l.bottomFade.Set(target < l.MaxScroll() - .5f ? 1.f : 0.f, now, Motion::Milliseconds(Layout::fadeInMs), false, Motion::Curve::EaseOut);
        l.bar.Set(1, now, Motion::Milliseconds(Scrollbar::fadeInMs));
        SetTimer(l.hwnd, BarTimer, static_cast<UINT>(glide.count() + Scrollbar::holdMs), nullptr);
        if (index + 1 < depth_) CloseFrom(index + 1);
        if (tipLevel_ == index) NameTip(index, l.hover);
        Invalidate(l);
    }
    // The keyboard's row stays whole inside the fades (the first and the last reach the edges).
    void KeepInView(int index, int row) {
        Level& l = *levels_[index]; if (!l.Scrolls() || row < 0 || row >= static_cast<int>(l.tops.size())) return;
        const float s = l.scroll.Target(), top = l.tops[row], bottom = top + l.heights[row];
        if (top < s + Layout::scrollFade) ScrollTo(index, top - Layout::scrollFade);
        else if (bottom > s + l.view - Layout::scrollFade) ScrollTo(index, bottom + Layout::scrollFade - l.view);
    }
    // The wheel over a level (else the deepest open one): the system's lines per notch, one row each.
    void Wheel(int delta, POINT screen) {
        int index = depth_ - 1;
        for (int i = depth_ - 1; i >= 0; --i) { RECT r{}; GetWindowRect(levels_[i]->hwnd, &r); if (PtInRect(&r, screen)) { index = i; break; } }
        if (index < 0 || !levels_[index]->Scrolls()) return;
        Level& l = *levels_[index]; UINT lines = 3; SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
        const float step = lines == WHEEL_PAGESCROLL ? l.view : lines * Layout::row;
        ScrollTo(index, l.scroll.Target() - delta / static_cast<float>(WHEEL_DELTA) * step);
    }
    // The pointer stays still while the rows glide under it: the highlight follows it (never the keyboard's).
    void FollowPointer(int index) {
        Level& l = *levels_[index]; if (l.keyboard || ignorePointer) return;
        POINT p{}; GetCursorPos(&p); RECT r{}; GetWindowRect(l.hwnd, &r); if (!PtInRect(&r, p)) return;
        PointerMove(index, (p.x - r.left) / Scale(l), (p.y - r.top) / Scale(l));
    }
    // Page préc. / Page suiv.: the selectable row a menu's height away (the last one short of it, else the next one).
    void Page(int index, int dir) {
        Level& l = *levels_[index]; const int n = static_cast<int>(l.items->size()); if (!n) return;
        if (l.hover < 0) { Move(index, dir, true); return; }
        const float goal = l.tops[l.hover] + dir * l.view; int best = -1;
        for (int i = l.hover + dir; i >= 0 && i < n; i += dir) {
            if (!Selectable((*l.items)[i])) continue;
            if (dir > 0 ? l.tops[i] > goal : l.tops[i] < goal) { if (best < 0) best = i; break; }
            best = i;
        }
        if (best >= 0) SetHover(index, best, true);
    }
    // The menu's canvas from `from` (opaque) to `to` (clear), at `alpha`.
    void Fade(Level& l, float from, float to, float alpha) {
        auto* t = l.chrome.RenderTarget(); const float c = Design::Surface::menu; ID2D1GradientStopCollection* stops = nullptr; ID2D1LinearGradientBrush* g = nullptr;
        const D2D1_GRADIENT_STOP stop[] = {{0, Design::Tone(c, alpha)}, {1, Design::Tone(c, 0)}};
        if (SUCCEEDED(t->CreateGradientStopCollection(stop, 2, &stops)) && SUCCEEDED(t->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({0, from}, {0, to}), stops, &g)))
            t->FillRectangle(D2D1::RectF(0, std::min(from, to), l.width, std::max(from, to)), g);
        if (g) g->Release();
        if (stops) stops->Release();
    }
    void PaintScroll(Level& l, Motion::Time now, float off) {
        const float top = l.topFade.Value(now), bottom = l.bottomFade.Value(now), bar = l.bar.Value(now);
        if (top > 0) Fade(l, 0, Layout::scrollFade, top);
        if (bottom > 0) Fade(l, l.view, l.view - Layout::scrollFade, bottom);
        if (bar <= 0) return;
        const float track = l.view - 2 * Layout::barEnd, h = std::min(track, l.view * l.view / l.height), y = Layout::barEnd + (track - h) * (off / std::max(1.f, l.MaxScroll()));
        auto* brush = l.chrome.SolidBrush(); brush->SetColor(Design::Tone(1, Layout::barAlpha * bar));
        l.chrome.RenderTarget()->FillRoundedRectangle(NativeUI::Rounded({l.width - Layout::barRight - Layout::barWidth, y, l.width - Layout::barRight, y + h}, Layout::barRadius, Layout::barRadius), l.chrome.SolidBrush());
    }

    Level& Ensure(int index) {
        while (static_cast<int>(levels_.size()) <= index) {
            auto level = std::make_unique<Level>();
            level->hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_LAYERED, L"FaeContextMenu", L"", WS_POPUP, 0, 0, 1, 1, owner_, nullptr, instance_, this);
            if (level->hwnd) {
                SetLayeredWindowAttributes(level->hwnd, 0, 255, LWA_ALPHA); // whole-window alpha for the opening fade
                NativeUI::ConfigurePopup(level->hwnd, Layout::radius);
                level->motion.EnablePolish(); level->chrome.SetMotion(&level->motion); level->chrome.textCacheLimit = 192;
                level->chrome.Init(level->hwnd, root_);
                Attach(*level, static_cast<int>(levels_.size()));
            }
            levels_.push_back(std::move(level));
        }
        return *levels_[index];
    }
    // A key name in lower case, with the engine's arrow wording dropped: « Flèche gauche »,
    // « Flèche vers la gauche », « Left Arrow », « Arrow Left » -> « gauche » / « left ».
    // Any other multi-word name (« Page down ») comes back whole, so it never reads as an arrow.
    static std::wstring ArrowWord(const std::wstring& key) {
        std::wstring low = key; for (auto& ch : low) ch = static_cast<wchar_t>(towlower(ch));
        std::vector<std::wstring> words; std::wstring word; bool arrow = false;
        for (size_t i = 0; i <= low.size(); ++i) {
            if (i < low.size() && low[i] != L' ') { word += low[i]; continue; }
            if (word == L"flèche" || word == L"fleche" || word == L"arrow") arrow = true;   // i18n-exempt: engine key names parsed, never shown
            else if (!word.empty() && !(arrow && (word == L"vers" || word == L"la" || word == L"le"))) words.push_back(word);
            word.clear();
        }
        return arrow && words.size() == 1 ? words[0] : low;
    }
    // "Ctrl+Maj+T" -> {Ctrl, Maj, T}; the engine's arrow names become arrows.
    static std::vector<std::wstring> Keys(const std::wstring& shortcut) {
        std::vector<std::wstring> keys; size_t start = 0;
        while (start <= shortcut.size()) {
            size_t plus = shortcut.find(L'+', start);
            if (plus == start && plus + 1 == shortcut.size()) plus = std::wstring::npos; // a literal "+" key
            std::wstring key = shortcut.substr(start, plus == std::wstring::npos ? std::wstring::npos : plus - start);
            std::wstring low = ArrowWord(key);
            if (low == L"left" || low == L"arrowleft" || low == L"gauche") key = L"\u2190";
            else if (low == L"right" || low == L"arrowright" || low == L"droite") key = L"\u2192";
            else if (low == L"up" || low == L"arrowup" || low == L"haut") key = L"\u2191";
            else if (low == L"down" || low == L"arrowdown" || low == L"bas") key = L"\u2193";
            else if (low == L"shift" || low == L"maj") key = TR(key_shift);   // the cap reads in the interface language
            if (!key.empty()) keys.push_back(key);
            if (plus == std::wstring::npos) break;
            start = plus + 1;
        }
        return keys;
    }
    // « Ctrl+Maj+T » in small quiet type at the row's end; returns its left edge.
    static std::wstring KeyText(const std::wstring& shortcut) { std::wstring out; for (const auto& key : Keys(shortcut)) out += (out.empty() ? L"" : L"+") + key; return out; }
    float KeysWidth(Level& l, const std::wstring& shortcut) { return std::ceil(l.chrome.TextWidth(KeyText(shortcut), Layout::keySize)); }
    float DrawKeys(Level& l, const std::wstring& shortcut, float right, float cy, float dim) {
        const float x = right - KeysWidth(l, shortcut); l.chrome.Text(KeyText(shortcut), {x, cy - Layout::line / 2, right + 1, cy + Layout::line / 2}, Layout::keySize, Design::Text::muted * dim); return x;
    }
    // Balanced wrap (CSS text-wrap: balance): the greedy line count at the narrowest width keeping it.
    std::vector<std::wstring> Wrap(Level& l, const std::wstring& text, float width) {
        auto lines = Greedy(l, text, width);
        if (lines.size() < 2) return lines;
        float lo = width / lines.size(), hi = width;
        for (int k = 0; k < 10 && hi - lo > .5f; ++k) { const float mid = (lo + hi) / 2; if (Greedy(l, text, mid).size() == lines.size()) hi = mid; else lo = mid; }
        return Greedy(l, text, hi);
    }
    std::vector<std::wstring> Greedy(Level& l, const std::wstring& text, float width) {
        std::vector<std::wstring> lines; std::wstring line, word;
        auto flush = [&] { if (!line.empty()) lines.push_back(line); line.clear(); };
        for (size_t i = 0; i <= text.size(); ++i) {
            if (i < text.size() && text[i] != L' ') { word += text[i]; continue; }
            if (word.empty()) continue;
            const std::wstring candidate = line.empty() ? word : line + L" " + word;
            if (!line.empty() && l.chrome.TextWidth(candidate, Layout::text) > width) { flush(); line = word; } else line = candidate;
            word.clear();
        }
        flush(); return lines;
    }
    // Content-driven width: the widest ROW, each row being its own label plus its own trailing parts,
    // exactly as Paint lays it out (glyph: trailing + gap; shortcut: keys + gap). A long label without a
    // shortcut and a short one with a shortcut never add up (they did: ~395 DIP menus for ~270 of content).
    // A menu with described choices takes the fixed design width and wraps descriptions.
    void Measure(Level& l) {
        bool described = false; l.icons = false; float least = Layout::minWidth; l.pad = Layout::pad;
        for (const auto& item : *l.items) {
            if (item.shape == Shape::Row && !item.separator) l.icons = l.icons || !item.icon.empty() || item.image != nullptr || item.look.styled;
            if (item.shape == Shape::Media || item.shape == Shape::Step || (item.shape == Shape::Cell && item.columns > 1)) { least = std::max(least, Layout::wide); l.pad = Layout::padWide; }
            if (item.shape == Shape::Tile) { least = std::max(least, Layout::tiles); l.pad = Layout::padWide; }
            if (item.shape == Shape::Side) least = std::max(least, Layout::sides);
        }
        float need = 0;
        for (const auto& item : *l.items) {
            if (item.separator) continue;
            if (item.shape != Shape::Row) {   // a cell never cuts its label
                if (item.shape == Shape::Cell) { const float label = l.chrome.TextWidth(Plain(item.label), Layout::cellText, true); need = std::max(need, item.columns * (std::max(label, item.tall ? 0 : label + Layout::cellIcon + Layout::cellIconGap) + 16) - 2 * Layout::padLeft); }
                continue;
            }
            const float size = item.kind == Kind::Command ? Layout::text : Layout::small;
            float w = l.chrome.TextWidth(Plain(item.label), size) + Lead(item);
            if (!item.second.empty()) w += l.chrome.TextWidth(L"  " + item.second, Layout::small);
            if (l.icons && item.kind == Kind::Command) w += Layout::icon + Layout::iconGap;
            if (item.checked || !item.children.empty()) w += Layout::trailing + Layout::shortcutGap;
            if (!item.shortcut.empty()) w += KeysWidth(l, item.shortcut) + Layout::shortcutGap;
            need = std::max(need, w);
            described = described || !item.description.empty();
        }
        l.width = std::clamp(std::ceil(2 * l.pad + Layout::padLeft + need + Layout::padRight), least, std::max(least, Layout::maxWidth));
        if (!levels_.empty() && &l == levels_.front().get()) l.width = std::max(l.width, atLeast_);   // a list covers the whole row it opens from
        if (described) l.width = std::max(l.width, Layout::describedWidth);
        l.descriptions.clear();
        const float textWidth = l.width - 2 * l.pad - Layout::padLeft - Layout::padRight - Layout::trailing - 10;
        for (const auto& item : *l.items) l.descriptions.push_back(item.shape != Shape::Row || item.description.empty() ? std::vector<std::wstring>{} : Wrap(l, item.description, textWidth));
        l.height = l.view = 0; Place(l); l.view = l.height;   // (not scrolled yet: the whole width)
    }
    static float GapOf(const Item& item) { return item.shape == Shape::Side ? Layout::sideGap : item.shape == Shape::Tile ? Layout::tileGap : item.shape == Shape::Media ? Layout::mediaGap : Layout::cellGap; }
    static bool Plate(const Item& item) { return !item.separator && (item.shape == Shape::Cell || item.shape == Shape::Step); }
    // Every item's box, for the level's width (again when a scroll bar narrows the rows).
    void Place(Level& l) {
        l.tops.clear(); l.heights.clear(); l.boxes.clear();
        const float left = l.pad, right = RowRight(l); float y = l.pad; int column = 0; const Item* before = nullptr;
        for (size_t i = 0; i < l.items->size(); ++i) {
            const Item& item = (*l.items)[i]; const auto& lines = l.descriptions[i];
            const float h = item.separator ? Layout::separator : item.kind == Kind::Section ? Layout::section : item.kind != Kind::Command ? Layout::header
                : item.shape == Shape::Cell ? (item.tall ? Layout::tall : Layout::cell) : item.shape == Shape::Side ? Layout::tall : item.shape == Shape::Tile ? Layout::tile
                : item.shape == Shape::Button ? Layout::button : item.shape == Shape::Media ? Layout::mediaH : item.shape == Shape::Step ? Layout::cell
                : lines.empty() ? Layout::row : Layout::describedTop + Layout::line + 1 + lines.size() * Layout::descriptionLine + Layout::describedBottom;
            if (item.kind == Kind::Section && before && !before->separator) y += 14;
            const bool grid = !item.separator && item.shape != Shape::Row, flows = grid && before && !before->separator && (before->shape == item.shape || (Plate(*before) && Plate(item)));
            const int columns = grid ? std::max(1, item.columns) : 1; const float gap = GapOf(item);
            if (flows && columns > 1 && before->columns == columns && column + 1 < columns) { ++column; y = l.tops.back(); }
            else { column = 0; if (flows) y += gap; else if (item.shape == Shape::Button) y += Layout::pad; }
            const float w = (right - left - gap * (columns - 1)) / columns, x = left + column * (w + gap);
            l.tops.push_back(y); l.heights.push_back(h); l.boxes.push_back({x, y, x + w, y + h}); y += h; before = &item;
        }
        l.height = y + l.pad;
    }
    static RECT WorkArea(POINT p) { MONITORINFO info{sizeof(info)}; GetMonitorInfoW(MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST), &info); return info.rcWork; }
    // Opens `items` as level `index`. at: screen point for the top-left corner;
    // flipX: the x the menu ends at when it must open leftward instead.
    void Open(int index, const std::vector<Item>& items, POINT at, int flipX, int flipY, bool activate, bool fromRight = false) {
        Level& l = Ensure(index); if (!l.hwnd) return;
        l.items = &items; l.hover = l.pressed = l.child = -1; l.keyboard = false; l.motion.ClearInteractions(); l.motion.SetReducedMotion(reduced_);
        l.dpi = GetDpiForWindow(owner_); Measure(l);
        const bool hung = std::exchange(attach, false) && index == 0;
        const int w = Px(l, l.width), full = Px(l, l.height); const RECT work = WorkArea(at);
        int x = fromRight ? at.x - w : at.x, y = at.y, h = full;
        if (x + w > work.right) x = std::max<int>(work.left, flipX - w);
        else if (index == 0 && flipX > at.x) {   // under a button: it ends on the button's right rather than hang out of the window (« » » at the end of the bookmarks bar)
            RECT win{}; if (GetWindowRect(owner_, &win) && x + w > win.right && flipX <= win.right && flipX - w >= win.left) x = flipX - w;
        }
        const int over = std::min<int>(flipY, work.bottom);
        if (y + h > work.bottom) {
            if (over - h >= work.top) y = over - h;   // flipped over its anchor
            else {   // QA Fenêtres 2: fits on neither side: the side with more room, 8 DIP from the screen's edge, scrolling
                const int margin = Px(l, Layout::screenMargin), below = work.bottom - margin - at.y, above = over - (work.top + margin);
                if (below >= above) h = std::max(below, 1);
                else { h = std::max(above, 1); y = over - h; }
            }
        }
        x = std::max<int>(x, work.left); y = std::max<int>(y, work.top);
        l.view = h == full ? l.height : h / Scale(l); if (l.Scrolls()) { const float view = l.view; Place(l); l.view = view; }
        l.scroll.Snap(0); l.topFade.Snap(0); l.bottomFade.Snap(l.Scrolls() ? 1.f : 0.f); l.bar.Snap(0); KillTimer(l.hwnd, BarTimer);
        // It arrives from its anchor: downward under it, upward when flipped above, sideways for a submenu.
        l.final = {x, y}; l.fromX = index > 0 ? (x < at.x ? 1 : -1) : 0; l.fromY = index > 0 ? 0 : (y < at.y ? 1 : -1);
        l.entering = !reduced_; l.opened = Motion::Now();
        if (const bool now = hung && y == at.y; now != NativeUI::Attached::Is(l.hwnd)) { NativeUI::Attached::Set(l.hwnd, false); NativeUI::ConfigurePopup(l.hwnd, now ? 0 : Layout::radius); if (now) NativeUI::Attached::Set(l.hwnd); }
        SetWindowPos(l.hwnd, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE);
        Step(l, l.opened);
        l.chrome.Resize();
        depth_ = index + 1;
        if (index == 0 && onPlaced) onPlaced({x, y, x + w, y + h});
        // Never seen before its own image is drawn (confirmed on the test server: with reduced motion —
        // opacity 255 at once — the reused window showed the previous menu's image for a frame, 2 openings in 30): shown at
        // opacity 0, painted, then given its opacity (255 with reduced motion, the entrance's first value otherwise).
        // Its new image reaches the compositor one composition later (measured: still the old one in 3 of 30 openings when
        // the opacity came right after the paint): with reduced motion (opacity at once) it waits for that composition.
        SetLayeredWindowAttributes(l.hwnd, 0, 0, LWA_ALPHA); NativeUI::Attached::Alpha(l.hwnd, 0);
        ShowWindow(l.hwnd, activate ? SW_SHOW : SW_SHOWNOACTIVATE);
        Paint(l); ValidateRect(l.hwnd, nullptr);
        if (!l.entering) DwmFlush();
        Step(l, l.opened);
        if (l.entering) SetTimer(l.hwnd, FrameTimer, 10, nullptr);
        if (activate) { SetForegroundWindow(l.hwnd); SetFocus(l.hwnd); }
        l.announced = -2;
        if (l.uia.Listening()) { l.uia.ChildrenChanged(MenuKey); l.uia.Raise(MenuKey, UIA_MenuOpenedEventId); }
    }
    void CloseFrom(int index) {
        if (tipLevel_ >= index) HideNameTip();
        for (int i = index; i < depth_; ++i) { if (levels_[i]->uia.Listening()) levels_[i]->uia.Raise(MenuKey, UIA_MenuClosedEventId); KillTimer(levels_[i]->hwnd, FrameTimer); KillTimer(levels_[i]->hwnd, SubmenuTimer); KillTimer(levels_[i]->hwnd, BarTimer); ShowWindow(levels_[i]->hwnd, SW_HIDE); levels_[i]->entering = false; }
        if (index < depth_) depth_ = index;
        if (index > 0 && index - 1 < depth_) { levels_[index - 1]->child = -1; Invalidate(*levels_[index - 1]); }
        Highlight();
    }
    void OpenChild(int index) {
        Level& l = *levels_[index]; const int i = l.hover;
        if (i < 0 || (*l.items)[i].children.empty() || !(*l.items)[i].enabled) return;
        if (l.child == i && depth_ > index + 1) return;
        CloseFrom(index + 1); l.child = i;
        RECT r; GetWindowRect(l.hwnd, &r); OffsetRect(&r, l.final.x - r.left, l.final.y - r.top); // its resting place, even mid-entrance
        const float rowTop = l.tops[i] - l.Offset();   // where the row is now (a scrolled level)
        const bool tile = (*l.items)[i].shape != Shape::Row; const auto& box = l.boxes[i];   // a tile's list drops under it
        const POINT at = tile ? POINT{r.left + Px(l, box.left), r.top + Px(l, rowTop + l.heights[i])} : POINT{r.right - Px(l, Layout::pad / 2), r.top + Px(l, rowTop) - Px(l, Layout::pad)};
        Open(index + 1, (*l.items)[i].children, at, r.left + Px(l, tile ? box.right : Layout::pad / 2), r.top + Px(l, tile ? rowTop : rowTop + l.heights[i] + Layout::pad), false);
        Invalidate(l);
    }
    void Back(int index) { const int row = levels_[index - 1]->child; CloseFrom(index); if (row >= 0) SetHover(index - 1, row, true); }
    void Finish(int id) { result_ = id; choice_.id = id; choice_.keyboard = id && keyedChoice_; done_ = true; PostMessageW(owner_, WM_NULL, 0, 0); }
    void Activate(int index, int i, bool ctrl = false, bool shift = false, bool context = false) {
        Level& l = *levels_[index]; if (i < 0 || i >= static_cast<int>(l.items->size())) return;
        const Item& item = (*l.items)[i]; if (!Selectable(item) && !(context && item.separator)) return;
        if (context && (!contextRows_ || !item.id)) return;
        if (!item.children.empty() && !context) { l.hover = i; OpenChild(index); if (depth_ > index + 1) Move(index + 1, 1, true); return; }
        if (item.shape == Shape::Step) { if (!context) Step(index, i, 0); return; }
        choice_ = {}; choice_.ctrl = ctrl; choice_.shift = shift; choice_.context = context;
        Finish(item.id);
    }
    void Step(int index, int i, int dir) {
        Level& l = *levels_[index]; const Item& item = (*l.items)[i]; if (item.shape != Shape::Step || !item.step) return;
        item.value = item.step(dir); if (l.uia.Listening()) l.uia.Notify(RowKey(i), (item.label + L" " + item.value).c_str(), L"MenuStep"); Invalidate(l);
    }
    // The part of an item under x: -1 / +1 the stepper's ends, 1 the sound button, 0 the item itself.
    static int PartAt(const Item& item, const D2D1_RECT_F& box, float x) {
        if (item.shape == Shape::Step) return x >= box.right - 4 - Layout::part ? 1 : x >= box.right - 4 - 2 * Layout::part - Layout::stepValue && x < box.right - 4 - Layout::part - Layout::stepValue ? -1 : 0;
        return item.shape == Shape::Media && item.alt && x >= box.right - Layout::part - 4 ? 1 : 0;
    }
    void SetHover(int index, int i, bool keyboard) {
        Level& l = *levels_[index]; l.keyboard = keyboard;
        if (l.hover == i) return;
        l.hover = i;
        if (keyboard) KeepInView(index, i);
        NameTip(index, i); Interact(l); Highlight();
        if (keyboard && i >= 0 && l.uia.Listening() && l.announced != i) { l.announced = i; l.uia.Raise(RowKey(i), UIA_AutomationFocusChangedEventId); }
        // Hovering another row of a parent closes its open submenu after the same delay.
        KillTimer(l.hwnd, SubmenuTimer);
        if (!keyboard && (i != l.child)) SetTimer(l.hwnd, SubmenuTimer, static_cast<UINT>(Layout::submenuDelayMs), nullptr);
    }
    // The row fill is the hover tween alone (pointer over the row, or keyboard focus): an open
    // branch never holds it. Leaving the row retargets the tween from its current value at once,
    // even mid-entrance of the submenu, which stays open for the trajectory (SubmenuTimer).
    static float RowFill(const Motion::InteractionVisual& v) { return v.hover; }
    void PointerMove(int index, float x, float y) {
        Level& l = *levels_[index]; const int row = HitRow(l, x, y + l.Offset());   // window DIP -> content (a scrolled level)
        const auto part = [&](float at) { return row >= 0 && at >= 0 ? PartAt((*l.items)[row], l.boxes[row], at) : 0; };
        const bool parts = part(x) != part(l.x) || (l.x < 0) != (x < 0); l.x = x; if (parts && row == l.hover) Invalidate(l);
        SetHover(index, row >= 0 && !(*l.items)[row].enabled ? -1 : row, false);
    }
    // Leaving a level (to its submenu, another level or outside) drops the pointer hover; the
    // submenu stays open. Keyboard focus is not the pointer's to clear.
    void PointerLeave(int index) { Level& l = *levels_[index]; l.x = -1; if (!l.keyboard) SetHover(index, -1, false); }
    void Interact(Level& l) {
        l.motion.SetInteraction(l.hover + 1, l.pressed >= 0 && l.pressed == l.hover ? l.pressed + 1 : 0, Motion::Now());
        Invalidate(l);
    }
    void Move(int index, int step, bool fromStart = false) {
        Level& l = *levels_[index]; const int n = static_cast<int>(l.items->size()); if (!n) return;
        int i = fromStart ? (step > 0 ? -1 : n) : l.hover;
        for (int k = 0; k < n; ++k) { i = (i + step + n) % n; if (Selectable((*l.items)[i])) { SetHover(index, i, true); return; } }
    }
    // Up / down: the nearest item of the next line (the same column in a grid), around the ends.
    void MoveLine(int index, int step) {
        Level& l = *levels_[index]; const int n = static_cast<int>(l.items->size()); if (l.hover < 0) { Move(index, step, true); return; }
        const float cx = (l.boxes[l.hover].left + l.boxes[l.hover].right) / 2; int best = -1;
        auto look = [&](bool wrapped) { for (int i = 0; i < n; ++i) { if (!Selectable((*l.items)[i])) continue; const float away = (l.tops[i] - l.tops[l.hover]) * step; if (!wrapped && away < .5f) continue;
            if (best < 0) { best = i; continue; } const float a = l.tops[i] * step, b = l.tops[best] * step; const auto off = [&](int k) { return std::abs((l.boxes[k].left + l.boxes[k].right) / 2 - cx); };
            if (a < b - .5f || (a < b + .5f && off(i) < off(best) - .5f)) best = i; } };
        look(false); if (best < 0) look(true);
        if (best >= 0) SetHover(index, best, true);
    }
    // Left / right inside a line of the grid; false at its end.
    bool MoveAcross(int index, int step) {
        Level& l = *levels_[index]; if (l.hover < 0) return false;
        for (int i = l.hover + step; i >= 0 && i < static_cast<int>(l.items->size()) && std::abs(l.tops[i] - l.tops[l.hover]) < .5f; i += step) if (Selectable((*l.items)[i])) { SetHover(index, i, true); return true; }
        return false;
    }
    int HitRow(const Level& l, float x, float y) const {
        for (size_t i = 0; i < l.tops.size(); ++i) { if (y < l.tops[i] || y >= l.tops[i] + l.heights[i]) continue; const Item& item = (*l.items)[i];
            if (item.shape != Shape::Row && (x < l.boxes[i].left || x >= l.boxes[i].right)) continue;
            return (item.separator && !item.id) || item.kind != Kind::Command ? -1 : static_cast<int>(i); }   // a bookmark separator has an id: its own menu, and drag
        return -1;
    }
    // Space before the label: a layout glyph, or a site icon (one, or a group's three).
    static float Lead(const Item& item) {
        if (item.kind == Kind::Section) return 0;
        if (item.kind == Kind::Header) return (item.icons.size() > 1 ? 3 * Layout::miniIcon + 4 : Layout::headerIcon) + Layout::headerGap;
        if (item.glyph != Glyph::None) return Layout::glyphW + Layout::glyphGap;
        if (item.icons.size() > 1) return 3 * Layout::miniIcon + 4 + Layout::glyphGap;
        if (item.siteIcon || !item.icons.empty()) return Layout::icon + Layout::iconGap;
        return 0;
    }
    void DrawIcons(Level& l, const Item& item, float x, float cy, float single, float alpha) {
        if (item.icons.size() > 1) {
            for (size_t k = 0; k < item.icons.size() && k < 3; ++k) { const float left = x + k * (Layout::miniIcon + 2); const D2D1_RECT_F box{left, cy - Layout::miniIcon / 2, left + Layout::miniIcon, cy + Layout::miniIcon / 2};
                if (!l.chrome.DrawSiteImage(item.icons[k], box, alpha)) l.chrome.Icon(L"favicon", box, 16, alpha); }
            return;
        }
        const D2D1_RECT_F box{x, cy - single / 2, x + single, cy + single / 2};
        if (item.icons.empty() || !l.chrome.DrawSiteImage(item.icons[0], box, alpha)) l.chrome.Icon(L"favicon", box, 16, alpha);
    }
    void DrawGlyph(Level& l, Glyph g, float x, float cy, bool enabled) { PaintLayoutGlyph(l.chrome.RenderTarget(), l.chrome.SolidBrush(), g, x, cy, enabled); }
    // The highlighted command (hover or keyboard) across every open level, for the owner.
    void Highlight() {
        const Item* now = nullptr;
        for (int i = depth_ - 1; i >= 0 && !now; --i) { auto& l = *levels_[i]; if (l.hover >= 0 && l.hover < static_cast<int>(l.items->size()) && Selectable((*l.items)[l.hover])) now = &(*l.items)[l.hover]; }
        if (now == highlighted_) return; highlighted_ = now; if (onHighlight) onHighlight(now);
    }
    void Invalidate(Level& l) {
        if (!l.hwnd) return; InvalidateRect(l.hwnd, nullptr, FALSE);
        if (l.motion.NextWake(Motion::Now()).delay || Animating(l, Motion::Now())) SetTimer(l.hwnd, FrameTimer, 10, nullptr);
    }
    static float EnterProgress(const Level& l, Motion::Time now) {
        const float u = Motion::Clamp(static_cast<float>(std::chrono::duration<double, std::milli>(now - l.opened).count()) / Layout::enterMs);
        return 1 - (1 - u) * (1 - u) * (1 - u) * (1 - u); // ease-out quart: quick to arrive, soft to land
    }
    // Window part of the entrance: alpha and position (cheap: DWM composes both).
    void Step(Level& l, Motion::Time now) {
        if (!l.hwnd) return;
        const float e = l.entering ? EnterProgress(l, now) : 1;
        if (e >= 1) l.entering = false;
        const float fade = l.entering ? Motion::Clamp(e * 1.4f) : 1;
        SetLayeredWindowAttributes(l.hwnd, 0, static_cast<BYTE>(std::lround(255 * fade)), LWA_ALPHA); NativeUI::Attached::Alpha(l.hwnd, fade);
        const int offset = NativeUI::Attached::Is(l.hwnd) ? 0 : Px(l, Layout::enterSlide * (1 - e));   // hung under the bar: it only fades, never over the bookmarks
        SetWindowPos(l.hwnd, nullptr, l.final.x + l.fromX * offset, l.final.y + l.fromY * offset, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    void Paint(Level& l) {
        if (!l.chrome.RenderTarget()) l.chrome.Resize();
        auto* target = l.chrome.RenderTarget(); if (!target || !l.chrome.SolidBrush() || !l.items) return;
        const auto now = Motion::Now(); const float c = Design::Surface::menu;
        target->BeginDraw();
        // Coming into focus: the frame is drawn off screen and blurred while it enters.
        const float blur = l.entering ? Layout::enterBlur * (1 - EnterProgress(l, now)) : 0;
        ID2D1DeviceContext* dc = nullptr; ID2D1BitmapRenderTarget* layer = nullptr; ID2D1Bitmap* image = nullptr; bool drawn = false;
        if (blur > .05f && SUCCEEDED(target->QueryInterface(__uuidof(ID2D1DeviceContext), reinterpret_cast<void**>(&dc))) &&
            (l.blur || SUCCEEDED(dc->CreateEffect(BlurEffect, &l.blur))) && SUCCEEDED(target->CreateCompatibleRenderTarget(&layer))) {
            l.chrome.Redirect(layer); layer->BeginDraw(); PaintContent(l, now); const HRESULT hr = layer->EndDraw(); l.chrome.Redirect(target);
            if (SUCCEEDED(hr) && SUCCEEDED(layer->GetBitmap(&image))) {
                const D2D1_BORDER_MODE border = D2D1_BORDER_MODE_HARD; // the canvas keeps its edge: no dark halo
                l.blur->SetInput(0, image);
                l.blur->SetValue(D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION, reinterpret_cast<const BYTE*>(&blur), sizeof(blur));
                l.blur->SetValue(D2D1_GAUSSIANBLUR_PROP_BORDER_MODE, reinterpret_cast<const BYTE*>(&border), sizeof(border));
                target->Clear(Design::Tone(c, 1)); dc->DrawImage(l.blur); l.blur->SetInput(0, nullptr); drawn = true;
            }
        }
        if (!drawn) PaintContent(l, now);
        if (image) image->Release();
        if (layer) layer->Release();
        if (dc) dc->Release();
        if (target->EndDraw() == D2DERR_RECREATE_TARGET) { if (l.blur) { l.blur->Release(); l.blur = nullptr; } l.chrome.RecreateTarget(); }
        if (!l.motion.NextWake(now).delay && !l.entering && !Animating(l, now)) KillTimer(l.hwnd, FrameTimer);
    }
    void PaintContent(Level& l, Motion::Time now) {
        auto* t = l.chrome.RenderTarget(); auto* brush = l.chrome.SolidBrush(); const float c = Design::Surface::menu;
        t->Clear(Design::Tone(c, 1));
        l.chrome.keyboardModality = l.keyboard;
        const float left = l.pad, right = RowRight(l);
        // A scrolled level (QA Fenêtres 2): the rows move by the offset, on whole pixels (text stays crisp).
        const float off = std::round(l.Offset() * Scale(l)) / Scale(l); D2D1_MATRIX_3X2_F base; t->GetTransform(&base);
        if (off > 0) t->SetTransform(D2D1::Matrix3x2F::Translation(0, -off) * base);
        for (size_t i = 0; i < l.items->size(); ++i) {
            const Item& item = (*l.items)[i]; const float top = l.tops[i];
            if (top + l.heights[i] <= off || top >= off + l.view) continue;   // out of view
            if (item.separator) { brush->SetColor(Design::Tone(Design::Surface::line)); const float y = top + Layout::separator / 2 - .5f; t->FillRectangle(D2D1::RectF(left, y, right, y + 1), brush); continue; }
            if (item.kind == Kind::Section) { const float x = left + (l.pad > Layout::pad ? 0 : Layout::padLeft); l.chrome.Text(Plain(item.label), {x, top + 1, right, top + 19}, Layout::small, Design::Text::label); continue; }
            if (item.shape != Shape::Row) { PaintShape(l, static_cast<int>(i), now); continue; }
            if (item.kind != Kind::Command) {  // header or reason, 12 DIP, not focusable
                const float cy = top + Layout::header / 2, y = top + (Layout::header - Layout::line) / 2; float x = left + Layout::padLeft;
                if (item.kind == Kind::Header) { DrawIcons(l, item, x, cy, Layout::headerIcon, 1); x += Lead(item); }
                else if (item.glyph != Glyph::None) x += Layout::glyphW + Layout::glyphGap;
                const std::wstring text = Plain(item.label); const float alpha = item.kind == Kind::Header ? Design::Text::label : Design::Text::secondary;
                l.chrome.Text(text, {x, y, right - Layout::padRight, y + Layout::line}, Layout::small, alpha);
                if (!item.second.empty()) l.chrome.Text(L" " + item.second, {x + l.chrome.TextWidth(text, Layout::small), y, right - Layout::padRight, y + Layout::line}, Layout::small, Design::Text::muted);
                continue;
            }
            const auto v = l.motion.Visual(static_cast<int>(i) + 1, now);
            const float h = item.enabled ? RowFill(v) : 0;
            const auto& lines = l.descriptions[i]; const bool described = !lines.empty();
            const D2D1_RECT_F row{left, top, right, top + l.heights[i]};
            const float titleTop = described ? top + Layout::describedTop : top + (Layout::row - Layout::line) / 2; // glyphs align with the title line
            if (h > 0 || v.press > 0) { brush->SetColor(Design::Tone(v.press > .5f ? Design::Surface::pressed : Design::Surface::hover, std::max(h, v.press))); l.chrome.FillCorners(row, Layout::rowRadius); }
            // Keyboard focus: the same fill and the ring; the parent of an open submenu keeps the fill only.
            if (Focused(l, static_cast<int>(i))) l.chrome.FocusRing(row, Layout::rowRadius);
            const float dim = item.enabled ? 1.f : Design::Text::disabled; const bool danger = item.danger && item.enabled;
            float tail = right - Layout::padRight;
            if (!item.children.empty()) {
                const D2D1_RECT_F box{tail - Layout::trailing, titleTop + (Layout::line - Layout::trailing) / 2, tail, titleTop + (Layout::line + Layout::trailing) / 2};
                D2D1_MATRIX_3X2_F base; t->GetTransform(&base);
                t->SetTransform(D2D1::Matrix3x2F::Rotation(-90, {(box.left + box.right) / 2, (box.top + box.bottom) / 2}) * base);
                l.chrome.Icon(L"bas", box, 14, .62f * dim); t->SetTransform(base); tail -= Layout::trailing + Layout::shortcutGap;
            } else if (item.checked) {
                const D2D1_RECT_F box{tail - Layout::trailing, titleTop + (Layout::line - Layout::trailing) / 2, tail, titleTop + (Layout::line + Layout::trailing) / 2};
                l.chrome.TintedIcon(L"ok", box, 16, Design::Lavender(dim)); tail -= Layout::trailing + Layout::shortcutGap;
            }
            if (!item.shortcut.empty()) tail = DrawKeys(l, item.shortcut, tail, titleTop + Layout::line / 2, dim) - Layout::shortcutGap;
            float textLeft = left + Layout::padLeft; const float cy = titleTop + Layout::line / 2;
            if (l.icons) {
                const D2D1_RECT_F box{textLeft, titleTop + (Layout::line - Layout::icon) / 2, textLeft + Layout::icon, titleTop + (Layout::line + Layout::icon) / 2};
                if (item.look.styled) l.chrome.FolderLook(item.look, box, FolderStyle::Size::For(FolderStyle::Size::menu, FolderStyle::Size::menuPlain, item.look), dim);   // #138
                else if (!(item.image && l.chrome.DrawSiteImage(item.image, box, dim)) && !item.icon.empty()) {
                    if (danger) l.chrome.TintedIcon(item.icon.c_str(), box, Layout::icon, D2D1::ColorF(Design::Danger::r, Design::Danger::g, Design::Danger::b, 1));
                    else l.chrome.Icon(item.icon.c_str(), box, Layout::icon, (.86f + .14f * h) * dim);
                }
                textLeft += Layout::icon + Layout::iconGap;
            }
            if (item.glyph != Glyph::None) { DrawGlyph(l, item.glyph, textLeft, cy, item.enabled); textLeft += Lead(item); }
            else if (item.siteIcon || !item.icons.empty()) { DrawIcons(l, item, textLeft, cy, Layout::icon, dim); textLeft += Lead(item); }
            const float labelRight = std::max(textLeft + 8, std::min(tail + Layout::shortcutGap - 8, right - Layout::padRight));
            if (danger) l.chrome.ink = D2D1::ColorF(Design::Danger::r, Design::Danger::g, Design::Danger::b, 1);
            const std::wstring plain = Plain(item.label);
            if (item.folderName) l.chrome.FadedText(plain, {textLeft, titleTop, labelRight, titleTop + Layout::line}, Layout::text, dim, false, false, 0, FolderStyle::nameFade);
            else l.chrome.Text(plain, {textLeft, titleTop, labelRight, titleTop + Layout::line}, Layout::text, dim);
            l.chrome.ink = Design::Tone(1, 1);
            if (!item.second.empty()) { const float x = textLeft + l.chrome.TextWidth(plain + L"  ", Layout::text); if (x < labelRight) l.chrome.Text(item.second, {x, titleTop, labelRight, titleTop + Layout::line}, Layout::small, Design::Text::muted * dim); }
            // Description: 50% at rest, a touch brighter on the hovered choice.
            for (size_t k = 0; k < lines.size(); ++k) {
                const float y = titleTop + Layout::line + 1 + k * Layout::descriptionLine;
                l.chrome.Text(lines[k], {textLeft, y, right - Layout::padRight - Layout::trailing - 10, y + Layout::descriptionLine}, Layout::text, (Design::Text::secondary + .1f * h) * dim);
            }
        }
        t->SetTransform(base);
        if (l.Scrolls()) PaintScroll(l, now, off);
        if (NativeUI::EdgeByWindows()) return;
        const float px = t->GetSize().width / std::max(1.f, static_cast<float>(t->GetPixelSize().width));
        brush->SetColor(Design::Tone(Design::Surface::line));
        t->DrawRoundedRectangle(NativeUI::Rounded(D2D1::RectF(px / 2, px / 2, l.width - px / 2, l.view - px / 2), NativeUI::PopupRadius(Layout::radius), NativeUI::PopupRadius(Layout::radius)), brush, px);
    }
    static bool Focused(const Level& l, int i) { return l.keyboard && i == l.hover && i != l.child && (*l.items)[i].enabled; }
    // The items of the grid: a plate's button, a split's side, a folder's tile, a wide button, what plays, the stepper.
    void PaintShape(Level& l, int i, Motion::Time now) {
        const Item& item = (*l.items)[i]; const D2D1_RECT_F box = l.boxes[i]; auto* t = l.chrome.RenderTarget(); auto* brush = l.chrome.SolidBrush(); auto& c = l.chrome;
        const auto v = l.motion.Visual(i + 1, now); const float h = item.enabled ? RowFill(v) : 0, dim = item.enabled ? 1.f : Design::Text::disabled;
        const float cx = (box.left + box.right) / 2, cy = (box.top + box.bottom) / 2; const std::wstring label = Plain(item.label);
        const auto rest = Design::Tone(Design::Surface::raised), lit = Design::Tone(v.press > .5f ? Design::Surface::pressed : Design::Surface::hover), on = Design::Tone(Design::Surface::selected);
        const auto mix = [](Design::Rgba a, Design::Rgba b, float k) { return D2D1::ColorF(a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k, 1); };
        const auto ink = mix(item.checked ? on : rest, lit, std::max(h, v.press));
        auto centred = [&](const std::wstring& s, float top, float size, float alpha, bool medium) {
            const float w = std::ceil(c.TextWidth(s, size, medium)), room = box.right - box.left - 8, used = std::min(w, room), x = cx - used / 2;
            c.Text(s, {x, top, x + used + 1, top + 16}, size, alpha, false, medium); };
        if (Plate(item)) {
            // One plate: its outer corners are the leaf's, the cells between are square.
            const auto& items = *l.items; auto plate = [&](int k) { return k >= 0 && k < static_cast<int>(items.size()) && Plate(items[k]); };
            auto next = [&](float x, float y) { for (int k = i; plate(k); --k) if (k != i && Inside(l.boxes[k], x, y)) return true; for (int k = i + 1; plate(k); ++k) if (Inside(l.boxes[k], x, y)) return true; return false; };
            const bool up = next(cx, box.top - 3), down = next(cx, box.bottom + 3), before = next(box.left - 3, cy), after = next(box.right + 3, cy);
            brush->SetColor(item.shape == Shape::Step ? D2D1::ColorF(rest.r, rest.g, rest.b, 1) : ink);
            c.FillRadii(box, !up && !before ? Layout::plate : 0, !up && !after ? Layout::plateSharp : 0, !down && !after ? Layout::plate : 0, !down && !before ? Layout::plateSharp : 0);
        }
        switch (item.shape) {
        case Shape::Cell:
            if (item.tall) { c.Icon(item.icon.c_str(), {cx - 10, box.top + 12, cx + 10, box.top + 32}, Layout::cellIcon + 2, dim); centred(label, box.top + 37, Layout::cellText, dim, true); }
            else { const float w = std::ceil(c.TextWidth(label, Layout::cellText, true)), x = std::max(box.left + 6, cx - (w + Layout::cellIcon + Layout::cellIconGap) / 2);
                c.Icon(item.icon.c_str(), {x, cy - Layout::cellIcon / 2, x + Layout::cellIcon, cy + Layout::cellIcon / 2}, Layout::cellIcon, dim);
                c.Text(label, {x + Layout::cellIcon + Layout::cellIconGap, cy - 10, box.right - 4, cy + 10}, Layout::cellText, dim, false, true); }
            break;
        case Shape::Side: {
            c.FillBox(box, Layout::plate, ink);
            const D2D1_RECT_F page{cx - Layout::sideW / 2, box.top + 8, cx + Layout::sideW / 2, box.top + 8 + Layout::sideH}; D2D1_RECT_F half = page;
            if (item.glyph == Glyph::Left) half.right = cx; else if (item.glyph == Glyph::Right) half.left = cx; else if (item.glyph == Glyph::Top) half.bottom = (page.top + page.bottom) / 2; else half.top = (page.top + page.bottom) / 2;
            brush->SetColor(Design::Tone(Design::Surface::pressed, dim)); t->FillRoundedRectangle(NativeUI::Rounded(page, Design::Radius::Of(4), Design::Radius::Of(4)), brush);
            brush->SetColor(Design::Lavender(dim)); t->FillRoundedRectangle(NativeUI::Rounded(half, Design::Radius::Of(4), Design::Radius::Of(4)), brush);
            centred(label, page.bottom + 6, Layout::tileText, (Design::Text::label + (1 - Design::Text::label) * h) * dim, false); break; }
        case Shape::Tile: {
            if (h > 0 || v.press > 0 || i == l.child) c.FillBox(box, Layout::plate, D2D1::ColorF(lit.r, lit.g, lit.b, i == l.child ? 1 : std::max(h, v.press)));
            const D2D1_RECT_F picture{cx - Layout::tileIcon / 2, box.top + 10, cx + Layout::tileIcon / 2, box.top + 10 + Layout::tileIcon};
            if (item.look.styled) c.FolderLook(item.look, picture, Layout::tileIcon, dim);
            else if (!(item.image && c.DrawSiteImage(item.image, picture, dim, Layout::tileIcon))) c.Icon(item.icon.empty() ? L"favicon" : item.icon.c_str(), picture, Layout::tileIcon - 2, dim);
            centred(label, box.top + 46, Layout::tileText, dim, false); break; }
        case Shape::Button: c.FillBox(box, Layout::rowRadius, ink); centred(label, cy - 8, Layout::text, dim, true); break;
        case Shape::Media: {
            const D2D1_RECT_F picture{box.left, box.top, box.left + Layout::mediaW, box.bottom}; const float x = picture.right + Layout::mediaInset, right = box.right - (item.alt ? Layout::part + 8 : 0);
            if (h > 0) c.FillBox({box.left, box.top, box.right, box.bottom}, Layout::plate, D2D1::ColorF(lit.r, lit.g, lit.b, h * .55f));
            if (!c.ImageCover(item.image, picture, Layout::plate)) { c.FillBox(picture, Layout::plate, Design::Tone(Design::Surface::field)); const D2D1_RECT_F mark{picture.left, picture.top, picture.right, picture.bottom};
                if (item.icons.empty() || !c.DrawSiteImage(item.icons[0], mark, 1, Layout::tileIcon)) c.Icon(item.icon.empty() ? L"favicon" : item.icon.c_str(), mark, 24, 1); }
            if (item.progress >= 0) { brush->SetColor(Design::Peach()); t->FillRectangle(D2D1::RectF(picture.left, picture.bottom - 4, picture.left + Layout::mediaW * std::clamp(item.progress, 0.f, 1.f), picture.bottom), brush); }
            c.Text(label, {x, cy - 20, right, cy}, Layout::text, 1, false, true); c.Text(item.second, {x, cy + 1, right, cy + 17}, Layout::small, Design::Text::label);
            if (item.alt) Part(l, i, 1, {box.right - Layout::part - 4, cy - Layout::part / 2, box.right - 4, cy + Layout::part / 2}, item.altIcon.c_str(), h);
            break; }
        case Shape::Step: {
            const float r = box.right - 4, w = std::ceil(c.TextWidth(item.value, Layout::text, true, true)), mid = r - Layout::part - Layout::stepValue / 2;
            c.Text(label, {box.left + 12, cy - 10, mid - 40, cy + 10}, Layout::text, 1);
            Part(l, i, -1, {r - 2 * Layout::part - Layout::stepValue, cy - 15, r - Layout::part - Layout::stepValue, cy + 15}, L"moins", h);
            c.Text(item.value, {mid - w / 2, cy - 10, mid + w / 2 + 1, cy + 10}, Layout::text, 1, true, true);
            Part(l, i, 1, {r - Layout::part, cy - 15, r, cy + 15}, L"plus", h); break; }
        default: break;
        }
        if (Focused(l, i)) c.FocusRing(box, item.shape == Shape::Button ? Layout::rowRadius : Layout::plate);
    }
    static bool Inside(const D2D1_RECT_F& r, float x, float y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }
    // A small button inside an item: its own plate under the pointer.
    void Part(Level& l, int i, int part, D2D1_RECT_F box, const wchar_t* icon, float h) {
        if (h > 0 && !l.keyboard && l.x >= 0 && PartAt((*l.items)[i], l.boxes[i], l.x) == part) l.chrome.FillBox(box, Layout::rowRadius, Design::Tone(Design::Surface::pressed, h));
        l.chrome.Icon(icon, box, Layout::icon, 1);
    }
    // Keyboard for the whole stack: the deepest open level owns it.
    bool Key(WPARAM key) {
        keyedChoice_ = true;
        if (!depth_) return false;
        const int index = depth_ - 1; Level& l = *levels_[index];
        switch (key) {
        case VK_DOWN: MoveLine(index, 1); return true;
        case VK_UP: MoveLine(index, -1); return true;
        case VK_HOME: Move(index, 1, true); return true;
        case VK_END: Move(index, -1, true); return true;
        case VK_PRIOR: case VK_NEXT: Page(index, key == VK_NEXT ? 1 : -1); return true;   // QA Fenêtres 2
        case VK_RIGHT: case VK_LEFT:
            if (l.hover >= 0 && (*l.items)[l.hover].shape == Shape::Step) { Step(index, l.hover, key == VK_RIGHT ? 1 : -1); return true; }
            if (MoveAcross(index, key == VK_RIGHT ? 1 : -1)) return true;
            if (key == VK_RIGHT) { if (l.hover >= 0 && !(*l.items)[l.hover].children.empty()) Activate(index, l.hover); return true; }
            if (index > 0) Back(index); return true;
        case VK_ESCAPE: if (index > 0) Back(index); else Finish(0); return true;
        case VK_RETURN: case VK_SPACE: if (l.hover >= 0) Activate(index, l.hover, GetKeyState(VK_CONTROL) < 0, GetKeyState(VK_SHIFT) < 0); return true;
        case VK_APPS: if (l.hover >= 0) Activate(index, l.hover, false, false, true); return true;
        case VK_TAB: Move(index, GetKeyState(VK_SHIFT) < 0 ? -1 : 1); return true;
        case VK_F10: if (GetKeyState(VK_SHIFT) < 0) { if (l.hover >= 0) Activate(index, l.hover, false, false, true); return true; } Finish(0); return true;
        case VK_MENU: Finish(0); return true;
        default: break;
        }
        // Access keys: a unique match runs, several cycle through.
        const UINT ch = MapVirtualKeyW(static_cast<UINT>(key), MAPVK_VK_TO_CHAR); if (!ch) return true;
        const wchar_t letter = static_cast<wchar_t>(towlower(static_cast<wchar_t>(ch)));
        std::vector<int> matches;
        for (size_t i = 0; i < l.items->size(); ++i) { wchar_t m = 0; Plain((*l.items)[i].label, &m); if (m == letter && Selectable((*l.items)[i])) matches.push_back(static_cast<int>(i)); }
        if (matches.size() == 1) Activate(index, matches[0]);
        else if (!matches.empty()) { auto it = std::upper_bound(matches.begin(), matches.end(), l.hover); SetHover(index, it == matches.end() ? matches[0] : *it, true); }
        else {   // no access key: the next row whose name starts with it (QA Fenêtres 2: a long favorites folder)
            const int n = static_cast<int>(l.items->size());
            for (int k = 1; k <= n; ++k) {
                const int i = ((l.hover < 0 ? -1 : l.hover) + k + n) % n; const Item& item = (*l.items)[i]; if (!Selectable(item) || item.kind != Kind::Command) continue;
                const std::wstring name = Plain(item.label); if (!name.empty() && towlower(name[0]) == letter) { SetHover(index, i, true); break; }
            }
        }
        return true;
    }
    static LRESULT CALLBACK Proc(HWND h, UINT msg, WPARAM w, LPARAM lp) {
        auto* self = reinterpret_cast<Menu*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (msg == WM_NCCREATE) { self = static_cast<Menu*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams); SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self)); }
        return self ? self->Handle(h, msg, w, lp) : DefWindowProcW(h, msg, w, lp);
    }
    LRESULT Handle(HWND h, UINT msg, WPARAM w, LPARAM lp) {
        const int index = IndexOf(h); Level* l = index >= 0 ? levels_[index].get() : nullptr;
        switch (msg) {
        case WM_GETOBJECT: if (l) { LRESULT result; if (l->uia.OnGetObject(h, w, lp, result)) return result; } break;
        case InvokeMessage: keyedChoice_ = true; if (l && index < depth_ && static_cast<int>(w) < static_cast<int>(l->items->size())) { if (lp == 1) { l->hover = static_cast<int>(w); OpenChild(index); } else if (lp == 2) CloseFrom(index + 1); else Activate(index, static_cast<int>(w)); } return 0;
        case ScrollMessage:   // UIA Scroll (w 0: lp = -2 / -1 / 1 / 2), SetScrollPercent (w 1: lp = percent x 100), ScrollIntoView (w 2: lp = row)
            if (l && index < depth_ && l->Scrolls()) {
                if (w == 0) ScrollTo(index, l->scroll.Target() + (std::abs(static_cast<long long>(lp)) == 2 ? l->view : Layout::row) * (lp < 0 ? -1 : 1));
                else if (w == 1) ScrollTo(index, l->MaxScroll() * static_cast<float>(lp) / 10000.f);
                else if (lp >= 0 && lp < static_cast<LPARAM>(l->tops.size())) {
                    const int row = static_cast<int>(lp); const float s = l->scroll.Target();
                    if (l->tops[row] < s) ScrollTo(index, l->tops[row]); else if (l->tops[row] + l->heights[row] > s + l->view) ScrollTo(index, l->tops[row] + l->heights[row] - l->view);
                }
            }
            return 0;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: { PAINTSTRUCT ps; BeginPaint(h, &ps); if (l) Paint(*l); EndPaint(h, &ps); return 0; }
        case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
        case WM_ACTIVATE:
            // Another window took activation (Alt+Tab, a click elsewhere): dismiss.
            if (LOWORD(w) == WA_INACTIVE && !done_ && depth_ && !LevelOf(reinterpret_cast<HWND>(lp))) { outside_ = true; outsideOn_ = reinterpret_cast<HWND>(lp); Finish(0); }
            return 0;
        case WM_TIMER:
            if (!l) return 0;
            if (w == FrameTimer) { if (l->entering) Step(*l, Motion::Now()); if (l->Scrolls()) FollowPointer(index); InvalidateRect(h, nullptr, FALSE); return 0; }
            if (w == BarTimer) { KillTimer(h, BarTimer); l->bar.Set(0, Motion::Now(), Motion::Milliseconds(Scrollbar::fadeOutMs)); Invalidate(*l); return 0; }
            if (w == SubmenuTimer) { KillTimer(h, SubmenuTimer); if (l->hover >= 0 && (*l->items)[l->hover].shape == Shape::Row && !(*l->items)[l->hover].children.empty()) OpenChild(index); else if (l->hover >= 0 && l->child >= 0 && l->hover != l->child) CloseFrom(index + 1); }
            return 0;
        case WM_MOUSEMOVE: {
            if (!l || ignorePointer) return 0;
            // Opt-in drag: a pressed row with a draggable id, moved past the system threshold, ends the menu and hands
            // the drag to the host (Choice::drag). Ordinary menus (no `draggable_`) never get here.
            if (draggable_ && (w & MK_LBUTTON) && l->pressed >= 0 && l->pressed < static_cast<int>(l->items->size())) {
                const Item& it = (*l->items)[l->pressed]; POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}; ClientToScreen(h, &p);   // the message's own point
                if (it.id && it.enabled && draggable_(it.id) && (std::abs(p.x - pressAt_.x) > GetSystemMetrics(SM_CXDRAG) || std::abs(p.y - pressAt_.y) > GetSystemMetrics(SM_CYDRAG))) { drag_ = it.id; Finish(0); return 0; }
            }
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, h, 0}; TrackMouseEvent(&track);
            PointerMove(index, GET_X_LPARAM(lp) / Scale(*l), GET_Y_LPARAM(lp) / Scale(*l)); return 0;
        }
        case WM_MOUSELEAVE: if (l && !ignorePointer) PointerLeave(index); return 0;
        case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN: if (l) { l->pressed = HitRow(*l, GET_X_LPARAM(lp) / Scale(*l), GET_Y_LPARAM(lp) / Scale(*l) + l->Offset()); if (msg == WM_LBUTTONDOWN) { pressAt_ = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}; ClientToScreen(h, &pressAt_); } Interact(*l); } return 0;
        case WM_LBUTTONUP: case WM_RBUTTONUP: case WM_MBUTTONUP: {
            if (!l) return 0;
            const int row = HitRow(*l, GET_X_LPARAM(lp) / Scale(*l), GET_Y_LPARAM(lp) / Scale(*l) + l->Offset()); l->pressed = -1; Interact(*l);
            if (row < 0) return 0;
            const Item& item = (*l->items)[row];
            // Middle click opens a link row in the background and keeps the menu open, as in every browser.
            if (msg == WM_MBUTTONUP) { if (background_ && Selectable(item) && item.children.empty() && item.id) background_(item.id); return 0; }
            // Right click on a row of a bookmark menu asks for that row's own menu.
            if (msg == WM_RBUTTONUP && contextRows_ && item.id) { Activate(index, row, false, false, true); return 0; }
            if (const int part = PartAt(item, l->boxes[row], GET_X_LPARAM(lp) / Scale(*l)); item.shape == Shape::Step) { if (part) Step(index, row, part); return 0; }
            else if (part && item.alt) { keyedChoice_ = false; choice_ = {}; Finish(item.alt); return 0; }
            keyedChoice_ = false; Activate(index, row, (w & MK_CONTROL) != 0, (w & MK_SHIFT) != 0);
            return 0;
        }
        }
        return DefWindowProcW(h, msg, w, lp);
    }
    // ---- UI Automation: each level is a Menu, each row a MenuItem ------------------
    static constexpr long long MenuKey = 1;
    static long long RowKey(int i) { return 100 + i; }
    void Attach(Level& level, int index) {
        Accessibility::Host host; host.window = level.hwnd;
        host.nodes = [this, index] { return Nodes(index); };
        host.focused = [this, index]() -> long long { if (index >= depth_) return 0; const auto& l = *levels_[index]; return index == depth_ - 1 && l.hover >= 0 ? RowKey(l.hover) : 0; };
        host.invoke = [this, index](long long key) { if (index < depth_) PostMessageW(levels_[index]->hwnd, InvokeMessage, static_cast<WPARAM>(key - 100), 0); };
        host.expand = [this, index](long long key, bool open) { if (index < depth_) PostMessageW(levels_[index]->hwnd, InvokeMessage, static_cast<WPARAM>(key - 100), open ? 1 : 2); };
        host.focus = [this, index](long long key) { if (index < depth_ && key >= 100) SetHover(index, static_cast<int>(key - 100), true); };
        host.scroll = [this, index](long long, int step) { if (index < depth_) PostMessageW(levels_[index]->hwnd, ScrollMessage, 0, step); };
        host.scrollTo = [this, index](long long, double percent) { if (index < depth_) PostMessageW(levels_[index]->hwnd, ScrollMessage, 1, static_cast<LPARAM>(std::lround(percent * 100))); };
        host.scrollIntoView = [this, index](long long key) { if (index < depth_ && key >= 100) PostMessageW(levels_[index]->hwnd, ScrollMessage, 2, static_cast<LPARAM>(key - 100)); };
        level.uia.Attach(std::move(host));
    }
    std::vector<Accessibility::Node> Nodes(int index) const {
        std::vector<Accessibility::Node> nodes; if (index >= depth_ || index >= static_cast<int>(levels_.size())) return nodes;
        const Level& l = *levels_[index]; if (!l.items || !l.hwnd) return nodes;
        RECT window{}; GetWindowRect(l.hwnd, &window); const float k = l.dpi / 96.f;
        Accessibility::Node menu; menu.key = MenuKey; menu.role = Accessibility::Role::Menu; menu.name = index == 0 ? TR(menu_name) : TR(menu_submenu_name); menu.automationId = L"ContextMenu"; menu.focusable = false; menu.bounds = window;
        const float off = l.Offset();   // QA Fenêtres 2: a scrolling level exposes Scroll, its rows ScrollItem
        if (l.Scrolls()) { menu.scrollPercent = 100.0 * off / l.MaxScroll(); menu.scrollView = 100.0 * l.view / l.height; }
        nodes.push_back(menu);
        int count = 0; for (const auto& item : *l.items) if (!item.separator) ++count;
        int position = 0;
        for (size_t i = 0; i < l.items->size() && i < l.tops.size(); ++i) {
            const Item& item = (*l.items)[i]; if (item.separator) continue;
            Accessibility::Node n; n.key = RowKey(static_cast<int>(i)); n.parent = MenuKey; n.role = Accessibility::Role::MenuItem;
            n.name = Plain(item.label); n.accelerator = item.shortcut; n.help = !item.help.empty() ? item.help : item.description; n.enabled = item.enabled;
            if (item.checked) n.status = TR(menu_item_selected);
            if (item.shape == Shape::Step) n.name += L" " + item.value;
            if (!item.children.empty()) n.expand = l.child == static_cast<int>(i) && depth_ > index + 1 ? 2 : 1;
            n.position = ++position; n.count = count; n.automationId = L"MenuItem";
            n.bounds = {window.left + static_cast<LONG>(l.boxes[i].left * k), window.top + static_cast<LONG>((l.tops[i] - off) * k), window.left + static_cast<LONG>(l.boxes[i].right * k), window.top + static_cast<LONG>((l.tops[i] + l.heights[i] - off) * k)};
            if (l.Scrolls()) { n.scrollItem = true; n.offscreen = l.tops[i] + l.heights[i] <= off || l.tops[i] >= off + l.view; }
            nodes.push_back(std::move(n));
        }
        return nodes;
    }
public:
    bool attach = false;   // the next menu continues the bar's piece above it (src/attached.h); one opening only
    // Called when the highlighted command changes (hover or keyboard, any level); nullptr when none.
    std::function<void(const Item*)> onHighlight;
    std::function<void(const RECT&)> onPlaced;   // the first level's rectangle (screen), as it opens
    // QA Fenêtres 14: a favourite's row whose name is cut: its whole name and `detail` (a link's address) in a tooltip beside
    // `row` (the menu's width at the row's height, screen px; `keyboard`: at once), or hide (empty name).
    std::function<void(RECT row, const std::wstring& name, const std::wstring& detail, bool keyboard)> onNameTip;
    bool ignorePointer = false;  // native QA: the real pointer, wherever it is, must not move the highlight
    ~Menu() { Dispose(); }
    void Init(HINSTANCE instance, HWND owner, std::wstring root) {
        instance_ = instance; owner_ = owner; root_ = std::move(root);
        WNDCLASSW wc{}; wc.lpfnWndProc = Proc; wc.hInstance = instance; wc.hCursor = LoadCursor(nullptr, IDC_ARROW); wc.lpszClassName = L"FaeContextMenu";
        RegisterClassW(&wc);
    }
    // Release Direct2D/WIC before CoUninitialize; the owner destroys the windows.
    // The windows belong to the owner and may outlive this object: they forget it here.
    void Dispose() { for (auto& l : levels_) { if (l->hwnd && IsWindow(l->hwnd)) SetWindowLongPtrW(l->hwnd, GWLP_USERDATA, 0); l->uia.Detach(); if (l->blur) { l->blur->Release(); l->blur = nullptr; } l->chrome.Dispose(); } levels_.clear(); depth_ = 0; }
    bool Open() const { return depth_ > 0; }
    // Dismisses an open Track() from outside (its surface closed meanwhile): it returns 0.
    void Cancel() { if (depth_ && !done_) Finish(0); }
    // How the last Track() that returned 0 ended: a press on another window, or another window taking activation (true; the
    // window, null for another app's), rather than Échap or a choice.
    bool DismissedOutside() const { return outside_; }
    HWND DismissedOn() const { return outsideOn_; }
    // Native QA (--split-test): open levels, and highlighting a row by its label as the
    // pointer (fill) or the keyboard (fill + ring) would. Disabled and read-only rows refuse.
    int Depth() const { return depth_; }
    HWND LevelWindow(int i) const { return i >= 0 && i < depth_ ? levels_[i]->hwnd : nullptr; }
    bool TestHover(int level, const std::wstring& label, bool keyboard) {
        if (level < 0 || level >= depth_) return false; auto& l = *levels_[level];
        for (size_t i = 0; i < l.items->size(); ++i) if (Plain((*l.items)[i].label) == label && Selectable((*l.items)[i])) { SetHover(level, static_cast<int>(i), keyboard); return true; }
        return false;
    }
    // Fixture hooks: the pointer as the window procedure sees it, and what a row paints now.
    void TestPointerMove(int level, const std::wstring& label) {
        if (level < 0 || level >= depth_) return; auto& l = *levels_[level];
        for (size_t i = 0; i < l.items->size(); ++i) if (Plain((*l.items)[i].label) == label) { PointerMove(level, (l.boxes[i].left + l.boxes[i].right) / 2, l.tops[i] + 1 - l.Offset()); return; }
    }
    void TestPointerLeave(int level) { if (level >= 0 && level < depth_) PointerLeave(level); }
    bool TestKey(WPARAM key) { return Key(key); }
    float TestRowFill(int level, const std::wstring& label, Motion::Time now) const {
        if (level < 0 || level >= depth_) return -1; const auto& l = *levels_[level];
        for (size_t i = 0; i < l.items->size(); ++i) if (Plain((*l.items)[i].label) == label) return (*l.items)[i].enabled ? RowFill(l.motion.Visual(static_cast<int>(i) + 1, now)) : 0;
        return -1;
    }
    bool TestEntering(int level) const { return level >= 0 && level < depth_ && levels_[level]->entering; }
    int TestHoverRow(int level) const { return level >= 0 && level < depth_ ? levels_[level]->hover : -2; }
    // QA Fenêtres 2: a level's shown and full heights (DIP), where its content is going, the wheel over it, its bar.
    float TestView(int level) const { return level >= 0 && level < depth_ ? levels_[level]->view : -1; }
    float TestHeight(int level) const { return level >= 0 && level < depth_ ? levels_[level]->height : -1; }
    float TestScroll(int level) const { return level >= 0 && level < depth_ ? levels_[level]->scroll.Target() : -1; }
    float TestOffset(int level) const { return level >= 0 && level < depth_ ? levels_[level]->Offset() : -1; }
    float TestRowTop(int level, int row) const { return level >= 0 && level < depth_ && row >= 0 && row < static_cast<int>(levels_[level]->tops.size()) ? levels_[level]->tops[row] : -1; }
    float TestBar(int level, Motion::Time now) const { return level >= 0 && level < depth_ ? levels_[level]->bar.Value(now) : -1; }
    void TestWheel(int level, int delta) { if (level < 0 || level >= depth_) return; RECT r{}; GetWindowRect(levels_[level]->hwnd, &r); Wheel(delta, {(r.left + r.right) / 2, (r.top + r.bottom) / 2}); }
    void TestBarTimer(int level) { if (level >= 0 && level < depth_) SendMessageW(levels_[level]->hwnd, WM_TIMER, BarTimer, 0); }
    // Modal: returns the chosen item's id, 0 when dismissed. `at` is a screen
    // point; `exclude` (keyboard-opened menus) is the control to drop below.
    // alignRight: a keyboard-opened menu ends at the control's right edge (gear-side controls).
    // Bookmark menus: the whole gesture. `background` runs on a middle click without closing;
    // a right click (or the Menu key) on a row with an id returns {id, context = true}.
    bool LastChoiceKeyboard() const { return choice_.keyboard; }   // after Track(): was the pick made from the keyboard?
    Choice TrackChoice(const std::vector<Item>& items, POINT at, const RECT* exclude, bool keyboard, bool reduced, bool alignRight, std::function<void(int)> background,
                       std::function<bool(int)> draggable = {}) {
        background_ = std::move(background); contextRows_ = true; draggable_ = std::move(draggable); drag_ = 0;
        const int id = Track(items, at, exclude, keyboard, reduced, alignRight);
        background_ = nullptr; contextRows_ = false; draggable_ = nullptr;
        Choice c = choice_; c.id = id; if (!id) { c = {}; c.drag = drag_; }
        drag_ = 0;
        return c;
    }
    // Test and host hooks: the UIA snapshot of an open level, its window, the open depth.
    static std::vector<std::wstring> KeysForTest(const std::wstring& shortcut) { return Keys(shortcut); }
    // `items` as one menu level, offscreen at `dpi`, to `png` (`hover`: that row lit, -1 none). Its width and height out.
    bool RenderForTest(const std::vector<Item>& items, const std::wstring& root, UINT dpi, const wchar_t* png, int hover = -1, float* width = nullptr, float* height = nullptr) {
        Level measure; measure.items = &items; measure.dpi = dpi;
        if (FAILED(measure.chrome.InitOffscreen(root, dpi, Layout::maxWidth, 400))) return false;
        Measure(measure); measure.chrome.Dispose();
        Level l; l.items = &items; l.dpi = dpi;
        if (FAILED(l.chrome.InitOffscreen(root, dpi, measure.width, measure.height))) return false;
        Measure(l); l.motion.EnablePolish(); l.chrome.SetMotion(&l.motion);
        if (hover >= 0) { l.hover = hover; l.motion.SetInteraction(hover + 1, 0, Motion::Now() - std::chrono::seconds(1)); }
        auto* t = l.chrome.RenderTarget(); if (!t) return false;
        t->BeginDraw(); PaintContent(l, Motion::Now() + std::chrono::seconds(1)); t->EndDraw();
        if (width) *width = l.width; if (height) *height = l.height;
        const bool ok = SUCCEEDED(l.chrome.SavePng(png)); l.chrome.Dispose(); return ok;
    }
    // QA Fenêtres 2: `items` as a level showing `view` DIP scrolled by `scroll`, `keyboard` row focused (-1 none), the bar
    // shown or not, offscreen to `png`.
    bool RenderScrolledForTest(const std::vector<Item>& items, const std::wstring& root, UINT dpi, const wchar_t* png, float view, float scroll, int keyboard, bool bar) {
        Level measure; measure.items = &items; measure.dpi = dpi;
        if (FAILED(measure.chrome.InitOffscreen(root, dpi, Layout::maxWidth, 400))) return false;
        Measure(measure); measure.chrome.Dispose();
        Level l; l.items = &items; l.dpi = dpi;
        if (FAILED(l.chrome.InitOffscreen(root, dpi, measure.width, view))) return false;
        Measure(l); l.view = view; Place(l); l.motion.EnablePolish(); l.chrome.SetMotion(&l.motion);
        l.scroll.Snap(std::clamp(scroll, 0.f, l.MaxScroll())); l.topFade.Snap(l.scroll.Target() > .5f ? 1.f : 0.f); l.bottomFade.Snap(l.scroll.Target() < l.MaxScroll() - .5f ? 1.f : 0.f); l.bar.Snap(bar ? 1.f : 0.f);
        if (keyboard >= 0) { l.hover = keyboard; l.keyboard = true; l.motion.SetInteraction(keyboard + 1, 0, Motion::Now() - std::chrono::seconds(1)); }
        auto* t = l.chrome.RenderTarget(); if (!t) return false;
        t->BeginDraw(); PaintContent(l, Motion::Now() + std::chrono::seconds(1)); t->EndDraw();
        const bool ok = SUCCEEDED(l.chrome.SavePng(png)); l.chrome.Dispose(); return ok;
    }
    std::vector<Accessibility::Node> AccessibleNodes(int index) const { return Nodes(index); }
    // fromChecked: a keyboard-opened list (a select's options) starts on its checked row, not the first.
    int Track(const std::vector<Item>& items, POINT at, const RECT* exclude = nullptr, bool keyboard = false, bool reduced = false, bool alignRight = false, bool fromChecked = false) {
        if (!owner_ || items.empty() || depth_) return 0;
        result_ = 0; done_ = false; reduced_ = reduced; choice_ = {}; keyedChoice_ = keyboard; outside_ = false; outsideOn_ = nullptr;
        int flipX = at.x, flipY = at.y;
        const bool fromRight = exclude && alignRight;
        if (exclude) { at = {fromRight ? exclude->right : exclude->left, exclude->bottom}; flipX = fromRight ? exclude->right : exclude->right; flipY = exclude->top; }
        atLeast_ = fromRight ? (exclude->right - exclude->left) * 96.f / std::max(96u, GetDpiForWindow(owner_)) : 0;
        Open(0, items, at, flipX, flipY, true, fromRight);
        if (!depth_) return 0;
        if (keyboard) {
            int start = -1;
            if (fromChecked) for (size_t i = 0; i < items.size(); ++i) if (items[i].checked && Selectable(items[i])) { start = static_cast<int>(i); break; }
            if (start >= 0) SetHover(0, start, true); else Move(0, 1, true);
        }
        MSG msg;
        while (!done_ && depth_ && GetMessageW(&msg, nullptr, 0, 0) > 0) {
            // A press outside every level dismisses the menu and is swallowed, like Windows menus.
            const bool press = msg.message == WM_LBUTTONDOWN || msg.message == WM_RBUTTONDOWN || msg.message == WM_MBUTTONDOWN ||
                               msg.message == WM_NCLBUTTONDOWN || msg.message == WM_NCRBUTTONDOWN || msg.message == WM_NCMBUTTONDOWN;
            if (press && !LevelOf(msg.hwnd)) { outside_ = true; outsideOn_ = msg.hwnd; Finish(0); break; }
            if (msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN) { if (Key(msg.wParam)) continue; }
            if (msg.message == WM_MOUSEWHEEL) { Wheel(GET_WHEEL_DELTA_WPARAM(msg.wParam), {GET_X_LPARAM(msg.lParam), GET_Y_LPARAM(msg.lParam)}); continue; }   // QA Fenêtres 2
            if (msg.message == WM_CHAR || msg.message == WM_SYSCHAR || msg.message == WM_KEYUP || msg.message == WM_SYSKEYUP) continue;
            TranslateMessage(&msg); DispatchMessageW(&msg);
            if (msg.message == WM_QUIT) { PostQuitMessage(static_cast<int>(msg.wParam)); break; }
        }
        CloseFrom(0); if (highlighted_ && onHighlight) onHighlight(nullptr); highlighted_ = nullptr;
        return result_;
    }
};
} // namespace ContextMenu
} // namespace NativeChrome
