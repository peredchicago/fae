#pragma once
// The shapes every surface shares: a button, a switch, a slider, a field, a segmented control, a row, a panel's
// head. They only paint, in DIP, into the `Chrome` given; a surface keeps its own hit tests, focus and motion and hands
// over the values of the frame (`hover`, `press`: 0..1; `on`: 0..1 while it slides). Values: the mock-up's jetons.json.
//  menus, tiles, cells: src/context-menu.h; dialogs: src/modal.h; tips: src/tooltip.h; icons: src/fae-icons.h.
#include <algorithm>
#include <string>
#include "chrome.h"

namespace NativeChrome {
namespace Kit {
inline constexpr float buttonHeight = 34, buttonPad = 14, rowHeight = 34, rowPad = 10, rowGap = 12, fieldHeight = 34, fieldPad = 12;
inline constexpr float switchWidth = 38, switchHeight = 20, knobWidth = 16, knobHeight = 14, knobInset = 3;
inline constexpr float segmentHeight = 36, segmentPad = 3; inline constexpr Design::Radius::Corner segmentRadius{12};
inline constexpr float sliderTrack = 4, sliderKnob = 16;
inline constexpr float panelPad = 12, panelTitle = 32, panelTop = 14;
struct State { float hover = 0, press = 0; bool focus = false, disabled = false; };

inline D2D1_COLOR_F Between(float from, float to, float t) { const auto a = Design::ToneRgb(from), b = Design::ToneRgb(to); return D2D1::ColorF(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, 1); }
inline void Centred(Chrome& c, const std::wstring& text, D2D1_RECT_F box, D2D1_COLOR_F ink, bool medium, float size = 14) {
    const float w = c.TextWidth(text, size, medium), x = std::max(box.left + 4, (box.left + box.right - w) / 2); const auto old = c.ink;
    c.ink = {ink.r, ink.g, ink.b, 1}; c.Text(text, {x, box.top, std::min(box.right - 4, x + w + 1), box.bottom}, size, ink.a, false, medium); c.ink = old;
}
inline float ButtonWidth(Chrome& c, const std::wstring& text) { return std::ceil(c.TextWidth(text, 14, true)) + 2 * buttonPad; }
// `main`: the surface's one main action (the accent); else a quiet button, the frame's colour on the piece.
inline void Button(Chrome& c, D2D1_RECT_F box, const std::wstring& text, State s, bool main = false) {
    const auto accent = Design::Accent::StateColor(Design::Accent::Get(), s.hover, s.press);
    auto fill = main ? D2D1::ColorF(accent.r, accent.g, accent.b, 1) : s.press > 0 ? Between(Design::Surface::hover, Design::Surface::pressed, s.press) : Between(Design::Surface::raised, Design::Surface::hover, s.hover);
    D2D1_COLOR_F ink = main ? D2D1_COLOR_F(Design::Accent::OnFillA(Design::Accent::Get())) : D2D1_COLOR_F(Design::Tone(1));
    if (s.disabled) { fill.a *= .5f; ink.a = Design::Text::disabled; }
    c.FillBox(box, Design::Radius::button, fill); Centred(c, text, box, ink, true);
    if (s.focus) c.FocusRing({box.left - 3, box.top - 3, box.right + 3, box.bottom + 3}, Design::Radius::button + 3);
}
// `on` slides from 0 to 1; `box` is switchWidth x switchHeight.
inline void Switch(Chrome& c, D2D1_RECT_F box, float on, State s) {
    const auto off = Between(Design::Surface::pressed, Design::Surface::selected, s.hover); const long on_ = Design::Palette::Current().success; const D2D1_COLOR_F lit = on_ >= 0 ? D2D1_COLOR_F(Design::HexA(on_)) : D2D1_COLOR_F(Design::Lavender()), rest = Design::Tone(Design::Text::label), dark = Design::HexA(Design::Palette::onLavender);
    auto mix = [on](D2D1_COLOR_F a, D2D1_COLOR_F b) { return D2D1::ColorF(a.r + (b.r - a.r) * on, a.g + (b.g - a.g) * on, a.b + (b.b - a.b) * on, 1); };
    auto track = mix(off, lit), knob = mix(rest, dark); if (s.disabled) track.a = knob.a = .5f;
    c.SolidBrush()->SetColor(track); const float tr = Design::Radius::Of(10); c.FillRadii(box, tr, tr, tr, tr);
    const float x = box.left + knobInset + (box.right - box.left - 2 * knobInset - knobWidth) * std::clamp(on, 0.f, 1.f), y = (box.top + box.bottom - knobHeight) / 2;
    c.SolidBrush()->SetColor(knob); const float kr = Design::Radius::Of(7); c.FillRadii({x, y, x + knobWidth, y + knobHeight}, kr, kr, kr, kr);
    if (s.focus) c.FocusRing({box.left - 3, box.top - 3, box.right + 3, box.bottom + 3}, Design::Radius::Of(13));
}
// `value` 0..1 along `lane`; the knob stays whole inside it.
inline float SliderX(D2D1_RECT_F lane, float value) { return lane.left + sliderKnob / 2 + (lane.right - lane.left - sliderKnob) * std::clamp(value, 0.f, 1.f); }
inline float SliderValue(D2D1_RECT_F lane, float x) { return std::clamp((x - lane.left - sliderKnob / 2) / std::max(1.f, lane.right - lane.left - sliderKnob), 0.f, 1.f); }
// `full` < 1: the ordinary range ends there, at a notch; past it the lane is a thin line (a sound louder than its own).
inline void Slider(Chrome& c, D2D1_RECT_F lane, float value, State s, float full = 1) {
    const float x = SliderX(lane, value), y = (lane.top + lane.bottom) / 2, end = full < 1 ? SliderX(lane, full) : lane.right, thin = sliderTrack / 4; const D2D1_COLOR_F lit = s.disabled ? Design::Tone(1, Design::Text::disabled) : Design::Lavender();
    const auto track = [&](float to) { const float e = std::min(to, end); const float tr = Design::Radius::Of(2); c.FillRadii({lane.left, y - sliderTrack / 2, e, y + sliderTrack / 2}, tr, tr, tr, tr); if (to > end) c.RenderTarget()->FillRectangle({end, y - thin, to, y + thin}, c.SolidBrush()); };
    c.SolidBrush()->SetColor(Design::Tone(Design::Surface::pressed)); track(lane.right);
    c.SolidBrush()->SetColor(lit); track(x);
    if (full < 1) { c.SolidBrush()->SetColor(Design::Tone(1, Design::Text::label)); const float half = std::abs(x - end) > sliderKnob / 2 + 1 ? 7.f : 11.f; c.RenderTarget()->FillRectangle({end - 1, y - half, end + 1, y + half}, c.SolidBrush()); }   // the usual level: seen past a knob that stands on it
    c.SolidBrush()->SetColor(lit);
    const float kr = Design::Radius::Of(8); c.FillRadii({x - sliderKnob / 2, y - sliderKnob / 2, x + sliderKnob / 2, y + sliderKnob / 2}, kr, kr, kr, kr);
    if (s.focus) c.FocusRing({x - sliderKnob / 2 - 3, y - sliderKnob / 2 - 3, x + sliderKnob / 2 + 3, y + sliderKnob / 2 + 3}, Design::Radius::Of(11));
}
// The plate under a native EDIT (its background: Design::NativeGray(Design::Surface::field)); `edited`: it holds the caret.
inline void Field(Chrome& c, D2D1_RECT_F box, bool edited, bool wrong = false) {
    c.Round(box, Design::Radius::field, Design::Surface::field); if (const long neon = Design::Palette::Current().neon; neon >= 0) { c.SolidBrush()->SetColor(edited && !wrong ? D2D1_COLOR_F(Design::HexA(neon)) : D2D1_COLOR_F(Design::Tone(Design::Surface::line))); c.StrokeCorners(box, Design::Radius::field, 1); if (!wrong) return; } if (!edited && !wrong) return;
    c.SolidBrush()->SetColor(wrong ? D2D1::ColorF(Design::Danger::r, Design::Danger::g, Design::Danger::b, .7f) : D2D1_COLOR_F(Design::Lavender())); c.StrokeCorners(box, Design::Radius::field, 1);
}
inline D2D1_RECT_F SegmentBox(D2D1_RECT_F box, int count, int i) { const float w = (box.right - box.left - 2 * segmentPad) / std::max(1, count); return {box.left + segmentPad + w * i, box.top + segmentPad, box.left + segmentPad + w * (i + 1), box.bottom - segmentPad}; }
// The control's hollow, then each choice (Segment) in its SegmentBox.
inline void Segments(Chrome& c, D2D1_RECT_F box) { c.Round(box, segmentRadius, Design::Surface::field); }
inline void Segment(Chrome& c, D2D1_RECT_F box, const std::wstring& text, bool chosen, State s) {
    if (chosen) c.Round(box, Design::Radius::control, Design::Surface::selected);
    Centred(c, text, box, Design::Tone(1, chosen ? 1.f : Design::Text::label + (1 - Design::Text::label) * s.hover), false);
    if (s.focus) c.FocusRing(box, Design::Radius::control);
}
// A row's plate: nothing at rest.
inline void RowPlate(Chrome& c, D2D1_RECT_F box, State s, bool chosen = false) {
    const float h = std::max(s.hover, chosen ? 1.f : 0.f); if (h > 0) { const float to = chosen ? Design::Surface::selected : Design::Surface::hover; auto fill = Design::Tone(to); fill.a = h; c.FillBox(box, Design::Radius::control, fill); }
    if (s.focus) c.FocusRing(box, Design::Radius::control);
}
// A panel's head on its left: the serif title; a section's name (12, second ink).
inline void Title(Chrome& c, const std::wstring& text, float left, float top, float right) { c.PanelTitle(text, {left, top, right, top + panelTitle}); }
inline void Section(Chrome& c, const std::wstring& text, float left, float top, float right) { c.Text(text, {left, top, right, top + 16}, 12, Design::Text::label); }
}  // namespace Kit
}  // namespace NativeChrome
