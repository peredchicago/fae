#pragma once
#include "i18n.h"
// Suggestion list under the address bar (issue #20).
//
// An owned, never-activated popup (WS_EX_NOACTIVATE + MA_NOACTIVATE): keyboard
// focus stays in the address EDIT, which drives the active row with the arrows
// (combobox / aria-activedescendant model). The host owns the data and every
// action; this window only draws rows and reports pointer intent.
//
// Motion: none. The list is opened, retargeted and dismissed dozens of times a
// day from the keyboard, so it appears and updates instantly (Raycast-style);
// row hover and the active row change without transition. One exception (QA Adresse 3, Designer 17/12): a row taken
// out of history leaves: it fades in 100 ms (Reveal::fade) while its height goes 32 -> 0 in 160 ms on Curves::emphasized
// (DrawerMotion::scroll); the rows under it and the window's bottom follow, nothing jumps. Reduced motion: at once.
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <functional>
#include <string>
#include "chrome.h"
#include "address.h"
#include "native-ui.h"
#include "tooltip.h"

namespace NativeChrome::AddressUI {
namespace Layout {
inline constexpr float pad = Design::Space::md, row = 34;   // pad 8 under the piece, rows 34, 17 between the pages and the searches
inline constexpr float radius = NativeUI::nativeCornerRadius, split = 17;
inline constexpr float slot = 28, gap = Design::Space::xs, noteGap = 10, noteSize = 12;
inline constexpr float remove = Design::Size::compact, removeInset = Design::Space::xs;
inline constexpr float anchorGap = 0;                                    // it hangs from the bar's foot
inline constexpr float border = .02f;                                                    // hairline, as the popovers
inline float Height(size_t rows, bool parted = false) { return pad * 2 + row * static_cast<float>(rows) + (parted ? split : 0); }
}

struct Hooks {
    std::function<void(int)> open;   // row clicked
    std::function<void(int)> remove; // "Retirer de l'historique" clicked
    // Remembered favicon of a site (no network: only sites already visited).
    std::function<std::shared_ptr<const FaviconImage>(const std::wstring&)> icon;
};

class Suggestions {
    HWND hwnd_ = nullptr; Tooltip::Tools tip_;
    Chrome chrome_;
    Hooks hooks_;
    AddressBar::Suggestions data_;
    std::wstring engine_ = L"Google";
    int active_ = 0, hover_ = -1, pressed_ = -1;
    bool hoverRemove_ = false, pressRemove_ = false, tracking_ = false, visible_ = false;
    UINT dpi_ = 96;
    float width_ = 0; // DIP width of the last paint (hit tests use the same geometry)
    AddressBar::Suggestion leaving_; int leavingAt_ = -1; Motion::Time leftAt_{}, clock_{}; int left_ = 0, top_ = 0, right_ = 0; bool above_ = false;
    int Y(int tall) const { return above_ ? top_ - tall : top_; }
    static constexpr UINT_PTR DepartTimer = 1;
    Motion::Time Clock() const { return clock_ == Motion::Time{} ? Motion::Now() : clock_; }
    float Since(Motion::Time now) const { return static_cast<float>(std::chrono::duration<double, std::milli>(now - leftAt_).count()); }
    // The height the leaving row still takes, and its opacity.
    float Gone(Motion::Time now) const { if (leavingAt_ < 0) return 0; return Layout::row * (1 - Downloads::Curves::emphasized.At(Since(now) / static_cast<float>(Downloads::DrawerMotion::scroll.count()))); }
    float LeavingAlpha(Motion::Time now) const { return leavingAt_ < 0 ? 0.f : 1 - Motion::Clamp(Since(now) / static_cast<float>(Downloads::Reveal::fade.count())); }
    float Below(int i, Motion::Time now) const { return leavingAt_ >= 0 && i >= leavingAt_ ? Gone(now) : 0; }

