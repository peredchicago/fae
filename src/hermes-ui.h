#pragma once
// « Pont Hermès »: what the person sees over a page Hermès drives. Lavender is Hermès' colour alone.
//  Ghost  Hermès' own cursor and its label (3 to 6 words), a layered popup that takes neither a click nor the focus;
//         the person's cursor is never moved. Drawn when it moves, nothing at rest, its window made at the first use.
//  Bar    the task's band above that page (106 DIP the page gives up: nothing is covered, the mock-up's
//         32-hermes): « Hermès », what it was asked, « Arrêter » and « Reprendre la main » (or « Rendre la main »), real
//         buttons for the keyboard and the screen readers; under them what it has done last and what it does now, its own
//         labels (nothing is announced that it did not say). A second window rings the page in lavender, 2 DIP.
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

namespace NativeChrome { namespace HermesUI {
struct Kit { HINSTANCE instance = nullptr; HWND owner = nullptr; ID2D1Factory* factory = nullptr; IDWriteFactory* write = nullptr; IDWriteFontCollection* fonts = nullptr; };
inline IDWriteTextLayout* TextLayout(const Kit& k, const std::wstring& s, float size, bool medium, float width, float height, const wchar_t* family = L"Geist") {
    IDWriteTextFormat* f = nullptr; if (!k.write || s.empty() || FAILED(k.write->CreateTextFormat(family, k.fonts, medium ? DWRITE_FONT_WEIGHT_MEDIUM : DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"fr-FR", &f))) return nullptr;
    f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP); f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    IDWriteTextLayout* l = nullptr; if (SUCCEEDED(k.write->CreateTextLayout(s.c_str(), static_cast<UINT32>(s.size()), f, std::max(1.f, width), height, &l)) && l) {
        DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0}; IDWriteInlineObject* dots = nullptr; k.write->CreateEllipsisTrimmingSign(f, &dots); l->SetTrimming(&trim, dots); if (dots) dots->Release(); }
    f->Release(); return l;
}
inline float TextWidth(const Kit& k, const std::wstring& s, float size, bool medium) { auto* l = TextLayout(k, s, size, medium, 4096, 32); if (!l) return 0; DWRITE_TEXT_METRICS m{}; l->GetMetrics(&m); l->Release(); return std::ceil(m.widthIncludingTrailingWhitespace); }
// One D2D pass over a GDI surface.
template <class F> bool Paint(const Kit& k, HDC dc, RECT r, UINT dpi, bool alpha, F draw) {
    D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, alpha ? D2D1_ALPHA_MODE_PREMULTIPLIED : D2D1_ALPHA_MODE_IGNORE), static_cast<float>(dpi), static_cast<float>(dpi));
    ID2D1DCRenderTarget* t = nullptr; if (!k.factory || FAILED(k.factory->CreateDCRenderTarget(&props, &t)) || !t) return false;
    ID2D1SolidColorBrush* b = nullptr; bool ok = false;
    if (SUCCEEDED(t->BindDC(dc, &r)) && SUCCEEDED(t->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0, 1), &b)) && b) { t->BeginDraw(); t->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE); draw(t, b); ok = SUCCEEDED(t->EndDraw()); }
    if (b) b->Release(); t->Release(); return ok;
}

