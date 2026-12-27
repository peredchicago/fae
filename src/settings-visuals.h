#pragma once
// The settings page's own drawings, over the kit (src/fae-kit.h): the colours' tiles, the keyboard with its lit
// keys, the caps of a shortcut, the line that says when a tab falls asleep. Drawn in the theme's ramp, sized by the caller.
#include <array>
#include <set>
#include "chrome.h"
#include "fae-kit.h"
#include "i18n.h"

namespace NativeChrome {
namespace SettingsVisuals {
inline D2D1_COLOR_F Hex(unsigned long rgb, float a = 1) { return Design::HexA(rgb, a); }

// One colour theme: its frame, the piece stepped under the logo and up around the open tab, a light page.
inline void ThemeTile(Chrome& c, D2D1_RECT_F r, const Design::Palette::Theme& t, bool chosen, Kit::State s) {
    auto* target = c.RenderTarget(); auto* brush = c.SolidBrush(); auto* factory = c.Factory(); if (!target || !brush || !factory) return;
    c.FillBox(r, Design::Radius::field, Hex(t.frame));
    const float x = r.left + 6, right = r.right - 6, w = right - x, bottom = r.bottom - 5, top = r.top + 7, bar = r.top + 16, step = r.top + 26, page = r.top + 35;
    ID2D1PathGeometry* g = nullptr;
    if (SUCCEEDED(factory->CreatePathGeometry(&g))) {
        ID2D1GeometrySink* k = nullptr;
        if (SUCCEEDED(g->Open(&k))) {
            const float a = x + w * .17f, b = x + w * .40f, d = x + w * .75f, q = 2.5f;
            k->BeginFigure({x, bottom}, D2D1_FIGURE_BEGIN_FILLED);
            auto line = [&](float px, float py) { k->AddLine({px, py}); }; auto curve = [&](float cx, float cy, float px, float py) { k->AddQuadraticBezier({{cx, cy}, {px, py}}); };
            line(x, step + q); curve(x, step, x + q, step); line(a - q, step); curve(a, step, a, step - q); line(a, bar + q); curve(a, bar, a + q, bar);
            line(b - q, bar); curve(b, bar, b, bar - q); line(b, top + q); curve(b, top, b + q, top); line(d - q, top); curve(d, top, d, top + q); line(d, bar - q); curve(d, bar, d + q, bar);
            line(right - q, bar); curve(right, bar, right, bar + q); line(right, bottom);
            k->EndFigure(D2D1_FIGURE_END_CLOSED); k->Close(); k->Release();
            brush->SetColor(Hex(t.piece)); target->FillGeometry(g, brush);
        }
        g->Release();
    }
    brush->SetColor(D2D1::ColorF(.965f, .95f, 1.f, 1)); c.FillRadii({x, page, right, bottom}, 0, 0, Design::Radius::Of(3), Design::Radius::Of(3));
    if (chosen) { brush->SetColor(Design::Lavender()); c.StrokeCorners({r.left - 1, r.top - 1, r.right + 1, r.bottom + 1}, Design::Radius::field + 1, 2); }
    else { brush->SetColor(Hex(t.press, .55f + .45f * s.hover)); c.StrokeCorners(r, Design::Radius::field, 1); }
    if (s.focus) c.FocusRing({r.left - 4, r.top - 4, r.right + 4, r.bottom + 4}, Design::Radius::field + 4);
}

// ---- The window as each « Disposition » lays it, in the colours in use: 0 the tabs at the top, 1 all in one row, 2 the tabs
// on the side, 3 their icons alone. The open tab is the lavender one, the address the long bar.
inline void LayoutTile(Chrome& c, D2D1_RECT_F r, int layout, bool chosen, Kit::State s) {
    auto* brush = c.SolidBrush(); if (!c.RenderTarget() || !brush) return; const auto& t = Design::Palette::themes[Design::Palette::ThemeIndex()];
    c.FillBox(r, Design::Radius::field, Hex(t.frame));
    const float x = r.left + 7, right = r.right - 7, w = right - x, top = r.top + 7, bottom = r.bottom - 6, tab = 5;
    auto bar = [&](float l, float y, float width, float h, bool open) { c.FillBox({l, y, l + width, y + h}, h / 2, open ? D2D1_COLOR_F(Design::Lavender()) : D2D1_COLOR_F(Hex(t.press))); };
    auto page = [&](float l, float y) { brush->SetColor(D2D1::ColorF(.965f, .95f, 1.f, 1)); c.FillRadii({l, y, right, bottom}, Design::Radius::Of(3), Design::Radius::Of(3), Design::Radius::Of(3), Design::Radius::Of(3)); };
    if (layout == 0) { for (int i = 0; i < 3; ++i) bar(x + i * w * .25f, top, w * .22f, tab, i == 0); bar(x + w * .22f, top + 10, w * .56f, tab, false); page(x, top + 20); }
    else if (layout == 1) { bar(x, top, w * .42f, tab, false); for (int i = 0; i < 3; ++i) bar(x + w * (.48f + i * .18f), top, w * .15f, tab, i == 0); page(x, top + 10); }
    else {
        const float column = layout == 2 ? w * .27f : tab; for (int i = 0; i < 4; ++i) bar(x, top + i * 10, column, tab, i == 0);
        const float l = x + column + 6; bar(l + (right - l) * .2f, top, (right - l) * .6f, tab, false); page(l, top + 10);
    }
    if (chosen) { brush->SetColor(Design::Lavender()); c.StrokeCorners({r.left - 1, r.top - 1, r.right + 1, r.bottom + 1}, Design::Radius::field + 1, 2); }
    else { brush->SetColor(Hex(t.press, .55f + .45f * s.hover)); c.StrokeCorners(r, Design::Radius::field, 1); }
    if (s.focus) c.FocusRing({r.left - 4, r.top - 4, r.right + 4, r.bottom + 4}, Design::Radius::field + 4);
}

// ---- The caps of a shortcut, right-aligned on `right` -----------------------------------------------------------------
inline float CapWidth(Chrome& c, const std::wstring& key) { return std::max(24.f, std::ceil(c.TextWidth(key, 13, true)) + 16); }
inline void Cap(Chrome& c, D2D1_RECT_F r, const std::wstring& key, bool lit) {
    c.FillBox(r, Design::Radius::Of(8), lit ? D2D1_COLOR_F(Design::Lavender()) : D2D1_COLOR_F(Design::Tone(Design::Surface::selected)));
    Kit::Centred(c, key, {r.left - 4, r.top, r.right + 4, r.bottom}, lit ? D2D1_COLOR_F(Design::HexA(Design::Palette::onLavender)) : D2D1_COLOR_F(Design::Tone(1)), true, 13);
}
// Returns where the caps start. `keys`: a null one is « ou ».
inline float Caps(Chrome& c, const std::vector<const wchar_t*>& keys, float right, float cy, bool lit, bool paint = true) {
    float w = 0; for (size_t i = 0; i < keys.size(); ++i) w += (keys[i] ? CapWidth(c, keys[i]) : c.TextWidth(TR(shortcut_or), 13) + 8) + (i ? 4 : 0);
    float x = right - w; const float left = x; if (!paint) return left;
    for (const auto* k : keys) {
        if (!k) { const float t = c.TextWidth(TR(shortcut_or), 13); c.Text(TR(shortcut_or), {x + 4, cy - 10, x + 5 + t, cy + 10}, 13, Design::Text::secondary); x += t + 12; continue; }
        const float cw = CapWidth(c, k); Cap(c, {x, cy - 12, x + cw, cy + 12}, k, lit); x += cw + 4;
    }
    return left;
}

// ---- The keyboard ------------------------------------------------------------------------------------------------------
// Its letters are the ones of this PC's own layout (read from Windows by scan code), on a grid of 60 units a row.
struct Key { std::wstring label; int units; int scan = 0; };
using Rows = std::array<std::vector<Key>, 6>;
inline std::wstring Letter(UINT scan) {
    const HKL layout = GetKeyboardLayout(0); const UINT vk = MapVirtualKeyExW(scan, MAPVK_VSC_TO_VK_EX, layout); BYTE none[256]{}; wchar_t out[8]{};
    const int n = vk ? ToUnicodeEx(vk, scan, none, out, 8, 4 /* the keyboard's own state is left alone */, layout) : 0;
    if (!n || out[0] < 33) return L"";
    std::wstring t(1, out[0]); if (iswalpha(t[0]) && ((scan >= 0x10 && scan <= 0x19) || (scan >= 0x1E && scan <= 0x27) || (scan >= 0x2C && scan <= 0x32))) { const wchar_t up = static_cast<wchar_t>(towupper(t[0])); if (up < 0x80) t[0] = up; }
    return t;
}
inline Rows Keyboard() {
    Rows r; auto letters = [&](int row, std::initializer_list<UINT> scans) { for (UINT s : scans) r[row].push_back({Letter(s), 4, static_cast<int>(s)}); };
    r[0].push_back({TR(key_escape), 6}); for (int i = 1; i <= 12; ++i) r[0].push_back({L"F" + std::to_wstring(i), 4}); r[0].push_back({TR(key_delete), 6});
    letters(1, {0x29, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13}); r[1].push_back({L"\u232B", 8});
    r[2].push_back({L"Tab", 6}); letters(2, {0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x1B}); r[2].push_back({L"\u21B5", 6});
    r[3].push_back({TR(key_caps), 7}); letters(3, {0x1E, 0x1F, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x2B}); r[3].push_back({L"", 5});
    r[4].push_back({TR(key_shift), 7}); letters(4, {0x56, 0x2C, 0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x32, 0x33, 0x34, 0x35}); r[4].push_back({TR(key_shift), 9});
    r[5] = {{L"Ctrl", 6}, {L"Win", 5}, {L"Alt", 5}, {TR(key_space), 24}, {L"AltGr", 5}, {L"Ctrl", 5}, {L"\u2190", 5}, {L"\u2192", 5}};   // i18n-exempt: what the keys carry
    return r;
}
// Is this key part of the shortcut? A modifier once (its left key), « 1…9 » the row of digits.
inline bool Lit(const Key& k, const std::vector<const wchar_t*>& keys, bool second) {
    if (k.label.empty()) return false;
    for (const auto* key : keys) {
        if (!key) break;   // the first way of doing it
        if (!wcscmp(key, L"1…9")) { if (k.scan >= 2 && k.scan <= 10) return true; continue; }   // i18n-exempt: a range of keys
        if (key[0] >= L'0' && key[0] <= L'9' && !key[1]) { if (k.scan == (key[0] == L'0' ? 11 : key[0] - L'0' + 1)) return true; continue; }
        if (k.label == key) return !second;
    }
    return false;
}
inline void PaintKeyboard(Chrome& c, D2D1_RECT_F r, const Rows& rows, const std::vector<const wchar_t*>& lit, float amount) {
    const float gap = 4, unit = (r.right - r.left + gap) / 60, h = (r.bottom - r.top - 5 * gap) / 6; std::set<std::wstring> seen;
    for (size_t y = 0; y < rows.size(); ++y) {
        float x = r.left; const float top = r.top + y * (h + gap);
        for (const auto& k : rows[y]) {
            const D2D1_RECT_F box{x, top, x + k.units * unit - gap, top + h}; x += k.units * unit;
            const bool twice = k.scan == 0 && !k.label.empty() && !seen.insert(k.label).second, on = Lit(k, lit, twice);
            const auto rest = Design::ToneRgb(Design::Surface::field); const auto lav = Design::Lavender(); const float a = on ? amount : 0;
            c.FillBox(box, Design::Radius::control, D2D1::ColorF(rest.r + (lav.r - rest.r) * a, rest.g + (lav.g - rest.g) * a, rest.b + (lav.b - rest.b) * a, 1));
            if (!k.label.empty()) Kit::Centred(c, k.label, {box.left - 3, box.top, box.right + 3, box.bottom}, on && amount > .5f ? D2D1_COLOR_F(Design::HexA(Design::Palette::onLavender)) : D2D1_COLOR_F(Design::Tone(1, Design::Text::label)), on, 12);
        }
    }
}

// ---- When a tab falls asleep --------------------------------------------------------------------------------------------
// The tabs of this window on a line of time (how long each has been left), the limit, those past it dimmed.
struct Dozer { std::shared_ptr<const FaviconImage> image; float minutes = 0; };
inline float TimeX(D2D1_RECT_F r, float minutes, float span) { return r.left + 10 + (r.right - r.left - 26) * std::sqrt(std::clamp(minutes / span, 0.f, 1.f)); }
inline void SleepLine(Chrome& c, D2D1_RECT_F r, int limit, const std::vector<Dozer>& tabs) {
    auto* t = c.RenderTarget(); auto* brush = c.SolidBrush(); if (!t || !brush) return;
    const float span = limit > 120 ? 420.f : 150.f, y = r.top + 14, base = r.top + 36;
    brush->SetColor(Design::Tone(Design::Surface::pressed)); t->FillRectangle(D2D1::RectF(r.left, base, r.right, base + 1), brush);
    if (limit > 0) { const float x = TimeX(r, static_cast<float>(limit), span); brush->SetColor(Design::Lavender()); c.FillRadii({x - 1, r.top - 4, x + 1, base}, 1, 1, 1, 1); }
    float last = -100;
    for (const auto& d : tabs) {
        float x = std::max(TimeX(r, d.minutes, span), last + 28); if (x > r.right - 12) break; last = x;
        const bool asleep = limit > 0 && d.minutes >= limit; const D2D1_RECT_F box{x - 10, y - 10, x + 10, y + 10};
        if (!c.DrawSiteImage(d.image, box, asleep ? .4f : 1)) c.Icon(L"favicon", box, 18, asleep ? .4f : 1);
    }
    const int marks[] = {0, 5, 15, 30, 60, 120, 360};
    for (const int m : marks) {
        if (m > span) break; if (span > 200 && (m == 5 || m == 15)) continue;
        const std::wstring text = m == 0 ? L"0" : m < 60 ? TRF(settings_short_minutes, std::to_wstring(m)) : TRF(settings_short_hours, std::to_wstring(m / 60));   // i18n-exempt: a digit
        const float w = c.TextWidth(text, 12), x = std::clamp(TimeX(r, static_cast<float>(m), span) - w / 2, r.left, r.right - w);
        c.Text(text, {x, base + 6, x + w + 1, base + 24}, 12, Design::Text::label);
    }
}
}  // namespace SettingsVisuals
}  // namespace NativeChrome