    // The first search under the pages: a hairline parts them (-1: one kind of rows only).
    int Parted() const { for (int i = 1; i < static_cast<int>(data_.rows.size()); ++i) if (data_.rows[i].kind == AddressBar::Kind::Search && data_.rows[i - 1].kind != AddressBar::Kind::Search) return i; return -1; }
    float Top(int i) const { const int at = Parted(); return Layout::pad + Layout::row * i + (at >= 0 && i >= at ? Layout::split : 0); }
    float Tall() const { return Layout::Height(data_.rows.size(), Parted() >= 0); }
    int Px(float dip) const { return static_cast<int>(std::lround(dip * dpi_ / 96.f)); }
    float Width() const { RECT r{}; if (hwnd_ && GetClientRect(hwnd_, &r) && r.right > 0) return r.right * 96.f / dpi_; return width_; }
    D2D1_RECT_F Row(int i) const { const float top = Top(i) + Below(i, Clock()); return {Layout::pad, top, Width() - Layout::pad, top + Layout::row}; }
    bool Removable(int i) const { return i >= 0 && i < static_cast<int>(data_.rows.size()) && data_.rows[i].kind == AddressBar::Kind::Site && !data_.rows[i].popular && !data_.rows[i].unvisited; }
    D2D1_RECT_F RemoveBox(int i) const { auto r = Row(i); return {r.right - Layout::removeInset - Layout::remove, (r.top + r.bottom - Layout::remove) / 2, r.right - Layout::removeInset, (r.top + r.bottom + Layout::remove) / 2}; }
    int HitRow(float y) const { if (leavingAt_ >= 0) return -1;   /* 160 ms: the rows are moving */
        for (int i = 0; i < static_cast<int>(data_.rows.size()); ++i) if (y >= Top(i) && y < Top(i) + Layout::row) return i;
        return -1; }
    static bool Inside(D2D1_RECT_F r, float x, float y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }

public:
    static const wchar_t* IconFor(const AddressBar::Suggestion& row) { return row.kind == AddressBar::Kind::Search ? L"search" : row.kind == AddressBar::Kind::Action && row.icon ? row.icon : L"favicon"; }
    // A visited page reads by its name: the title first, in full ink, then its address, dimmed (it was the
    // other way round). A host row keeps the host, which is its name.
    static bool TitleFirst(const AddressBar::Suggestion& row) { return (row.kind == AddressBar::Kind::Site || row.kind == AddressBar::Kind::Tab) && !row.host && !row.title.empty(); }
    static const std::wstring& Main(const AddressBar::Suggestion& row) { return TitleFirst(row) ? row.title : row.text; }
    // Without its query, unless that is what was typed.
    static std::wstring ShortAddress(const AddressBar::Suggestion& row) {
        const auto cut = row.text.find_first_of(L"?#");
        return cut == std::wstring::npos || (row.match != std::wstring::npos && row.match + row.matchLength > cut) ? row.text : row.text.substr(0, cut);
    }
    std::wstring Note(const AddressBar::Suggestion& row) const {
        switch (row.kind) {
        case AddressBar::Kind::Site: return row.host && row.pages > 0 ? TRP(history_pages_count, row.pages) : TitleFirst(row) ? ShortAddress(row) : row.title;   // QA Adresse 3: « gitlab.com · 12 pages »
        case AddressBar::Kind::Tab: return TitleFirst(row) ? ShortAddress(row) : L"";
        case AddressBar::Kind::Action: return L"";
        case AddressBar::Kind::Address: return TR(suggest_open_address);
        default: return TRF(suggest_search_with, engine_);
        }
    }
    // What kind of row it is, at its right edge: an open tab, a bookmark, an action's shortcut.
    static std::wstring Tag(const AddressBar::Suggestion& row) {
        if (row.kind == AddressBar::Kind::Tab) return TR(suggest_go_to_tab);
        if (row.kind == AddressBar::Kind::Action) return row.keys;
        return row.favorite && !row.host ? TR(suggest_favorite) : L"";
    }
    // Spoken form of a row for UI Automation.
    std::wstring Spoken(int i) const {
        if (i < 0 || i >= static_cast<int>(data_.rows.size())) return L"";
        const auto& row = data_.rows[i]; const auto note = Note(row), tag = Tag(row);
        return Main(row) + (note.empty() ? L"" : L", " + note) + (tag.empty() ? L"" : L", " + tag);
    }

