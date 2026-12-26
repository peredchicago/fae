#pragma once
// The sheet: the ONE panel that opens from the toolbar under the bookmarks, over the page, for sounds,
// downloads, history and bookmarks. The page is never resized: it is dimmed under a sheet that does not need the whole
// height, and covered by one that does. A surface is a `Page`: it draws itself and names what can be clicked in a single
// function (Body), through a `Frame`; the window owns everything else, once: place, head, search field, scrolling,
// pointer, keyboard, tips, UI Automation, fades. `Door` is how the host opens one page.
//   sounds src/audio-sheet.h · downloads src/download-sheet.h · history src/history-sheet.h · bookmarks src/bookmark-sheet.h ·
//   extensions src/extension-sheet.h (a small panel)
#include <windowsx.h>
#include <commctrl.h>
#include <algorithm>
#include <functional>
#include <string>
#include <vector>
#include "chrome.h"
#include "fae-kit.h"
#include "native-ui.h"
#include "accessibility.h"
#include "tooltip.h"
#include "attached.h"

namespace NativeChrome { namespace Sheet {
inline constexpr float padX = 12, padTop = 14, padBottom = 16, headHeight = 34, headGap = 14, searchWidth = 220, buttonGap = 8, closeWidth = 32;
inline constexpr float keepPage = 200;   // under this much page left, the sheet takes the whole height
inline float &corner = Design::Radius::page, &sharp = corner; inline constexpr float dim = .70f, slide = 6;
inline constexpr int enterMs = 180, exitMs = 120;
constexpr int CloseId = 1, SearchId = 2, ClearId = 3, HeadBase = 10, FirstId = 100;

using Image = std::shared_ptr<const FaviconImage>;
struct Spot {
    int id = 0; D2D1_RECT_F box{}; std::wstring name, help, tip, key, value, automation; Accessibility::Role role = Accessibility::Role::Button;
    bool focusable = true, head = false, selected = false, enabled = true; int toggle = 0, expand = 0;
    bool slider = false; double at = 0, most = 100; float knob = 0;   // `box` is the lane; knob: 0..1 along it
    LPCWSTR cursor = nullptr;
};
struct HeadButton { int id; std::wstring text; const wchar_t* icon; bool enabled = true; };

// One pass over a page's content: measures and names the spots, and draws when `paint`. DIP; y runs down from `top`
// (already scrolled); the page leaves `bottom` where its content ends.
class Frame {
public:
    Chrome& c; bool paint; float left, right, top, bottom, viewTop, viewBottom; Motion::Time now; bool reduced;
    std::vector<Spot>& spots; const Motion::State* motion; int focus; bool head = false;
    Frame(Chrome& chrome, std::vector<Spot>& s, const Motion::State* m, int focused, bool painting) : c(chrome), paint(painting), left(0), right(0), top(0), bottom(0), viewTop(0), viewBottom(0), now(Motion::Now()), reduced(m && m->ReducedMotion()), spots(s), motion(m), focus(focused) {}
    float Width() const { return right - left; }
    bool Seen(D2D1_RECT_F b) const { return paint && b.bottom > (head ? 0 : viewTop) && b.top < viewBottom; }
    Kit::State State(int id, bool enabled = true) const { Kit::State s; if (motion && enabled) { const auto v = motion->Visual(id, now); s.hover = v.hover; s.press = v.press; } s.focus = id && focus == id; s.disabled = !enabled; return s; }
    Spot& Hot(int id, D2D1_RECT_F box, std::wstring name, Accessibility::Role role = Accessibility::Role::Button) { Spot s; s.id = id; s.box = box; s.name = std::move(name); s.role = role; s.head = head; spots.push_back(std::move(s)); return spots.back(); }
    void Round(D2D1_RECT_F b, float radius, float level) { if (Seen(b)) c.Round(b, radius, level); }
    void Fill(D2D1_RECT_F b, float radius, D2D1_COLOR_F color) { if (Seen(b)) c.FillBox(b, radius, color); }
    void Rect(D2D1_RECT_F b, D2D1_COLOR_F color) { if (Seen(b)) { c.SolidBrush()->SetColor(color); c.RenderTarget()->FillRectangle(b, c.SolidBrush()); } }
    void Icon(const wchar_t* name, D2D1_RECT_F b, float size = Design::Size::glyphSmall, float opacity = 1) { if (Seen(b)) c.Icon(name, b, size, opacity); }
    void Tinted(const wchar_t* name, D2D1_RECT_F b, float size, D2D1_COLOR_F ink) { if (Seen(b)) c.TintedIcon(name, b, size, ink); }
    // One line, centred on the box's height; cut with an ellipsis at its width.
    void Text(const std::wstring& t, D2D1_RECT_F b, float size = 14, float ink = 1, bool medium = false) { if (!t.empty() && b.right > b.left && Seen(b)) c.Text(t, b, size, ink, true, medium); }
    void TextRight(const std::wstring& t, D2D1_RECT_F b, float size = 14, float ink = 1) { if (paint && !t.empty()) { const float w = std::ceil(c.TextWidth(t, size, false, true)) + 1; Text(t, {std::max(b.left, b.right - w), b.top, b.right, b.bottom}, size, ink); } }
    void TextInk(const std::wstring& t, D2D1_RECT_F b, float size, D2D1_COLOR_F ink, bool medium = false) { if (t.empty() || !Seen(b)) return; const auto old = c.ink; c.ink = ink; c.Text(t, b, size, 1, true, medium); c.ink = old; }
    float Measure(const std::wstring& t, float size = 14, bool medium = false) { return std::ceil(c.TextWidth(t, size, medium, true)); }
    void Site(const Image& image, D2D1_RECT_F b, float side = 16, const wchar_t* fallback = L"globe") { if (Seen(b) && !c.DrawSiteImage(image, b, 1, side)) c.Icon(fallback, b, side); }
    void Ring(int id, D2D1_RECT_F b, float radius) { if (focus == id && Seen(b)) c.FocusRing({b.left - 2, b.top - 2, b.right + 2, b.bottom + 2}, radius + 2); }
    Spot& Button(int id, D2D1_RECT_F b, const std::wstring& text, bool main = false, bool enabled = true) { if (Seen(b)) Kit::Button(c, b, text, State(id, enabled), main); auto& s = Hot(id, b, text); s.enabled = enabled; return s; }
    Spot& IconButton(int id, D2D1_RECT_F b, const wchar_t* icon, const std::wstring& name, float size = Design::Size::glyphSmall) {
        if (Seen(b)) { const auto s = State(id); Kit::RowPlate(c, b, {std::max(s.hover, s.press), 0, false, false}); if (s.focus) c.FocusRing(b, Design::Radius::control); c.Icon(icon, b, size * Motion::PressScale(s.press, reduced)); }
        auto& spot = Hot(id, b, name); spot.tip = name; return spot;
    }
    // Lines of at most the box's width, `line` apart, at most `most` of them (the last one cut); gives where they end.
    float Lines(const std::wstring& t, D2D1_RECT_F b, float size, float line, float ink, int most = 4, bool centred = false) {
        std::vector<std::wstring> out(1); size_t at = 0; const float w = b.right - b.left;
        while (at < t.size()) {
            size_t end = t.find(L' ', at); if (end == std::wstring::npos) end = t.size(); const auto word = t.substr(at, end - at), with = out.back().empty() ? word : out.back() + L" " + word;
            if (!out.back().empty() && Measure(with, size) > w) { if (static_cast<int>(out.size()) == most) { out.back() += L" " + t.substr(at); break; } out.push_back(word); } else out.back() = with; at = end + 1;
        }
        float y = b.top; for (auto& l : out) { const float x = centred ? std::max(b.left, std::round((b.left + b.right - Measure(l, size)) / 2)) : b.left; Text(l, {x, y, b.right, y + line}, size, ink); y += line; } return y;
    }
    // An image whole in the middle of its box, never enlarged past `most` of it.
    bool Contained(const Image& image, D2D1_RECT_F b, float most = 1, float radius = 0) {
        if (!image || !image->width || !image->height) return false; const float w = b.right - b.left, h = b.bottom - b.top, k = std::min(w * most / image->width, h * most / image->height), iw = std::round(image->width * k), ih = std::round(image->height * k), x = std::round((b.left + b.right - iw) / 2), y = std::round((b.top + b.bottom - ih) / 2);
        const D2D1_RECT_F at{x, y, x + iw, y + ih}; if (!Seen(at)) return true; return radius > 0 ? c.ImageCover(image, at, radius) : c.DrawSiteImage(image, at, 1, std::max(iw, ih));
    }
    // An image in its box: whole when the box has its proportions, else its top fills the width. False without one.
    bool Picture(const Image& image, D2D1_RECT_F b, float radius = Design::Radius::field, bool fromTop = true) { return image && (!Seen(b) || c.ImageCover(image, b, radius, fromTop)); }
};

inline constexpr UINT RefreshMessage = WM_APP + 4;   // a worker has something for the page: measured and drawn again
class Window;
class Page {
public:
    Window* sheet = nullptr;
    std::wstring query; float scroll = 0; ULONGLONG hiddenAt = 0;
    virtual ~Page() = default;
    virtual std::wstring Title() = 0;
    virtual const wchar_t* Automation() = 0;                      // prefix of the automation ids: « Sounds » gives SoundsClose, SoundsSearch…
    virtual std::wstring Placeholder() { return L""; }            // empty: no search field
    virtual std::vector<HeadButton> Buttons() { return {}; }
    virtual float HeadExtra(Frame&, float right) { return right; }  // draws at the left of the buttons, gives the new right edge
    virtual void Body(Frame&) = 0;
    virtual bool Whole() const { return false; }                  // always the whole height
    virtual float Width() const { return 0; }                     // > 0: a small panel attached at the right (src/attached.h), a title and no more in its head
    virtual void Opening(bool /*keyboard*/) {}
    virtual void Closed(bool /*keyboard*/) {}
    virtual void Searched() {}                                    // `query` changed
    virtual void Activate(int /*id*/, bool /*keyboard*/, bool /*newTab*/) {}
    virtual void Middle(int /*id*/) {}
    virtual void Context(int /*id*/, POINT /*screen*/, bool /*keyboard*/) {}
    virtual bool Key(int /*id*/, WPARAM) { return false; }
    virtual void Slide(int /*id*/, float /*value 0..1*/, bool /*done*/) {}
    virtual void SetValue(int /*id*/, int /*value 0..most*/) {}   // a slider set by an assistive tool
    virtual bool Wheel(int /*id*/, float /*notches*/) { return false; }
    virtual bool Pull(int /*id*/, POINT /*screen*/) { return false; }  // the press became a drag: true when the page takes it
    virtual void Shown(float /*scroll*/, float /*most*/) {}       // after a scroll: the page may want more rows
    virtual int First() { return 0; }                             // what takes the focus of a keyboard opening without search
    virtual std::wstring Said() { return Title(); }               // said when it opens
};

struct Host {
    std::function<RECT()> area;                       // screen px: under the bookmarks, to the page's sides and foot
    std::function<void(Motion::Time)> schedule;       // display-paced frames
    std::function<void(Page&, bool keyboard)> closed;
    std::function<void(const std::wstring&)> announce;
};

class Window {
    HWND hwnd_ = nullptr, owner_ = nullptr, veil_ = nullptr, corner_ = nullptr, edit_ = nullptr; HINSTANCE instance_ = nullptr;
    Chrome chrome_; Motion::State motion_; Accessibility::Bridge uia_; Tooltip::Tip tip_; Host host_;
    Page* page_ = nullptr; std::vector<Spot> spots_;
    Motion::Tween shown_; Downloads::Lane scroll_; bool visible_ = false, closing_ = false, keyboard_ = false, clicked_ = false, silent_ = false, whole_ = true, painted_ = false, narrow_ = false;
    int hover_ = 0, pressed_ = 0, focus_ = 0, sliding_ = 0; float grab_ = 0; POINT pressAt_{}; RECT area_{}; float headBottom_ = 0, contentHeight_ = 0; D2D1_RECT_F field_{};
    HFONT font_ = nullptr; HBRUSH fieldBrush_ = nullptr; COLORREF fieldColor_ = 0; NativeUI::AccentCaret caret_;
    static constexpr long long GroupKey = 50;
    static constexpr UINT InvokeMessage = WM_APP + 1, RangeMessage = WM_APP + 2, LeaveMessage = WM_APP + 3;

