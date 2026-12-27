#pragma once
#include "i18n.h"
// Our print window (#121):
//   « Proposition — Impression · A (avec aperçu) »: the window;
//   « Proposition — Impression · états »: its states, (issue #121):
//   1 page choice by ticking thumbnails, 2 range outside the document, 3 a printer in
//   landscape, 4 the printer list without any printer, 5 preview being prepared, 6 preview unavailable,
//   7 / 8 printing and print error (C8 toasts, src/print-integration.h), 9 hover and keyboard focus, 10 narrow
//   window. Values read with get_jsx (never from a capture) and noted beside each constant.
//
// The sheet on the left is the real document as it will print (src/print-preview.h rasterizes the engine's PDF);
// the settings on the right are Imprimante, Pages (Toutes / Choisir), Orientation (Portrait / Paysage),
// « Couleurs et images de fond », then « Annuler » and « Enregistrer » (« Imprimer » for a printer).
// What the boards do not show (listed): scrolling of a long thumbnail grid and of a long
// printer list, keyboard focus of a thumbnail, landscape thumbnails, the printer list with printers installed.
//
// Window model (as Modal::Dialog, src/modal.h): two owned shadowless popups — the scrim (per-pixel alpha so its
// bottom corners follow the page's rounded corners) swallowing pointer input on the page area, and the panel; the
// printer list is drawn inside the panel (state 4 fits it there). Show returns at once; exactly one of
// Hooks::accept / Hooks::cancel runs per Show. Échap = Annuler (or closes the list), Entrée = the focused control
// (the primary button by default), Tab / Maj+Tab cycle, ← → move a segmented choice or the preview page, ↑ ↓ Alt+↓
// F4 open the printer list, arrows + Espace tick thumbnails. Motion: 150 ms opacity (+4 DIP rise) in, 120 ms out;
// reduced motion: opacity only.
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <d2d1.h>
#include <dwrite.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "modal.h"

namespace NativeChrome {
namespace PrintDialog {
namespace Board {
// Two columns (tour4 s1-t2, « Impression »): the page as it will print, on the frame's colour, and the settings, 320 wide.
inline constexpr float width = 820, height = 560, border = 0, borderInk = 0x14 / 255.f;
inline constexpr float scrim = DialogKit::Board::scrim, inset = 16;   // the window keeps 16 from the page area's edges when it is short
inline constexpr float previewWidth = 500, previewPad = 24, previewTop = 20, previewGap = 14;
inline constexpr float slotHeight = 476, sheetRadius = 0;
inline constexpr float pager = 28, pagerGap = 12, pagerGlyph = 20, pagerOn = Design::Text::label, pagerOff = Design::Text::disabled;
// Settings column: title row 56; a name 12/16 in the second ink, 6, its control 36; 16 between two of them (less when the
// window is short or when the page numbers are asked for).
inline constexpr float pad = 16, header = 60, gap = 16, gapMin = 5, labelLine = 16, labelGap = 6, fieldGap = 8;
inline constexpr float control = 36, selectPad = 12, selectGap = 8, caret = 20;
inline constexpr float action = DialogKit::Board::button, buttonGap = 8, close = 32;
inline constexpr float label = Design::Text::label, subtitle = Design::Text::label;
inline constexpr float disabledPrimary = .5f, caretHeight = 16;
// Thumbnails (« Choisir »): three columns of 128 (gap 16), rows gap 12; sheet 120 wide; its number 8 under it; ticked: lavender
// outline 2, offset 2; not ticked: 60 %; box 18 at 6 / 6 from the top-right.
inline constexpr int thumbColumns = 3;
inline constexpr float thumbItem = 128, thumbGap = 16, gridWidth = thumbColumns * thumbItem + (thumbColumns - 1) * thumbGap, thumbRowGap = 12, thumbWidth = 120, thumbNumberGap = 8, thumbNumber = 16;
inline constexpr float thumbOutline = 2, thumbOffset = 2, thumbOff = .6f, thumbBox = 18, thumbBoxInset = 6, thumbGlyph = 11, thumbBoxRing = 1.5f; inline constexpr Design::Radius::Corner thumbBoxRadius{4};
inline constexpr float skeletonPadY = 28, skeletonPadX = 26, skeletonGap = 12;   // the sheet while its page is prepared
inline constexpr float unavailableWidth = 336, unavailableGap = 6;
// A list opened by a select, in the panel: rows 36, a separator, a note.
inline constexpr float listTop = 4, listPad = 6, listGap = 2, listRow = 36, listRowPad = 10, listRowGap = 10;
inline constexpr float listSeparatorY = 4, listSeparatorX = 8, listNotePadY = 6, listCheck = 16, listExternal = 16;
// Narrow page area: one column 400 wide; header: title, count, and the « Aperçu » chip at the right.
inline constexpr float narrowBelow = 852, narrowWidth = 400, narrowHeadGap = 12, chipPad = 4, chipPadRight = 8, chipGap = 8, chipSheetW = 32, chipSheetH = 44; inline float &chipRadius = Design::Radius::control;
inline constexpr float enterMs = 150, exitMs = 120, enterRise = 4;
inline constexpr DialogKit::Style help{14, 20}, thumbNumberStyle{12, 16, true}, listText{14, 18}, unavailableTitle{14, 20, true}, chipText{12, 16, true};
}
namespace Glyph {   // the boards' SVG exports (Phosphor, viewBox 0 0 256 256)
inline constexpr const char* previous = "fae:gauche";
inline constexpr const char* next = DialogKit::Glyph::caretRight;
inline constexpr const char* caret = DialogKit::Glyph::caretDown;
inline constexpr const char* check = DialogKit::Glyph::check;
inline constexpr const char* warning = "fae:cerclebang";
inline constexpr const char* external = "fae:ouvrir";
}

// Page ranges as the engine reads them (ICoreWebView2PrintSettings2::PageRanges): items separated
// by commas, each « n », « a-b », « -b » (from 1), « a- » (to the end) or « - »; spaces ignored;
// pages from 1 to `total`, a ≤ b. `pages` receives the 0-based pages, ascending, without repeats.
// `beyond` (optional) tells that the text is well formed but names a page after the last one.
inline bool ParseRanges(const std::wstring& text, int total, std::vector<int>* pages = nullptr, bool* beyond = nullptr) {
    if (beyond) *beyond = false;
    if (total < 1) return false;
    std::vector<bool> on(static_cast<size_t>(total), false); bool any = false, past = false;
    size_t i = 0; const size_t n = text.size();
    auto space = [&] { while (i < n && (text[i] == L' ' || text[i] == L'\t' || text[i] == 0xA0 || text[i] == 0x202F)) ++i; };
    auto dash = [](wchar_t c) { return c == L'-' || c == 0x2010 || c == 0x2011 || c == 0x2012 || c == 0x2013 || c == 0x2014 || c == 0x2212; };
    auto number = [&](long long& v) { const size_t from = i; v = 0; while (i < n && text[i] >= L'0' && text[i] <= L'9') { v = std::min<long long>(v * 10 + (text[i] - L'0'), 1000000000LL); ++i; } return i > from; };
    for (;;) {
        space(); long long a = 0, b = 0; const bool hasA = number(a); space();
        if (i < n && dash(text[i])) { ++i; space(); const bool hasB = number(b); if (!hasA) a = 1; if (!hasB) b = total; }
        else { if (!hasA) return false; b = a; }
        if (a < 1 || b < a) return false;
        if (a > total || b > total) past = true;
        else for (long long p = a; p <= b; ++p) on[static_cast<size_t>(p - 1)] = true;
        any = true; space();
        if (i == n) break;
        if (text[i] != L',') return false;
        ++i;
    }
    if (!any) return false;
    if (past) { if (beyond) *beyond = true; return false; }
    if (pages) { pages->clear(); for (int p = 0; p < total; ++p) if (on[static_cast<size_t>(p)]) pages->push_back(p); }
    return true;
}
// The field's text for ticked pages (0-based): runs of 3 or more become « a-b », pairs stay « a, b » (« 1-3, 5 »).
inline std::wstring FormatRanges(const std::vector<int>& pages) {
    std::wstring out; size_t i = 0;
    while (i < pages.size()) {
        size_t j = i; while (j + 1 < pages.size() && pages[j + 1] == pages[j] + 1) ++j;
        auto add = [&](const std::wstring& s) { if (!out.empty()) out += L", "; out += s; };
        if (j - i >= 2) add(std::to_wstring(pages[i] + 1) + L"-" + std::to_wstring(pages[j] + 1));
        else for (size_t k = i; k <= j; ++k) add(std::to_wstring(pages[k] + 1));
        i = j + 1;
    }
    return out;
}
// window.print() of a page's top document opens our window: a script added to every document replaces it by a
// message to the browser (src/print-integration.h). Frames keep the engine's own print (the engine prints the
// top document only). The function keeps its name and length so pages see a function named print.
inline constexpr wchar_t PageScript[] = LR"JS((()=>{try{if(window!==window.top)return;const w=window.chrome&&window.chrome.webview;if(!w||typeof w.postMessage!=='function')return;const post=w.postMessage.bind(w);
const print=function print(){try{post('fae-print');}catch(_){}};Object.defineProperty(window,'print',{value:print,writable:true,configurable:true,enumerable:true});}catch(_){}})())JS";
inline constexpr wchar_t PageMessage[] = L"fae-print";
// The text handed to the engine: typographic dashes become '-', no-break spaces become spaces.
inline std::wstring EngineRanges(const std::wstring& text) {
    std::wstring out; out.reserve(text.size());
    for (wchar_t c : text) out += (c == 0x2010 || c == 0x2011 || c == 0x2012 || c == 0x2013 || c == 0x2014 || c == 0x2212) ? L'-' : (c == 0xA0 || c == 0x202F || c == L'\t') ? L' ' : c;
    return out;
}
// The sheet in its slot: paper `w` × `h` (any unit, portrait), turned for landscape, as large as the
// slot allows, centred (A4 portrait fills the 396 height, 280 wide; landscape 312 × 221).
inline D2D1_RECT_F SheetIn(D2D1_RECT_F slot, float w, float h, bool landscape) {
    if (w <= 0 || h <= 0) { w = 210; h = 297; }
    if (landscape) std::swap(w, h);
    const float sw = slot.right - slot.left, sh = slot.bottom - slot.top, k = std::min(sw / w, sh / h);
    const float rw = std::round(w * k), rh = std::round(h * k);
    const float x = slot.left + std::round((sw - rw) / 2), y = slot.top + std::round((sh - rh) / 2);
    return {x, y, x + rw, y + rh};
}

// The papers « Enregistrer en PDF » offers (mm, portrait); a printer keeps its own.
struct Paper { const wchar_t* name; float w, h; };
inline const std::vector<Paper>& Papers() { static const std::vector<Paper> p{{L"A4", 210, 297}, {L"A3", 297, 420}, {L"A5", 148, 210}, {nullptr, 215.9f, 279.4f}, {nullptr, 215.9f, 355.6f}}; return p; }
inline std::wstring PaperName(size_t i) { const auto& p = Papers(); return p[i].name ? p[i].name : i == 3 ? TR(print_paper_letter) : TR(print_paper_legal); }
enum Margins { MarginsNormal, MarginsNarrow, MarginsNone, MarginsWide };
inline double MarginInches(int m) { return m == MarginsNarrow ? .2 : m == MarginsNone ? 0 : m == MarginsWide ? 1 : .4; }   // normal: the engine's own 1 cm
struct State {
    std::vector<std::wstring> printers;   // shown names, in list order (« Enregistrer en PDF » first)
    int pdf = 0;                          // the entry that saves a PDF (« Enregistrer en PDF »)
    int printer = 0;
    bool chooseRange = false; std::wstring ranges;
    bool landscape = false, backgrounds = true;
    float paperWidth = 210, paperHeight = 297;   // the chosen destination's paper, portrait (mm)
    int margins = MarginsNormal;
    bool SavesPdf() const { return printer == pdf; }
    bool NoPrinter() const { return printers.size() <= 1; }
    int PaperIndex() const { const auto& p = Papers(); for (size_t i = 0; i < p.size(); ++i) if (std::fabs(p[i].w - paperWidth) < 1 && std::fabs(p[i].h - paperHeight) < 1) return static_cast<int>(i); return -1; }
};

