#pragma once
#include "i18n.h"
// Onboarding window — drawing kit (boards 1 … 7): the colours the boards derive from the profile,
// Inter Display text with CSS line boxes in three weights, the boards' glyphs (path data copied from get_jsx),
// « in oklab » gradients and the blurred ticks. Values and their design nodes.
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>
#include "chrome.h"
#include "tooltip.h"          // PopupKit (path reader, CSS baseline)
#include "profile-color.h"
#include "profiles.h"

namespace NativeChrome {
namespace OnboardingKit {

using Rgb8 = ProfileColor::Rgb8;
inline constexpr Rgb8 FromHex(unsigned v) { return {static_cast<std::uint8_t>((v >> 16) & 255), static_cast<std::uint8_t>((v >> 8) & 255), static_cast<std::uint8_t>(v & 255)}; }
inline D2D1_COLOR_F Col(Rgb8 c, float a = 1) { if (c.r == c.g && c.g == c.b) return Design::Tone(c.r / 255.f, a); return D2D1::ColorF(c.r / 255.f, c.g / 255.f, c.b / 255.f, a); }   // neutral greys on the night ramp (Nuit violette)
inline D2D1_COLOR_F Col(unsigned rgb, float a = 1) { return Col(FromHex(rgb), a); }
inline Rgb8 Lerp(Rgb8 a, Rgb8 b, float t) {
    auto m = [t](std::uint8_t x, std::uint8_t y) { return static_cast<std::uint8_t>(std::lround(x + (y - x) * t)); };
    return {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b)};
}

// ---- design tokens used by the boards ----------------------------------------------------------------
namespace Token {
inline constexpr unsigned canvas = 0x1D1D1D, field = 0x212121, raised = 0x292929, hover = 0x333333, pressed = 0x3E3E3E;   // --color-browser-*; canvas = Surface::panel, field = the hollow (Surface::field)
inline constexpr unsigned text = 0xFFFFFF, secondary = 0xB3B3B3, danger = 0xFF7B6E, accent = 0xFFA98A;   // Nuit violette: the peach
inline constexpr float disabled = .32f, focus = .10f;                                                    // --opacity-browser-*
}

// ---- OKLab (CSS « in oklab » interpolation, hue moves) -----------------------------------------------
struct Lab { double L = 0, a = 0, b = 0; };
inline Lab ToLab(Rgb8 c) {
    namespace D = ProfileColor::Detail;
    const double r = D::ToLinear(c.r / 255.0), g = D::ToLinear(c.g / 255.0), b = D::ToLinear(c.b / 255.0);
    const double l = std::cbrt(.4122214708 * r + .5363325363 * g + .0514459929 * b), m = std::cbrt(.2119034982 * r + .6806995451 * g + .1073969566 * b), s = std::cbrt(.0883024619 * r + .2817188376 * g + .6299787005 * b);
    return {.2104542553 * l + .7936177850 * m - .0040720468 * s, 1.9779984951 * l - 2.4285922050 * m + .4505937099 * s, .0259040371 * l + .7827717662 * m - .8086757660 * s};
}
inline Rgb8 FromLab(Lab v) {
    const double l_ = v.L + .3963377774 * v.a + .2158037573 * v.b, m_ = v.L - .1055613458 * v.a - .0638541728 * v.b, s_ = v.L - .0894841775 * v.a - 1.2914855480 * v.b;
    const double l = l_ * l_ * l_, m = m_ * m_ * m_, s = s_ * s_ * s_;
    return ProfileColor::Detail::Pack({4.0767416621 * l - 3.3077115913 * m + .2309699292 * s, -1.2684380046 * l + 2.6097574011 * m - .3413193965 * s, -.0041960863 * l - .7034186147 * m + 1.7076147010 * s});
}
inline Rgb8 MixOklab(Rgb8 a, Rgb8 b, double t) { const Lab x = ToLab(a), y = ToLab(b); return FromLab({x.L + (y.L - x.L) * t, x.a + (y.a - x.a) * t, x.b + (y.b - x.b) * t}); }

// ---- Colours the boards derive from the profile --------------------------------------------------------
// The boards are drawn for the sample profile: hue 200°, intensity 88 %.
inline constexpr int BoardHue = 200;
inline constexpr float BoardChroma = .88f * ProfileColor::MaxChroma;
inline bool IsNeutral(const Profiles::Profile& p) { return p.neutral || p.intensity <= 0; }
inline bool IsBoardColour(const Profiles::Profile& p) { return !IsNeutral(p) && p.hue == BoardHue && std::fabs(p.intensity - BoardChroma) < .0006f; }
// Identity colour (selected icon, ticks, check): the profile ink, #00D1DA on the boards.
inline Rgb8 Ink(const Profiles::Profile& p) { return IsNeutral(p) ? ProfileColor::Neutral() : ProfileColor::Ink(p.hue, p.intensity); }
// Filled controls of the boards (« Continuer », checkbox, annotation frame): #0099A0 = OKLCH L .62 at the
// profile's hue and chroma (the boards' own accent, lighter than the chrome's AccentFill).
inline Rgb8 Accent(const Profiles::Profile& p) {
    if (IsNeutral(p)) return ProfileColor::NeutralFill();
    if (IsBoardColour(p)) return FromHex(0x0099A0);
    namespace D = ProfileColor::Detail;
    const double h = D::NormalizeHue(p.hue), c = D::ClampChroma(p.intensity);
    return D::Pack(D::FromOklch(.62, D::FitChroma(.62, c, h), h));
}
// A colour of the boards (drawn at 200° / 88 %) moved to the profile's hue and intensity, lightness kept.
inline Rgb8 Rehue(unsigned paper, const Profiles::Profile& p) {
    if (IsBoardColour(p)) return FromHex(paper);
    namespace D = ProfileColor::Detail;
    const Lab v = ToLab(FromHex(paper));
    const double c = std::sqrt(v.a * v.a + v.b * v.b);
    double h = std::atan2(v.b, v.a) * 180 / D::Pi + (p.hue - BoardHue);
    h = std::fmod(std::fmod(h, 360.0) + 360.0, 360.0);
    const double k = IsNeutral(p) ? 0 : std::min(1.0, D::ClampChroma(p.intensity) / BoardChroma);
    const double L = std::clamp(v.L, 0.0, 1.0);
    return D::Pack(D::FromOklch(L, D::FitChroma(L, c * k, h), h));
}
// « Intensité » track end: #00E1EA on the boards (OKLCH L .827, the hue's largest chroma).
inline Rgb8 IntensityEnd(const Profiles::Profile& p) {
    if (p.hue == BoardHue) return FromHex(0x00E1EA);
    namespace D = ProfileColor::Detail; const double h = D::NormalizeHue(p.hue);
    return D::Pack(D::FromOklch(.827, D::FitChroma(.827, ProfileColor::MaxChroma, h), h));
}
inline int IntensityPercent(const Profiles::Profile& p) { return IsNeutral(p) ? 0 : static_cast<int>(std::lround(std::clamp(p.intensity, 0.f, ProfileColor::MaxChroma) / ProfileColor::MaxChroma * 100)); }
inline void SetIntensityPercent(Profiles::Profile& p, int percent) { percent = std::clamp(percent, 0, 100); p.intensity = percent / 100.f * ProfileColor::MaxChroma; p.neutral = percent == 0; }

// ---- Text: Inter Display, CSS line boxes, weights 400 / 500 / 600 -----------------------------------
struct Font { float size = 14, line = 20; int weight = 400; float tracking = 0; bool serif = false; };   // tracking in DIP (em × size)
// Where the web engine that drew the boards puts the baseline in a line box: Inter's ascent and descent rounded
// to whole pixels, the leading split in two, the result on a whole pixel (half up). 14/20 gives 16, 32/38 gives
// 31, 16/16 gives 14 — one pixel lower than the unrounded CSS formula for most of the boards' sizes
// (measured against the design screenshots).
inline float Baseline(Font f) {
    const float ascent = std::round(.96875f * f.size), descent = std::round(.2412f * f.size);
    return std::floor(ascent + (f.line - ascent - descent) / 2 + .5f);
}
// QC Fenêtres 23: the first-run window drawn smaller than its boards (a small screen) keeps its text at 12 DIP at
// least: the smallest size, in the boards' units, that any text takes (0: none). A text under it grows to it, its line
// box and tracking with it. Set by src/onboarding.h for its own drawing only (TextFloorScope).
inline float& TextFloor() { static float floor = 0; return floor; }
struct TextFloorScope { float was; explicit TextFloorScope(float f) : was(TextFloor()) { TextFloor() = f; } ~TextFloorScope() { TextFloor() = was; } };
inline Font Floored(Font f) { const float floor = TextFloor(); if (floor > 0 && f.size > 0 && f.size < floor) { const float g = floor / f.size; f.size = floor; f.line *= g; f.tracking *= g; } return f; }
inline IDWriteTextLayout* MakeLayout(Chrome& c, const std::wstring& text, float width, Font f, bool wrap, DWRITE_TEXT_ALIGNMENT align, bool trim) {
    auto* write = c.WriteFactory(); if (!write || text.empty()) return nullptr;
    f = Floored(f);
    IDWriteTextFormat* format = nullptr;
    if (FAILED(write->CreateTextFormat(f.serif ? L"Instrument Serif" : L"Geist", c.FontCollection(), static_cast<DWRITE_FONT_WEIGHT>(f.weight), DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, f.size, L"fr-FR", &format))) return nullptr;
    format->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
    format->SetTextAlignment(align);
    format->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, f.line, Baseline(f));
    IDWriteTextLayout* layout = nullptr;
    write->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()), format, std::max(1.f, width), 4096, &layout); format->Release();
    if (!layout) return nullptr;
    IDWriteTextLayout1* l1 = nullptr;
    if (f.tracking != 0 && SUCCEEDED(layout->QueryInterface(__uuidof(IDWriteTextLayout1), reinterpret_cast<void**>(&l1)))) { l1->SetCharacterSpacing(0, f.tracking, 0, {0, static_cast<UINT32>(text.size())}); l1->Release(); }   // CSS letter-spacing: after each character
    if (trim && !wrap) { DWRITE_TRIMMING t{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0}; IDWriteInlineObject* ellipsis = nullptr; write->CreateEllipsisTrimmingSign(layout, &ellipsis); layout->SetTrimming(&t, ellipsis); if (ellipsis) ellipsis->Release(); }
    return layout;
}
// Width of one line as the boards lay it out: whole pixels, rounded up (every text node of the boards has an
// integer width — « Passer et naviguer » 115, « Commencer » 78 — and the boxes that hug them follow).
inline float Width(Chrome& c, const std::wstring& text, Font f) {
    auto* layout = MakeLayout(c, text, 8192, f, false, DWRITE_TEXT_ALIGNMENT_LEADING, false); if (!layout) return 0;
    DWRITE_TEXT_METRICS m{}; layout->GetMetrics(&m); layout->Release(); return std::ceil(m.widthIncludingTrailingWhitespace - .01f);
}
// `box.top` is the top of the first line box; one line unless `wrap`.
inline void Text(Chrome& c, const std::wstring& text, D2D1_RECT_F box, Font f, D2D1_COLOR_F color, DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING, bool wrap = false, bool trim = false) {
    auto* t = c.RenderTarget(); auto* b = c.SolidBrush(); if (!t || !b || text.empty() || color.a <= 0) return;
    auto* layout = MakeLayout(c, text, box.right - box.left, f, wrap, align, trim); if (!layout) return;
    b->SetColor(color); t->DrawTextLayout(D2D1::Point2F(box.left, box.top), layout, b, D2D1_DRAW_TEXT_OPTIONS_NONE); layout->Release();
}