    int Px(float dip) const { return PopupKit::Px(owner_, dip); }
    float Dip(int px) const { return px * 96.f / PopupKit::Dpi(owner_); }
    float ViewHeight() const { RECT r{}; if (hwnd_) GetClientRect(hwnd_, &r); return Dip(r.bottom); }
    float Bottom() const { return ViewHeight(); }
    float MaxScroll() const { return std::max(0.f, headBottom_ + contentHeight_ + (narrow_ ? padTop : padBottom) - ViewHeight()); }
    float Wide() const { return narrow_ && page_ ? page_->Width() : Dip(area_.right - area_.left); }
    float Bigger() const { return narrow_ ? 0.f : Dip(area_.right - area_.left) >= Design::Size::large ? 6.f : 0.f; }

    // The head: title at the left, then from the right: close, the page's buttons, the search field.
    void Head(Frame& f) {
        f.head = true; const float top = padTop + Bigger(), bottom = top + headHeight; const std::wstring id = page_->Automation();
        const auto title = page_->Title(); if (f.paint) Kit::Title(f.c, title, padX, top + (headHeight - Kit::panelTitle) / 2, f.right);
        if (narrow_) { f.head = false; headBottom_ = bottom + 10; field_ = {}; return; }
        const float titleEnd = padX + std::max(60.f, f.c.TextWidth(title, 24) + 16);
        float x = f.right;
        const D2D1_RECT_F close{x - closeWidth + 8, top + 1, x + 8, top + 33};   // its cross ends on the margin
        f.IconButton(CloseId, close, L"croix", TR(common_close)).automation = id + L"Close"; x = close.left - buttonGap;
        const auto buttons = page_->Buttons(); const bool search = !page_->Placeholder().empty();
        float wide = 0; for (auto& b : buttons) wide += Kit::ButtonWidth(f.c, b.text) + buttonGap;
        const bool small = x - wide - (search ? 140.f : 0.f) < titleEnd;   // a narrow window: icons, their names in the tip
        for (auto b = buttons.rbegin(); b != buttons.rend(); ++b) {
            const float w = small ? 34.f : Kit::ButtonWidth(f.c, b->text); const D2D1_RECT_F box{x - w, top, x, bottom}; x = box.left - buttonGap;
            auto& s = small ? f.IconButton(b->id, box, b->icon, b->text) : f.Button(b->id, box, b->text, false, b->enabled); s.enabled = b->enabled; s.automation = id + L"Action" + std::to_wstring(b->id);
        }
        x = page_->HeadExtra(f, x);
        field_ = {};
        if (search) {
            const float w = std::clamp(x - titleEnd, 60.f, searchWidth); field_ = {x - w, top, x, bottom};
            const auto s = f.State(SearchId); const bool edited = GetFocus() == edit_ && (keyboard_ || clicked_ || !page_->query.empty());
            if (f.paint) { Kit::Field(f.c, field_, edited); f.Icon(L"loupe", {field_.left + 10, top, field_.left + 28, bottom}, 18, Design::Text::label + (1 - Design::Text::label) * s.hover); }
            auto& spot = f.Hot(SearchId, field_, page_->Placeholder(), Accessibility::Role::Edit); spot.cursor = IDC_IBEAM; spot.automation = id + L"Search"; spot.value = page_->query;
            if (!page_->query.empty()) f.IconButton(ClearId, {field_.right - 30, top + 5, field_.right - 6, bottom - 5}, L"croix", TR(history_clear_search), 12).automation = id + L"Clear";
        }
        f.head = false; headBottom_ = bottom + headGap;
    }
    void Build(bool paint) {
        spots_.clear(); Frame f(chrome_, spots_, &motion_, keyboard_ && (GetFocus() == hwnd_ || GetFocus() == edit_) ? focus_ : 0, paint);
        f.right = Wide() - padX; f.left = padX; f.viewBottom = paint ? ViewHeight() : 1e6f; f.viewTop = 0;
        if (paint) {   // the body first, clipped under the head; the head's spots answer before the body's
            auto* t = chrome_.RenderTarget();
            std::vector<Spot> headSpots; { Frame h(chrome_, headSpots, &motion_, f.focus, false); h.right = f.right; h.left = f.left; Head(h); }
            f.viewTop = headBottom_ - 4; f.top = headBottom_ - scroll_.Value(f.now); f.bottom = f.top;
            t->PushAxisAlignedClip({0, f.viewTop, f.right + padX, f.viewBottom}, D2D1_ANTIALIAS_MODE_ALIASED); page_->Body(f); t->PopAxisAlignedClip();
            contentHeight_ = f.bottom - f.top; Head(f);
        } else { Head(f); std::vector<Spot> head; head.swap(spots_); f.viewTop = headBottom_ - 4; f.top = headBottom_ - scroll_.Value(f.now); f.bottom = f.top; page_->Body(f); contentHeight_ = f.bottom - f.top; spots_.insert(spots_.end(), std::make_move_iterator(head.begin()), std::make_move_iterator(head.end())); }
    }
    Spot* Of(int id) { for (auto& s : spots_) if (s.id == id) return &s; return nullptr; }
    Spot* At(float x, float y) {
        for (auto s = spots_.rbegin(); s != spots_.rend(); ++s) { if (!s->head && y < headBottom_ - 4) continue; const float slack = s->slider ? 6.f : 0.f; if (PopupKit::Contains({s->box.left - slack / 2, s->box.top - slack, s->box.right + slack / 2, s->box.bottom + slack}, x, y)) return &*s; }
        return nullptr;
    }
    // Head first, then the body in the order it named its spots.
    std::vector<int> Order() const {
        std::vector<int> o; const auto add = [&](bool head) { for (auto& s : spots_) if (s.head == head && s.focusable && s.enabled && s.id && s.id != CloseId) o.push_back(s.id); };
        add(true); std::reverse(o.begin(), o.end());   // drawn from the right
        const auto clear = std::find(o.begin(), o.end(), ClearId), field = std::find(o.begin(), o.end(), SearchId); if (clear != o.end() && field != o.end() && clear < field) std::iter_swap(clear, field);
        add(false); o.push_back(CloseId); return o;
    }