class Dialog {
public:
    struct Hooks {
        std::function<void()> wake;                                        // the host clock: a frame is wanted
        std::function<void(const State&)> changed;                        // printer, orientation or backgrounds changed: a new document
        std::function<void(int page, UINT width, UINT height)> want;       // a page (0-based) is needed at this pixel size
        std::function<void(const State&)> accept;                          // « Enregistrer » / « Imprimer »
        std::function<void()> cancel;                                      // « Annuler », Échap, Abort
        std::function<void()> addPrinter;                                  // « Ajouter une imprimante… » (state 4)
        std::function<void()> activated;                                   // the window came back to the front (re-read the printers: SetPrinters)
        std::function<bool()> keyboard;                                    // was the host's last input the keyboard?
    };
    // Focus / hit ids (stable; tests and UIA).
    enum Hit { None = 0, PreviousHit = 1, NextHit, PrinterHit, PaperHit, MarginsHit, CloseHit, AllPagesHit = 10, ChoosePagesHit, PortraitHit = 20, LandscapeHit, BackgroundsHit = 30,
               CancelHit = 40, AcceptHit, RangeStop = 50, GridStop = 60, ColumnHit = 70, ThumbBase = 10000, ListBase = 20000 };
    static int ThumbHit(int page) { return ThumbBase + page; }
    static bool IsThumb(int hit) { return hit >= ThumbBase && hit < ListBase; }
    static int ListHit(size_t row) { return ListBase + static_cast<int>(row); }
    static bool IsList(int hit) { return hit >= ListBase; }
    enum class Mode { Sheet, Grid, Unavailable };
    // Offscreen render options (tests and the Designer bot's references).
    struct Render { bool narrow = false, unavailable = false, listOpen = false, rangeFocus = false; int hover = 0, focus = 0, listHighlight = -1; float scroll = 0; };
private:
    using Kit = DialogKit::Kit;
    struct Box { int hit = 0; D2D1_RECT_F r{}; };
    struct Page { UINT width = 0, height = 0; std::vector<BYTE> pixels; ID2D1Bitmap* bitmap = nullptr; ID2D1RenderTarget* owner = nullptr; };
    enum class RowKind { Choice, Separator, Note, Add };
    struct ListRow { RowKind kind = RowKind::Choice; int value = -1;   /* the printer, the paper or the margins */ std::wstring text; D2D1_RECT_F r{}; };
    HWND hwnd_ = nullptr, scrim_ = nullptr, owner_ = nullptr, restore_ = nullptr, range_ = nullptr; HINSTANCE instance_ = nullptr;
    Chrome chrome_; Kit kit_; Motion::State motion_; Hooks hooks_; Accessibility::Bridge uia_;
    Chrome* pc_ = &chrome_; UINT offscreenDpi_ = 0; std::wstring root_;
    State state_; RECT area_{};
    bool open_ = false, closing_ = false, keyboard_ = true, reduced_ = false, rangeFocus_ = false, headless_ = false;   // headless_: tests drive the logic without showing or focusing anything
    bool narrow_ = false, unavailable_ = false, listOpen_ = false;
    int hover_ = 0, pressed_ = 0, focus_ = 0, listHighlight_ = -1, listFor_ = PrinterHit, gridFocus_ = 0;
    Motion::Tween fade_;
    int total_ = -1, index_ = 0; std::vector<int> visible_; std::map<int, Page> pages_;
    std::vector<Box> boxes_; std::vector<ListRow> rows_; float scroll_ = 0, gridHeight_ = 0, listScroll_ = 0, listContent_ = 0;
    // Geometry of the current layout (DIP, panel-local, border included).
    float width_ = Board::width, height_ = Board::height, setLeft_ = 0, setWidth_ = 0;
    float titleTop_ = 0, printerTop_ = 0, pagesTop_ = 0, orientationTop_ = 0, paperTop_ = 0, marginsTop_ = 0, checkTop_ = 0, actionsTop_ = 0;
    D2D1_RECT_F sheet_{}, chip_{}, list_{};
    DialogKit::EditField field_; HFONT font_ = nullptr;
    Motion::Spring backgrounds_{.004f};   // the switch sliding
    // Scrim surface (premultiplied, the darkest tone, rounded bottom corners), uploaded with UpdateLayeredWindow.
    HDC scrimDc_ = nullptr; HBITMAP scrimBitmap_ = nullptr; HGDIOBJ scrimOld_ = nullptr; int scrimW_ = 0, scrimH_ = 0;
    // Fade bookkeeping. `settled_`: a frame has landed the fade's final value (full opacity, final place). Until then
    // NextWake keeps asking for frames, so a frame that comes after the fade's end still lands it (night 24/11: the
    // first frames came late while the window opened and the panel and the scrim stayed at the first frame's 15 %).
    bool settled_ = true; BYTE alpha_ = 0, scrimAlpha_ = 0;
    // UIA keys of the nodes that are not hit ids. Never a Hit value: PreviousHit is 1, and a group keyed 1 made the tree
    // loop (window -> sheet -> window...: a UIA client walked ~1000 nodes in 9 s, release 25/11).
    static constexpr long long GroupKey = 90, PagerTextKey = 91, SheetKey = 92, ChipKey = 93;