// Runs of one text in their own colour (and weight): CSS « <span> »s. One layout, so every run starts at the exact
// advance of the previous one (kerning included). `weight` 0: the font's.
struct Span { std::wstring text; D2D1_COLOR_F color; int weight = 0; };
inline void Spans(Chrome& c, const std::vector<Span>& runs, D2D1_RECT_F box, Font f, DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING, bool wrap = false, bool trim = false) {
    auto* t = c.RenderTarget(); auto* b = c.SolidBrush(); if (!t || !b || runs.empty()) return;
    std::wstring all; for (const auto& r : runs) all += r.text;
    auto* layout = MakeLayout(c, all, box.right - box.left, f, wrap, align, trim); if (!layout) return;
    std::vector<ID2D1SolidColorBrush*> brushes; UINT32 at = 0;
    for (std::size_t i = 0; i < runs.size(); ++i) {
        const DWRITE_TEXT_RANGE range{at, static_cast<UINT32>(runs[i].text.size())}; at += range.length;
        if (runs[i].weight) layout->SetFontWeight(static_cast<DWRITE_FONT_WEIGHT>(runs[i].weight), range);
        if (i == 0) continue;
        ID2D1SolidColorBrush* own = nullptr;
        if (SUCCEEDED(t->CreateSolidColorBrush(runs[i].color, &own)) && own) { layout->SetDrawingEffect(own, range); brushes.push_back(own); }
    }
    b->SetColor(runs[0].color); t->DrawTextLayout(D2D1::Point2F(box.left, box.top), layout, b, D2D1_DRAW_TEXT_OPTIONS_NONE);
    for (auto* own : brushes) own->Release();
    layout->Release();
}
// Height of `text` wrapped in `width` (whole line boxes).
inline float WrappedHeight(Chrome& c, const std::wstring& text, float width, Font f) {
    auto* layout = MakeLayout(c, text, width, f, true, DWRITE_TEXT_ALIGNMENT_LEADING, false); if (!layout) return f.line;
    DWRITE_TEXT_METRICS m{}; layout->GetMetrics(&m); layout->Release(); f = Floored(f); return std::max(f.line, static_cast<float>(m.lineCount) * f.line);
}