// Fae's leaf (Design::Radius): top left and bottom right round, the two others nearly sharp; or each corner its own.
inline void FillLeaf(const Kit& k, ID2D1RenderTarget* t, ID2D1Brush* b, D2D1_RECT_F r, float tl, float tr, float br, float bl, float stroke = 0) {
    ID2D1PathGeometry* g = nullptr; ID2D1GeometrySink* s = nullptr; if (!k.factory || FAILED(k.factory->CreatePathGeometry(&g)) || !g) return;
    if (SUCCEEDED(g->Open(&s)) && s) {
        auto arc = [&](float x, float y, float q) { s->AddArc(D2D1::ArcSegment({x, y}, {q, q}, 0, D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL)); };
        s->BeginFigure({r.left + tl, r.top}, D2D1_FIGURE_BEGIN_FILLED); s->AddLine({r.right - tr, r.top}); arc(r.right, r.top + tr, tr); s->AddLine({r.right, r.bottom - br}); arc(r.right - br, r.bottom, br); s->AddLine({r.left + bl, r.bottom}); arc(r.left, r.bottom - bl, bl); s->AddLine({r.left, r.top + tl}); arc(r.left + tl, r.top, tl);
        s->EndFigure(D2D1_FIGURE_END_CLOSED); s->Close(); s->Release(); if (stroke > 0) t->DrawGeometry(g, b, stroke); else t->FillGeometry(g, b); }
    g->Release();
}
inline void FillLeaf(const Kit& k, ID2D1RenderTarget* t, ID2D1Brush* b, D2D1_RECT_F r, float radius, float stroke = 0) { const float q = Design::Radius::Sharp(radius); FillLeaf(k, t, b, r, radius, q, radius, q, stroke); }