    UINT Dpi() const { return offscreenDpi_ ? offscreenDpi_ : GetDpiForWindow(hwnd_ ? hwnd_ : owner_); }
    int Px(float dip) const { return static_cast<int>(std::lround(dip * Dpi() / 96.f)); }
    float Dip(int px) const { return px * 96.f / Dpi(); }
    static constexpr float B = Board::border;
    // ---- state ---------------------------------------------------------------------------------------
    bool Loading() const { return total_ < 1 && !unavailable_; }
    bool RangeBeyond() const { bool beyond = false; return state_.chooseRange && total_ >= 1 && !state_.ranges.empty() && !ParseRanges(state_.ranges, total_, nullptr, &beyond) && beyond; }
    bool RangeError() const { return state_.chooseRange && total_ >= 1 && !state_.ranges.empty() && !ParseRanges(state_.ranges, total_); }
    bool RangeValid() const { return !state_.chooseRange || (total_ >= 1 && ParseRanges(state_.ranges, total_)) || (unavailable_ && !state_.ranges.empty()); }
    std::vector<int> Ticked() const { std::vector<int> p; if (total_ >= 1 && state_.chooseRange) ParseRanges(state_.ranges, total_, &p); return p; }
    Mode PreviewMode() const { if (unavailable_) return Mode::Unavailable; if (state_.chooseRange && total_ >= 1 && !RangeError()) return Mode::Grid; return Mode::Sheet; }
    int Sheets() const { if (total_ < 1) return -1; if (state_.chooseRange && !RangeError()) return static_cast<int>(Ticked().size()); return total_; }
    std::wstring PrimaryLabel() const { return state_.SavesPdf() ? TR(print_save) : TR(print_print); }
    std::wstring PagerText(bool shown = false) const {
        if (Loading()) return TR(print_preparing);
        if (shown && total_ >= 1 && !visible_.empty()) return TRF(print_pager, std::to_wstring(index_ + 1), std::to_wstring(visible_.size()));
        return total_ >= 1 && !visible_.empty() ? TRF(print_page_of, std::to_wstring(index_ + 1), std::to_wstring(visible_.size())) : L"";
    }
    std::wstring Subtitle() const {
        if (unavailable_) return L"";
        if (Loading()) return TR(print_counting);
        const int n = Sheets(); return TRP(print_sheets, n, std::to_wstring(n));
    }
    static bool IsSelect(int hit) { return hit == PrinterHit || hit == PaperHit || hit == MarginsHit; }
    std::wstring SelectText(int hit) const {
        if (hit == PaperHit) { const int i = state_.PaperIndex(); return i >= 0 ? PaperName(static_cast<size_t>(i)) : std::to_wstring(std::lround(state_.paperWidth)) + L" × " + std::to_wstring(std::lround(state_.paperHeight)) + L" mm"; }
        if (hit == MarginsHit) return MarginsName(state_.margins);
        return state_.printer >= 0 && state_.printer < static_cast<int>(state_.printers.size()) ? state_.printers[static_cast<size_t>(state_.printer)] : L"";
    }
    static std::wstring MarginsName(int m) { return m == MarginsNarrow ? TR(print_margins_narrow) : m == MarginsNone ? TR(print_margins_none) : m == MarginsWide ? TR(print_margins_wide) : TR(print_margins_normal); }
    int ChosenValue() const { return listFor_ == PaperHit ? state_.PaperIndex() : listFor_ == MarginsHit ? state_.margins : state_.printer; }
    // What the « Pages » line says at its right once « Choisir » is on: how to write, how many sheets, or what is wrong.
    std::wstring RangeNote() const { if (RangeBeyond()) return TRP(print_range_beyond, total_, std::to_wstring(total_)); return total_ < 1 || state_.ranges.empty() || RangeError() ? std::wstring(TR(print_range_help)) : Subtitle(); }
    bool Enabled(int hit) const {
        if (!hit) return false;
        if (hit == PreviousHit) return !narrow_ && PreviewMode() == Mode::Sheet && total_ >= 1 && index_ > 0;
        if (hit == NextHit) return !narrow_ && PreviewMode() == Mode::Sheet && total_ >= 1 && index_ + 1 < static_cast<int>(visible_.size());
        if (hit == AcceptHit) return RangeValid();
        if (hit == PaperHit) return state_.SavesPdf();
        if (hit == CloseHit) return !narrow_;
        if (hit == GridStop || IsThumb(hit)) return !narrow_ && PreviewMode() == Mode::Grid;
        if (IsList(hit)) { const size_t i = static_cast<size_t>(hit - ListBase); return listOpen_ && i < rows_.size() && (rows_[i].kind == RowKind::Choice || rows_[i].kind == RowKind::Add); }
        return true;
    }
    D2D1_RECT_F Find(int hit) const { for (auto& b : boxes_) if (b.hit == hit) return b.r; return {}; }
    int HitAt(float x, float y) const {
        if (listOpen_) { for (size_t i = 0; i < rows_.size(); ++i) if (Enabled(ListHit(i)) && DialogKit::Inside(rows_[i].r, x, y) && y >= list_.top && y < list_.bottom) return ListHit(i); return DialogKit::Inside(list_, x, y) ? -1 : -2; }
        for (auto it = boxes_.rbegin(); it != boxes_.rend(); ++it) if (DialogKit::Inside(it->r, x, y)) return it->hit;
        return 0;
    }
    // ---- geometry --------------------------------------------------------------------------------------
    float ThumbHeight() const { float w = state_.paperWidth > 0 ? state_.paperWidth : 210, h = state_.paperHeight > 0 ? state_.paperHeight : 297; if (state_.landscape) std::swap(w, h); return std::round(Board::thumbWidth * h / w); }
    float ThumbItemHeight() const { return ThumbHeight() + Board::thumbNumberGap + Board::thumbNumber; }
    D2D1_RECT_F ColumnInner() const { return {Board::previewPad, Board::previewTop, Board::previewWidth - Board::previewPad, height_ - Board::previewTop}; }
    static D2D1_RECT_F Around(D2D1_RECT_F a, D2D1_RECT_F b) { return {a.left - NativeChrome::Kit::segmentPad, a.top - NativeChrome::Kit::segmentPad, b.right + NativeChrome::Kit::segmentPad, b.bottom + NativeChrome::Kit::segmentPad}; }
    D2D1_RECT_F RangeBox() const { const float top = ControlBox(pagesTop_).bottom + Board::fieldGap; return {setLeft_, top, setLeft_ + setWidth_, top + Board::control}; }
    D2D1_RECT_F ControlBox(float labelTop) const { const float top = labelTop + Board::labelLine + Board::labelGap; return {setLeft_, top, setLeft_ + setWidth_, top + Board::control}; }
    void Layout() {
        boxes_.clear();
        width_ = narrow_ ? Board::narrowWidth : Board::width;
        setLeft_ = narrow_ ? Board::pad : Board::previewWidth + Board::pad; setWidth_ = width_ - Board::pad - setLeft_;
        // The window keeps its height; the space between two settings gives way (« Choisir » adds its field, a short page area takes some).
        const bool paper = state_.SavesPdf(); const float header = narrow_ ? Board::pad + Board::chipSheetH + 2 * Board::chipPad + Board::pad : Board::header, extra = state_.chooseRange ? Board::fieldGap + Board::control : 0;
        const int fields = paper ? 5 : 4; const float fixed = header + fields * (Board::labelLine + Board::labelGap + Board::control) + extra + Board::control + Board::action + Board::pad;
        const float room = area_.bottom > area_.top ? Dip(area_.bottom - area_.top) - (narrow_ ? 2 * Board::inset : 0) : Board::height;
        const float want = narrow_ ? fixed + (fields + 1) * Board::gap : Board::height; height_ = std::max(std::min(want, room), fixed + (fields + 1) * Board::gapMin);
        const float gap = std::min(Board::gap, std::floor((height_ - fixed) / (fields + 1)));
        titleTop_ = narrow_ ? Board::pad : (Board::header - DialogKit::Type::title.line) / 2;
        if (narrow_) {
            const float cw = Board::chipPad + Board::chipSheetW + Board::chipGap + kit_.Width(TR(print_preview_chip), Board::chipText) + Board::chipPadRight;
            chip_ = {setLeft_ + setWidth_ - cw, titleTop_, setLeft_ + setWidth_, titleTop_ + Board::chipSheetH + 2 * Board::chipPad};
        } else { chip_ = {}; boxes_.push_back({CloseHit, {width_ - Board::pad + 6 - Board::close, (Board::header - Board::close) / 2, width_ - Board::pad + 6, (Board::header + Board::close) / 2}}); }
        float y = header;
        auto field = [&](float& top) { top = y; y += Board::labelLine + Board::labelGap + Board::control + gap; };
        auto segments = [&](float labelTop, int first) { for (int k = 0; k < 2; ++k) boxes_.push_back({first + k, NativeChrome::Kit::SegmentBox(ControlBox(labelTop), 2, k)}); };
        field(printerTop_); boxes_.push_back({PrinterHit, ControlBox(printerTop_)});
        field(pagesTop_); segments(pagesTop_, AllPagesHit); y += extra;
        field(orientationTop_); segments(orientationTop_, PortraitHit);
        if (paper) { field(paperTop_); boxes_.push_back({PaperHit, ControlBox(paperTop_)}); }
        field(marginsTop_); boxes_.push_back({MarginsHit, ControlBox(marginsTop_)});
        checkTop_ = y; boxes_.push_back({BackgroundsHit, {setLeft_, checkTop_, setLeft_ + setWidth_, checkTop_ + Board::control}});
        actionsTop_ = height_ - Board::pad - Board::action;
        const float bw = (setWidth_ - Board::buttonGap) / 2;
        boxes_.push_back({AcceptHit, {setLeft_ + setWidth_ - bw, actionsTop_, setLeft_ + setWidth_, actionsTop_ + Board::action}});
        boxes_.push_back({CancelHit, {setLeft_, actionsTop_, setLeft_ + bw, actionsTop_ + Board::action}});
        // Preview column (wide only).
        sheet_ = {};
        if (!narrow_) {
            const auto inner = ColumnInner(); const float innerH = inner.bottom - inner.top;
            boxes_.push_back({ColumnHit, {0, 0, Board::previewWidth, height_}}); const float slot = std::min(Board::slotHeight, innerH - Board::pager - Board::previewGap);
            switch (PreviewMode()) {
            case Mode::Unavailable: { const float l = std::round((Board::previewWidth - Board::unavailableWidth) / 2); sheet_ = {l, inner.top, l + Board::unavailableWidth, inner.bottom}; break; }
            case Mode::Grid: {
                const int rows = (total_ + Board::thumbColumns - 1) / Board::thumbColumns; const float ih = ThumbItemHeight();
                gridHeight_ = rows * ih + std::max(0, rows - 1) * Board::thumbRowGap;
                scroll_ = std::clamp(scroll_, 0.f, std::max(0.f, gridHeight_ - innerH));
                const float top = gridHeight_ <= innerH ? inner.top + std::round((innerH - gridHeight_) / 2) : inner.top - scroll_;
                const float x0 = std::round((Board::previewWidth - Board::gridWidth) / 2);
                boxes_.push_back({GridStop, {x0, inner.top, x0 + Board::gridWidth, inner.bottom}});
                for (int p = 0; p < total_; ++p) {
                    const float x = x0 + (p % Board::thumbColumns) * (Board::thumbItem + Board::thumbGap) + (Board::thumbItem - Board::thumbWidth) / 2, ty = top + (p / Board::thumbColumns) * (ih + Board::thumbRowGap);
                    const D2D1_RECT_F r{x, ty, x + Board::thumbWidth, ty + ThumbHeight()};
                    if (r.bottom > 0 && r.top < height_) boxes_.push_back({ThumbHit(p), r});
                }
                break;
            }
            case Mode::Sheet: {
                const auto s = SheetIn({inner.left, inner.top, inner.right, inner.top + slot}, state_.paperWidth, state_.paperHeight, state_.landscape);
                const float sw = s.right - s.left, sh = s.bottom - s.top, group = sh + Board::previewGap + Board::pager;
                const float top = inner.top + std::round((innerH - group) / 2), left = std::round((Board::previewWidth - sw) / 2);
                sheet_ = {left, top, left + sw, top + sh};
                const float tw = kit_.Width(PagerText(true), DialogKit::Type::body), w = Board::pager * 2 + Board::pagerGap * 2 + tw;
                const float px = std::round((Board::previewWidth - w) / 2), py = sheet_.bottom + Board::previewGap;
                boxes_.push_back({PreviousHit, {px, py, px + Board::pager, py + Board::pager}});
                boxes_.push_back({NextHit, {px + w - Board::pager, py, px + w, py + Board::pager}});
                break;
            }
            }
        }
        LayoutList();
    }
    // ---- the lists of the three selects -------------------------------------------------------------------
    void BuildRows() {
        rows_.clear(); auto choice = [&](int value, const std::wstring& text) { ListRow r; r.value = value; r.text = text; rows_.push_back(r); };
        if (listFor_ == PaperHit) { for (size_t i = 0; i < Papers().size(); ++i) choice(static_cast<int>(i), PaperName(i)); return; }
        if (listFor_ == MarginsHit) { for (int m : {MarginsNormal, MarginsNarrow, MarginsWide, MarginsNone}) choice(m, MarginsName(m)); return; }
        choice(state_.pdf, state_.pdf >= 0 && state_.pdf < static_cast<int>(state_.printers.size()) ? state_.printers[static_cast<size_t>(state_.pdf)] : L"");
        ListRow sep; sep.kind = RowKind::Separator; rows_.push_back(sep);
        if (state_.NoPrinter()) {
            ListRow note; note.kind = RowKind::Note; note.text = TR(print_no_printer); rows_.push_back(note);
            ListRow add; add.kind = RowKind::Add; add.text = TR(print_add_printer); rows_.push_back(add);
        } else for (size_t i = 0; i < state_.printers.size(); ++i) if (static_cast<int>(i) != state_.pdf) choice(static_cast<int>(i), state_.printers[i]);
    }
    float RowHeight(const ListRow& r) const { return r.kind == RowKind::Separator ? 2 * Board::listSeparatorY + 1 : r.kind == RowKind::Note ? 2 * Board::listNotePadY + Board::listText.line : Board::listRow; }
    void LayoutList() {
        if (!listOpen_) { list_ = {}; return; }
        const auto sel = Find(listFor_); float content = 0;
        for (size_t i = 0; i < rows_.size(); ++i) content += (i ? Board::listGap : 0) + RowHeight(rows_[i]);
        listContent_ = content;
        const float full = 2 * (B + Board::listPad) + content, under = height_ - 8 - sel.bottom - Board::listTop; const bool up = full > under && sel.top > height_ - sel.bottom;   // opens upwards when there is more room there; a long list scrolls inside the panel
        const float h = std::min(full, std::max(Board::listRow + 2 * (B + Board::listPad), up ? sel.top - Board::listTop - 8 : under)), top = up ? sel.top - Board::listTop - h : sel.bottom + Board::listTop;
        list_ = {sel.left, top, sel.right, top + h};
        listScroll_ = std::clamp(listScroll_, 0.f, std::max(0.f, full - h));
        float y = list_.top + B + Board::listPad - listScroll_;
        for (auto& r : rows_) { const float rh = RowHeight(r); r.r = {list_.left + B + Board::listPad, y, list_.right - B - Board::listPad, y + rh}; y += rh + Board::listGap; }
    }
    void OpenList(int hit, bool keyboard) {
        if (listOpen_ || !open_) return;
        listFor_ = hit; BuildRows(); listOpen_ = true; listScroll_ = 0; keyboard_ = keyboard; focus_ = hit; Layout();
        listHighlight_ = -1; for (size_t i = 0; i < rows_.size(); ++i) if (rows_[i].kind == RowKind::Choice && rows_[i].value == ChosenValue()) listHighlight_ = static_cast<int>(i);
        if (listHighlight_ < 0) listHighlight_ = 0;
        InvalidateRect(hwnd_, nullptr, FALSE); if (uia_.Listening()) uia_.ChildrenChanged(GroupKey);
    }
    void CloseList() { if (!listOpen_) return; listOpen_ = false; listHighlight_ = -1; Layout(); InvalidateRect(hwnd_, nullptr, FALSE); if (uia_.Listening()) uia_.ChildrenChanged(GroupKey); }
    void MoveHighlight(int step) {
        if (!listOpen_ || rows_.empty()) return; int i = listHighlight_;
        for (size_t guard = 0; guard < rows_.size(); ++guard) { i = std::clamp(i + step, 0, static_cast<int>(rows_.size()) - 1); if (Enabled(ListHit(static_cast<size_t>(i)))) { listHighlight_ = i; break; } if (i == 0 || i == static_cast<int>(rows_.size()) - 1) break; }
        // keep the highlighted row in view
        if (listHighlight_ >= 0) { const auto r = rows_[static_cast<size_t>(listHighlight_)].r; const float top = list_.top + B + Board::listPad, bottom = list_.bottom - B - Board::listPad;
            if (r.top < top) listScroll_ -= top - r.top; else if (r.bottom > bottom) listScroll_ += r.bottom - bottom; LayoutList(); }
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
    void ChooseRow(int row) {
        if (row < 0 || row >= static_cast<int>(rows_.size())) return;
        const ListRow r = rows_[static_cast<size_t>(row)];
        CloseList(); FocusStop(listFor_);
        if (r.kind == RowKind::Add) { if (hooks_.addPrinter) hooks_.addPrinter(); return; }
        if (r.kind != RowKind::Choice || r.value == ChosenValue()) return;
        if (listFor_ == PaperHit) { const auto& p = Papers()[static_cast<size_t>(r.value)]; state_.paperWidth = p.w; state_.paperHeight = p.h; }
        else if (listFor_ == MarginsHit) state_.margins = r.value;
        else state_.printer = r.value;
        if (listFor_ != PrinterHit) { ClearPages(); total_ = -1; unavailable_ = false; Recompute(); }
        Changed(true);   // the host answers with the destination's paper (SetPaper) and a new document
    }
    // ---- preview pages -------------------------------------------------------------------------------
    void Recompute() {
        visible_.clear();
        if (total_ >= 1 && !(state_.chooseRange && ParseRanges(state_.ranges, total_, &visible_))) { visible_.clear(); for (int p = 0; p < total_; ++p) visible_.push_back(p); }
        if (state_.chooseRange && total_ >= 1 && state_.ranges.empty()) { visible_.clear(); for (int p = 0; p < total_; ++p) visible_.push_back(p); }
        index_ = std::clamp(index_, 0, std::max(0, static_cast<int>(visible_.size()) - 1));
        gridFocus_ = std::clamp(gridFocus_, 0, std::max(0, total_ - 1));
    }
    void ReleasePage(Page& p) { if (p.bitmap) p.bitmap->Release(); if (p.owner) p.owner->Release(); p.bitmap = nullptr; p.owner = nullptr; }
    void ClearPages() { for (auto& p : pages_) ReleasePage(p.second); pages_.clear(); }
    UINT ToPx(float dip) const { return static_cast<UINT>(std::max(1L, std::lround(dip * Dpi() / 96.f))); }
    void Ask(int page, UINT w, UINT h) { if (page < 0 || page >= total_ || !hooks_.want) return; auto it = pages_.find(page); if (it == pages_.end() || it->second.width != w || it->second.height != h) hooks_.want(page, w, h); }
    void RequestPages() {
        if (!open_ || total_ < 1 || !hooks_.want || unavailable_) return;
        Layout();
        if (narrow_) { if (!visible_.empty()) Ask(visible_.front(), ToPx(Board::chipSheetW), ToPx(Board::chipSheetH)); }
        else if (PreviewMode() == Mode::Grid) {
            const UINT w = ToPx(Board::thumbWidth), h = ToPx(ThumbHeight());
            for (auto it = boxes_.rbegin(); it != boxes_.rend(); ++it) if (IsThumb(it->hit)) Ask(it->hit - ThumbBase, w, h);   // the last asked is served first
        } else if (!visible_.empty()) {
            const UINT w = ToPx(sheet_.right - sheet_.left), h = ToPx(sheet_.bottom - sheet_.top);
            auto at = [&](int i) { if (i >= 0 && i < static_cast<int>(visible_.size())) Ask(visible_[static_cast<size_t>(i)], w, h); };
            at(index_ + 1); at(index_ - 1); at(index_);   // the host serves the newest wish first: the page on screen
        }
        // Bounded cache: the pages farthest from the one on screen go first.
        const size_t limit = PreviewMode() == Mode::Grid ? 24 : 12;
        while (pages_.size() > limit) {
            const int here = visible_.empty() ? 0 : visible_[static_cast<size_t>(index_)]; auto farthest = pages_.begin();
            for (auto it = pages_.begin(); it != pages_.end(); ++it) if (std::abs(it->first - here) > std::abs(farthest->first - here)) farthest = it;
            ReleasePage(farthest->second); pages_.erase(farthest);
        }
    }
    ID2D1Bitmap* BitmapOf(Page& p) {
        auto* t = pc_->RenderTarget(); if (!t || p.pixels.empty()) return nullptr;
        if (p.bitmap && p.owner == t) return p.bitmap;
        ReleasePage(p);
        if (FAILED(t->CreateBitmap(D2D1::SizeU(p.width, p.height), p.pixels.data(), p.width * 4, D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), &p.bitmap))) { p.bitmap = nullptr; return nullptr; }
        p.owner = t; t->AddRef(); return p.bitmap;
    }
    void DrawPage(int page, D2D1_RECT_F s, float radius) {
        auto* t = pc_->RenderTarget(); auto it = pages_.find(page); if (it == pages_.end()) return;
        auto* bitmap = BitmapOf(it->second); if (!bitmap) return;
        ID2D1BitmapBrush* brush = nullptr;
        if (FAILED(t->CreateBitmapBrush(bitmap, D2D1::BitmapBrushProperties(D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR), &brush)) || !brush) return;
        const auto size = bitmap->GetSize();
        brush->SetTransform(D2D1::Matrix3x2F::Scale((s.right - s.left) / std::max(1.f, size.width), (s.bottom - s.top) / std::max(1.f, size.height)) * D2D1::Matrix3x2F::Translation(s.left, s.top));
        t->FillRoundedRectangle(NativeUI::Rounded(s, radius, radius), brush); brush->Release();
    }
    // ---- paint helpers -------------------------------------------------------------------------------------
    bool Focused(int hit) const { return keyboard_ && focus_ == hit && (offscreenDpi_ || headless_ || GetFocus() == hwnd_); }
    float HoverOf(int hit, Motion::Time now) const { return std::max(motion_.Visual(hit, now).hover, offscreenDpi_ && hover_ == hit ? 1.f : 0.f); }
        void Opacity(float a, const std::function<void()>& draw) {
        auto* t = pc_->RenderTarget(); ID2D1Layer* layer = nullptr;
        if (a < 1 && SUCCEEDED(t->CreateLayer(nullptr, &layer))) t->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), a), layer);
        draw();
        if (layer) { t->PopLayer(); layer->Release(); }
    }
    void Centred(const std::wstring& text, DialogKit::Style s, float cx, float top, D2D1_COLOR_F c) { const float w = kit_.Width(text, s); kit_.Text(text, s, std::round(cx - w / 2), top, w + 2, c); }
    // ---- paint ----------------------------------------------------------------------------------------------
    void PaintSkeleton(D2D1_RECT_F s) {   // state 5: the sheet's grey shapes
        auto* t = pc_->RenderTarget(); t->PushAxisAlignedClip(s, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        const float l = s.left + Board::skeletonPadX, w = s.right - s.left - 2 * Board::skeletonPadX; float y = s.top + Board::skeletonPadY;
        auto bar = [&](float bw, float bh, unsigned long rgb, float r) { kit_.Fill({l, y, l + bw, y + bh}, r, DialogKit::Rgb(rgb)); y += bh + Board::skeletonGap; };
        bar(180, 12, 0xECECEC, 2); bar(120, 12, 0xECECEC, 2); bar(w, 110, 0xF2F2F2, 2); bar(w, 5, 0xF0F0F0, 1); bar(w, 5, 0xF0F0F0, 1); bar(std::round(w * .7f), 5, 0xF0F0F0, 1);
        t->PopAxisAlignedClip();
    }
    void PaintSheetMode(Motion::Time now) {
        kit_.Fill(sheet_, Board::sheetRadius, D2D1::ColorF(D2D1::ColorF::White));
        if (Loading()) PaintSkeleton(sheet_);
        else if (!visible_.empty()) DrawPage(visible_[static_cast<size_t>(index_)], sheet_, Board::sheetRadius);
        // Pager: arrows hidden while the preview is prepared (their place kept).
        for (int hit : {static_cast<int>(PreviousHit), static_cast<int>(NextHit)}) {
            if (Loading()) break;
            const auto r = Find(hit); const bool on = Enabled(hit); const float h = on ? HoverOf(hit, now) : 0;
            if (h > 0) kit_.Fill(r, Design::Radius::control, DialogKit::Gray(Design::Surface::hover, h));
            kit_.DrawGlyph(hit == PreviousHit ? Glyph::previous : Glyph::next, r, Board::pagerGlyph, DialogKit::White(on ? Board::pagerOn + (1 - Board::pagerOn) * h : Board::pagerOff));
            if (on && Focused(hit)) kit_.FocusFrame(r, Design::Radius::control);
        }
        const auto p = Find(PreviousHit); const std::wstring text = PagerText(true);
        if (!text.empty()) kit_.Text(text, DialogKit::Type::body, p.right + Board::pagerGap, p.top + (Board::pager - DialogKit::Type::body.line) / 2, kit_.Width(text, DialogKit::Type::body) + 2, DialogKit::White(Loading() ? Board::label : 1));
    }
    void PaintGrid() {
        auto* t = pc_->RenderTarget(); const auto ticked = Ticked(); const std::set<int> on(ticked.begin(), ticked.end());
        t->PushAxisAlignedClip({0, 0, Board::previewWidth, height_}, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        for (const auto& box : boxes_) {
            if (!IsThumb(box.hit)) continue;
            const int page = box.hit - ThumbBase; const bool yes = on.count(page) > 0; const auto r = box.r;
            Opacity(yes ? 1 : Board::thumbOff, [&] {
                kit_.Fill(r, Board::sheetRadius, D2D1::ColorF(D2D1::ColorF::White)); DrawPage(page, r, Board::sheetRadius);
                const D2D1_RECT_F cb{r.right - Board::thumbBoxInset - Board::thumbBox, r.top + Board::thumbBoxInset, r.right - Board::thumbBoxInset, r.top + Board::thumbBoxInset + Board::thumbBox};
                if (yes) { kit_.Fill(cb, Board::thumbBoxRadius, Design::Lavender()); kit_.DrawGlyph(Glyph::check, cb, Board::thumbGlyph, DialogKit::Rgb(Design::Palette::onLavender)); }
                else { kit_.Fill(cb, Board::thumbBoxRadius, DialogKit::White(1)); auto* br = pc_->SolidBrush(); br->SetColor(D2D1::ColorF(0, 0, 0, 0x66 / 255.f)); const float h = Board::thumbBoxRing / 2;
                       t->DrawRoundedRectangle(NativeUI::Rounded({cb.left + h, cb.top + h, cb.right - h, cb.bottom - h}, Board::thumbBoxRadius - h, Board::thumbBoxRadius - h), br, Board::thumbBoxRing); }
            });
            if (yes) {   // outline 2 px accent, 2 px away (CSS outline follows the radius: 2 + 2 + 2 outside)
                auto* br = pc_->SolidBrush(); br->SetColor(Design::Lavender()); const float o = Board::thumbOffset + Board::thumbOutline / 2;
                t->DrawRoundedRectangle(NativeUI::Rounded({r.left - o, r.top - o, r.right + o, r.bottom + o}, Board::sheetRadius + o, Board::sheetRadius + o), br, Board::thumbOutline);
            }
            if (Focused(GridStop) && page == gridFocus_) kit_.FocusFrame({r.left - Board::thumbOffset - Board::thumbOutline, r.top - Board::thumbOffset - Board::thumbOutline, r.right + Board::thumbOffset + Board::thumbOutline, r.bottom + Board::thumbOffset + Board::thumbOutline}, Design::Radius::control);   // not on the board
            Centred(std::to_wstring(page + 1), Board::thumbNumberStyle, (r.left + r.right) / 2, r.bottom + Board::thumbNumberGap, DialogKit::White(yes ? 1 : Board::label));
        }
        t->PopAxisAlignedClip();
    }
    void PaintUnavailable() {   // two lines in the empty column: nothing to show, it still prints
        const auto s = sheet_; const std::wstring text = TR(print_unavailable_text); const auto cut = text.find(L'\n');
        const std::wstring a = text.substr(0, cut), b = cut == std::wstring::npos ? L"" : text.substr(cut + 1);
        const float content = Board::unavailableTitle.line + Board::unavailableGap + Board::help.line * (b.empty() ? 1 : 2), cx = (s.left + s.right) / 2;
        float y = s.top + std::round((s.bottom - s.top - content) / 2);
        Centred(TR(print_unavailable_title), Board::unavailableTitle, cx, y, DialogKit::White(1)); y += Board::unavailableTitle.line + Board::unavailableGap;
        Centred(a, Board::help, cx, y, DialogKit::White(Board::label)); if (!b.empty()) Centred(b, Board::help, cx, y + Board::help.line, DialogKit::White(Board::label));
    }
    void PaintChip() {   // state 10: the preview as a thumbnail in the header
        kit_.Fill(chip_, Board::chipRadius, DialogKit::Hollow());
        const D2D1_RECT_F s{chip_.left + Board::chipPad, chip_.top + Board::chipPad, chip_.left + Board::chipPad + Board::chipSheetW, chip_.top + Board::chipPad + Board::chipSheetH};
        kit_.Fill(s, Board::sheetRadius, unavailable_ ? DialogKit::Gray(Design::Surface::pressed) : D2D1_COLOR_F(D2D1::ColorF(D2D1::ColorF::White)));
        if (!unavailable_ && !visible_.empty()) DrawPage(visible_.front(), s, Board::sheetRadius);
        kit_.Text(TR(print_preview_chip), Board::chipText, s.right + Board::chipGap, (chip_.top + chip_.bottom - Board::chipText.line) / 2, chip_.right - s.right, DialogKit::White(Board::subtitle));
    }
    void PaintSegments(int first, const std::wstring& a, const std::wstring& b, bool second, Motion::Time now) {
        NativeChrome::Kit::Segments(*pc_, Around(Find(first), Find(first + 1)));
        for (int k = 0; k < 2; ++k) { const bool on = (k == 1) == second; NativeChrome::Kit::Segment(*pc_, Find(first + k), k ? b : a, on, {on ? 0 : HoverOf(first + k, now), 0, on && (Focused(first) || Focused(first + 1))}); }
    }
    COLORREF FieldColor() const { return DialogKit::OverCanvas(DialogKit::Hollow(), 1); }
    bool RangeHasFocus() const { return range_ ? (headless_ ? rangeFocus_ : GetFocus() == range_) : rangeFocus_; }
    void PaintRange() {
        const auto r = RangeBox(); NativeChrome::Kit::Field(*pc_, r, RangeHasFocus(), RangeError());
        if (!range_ && !state_.ranges.empty()) {   // offscreen render: the EDIT child is not part of the image
            kit_.Text(state_.ranges, DialogKit::Type::field, r.left + Board::selectPad, r.top + (Board::control - DialogKit::Type::field.line) / 2, r.right - r.left - 2 * Board::selectPad, DialogKit::White(1));
            if (rangeFocus_) { const float x = r.left + Board::selectPad + kit_.Width(state_.ranges, DialogKit::Type::field) + 1; kit_.Fill({x, r.top + (Board::control - Board::caretHeight) / 2, x + 1, r.top + (Board::control + Board::caretHeight) / 2}, 0, DialogKit::White(1)); }
        }
    }
    void PaintSelect(int hit, Motion::Time now) {
        const auto r = Find(hit); const float h = std::max({HoverOf(hit, now), motion_.Visual(hit, now).press, listOpen_ && listFor_ == hit ? 1.f : 0.f});
        kit_.Fill(r, Design::Radius::control, DialogKit::Mix(DialogKit::Hollow(), DialogKit::Gray(Design::Surface::hover), h));
        const float tl = r.left + Board::selectPad, tr = r.right - Board::selectPad - Board::caret - Board::selectGap;
        kit_.Text(SelectText(hit), DialogKit::Type::field, tl, r.top + (Board::control - DialogKit::Type::field.line) / 2, tr - tl, DialogKit::White(1));
        kit_.DrawGlyph(Glyph::caret, {r.right - Board::selectPad - Board::caret + 4, r.top, r.right - Board::selectPad + 4, r.bottom}, Board::caret, DialogKit::White(Board::label));
        if (Focused(hit) && !listOpen_) kit_.FocusFrame(r, Design::Radius::control);
    }
    void PaintSettings(Motion::Time now) {
        const float left = setLeft_, w = setWidth_; const float tw = kit_.Width(TR(print_title), DialogKit::Type::title);
        if (narrow_) {
            const float ty = titleTop_ + (chip_.bottom - chip_.top - DialogKit::Type::title.line) / 2;
            kit_.Text(TR(print_title), DialogKit::Type::title, left, ty, tw + 2, DialogKit::White(1));
            kit_.Text(Subtitle(), DialogKit::Type::body, left + tw + Board::narrowHeadGap, ty + 7, chip_.left - left - tw - 2 * Board::narrowHeadGap, DialogKit::White(Board::subtitle));
            PaintChip();
        } else {
            kit_.Text(TR(print_title), DialogKit::Type::title, left, titleTop_, tw + 2, DialogKit::White(1));
            const auto r = Find(CloseHit); const float h = HoverOf(CloseHit, now);
            if (h > 0) kit_.Fill(r, Design::Radius::control, DialogKit::Gray(Design::Surface::hover, h));
            kit_.DrawGlyph(DialogKit::Glyph::close, r, 20, DialogKit::White(Board::label + (1 - Board::label) * h));
            if (Focused(CloseHit)) kit_.FocusFrame(r, Design::Radius::control);
        }
        auto name = [&](const std::wstring& text, float top) { NativeChrome::Kit::Section(*pc_, text, left, top, left + w); };
        name(TR(print_printer), printerTop_); PaintSelect(PrinterHit, now);
        name(TR(print_pages), pagesTop_);
        if (state_.chooseRange) {
            const std::wstring note = RangeNote(); const float nw = std::min(w - 60, pc_->TextWidth(note, 12)); const bool wrong = RangeError(); const auto old = pc_->ink;
            if (wrong) pc_->ink = DialogKit::Danger();
            pc_->Text(note, {left + w - nw - 1, pagesTop_, left + w, pagesTop_ + Board::labelLine}, 12, wrong ? 1.f : Board::label); pc_->ink = old;
        }
        PaintSegments(AllPagesHit, TR(print_pages_all), TR(print_pages_choose_on), state_.chooseRange, now);
        if (state_.chooseRange) PaintRange();
        name(TR(print_orientation), orientationTop_); PaintSegments(PortraitHit, TR(print_portrait), TR(print_landscape), state_.landscape, now);
        if (state_.SavesPdf()) { name(TR(print_paper), paperTop_); PaintSelect(PaperHit, now); }
        name(TR(print_margins), marginsTop_); PaintSelect(MarginsHit, now);
        {
            const auto row = Find(BackgroundsHit); const float to = state_.backgrounds ? 1.f : 0.f;
            if (offscreenDpi_ || !settled_) backgrounds_.Snap(to); else if (std::fabs(backgrounds_.Target() - to) > .5f) backgrounds_.Set(to, now, .22f, reduced_);
            kit_.Text(TR(print_backgrounds), DialogKit::Type::field, left, row.top + (Board::control - DialogKit::Type::field.line) / 2, w - NativeChrome::Kit::switchWidth - 12, DialogKit::White(1));
            kit_.Switch(row, offscreenDpi_ ? to : backgrounds_.Value(now), HoverOf(BackgroundsHit, now));
            if (Focused(BackgroundsHit)) kit_.FocusFrame(Kit::SwitchBox(row), Design::Radius::Of(10));
        }
        const auto cv = motion_.Visual(CancelHit, now), av = motion_.Visual(AcceptHit, now); const bool on = Enabled(AcceptHit);
        kit_.Button(Find(CancelHit), TR(common_cancel), Kit::Tone::Secondary, HoverOf(CancelHit, now), cv.press, Focused(CancelHit), false);
        kit_.Button(Find(AcceptHit), PrimaryLabel(), Kit::Tone::Primary, HoverOf(AcceptHit, now), av.press, on && Focused(AcceptHit), !on);
    }
    void PaintList() {   // state 4
        if (!listOpen_) return;
        auto* t = pc_->RenderTarget();
        kit_.Fill(list_, Design::Radius::popup, DialogKit::Gray(Design::Surface::raised));
        t->PushAxisAlignedClip({list_.left + B, list_.top + B, list_.right - B, list_.bottom - B}, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        for (size_t i = 0; i < rows_.size(); ++i) {
            const auto& r = rows_[i];
            switch (r.kind) {
            case RowKind::Separator: kit_.Fill({r.r.left + Board::listSeparatorX, r.r.top + Board::listSeparatorY, r.r.right - Board::listSeparatorX, r.r.top + Board::listSeparatorY + 1}, 0, DialogKit::Gray(Design::Surface::pressed)); break;
            case RowKind::Note: kit_.Text(r.text, Board::listText, r.r.left + Board::listRowPad, r.r.top + Board::listNotePadY, r.r.right - r.r.left - 2 * Board::listRowPad, DialogKit::White(Board::label)); break;
            case RowKind::Choice: case RowKind::Add: {
                if (static_cast<int>(i) == listHighlight_) kit_.Fill(r.r, Design::Radius::control, DialogKit::Gray(Design::Surface::pressed));
                const bool add = r.kind == RowKind::Add, checked = !add && r.value == ChosenValue();
                const float trail = add ? Board::listExternal : Board::listCheck, tr = r.r.right - Board::listRowPad - ((add || checked) ? trail + Board::listRowGap : 0);
                kit_.Text(r.text, Board::listText, r.r.left + Board::listRowPad, r.r.top + (Board::listRow - Board::listText.line) / 2, tr - r.r.left - Board::listRowPad, DialogKit::White(add ? Board::subtitle : 1));
                if (checked) kit_.DrawGlyph(Glyph::check, {r.r.right - Board::listRowPad - trail, r.r.top, r.r.right - Board::listRowPad, r.r.bottom}, trail, Design::Lavender());
                if (add) kit_.DrawGlyph(Glyph::external, {r.r.right - Board::listRowPad - trail, r.r.top, r.r.right - Board::listRowPad, r.r.bottom}, trail, DialogKit::White(Board::label));
                break;
            }
            }
        }
        t->PopAxisAlignedClip();
    }
    void Paint() {
        if (pc_ == &chrome_ && !chrome_.RenderTarget()) chrome_.Resize();
        auto* t = pc_->RenderTarget(); if (!t || !pc_->SolidBrush()) return;
        const auto now = Motion::Now(); const float c = Design::Surface::panel;
        Layout();
        t->BeginDraw(); t->Clear(Design::Tone(c, 1));
        if (!narrow_) {
            kit_.Fill({0, 0, Board::previewWidth, height_}, 0, DialogKit::Gray(Design::Surface::canvas));   // the frame's colour, the window's own corners
            switch (PreviewMode()) { case Mode::Sheet: PaintSheetMode(now); break; case Mode::Grid: PaintGrid(); break; case Mode::Unavailable: PaintUnavailable(); break; }
        }
        PaintSettings(now); PaintList();
        if (!NativeUI::EdgeByWindows()) kit_.Ring({0, 0, width_, height_}, Design::Radius::popup, DialogKit::White(Board::borderInk));
        if (t->EndDraw() == D2DERR_RECREATE_TARGET && pc_ == &chrome_) { kit_.Release(); for (auto& p : pages_) ReleasePage(p.second); chrome_.RecreateTarget(); }
        if (range_) NativeUI::EditBuffer::Flush(range_);
    }
    // ---- scrim -----------------------------------------------------------------------------------------
    void DropScrimSurface() { if (scrimDc_) { if (scrimOld_) SelectObject(scrimDc_, scrimOld_); DeleteDC(scrimDc_); } if (scrimBitmap_) DeleteObject(scrimBitmap_); scrimDc_ = nullptr; scrimBitmap_ = nullptr; scrimOld_ = nullptr; scrimW_ = scrimH_ = 0; }
    void UploadScrim(float alpha) {
        if (!scrim_) return;
        RECT all = area_; if (owner_ && GetClientRect(owner_, &all)) MapWindowPoints(owner_, nullptr, reinterpret_cast<POINT*>(&all), 2);   // the whole window, as behind every dialog
        const int w = std::max<int>(1, all.right - all.left), h = std::max<int>(1, all.bottom - all.top);
        if (!scrimDc_ || w != scrimW_ || h != scrimH_) {
            DropScrimSurface();
            BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
            void* bits = nullptr; scrimDc_ = CreateCompatibleDC(nullptr); scrimBitmap_ = scrimDc_ ? CreateDIBSection(scrimDc_, &bi, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
            if (!scrimBitmap_ || !bits) { DropScrimSurface(); return; }
            scrimOld_ = SelectObject(scrimDc_, scrimBitmap_);
            auto* px = static_cast<UINT32*>(bits); const COLORREF ink = Design::NativeGray(0); const UINT32 dark = (static_cast<UINT32>(GetRValue(ink)) << 16) | (static_cast<UINT32>(GetGValue(ink)) << 8) | GetBValue(ink);
            std::fill(px, px + static_cast<size_t>(w) * h, 0xFF000000u | dark);   // the veil of every dialog: the window's constant alpha sets its 72 %
            scrimW_ = w; scrimH_ = h;
        }
        BLENDFUNCTION blend{AC_SRC_OVER, 0, static_cast<BYTE>(std::lround(255 * Board::scrim * std::clamp(alpha, 0.f, 1.f))), AC_SRC_ALPHA}; scrimAlpha_ = blend.SourceConstantAlpha;
        POINT at{all.left, all.top}, zero{0, 0}; SIZE size{w, h};
        UpdateLayeredWindow(scrim_, nullptr, &at, &size, scrimDc_, &zero, 0, &blend, ULW_ALPHA);
    }
    // ---- window ------------------------------------------------------------------------------------------
    // The fade is read at the frame's own time (Frame(now)), never at a later clock reading.
    float Fade(Motion::Time now) const { return fade_.Value(now); }
    void Place(bool entering, Motion::Time now = Motion::Now()) {
        narrow_ = Dip(area_.right - area_.left) < Board::narrowBelow; Layout();
        const float rise = entering && !reduced_ ? Board::enterRise * (1 - Fade(now)) : 0;
        const int w = Px(width_), h = Px(height_), aw = area_.right - area_.left, ah = area_.bottom - area_.top;
        const int x = area_.left + (aw - w) / 2;
        // In the middle of the whole window, never over its bars.
        int middle = area_.top + (ah - h) / 2; if (RECT all{}; owner_ && GetWindowRect(owner_, &all)) middle = (all.top + all.bottom - h) / 2;
        const int y = std::clamp(middle, static_cast<int>(area_.top), std::max<int>(area_.top, area_.bottom - h));
        SetWindowPos(hwnd_, HWND_TOP, x, y + Px(rise), w, h, SWP_NOACTIVATE);
        chrome_.Resize(); PlaceRange(); InvalidateRect(hwnd_, nullptr, FALSE);
    }
    void ApplyAlpha(Motion::Time now = Motion::Now()) {
        const float a = Fade(now); UploadScrim(a); alpha_ = static_cast<BYTE>(std::lround(255 * a));
        SetLayeredWindowAttributes(hwnd_, 0, alpha_, LWA_ALPHA);
    }
    // ---- range field (EDIT child) ------------------------------------------------------------------------
    void MakeFont() {
        if (font_) DeleteObject(font_);
        font_ = CreateFontW(-Px(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Geist");
        if (range_) SendMessageW(range_, WM_SETFONT, reinterpret_cast<WPARAM>(font_), TRUE);
    }
    void PlaceRange() {
        if (!range_) return;
        ShowWindow(range_, state_.chooseRange ? SW_SHOWNA : SW_HIDE);
        if (!state_.chooseRange || !font_) return;
        HDC dc = GetDC(range_); auto old = SelectObject(dc, font_); TEXTMETRICW m{}; GetTextMetricsW(dc, &m); SelectObject(dc, old); ReleaseDC(range_, dc);
        const int lineH = m.tmHeight + m.tmExternalLeading; const auto r = RangeBox();
        MoveWindow(range_, Px(r.left + Board::selectPad), Px(r.top) + (Px(Board::control) - lineH) / 2, Px(r.right - r.left - 2 * Board::selectPad), lineH, TRUE);
        field_.SetColor(FieldColor());
    }
    void CreateRange() {
        DestroyRange();
        range_ = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 1, 1, hwnd_, nullptr, instance_, nullptr);
        if (!range_) return;
        NativeUI::SelectAllOnCtrlA(range_);
        SendMessageW(range_, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0); SendMessageW(range_, EM_SETLIMITTEXT, 200, 0);
        SetWindowTextW(range_, state_.ranges.c_str());
        field_.edit = range_; field_.placeholder.clear(); field_.password = false;   // no placeholder: the help line under the field says what to type
        DialogKit::EditField* f = &field_;
        NativeUI::EditBuffer::Attach(range_, [f](HWND h, HDC dc, const RECT& client) { DialogKit::DrawPlaceholder(*f, h, dc, client); });
        SetWindowSubclass(range_, EditProc, 0x5044, reinterpret_cast<DWORD_PTR>(this));
        MakeFont(); field_.SetColor(FieldColor());
    }
    void DestroyRange() { if (range_ && IsWindow(range_)) DestroyWindow(range_); range_ = nullptr; field_.edit = nullptr; if (field_.brush) DeleteObject(field_.brush); field_.brush = nullptr; rangeFocus_ = false; }
    void RefreshCaret() {   // state 1: a 1 x 16 white caret
        if (!range_ || GetFocus() != range_) return;
        field_.caret.Apply(range_, field_.color, NativeUI::EditText(), std::max(1, Px(1)), Px(Board::caretHeight));
    }
    void SetRangeText(const std::wstring& s) {   // thumbnails -> field (the field's EN_CHANGE updates the state)
        if (range_) { SetWindowTextW(range_, s.c_str()); SendMessageW(range_, EM_SETSEL, s.size(), s.size()); }
        else RangeChanged(s);
    }
    void RangeEdited() {
        if (!range_) return;
        const int n = GetWindowTextLengthW(range_); std::wstring s(static_cast<size_t>(n) + 1, L'\0'); GetWindowTextW(range_, s.data(), n + 1); s.resize(static_cast<size_t>(n));
        RangeChanged(s);
    }
    void RangeChanged(const std::wstring& s) {
        if (s == state_.ranges) return;
        state_.ranges = s; const int before = visible_.empty() ? -1 : visible_[static_cast<size_t>(index_)];
        Recompute(); auto at = std::find(visible_.begin(), visible_.end(), before); index_ = at == visible_.end() ? 0 : static_cast<int>(at - visible_.begin());
        field_.SetColor(FieldColor()); RefreshCaret(); Changed(false); RequestPages();
    }
    void Toggle(int page) {   // state 1: a thumbnail's box ticks the page, the field follows
        if (page < 0 || page >= total_ || PreviewMode() != Mode::Grid) return;
        auto ticked = Ticked(); auto it = std::find(ticked.begin(), ticked.end(), page);
        if (it == ticked.end()) { ticked.push_back(page); std::sort(ticked.begin(), ticked.end()); } else ticked.erase(it);
        SetRangeText(FormatRanges(ticked));
        if (uia_.Listening()) uia_.Raise(ThumbHit(page), UIA_ToggleToggleStatePropertyId);
    }
    // ---- focus / keys --------------------------------------------------------------------------------------
    std::vector<int> Order() const {
        std::vector<int> o;
        if (Enabled(PreviousHit)) o.push_back(PreviousHit);
        if (Enabled(NextHit)) o.push_back(NextHit);
        if (Enabled(GridStop)) o.push_back(GridStop);
        if (!narrow_) o.push_back(CloseHit);
        o.push_back(PrinterHit); o.push_back(state_.chooseRange ? ChoosePagesHit : AllPagesHit);
        if (state_.chooseRange && range_) o.push_back(RangeStop);
        o.push_back(state_.landscape ? LandscapeHit : PortraitHit); if (Enabled(PaperHit)) o.push_back(PaperHit); o.push_back(MarginsHit); o.push_back(BackgroundsHit); o.push_back(CancelHit);
        if (Enabled(AcceptHit)) o.push_back(AcceptHit);
        return o;
    }
    int CurrentStop() const { return RangeHasFocus() && range_ ? RangeStop : focus_; }
    void FocusStop(int stop) {
        if (stop == RangeStop && range_) { focus_ = 0; if (headless_) rangeFocus_ = true; else { SetFocus(range_); SendMessageW(range_, EM_SETSEL, 0, -1); RefreshCaret(); } }
        else { focus_ = stop; if (headless_) rangeFocus_ = false; else if (hwnd_) SetFocus(hwnd_); }
        InvalidateRect(hwnd_, nullptr, FALSE);
        if (uia_.Listening() && stop > 0 && stop != RangeStop) uia_.Raise(stop == GridStop ? ThumbHit(gridFocus_) : stop, UIA_AutomationFocusChangedEventId);
    }
    void Cycle(bool back) {
        CloseList();
        const auto o = Order(); if (o.empty()) return;
        const auto it = std::find(o.begin(), o.end(), CurrentStop());
        int i = it == o.end() ? (back ? -1 : 0) : static_cast<int>(it - o.begin()) + (back ? -1 : 1);
        i = (i + static_cast<int>(o.size())) % static_cast<int>(o.size());
        keyboard_ = true; FocusStop(o[static_cast<size_t>(i)]);
    }
    int InitialStop() const { return Enabled(AcceptHit) ? AcceptHit : CancelHit; }
    void Interact() { motion_.SetInteraction(hover_, pressed_ == hover_ ? pressed_ : 0, Motion::Now()); field_.SetColor(FieldColor()); InvalidateRect(hwnd_, nullptr, FALSE); if (hooks_.wake) hooks_.wake(); }
    void Changed(bool document) {
        const bool wasNarrow = narrow_; const float wasHeight = height_;
        Layout(); if (hwnd_ && open_ && (narrow_ != wasNarrow || height_ != wasHeight)) Place(false);
        PlaceRange(); InvalidateRect(hwnd_, nullptr, FALSE);
        if (document && hooks_.changed) hooks_.changed(state_);
        if (uia_.Listening()) uia_.ChildrenChanged(GroupKey);
    }
    void Turn(int step) {
        const int next = std::clamp(index_ + step, 0, std::max(0, static_cast<int>(visible_.size()) - 1));
        if (next == index_) return;
        index_ = next; RequestPages(); InvalidateRect(hwnd_, nullptr, FALSE);
        if (!Enabled(focus_) && (focus_ == PreviousHit || focus_ == NextHit)) FocusStop(Enabled(PreviousHit) ? PreviousHit : NextHit);
        if (uia_.Listening()) { uia_.ChildrenChanged(GroupKey); uia_.Notify(GroupKey, PagerText().c_str(), L"PrintPreviewPage"); }
    }
    void ScrollGrid(float dy) {
        if (PreviewMode() != Mode::Grid) return;
        const auto inner = ColumnInner(); const float max = std::max(0.f, gridHeight_ - (inner.bottom - inner.top));
        const float s = std::clamp(scroll_ + dy, 0.f, max); if (s == scroll_) return;
        scroll_ = s; Layout(); RequestPages(); InvalidateRect(hwnd_, nullptr, FALSE);
    }
    void ShowGridFocus() {   // keep the focused thumbnail in view
        if (PreviewMode() != Mode::Grid) return; const auto inner = ColumnInner(); const float ih = ThumbItemHeight();
        const float rows = static_cast<float>(gridFocus_ / Board::thumbColumns), top = rows * (ih + Board::thumbRowGap), bottom = top + ih;
        if (gridHeight_ <= inner.bottom - inner.top) return;
        if (top < scroll_) ScrollGrid(top - scroll_); else if (bottom > scroll_ + (inner.bottom - inner.top)) ScrollGrid(bottom - scroll_ - (inner.bottom - inner.top));
    }
    void SetSegment(int hit) {
        switch (hit) {
        case AllPagesHit: case ChoosePagesHit: {
            const bool choose = hit == ChoosePagesHit; if (choose == state_.chooseRange) return;
            state_.chooseRange = choose; scroll_ = 0; Recompute(); focus_ = hit; Changed(false); RequestPages();
            if (choose && range_) { keyboard_ = true; FocusStop(RangeStop); }   // the field is there to be typed in
            break;
        }
        case PortraitHit: case LandscapeHit: { const bool l = hit == LandscapeHit; if (l == state_.landscape) return; state_.landscape = l; focus_ = hit; ClearPages(); total_ = -1; unavailable_ = false; Recompute(); Changed(true); break; }
        }
    }
    void Activate(int hit, bool keyboard) {
        keyboard_ = keyboard;
        if (!open_ || !Enabled(hit)) return;
        if (IsList(hit)) { ChooseRow(hit - ListBase); return; }
        if (IsThumb(hit)) { gridFocus_ = hit - ThumbBase; focus_ = GridStop; Toggle(hit - ThumbBase); return; }
        switch (hit) {
        case PreviousHit: Turn(-1); break;
        case NextHit: Turn(1); break;
        case PrinterHit: case PaperHit: case MarginsHit: if (listOpen_) CloseList(); else OpenList(hit, keyboard); break;
        case AllPagesHit: case ChoosePagesHit: case PortraitHit: case LandscapeHit: SetSegment(hit); break;
        case BackgroundsHit: state_.backgrounds = !state_.backgrounds; focus_ = hit; ClearPages(); total_ = -1; unavailable_ = false; Recompute(); Changed(true); if (uia_.Listening()) uia_.Raise(hit, UIA_ToggleToggleStatePropertyId); break;
        case GridStop: Toggle(gridFocus_); break;
        case CancelHit: case CloseHit: Close(false); break;
        case AcceptHit: Close(true); break;
        }
    }
    bool ListKey(WPARAM key) {
        switch (key) {
        case VK_ESCAPE: case VK_TAB: CloseList(); FocusStop(listFor_); if (key == VK_TAB) Cycle(GetKeyState(VK_SHIFT) < 0); return true;
        case VK_DOWN: MoveHighlight(1); return true;
        case VK_UP: MoveHighlight(-1); return true;
        case VK_HOME: listHighlight_ = 0; MoveHighlight(0); return true;
        case VK_END: listHighlight_ = static_cast<int>(rows_.size()) - 1; MoveHighlight(0); if (!Enabled(ListHit(static_cast<size_t>(listHighlight_)))) MoveHighlight(-1); return true;
        case VK_RETURN: case VK_SPACE: case VK_F4: ChooseRow(listHighlight_); return true;
        }
        return true;   // the list keeps every key while open
    }
    bool Key(WPARAM key) {
        if (!open_) return false;
        if (listOpen_) return ListKey(key);
        const bool inEdit = RangeHasFocus() && range_;
        switch (key) {
        case VK_ESCAPE: Close(false); return true;
        case VK_TAB: Cycle(GetKeyState(VK_SHIFT) < 0); return true;
        case VK_RETURN: keyboard_ = true; if (inEdit || !focus_ || focus_ == BackgroundsHit || focus_ == GridStop) { if (focus_ == GridStop && !inEdit) Toggle(gridFocus_); else if (Enabled(AcceptHit)) Close(true); } else Activate(focus_, true); return true;
        case VK_SPACE: if (!inEdit && focus_) { Activate(focus_, true); return true; } return false;
        case VK_LEFT: case VK_RIGHT: case VK_UP: case VK_DOWN: {
            if (inEdit) return false;
            const bool forward = key == VK_RIGHT || key == VK_DOWN;
            if (focus_ == GridStop) { const int step = (key == VK_UP || key == VK_DOWN) ? Board::thumbColumns : 1; gridFocus_ = std::clamp(gridFocus_ + (forward ? step : -step), 0, std::max(0, total_ - 1)); keyboard_ = true; ShowGridFocus(); InvalidateRect(hwnd_, nullptr, FALSE); if (uia_.Listening()) uia_.Raise(ThumbHit(gridFocus_), UIA_AutomationFocusChangedEventId); return true; }
            if (IsSelect(focus_) && (key == VK_DOWN || key == VK_UP)) { Activate(focus_, true); return true; }
            if (key == VK_UP || key == VK_DOWN) return false;
            if (focus_ == AllPagesHit || focus_ == ChoosePagesHit) { keyboard_ = true; SetSegment(forward ? ChoosePagesHit : AllPagesHit); if (!state_.chooseRange) FocusStop(AllPagesHit); return true; }
            if (focus_ == PortraitHit || focus_ == LandscapeHit) { keyboard_ = true; SetSegment(forward ? LandscapeHit : PortraitHit); FocusStop(state_.landscape ? LandscapeHit : PortraitHit); return true; }
            if (focus_ == PreviousHit || focus_ == NextHit) { keyboard_ = true; Turn(forward ? 1 : -1); return true; }
            return false;
        }
        case VK_PRIOR: case VK_NEXT: if (inEdit) return false; keyboard_ = true; if (PreviewMode() == Mode::Grid) ScrollGrid((key == VK_NEXT ? 1 : -1) * (ColumnInner().bottom - ColumnInner().top)); else Turn(key == VK_NEXT ? 1 : -1); return true;
        case VK_F4: if (!inEdit && IsSelect(focus_)) { Activate(focus_, true); return true; } return false;
        }
        return false;
    }
    void Close(bool accepted) {
        if (!open_) return;
        listOpen_ = false;
        open_ = false;
        if (uia_.Listening()) uia_.Raise(GroupKey, UIA_Window_WindowClosedEventId);
        closing_ = true; settled_ = false; fade_.Set(0, Motion::Now(), Motion::Milliseconds(static_cast<int>(Board::exitMs)), false, Motion::Curve::EaseOut);
        EnableWindow(hwnd_, FALSE);
        HWND back = restore_ && IsWindow(restore_) ? restore_ : owner_;
        if (!headless_) { if (owner_) SetForegroundWindow(owner_); if (back) SetFocus(back); }
        if (hooks_.wake) hooks_.wake();
        const State answer = state_;
        if (accepted) { if (hooks_.accept) hooks_.accept(answer); } else if (hooks_.cancel) hooks_.cancel();
    }
    void FinishClosing() {
        closing_ = false; fade_.Snap(0); settled_ = true;
        if (hwnd_) ShowWindow(hwnd_, SW_HIDE);
        if (scrim_) ShowWindow(scrim_, SW_HIDE);
        if (hwnd_) EnableWindow(hwnd_, TRUE);
        DestroyRange(); ClearPages(); DropScrimSurface();
    }
    // ---- accessibility ----------------------------------------------------------------------------------------
    RECT ScreenOf(D2D1_RECT_F r) const { RECT s{Px(r.left), Px(r.top), Px(r.right), Px(r.bottom)}; MapWindowPoints(hwnd_, nullptr, reinterpret_cast<POINT*>(&s), 2); return s; }
    std::vector<Accessibility::Node> Nodes() {
        std::vector<Accessibility::Node> nodes; if (!open_) return nodes;
        Layout();
        Accessibility::Node g; g.key = GroupKey; g.role = Accessibility::Role::Group; g.name = TR(print_title); g.help = Subtitle(); g.focusable = false; g.automationId = L"PrintDialog";
        RECT all{}; GetWindowRect(hwnd_, &all); g.bounds = all; nodes.push_back(g);
        auto add = [&](int key, const std::wstring& name, D2D1_RECT_F r, const wchar_t* id) { Accessibility::Node n; n.key = key; n.parent = GroupKey; n.name = name; n.bounds = ScreenOf(r); n.enabled = Enabled(key); n.automationId = id; nodes.push_back(n); return nodes.size() - 1; };
        auto text = [&](long long key, const std::wstring& name, D2D1_RECT_F r, const wchar_t* id, const std::wstring& help = L"") { Accessibility::Node s; s.key = key; s.parent = GroupKey; s.role = Accessibility::Role::Text; s.focusable = false; s.name = name; s.help = help; s.bounds = ScreenOf(r); s.automationId = id; nodes.push_back(s); };
        if (narrow_) text(ChipKey, TR(print_preview), chip_, L"PrintPreviewChip");
        else switch (PreviewMode()) {
        case Mode::Unavailable: text(SheetKey, TR(print_unavailable_title), sheet_, L"PrintPreviewSheet", TR(print_unavailable_text)); break;
        case Mode::Sheet:
            text(SheetKey, Loading() ? TR(print_preparing) : TR(print_preview), sheet_, L"PrintPreviewSheet");
            add(PreviousHit, TR(print_previous_page), Find(PreviousHit), L"PrintPreviousPage");
            { const auto p = Find(PreviousHit), q = Find(NextHit); text(PagerTextKey, PagerText(), {p.right, p.top, q.left, q.bottom}, L"PrintPageNumber"); }
            add(NextHit, TR(print_next_page), Find(NextHit), L"PrintNextPage");
            break;
        case Mode::Grid: {
            const auto ticked = Ticked(); int position = 0;
            for (const auto& b : boxes_) if (IsThumb(b.hit)) { const int page = b.hit - ThumbBase; const auto at = add(b.hit, TRF(print_page_n, std::to_wstring(page + 1)), b.r, L"PrintThumbnail");
                nodes[at].role = Accessibility::Role::ListItem; nodes[at].toggle = std::find(ticked.begin(), ticked.end(), page) != ticked.end() ? 2 : 1; nodes[at].position = ++position; nodes[at].count = total_; }
            break;
        }
        }
        if (Enabled(CloseHit)) add(CloseHit, TR(common_close), Find(CloseHit), L"PrintClose");
        auto select = [&](int hit, const std::wstring& name, const wchar_t* id) { const auto at = add(hit, name, Find(hit), id); nodes[at].expand = listOpen_ && listFor_ == hit ? 2 : 1; nodes[at].value = SelectText(hit); };
        select(PrinterHit, TR(print_printer), L"PrintPrinter");
        if (listOpen_) for (size_t i = 0; i < rows_.size(); ++i) {
            const auto& r = rows_[i]; if (r.kind == RowKind::Separator) continue;
            if (r.kind == RowKind::Note) { text(30000 + static_cast<long long>(i), r.text, r.r, L"PrintNoPrinter"); continue; }
            const auto at = add(ListHit(i), r.text, r.r, r.kind == RowKind::Add ? L"PrintAddPrinter" : listFor_ == PaperHit ? L"PrintPaperChoice" : listFor_ == MarginsHit ? L"PrintMarginsChoice" : L"PrintPrinterChoice"); nodes[at].role = Accessibility::Role::ListItem; nodes[at].selected = r.kind == RowKind::Choice && r.value == ChosenValue();
        }
        auto segment = [&](int hit, const std::wstring& name, bool on, int position, const wchar_t* id, const std::wstring& group) { const auto at = add(hit, name, Find(hit), id); nodes[at].role = Accessibility::Role::ListItem; nodes[at].selected = on; nodes[at].position = position; nodes[at].count = 2; nodes[at].help = group; };
        segment(AllPagesHit, TR(print_pages_all), !state_.chooseRange, 1, L"PrintPagesAll", TR(print_pages));
        segment(ChoosePagesHit, TR(print_pages_choose_on), state_.chooseRange, 2, L"PrintPagesChoose", TR(print_pages));
        if (state_.chooseRange) { const auto r = RangeBox(); text(31000, RangeNote(), {r.left, pagesTop_, r.right, pagesTop_ + Board::labelLine}, RangeBeyond() ? L"PrintRangeError" : L"PrintRangeHelp"); }
        segment(PortraitHit, TR(print_portrait), !state_.landscape, 1, L"PrintPortrait", TR(print_orientation));
        segment(LandscapeHit, TR(print_landscape), state_.landscape, 2, L"PrintLandscape", TR(print_orientation));
        if (Enabled(PaperHit)) select(PaperHit, TR(print_paper), L"PrintPaper");
        select(MarginsHit, TR(print_margins), L"PrintMargins");
        { const auto at = add(BackgroundsHit, TR(print_backgrounds), Find(BackgroundsHit), L"PrintBackgrounds"); nodes[at].toggle = state_.backgrounds ? 2 : 1; }
        add(CancelHit, TR(common_cancel), Find(CancelHit), L"PrintCancel");
        add(AcceptHit, PrimaryLabel(), Find(AcceptHit), L"PrintAccept");
        return nodes;
    }
    // ---- window procedures ------------------------------------------------------------------------------------
    static LRESULT CALLBACK EditProc(HWND h, UINT msg, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR data) {
        auto* self = reinterpret_cast<Dialog*>(data);
        switch (msg) {
        case WM_NCDESTROY: RemoveWindowSubclass(h, EditProc, 0x5044); break;
        case WM_GETDLGCODE: return DefSubclassProc(h, msg, w, l) | DLGC_WANTALLKEYS;
        case WM_KEYDOWN: if (w == VK_RETURN && (l & (1 << 30))) return 0; if ((w == VK_ESCAPE || w == VK_TAB || w == VK_RETURN) && self->Key(w)) return 0; break;
        case WM_CHAR: if (w == L'\t' || w == L'\r' || w == 27) return 0; break;
        case WM_SETFOCUS: { const LRESULT r = DefSubclassProc(h, msg, w, l); self->CloseList(); self->focus_ = 0; self->rangeFocus_ = true; self->RefreshCaret(); InvalidateRect(self->hwnd_, nullptr, FALSE); return r; }
        case WM_KILLFOCUS: self->rangeFocus_ = false; InvalidateRect(self->hwnd_, nullptr, FALSE); break;
        case WM_LBUTTONDOWN: self->keyboard_ = false; break;
        case WM_MOUSEMOVE: if (self->hover_ != RangeStop) { self->hover_ = RangeStop; TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, h, 0}; TrackMouseEvent(&t); self->Interact(); } break;
        case WM_MOUSELEAVE: self->hover_ = 0; self->Interact(); break;
        }
        return DefSubclassProc(h, msg, w, l);
    }
    static LRESULT CALLBACK Proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
        auto* self = reinterpret_cast<Dialog*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (msg == WM_NCCREATE) { self = static_cast<Dialog*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams); SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self)); self->hwnd_ = h; }
        return self ? self->Handle(h, msg, w, l) : DefWindowProcW(h, msg, w, l);
    }
    static LRESULT CALLBACK ScrimProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
        auto* self = reinterpret_cast<Dialog*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (msg == WM_NCCREATE) { self = static_cast<Dialog*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams); SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self)); }
        switch (msg) {
        case WM_MOUSEACTIVATE: return MA_NOACTIVATEANDEAT;
        case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN:
            if (self && self->open_) { self->CloseList(); SetForegroundWindow(self->hwnd_); if (!self->focus_ && !(self->range_ && GetFocus() == self->range_)) self->FocusStop(self->InitialStop()); }
            return 0;
        case WM_SETCURSOR: SetCursor(LoadCursor(nullptr, IDC_ARROW)); return TRUE;
        }
        return DefWindowProcW(h, msg, w, l);
    }
    LRESULT Handle(HWND h, UINT msg, WPARAM w, LPARAM l) {
        const float scale = 96.f / Dpi();
        switch (msg) {
        case WM_GETOBJECT: { LRESULT result; if (uia_.OnGetObject(h, w, l, result)) return result; break; }
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: { PAINTSTRUCT ps; BeginPaint(h, &ps); Paint(); EndPaint(h, &ps); return 0; }
        case WM_CTLCOLOREDIT: {
            if (reinterpret_cast<HWND>(l) != range_ || !range_) break;
            HDC dc = reinterpret_cast<HDC>(w); NativeUI::EditBuffer::Clip(range_, dc);
            SetTextColor(dc, NativeUI::EditText()); SetBkColor(dc, field_.color); SetBkMode(dc, OPAQUE);
            return reinterpret_cast<LRESULT>(field_.brush);
        }
        case WM_COMMAND: if (reinterpret_cast<HWND>(l) == range_ && HIWORD(w) == EN_CHANGE) RangeEdited(); return 0;
        case WM_MOUSEACTIVATE: return MA_ACTIVATE;
        case WM_MOUSEMOVE: {
            TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, h, 0}; TrackMouseEvent(&t); int hit = HitAt(GET_X_LPARAM(l) * scale, GET_Y_LPARAM(l) * scale);
            if (listOpen_) { if (IsList(hit) && hit - ListBase != listHighlight_) { listHighlight_ = hit - ListBase; InvalidateRect(h, nullptr, FALSE); } return 0; }
            if (!Enabled(hit) || hit == ColumnHit || hit == GridStop) hit = 0; if (hit != hover_) { hover_ = hit; Interact(); } return 0;
        }
        case WM_MOUSELEAVE: hover_ = 0; Interact(); return 0;
        case WM_MOUSEWHEEL: { const float dy = -static_cast<float>(GET_WHEEL_DELTA_WPARAM(w)) / WHEEL_DELTA * 3 * 20;
            if (listOpen_) { listScroll_ += dy; LayoutList(); InvalidateRect(h, nullptr, FALSE); } else ScrollGrid(dy); return 0; }
        case WM_LBUTTONDOWN: {
            keyboard_ = false; int hit = HitAt(GET_X_LPARAM(l) * scale, GET_Y_LPARAM(l) * scale);
            if (listOpen_) { if (IsList(hit)) ChooseRow(hit - ListBase); else if (hit == -2) { CloseList(); FocusStop(listFor_); } return 0; }   // a click outside the list only closes it
            if (!Enabled(hit) || hit == ColumnHit || hit == GridStop) hit = 0; pressed_ = hit; if (hit) SetCapture(h);
            if (!hit && range_ && GetFocus() == range_) { focus_ = 0; SetFocus(h); } Interact(); return 0;
        }
        case WM_LBUTTONUP: { if (listOpen_) return 0; const int hit = HitAt(GET_X_LPARAM(l) * scale, GET_Y_LPARAM(l) * scale); const int was = pressed_; pressed_ = 0; if (GetCapture() == h) ReleaseCapture(); Interact(); if (was && was == hit) Activate(hit, false); return 0; }
        case WM_KEYDOWN: if ((l & (1 << 30)) && (w == VK_RETURN || w == VK_SPACE)) return 0; if (Key(w)) return 0; break;
        case WM_SYSKEYDOWN: if ((w == VK_DOWN || w == VK_UP) && IsSelect(focus_) && open_) { if (!listOpen_) Activate(focus_, true); return 0; } break;
        case WM_ACTIVATE: if (LOWORD(w) == WA_INACTIVE && listOpen_) CloseList(); if (LOWORD(w) != WA_INACTIVE && open_ && hooks_.activated) hooks_.activated(); break;
        case WM_SETFOCUS: InvalidateRect(h, nullptr, FALSE); return 0;
        case WM_DPICHANGED: if (open_) { MakeFont(); ClearPages(); Place(false); RequestPages(); } return 0;
        case WM_APP + 1: Activate(static_cast<int>(w), true); return 0;
        case WM_DESTROY: if (open_) { open_ = false; if (hooks_.cancel) hooks_.cancel(); } uia_.Detach(); return 0;
        }
        return DefWindowProcW(h, msg, w, l);
    }