// ---- Shapes ---------------------------------------------------------------------------------------------
inline void Fill(Chrome& c, D2D1_RECT_F r, float radius, D2D1_COLOR_F color) {
    auto* t = c.RenderTarget(); auto* b = c.SolidBrush(); if (!t || !b || color.a <= 0) return;
    b->SetColor(color); if (radius > 0) c.FillCorners(r, radius); else t->FillRectangle(r, b);   // Fae's corners (chrome.h: the leaf from 7 DIP)
}
// A box-sizing: border-box border (inside the rectangle).
inline void Border(Chrome& c, D2D1_RECT_F r, float radius, float width, D2D1_COLOR_F color) {
    auto* t = c.RenderTarget(); auto* b = c.SolidBrush(); if (!t || !b || color.a <= 0) return;
    const float h = width / 2; b->SetColor(color);
    if (radius > 0) c.StrokeCorners(r, radius, width); else t->DrawRectangle({r.left + h, r.top + h, r.right - h, r.bottom - h}, b, width);
}
struct Stop { float at; Rgb8 color; float alpha; };
// Linear gradient between two points, sRGB stops as given.
inline void Gradient(Chrome& c, D2D1_RECT_F r, float radius, D2D1_POINT_2F from, D2D1_POINT_2F to, const std::vector<Stop>& stops, float opacity = 1) {
    auto* t = c.RenderTarget(); if (!t || stops.empty() || opacity <= 0) return;
    std::vector<D2D1_GRADIENT_STOP> s; for (const auto& x : stops) s.push_back({x.at, Col(x.color, x.alpha * opacity)});
    ID2D1GradientStopCollection* collection = nullptr; ID2D1LinearGradientBrush* brush = nullptr;
    if (SUCCEEDED(t->CreateGradientStopCollection(s.data(), static_cast<UINT32>(s.size()), &collection)) && SUCCEEDED(t->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(from, to), collection, &brush))) {
        if (radius > 0) t->FillRoundedRectangle(D2D1::RoundedRect(r, radius, radius), brush); else t->FillRectangle(r, brush);
    }
    if (brush) brush->Release();
    if (collection) collection->Release();
}
// CSS « linear-gradient(in oklab …) » between opaque stops: sRGB sub-stops sampled along the OKLab line.
inline std::vector<Stop> OklabStops(const std::vector<std::pair<float, Rgb8>>& stops, int steps = 6) {
    std::vector<Stop> out;
    for (std::size_t i = 0; i + 1 < stops.size(); ++i)
        for (int k = 0; k < steps; ++k) { const float u = k / static_cast<float>(steps); out.push_back({stops[i].first + (stops[i + 1].first - stops[i].first) * u, MixOklab(stops[i].second, stops[i + 1].second, u), 1}); }
    if (!stops.empty()) out.push_back({stops.back().first, stops.back().second, 1});
    return out;
}
inline void DrawBitmap(ID2D1RenderTarget* t, ID2D1Bitmap* bitmap, D2D1_RECT_F to, float opacity, const D2D1_RECT_F* from = nullptr) {
    if (!t || !bitmap || opacity <= 0) return;
    ID2D1DeviceContext* dc = nullptr;
    if (SUCCEEDED(t->QueryInterface(__uuidof(ID2D1DeviceContext), reinterpret_cast<void**>(&dc))) && dc) { dc->DrawBitmap(bitmap, &to, opacity, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC, from); dc->Release(); }
    else t->DrawBitmap(bitmap, to, opacity, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, from);
}