    bool Create(HINSTANCE instance, HWND owner, const std::wstring& root, Hooks hooks) {
        hooks_ = std::move(hooks);
        WNDCLASSW wc{}; wc.lpfnWndProc = Proc; wc.hInstance = instance; wc.hCursor = LoadCursor(nullptr, IDC_ARROW); wc.lpszClassName = L"BrowserAddressSuggestions";
        RegisterClassW(&wc);
        CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, TR(suggest_window_name), WS_POPUP, 0, 0, 1, 1, owner, nullptr, instance, this);
        if (!hwnd_) return false;
        NativeUI::ConfigurePopup(hwnd_, Layout::radius);
        tip_.Create(instance, hwnd_, root);
        chrome_.textCacheLimit = 256;
        return SUCCEEDED(chrome_.Init(hwnd_, root));
    }
    void Dispose() { tip_.Dispose(); chrome_.Dispose(); hwnd_ = nullptr; visible_ = false; }
    HWND Window() const { return hwnd_; }
    bool Visible() const { return visible_; }
    int Active() const { return active_; }
    const AddressBar::Suggestions& Data() const { return data_; }
    UINT RenderDpiForTest() const { return chrome_.dpi; }   // the DPI the rows are drawn at (tests/ui/address_popup_dpi_test.cpp)
    // Screen pixels of row `i` (UI Automation bounds).
    RECT RowScreen(int i) const {
        auto r = Row(i); RECT p{Px(r.left), Px(r.top), Px(r.right), Px(r.bottom)};
        if (hwnd_) MapWindowPoints(hwnd_, nullptr, reinterpret_cast<POINT*>(&p), 2);
        return p;
    }
    RECT Bounds() const { RECT r{}; if (hwnd_) GetWindowRect(hwnd_, &r); return r; }