public:
    ~Dialog() { Dispose(); }
    bool Create(HINSTANCE instance, HWND owner, const std::wstring& root, Hooks hooks) {
        instance_ = instance; owner_ = owner; hooks_ = std::move(hooks); root_ = root; motion_.EnablePolish(); chrome_.SetMotion(&motion_); kit_.Bind(&chrome_);
        reduced_ = Motion::PreferredReducedMotion(); motion_.SetReducedMotion(reduced_);
        WNDCLASSW wc{}; wc.lpfnWndProc = Proc; wc.hInstance = instance; wc.hCursor = LoadCursor(nullptr, IDC_ARROW); wc.lpszClassName = L"BrowserPrintDialog"; RegisterClassW(&wc);
        WNDCLASSW sc{}; sc.lpfnWndProc = ScrimProc; sc.hInstance = instance; sc.hCursor = LoadCursor(nullptr, IDC_ARROW); sc.lpszClassName = L"BrowserPrintScrim"; RegisterClassW(&sc);
        scrim_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_LAYERED | WS_EX_NOACTIVATE, sc.lpszClassName, L"", WS_POPUP, 0, 0, 1, 1, owner, nullptr, instance, this);
        CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_LAYERED, wc.lpszClassName, TR(print_title), WS_POPUP | WS_CLIPCHILDREN, 0, 0, 1, 1, owner, nullptr, instance, this);
        if (!hwnd_ || !scrim_) return false;
        SetLayeredWindowAttributes(hwnd_, 0, 0, LWA_ALPHA);
        NativeUI::ConfigurePopup(scrim_, 0);
        NativeUI::ConfigurePopup(hwnd_, Design::Radius::popup);
        Accessibility::Host host; host.window = hwnd_;
        host.nodes = [this] { return Nodes(); };
        host.focused = [this]() -> long long { return GetFocus() == hwnd_ ? (focus_ == GridStop ? ThumbHit(gridFocus_) : listOpen_ && listHighlight_ >= 0 ? ListHit(static_cast<size_t>(listHighlight_)) : focus_) : 0; };
        host.invoke = [this](long long key) { PostMessageW(hwnd_, WM_APP + 1, static_cast<WPARAM>(key), 0); };
        host.toggle = host.invoke; host.select = host.invoke;
        host.expand = [this](long long key, bool) { PostMessageW(hwnd_, WM_APP + 1, static_cast<WPARAM>(key), 0); };
        host.label = [this](HWND child, Accessibility::Node& n) { if (child != range_ || !range_) return false; n.name = TR(print_pages); n.help = TR(print_range_help); n.automationId = L"PrintPageRanges"; return true; };
        uia_.Attach(std::move(host));
        return SUCCEEDED(chrome_.Init(hwnd_, root));
    }
    void Dispose() {
        if (open_) { open_ = false; if (hooks_.cancel) hooks_.cancel(); }
        uia_.Detach(); DestroyRange(); ClearPages(); kit_.Release(); chrome_.Dispose(); DropScrimSurface();
        if (font_) DeleteObject(font_);
        font_ = nullptr;
        if (hwnd_ && IsWindow(hwnd_)) DestroyWindow(hwnd_);
        if (scrim_ && IsWindow(scrim_)) DestroyWindow(scrim_);
        hwnd_ = scrim_ = nullptr; closing_ = false;
    }
    // `area`: the page area (screen pixels), where the dialog stands; the veil covers the whole window.
    bool Show(State state, RECT area) {
        if (!hwnd_ || open_) return false;
        if (closing_) FinishClosing();
        state_ = std::move(state); area_ = area;
        total_ = -1; index_ = 0; gridFocus_ = 0; scroll_ = 0; visible_.clear(); ClearPages(); unavailable_ = false; listOpen_ = false;
        hover_ = pressed_ = focus_ = 0; motion_.ClearInteractions();
        keyboard_ = hooks_.keyboard ? hooks_.keyboard() : true; open_ = true;
        HWND f = GetFocus(); restore_ = f && f != hwnd_ && !IsChild(hwnd_, f) ? f : nullptr;
        EnableWindow(hwnd_, TRUE);
        CreateRange();
        const auto start = Motion::Now(); settled_ = false;
        fade_.Snap(0); fade_.Set(1, start, Motion::Milliseconds(static_cast<int>(Board::enterMs)), reduced_, Motion::Curve::EaseOut);
        Place(true, start); ApplyAlpha(start);
        ShowWindow(scrim_, SW_SHOWNOACTIVATE);
        ShowWindow(hwnd_, SW_SHOW); SetForegroundWindow(hwnd_);
        FocusStop(InitialStop());
        if (uia_.Listening()) { uia_.ChildrenChanged(GroupKey); uia_.Raise(GroupKey, UIA_Window_WindowOpenedEventId); }
        if (hooks_.wake) hooks_.wake();
        return true;
    }
    void Abort() { if (open_) Close(false); }
    void Reposition(RECT area) { area_ = area; if (open_) { Place(false); ApplyAlpha(); RequestPages(); } }
    // The new document's page count (≥ 1), or -1 while it is being made (state 5: the sheet's grey shapes).
    void SetDocument(int total) {
        if (!open_) return;
        unavailable_ = false;
        if (total < 1) { ClearPages(); total_ = -1; }
        else { const bool fresh = total_ < 1; total_ = total; if (fresh) { index_ = 0; scroll_ = 0; } }
        Recompute(); field_.SetColor(FieldColor()); RefreshCaret(); Changed(false); RequestPages();
    }
    // State 6: the engine made no PDF of this document; it still prints.
    void SetUnavailable() { if (!open_) return; unavailable_ = true; total_ = -1; ClearPages(); Recompute(); field_.SetColor(FieldColor()); Changed(false); }
    // QA Fenêtres 19: the host re-read Windows' printers (back from « Ajouter une imprimante… » in Windows' Settings). The
    // same list changes nothing. Otherwise the list (« Aucune imprimante installée » included) is rebuilt; the chosen
    // destination stays the same by its name, or becomes « Enregistrer en PDF » when its printer is gone (a new document,
    // as any change of destination). `printers`: the shown names, « Enregistrer en PDF » first. True when it changed.
    bool SetPrinters(const std::vector<std::wstring>& printers) {
        if (!open_ || printers.empty() || printers == state_.printers) return false;
        const bool wasPdf = state_.SavesPdf();
        const std::wstring chosen = state_.printer >= 0 && state_.printer < static_cast<int>(state_.printers.size()) ? state_.printers[static_cast<size_t>(state_.printer)] : L"";
        state_.printers = printers; state_.pdf = 0;
        int at = state_.pdf;
        if (!wasPdf) for (size_t i = 1; i < printers.size(); ++i) if (printers[i] == chosen) { at = static_cast<int>(i); break; }
        const bool lost = !wasPdf && at == state_.pdf; state_.printer = at;
        if (listOpen_) { BuildRows(); listHighlight_ = -1; for (size_t i = 0; i < rows_.size(); ++i) if (rows_[i].kind == RowKind::Choice && rows_[i].value == ChosenValue()) listHighlight_ = static_cast<int>(i); if (listHighlight_ < 0) listHighlight_ = 0; }
        Layout(); InvalidateRect(hwnd_, nullptr, FALSE); if (uia_.Listening()) uia_.ChildrenChanged(GroupKey);
        if (lost) Changed(true);
        return true;
    }
    // The destination's paper (portrait, mm): a new sheet shape.
    void SetPaper(float widthMm, float heightMm) { if (!open_ || (widthMm == state_.paperWidth && heightMm == state_.paperHeight)) return; state_.paperWidth = widthMm; state_.paperHeight = heightMm; ClearPages(); Layout(); InvalidateRect(hwnd_, nullptr, FALSE); }
    // One rendered page (0-based, premultiplied BGRA).
    void SetPage(int page, UINT width, UINT height, std::vector<BYTE> pixels) {
        if (!open_ || page < 0 || page >= total_ || !width || !height || pixels.size() < static_cast<size_t>(width) * height * 4) return;
        auto& p = pages_[page]; ReleasePage(p); p.width = width; p.height = height; p.pixels = std::move(pixels);
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
    bool Visible() const { return open_; }
    bool Closing() const { return closing_; }
    HWND Window() const { return hwnd_; }
    HWND Scrim() const { return scrim_; }
    const State& Current() const { return state_; }
    int Total() const { return total_; }
    bool Unavailable() const { return unavailable_; }
    Motion::Wake NextWake(Motion::Time now) const {
        if (!open_ && !closing_) return {};
        Motion::Wake w = motion_.NextWake(now);
        if (fade_.Moving(now) || closing_ || !settled_ || backgrounds_.Moving(now)) w = Motion::Earlier(w, Motion::Frame());
        return w;
    }
    // Every frame lands the fade at `now`, the settled value included: as Modal::Dialog, which applies its alpha on
    // every frame. Applying it only while the fade moved left the window at the last moving frame's opacity whenever
    // the next frame came after the fade's end.
    void Frame(Motion::Time now) {
        if (!hwnd_) return;
        if (closing_ && !fade_.Moving(now)) { FinishClosing(); return; }
        if (!open_ && !closing_) return;
        const bool moving = fade_.Moving(now);
        if (moving || !settled_) { Place(moving, now); ApplyAlpha(now); settled_ = !moving; }
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
    void SetReducedMotion(bool reduced) { reduced_ = reduced; motion_.SetReducedMotion(reduced); if (open_) InvalidateRect(hwnd_, nullptr, FALSE); }
    // ---- tests (native harness; no window needed for the offscreen render) ----
    // Show's logic on the created, never shown windows: no ShowWindow, no focus or foreground change.
    bool OpenHeadlessForTest(State state, RECT area) {
        if (!hwnd_ || open_) return false;
        headless_ = true; state_ = std::move(state); area_ = area;
        total_ = -1; index_ = 0; gridFocus_ = 0; scroll_ = 0; visible_.clear(); ClearPages(); unavailable_ = false; listOpen_ = false; hover_ = pressed_ = focus_ = 0; motion_.ClearInteractions();
        keyboard_ = true; open_ = true; restore_ = nullptr; CreateRange(); fade_.Snap(1);
        narrow_ = Dip(area_.right - area_.left) < Board::narrowBelow; Layout(); PlaceRange(); FocusStop(InitialStop());
        return true;
    }
    // Show's entrance (fade from 0 at `start`) on the hidden windows of OpenHeadlessForTest, then Frame(now) with the
    // test's own times: the panel's and the scrim's alphas and the panel's place are read back. As Show, it ends by
    // asking the host for frames (the wake hook: the browser's motion loop, tests/print/print_motion_test.cpp).
    void StartEntranceForTest(Motion::Time start) {
        settled_ = false; fade_.Snap(0); fade_.Set(1, start, Motion::Milliseconds(static_cast<int>(Board::enterMs)), false, Motion::Curve::EaseOut);
        Place(true, start); ApplyAlpha(start);
        if (hooks_.wake) hooks_.wake();
    }
    BYTE AlphaForTest() const { BYTE a = 0; DWORD flags = 0; COLORREF key = 0; return hwnd_ && GetLayeredWindowAttributes(hwnd_, &key, &a, &flags) ? a : alpha_; }
    BYTE ScrimAlphaForTest() const { return scrimAlpha_; }
    RECT PanelRectForTest() const { RECT r{}; if (hwnd_) GetWindowRect(hwnd_, &r); return r; }
    bool SettledForTest() const { return settled_; }
    void FinishAnimationsForTest() { fade_.Settle(); if (closing_) FinishClosing(); else if (open_) { Place(false); ApplyAlpha(); } }
    void KeyForTest(WPARAM key) { Key(key); }
    void ActivateForTest(int hit, bool keyboard = false) { Activate(hit, keyboard); }
    void SetRangeForTest(const std::wstring& s) { if (range_) SetWindowTextW(range_, s.c_str()); else RangeChanged(s); }
    void WheelForTest(float dy) { if (listOpen_) { listScroll_ += dy; LayoutList(); } else ScrollGrid(dy); }
    int FocusForTest() const { return CurrentStop(); }
    int PageIndexForTest() const { return index_; }
    int GridFocusForTest() const { return gridFocus_; }
    std::vector<int> VisibleForTest() const { return visible_; }
    std::vector<int> TickedForTest() const { return Ticked(); }
    bool EnabledForTest(int hit) const { return Enabled(hit); }
    D2D1_RECT_F BoxForTest(int hit) { Layout(); if (IsList(hit)) { const size_t i = static_cast<size_t>(hit - ListBase); return i < rows_.size() ? rows_[i].r : D2D1_RECT_F{}; } return Find(hit); }
    D2D1_RECT_F SheetForTest() { Layout(); return sheet_; }
    D2D1_RECT_F RangeBoxForTest() { Layout(); return RangeBox(); }
    D2D1_RECT_F ListForTest() { Layout(); return list_; }
    D2D1_RECT_F ChipForTest() { Layout(); return chip_; }
    SIZE SizeForTest() { Layout(); return {static_cast<LONG>(width_), static_cast<LONG>(height_)}; }
    Mode ModeForTest() const { return PreviewMode(); }
    bool NarrowForTest() const { return narrow_; }
    bool ListOpenForTest() const { return listOpen_; }
    std::vector<std::wstring> ListTextsForTest() const { std::vector<std::wstring> v; for (auto& r : rows_) if (r.kind != RowKind::Separator) v.push_back(r.text); return v; }
    std::wstring SubtitleForTest() const { return Subtitle(); }
    std::wstring PagerForTest() const { return PagerText(); }
    std::wstring PrimaryForTest() const { return PrimaryLabel(); }
    bool RangeErrorForTest() const { return RangeError(); }
    bool RangeBeyondForTest() const { return RangeBeyond(); }
    std::vector<Accessibility::Node> NodesForTest() { return Nodes(); }
    // The panel as it would paint for `state`, `total` pages (-1: being prepared) and the page images given, into a
    // PNG at `dpi` (offscreen Direct2D: no window, works on a locked desktop).
    bool RenderForTest(const std::wstring& root, const std::wstring& png, UINT dpi, State state, int total, int index,
                       const std::map<int, std::pair<SIZE, std::vector<BYTE>>>& images = {}, int focus = 0) { Render r; r.focus = focus; return RenderForTest(root, png, dpi, std::move(state), total, index, images, r); }
    bool RenderForTest(const std::wstring& root, const std::wstring& png, UINT dpi, State state, int total, int index,
                       const std::map<int, std::pair<SIZE, std::vector<BYTE>>>& images, const Render& o) {
        const State saved = state_; const int savedTotal = total_, savedIndex = index_, savedFocus = focus_, savedHover = hover_, savedHighlight = listHighlight_;
        const bool savedOpen = open_, savedKeyboard = keyboard_, savedNarrow = narrow_, savedUnavailable = unavailable_, savedList = listOpen_, savedRangeFocus = rangeFocus_; const float savedScroll = scroll_;
        HWND savedRange = range_; range_ = nullptr;
        offscreenDpi_ = dpi; state_ = std::move(state); total_ = total; index_ = index; narrow_ = o.narrow; unavailable_ = o.unavailable; open_ = true; keyboard_ = o.focus != 0; focus_ = o.focus; hover_ = o.hover; rangeFocus_ = o.rangeFocus; scroll_ = o.scroll;
        Recompute(); if (o.listOpen) { BuildRows(); listOpen_ = true; listScroll_ = 0; } else listOpen_ = false;
        Layout(); listHighlight_ = o.listHighlight;
        if (listOpen_ && listHighlight_ < 0) for (size_t i = 0; i < rows_.size(); ++i) if (rows_[i].kind == RowKind::Choice && rows_[i].value == ChosenValue()) listHighlight_ = static_cast<int>(i);
        Chrome off; bool ok = false;
        if (SUCCEEDED(off.InitOffscreen(root, dpi, width_, height_))) {
            kit_.Release(); kit_.Bind(&off); pc_ = &off;
            for (const auto& im : images) { auto& p = pages_[im.first]; ReleasePage(p); p.width = static_cast<UINT>(im.second.first.cx); p.height = static_cast<UINT>(im.second.first.cy); p.pixels = im.second.second; }
            Paint();
            ok = SUCCEEDED(off.SavePng(png.c_str()));
            ClearPages(); kit_.Release(); kit_.Bind(&chrome_); pc_ = &chrome_; off.Dispose();
        }
        offscreenDpi_ = 0; range_ = savedRange;
        state_ = saved; total_ = savedTotal; index_ = savedIndex; open_ = savedOpen; keyboard_ = savedKeyboard; focus_ = savedFocus; hover_ = savedHover; narrow_ = savedNarrow; unavailable_ = savedUnavailable; listOpen_ = savedList; listHighlight_ = savedHighlight; rangeFocus_ = savedRangeFocus; scroll_ = savedScroll;
        Recompute(); if (open_) Layout();
        return ok;
    }
};
}   // namespace PrintDialog
}   // namespace NativeChrome