class Ghost {
public:
    ~Ghost() { Dispose(); }
    void Init(const Kit& k) { kit_ = k; }
    bool Visible() const { return visible_; }
    // `at`: the owner's client pixels. `arrived` runs once there: at once without animation, or when something replaces the move.
    void Move(POINT at, const std::wstring& label, bool animate, std::function<void()> arrived) {
        Settle(); if (!Window()) { if (arrived) arrived(); return; }
        const UINT dpi = GetDpiForWindow(kit_.owner); RECT client; GetClientRect(kit_.owner, &client);
        const bool flip = at.x + Px(Width(label), dpi) > client.right && at.x > client.right / 2;
        if ((label != label_ || dpi != dpi_ || flip != flip_ || !dc_) && !Render(label, dpi, flip)) { Hide(); if (arrived) arrived(); return; }
        from_ = visible_ && animate ? now_ : at; to_ = at; arrived_ = std::move(arrived); began_ = GetTickCount64();
        if (!visible_) { visible_ = true; Place(at); SetWindowPos(hwnd_, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW); }
        if (from_.x == to_.x && from_.y == to_.y) { Settle(); return; }
        SetTimer(hwnd_, 1, 15, nullptr);
    }
    void Follow() { if (visible_) Place(now_); }   // the window moved
    void Hide() { Settle(); if (hwnd_ && visible_) ShowWindow(hwnd_, SW_HIDE); visible_ = false; Release(); }
    void Dispose() { Hide(); if (hwnd_) DestroyWindow(hwnd_); hwnd_ = nullptr; }
private:
    static constexpr float arrow = 20, plateX = 16, plateY = 20, plateH = 24, pad = 8, text = 13, maxText = 240, travelMs = 220;
    Kit kit_; HWND hwnd_ = nullptr; HDC dc_ = nullptr; HBITMAP bitmap_ = nullptr; HGDIOBJ old_ = nullptr; int w_ = 0, h_ = 0; UINT dpi_ = 0;
    std::wstring label_; bool visible_ = false, flip_ = false; POINT now_{}, from_{}, to_{}; ULONGLONG began_ = 0; std::function<void()> arrived_;
    static int Px(float dip, UINT dpi) { return static_cast<int>(std::lround(dip * dpi / 96.f)); }
    float Width(const std::wstring& label) const { return label.empty() ? arrow + 4 : plateX + std::min(maxText, TextWidth(kit_, label, text, true)) + 2 * pad + 2; }
    bool Window() {
        if (hwnd_) return true; if (!kit_.owner || IsIconic(kit_.owner)) return false;
        WNDCLASSW wc{}; wc.lpfnWndProc = Proc; wc.hInstance = kit_.instance; wc.lpszClassName = L"FaeHermesCursor"; RegisterClassW(&wc);
        hwnd_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName, L"", WS_POPUP, 0, 0, 1, 1, kit_.owner, nullptr, kit_.instance, nullptr);
        if (hwnd_) SetWindowLongPtrW(hwnd_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this)); return hwnd_ != nullptr;
    }
    static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
        if (m == WM_NCHITTEST) return HTTRANSPARENT; if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
        if (m == WM_TIMER) { if (auto* g = reinterpret_cast<Ghost*>(GetWindowLongPtrW(h, GWLP_USERDATA))) g->Step(); return 0; }
        return DefWindowProcW(h, m, w, l);
    }
    void Step() {
        const float t = std::min(1.f, (GetTickCount64() - began_) / travelMs), e = 1 - std::pow(1 - t, 3.f);
        if (t >= 1) { Settle(); return; }
        Place({static_cast<LONG>(std::lround(from_.x + (to_.x - from_.x) * e)), static_cast<LONG>(std::lround(from_.y + (to_.y - from_.y) * e))});
    }
    void Settle() { if (hwnd_) KillTimer(hwnd_, 1); if (visible_) Place(to_); if (auto f = std::move(arrived_)) { arrived_ = nullptr; f(); } }
    void Place(POINT at) {
        now_ = at; if (!hwnd_ || !dc_) return; POINT p{at.x - Px(flip_ ? w_ * 96.f / dpi_ - 5 : 5, dpi_), at.y - Px(4.5f, dpi_)}; ClientToScreen(kit_.owner, &p);
        POINT src{}; SIZE size{w_, h_}; BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA}; UpdateLayeredWindow(hwnd_, nullptr, &p, &size, dc_, &src, 0, &blend, ULW_ALPHA);
    }
    void Release() { if (dc_ && old_) SelectObject(dc_, old_); if (bitmap_) DeleteObject(bitmap_); if (dc_) DeleteDC(dc_); dc_ = nullptr; bitmap_ = nullptr; old_ = nullptr; }
    bool Render(const std::wstring& label, UINT dpi, bool flip) {
        Release(); label_ = label; dpi_ = dpi; flip_ = flip; const float wide = Width(label), high = label.empty() ? arrow + 4 : plateY + plateH + 2; w_ = Px(wide, dpi); h_ = Px(high, dpi);
        HDC screen = GetDC(nullptr); dc_ = CreateCompatibleDC(screen); ReleaseDC(nullptr, screen); if (!dc_) return false;
        BITMAPINFO info{}; info.bmiHeader = {sizeof(BITMAPINFOHEADER), w_, -h_, 1, 32, BI_RGB, 0, 0, 0, 0, 0}; void* bits = nullptr;
        bitmap_ = CreateDIBSection(dc_, &info, DIB_RGB_COLORS, &bits, nullptr, 0); if (!bitmap_) { Release(); return false; } old_ = SelectObject(dc_, bitmap_);
        return Paint(kit_, dc_, {0, 0, w_, h_}, dpi, true, [&](ID2D1RenderTarget* t, ID2D1SolidColorBrush* b) {
            t->Clear(D2D1::ColorF(0, 0, 0, 0)); const float k = arrow / 256;
            const float x0 = flip ? wide - 5 + 40 * k : 5 - 40 * k, y0 = 4.5f - 32 * k, s = flip ? -k : k; auto at = [&](float x, float y) { return D2D1::Point2F(x0 + x * s, y0 + y * k); };
            ID2D1PathGeometry* g = nullptr; ID2D1GeometrySink* sink = nullptr;
            if (SUCCEEDED(kit_.factory->CreatePathGeometry(&g)) && g && SUCCEEDED(g->Open(&sink)) && sink) {
                sink->BeginFigure(at(40, 32), D2D1_FIGURE_BEGIN_FILLED); sink->AddLine(at(216, 104)); sink->AddLine(at(140, 140)); sink->AddLine(at(104, 216)); sink->EndFigure(D2D1_FIGURE_END_CLOSED); sink->Close(); sink->Release();
                b->SetColor(Design::HexA(0x1A1522,1)); t->DrawGeometry(g, b, 3); b->SetColor(Design::Lavender()); t->FillGeometry(g, b);
            }
            if (g) g->Release(); if (label.empty()) return;
            const float left = flip ? 1 : plateX, right = flip ? wide - plateX : wide - 1; const D2D1_RECT_F plate{left, plateY, right, plateY + plateH};
            b->SetColor(Design::Lavender()); FillLeaf(kit_, t, b, plate, Design::Radius::r8);
            b->SetColor(Design::HexA(0x1A1522,1)); if (auto* l = TextLayout(kit_, label, text, true, right - left - 2 * pad, plateH)) { t->DrawTextLayout({left + pad, plateY}, l, b); l->Release(); }
        });
    }
};