    // `left`, `right`: screen pixels of the address field; `top`: its bottom edge (`above`: its top edge, the list stands on it).
    void Show(AddressBar::Suggestions data, int active, std::wstring engine, int left, int top, int right, UINT dpi, bool above = false) {
        if (!hwnd_) return;
        if (data.rows.empty()) { Hide(); return; }
        const bool same = visible_ && data.rows.size() == data_.rows.size();
        data_ = std::move(data); engine_ = std::move(engine); dpi_ = dpi;
        active_ = std::clamp(active, 0, static_cast<int>(data_.rows.size()) - 1);
        if (!same) { hover_ = -1; hoverRemove_ = false; }
        if (hover_ >= static_cast<int>(data_.rows.size())) hover_ = -1;
        left_ = left; above_ = above; top_ = top + (above ? -1 : 1) * Px(Layout::anchorGap); right_ = right; const int tall = Px(Tall() + Gone(Clock()));
        SetWindowPos(hwnd_, HWND_TOP, left_, Y(tall), right_ - left_, tall, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        // Painted now, at its new size, before the keystroke that changed it returns: a list shown or
        // grown and left for a later WM_PAINT shows its previous rows (or nothing) meanwhile.
        visible_ = true; RefreshTip(); InvalidateRect(hwnd_, nullptr, FALSE); UpdateWindow(hwnd_);
    }
    // QA Adresse 3: row `at` (`row`) was taken out; called just before Show() with the rows left.
    void Depart(int at, AddressBar::Suggestion row, bool reduced) {
        if (!hwnd_ || reduced || !visible_) { leavingAt_ = -1; return; }
        leaving_ = std::move(row); leavingAt_ = at; leftAt_ = Clock(); hover_ = -1; hoverRemove_ = false; SetTimer(hwnd_, DepartTimer, 10, nullptr);
    }
    bool DepartingForTest() const { return leavingAt_ >= 0; }
    float GoneForTest(Motion::Time now) const { return Gone(now); }
    float LeavingAlphaForTest(Motion::Time now) const { return LeavingAlpha(now); }
    void ClockForTest(Motion::Time t) { clock_ = t; }
    void StepForTest() { Step(); }
    void Hide() {
        if (!hwnd_ || !visible_) return;
        if (leavingAt_ >= 0) { KillTimer(hwnd_, DepartTimer); leavingAt_ = -1; }
        visible_ = false; hover_ = pressed_ = -1; hoverRemove_ = pressRemove_ = false;
        if (GetCapture() == hwnd_) ReleaseCapture();
        ShowWindow(hwnd_, SW_HIDE);
    }
    void SetActive(int i) { if (i == active_) return; active_ = i; if (visible_) { InvalidateRect(hwnd_, nullptr, FALSE); UpdateWindow(hwnd_); } }

    // Draws into the current target in popup DIPs (also used by the native fixture).
    void PaintRows(Chrome& c, float width) {
        width_ = width;
        auto* target = c.RenderTarget(); auto* brush = c.SolidBrush();
        const float canvas = Design::Surface::panel;
        target->Clear(Design::Tone(canvas));
        const auto now = Clock();
        auto drawRow = [&](int i, const AddressBar::Suggestion& row, float top, bool isActive, bool isHover) {
            const D2D1_RECT_F r{Layout::pad, top, width - Layout::pad, top + Layout::row};
            if (isActive || isHover) {
                brush->SetColor(Design::Tone(isActive ? Design::Surface::hover : Design::Surface::raised)); c.FillCorners(r, Design::Radius::control);
            }
            constexpr float shift = 0;
            const D2D1_RECT_F slot{r.left + shift, r.top + (Layout::row - Layout::slot) / 2, r.left + shift + Layout::slot, r.top + (Layout::row + Layout::slot) / 2};
            const auto image = hooks_.icon && !row.site.empty() && row.kind != AddressBar::Kind::Search ? hooks_.icon(row.site) : nullptr;
            if (!c.DrawSiteImage(image, slot)) c.Icon(IconFor(row), slot, Design::Size::glyphSmall, Design::Text::secondary);
            const bool removable = isHover && Removable(i);
            const auto removeBox = RemoveBox(i);
            float right = (removable ? r.right - Layout::removeInset - Layout::remove - Layout::gap : r.right - Design::Space::md);
            float x = slot.right + Layout::gap;
            const auto& type = Design::Type::address;
            const bool search = row.kind == AddressBar::Kind::Search, aside = search || (row.host && row.pages > 0);   // on the right: the engine, a site's pages
            const auto note = search ? engine_ : Note(row);
            if (const auto tag = Tag(row); !tag.empty()) {
                const float w = c.TextWidth(tag, Layout::noteSize, false, false, 0);
                c.Text(tag, {right - w, r.top, right + 1, r.bottom}, Layout::noteSize, row.kind == AddressBar::Kind::Tab ? Design::Text::label : Design::Text::muted); right -= w + Layout::noteGap;
            }
            if (aside && !note.empty()) {
                const float w = c.TextWidth(note, Layout::noteSize, false, false, 0);
                c.Text(note, {right - w, r.top, right + 1, r.bottom}, Layout::noteSize, Design::Text::muted); right -= w + Layout::noteGap;
            }
            target->PushAxisAlignedClip(D2D1::RectF(x, r.top, right, r.bottom), D2D1_ANTIALIAS_MODE_ALIASED);
            const bool titled = TitleFirst(row);
            auto run = [&](const std::wstring& s, float opacity, bool medium) {
                if (s.empty() || x >= right) return;
                const float w = c.TextWidth(s, type.size, medium, false, type.tracking);
                c.Text(s, {x, r.top, x + w + 1, r.bottom}, type.size, opacity, false, medium, type.tracking);
                x += w;
            };
            const float cap = note.empty() || aside ? right : x + (right - x) * .72f; // the note keeps room
            target->PushAxisAlignedClip(D2D1::RectF(x, r.top, cap, r.bottom), D2D1_ANTIALIAS_MODE_ALIASED);
            // The typed characters stand out in the address (medium), wherever it is on the row.
            auto address = [&](const std::wstring& s, float rest, float match) {
                if (row.match == std::wstring::npos || row.match + row.matchLength > s.size()) { run(s, rest, false); return; }
                run(s.substr(0, row.match), rest, false);
                run(s.substr(row.match, row.matchLength), match, true);
                run(s.substr(row.match + row.matchLength), rest, false);
            };
            if (titled) c.Text(row.title, {x, r.top, cap, r.bottom}, type.size, 1.f, false, false, type.tracking), x += c.TextWidth(row.title, type.size, false, false, type.tracking);
            else address(row.text, row.kind == AddressBar::Kind::Site ? Design::Text::label : 1.f, 1.f);
            target->PopAxisAlignedClip();
            x = std::min(x, cap);
            if (!aside && !note.empty() && x + Layout::noteGap < right) {
                x += Layout::noteGap;
                c.Text(note, {x, r.top, right, r.bottom}, Layout::noteSize, Design::Text::muted);
            }
            target->PopAxisAlignedClip();
            if (removable) {
                const auto box = removeBox;
                if (hoverRemove_) { brush->SetColor(Design::Tone(pressRemove_ ? Design::Surface::pressed : Design::Surface::selected)); c.FillCorners(box, Design::Radius::Of(8)); }
                c.Icon(L"close", box, 14, .8f);
            }
        };
        for (int i = 0; i < static_cast<int>(data_.rows.size()); ++i) drawRow(i, data_.rows[i], Top(i) + Below(i, now), i == active_, i == hover_);
        if (const int at = Parted(); at >= 0) { const float y = Top(at) + Below(at, now) - (Layout::split + 1) / 2; brush->SetColor(Design::Tone(Design::Surface::raised)); target->FillRectangle(D2D1::RectF(Layout::pad, y, width - Layout::pad, y + 1), brush); }
        // The row leaving: in its place, cut to the height it still takes, fading (no background: the active one moved on).
        if (leavingAt_ >= 0) {
            const float top = leavingAt_ < static_cast<int>(data_.rows.size()) ? Top(leavingAt_) : Layout::pad + Layout::row * leavingAt_ + (Parted() >= 0 ? Layout::split : 0), gone = Gone(now), alpha = LeavingAlpha(now);
            ID2D1Layer* layer = nullptr;
            if (gone > 0 && alpha > 0 && SUCCEEDED(target->CreateLayer(nullptr, &layer))) {
                target->PushLayer(D2D1::LayerParameters(D2D1::RectF(0, top, width, top + gone), nullptr, D2D1_ANTIALIAS_MODE_ALIASED, D2D1::IdentityMatrix(), alpha), layer);
                drawRow(-1, leaving_, top, false, false);
                target->PopLayer(); layer->Release();
            }
        }
        // Hairline (design border 2 % white over the canvas), on the region's rounded outline.
        const auto size = target->GetSize(); const float px = size.width / std::max(1.f, static_cast<float>(target->GetPixelSize().width));
        brush->SetColor(Design::Tone(1, Layout::border));
        if (!NativeUI::EdgeByWindows()) target->DrawRoundedRectangle(NativeUI::Rounded(D2D1::RectF(px / 2, px / 2, size.width - px / 2, size.height - px / 2), NativeUI::PopupRadius(Layout::radius), NativeUI::PopupRadius(Layout::radius)), brush, px);
    }
    // Native fixture: paint `data` into an offscreen chrome of the given width.
    void SetIconSource(std::function<std::shared_ptr<const FaviconImage>(const std::wstring&)> icon) { hooks_.icon = std::move(icon); }
    void Preview(Chrome& c, AddressBar::Suggestions data, int active, int hover, std::wstring engine, float width) {
        data_ = std::move(data); active_ = active; hover_ = hover; engine_ = std::move(engine); PaintRows(c, width);
    }

private:
    void Paint() {
        if (!chrome_.RenderTarget()) chrome_.Resize();
        auto* target = chrome_.RenderTarget(); if (!target) return;
        target->BeginDraw(); PaintRows(chrome_, Width());
        if (target->EndDraw() == D2DERR_RECREATE_TARGET) chrome_.RecreateTarget();
    }
    void RefreshTip() {
        if (!tip_) return;
        tip_.Clear();
        if (!Removable(hover_)) return;
        const auto b = RemoveBox(hover_);
        const auto& row = data_.rows[hover_];   // QA Adresse 3: a site row says what goes: « Retirer les 12 pages de gitlab.com (Maj+Suppr) »
        tip_.Add(1, {Px(b.left), Px(b.top), Px(b.right), Px(b.bottom)}, row.host && row.pages > 0 ? TRP(suggest_remove_site_tip, row.pages, row.text) : std::wstring(TR(suggest_remove_tip)));
    }
    void Step() {
        const auto now = Clock();
        if (leavingAt_ >= 0 && Since(now) >= static_cast<float>(Downloads::DrawerMotion::scroll.count())) { leavingAt_ = -1; if (hwnd_) KillTimer(hwnd_, DepartTimer); }
        if (!hwnd_ || !visible_) return;
        SetWindowPos(hwnd_, nullptr, left_, Y(Px(Tall() + Gone(now))), right_ - left_, Px(Tall() + Gone(now)), SWP_NOACTIVATE | SWP_NOZORDER);
        InvalidateRect(hwnd_, nullptr, FALSE); UpdateWindow(hwnd_);
    }
    void Pointer(float x, float y) {
        const int row = HitRow(y);
        const bool onRemove = Removable(row) && Inside(RemoveBox(row), x, y);
        if (row == hover_ && onRemove == hoverRemove_) return;
        const bool rowChanged = row != hover_;
        hover_ = row; hoverRemove_ = onRemove;
        if (rowChanged) RefreshTip();
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
    static LRESULT CALLBACK Proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
        auto* self = reinterpret_cast<Suggestions*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (msg == WM_NCCREATE) { self = static_cast<Suggestions*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams); SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self)); self->hwnd_ = h; }
        return self ? self->Handle(h, msg, w, l) : DefWindowProcW(h, msg, w, l);
    }
    LRESULT Handle(HWND h, UINT msg, WPARAM w, LPARAM l) {
        const float scale = 96.f / dpi_;
        const float x = GET_X_LPARAM(l) * scale, y = GET_Y_LPARAM(l) * scale;
        switch (msg) {
        case WM_MOUSEACTIVATE: return MA_NOACTIVATE; // the EDIT keeps focus
        case WM_ERASEBKGND: return 1;
        case WM_TIMER: if (w == DepartTimer) Step(); return 0;
        case WM_PAINT: { PAINTSTRUCT ps; BeginPaint(h, &ps); Paint(); EndPaint(h, &ps); return 0; }
        case WM_SIZE: chrome_.Resize(); InvalidateRect(h, nullptr, FALSE); return 0;
        // Shown on a monitor at another DPI: the move sizes the window first (WM_SIZE still reads the old DPI), then
        // the DPI changes. Redraw at the new one, keeping the size Show computed for it.
        case WM_DPICHANGED: chrome_.Resize(); InvalidateRect(h, nullptr, FALSE); return 0;
        case WM_MOUSEMOVE:
            if (!tracking_) { TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, h, 0}; TrackMouseEvent(&t); tracking_ = true; }
            Pointer(x, y); return 0;
        case WM_MOUSELEAVE: tracking_ = false; if (GetCapture() != h) { hover_ = -1; hoverRemove_ = false; RefreshTip(); InvalidateRect(h, nullptr, FALSE); } return 0;
        case WM_LBUTTONDOWN: {
            // Feedback on press, commit on release over the same target.
            Pointer(x, y); pressed_ = hover_; pressRemove_ = hoverRemove_;
            if (pressed_ >= 0) SetCapture(h);
            InvalidateRect(h, nullptr, FALSE); return 0;
        }
        case WM_LBUTTONUP: {
            const int was = pressed_; const bool wasRemove = pressRemove_;
            pressed_ = -1; pressRemove_ = false; if (GetCapture() == h) ReleaseCapture();
            Pointer(x, y);
            if (was >= 0 && was == hover_ && wasRemove == hoverRemove_) {
                if (wasRemove) { if (hooks_.remove) hooks_.remove(was); }
                else if (hooks_.open) hooks_.open(was);
            }
            if (visible_) InvalidateRect(h, nullptr, FALSE);
            return 0;
        }
        case WM_CAPTURECHANGED: pressed_ = -1; pressRemove_ = false; if (visible_) InvalidateRect(h, nullptr, FALSE); return 0;
        }
        return DefWindowProcW(h, msg, w, l);
    }
};
} // namespace NativeChrome::AddressUI
