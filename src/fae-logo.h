#pragma once
// Fae's logo, its ONE source: four wings, two tones each (a light rim on the upper pair, a coral shade on the lower one).
// Everything that shows the logo reads this file: the interface through Draw(), the pictures of assets/ and the app icon
// through tools/release/make_logo.py, which parses `Layers` and the scales below. tests/logo/run_tests.py fails when
// another drawing of it, or a former one, comes back.
// Never a single tint, never text over it, never cut: `mark` is the key a glyph slot passes to mean « the logo ».
#include "svg-path.h"
#include <algorithm>
#include <cstring>

namespace NativeChrome::FaeLogo {
// The key: a glyph path compared by address, so no glyph can be the logo by accident. The painters (Chrome::PathGlyph,
// PopupKit::GlyphCache, DialogKit::DrawGlyph) hand it to Draw(); it is not path data and never parsed.
inline constexpr char mark[] = "fae-logo";
inline bool Is(const char* d) { return d == mark; }

// One wing layer in the 256 box, right side; the left one is its mirror about x = 128. `y1`..`y2` and `x1`..`x2`: the
// gradient's axis; the same two colours: a flat fill.
struct Layer { const char* d; unsigned from, to; float x1, y1, x2, y2; };
inline constexpr Layer Layers[] = {
    {"M216 78A58.4 58.4 0 0 1 136 122A58.4 58.4 0 0 1 216 78Z", 0xFFE6CF, 0xFFE6CF, 0, 0, 0, 0},                 // upper wing: the light rim
    {"M136 122C150 92 176 82 216 78A58.4 58.4 0 0 1 136 122Z", 0xFFCBA7, 0xFFAE8A, 225, 50, 135, 150},           // upper wing: the body
    {"M186 192A46.5 46.5 0 0 1 134 138A46.5 46.5 0 0 1 186 192Z", 0xFFA588, 0xF98F78, 135, 135, 192, 215},       // lower wing: the body
    {"M134 138C144 162 160 178 186 192A46.5 46.5 0 0 1 134 138Z", 0xE9675F, 0xE9675F, 0, 0, 0, 0},               // lower wing: the coral shade
};
// The wings are drawn about (128, 133), brought to (128, 126); at small sizes they fill more of their box.
inline constexpr float centreX = 128, centreY = 133, placeY = 126, scale = 1.125f, smallScale = 1.24f, smallBelow = 48;   // smallBelow: DIP
// The app icon's tile (the icon only: the interface shows the wings alone).
inline constexpr unsigned tileTop = 0x4D3885, tileBottom = 0x2B1C4E;
inline constexpr float tileRadius = 59;

inline D2D1_COLOR_F Colour(unsigned c) { return D2D1::ColorF(c, 1.f); }
// The logo in a `size` DIP square centred in `box`, faded as a whole by `opacity`: its overlapping layers must not show
// through each other, so a fade goes through a layer of the target.
inline void Draw(ID2D1RenderTarget* t, ID2D1Factory* factory, D2D1_RECT_F box, float size, float opacity = 1) {
    if (!t || !factory || size <= 0 || opacity <= .002f) return;
    // Factory resources, kept for the life of the factory they came from.
    static ID2D1Factory* owner = nullptr; static ID2D1PathGeometry* shapes[std::size(Layers)] = {};
    if (owner != factory) {
        for (auto& s : shapes) { if (s) s->Release(); s = nullptr; }
        if (owner) owner->Release();
        owner = factory; owner->AddRef();
        for (std::size_t i = 0; i < std::size(Layers); ++i) shapes[i] = DialogKit::SvgGeometry(factory, Layers[i].d);
    }
    D2D1_MATRIX_3X2_F old; t->GetTransform(&old);
    const float k = size / 256, w = size < smallBelow ? smallScale : scale, x = (box.left + box.right - size) / 2, y = (box.top + box.bottom - size) / 2;
    const auto place = D2D1::Matrix3x2F::Translation(-centreX, -centreY) * D2D1::Matrix3x2F::Scale(w, w) * D2D1::Matrix3x2F::Translation(centreX, placeY)
                     * D2D1::Matrix3x2F::Scale(k, k) * D2D1::Matrix3x2F::Translation(x, y) * old;
    const auto mirror = D2D1::Matrix3x2F(-1, 0, 0, 1, 256, 0) * place;
    ID2D1Layer* fade = nullptr;
    if (opacity < 1 && SUCCEEDED(t->CreateLayer(nullptr, &fade)) && fade)
        t->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), opacity), fade);
    for (std::size_t i = 0; i < std::size(Layers); ++i) {
        const Layer& l = Layers[i]; if (!shapes[i]) continue;
        ID2D1Brush* ink = nullptr;
        if (l.from == l.to) { ID2D1SolidColorBrush* b = nullptr; t->CreateSolidColorBrush(Colour(l.from), &b); ink = b; }
        else {
            const D2D1_GRADIENT_STOP s[2] = {{0.f, Colour(l.from)}, {1.f, Colour(l.to)}};
            ID2D1GradientStopCollection* stops = nullptr; ID2D1LinearGradientBrush* b = nullptr;
            if (SUCCEEDED(t->CreateGradientStopCollection(s, 2, &stops)) && stops)
                t->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({l.x1, l.y1}, {l.x2, l.y2}), stops, &b);
            if (stops) stops->Release();
            ink = b;
        }
        if (!ink) continue;
        t->SetTransform(place); t->FillGeometry(shapes[i], ink);
        t->SetTransform(mirror); t->FillGeometry(shapes[i], ink);
        ink->Release();
    }
    if (fade) { t->PopLayer(); fade->Release(); }
    t->SetTransform(old);
}
// The app icon: the wings on their tile, which fills `box` (a square).
inline void DrawTile(ID2D1RenderTarget* t, ID2D1Factory* factory, D2D1_RECT_F box) {
    if (!t || !factory) return; const float size = box.right - box.left, r = size * tileRadius / 256;
    const D2D1_GRADIENT_STOP s[2] = {{0.f, Colour(tileTop)}, {1.f, Colour(tileBottom)}}; ID2D1GradientStopCollection* stops = nullptr; ID2D1LinearGradientBrush* b = nullptr;
    if (SUCCEEDED(t->CreateGradientStopCollection(s, 2, &stops)) && stops) t->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({0, box.top}, {0, box.bottom}), stops, &b);
    if (b) { t->FillRoundedRectangle(D2D1::RoundedRect(box, r, r), b); b->Release(); }
    if (stops) stops->Release();
    Draw(t, factory, box, size);
}
}  // namespace NativeChrome::FaeLogo
