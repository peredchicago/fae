#pragma once
#include "i18n.h"
// C5 · Raccourcis clavier — Ctrl+/ (panneau
//. Native popover listing the browser's real shortcuts (those main's Key() maps), with a
// native EDIT filter. Opens centred over the page, focus in the filter; Échap closes and gives
// focus back; a click elsewhere closes. Rounded and lifted by Windows (NativeUI::ConfigurePopup).
//
// Drawn like a dialog (src/modal.h): the serif title and its cross, a hollow field, the sections' names in the second ink,
// 36 DIP lines with the settings page's key caps (src/settings-visuals.h).
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include "native-ui.h"
#include <functional>
#include <string>
#include <vector>
#include "tooltip.h"
#include "settings-visuals.h"

namespace NativeChrome {
namespace ShortcutsPanel {
namespace Layout {
inline constexpr float width = 560, radius = 8, header = 56, filter = 44, close = Design::Size::control, closeGlyph = 14;
inline float &rowRadius = Design::Radius::button;
inline constexpr float sectionTop = 8, heading = 28, row = 36, padX = 12, rowPad = 8, field = 34, bottom = 12;
inline constexpr float pageMargin = 24, enterMs = 160, slide = 8, fade = 40;
inline constexpr float veil = 0xB8 / 255.f;   // the dialogs' own veil (Modal), over the whole window, in every size
inline constexpr unsigned Surface = 0x1D;   // Design::Surface::panel, like every panel (the canvas, darker, made it look foreign)
}
struct Shortcut { const wchar_t* label; std::vector<const wchar_t*> keys; };   // a null key: « ou », then the action's second shortcut
inline std::wstring KeysText(const Shortcut& s) { std::wstring t; bool first = true; for (auto* k : s.keys) { if (!k) { t += std::wstring(L" ") + TR(shortcut_or) + L" "; first = true; continue; } t += std::wstring(first ? L"" : L"+") + k; first = false; } return t; }
struct Section { const wchar_t* title; std::vector<Shortcut> rows; };
// « Aide »: the component sandbox (Ctrl+Maj+F12, a developer tool) is listed only in development builds. A
// development build is any build without BROWSER_CHANNEL_RELEASE, which tools/release/build.py defines only for
// --channel release (the published channel); the shortcut itself still works everywhere.
inline std::vector<Shortcut> HelpRows(const wchar_t* shift) {
    std::vector<Shortcut> rows{{TR(shortcuts_title), {L"Ctrl", L"/"}}, {TR(tools_tasks), {shift, TR(key_escape)}}};
#ifndef BROWSER_CHANNEL_RELEASE
    rows.push_back({TR(shortcut_sandbox), {L"Ctrl", shift, L"F12"}});
#endif
    return rows;
}
// The shortcuts main's Key() actually handles (src/main.cpp), in the design's sections. One list per language,
// built on first use in that language (labels and key names are catalog text); the panel keeps pointers
// into it, so each list lives as long as the process (UI thread only).
inline std::vector<Section> BuildSections() {
    const wchar_t* shift = TR(key_shift);
    return {
        {TR(settings_tabs), {
            {TR(tab_new), {L"Ctrl", L"T"}}, {TR(cmd_reopen_tab), {L"Ctrl", shift, L"T"}}, {TR(cmd_duplicate_tab), {L"Ctrl", shift, L"K"}}, {TR(cmd_close_tab), {L"Ctrl", L"W"}},
            {TR(shortcut_next_tab), {L"Ctrl", L"Tab"}}, {TR(shortcut_previous_tab), {L"Ctrl", shift, L"Tab"}}, {TR(shortcut_go_to_tab), {L"Ctrl", L"1…9"}},
            {TR(shortcut_move_tab_left), {L"Ctrl", shift, TR(key_page_up)}}, {TR(shortcut_move_tab_right), {L"Ctrl", shift, TR(key_page_down)}},
            {TR(shortcut_profile_menu), {L"Ctrl", shift, L"M"}}, {TR(a11y_new_private_window), {L"Ctrl", shift, L"N"}}, {TR(settings_plume), {L"Ctrl", shift, L"P"}},
            {TR(sidebar_shortcut_fold), {L"Ctrl", shift, L","}}}},
        {TR(a11y_toolbar), {
            {TR(shortcut_go_to_address), {L"Ctrl", L"L", nullptr, L"Alt", L"D"}}, {TR(shortcut_content_to_chrome), {L"F6"}},
            {TR(shortcut_reload), {L"Ctrl", L"R", nullptr, L"F5"}}, {TR(a11y_back), {L"Alt", L"←"}}, {TR(a11y_forward), {L"Alt", L"→"}}}},
        {TR(shortcut_section_page), {
            {TR(find_title), {L"Ctrl", L"F"}}, {TR(find_next), {L"F3"}}, {TR(find_previous), {shift, L"F3"}},
            {TR(shortcut_print), {L"Ctrl", L"P"}}, {TR(cmd_capture_page), {L"Ctrl", shift, L"S"}}, {TR(fullscreen_title), {L"F11"}}, {TR(focus_mode_title), {L"Ctrl", shift, L"F"}}}},
        {TR(shortcut_section_bookmarks), {
            {TR(a11y_add_bookmark), {L"Ctrl", L"D"}}, {TR(bookmarks_bar_show), {L"Ctrl", shift, L"B"}}, {TR(shortcut_open_bookmarks), {L"Ctrl", shift, L"O"}},
            {TR(shortcut_undo_bookmark), {L"Ctrl", L"Z"}}, {TR(history_title), {L"Ctrl", L"H"}}, {TR(downloads_title), {L"Ctrl", L"J"}}}},
        {TR(shortcut_section_help), HelpRows(shift)},
    };
}
// The fold shortcut (#127) is listed only while the side panel is the window's layout (the host sets it).
inline bool& SidePanelRows() { static bool shown = false; return shown; }
inline bool RowShown(const Shortcut& s) { return SidePanelRows() || s.label != TR(sidebar_shortcut_fold); }
inline const std::vector<Section>& Sections() {
    static std::vector<Section> lists[I18n::LocaleCount];
    auto& list = lists[static_cast<int>(I18n::Current())];
    if (list.empty()) list = BuildSections();
    return list;
}
// Accent- and case-insensitive containment (« echap » finds « Échap »).
inline bool Matches(const std::wstring& text, const std::wstring& query) {
    if (query.empty()) return true;
    return FindNLSStringEx(LOCALE_NAME_USER_DEFAULT, FIND_FROMSTART | LINGUISTIC_IGNORECASE | LINGUISTIC_IGNOREDIACRITIC, text.c_str(), static_cast<int>(text.size()), query.c_str(), static_cast<int>(query.size()), nullptr, nullptr, nullptr, 0) >= 0;
}
inline bool RowMatches(const Shortcut& s, const std::wstring& query) {
    return Matches(s.label, query) || Matches(KeysText(s), query);
}

class Panel {
    struct Line { bool heading; const wchar_t* text; const Shortcut* shortcut; float top; };
    enum Hit { None = 0, CloseHit = 1 };
    HWND hwnd_ = nullptr, owner_ = nullptr, edit_ = nullptr, restore_ = nullptr, veil_ = nullptr; Chrome chrome_; Chrome* surface_ = &chrome_; Motion::State motion_; PopupKit::Pump pump_; PopupKit::GlyphCache glyphs_; Accessibility::Bridge uia_;
    std::function<void()> closed_; RECT page_{}; bool visible_ = false, reduced_ = false, keyboard_ = false, closeFocus_ = false;
    std::vector<Line> lines_; float content_ = 0, scroll_ = 0, height_ = 0; int hover_ = 0, hoverRow_ = -1, pressed_ = 0;
    Motion::Tween enter_; HFONT font_ = nullptr; HBRUSH fieldBrush_ = nullptr;
    int Px(float dip) const { return PopupKit::Px(owner_, dip); }
    float ListTop() const { return Layout::header + Layout::filter; }
    float ListHeight() const { return height_ - ListTop() - 1; }
    D2D1_RECT_F CloseBox() const { const float r = Layout::width - 1 - Layout::padX; return {r - Layout::close, 12, r, 12 + Layout::close}; }
    D2D1_RECT_F Field() const { const float x = 1 + Layout::padX + Layout::rowPad; return {x, Layout::header, Layout::width - x, Layout::header + Layout::field}; }   // the title's own left edge, the keys' right one
    static COLORREF FieldGray() { return Design::NativeGray(Design::Surface::field); }
    static COLORREF Ink(float a) { return Design::NativeOver(Design::Surface::field, a); }
    std::wstring Query() const { if (!edit_) return L""; std::wstring s(static_cast<size_t>(GetWindowTextLengthW(edit_)) + 1, L'\0'); s.resize(static_cast<size_t>(GetWindowTextW(edit_, s.data(), static_cast<int>(s.size())))); return s; }
    void Build() {
        lines_.clear(); const auto q = Query(); float y = 0;
        for (auto& sec : Sections()) {
            std::vector<const Shortcut*> rows; for (auto& r : sec.rows) if (RowShown(r) && (RowMatches(r, q) || Matches(sec.title, q))) rows.push_back(&r);
            if (rows.empty()) continue;
            y += Layout::sectionTop; lines_.push_back({true, sec.title, nullptr, y}); y += Layout::heading;
            for (auto* r : rows) { lines_.push_back({false, r->label, r, y}); y += Layout::row; }
        }
        if (lines_.empty()) { y += Layout::sectionTop; lines_.push_back({true, TR(shortcuts_no_match), nullptr, y}); y += Layout::heading; }
        content_ = y + Layout::bottom; scroll_ = std::clamp(scroll_, 0.f, std::max(0.f, content_ - ListHeight()));
    }
    float NaturalHeight() const { float y = 0; for (auto& sec : Sections()) { size_t n = 0; for (auto& r : sec.rows) if (RowShown(r)) ++n; y += Layout::sectionTop + Layout::heading + Layout::row * n; } return 1 + ListTop() + y + Layout::bottom; }
    void Paint() {
        Chrome& chrome_ = *surface_; // offscreen in RenderForTest
        using namespace Layout;
        if (!chrome_.RenderTarget()) chrome_.Resize();
        auto* t = chrome_.RenderTarget(); if (!t || !chrome_.SolidBrush()) return;
        const auto now = Motion::Now(); chrome_.keyboardModality = keyboard_;
        t->BeginDraw(); t->Clear(PopupKit::Gray(Surface));
        PopupKit::DrawText(chrome_, TR(shortcuts_title), {1 + padX + rowPad, 13, width - 60, 43}, {24, 30, 0, false, false, true}, PopupKit::White(1));
        const auto cb = CloseBox(); const auto cv = motion_.Visual(CloseHit, now); const float lit = std::max(cv.hover, cv.press);
        if (lit > 0) PopupKit::Fill(chrome_, cb, Design::Radius::r8, PopupKit::Gray(cv.press > cv.hover ? 0x3E : 0x33, lit));
        glyphs_.Draw(chrome_, PopupKit::Glyphs::close, cb, closeGlyph, PopupKit::White(0xB3 / 255.f));
        if (closeFocus_ && GetFocus() == hwnd_) PopupKit::InsetRing(chrome_, cb, Design::Radius::r8);
        const auto f = Field();
        Kit::Field(chrome_, f, GetFocus() == edit_);
        glyphs_.Draw(chrome_, PopupKit::Glyphs::search, {f.left + 11, f.top, f.left + 27, f.bottom}, 16, PopupKit::White(Design::Text::muted));
        t->PushAxisAlignedClip({0, ListTop(), width, height_ - 1}, D2D1_ANTIALIAS_MODE_ALIASED);
        for (size_t i = 0; i < lines_.size(); ++i) {
            const auto& l = lines_[i]; const float y = ListTop() + l.top - scroll_; if (y > height_ || y + row < ListTop()) continue;
            if (l.heading) { PopupKit::DrawText(chrome_, l.text, {1 + padX + rowPad, y + 8, width - padX, y + 24}, {12, 16}, PopupKit::White(Design::Text::label)); continue; }
            const D2D1_RECT_F r{1 + padX, y, width - 1 - padX, y + row};
            if (static_cast<int>(i) == hoverRow_) PopupKit::Fill(chrome_, r, rowRadius, PopupKit::Gray(0x33));
            const float x = SettingsVisuals::Caps(chrome_, l.shortcut->keys, r.right - rowPad, (r.top + r.bottom) / 2, false);
            PopupKit::DrawText(chrome_, l.text, {r.left + rowPad, y + 8, x - 8, y + 28}, {14, 20}, PopupKit::White(1));
        }
        t->PopAxisAlignedClip();
        // More below: the last row dissolves instead of being cut.
        if (const float more = content_ - ListHeight() - scroll_; more > 1) {
            auto* b = chrome_.SolidBrush(); const float tall = Layout::fade, bottom = height_ - 1; const auto c = PopupKit::Gray(Surface);
            for (float k = 0; k < tall; ++k) { const float u = (k + 1) / tall; b->SetColor(D2D1::ColorF(c.r, c.g, c.b, u * u * (3 - 2 * u) * std::min(1.f, more / 8))); t->FillRectangle({k >= tall - radius ? radius - 4 : 1.f, bottom - tall + k, k >= tall - radius ? width - radius + 4 : width - 1, bottom - tall + k + 1}, b); }
        }
        PopupKit::Outline(chrome_, width, height_, radius, PopupKit::White(0x0F / 255.f));
        if (t->EndDraw() == D2DERR_RECREATE_TARGET) chrome_.RecreateTarget();
    }
    POINT Rest() const { return {(page_.left + page_.right - Px(Layout::width)) / 2, page_.top + Px(Layout::pageMargin)}; }
    void Place(float progress) {
        const POINT p = Rest(); SetWindowPos(hwnd_, HWND_TOP, p.x, p.y - Px(reduced_ ? 0 : Layout::slide * (1 - progress)), Px(Layout::width), Px(height_), SWP_NOACTIVATE);
        PopupKit::SetAlpha(hwnd_, progress);
        if (veil_) SetLayeredWindowAttributes(veil_, 0, static_cast<BYTE>(std::lround(255 * Layout::veil * progress)), LWA_ALPHA);
    }
    void PlaceEdit() { const auto f = Field(); SetWindowPos(edit_, nullptr, Px(f.left + 36), Px(f.top + 8), Px(f.right - f.left - 48), Px(18), SWP_NOZORDER | SWP_NOACTIVATE); }
    void Repaint() { if (visible_) { Paint(); ValidateRect(hwnd_, nullptr); NativeUI::EditBuffer::Flush(edit_); } }
    void Wake() { pump_.Request(NextWake(Motion::Now())); }
    void Scroll(float dy) { const float before = scroll_; scroll_ = std::clamp(scroll_ + dy, 0.f, std::max(0.f, content_ - ListHeight())); if (scroll_ != before) Repaint(); }
    void Close() { const bool was = visible_; Hide(); if (was && closed_) closed_(); }
    int RowAt(float x, float y) const { if (y < ListTop() || x < 1 + Layout::padX || x > Layout::width - 1 - Layout::padX) return -1; for (size_t i = 0; i < lines_.size(); ++i) { const float top = ListTop() + lines_[i].top - scroll_; if (!lines_[i].heading && y >= top && y < top + Layout::row) return static_cast<int>(i); } return -1; }
    bool Key(WPARAM key) {
        if (key == VK_ESCAPE) { Close(); return true; }
        if (key == VK_TAB) { keyboard_ = true; if (GetFocus() == edit_) { closeFocus_ = true; SetFocus(hwnd_); } else { closeFocus_ = false; SetFocus(edit_); } Repaint(); return true; }
        if ((key == VK_RETURN || key == VK_SPACE) && GetFocus() == hwnd_ && closeFocus_) { Close(); return true; }
        if (key == VK_DOWN) { Scroll(Layout::row); return true; } if (key == VK_UP) { Scroll(-Layout::row); return true; }
        if (key == VK_NEXT) { Scroll(ListHeight() - Layout::row); return true; } if (key == VK_PRIOR) { Scroll(-(ListHeight() - Layout::row)); return true; }
        return false;
    }
    static LRESULT CALLBACK EditProc(HWND h, UINT msg, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR data) {
        auto* self = reinterpret_cast<Panel*>(data);
        switch (msg) {
        case WM_GETDLGCODE: return DefSubclassProc(h, msg, w, l) | DLGC_WANTALLKEYS;
        case WM_KEYDOWN: if (self->Key(w)) return 0; break;
        case WM_CHAR: if (w == L'\t' || w == L'\r' || w == 27) return 0; break;
        case WM_MOUSEWHEEL: SendMessageW(self->hwnd_, msg, w, l); return 0;
        }
        return DefSubclassProc(h, msg, w, l);
    }
    static LRESULT CALLBACK VeilProc(HWND h, UINT msg, WPARAM w, LPARAM l) {   // a press on the veil closes the panel, as beside a dialog
        if (msg == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
        if (msg == WM_ERASEBKGND) { RECT c{}; GetClientRect(h, &c); HDC dc = reinterpret_cast<HDC>(w); SetDCBrushColor(dc, Design::NativeGray(0)); FillRect(dc, &c, static_cast<HBRUSH>(GetStockObject(DC_BRUSH))); return 1; }
        if (msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN) { if (HWND panel = reinterpret_cast<HWND>(GetWindowLongPtrW(h, GWLP_USERDATA))) PostMessageW(panel, WM_APP + 1, 0, 0); return 0; }
        return DefWindowProcW(h, msg, w, l);
    }
    // The veil covers the window's client area; the window's own rounded corners cut it (a normal window).
    void ShowVeil() {
        if (!veil_) return;
        RECT c{}; GetClientRect(owner_, &c); MapWindowPoints(owner_, nullptr, reinterpret_cast<POINT*>(&c), 2);
        const int w = c.right - c.left, h = c.bottom - c.top, d = IsZoomed(owner_) ? 0 : 2 * Px(NativeUI::windowCornerRadius);
        SetWindowRgn(veil_, d ? CreateRoundRectRgn(0, 0, w + 1, h + 1, d, d) : nullptr, FALSE);
        SetWindowPos(veil_, hwnd_, c.left, c.top, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
    static LRESULT CALLBACK Proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
        auto* self = reinterpret_cast<Panel*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (msg == WM_NCCREATE) { self = static_cast<Panel*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams); SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self)); self->hwnd_ = h; }
        return self ? self->Handle(h, msg, w, l) : DefWindowProcW(h, msg, w, l);
    }
    LRESULT Handle(HWND h, UINT msg, WPARAM w, LPARAM l) {
        const float s = 96.f / PopupKit::Dpi(h);
        switch (msg) {
        case WM_GETOBJECT: { LRESULT r; if (uia_.OnGetObject(h, w, l, r)) return r; break; }
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: { PAINTSTRUCT ps; BeginPaint(h, &ps); Paint(); EndPaint(h, &ps); NativeUI::EditBuffer::Flush(edit_); return 0; }
        case WM_CTLCOLOREDIT: { HDC dc = reinterpret_cast<HDC>(w); NativeUI::EditBuffer::Clip(reinterpret_cast<HWND>(l), dc); SetTextColor(dc, Ink(.9f)); SetBkColor(dc, FieldGray()); return reinterpret_cast<LRESULT>(fieldBrush_); }
        case WM_COMMAND: if (reinterpret_cast<HWND>(l) == edit_ && HIWORD(w) == EN_CHANGE) { scroll_ = 0; Build(); Repaint(); } return 0;
        case WM_MOUSEACTIVATE: return MA_ACTIVATE;
        case WM_ACTIVATE: if (LOWORD(w) == WA_INACTIVE && visible_) PostMessageW(h, WM_APP + 2, 0, 0); return 0;
        case WM_APP + 2: if (visible_ && GetForegroundWindow() != h) Close(); return 0;  // a click elsewhere
        case WM_TIMER: if (w == PopupKit::Pump::TimerId) { KillTimer(h, w); const auto now = Motion::Now(); Frame(now); pump_.Request(NextWake(now)); } return 0;
        case WM_MOUSEWHEEL: Scroll(-GET_WHEEL_DELTA_WPARAM(w) / 120.f * Layout::row * 3); return 0;
        case WM_MOUSEMOVE: { TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, h, 0}; TrackMouseEvent(&t); const float x = GET_X_LPARAM(l) * s, y = GET_Y_LPARAM(l) * s;
            const int hit = PopupKit::Contains(CloseBox(), x, y) ? CloseHit : None, row = RowAt(x, y);
            if (hit != hover_ || row != hoverRow_) { hover_ = hit; hoverRow_ = row; motion_.SetInteraction(hover_, pressed_ == hover_ ? pressed_ : 0, Motion::Now()); Repaint(); Wake(); } return 0; }
        case WM_MOUSELEAVE: hover_ = 0; hoverRow_ = -1; motion_.SetInteraction(0, 0, Motion::Now()); Repaint(); Wake(); return 0;
        case WM_LBUTTONDOWN: { keyboard_ = false; const float x = GET_X_LPARAM(l) * s, y = GET_Y_LPARAM(l) * s; pressed_ = PopupKit::Contains(CloseBox(), x, y) ? CloseHit : None;
            if (pressed_) { SetCapture(h); motion_.SetInteraction(hover_, pressed_, Motion::Now()); Repaint(); Wake(); } else if (PopupKit::Contains(Field(), x, y)) SetFocus(edit_); return 0; }
        case WM_LBUTTONUP: { const float x = GET_X_LPARAM(l) * s, y = GET_Y_LPARAM(l) * s; const int was = pressed_; pressed_ = 0; if (GetCapture() == h) ReleaseCapture(); motion_.SetInteraction(hover_, 0, Motion::Now()); Repaint(); Wake(); if (was == CloseHit && PopupKit::Contains(CloseBox(), x, y)) Close(); return 0; }
        case WM_KEYDOWN: if (Key(w)) return 0; break;
        case WM_SETFOCUS: closeFocus_ = true; Repaint(); return 0;
        case WM_KILLFOCUS: Repaint(); return 0;
        case WM_APP + 1: Close(); return 0;
        case WM_DPICHANGED: if (visible_) Show(page_); return 0;
        case WM_NCDESTROY: uia_.Detach(); hwnd_ = edit_ = nullptr; visible_ = false; break;
        }
        return DefWindowProcW(h, msg, w, l);
    }
public:
    ~Panel() { Dispose(); }
    bool Create(HINSTANCE instance, HWND owner, const std::wstring& root, std::function<void()> wake = nullptr) {
        owner_ = owner; motion_.EnablePolish(); chrome_.SetMotion(&motion_);
        PopupKit::Register(instance, L"FaeShortcutsPanel", Proc);
        if (!PopupKit::CreatePopup(instance, owner, L"FaeShortcutsPanel", TR(shortcuts_title), 0, this, Layout::radius, WS_POPUP | WS_CLIPCHILDREN)) return false;
        pump_.Bind(hwnd_, std::move(wake));
        WNDCLASSW vc{}; vc.lpfnWndProc = VeilProc; vc.hInstance = instance; vc.lpszClassName = L"FaeShortcutsVeil"; vc.hbrBackground = nullptr; vc.hCursor = LoadCursor(nullptr, IDC_ARROW); RegisterClassW(&vc);
        veil_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_LAYERED | WS_EX_NOACTIVATE, vc.lpszClassName, L"", WS_POPUP, 0, 0, 1, 1, owner, nullptr, instance, nullptr);
        if (veil_) { SetWindowLongPtrW(veil_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(hwnd_)); NativeUI::ConfigurePopup(veil_); }
        edit_ = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 1, 1, hwnd_, nullptr, instance, nullptr); NativeUI::SelectAllOnCtrlA(edit_);
        if (!edit_) return false;
        SendMessageW(edit_, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0); SendMessageW(edit_, EM_SETLIMITTEXT, 128, 0);
        SetWindowSubclass(edit_, EditProc, 0xC5, reinterpret_cast<DWORD_PTR>(this));
        // The filter's placeholder, inside the field's composed image (also back as soon as the field is emptied).
        NativeUI::EditBuffer::Attach(edit_, [this](HWND h, HDC dc, const RECT& client) {
            if (GetWindowTextLengthW(h) != 0) return;
            RECT rc = client; HGDIOBJ old = SelectObject(dc, font_); SetBkMode(dc, TRANSPARENT); SetTextColor(dc, Ink(.4f)); DrawTextW(dc, TR(shortcuts_filter), -1, &rc, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS); SelectObject(dc, old);
        });
        fieldBrush_ = CreateSolidBrush(FieldGray());
        Accessibility::Host host; host.window = hwnd_;
        host.nodes = [this] {
            std::vector<Accessibility::Node> nodes; if (!visible_) return nodes;
            Accessibility::Node g; g.key = 100; g.role = Accessibility::Role::List; g.name = TR(shortcuts_title); g.automationId = L"ShortcutsPanel"; g.focusable = false; GetWindowRect(hwnd_, &g.bounds); nodes.push_back(g);
            Accessibility::Node c; c.key = CloseHit; c.parent = 100; c.name = TR(common_close); c.accelerator = TR(key_escape); c.automationId = L"ShortcutsClose"; const auto b = CloseBox(); RECT r{Px(b.left), Px(b.top), Px(b.right), Px(b.bottom)}; MapWindowPoints(hwnd_, nullptr, reinterpret_cast<POINT*>(&r), 2); c.bounds = r; nodes.push_back(c);
            long long key = 1000; int pos = 0, count = 0; for (auto& l : lines_) if (!l.heading) ++count;
            for (auto& l : lines_) { if (l.heading) continue; Accessibility::Node n; n.key = ++key; n.parent = 100; n.role = Accessibility::Role::ListItem; n.name = l.text; std::wstring k; k = KeysText(*l.shortcut); n.accelerator = k; n.focusable = false; n.position = ++pos; n.count = count; GetWindowRect(hwnd_, &n.bounds); n.offscreen = true; nodes.push_back(n); }
            return nodes; };
        host.focused = [this]() -> long long { return GetFocus() == hwnd_ && closeFocus_ ? CloseHit : 0; };
        host.invoke = [this](long long key) { if (key == CloseHit) PostMessageW(hwnd_, WM_APP + 1, 0, 0); };
        host.label = [this](HWND child, Accessibility::Node& n) { if (child != edit_) return false; n.name = TR(shortcuts_filter); n.automationId = L"ShortcutsFilter"; return true; };
        uia_.Attach(std::move(host));
        return SUCCEEDED(chrome_.Init(hwnd_, root));
    }
    void Dispose() { if (veil_ && IsWindow(veil_)) DestroyWindow(veil_); veil_ = nullptr; pump_.Stop(); uia_.Detach(); chrome_.Dispose(); glyphs_.Clear(); if (hwnd_ && IsWindow(hwnd_)) DestroyWindow(hwnd_); if (font_) DeleteObject(font_); if (fieldBrush_) DeleteObject(fieldBrush_); font_ = nullptr; fieldBrush_ = nullptr; hwnd_ = edit_ = nullptr; visible_ = false; }
    // Called after Échap / ✕ / click elsewhere closed the panel (not after Hide()).
    void SetClosed(std::function<void()> closed) { closed_ = std::move(closed); }
    void Show(RECT pageScreen) {
        if (!hwnd_) return;
        const bool was = visible_; page_ = pageScreen;
        if (!was) { HWND f = GetFocus(); restore_ = f != edit_ && f != hwnd_ ? f : nullptr; SetWindowTextW(edit_, L""); scroll_ = 0; }
        if (font_) DeleteObject(font_);
        font_ = CreateFontW(-Px(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Geist");
        SendMessageW(edit_, WM_SETFONT, reinterpret_cast<WPARAM>(font_), FALSE);
        const float room = static_cast<float>(pageScreen.bottom - pageScreen.top) * 96.f / PopupKit::Dpi(owner_) - 2 * Layout::pageMargin;
        height_ = std::max(ListTop() + 2 * Layout::row, std::min(NaturalHeight(), room));
        visible_ = true; Build();
        if (!was) { enter_.Snap(reduced_ ? 1.f : 0.f); enter_.Set(1, Motion::Now(), Motion::Milliseconds(static_cast<int>(Layout::enterMs)), false, Motion::Curve::EaseOut); }
        Place(was ? 1.f : enter_.Value(Motion::Now())); PlaceEdit(); chrome_.Resize();
        ShowWindow(hwnd_, SW_SHOW); ShowVeil(); Paint(); ValidateRect(hwnd_, nullptr);
        SetForegroundWindow(hwnd_); SetFocus(edit_); closeFocus_ = false;
        if (uia_.Listening()) { uia_.ChildrenChanged(100); uia_.Raise(100, UIA_Window_WindowOpenedEventId); }
        Wake();
    }
    void Hide() {
        if (!hwnd_ || !visible_) return;
        const bool had = GetFocus() == edit_ || GetFocus() == hwnd_; visible_ = false; ShowWindow(hwnd_, SW_HIDE); if (veil_) ShowWindow(veil_, SW_HIDE);
        if (had) { if (restore_ && IsWindow(restore_)) SetFocus(restore_); else if (owner_) SetForegroundWindow(owner_); }
        restore_ = nullptr; pump_.Request({});
    }
    bool Visible() const { return visible_; }
    HWND Window() const { return hwnd_; }
    HWND FilterEdit() const { return edit_; }
    int VisibleRowCount() const { int n = 0; for (auto& l : lines_) if (!l.heading) ++n; return n; }
    void SetReducedMotion(bool reduced) { reduced_ = reduced; motion_.SetReducedMotion(reduced); if (reduced) enter_.Settle(); }
    Motion::Wake NextWake(Motion::Time now) const { auto w = motion_.NextWake(now); if (visible_ && enter_.Moving(now)) w = Motion::Earlier(w, Motion::Frame()); return w; }
    void Frame(Motion::Time now) { if (!visible_) return; Place(enter_.Value(now)); Paint(); ValidateRect(hwnd_, nullptr); }
    bool KeyForTest(WPARAM key) { return Key(key); }
    void PaintForTest() { Paint(); }
    bool RenderForTest(const std::wstring& root, const wchar_t* png, UINT dpi = 96) { return PopupKit::RenderPng(root, Layout::width, height_, dpi, png, surface_, [this] { Paint(); }); }
};
} // namespace ShortcutsPanel
} // namespace NativeChrome