struct BarText { std::wstring name, title, phrase, primary, stop, now; std::vector<std::wstring> done; bool waiting = false;
    bool operator==(const BarText& o) const { return name == o.name && title == o.title && phrase == o.phrase && primary == o.primary && stop == o.stop && now == o.now && done == o.done && waiting == o.waiting; } };
class Bar {
public:
    static constexpr float Height = 106, ring = 2; static constexpr int PrimaryId = 1, StopId = 2;
    std::function<void(int)> onButton;
    void Init(const Kit& k) { kit_ = k; }
    HWND Window() const { return hwnd_; }
    bool Visible() const { return hwnd_ && (GetWindowLongW(hwnd_, GWL_STYLE) & WS_VISIBLE); }
    // `page`: the whole room of the page, the band included.
    void Show(RECT page, const BarText& t) {
        if (!Create()) return; const UINT dpi = GetDpiForWindow(kit_.owner); auto px = [&](float v) { return static_cast<int>(std::lround(v * dpi / 96.f)); };
        const int w = page.right - page.left, high = std::min<int>(page.bottom - page.top, px(Height)); const bool fresh = !(t == text_) || !Visible() || dpi != dpi_ || w != wide_; text_ = t; dpi_ = dpi; wide_ = w;
        SetWindowPos(hwnd_, HWND_TOP, page.left, page.top, w, high, SWP_NOACTIVATE | SWP_SHOWWINDOW); PlaceRing({page.left, page.top + high, page.right, page.bottom}, px(ring));
        if (!fresh) return; const int h = px(34), y = px(12), w1 = px(TextWidth(kit_, t.primary, 14, true) + 28), w2 = px(TextWidth(kit_, t.stop, 14, true) + 28); int x = w - px(12) - w1;
        MoveWindow(primary_, x, y, w1, h, FALSE); x -= px(8) + w2; MoveWindow(stop_, x, y, w2, h, FALSE); right_ = x;
        SetWindowTextW(hwnd_, (t.name + (t.now.empty() ? L"" : L". " + t.now)).c_str()); SetWindowTextW(primary_, t.primary.c_str()); SetWindowTextW(stop_, t.stop.c_str()); RedrawWindow(hwnd_, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
    }
    void Hide() { if (Visible()) { ShowWindow(hwnd_, SW_HIDE); ShowWindow(ring_, SW_HIDE); } }
    void Dispose() { if (hwnd_) DestroyWindow(hwnd_); if (ring_) DestroyWindow(ring_); hwnd_ = ring_ = primary_ = stop_ = nullptr; }
private:
    Kit kit_; HWND hwnd_ = nullptr, ring_ = nullptr, primary_ = nullptr, stop_ = nullptr; BarText text_; UINT dpi_ = 96; int right_ = 0, wide_ = 0; SIZE ringed_{};
    static D2D1_COLOR_F Dark() { return Design::HexA(Design::Palette::onLavender, 1); }
    bool Create() {
        if (hwnd_) return true; WNDCLASSW wc{}; wc.lpfnWndProc = Proc; wc.hInstance = kit_.instance; wc.lpszClassName = L"FaeHermesBar"; wc.hCursor = LoadCursor(nullptr, IDC_ARROW); RegisterClassW(&wc); wc.lpszClassName = L"FaeHermesRing"; RegisterClassW(&wc);
        hwnd_ = CreateWindowExW(WS_EX_CONTROLPARENT, L"FaeHermesBar", L"", WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, 1, 1, kit_.owner, nullptr, kit_.instance, nullptr); if (!hwnd_) return false;
        ring_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT, L"FaeHermesRing", L"", WS_CHILD | WS_DISABLED | WS_CLIPSIBLINGS, 0, 0, 1, 1, kit_.owner, nullptr, kit_.instance, nullptr); if (ring_) SetLayeredWindowAttributes(ring_, 0, 255, LWA_ALPHA);   // layered: drawn over the page, which the engine composes
        SetWindowLongPtrW(hwnd_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this)); if (ring_) SetWindowLongPtrW(ring_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
        auto button = [&](int id) { return CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 1, 1, hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), kit_.instance, nullptr); };
        stop_ = button(StopId); primary_ = button(PrimaryId); return primary_ && stop_;
    }
    // Only its 2 DIP are a window (its region): the page under it keeps every click. Painted once per size.
    void PlaceRing(RECT at, int line) {
        if (!ring_) return; const int w = at.right - at.left, h = at.bottom - at.top; if (h < 4 * line) { ShowWindow(ring_, SW_HIDE); return; }
        if (w != ringed_.cx || h != ringed_.cy) { ringed_ = {w, h}; const int q = static_cast<int>(std::lround((Design::Piece::radius - ring) * dpi_ / 96.f)); HRGN all = CreateRectRgn(0, 0, w, h), in = CreateRectRgn(line, line, w - line, h - line), cut = CreateRectRgn(w - line - q, h - line - q, w - line, h - line), disc = CreateEllipticRgn(w - line - 2 * q, h - line - 2 * q, w - line + 1, h - line + 1);
            CombineRgn(cut, cut, disc, RGN_DIFF); CombineRgn(in, in, cut, RGN_DIFF); CombineRgn(all, all, in, RGN_DIFF); for (HRGN g : {in, cut, disc}) DeleteObject(g); SetWindowRgn(ring_, all, FALSE); InvalidateRect(ring_, nullptr, FALSE); }
        SetWindowPos(ring_, HWND_TOP, at.left, at.top, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
    static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
        auto* self = reinterpret_cast<Bar*>(GetWindowLongPtrW(h, GWLP_USERDATA)); if (!self) return DefWindowProcW(h, m, w, l);
        switch (m) {
        case WM_ERASEBKGND: return 1;
        case WM_NCHITTEST: if (h == self->ring_) return HTTRANSPARENT; break;
        case WM_COMMAND: if (HIWORD(w) == BN_CLICKED && self->onButton) self->onButton(LOWORD(w)); return 0;
        case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r); if (h == self->ring_) self->DrawRing(dc, r); else self->Draw(dc, r); EndPaint(h, &ps); return 0; }
        case WM_DRAWITEM: self->DrawButton(*reinterpret_cast<DRAWITEMSTRUCT*>(l)); return TRUE;
        }
        return DefWindowProcW(h, m, w, l);
    }
    void DrawRing(HDC dc, RECT r) {
        Paint(kit_, dc, r, dpi_, false, [&](ID2D1RenderTarget* t, ID2D1SolidColorBrush* b) { const float k = 96.f / dpi_; t->Clear(Design::Tone(Design::Surface::canvas)); b->SetColor(Design::Lavender()); FillLeaf(kit_, t, b, {0, 0, r.right * k, r.bottom * k}, 0.01f, 0.01f, Design::Piece::radius, Design::Piece::radius); });
    }
    void Draw(HDC dc, RECT r) {
        Paint(kit_, dc, r, dpi_, false, [&](ID2D1RenderTarget* t, ID2D1SolidColorBrush* b) {
            const float k = 96.f / dpi_, w = r.right * k; t->Clear(Design::Tone(Design::Surface::panel)); b->SetColor(Design::Tone(Design::Surface::line)); t->FillRectangle({12, 0, w - 12, 1}, b);
            auto say = [&](const std::wstring& s, D2D1_RECT_F box, float size, bool medium, const wchar_t* family = L"Geist") { if (box.right - box.left > 8) if (auto* l = TextLayout(kit_, s, size, medium, box.right - box.left, box.bottom - box.top, family)) { t->DrawTextLayout({box.left, box.top}, l, b, D2D1_DRAW_TEXT_OPTIONS_CLIP); l->Release(); } };
            float x = 12; if (auto* l = TextLayout(kit_, text_.title, 24, false, 300, 34, L"Instrument Serif")) { DWRITE_TEXT_METRICS m{}; l->GetMetrics(&m); b->SetColor(Design::Tone(1, 1)); t->DrawTextLayout({x, 12}, l, b); x += std::ceil(m.widthIncludingTrailingWhitespace) + 18; l->Release(); }
            b->SetColor(Design::Tone(1, Design::Text::label)); say(text_.phrase, {x, 13, right_ * k - 12, 47}, 14, false);
            // What it did last, what it does now: up to four chips of the same width.
            const int most = std::clamp(static_cast<int>((w - 20) / 150), 1, 4), past = std::min<int>(most - 1, static_cast<int>(text_.done.size())); const float gap = 4, each = (w - 24 - gap * (most - 1)) / most; x = 12;
            for (int i = 0; i <= past; ++i, x += each + gap) {
                const bool now = i == past; const std::wstring& s = now ? text_.now : text_.done[text_.done.size() - past + i]; if (s.empty()) break; const D2D1_RECT_F c{x, 56, x + each, 92}; const float y = 74, ix = x + 22;
                b->SetColor(now ? (text_.waiting ? D2D1_COLOR_F(Design::Peach()) : D2D1_COLOR_F(Design::Lavender())) : D2D1_COLOR_F(Design::Tone(Design::Surface::selected))); FillLeaf(kit_, t, b, c, Design::Radius::button);
                b->SetColor(now ? Dark() : D2D1_COLOR_F(Design::Tone(1, 1))); if (now) { t->DrawEllipse(D2D1::Ellipse({ix, y}, 6, 6), b, 1.6f); t->FillEllipse(D2D1::Ellipse({ix, y}, 2.4f, 2.4f), b); } else { t->DrawLine({ix - 5, y}, {ix - 1.5f, y + 3.5f}, b, 1.6f); t->DrawLine({ix - 1.5f, y + 3.5f}, {ix + 5, y - 4}, b, 1.6f); }
                say(s, {x + 40, 56, x + each - 12, 92}, 14, false);
            }
        });
    }
    void DrawButton(const DRAWITEMSTRUCT& d) {
        const bool primary = d.hwndItem == primary_, focus = (d.itemState & ODS_FOCUS) && !(d.itemState & ODS_NOFOCUSRECT), down = d.itemState & ODS_SELECTED; const std::wstring& label = primary ? text_.primary : text_.stop;
        Paint(kit_, d.hDC, d.rcItem, dpi_, false, [&](ID2D1RenderTarget* t, ID2D1SolidColorBrush* b) {
            const float k = 96.f / dpi_, w = (d.rcItem.right - d.rcItem.left) * k, h = (d.rcItem.bottom - d.rcItem.top) * k; t->Clear(Design::Tone(Design::Surface::panel));
            if (primary) b->SetColor(down ? Design::HexA(0xEF9D80, 1) : Design::Peach()); else b->SetColor(Design::Tone(down ? Design::Surface::pressed : Design::Surface::raised));
            FillLeaf(kit_, t, b, {0, 0, w, h}, Design::Radius::button); if (focus) { b->SetColor(primary ? Dark() : D2D1_COLOR_F(Design::Lavender())); FillLeaf(kit_, t, b, {2, 2, w - 2, h - 2}, Design::Radius::button - 2, 2); }
            b->SetColor(primary ? D2D1_COLOR_F(Design::HexA(Design::Palette::onPeach, 1)) : D2D1_COLOR_F(Design::Tone(1, 1)));
            if (auto* l = TextLayout(kit_, label, 14, true, w - 16, h)) { l->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER); t->DrawTextLayout({8, 0}, l, b); l->Release(); }
        });
    }
};
}}