// ---- Glyphs (path data from the boards; device independent geometry, cached per factory) ---------------
namespace Path {
// Stroked, 24 view box, stroke 1.8 round.
inline constexpr char chevron[] = "fae:bas";
inline constexpr char close[] = "fae:croix";
inline constexpr char check[] = "fae:ok";
// Filled.
inline constexpr char user[] = "fae:profil";   // view box 4 61.6 128 128
inline constexpr char cloudDown[] = "fae:tele";   // 128
inline constexpr char checkBold[] = "fae:ok";   // 256
inline constexpr char warning[] = "fae:alerte";   // 256
inline constexpr char info[] = "fae:info";   // 112
inline constexpr char plus[] = "fae:plus";   // 256
inline constexpr char shield[] = "fae:bouclier";   // 256
inline constexpr char arrowUp[] = "M208.49,120.49a12,12,0,0,1-17,0L140,69V216a12,12,0,0,1-24,0V69L64.49,120.49a12,12,0,0,1-17-17l72-72a12,12,0,0,1,17,0l72,72A12,12,0,0,1,208.49,120.49Z";   // 256
inline constexpr char claude[] = "M3.979 13.968l3.898-2.188 0.066-0.19-0.066-0.105h-0.191l-0.652-0.041-2.228-0.06-1.931-0.08-1.872-0.1-0.472-0.101-0.441-0.582 0.045-0.291 0.397-0.266 0.567 0.051 1.254 0.085 1.882 0.131 1.364 0.079 2.022 0.211h0.322l0.045-0.13-0.11-0.081-0.086-0.079L5.846 8.91l-2.108-1.394-1.104-0.804-0.597-0.406-0.301-0.381-0.13-0.833 0.541-0.597 0.728 0.502 0.186 0.501 0.738 0.567 1.575 1.219 2.057 1.515 0.301 0.251 0.12-0.085 0.015-0.061-0.135-0.225-1.119-2.023-1.195-2.056-0.531-0.853-0.141-0.512c-0.05-0.211-0.085-0.386-0.085-0.602L5.279 0.893 5.62 0.783l0.823 0.11 0.346 0.301 0.512 1.169 0.828 1.842 1.284 2.503 0.377 0.743 0.2 0.688 0.075 0.211h0.131v-0.121l0.106-1.41 0.195-1.731 0.19-2.228 0.066-0.628 0.311-0.752 0.617-0.406 0.482 0.231 0.396 0.567-0.552 0.366-0.235 1.53-0.462 2.398-0.301 1.606h0.175l0.201-0.201 0.813-1.078 1.364-1.706 0.602-0.677 0.702-0.748 0.452-0.356h0.852l0.628 0.933-0.281 0.964-0.879 1.114-0.727 0.942-1.044 1.405-0.653 1.124 0.061 0.091 0.156-0.016 2.357-0.501 1.275-0.231 1.52-0.261 0.687 0.321 0.753 0.327-0.271 0.666-1.626 0.402-1.906 0.381-2.84 0.672-0.351 0.026 0.402 0.05 1.279 0.12 0.547 0.03h1.339l2.495 0.186 0.652 0.431 0.391 0.528-0.653 0.401-1.003 0.512-1.354-0.321-3.161-0.753-1.084-0.271h-0.15v0.09l0.903 0.884 1.655 1.495 2.072 1.926 0.105 0.477-0.266 0.376-0.281-0.041-1.82-1.369-0.703-0.617-1.591-1.339h-0.106v0.14l0.367 0.538 1.937 2.909 0.1 0.893-0.14 0.291-0.502 0.176-0.552-0.101-1.134-1.591L11.967 15.623l-0.944-1.605-0.114 0.065-0.558 5.995-0.26 0.306-0.602 0.23-0.503-0.38-0.266-0.618 0.267-1.219 0.321-1.591 0.261-1.264 0.236-1.57 0.14-0.522-0.01-0.035-0.116 0.015-1.183 1.626-1.802 2.433-1.425 1.526-0.341 0.136-0.592-0.307 0.055-0.547 0.332-0.486 1.972-2.51 1.189-1.554 0.767-0.899-0.005-0.13h-0.045l-5.237 3.401-0.934 0.12-0.401-0.376 0.05-0.617 0.192-0.201 1.575-1.083Z";   // view box 0.667 1.6 18.666 18.666
inline constexpr char cross[] = "M16 4 V12 M16 20 V28 M4 16 H12 M20 16 H28";   // 32, stroked
}
class Glyphs {
    std::map<const char*, ID2D1PathGeometry*> paths_; ID2D1Factory* factory_ = nullptr; ID2D1StrokeStyle* round_ = nullptr;
    ID2D1PathGeometry* Get(Chrome& c, const char* d) {
        if (c.Factory() != factory_) { Clear(); factory_ = c.Factory(); }
        if (!factory_) return nullptr;
        auto& g = paths_[d]; if (!g) g = PopupKit::ParsePath(factory_, d);
        return g;
    }
public:
    // Fae's own icons (« fae:croix »), drawn as shapes: sharp at any scale (the picture of the browser is magnified).
    static bool Own(Chrome& c, const char* d, D2D1_RECT_F box, D2D1_COLOR_F color) {
        const auto* icon = FaeIcons::OfKey(d); if (!icon) return false;
        if (c.RenderTarget() && c.SolidBrush() && color.a > 0) FaeIcons::Draw(c.RenderTarget(), c.Factory(), c.SolidBrush(), *icon, box, box.right - box.left, color);
        return true;
    }
    ~Glyphs() { Clear(); }
    void Clear() { for (auto& p : paths_) if (p.second) p.second->Release(); paths_.clear(); if (round_) { round_->Release(); round_ = nullptr; } factory_ = nullptr; }
    // `d` in a square view box (origin vx, vy, side) mapped onto `box`.
    void Fill(Chrome& c, const char* d, D2D1_RECT_F box, float side, D2D1_COLOR_F color, float vx = 0, float vy = 0) {
        if (Own(c, d, box, color)) return;
        auto* t = c.RenderTarget(); auto* b = c.SolidBrush(); auto* g = Get(c, d); if (!t || !b || !g || color.a <= 0) return;
        const float k = (box.right - box.left) / side; D2D1_MATRIX_3X2_F base; t->GetTransform(&base);
        t->SetTransform(D2D1::Matrix3x2F::Translation(-vx, -vy) * D2D1::Matrix3x2F::Scale(k, k) * D2D1::Matrix3x2F::Translation(box.left, box.top) * base);
        b->SetColor(color); t->FillGeometry(g, b); t->SetTransform(base);
    }
    // Round caps and joins; `width` in view box units.
    void Stroke(Chrome& c, const char* d, D2D1_RECT_F box, float side, float width, D2D1_COLOR_F color) {
        if (Own(c, d, box, color)) return;
        auto* t = c.RenderTarget(); auto* b = c.SolidBrush(); auto* g = Get(c, d); if (!t || !b || !g || color.a <= 0) return;
        if (!round_) factory_->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND), nullptr, 0, &round_);
        const float k = (box.right - box.left) / side; D2D1_MATRIX_3X2_F base; t->GetTransform(&base);
        t->SetTransform(D2D1::Matrix3x2F::Scale(k, k) * D2D1::Matrix3x2F::Translation(box.left, box.top) * base);
        b->SetColor(color); t->DrawGeometry(g, b, width, round_); t->SetTransform(base);
    }
};

