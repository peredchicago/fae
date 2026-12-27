#pragma once
// A small panel attached under the toolbar: the find bar, the extensions, what a site asks. It continues the
// bar's piece: square at the top, a round corner at the bottom right, the other one nearly sharp, a line around and a soft
// shadow. Windows can round neither one corner only nor by 18, so the panel's region leaves its two bottom corners out and
// a companion window right behind it (composed pixel by pixel, never hit) draws them antialiased, with the line and the
// shadow. It follows its panel by itself (a window subclass): place, size, visibility; its opacity through Alpha.
#include <windows.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <algorithm>
#include <cmath>
#include <vector>
#include "design-system.h"

namespace NativeUI { namespace Attached {
inline constexpr float spread = 36, drop = 10, sigma = 12, dark = .40f; inline float &round = NativeChrome::Design::Radius::panel, &sharp = round;   // the mock-up's 0 10px 24px #00000066
inline constexpr wchar_t prop[] = L"Fae.Attached"; inline constexpr UINT_PTR subclassId = 0xA77A;
struct State { HWND back = nullptr; HBITMAP bitmap = nullptr; int w = 0, h = 0; UINT dpi = 0; float alpha = 1, round = 0; bool on = false; unsigned long tone = 0; };
inline State* Of(HWND panel) { return panel ? static_cast<State*>(GetPropW(panel, prop)) : nullptr; }
// How much of the pixel at (x, y) the shape w x h covers, `grow` wider all around but at the top.
inline float Cover(float x, float y, float w, float h, float r, float s, float grow) {
    float in = std::min({x + grow, w + grow - x, h + grow - y}) + .5f;
    const auto corner = [&](float cx, float cy, float radius, bool there) { if (there) in = std::min(in, radius + grow - std::hypot(x - cx, y - cy) + .5f); };
    corner(w - r, h - r, r, x > w - r && y > h - r); corner(s, h - s, s, x < s && y > h - s); return std::clamp(in, 0.f, 1.f);
}
inline void Draw(State& s) {
    if (s.bitmap) DeleteObject(s.bitmap); s.bitmap = nullptr; const float k = s.dpi / 96.f; const int m = static_cast<int>(std::ceil(spread * k)), W = s.w + 2 * m, H = s.h + m; BITMAPINFO bi{}; bi.bmiHeader = {sizeof(BITMAPINFOHEADER), W, -H, 1, 32, BI_RGB, 0, 0, 0, 0, 0}; void* bits = nullptr;
    s.bitmap = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0); if (!s.bitmap || !bits) return; auto* p = static_cast<DWORD*>(bits);
    namespace D = NativeChrome::Design; const auto fill = D::ToneRgb(D::Surface::panel), line = D::ToneRgb(D::Surface::line); const float sg = sigma * k * 1.41421356f, dy = drop * k; std::vector<float> ax(W), ay(H);
    for (int x = 0; x < W; ++x) ax[x] = .5f * (std::erf((x + .5f - m) / sg) - std::erf((x + .5f - m - s.w) / sg)); for (int y = 0; y < H; ++y) ay[y] = .5f * (std::erf((y + .5f - dy) / sg) - std::erf((y + .5f - s.h - dy) / sg));
    const float w = static_cast<float>(s.w), h = static_cast<float>(s.h), r = round * k, q = sharp * k, one = std::max(1.f, std::floor(k));
    const DWORD whole = 0xFF000000 | (static_cast<DWORD>(std::lround(255 * fill.r)) << 16) | (static_cast<DWORD>(std::lround(255 * fill.g)) << 8) | static_cast<DWORD>(std::lround(255 * fill.b));
    const int turn = static_cast<int>(std::ceil(r)) + 1;   // the panel covers the middle: only the edges and the shadow are worked out (its height may change at every frame)
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        if (x == m + turn && y < s.h - turn && s.w > 2 * turn) { for (; x < m + s.w - turn; ++x) p[y * W + x] = whole; }
        const float px = x + .5f - m, py = y + .5f; const float in = Cover(px, py, w, h, r, q, 0), edge = std::max(0.f, Cover(px, py, w, h, r, q, one) - in), shade = dark * ax[x] * ay[y] * (1 - in - edge), a = in + edge + shade;
        const auto b = [&](float f, float l) { return static_cast<DWORD>(std::lround(255 * (f * in + l * edge))); }; p[y * W + x] = (static_cast<DWORD>(std::lround(255 * std::min(1.f, a))) << 24) | (b(fill.r, line.r) << 16) | (b(fill.g, line.g) << 8) | b(fill.b, line.b);
    }
}
inline void Sync(HWND panel, State& s) {
    if (!s.back) return; if (!s.on || !IsWindowVisible(panel)) { ShowWindow(s.back, SW_HIDE); return; }
    RECT r{}; GetWindowRect(panel, &r); const int w = r.right - r.left, h = r.bottom - r.top; if (w < 8 || h < 8) { ShowWindow(s.back, SW_HIDE); return; } const UINT dpi = std::max(96u, GetDpiForWindow(panel)); const auto tone = NativeChrome::Design::ToneRgb(NativeChrome::Design::Surface::panel); const unsigned long key = RGB(std::lround(tone.r * 255), std::lround(tone.g * 255), std::lround(tone.b * 255));
    if (w != s.w || h != s.h || dpi != s.dpi || key != s.tone || round != s.round || !s.bitmap) {
        s.round = round; s.w = w; s.h = h; s.dpi = dpi; s.tone = key; const float k = dpi / 96.f; const int a = static_cast<int>(std::ceil(round * k)), b = static_cast<int>(std::ceil(sharp * k)); HRGN all = CreateRectRgn(0, 0, w, h);
        for (int y = h - a; y < h; ++y) {   // row by row, only the pixels the curve really cuts: a button may stand close to the corner
            int from = 0, to = w; const auto whole = [&](int x) { return Cover(x + .5f, y + .5f, static_cast<float>(w), static_cast<float>(h), round * k, sharp * k, 0) >= 1; };
            while (from < b && !whole(from)) ++from; while (to > w - a && !whole(to - 1)) --to;
            HRGN keep = CreateRectRgn(from, y, to, y + 1), row = CreateRectRgn(0, y, w, y + 1); CombineRgn(all, all, row, RGN_DIFF); CombineRgn(all, all, keep, RGN_OR); DeleteObject(keep); DeleteObject(row);
        }
        SetWindowRgn(panel, all, TRUE); Draw(s);
    }
    if (!s.bitmap) return; const int m = static_cast<int>(std::ceil(spread * dpi / 96.f)); HDC dc = CreateCompatibleDC(nullptr); HGDIOBJ old = SelectObject(dc, s.bitmap); POINT at{r.left - m, r.top}, from{}; SIZE size{w + 2 * m, h + m}; BLENDFUNCTION blend{AC_SRC_OVER, 0, static_cast<BYTE>(std::lround(255 * std::clamp(s.alpha, 0.f, 1.f))), AC_SRC_ALPHA};
    UpdateLayeredWindow(s.back, nullptr, &at, &size, dc, &from, 0, &blend, ULW_ALPHA); SelectObject(dc, old); DeleteDC(dc); SetWindowPos(s.back, panel, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
}
inline LRESULT CALLBACK Proc(HWND h, UINT msg, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR data) {
    auto* s = reinterpret_cast<State*>(data);
    if (msg == WM_NCDESTROY) { RemoveWindowSubclass(h, Proc, subclassId); RemovePropW(h, prop); if (s->back) DestroyWindow(s->back); if (s->bitmap) DeleteObject(s->bitmap); delete s; return DefSubclassProc(h, msg, w, l); }
    const LRESULT r = DefSubclassProc(h, msg, w, l); if (msg == WM_WINDOWPOSCHANGED) Sync(h, *s); return r;
}
// The panel wears the attached shape (or not any more: its own region again). Freely called again.
inline void Set(HWND panel, bool on = true) {
    auto* s = Of(panel); if (!s) {
        if (!on || !panel) return; s = new State; static const ATOM registered = [] { WNDCLASSW wc{}; wc.lpfnWndProc = DefWindowProcW; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"FaeAttached"; return RegisterClassW(&wc); }(); (void)registered;
        s->back = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT, L"FaeAttached", L"", WS_POPUP, 0, 0, 1, 1, GetWindow(panel, GW_OWNER), nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!s->back || !SetWindowSubclass(panel, Proc, subclassId, reinterpret_cast<DWORD_PTR>(s))) { if (s->back) DestroyWindow(s->back); delete s; return; } SetPropW(panel, prop, s); const DWORD off = 1; DwmSetWindowAttribute(s->back, 33, &off, sizeof off);
    }
    if (s->on == on) return; s->on = on; if (!on) { SetWindowRgn(panel, nullptr, TRUE); s->w = 0; } else { const DWORD off = 1; DwmSetWindowAttribute(panel, 33 /* square: the region cuts it */, &off, sizeof off); const COLORREF none = 0xFFFFFFFE; DwmSetWindowAttribute(panel, 34, &none, sizeof none); } Sync(panel, *s);
}
inline bool Is(HWND panel) { const auto* s = Of(panel); return s && s->on; }
inline void Alpha(HWND panel, float alpha) { if (auto* s = Of(panel); s && s->on && s->alpha != alpha) { s->alpha = alpha; Sync(panel, *s); } }
}}  // namespace NativeUI::Attached