    // ---- Place ------------------------------------------------------------------------------------------------------
    void Place() {
        if (!page_ || !visible_) return; area_ = host_.area(); const int w = std::max<int>(1, area_.right - area_.left), room = std::max<int>(1, area_.bottom - area_.top);
        const int need = Px(headBottom_ + contentHeight_ + (narrow_ ? padTop : padBottom));
        if (narrow_) { const int n = Px(Wide()), tall = std::min(need, room); RECT at{}; GetWindowRect(hwnd_, &at); whole_ = false; if (at.left != area_.right - n || at.top != area_.top || at.right - at.left != n || at.bottom - at.top != tall) { SetWindowPos(hwnd_, nullptr, area_.right - n, area_.top, n, tall, SWP_NOZORDER | SWP_NOACTIVATE); chrome_.Resize(); } scroll_.Snap(std::clamp(scroll_.Target(), 0.f, MaxScroll())); ShowWindow(veil_, SW_HIDE); ShowWindow(corner_, SW_HIDE); PlaceEdit(); return; }
        whole_ = page_->Whole() || room - need < Px(keepPage); const int h = whole_ ? room : need;
        RECT at{}; GetWindowRect(hwnd_, &at); const bool moved = at.left != area_.left || at.top != area_.top || at.right - at.left != w || at.bottom - at.top != h;
        if (moved) { SetWindowPos(hwnd_, nullptr, area_.left, area_.top, w, h, SWP_NOZORDER | SWP_NOACTIVATE); chrome_.Resize(); }
        const int cut = Px(corner); HRGN region = nullptr;
        if (!whole_) { region = CreateRectRgn(0, 0, w, h); for (const int x : {0, w - cut}) { HRGN out = CreateRectRgn(x, h - cut, x + cut, h); CombineRgn(region, region, out, RGN_DIFF); DeleteObject(out); } }
        SetWindowRgn(hwnd_, region, FALSE);
        scroll_.Snap(std::clamp(scroll_.Target(), 0.f, MaxScroll())); PlaceVeil(w, h, room); PlaceEdit();
    }
    void PlaceVeil(int w, int h, int room) {
        if (whole_) { if (veil_) ShowWindow(veil_, SW_HIDE); if (corner_) ShowWindow(corner_, SW_HIDE); return; }
        const int cut = Px(corner), y = area_.top + h - cut, tall = room - h + cut;   // it starts behind the sheet's round corners
        HRGN region = CreateRoundRectRgn(-1, -cut * 4, w + 2, tall + 2, 2 * cut, 2 * cut)   /* the edge's own antialiased pixels too: a light page left them bright */;
        SetWindowPos(veil_, hwnd_, area_.left, y, w, tall, SWP_NOACTIVATE); SetWindowRgn(veil_, region, FALSE);
        SetWindowPos(corner_, hwnd_, area_.left, y, w, cut, SWP_NOACTIVATE);
    }
    // The two lower quarters of the sheet its region leaves out, antialiased over whatever is under it.
    void Corner(float alpha) {
        const int n = Px(corner), wide = std::max<int>(2 * n, area_.right - area_.left); BITMAPINFO bi{}; bi.bmiHeader = {sizeof(BITMAPINFOHEADER), wide, -n, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen); void* bits = nullptr; HBITMAP bitmap = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (bitmap && bits) {
            const auto tone = Design::ToneRgb(Design::Surface::panel); auto* p = static_cast<DWORD*>(bits); constexpr int k = 4;
            for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) {
                int in = 0; for (int j = 0; j < k; ++j) for (int i = 0; i < k; ++i) { const float dx = x + (i + .5f) / k, dy = y + (j + .5f) / k; if (dx * dx + dy * dy <= static_cast<float>(n) * n) ++in; }
                const float a = in / static_cast<float>(k * k); auto b = [a](float v) { return static_cast<DWORD>(std::lround(v * a * 255)); }; p[y * wide + wide - n + x] = p[y * wide + n - 1 - x] = (b(1) << 24) | (b(tone.r) << 16) | (b(tone.g) << 8) | b(tone.b);
            }
            HGDIOBJ old = SelectObject(dc, bitmap); POINT from{}; SIZE size{wide, n}; BLENDFUNCTION blend{AC_SRC_OVER, 0, static_cast<BYTE>(std::lround(alpha * 255)), AC_SRC_ALPHA}; UpdateLayeredWindow(corner_, nullptr, nullptr, &size, dc, &from, 0, &blend, ULW_ALPHA); SelectObject(dc, old);
        }
        if (bitmap) DeleteObject(bitmap); DeleteDC(dc); ReleaseDC(nullptr, screen);
    }
    void Fade(Motion::Time now) {
        const float a = shown_.Value(now); PopupKit::SetAlpha(hwnd_, a); if (whole_ || narrow_) return;
        PopupKit::SetAlpha(veil_, a * dim); Corner(a);
    }
    void PlaceEdit() {
        if (!edit_) return; const bool on = page_ && field_.right > field_.left; if (!on) { ShowWindow(edit_, SW_HIDE); return; }
        const float y = (field_.top + field_.bottom) / 2 - 9; SetWindowPos(edit_, nullptr, Px(field_.left + 36), Px(y), std::max(1, Px(field_.right - (page_->query.empty() ? 10 : 34)) - Px(field_.left + 36)), Px(18), SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
    COLORREF FieldColor() const { return Design::NativeGray(Design::Surface::field); }
    void RefreshField() {
        const COLORREF color = FieldColor(); if (!fieldBrush_ || color != fieldColor_) { if (fieldBrush_) DeleteObject(fieldBrush_); fieldBrush_ = CreateSolidBrush(color); fieldColor_ = color; }
        if (font_) DeleteObject(font_); font_ = CreateFontW(-Px(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Geist"); SendMessageW(edit_, WM_SETFONT, reinterpret_cast<WPARAM>(font_), FALSE);
    }
    void RefreshCaret() { const auto l = Design::Lavender(); caret_.Apply(edit_, FieldColor(), RGB(std::lround(l.r * 255), std::lround(l.g * 255), std::lround(l.b * 255)), std::max(1, Px(1)), Px(16)); }

    void Paint() {
        if (!page_ || !visible_) return; if (!chrome_.RenderTarget()) chrome_.Resize(); auto* t = chrome_.RenderTarget(); if (!t || !chrome_.SolidBrush()) return;
        const auto now = Motion::Now(); chrome_.keyboardModality = keyboard_; const float w = Wide(), h = ViewHeight();
        t->BeginDraw(); t->SetTransform(D2D1::Matrix3x2F::Identity());
        if (whole_) { t->Clear(Design::Tone(Design::Surface::canvas)); chrome_.SolidBrush()->SetColor(Design::Tone(Design::Surface::panel)); chrome_.FillRadii({0, 0, w, h}, 0, 0, corner, sharp); }
        else t->Clear(Design::Tone(Design::Surface::panel));
        const float rise = shown_.Moving(now) && !closing_ ? -slide * (1 - shown_.Value(now)) : 0; if (rise) t->SetTransform(D2D1::Matrix3x2F::Translation(0, rise));
        Build(true); t->SetTransform(D2D1::Matrix3x2F::Identity());
        if (!narrow_) { chrome_.SolidBrush()->SetColor(Design::Tone(Design::Surface::line)); t->FillRectangle({padX, 0, w - padX, 1}, chrome_.SolidBrush()); }
        if (const float most = MaxScroll(); most > 1) {   // where the list stands: a thin mark, only when there is more
            const float view = h - headBottom_ - sharp, tall = std::max(28.f, view * view / (view + most)), y = headBottom_ + (view - tall) * std::clamp(scroll_.Value(now) / most, 0.f, 1.f);
            chrome_.SolidBrush()->SetColor(Design::Tone(Design::Surface::pressed)); chrome_.FillRadii({w - 7, y, w - 4, y + tall}, 1.5f, 1.5f, 1.5f, 1.5f);
        }
        if (t->EndDraw() == D2DERR_RECREATE_TARGET) chrome_.RecreateTarget();
    }
    void PaintNow() { Paint(); ValidateRect(hwnd_, nullptr); NativeUI::EditBuffer::Flush(edit_); }

    // ---- Input ------------------------------------------------------------------------------------------------------
    void Schedule() { if (host_.schedule) host_.schedule(Motion::Now()); }
    void Interact() { motion_.SetInteraction(hover_, pressed_ == hover_ || sliding_ ? pressed_ : 0, Motion::Now()); Invalidate(); Schedule(); }
    RECT Screen(D2D1_RECT_F b) const { RECT r{Px(b.left), Px(b.top), Px(b.right), Px(b.bottom)}; MapWindowPoints(hwnd_, nullptr, reinterpret_cast<POINT*>(&r), 2); return r; }
    void Tip(bool now) {
        auto* s = Of(now ? focus_ : hover_); if (!s || s->tip.empty() || pressed_) { tip_.Hide(); return; }
        const RECT target = Screen(s->box), bounds = TooltipPlacement::VisibleRect(owner_); const Tooltip::Content c{s->tip, s->key, s->help}; if (now) tip_.Show(c, target, &bounds); else tip_.Hover(c, target, &bounds);
    }
    void FocusOn(int id, bool keyboard) {
        focus_ = id; if (keyboard) keyboard_ = true; HWND to = id == SearchId && edit_ && IsWindowVisible(edit_) ? edit_ : hwnd_; if (GetFocus() != to) SetFocus(to);
        Keep(id); Invalidate(); if (keyboard) Tip(true); if (uia_.Listening() && id) uia_.Raise(id, UIA_AutomationFocusChangedEventId);
    }
    void Keep(int id) {   // a focused spot stays in view
        const auto* s = Of(id); if (!s || s->head) return; const float now = scroll_.Value(Motion::Now()), top = s->box.top + now - headBottom_, foot = s->box.bottom + now + padBottom - ViewHeight();
        if (top < scroll_.Target()) ScrollTo(top); else if (foot > scroll_.Target()) ScrollTo(foot);
    }
    void ScrollTo(float to) { const auto now = Motion::Now(); scroll_.Set(std::clamp(to, 0.f, MaxScroll()), now, Motion::Milliseconds(0), Motion::Milliseconds(motion_.ReducedMotion() ? 0 : 140)); page_->scroll = scroll_.Target(); page_->Shown(scroll_.Target(), MaxScroll()); Invalidate(); Schedule(); }
    void Cycle(int step) {
        const auto o = Order(); if (o.empty()) return; const auto it = std::find(o.begin(), o.end(), GetFocus() == edit_ ? SearchId : focus_); const int n = static_cast<int>(o.size());
        int i = it == o.end() ? (step > 0 ? 0 : n - 1) : static_cast<int>(it - o.begin()) + step; FocusOn(o[(i % n + n) % n], true);
    }
    // Up / down: the nearest spot in that direction, on the drawing itself (rows, cards and lanes alike).
    bool Toward(WPARAM key) {
        const auto* from = Of(focus_); if (!from || from->head) return false; const float cx = (from->box.left + from->box.right) / 2, cy = (from->box.top + from->box.bottom) / 2; int best = 0; float least = 1e9f;
        for (auto& s : spots_) {
            if (s.head || !s.focusable || !s.enabled || s.id == focus_) continue; const float x = (s.box.left + s.box.right) / 2 - cx, y = (s.box.top + s.box.bottom) / 2 - cy;
            const float along = key == VK_DOWN ? y : key == VK_UP ? -y : key == VK_RIGHT ? x : -x, across = std::abs(key == VK_DOWN || key == VK_UP ? x : y); if (along < 4) continue;
            const float cost = along + across * 3; if (cost < least) { least = cost; best = s.id; }
        }
        if (best) FocusOn(best, true); return best != 0;
    }
    void Activate(int id, bool keyboard, bool newTab) {
        auto* s = Of(id); if (!s || !s->enabled) return; tip_.HideNow();
        if (id == CloseId) { Hide(keyboard, true); return; }
        if (id == ClearId) { SetQuery(L""); FocusOn(SearchId, keyboard); return; }
        if (id == SearchId) { clicked_ = true; FocusOn(SearchId, keyboard); return; }
        page_->Activate(id, keyboard, newTab);
    }
    bool Key(WPARAM key) {
        const bool shift = GetKeyState(VK_SHIFT) < 0, ctrl = GetKeyState(VK_CONTROL) < 0; const bool typing = GetFocus() == edit_;
        if (key == VK_ESCAPE) { if (tip_.Visible() && !typing) { tip_.HideNow(); } if (!page_->query.empty()) { SetQuery(L""); FocusOn(SearchId, true); } else Hide(true, true); return true; }
        if (key == VK_TAB) { Cycle(shift ? -1 : 1); return true; }
        if (typing) {
            if (key == VK_DOWN) { keyboard_ = true; for (int id : Order()) { auto* s = Of(id); if (s && !s->head) { FocusOn(id, true); return true; } } return true; }
            if (key == VK_RETURN) { for (int id : Order()) { auto* s = Of(id); if (s && !s->head) { Activate(id, true, ctrl || shift); break; } } return true; }
            return false;
        }
        keyboard_ = true; if (page_->Key(focus_, key)) return true;
        if ((key == VK_APPS || (key == VK_F10 && shift)) && focus_) { if (auto* s = Of(focus_)) { const RECT r = Screen(s->box); page_->Context(focus_, {r.left, r.bottom}, true); } return true; }
        if ((key == VK_RETURN || key == VK_SPACE) && focus_) { Activate(focus_, true, ctrl || shift); return true; }
        if (key == VK_PRIOR || key == VK_NEXT) { ScrollTo(scroll_.Target() + (key == VK_NEXT ? 1 : -1) * (ViewHeight() - headBottom_ - 60)); return true; }
        if (key == VK_HOME || key == VK_END) { ScrollTo(key == VK_HOME ? 0 : 1e9f); return true; }
        if (key == VK_DOWN || key == VK_UP || key == VK_LEFT || key == VK_RIGHT) { if (!Toward(key)) Cycle(key == VK_DOWN || key == VK_RIGHT ? 1 : -1); return true; }
        return false;
    }
    void SlideTo(float x, bool done) { if (auto* s = Of(sliding_)) { const D2D1_RECT_F lane = s->box; page_->Slide(sliding_, Kit::SliderValue(lane, x - grab_), done); } }
    void SetQuery(const std::wstring& q) { if (!page_ || page_->query == q) return; silent_ = true; SetWindowTextW(edit_, q.c_str()); silent_ = false; Queried(q); }
    void Queried(const std::wstring& q) { page_->query = q; scroll_.Snap(0); page_->scroll = 0; page_->Searched(); Refresh(); }

    static LRESULT CALLBACK EditProc(HWND h, UINT msg, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR data) {
        auto* self = reinterpret_cast<Window*>(data);
        switch (msg) {
        case WM_GETDLGCODE: return DefSubclassProc(h, msg, w, l) | DLGC_WANTALLKEYS;
        case WM_KEYDOWN: if (self->Key(w)) return 0; break;
        case WM_CHAR: if (w == L'\t' || w == L'\r' || w == 27) return 0; break;
        case WM_SETFOCUS: { const LRESULT r = DefSubclassProc(h, msg, w, l); self->focus_ = SearchId; self->RefreshCaret(); self->Invalidate(); return r; }
        case WM_KILLFOCUS: self->Invalidate(); break;
        case WM_LBUTTONDOWN: self->keyboard_ = false; self->clicked_ = true; self->tip_.Hide(); self->Invalidate(); break;
        case WM_MOUSEWHEEL: return SendMessageW(self->hwnd_, msg, w, l);
        }
        return DefSubclassProc(h, msg, w, l);
    }
    static LRESULT CALLBACK VeilProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
        auto* self = reinterpret_cast<Window*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (msg == WM_NCCREATE) SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
        if (msg == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
        if (msg == WM_ERASEBKGND && self && h == self->corner_) return 1;   // its pixels are UpdateLayeredWindow's
        if (msg == WM_ERASEBKGND) { RECT r; GetClientRect(h, &r); HBRUSH b = CreateSolidBrush(Design::NativeGray(Design::Surface::veil)); FillRect(reinterpret_cast<HDC>(w), &r, b); DeleteObject(b); return 1; }
        if (msg == WM_LBUTTONDOWN && self) { PostMessageW(self->hwnd_, LeaveMessage, 1, 0); return 0; }
        return DefWindowProcW(h, msg, w, l);
    }
    static LRESULT CALLBACK Proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
        auto* self = reinterpret_cast<Window*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (msg == WM_NCCREATE) { self = static_cast<Window*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams); SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self)); self->hwnd_ = h; }
        return self ? self->Handle(h, msg, w, l) : DefWindowProcW(h, msg, w, l);
    }
    bool Ours(HWND h) const { for (int i = 0; h && i < 8; ++i) { if (h == hwnd_) return true; h = GetWindow(h, GW_OWNER); } return false; }
    LRESULT Handle(HWND h, UINT msg, WPARAM w, LPARAM l) {
        const float s = 96.f / PopupKit::Dpi(owner_);
        switch (msg) {
        case WM_GETOBJECT: { LRESULT r; if (uia_.OnGetObject(h, w, l, r)) return r; break; }
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: { PAINTSTRUCT ps; BeginPaint(h, &ps); Paint(); EndPaint(h, &ps); NativeUI::EditBuffer::Flush(edit_); if (relaid) relaid(); return 0; }
        case WM_CTLCOLOREDIT: { if (editColor && reinterpret_cast<HWND>(l) != edit_) if (const LRESULT r = editColor(reinterpret_cast<HDC>(w), reinterpret_cast<HWND>(l))) return r; HDC dc = reinterpret_cast<HDC>(w); NativeUI::EditBuffer::Clip(reinterpret_cast<HWND>(l), dc); SetTextColor(dc, Design::NativeGray(1)); SetBkColor(dc, FieldColor()); SetBkMode(dc, OPAQUE); return reinterpret_cast<LRESULT>(fieldBrush_); }
        case WM_COMMAND: if (reinterpret_cast<HWND>(l) == edit_ && HIWORD(w) == EN_CHANGE && !silent_ && page_) { wchar_t text[260]{}; GetWindowTextW(edit_, text, 260); Queried(text); } return 0;
        case WM_MOUSEACTIVATE: return MA_ACTIVATE;
        // Another window takes over: a passing panel goes. Its own menus, dialogs and a drag (`holding`) keep it.
        case WM_ACTIVATE: if (LOWORD(w) == WA_INACTIVE) { tip_.Hide(); if (visible_ && !closing_ && !holding && !stayForTest && !Ours(reinterpret_cast<HWND>(l))) PostMessageW(h, LeaveMessage, 0, 0); } return 0;
        case LeaveMessage: if (visible_ && !closing_ && !holding && (w || (!stayForTest && !Ours(GetActiveWindow())))) Hide(false, true); return 0;
        case RefreshMessage: Refresh(); return 0;
        case InvokeMessage: Activate(static_cast<int>(w), true, false); return 0;
        case RangeMessage: if (auto* spot = Of(static_cast<int>(w))) page_->SetValue(spot->id, static_cast<int>(l)); return 0;
        case WM_SETFOCUS: Invalidate(); return 0;
        case WM_KILLFOCUS: Invalidate(); return 0;
        case WM_SETCURSOR: if (LOWORD(l) == HTCLIENT) { POINT p; GetCursorPos(&p); ScreenToClient(h, &p); auto* at = At(p.x * s, p.y * s); SetCursor(LoadCursorW(nullptr, at && at->cursor ? at->cursor : IDC_ARROW)); return TRUE; } break;
        case WM_MOUSEMOVE: {
            const float x = GET_X_LPARAM(l) * s, y = GET_Y_LPARAM(l) * s; if (sliding_) { SlideTo(x, false); return 0; }
            TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0}; TrackMouseEvent(&t);
            if (pressed_ && (w & MK_LBUTTON)) { const POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)}; if (std::abs(p.x - pressAt_.x) > GetSystemMetrics(SM_CXDRAG) || std::abs(p.y - pressAt_.y) > GetSystemMetrics(SM_CYDRAG)) { POINT at = p; ClientToScreen(h, &at); const int id = pressed_; if (page_->Pull(id, at)) { pressed_ = 0; Interact(); return 0; } } }
            auto* at = At(x, y); const int id = at && at->enabled ? at->id : 0; if (id != hover_) { hover_ = id; Interact(); Tip(false); } return 0; }
        case WM_MOUSELEAVE: if (!sliding_) { hover_ = 0; Interact(); tip_.Hide(); } return 0;
        case WM_LBUTTONDOWN: {
            keyboard_ = false; tip_.HideNow(); const float x = GET_X_LPARAM(l) * s, y = GET_Y_LPARAM(l) * s; pressAt_ = {GET_X_LPARAM(l), GET_Y_LPARAM(l)}; auto* at = At(x, y); pressed_ = at && at->enabled ? at->id : 0; if (GetFocus() != h) SetFocus(h);
            focus_ = pressed_; if (!at) { Interact(); return 0; } SetCapture(h);
            if (at->slider) { sliding_ = at->id; const float knob = Kit::SliderX(at->box, at->knob); grab_ = std::abs(x - knob) <= Kit::sliderKnob / 2 ? x - knob : 0; SlideTo(x, false); }
            Interact(); return 0; }
        case WM_LBUTTONUP: case WM_CAPTURECHANGED: {
            if (msg == WM_CAPTURECHANGED && reinterpret_cast<HWND>(l) == h) return 0; const int was = pressed_, slider = sliding_; const float x = GET_X_LPARAM(l) * s, y = GET_Y_LPARAM(l) * s;
            if (slider) { if (msg == WM_LBUTTONUP) SlideTo(x, true); sliding_ = 0; } pressed_ = 0; if (msg == WM_LBUTTONUP && GetCapture() == h) ReleaseCapture(); Interact();
            if (msg == WM_LBUTTONUP && was && !slider) if (auto* at = At(x, y); at && at->id == was) Activate(was, false, (w & (MK_CONTROL | MK_SHIFT)) != 0);
            return 0; }
        case WM_MBUTTONUP: if (auto* at = At(GET_X_LPARAM(l) * s, GET_Y_LPARAM(l) * s)) page_->Middle(at->id); return 0;
        case WM_RBUTTONUP: { POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)}; auto* at = At(p.x * s, p.y * s); ClientToScreen(h, &p); keyboard_ = false; tip_.HideNow(); if (at) page_->Context(at->id, p, false); return 0; }
        case WM_MOUSEWHEEL: { POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)}; ScreenToClient(h, &p); const float n = GET_WHEEL_DELTA_WPARAM(w) / 120.f; auto* at = At(p.x * s, p.y * s); if (at && page_->Wheel(at->id, n)) return 0; tip_.Hide(); ScrollTo(scroll_.Target() - n * 72); return 0; }
        case WM_KEYDOWN: if (Key(w)) return 0; break;
        case WM_SYSKEYDOWN: if (page_ && ((w == VK_F10 && GetKeyState(VK_SHIFT) < 0) ? Key(w) : page_->Key(focus_, w))) return 0; break;
        case WM_CHAR: if (w > 32 && page_ && field_.right > field_.left) { FocusOn(SearchId, false); SendMessageW(edit_, EM_SETSEL, static_cast<WPARAM>(-1), -1); SendMessageW(edit_, WM_CHAR, w, l); return 0; } break;   // typing filters, wherever the focus is
        case WM_DPICHANGED: RefreshField(); Reposition(); return 0;
        case WM_NCDESTROY: uia_.Detach(); hwnd_ = edit_ = nullptr; visible_ = false; break;
        }
        return DefWindowProcW(h, msg, w, l);
    }
    std::vector<Accessibility::Node> Nodes() {
        std::vector<Accessibility::Node> out; if (!visible_ || !page_) return out;
        Accessibility::Node g; g.key = GroupKey; g.role = Accessibility::Role::Group; g.name = page_->Title(); g.automationId = std::wstring(page_->Automation()) + L"Panel"; g.focusable = false; GetWindowRect(hwnd_, &g.bounds); out.push_back(g);
        auto add = [&](const Spot& s) {
            Accessibility::Node n; n.key = s.id; n.parent = GroupKey; n.role = s.role; n.name = s.name; n.help = s.help.empty() && s.tip != s.name ? s.tip : s.help; n.accelerator = s.key; n.automationId = s.automation; n.value = s.value; n.bounds = Screen(s.box); n.enabled = s.enabled; n.focusable = s.focusable; n.selected = s.selected; n.toggle = s.toggle; n.expand = s.expand;
            n.offscreen = !s.head && (s.box.bottom <= headBottom_ || s.box.top >= ViewHeight()); if (s.slider) { n.role = Accessibility::Role::Slider; n.rangeValue = s.at; n.rangeMax = s.most; } out.push_back(std::move(n)); };
        for (auto& s : spots_) if (s.head) add(s); for (auto& s : spots_) if (!s.head) add(s); return out;
    }
    void Finish() {
        auto* page = page_; closing_ = visible_ = false; ShowWindow(hwnd_, SW_HIDE); ShowWindow(veil_, SW_HIDE); ShowWindow(corner_, SW_HIDE); spots_.clear(); page_ = nullptr;
        SetWindowPos(hwnd_, nullptr, 0, 0, 1, 1, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE); chrome_.Resize(); chrome_.ForgetImages();   // no surface kept while hidden
        (void)page;
    }