// CSS « filter: blur(4px); opacity: .2 » on a row of bars: one soft pass over all of them (the blur is
// linear, so the sum of blurred bars is the blur of the sum). Without the effect: the bars, fainter.
inline void BlurredBars(Chrome& c, const std::vector<D2D1_RECT_F>& bars, float radius, D2D1_COLOR_F color, float deviation) {
    auto* t = c.RenderTarget(); auto* b = c.SolidBrush(); if (!t || !b || bars.empty() || color.a <= 0) return;
    D2D1_RECT_F all = bars.front(); for (const auto& r : bars) { all.left = std::min(all.left, r.left); all.top = std::min(all.top, r.top); all.right = std::max(all.right, r.right); all.bottom = std::max(all.bottom, r.bottom); }
    const float pad = std::ceil(deviation * 3) + 1, w = all.right - all.left + 2 * pad, h = all.bottom - all.top + 2 * pad;
    static const CLSID gaussian = {0x1feb6d69, 0x2fe6, 0x4ac9, {0x8c, 0x58, 0x1d, 0x7f, 0x93, 0xe7, 0xa6, 0xa5}};
    ID2D1DeviceContext* dc = nullptr; ID2D1Effect* blur = nullptr; ID2D1BitmapRenderTarget* layer = nullptr; bool done = false;
    if (SUCCEEDED(t->QueryInterface(__uuidof(ID2D1DeviceContext), reinterpret_cast<void**>(&dc))) && dc && SUCCEEDED(dc->CreateEffect(gaussian, &blur)) && blur && SUCCEEDED(t->CreateCompatibleRenderTarget(D2D1::SizeF(w, h), &layer)) && layer) {
        ID2D1SolidColorBrush* lb = nullptr; layer->BeginDraw(); layer->Clear(D2D1::ColorF(0, 0, 0, 0));
        if (SUCCEEDED(layer->CreateSolidColorBrush(color, &lb)) && lb) { for (const auto& r : bars) layer->FillRoundedRectangle(D2D1::RoundedRect({r.left - all.left + pad, r.top - all.top + pad, r.right - all.left + pad, r.bottom - all.top + pad}, radius, radius), lb); lb->Release(); }
        ID2D1Bitmap* bitmap = nullptr;
        if (SUCCEEDED(layer->EndDraw()) && SUCCEEDED(layer->GetBitmap(&bitmap)) && bitmap) {
            blur->SetInput(0, bitmap); const UINT32 soft = 0;
            blur->SetValue(0, D2D1_PROPERTY_TYPE_FLOAT, reinterpret_cast<const BYTE*>(&deviation), sizeof(deviation));
            blur->SetValue(2, D2D1_PROPERTY_TYPE_ENUM, reinterpret_cast<const BYTE*>(&soft), sizeof(soft));
            ID2D1Image* output = nullptr; blur->GetOutput(&output);
            if (output) { const D2D1_POINT_2F at{all.left - pad, all.top - pad}; dc->DrawImage(output, &at, nullptr, D2D1_INTERPOLATION_MODE_LINEAR, D2D1_COMPOSITE_MODE_SOURCE_OVER); output->Release(); done = true; }
            blur->SetInput(0, nullptr);
        }
        if (bitmap) bitmap->Release();
    }
    if (layer) layer->Release();
    if (blur) blur->Release();
    if (dc) dc->Release();
    if (!done) { b->SetColor(D2D1::ColorF(color.r, color.g, color.b, color.a * .35f)); for (const auto& r : bars) t->FillRoundedRectangle(D2D1::RoundedRect({r.left - 3, r.top - 3, r.right + 3, r.bottom + 3}, radius + 3, radius + 3), b); }
}

} // namespace OnboardingKit
} // namespace NativeChrome