public:
    std::function<LRESULT(HDC, HWND)> editColor; std::function<void()> relaid;   // a name edited in place: its colours, following its label
    bool holding = false, stayForTest = false;   // a menu, a popover, a renaming or a drag of its own is running
    ~Window() { Dispose(); }
    bool Create(HINSTANCE instance, HWND owner, const std::wstring& root, Host host) {
        instance_ = instance; owner_ = owner; host_ = std::move(host); motion_.EnablePolish(); chrome_.SetMotion(&motion_); chrome_.textCacheLimit = 1024;
        PopupKit::Register(instance, L"FaeSheet", Proc); PopupKit::Register(instance, L"FaeSheetVeil", VeilProc);
        if (!PopupKit::CreatePopup(instance, owner, L"FaeSheet", L"Fae", 0, this, 0, WS_POPUP | WS_CLIPCHILDREN)) return false;
        for (HWND* h : {&veil_, &corner_}) { *h = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_LAYERED | WS_EX_NOACTIVATE | (h == &corner_ ? WS_EX_TRANSPARENT : 0), L"FaeSheetVeil", L"", WS_POPUP, 0, 0, 1, 1, owner, nullptr, instance, this); if (!*h) return false; const DWORD off = 1; DwmSetWindowAttribute(*h, 33 /* square corners */, &off, sizeof off); }
        edit_ = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 1, 1, hwnd_, nullptr, instance, nullptr); if (!edit_) return false;
        NativeUI::SelectAllOnCtrlA(edit_); SendMessageW(edit_, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0); SendMessageW(edit_, EM_SETLIMITTEXT, 256, 0); SetWindowSubclass(edit_, EditProc, 0x5E, reinterpret_cast<DWORD_PTR>(this));
        NativeUI::EditBuffer::Attach(edit_, [this](HWND h, HDC dc, const RECT& client) {
            if (GetWindowTextLengthW(h) || !page_) return; RECT rc = client; rc.left += Px(GetFocus() == h ? 2.f : 0.f); HGDIOBJ old = SelectObject(dc, font_); SetBkMode(dc, TRANSPARENT); SetTextColor(dc, Design::NativeOver(Design::Surface::field, Design::Text::label));
            DrawTextW(dc, page_->Placeholder().c_str(), -1, &rc, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS); SelectObject(dc, old); });
        Accessibility::Host a; a.window = hwnd_; a.nodes = [this] { return Nodes(); }; a.focused = [this]() -> long long { return GetFocus() == hwnd_ ? focus_ : GetFocus() == edit_ ? SearchId : 0; };
        a.invoke = a.select = a.toggle = [this](long long key) { PostMessageW(hwnd_, InvokeMessage, static_cast<WPARAM>(key), 0); }; a.expand = [this](long long key, bool) { PostMessageW(hwnd_, InvokeMessage, static_cast<WPARAM>(key), 0); };
        a.focus = [this](long long key) { if (Of(static_cast<int>(key))) FocusOn(static_cast<int>(key), true); }; a.setRange = [this](long long key, double v) { PostMessageW(hwnd_, RangeMessage, static_cast<WPARAM>(key), static_cast<LPARAM>(std::lround(v))); };
        a.setValue = [this](long long key, const std::wstring& v) { if (key == SearchId) SetWindowTextW(edit_, v.c_str()); };
        a.label = [this](HWND child, Accessibility::Node& n) { if (child != edit_ || !page_) return false; n.name = page_->Placeholder(); n.automationId = std::wstring(page_->Automation()) + L"Field"; return true; };
        uia_.Attach(std::move(a)); Tooltip::Hooks hooks; hooks.wake = [this] { Schedule(); }; tip_.Create(instance, hwnd_, root, hooks);
        return SUCCEEDED(chrome_.Init(hwnd_, root));
    }
    void Dispose() {
        tip_.Dispose(); uia_.Detach(); chrome_.Dispose(); for (HWND* h : {&corner_, &veil_, &hwnd_}) { if (*h && IsWindow(*h)) DestroyWindow(*h); *h = nullptr; } edit_ = nullptr; visible_ = false; page_ = nullptr;
        if (font_) DeleteObject(font_); if (fieldBrush_) DeleteObject(fieldBrush_); font_ = nullptr; fieldBrush_ = nullptr;
    }
    HWND Handle() const { return hwnd_; }
    // Around a menu, a dialog or a drag of its own: it stays; at the end it goes if another window took over meanwhile.
    // A menu that closes gives the activation to the browser's window: the sheet takes it back, with its focus.
    void Hold(bool on) { holding = on; if (on || !visible_ || closing_) return; DWORD other = 0; if (HWND front = GetForegroundWindow()) GetWindowThreadProcessId(front, &other); if ((!other || other == GetCurrentProcessId()) && !Ours(GetActiveWindow())) { SetActiveWindow(hwnd_); SetFocus(focus_ == SearchId ? edit_ : hwnd_); } PostMessageW(hwnd_, LeaveMessage, 0, 0); }
    Chrome& Painter() { return chrome_; }
    bool Shows(const Page& p) const { return visible_ && page_ == &p; }
    bool Closing() const { return closing_; }
    bool Visible() const { return visible_; }
    bool Keyboard() const { return keyboard_; }
    int Focused() const { return focus_; }
    const std::vector<Spot>& Spots() const { return spots_; }
    RECT ScreenBox(int id) { const auto* s = Of(id); return s ? Screen(s->box) : RECT{}; }
    RECT ClientBox(D2D1_RECT_F b) const { return {Px(b.left), Px(b.top), Px(b.right), Px(b.bottom)}; }
    D2D1_POINT_2F ToDip(POINT screen) const { ScreenToClient(hwnd_, &screen); return {Dip(screen.x), Dip(screen.y)}; }
    float Foot() const { return ViewHeight(); }
    void Nudge(float y) { const float step = y < headBottom_ + 24 ? -20.f : y > ViewHeight() - 24 ? 20.f : 0.f; if (step) ScrollTo(scroll_.Target() + step); }   // a drag near an edge
    void Reveal(int id) { Build(false); Keep(id); scroll_.Snap(scroll_.Target()); Build(false); Invalidate(); }   // in view at once
    float HeadBottom() const { return headBottom_; }
    float Room() const { return Dip(area_.bottom - area_.top); }        // the height there is, in DIP
    float Scrolled() const { return scroll_.Value(Motion::Now()); }
    void Invalidate() { if (hwnd_ && visible_) InvalidateRect(hwnd_, nullptr, FALSE); }
    void SetReducedMotion(bool r) { motion_.SetReducedMotion(r); Invalidate(); }
    // The page's content changed: measured, placed (a shorter list gives the page back), painted.
    void Refresh() {
        if (!visible_ || !page_) return; if (field_.right > field_.left && page_->query.empty() != (GetWindowTextLengthW(edit_) == 0)) { silent_ = true; SetWindowTextW(edit_, page_->query.c_str()); silent_ = false; }
        const auto known = uia_.Listening() ? spots_.size() : 0; Build(false); Place(); if (!whole_) Fade(Motion::Now()); if (!whole_ && !closing_) ShowVeil(); Invalidate();
        if (focus_ && focus_ != SearchId && !Of(focus_)) { focus_ = 0; const auto o = Order(); for (int id : o) { auto* s = Of(id); if (s && !s->head) { focus_ = id; break; } } }
        if (uia_.Listening() && known != spots_.size()) uia_.ChildrenChanged(GroupKey);
    }
    void ShowVeil() { if (whole_ || narrow_) return; ShowWindow(veil_, SW_SHOWNOACTIVATE); ShowWindow(corner_, SW_SHOWNOACTIVATE); SetWindowPos(corner_, hwnd_, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); SetWindowPos(veil_, corner_, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); }
    void Show(Page& page, bool keyboard) {
        if (!hwnd_) return; const auto now = Motion::Now(); motion_.SetReducedMotion(Motion::PreferredReducedMotion()); const bool swap = visible_; const float from = swap ? shown_.Value(now) : 0;
        if (swap && page_ && page_ != &page && !closing_) { auto* old = page_; old->hiddenAt = GetTickCount64(); old->Closed(false); if (host_.closed) host_.closed(*old, false); }
        page_ = &page; page.sheet = this; visible_ = true; closing_ = clicked_ = false; keyboard_ = keyboard; hover_ = pressed_ = sliding_ = 0; motion_.ClearInteractions(); page.query.clear(); page.scroll = 0; scroll_.Snap(0); tip_.HideNow();
        silent_ = true; SetWindowTextW(edit_, L""); silent_ = false; RefreshField(); area_ = host_.area(); page.Opening(keyboard);
        if (narrow_ != (page.Width() > 0)) { ShowWindow(hwnd_, SW_HIDE); narrow_ = page.Width() > 0; NativeUI::Attached::Set(hwnd_, narrow_); }   // its width may depend on what it opens with
        Build(false); Place();
        SetWindowTextW(hwnd_, page.Title().c_str());
        shown_.Snap(from); shown_.Set(1, now, Motion::Milliseconds(enterMs), keyboard || motion_.ReducedMotion(), Motion::Curve::EaseOut); Fade(now);
        focus_ = field_.right > field_.left ? SearchId : keyboard ? page.First() : 0;
        SetWindowPos(hwnd_, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW); PaintNow(); ShowVeil();
        SetForegroundWindow(hwnd_); SetFocus(focus_ == SearchId ? edit_ : hwnd_); keyboard_ = keyboard; Invalidate();
        if (uia_.Listening()) { uia_.ChildrenChanged(GroupKey); if (focus_) uia_.Raise(focus_, UIA_AutomationFocusChangedEventId); } if (host_.announce) host_.announce(page.Said()); Schedule();
    }
    void Hide(bool keyboard, bool animate) {
        if (!visible_) return; const auto now = Motion::Now(); if (closing_) { if (!animate) Finish(); return; }
        auto* page = page_; page->hiddenAt = GetTickCount64(); closing_ = true; tip_.HideNow(); if (GetCapture() == hwnd_) ReleaseCapture(); hover_ = pressed_ = sliding_ = 0; holding = false;
        shown_.Set(0, now, Motion::Milliseconds(exitMs), !animate || keyboard || motion_.ReducedMotion(), Motion::Curve::EaseOut); page->Closed(keyboard); if (!shown_.Moving(now)) Finish();
        if (host_.closed) host_.closed(*page, keyboard); Schedule();
    }
    // The owner moved, was resized, or the toolbar's height changed.
    void Reposition() { if (!visible_ || !page_) return; const RECT a = host_.area(); if (EqualRect(&a, &area_)) return; area_ = a; Build(false); Place(); if (!whole_) { Fade(Motion::Now()); ShowVeil(); } PaintNow(); }
    Motion::Wake NextWake(Motion::Time now) const { if (!visible_) return {}; auto w = Motion::Earlier(motion_.NextWake(now), tip_.NextWake(now)); return shown_.Moving(now) || scroll_.Moving(now) ? Motion::Earlier(w, Motion::Frame()) : w; }
    void Tick(Motion::Time now) {
        if (!visible_) return; tip_.Frame(now); const bool fading = shown_.Moving(now), moving = fading || scroll_.Moving(now) || motion_.NextWake(now).delay.has_value();
        if (fading || painted_) Fade(now); if (closing_ && !fading) { Finish(); return; } if (moving || painted_) Invalidate(); painted_ = moving;
    }
    void FocusSpot(int id, bool keyboard = true) { if (visible_) FocusOn(id, keyboard); }
    void Say(const std::wstring& text) { if (host_.announce) host_.announce(text); }
    void RangeSaid(int id, double before, double after) { if (uia_.Listening()) uia_.RangeChanged(id, before, after); }
    void TypeForTest(const std::wstring& t) { SetWindowTextW(edit_, (page_ ? page_->query + t : t).c_str()); }
    void KeyForTest(WPARAM key) { Key(key); }
};

// What the host keeps for one page: the names the drawers had, so opening, closing and following the window read the same.
class Door {
    Window& w_; Page& p_;
public:
    Door(Window& w, Page& p) : w_(w), p_(p) {}
    HWND Window() const { return w_.Handle(); }
    bool Visible() const { return w_.Shows(p_); }
    bool Open() const { return w_.Shows(p_) && !w_.Closing(); }
    bool Closing() const { return w_.Shows(p_) && w_.Closing(); }
    void Show(bool keyboard) { w_.Show(p_, keyboard); }
    void Hide(bool keyboard, bool animate) { if (w_.Shows(p_)) w_.Hide(keyboard, animate); }
    void Toggle(bool keyboard) { if (Open()) Hide(keyboard, true); else Show(keyboard); }
    void Refresh() { if (Open()) w_.Refresh(); }
    void Invalidate() { if (Visible()) w_.Invalidate(); }
    ULONGLONG HiddenAt() const { return p_.hiddenAt; }
    const std::wstring& Query() const { return p_.query; }
};
}}  // namespace NativeChrome::Sheet
