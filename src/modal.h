#pragma once
#include "i18n.h"
// Modal dialog (artboards A1–A9) and the small
// drawing kit shared with origin-prompt.h and password-demo.h.
//
// API (final, adapted where design needed more):
//   NativeChrome::Modal::Dialog
//     bool Create(HINSTANCE, HWND owner, const std::wstring& root, Hooks{wake, choose, dismiss})
//     void Dispose()                                   // done({-1}) if still pending
//     bool Show(Spec, RECT area, std::function<void(const Result&)> done) // false if open
//     void Abort()                                     // done({-1}), then closes
//     void Finish(int button)                          // closes as if `button` were pressed
//     void SetBusy(bool, const std::wstring& label)    // A5 « Effacement… »: controls locked
//     void SetError(const std::wstring&)               // A5 failure line above the actions
//     void SetStatus(const Status&)                    // A8 status row (Rechercher → spinner…)
//     void Reposition(RECT area); bool Visible(); HWND Window(); HWND Scrim();
//     Motion::Wake NextWake(Motion::Time) const; void Frame(Motion::Time); void SetReducedMotion(bool)
//   Button ids: CancelButton (0), AcceptButton (1) — every preset's accepting action is
//   AcceptButton; -1 = cancelled/aborted (Échap without a cancel button, Abort, owner gone).
//   A button with `closes = false` keeps the dialog open and calls Spec::onButton(id)
//   (A5 hold-then-busy flow, A8 « Rechercher »); the host ends it with Finish(id).
//
// Window model. Two owned popups of `owner`, both shadowless (NativeUI::ConfigurePopup):
//   * the scrim: the frame's darkest colour at 72 %, WS_EX_LAYERED alpha, covering the page area
//     (Scope::Page: alert/confirm/prompt/beforeunload — tabs and address stay usable) or the
//     owner's whole client area (Scope::Window: browser dialogs). It swallows pointer input,
//     so the covered surface cannot be used while the dialog is open; the host keeps its
//     keyboard accelerators off while Visible() (focus lives in the dialog anyway).
//   * the panel: the piece, its corners and edge by Windows, 400 DIP
//     (min 320), padding 20 (14 for a popover), stack gap 16; the buttons share the width when their words fit. Page dialogs sit 16 DIP under the
//     top of the page area, centred horizontally; browser dialogs are centred in the window.
// No nested modal loop: Show returns at once, `done` runs exactly once.
// Keyboard: Échap = cancel button (or -1), Entrée = default button unless it is destructive
// (Role::Danger) or disabled, Tab/Maj+Tab cycle every stop, Espace activates. Focus starts on
// the safe action (design A1) and is restored to what had it before Show.
// Motion: 150 ms opacity (+4 DIP rise) in, 120 ms opacity out; reduced motion: opacity only.
// Hover/press 120/150 ms (Motion::State), pointer-down feedback immediate.
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <commctrl.h>
#include <d2d1.h>
#include <dwrite.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "chrome.h"
#include "native-ui.h"
#include "accessibility.h"
#include "context-menu.h"
#include "site-request.h"
#include "fae-kit.h"
#include "tooltip.h"   // QA Adresse 19: the whole label of a button cut with « … »

namespace NativeChrome {
// ---------------------------------------------------------------------------------------
// Drawing kit shared by the dialog, the origin prompts and the password demo.
namespace DialogKit {
// design values (A1 « Modale — composant, boutons et états », exported with get_jsx).
namespace Board {
inline constexpr float width = 400, minWidth = 320, padding = 20, popoverPadding = 14, gap = 16, radius = 8;
inline constexpr float border = 0x14 / 255.f;              // #FFFFFF14
inline constexpr float scrim = 0xB8 / 255.f;                // the frame's darkest colour, 72 %
inline constexpr float pageTop = 16;                        // page dialogs: 16 DIP under the page top
inline constexpr float button = 34, buttonPad = 14, buttonMin = 64, buttonGap = 8, actionsTop = 4; inline float &buttonRadius = Design::Radius::button;
inline constexpr float field = 34, fieldPad = 12; inline float &rowRadius = Design::Radius::control; inline float &fieldRadius = Design::Radius::field;
inline constexpr float dangerFill = 0x14 / 255.f; // danger 8 %
inline constexpr float check = 16, checkGlyph = 12, checkRing = 0x4D / 255.f, checkRingHover = 0x80 / 255.f; inline constexpr Design::Radius::Corner checkRadius{4};
inline constexpr float disabled = .32f, optionRow = 44;             // a line that a switch sets (A5)
inline constexpr float secondaryText = 1, quietText = Design::Text::label, body = Design::Text::label, muted = Design::Text::muted, origin = Design::Text::label, link = 1;
inline constexpr float dangerPlate = 0x24 / 255.f, dangerHover = 0x33 / 255.f, dangerPressed = 0x42 / 255.f;
inline constexpr unsigned long dangerLift = 0xFF9489;   // primary hover / press: Design::Accent::StatesOf (from the fill on screen)
inline constexpr float badge = 24, badgePad = 8, badgeTint = .16f;          // « Concept futur » chip (split tint)
inline constexpr float enterMs = 150, exitMs = 120, enterRise = 4;
inline constexpr int messageLines = 12;                                     // A2: scroll after 12 lines
inline constexpr int accountRows = 7;                                       // B05: a longer account list scrolls (fewer rows when the window is short, never under 3)
}
inline D2D1_COLOR_F Rgb(unsigned long rgb, float a = 1) { return Design::ToneHex(rgb, a); }   // neutral greys on the night ramp
inline D2D1_COLOR_F White(float a) { return Design::Tone(1, a); }
inline D2D1_COLOR_F Gray(float v, float a = 1) { return Design::Tone(v, a); }
inline D2D1_COLOR_F Danger(float a = 1) { return D2D1::ColorF(Design::Danger::r, Design::Danger::g, Design::Danger::b, a); }
// The hollow of a field, a list or a note; a hairline; the keyboard's focus; what is switched on or chosen.
inline D2D1_COLOR_F Hollow() { return Gray(Design::Surface::field); }
inline D2D1_COLOR_F Rule() { return Gray(Design::Surface::line); }
inline D2D1_COLOR_F Focus() { return Design::Lavender(); }
inline D2D1_COLOR_F AccentColor(float a = 1) { const auto c = Design::Accent::Get(); return D2D1::ColorF(c.r, c.g, c.b, a); }
inline D2D1_COLOR_F Mix(D2D1_COLOR_F a, D2D1_COLOR_F b, float t) { t = std::clamp(t, 0.f, 1.f); return D2D1::ColorF(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t); }
// A colour at alpha `a` over the opaque canvas, as an opaque colour (EDIT backgrounds).
inline COLORREF OverCanvas(D2D1_COLOR_F c, float a) {
    const float k = Design::Surface::panel;
    auto ch = [&](float v) { return static_cast<int>(std::lround((k + (v - k) * a) * 255)); };
    return RGB(ch(c.r), ch(c.g), ch(c.b));
}
inline bool Inside(D2D1_RECT_F r, float x, float y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }

// Phosphor glyphs exactly as exported from the design (viewBox 0 0 256 256 unless noted).
namespace Glyph {
inline constexpr const char* check = "fae:ok";
inline constexpr const char* warning = "fae:cerclebang";
inline constexpr const char* caretDown = "fae:bas";
inline constexpr const char* caretRight = "fae:droite";
inline constexpr const char* close = "fae:croix";
inline constexpr const char* download = SiteRequest::Path::download;
// assets/icons/detail-pause.svg (Phosphor « pause », bold): a paused download's info line (QA 16/12 Téléchargements 2).
inline constexpr const char* pause = "fae:pause";
inline constexpr const char* checkCircle = "fae:cercleok";
}

// SvgGeometry (SVG path data to a Direct2D geometry) lives in svg-path.h, shared with the toolbar.

// Text styles straight from the design (size/line-height in px = DIP, tracking in em).
struct Style { float size = 14, line = 20; bool medium = false; float trackingEm = 0; bool tabular = false; bool semibold = false; bool serif = false; };   // semibold: 600 (« À propos » B title); serif: Instrument Serif (titles)
namespace Type {
inline constexpr Style title{24, 30, false, 0, false, false, true};   // titles: Instrument Serif
inline constexpr Style cardTitle{14, 20, true};
inline constexpr Style body{14, 20}, detail{14, 18}, message{14, 21}, field{14, 20};
inline constexpr Style origin{14, 20, true, -.01f}, button{14, 18, true, -.01f}, badge{14, 18, true};
inline constexpr Style tabular{14, 20, false, 0, true}, detailTabular{14, 18, false, 0, true};
}

// Shared Direct2D/DirectWrite helpers bound to a component's Chrome.
class Kit {
    Chrome* chrome_ = nullptr;
    std::map<const char*, ID2D1PathGeometry*> glyphs_;
    ID2D1PathGeometry* spinner_ = nullptr;
    float ascent_ = .96875f, descent_ = .2421875f, underline_ = -.1f; bool metrics_ = false;
    void Metrics() {
        if (metrics_ || !chrome_ || !chrome_->FontCollection()) return;
        metrics_ = true; UINT32 index = 0; BOOL found = FALSE;
        if (FAILED(chrome_->FontCollection()->FindFamilyName(L"Geist", &index, &found)) || !found) return;
        IDWriteFontFamily* family = nullptr; IDWriteFont* font = nullptr;
        if (SUCCEEDED(chrome_->FontCollection()->GetFontFamily(index, &family)) && SUCCEEDED(family->GetFirstMatchingFont(DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STRETCH_NORMAL, DWRITE_FONT_STYLE_NORMAL, &font))) {
            DWRITE_FONT_METRICS m{}; font->GetMetrics(&m);
            if (m.designUnitsPerEm) { ascent_ = static_cast<float>(m.ascent) / m.designUnitsPerEm; descent_ = static_cast<float>(m.descent) / m.designUnitsPerEm; underline_ = static_cast<float>(m.underlinePosition) / m.designUnitsPerEm; }
        }
        if (font) font->Release(); if (family) family->Release();
    }
public:
    ~Kit() { Release(); }
    void Bind(Chrome* chrome) { chrome_ = chrome; }
    void Release() { for (auto& g : glyphs_) if (g.second) g.second->Release(); glyphs_.clear(); if (spinner_) spinner_->Release(); spinner_ = nullptr; }
    ID2D1RenderTarget* Target() const { return chrome_ ? chrome_->RenderTarget() : nullptr; }
    ID2D1SolidColorBrush* Brush() const { return chrome_ ? chrome_->SolidBrush() : nullptr; }
    // Caller releases. `wrap` = width-bound multi-line (overflowWrap anywhere), else one trimmed line.
    IDWriteTextLayout* Layout(const std::wstring& text, Style s, float width, bool wrap) {
        if (!chrome_ || !chrome_->WriteFactory() || !chrome_->FontCollection()) return nullptr;
        Metrics();
        IDWriteTextFormat* format = nullptr; IDWriteTextLayout* layout = nullptr;
        if (FAILED(chrome_->WriteFactory()->CreateTextFormat(s.serif ? L"Instrument Serif" : L"Geist", chrome_->FontCollection(), s.semibold ? DWRITE_FONT_WEIGHT_SEMI_BOLD : s.medium ? DWRITE_FONT_WEIGHT_MEDIUM : DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, s.size, L"fr-FR", &format))) return nullptr;
        format->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_EMERGENCY_BREAK : DWRITE_WORD_WRAPPING_NO_WRAP);
        // CSS line box: the content area (ascent+descent) centred in `line`.
        format->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, s.line, (s.line - (ascent_ + descent_) * s.size) / 2 + ascent_ * s.size);
        const HRESULT hr = chrome_->WriteFactory()->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()), format, std::max(1.f, width), 100000.f, &layout);
        format->Release(); if (FAILED(hr)) return nullptr;
        const DWRITE_TEXT_RANGE all{0, static_cast<UINT32>(text.size())};
        if (s.trackingEm != 0) { IDWriteTextLayout1* l1 = nullptr; if (SUCCEEDED(layout->QueryInterface(__uuidof(IDWriteTextLayout1), reinterpret_cast<void**>(&l1)))) { l1->SetCharacterSpacing(s.trackingEm * s.size, 0, 0, all); l1->Release(); } }
        IDWriteTypography* typo = nullptr;
        if (SUCCEEDED(chrome_->WriteFactory()->CreateTypography(&typo))) {
                        if (s.tabular) typo->AddFontFeature({DWRITE_FONT_FEATURE_TAG_TABULAR_FIGURES, 1});
            layout->SetTypography(typo, all); typo->Release();
        }
        if (!wrap) {
            DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0}; IDWriteInlineObject* ellipsis = nullptr;
            chrome_->WriteFactory()->CreateEllipsisTrimmingSign(layout, &ellipsis); layout->SetTrimming(&trim, ellipsis); if (ellipsis) ellipsis->Release();
        }
        return layout;
    }
    float Width(const std::wstring& text, Style s) {
        auto* l = Layout(text, s, 100000, false); if (!l) return 0;
        DWRITE_TEXT_METRICS m{}; l->GetMetrics(&m); l->Release(); return std::ceil(m.widthIncludingTrailingWhitespace);
    }
    float Height(const std::wstring& text, Style s, float width) {
        if (text.empty()) return 0;
        auto* l = Layout(text, s, width, true); if (!l) return s.line;
        DWRITE_TEXT_METRICS m{}; l->GetMetrics(&m); l->Release(); return std::max(s.line, std::round(m.lineCount * s.line));
    }
    // Draws `text` with its top at `top` (line boxes of s.line). `clip` limits the ink.
    void Text(const std::wstring& text, Style s, float left, float top, float width, D2D1_COLOR_F color, bool wrap = false, const D2D1_RECT_F* clip = nullptr) {
        auto* t = Target(); auto* b = Brush(); if (!t || !b || text.empty()) return;
        auto* l = Layout(text, s, width, wrap); if (!l) return;
        if (clip) t->PushAxisAlignedClip(*clip, D2D1_ANTIALIAS_MODE_ALIASED);
        b->SetColor(color); t->DrawTextLayout(D2D1::Point2F(left, top), l, b, D2D1_DRAW_TEXT_OPTIONS_NONE);
        if (clip) t->PopAxisAlignedClip();
        l->Release();
    }
    void Fill(D2D1_RECT_F r, float radius, D2D1_COLOR_F c) { auto* t = Target(); auto* b = Brush(); if (!t || !b) return; b->SetColor(c); if (radius > 0) chrome_->FillCorners(r, radius); else t->FillRectangle(r, b); }
    // 1 px inset outline (box-shadow 0 0 0 1px inset), in device pixels at any DPI.
    void Ring(D2D1_RECT_F r, float radius, D2D1_COLOR_F c) {
        auto* t = Target(); auto* b = Brush(); if (!t || !b) return;
        const float px = Pixel(); b->SetColor(c);
        chrome_->StrokeCorners(r, radius, px);
    }
    float Pixel() const { auto* t = Target(); if (!t) return 1; return t->GetSize().width / std::max(1.f, static_cast<float>(t->GetPixelSize().width)); }
    // Baseline of a `s` line box whose top is `top` (the CSS line box of Text), and the font's underline offset under it
    // (OpenType: the top of the underline, from the baseline; « text-underline-position: from-font »).
    float Baseline(Style s, float top) { Metrics(); return top + (s.line - (ascent_ + descent_) * s.size) / 2 + ascent_ * s.size; }
    float UnderlineTop(Style s, float top) { return Baseline(s, top) - underline_ * s.size; }
    void DrawGlyph(const char* d, D2D1_RECT_F box, float size, D2D1_COLOR_F color, float viewMin = 0, float viewSize = 256, float viewMinY = 0) {
        auto* t = Target(); auto* b = Brush(); if (!t || !b || !chrome_ || !chrome_->Factory()) return;
        if (FaeLogo::Is(d)) { FaeLogo::Draw(t, chrome_->Factory(), box, size, color.a); return; }
        if (const auto* icon = FaeIcons::OfKey(d)) { chrome_->TintedIcon(icon->name, box, size, color); return; }
        auto& g = glyphs_[d]; if (!g) g = SvgGeometry(chrome_->Factory(), d); if (!g) return;
        D2D1_MATRIX_3X2_F old; t->GetTransform(&old);
        const float k = size / viewSize, x = (box.left + box.right - size) / 2, y = (box.top + box.bottom - size) / 2;
        t->SetTransform(D2D1::Matrix3x2F::Translation(-viewMin, -viewMinY) * D2D1::Matrix3x2F::Scale(k, k) * D2D1::Matrix3x2F::Translation(x, y) * old);
        b->SetColor(color); t->FillGeometry(g, b); t->SetTransform(old);
    }
    // One SVG layer of a multi-colour icon (Modal::Spec::hero): path data in a `view`-sized box drawn `size` at (left, top),
    // filled solid (top == bottom or y1 == y2) or with a vertical gradient from y1 (top colour) to y2 (bottom colour),
    // in the path's own coordinates (SVG gradientUnits="userSpaceOnUse").
    void DrawLayer(const char* d, float left, float top, float size, float view, D2D1_COLOR_F topColor, D2D1_COLOR_F bottomColor, float y1, float y2) {
        auto* t = Target(); auto* b = Brush(); if (!t || !b || !d || !chrome_ || !chrome_->Factory()) return;
        auto& g = glyphs_[d]; if (!g) g = SvgGeometry(chrome_->Factory(), d); if (!g) return;
        D2D1_MATRIX_3X2_F old; t->GetTransform(&old);
        const float k = size / view;
        t->SetTransform(D2D1::Matrix3x2F::Scale(k, k) * D2D1::Matrix3x2F::Translation(left, top) * old);
        const bool solid = y1 == y2 || (topColor.r == bottomColor.r && topColor.g == bottomColor.g && topColor.b == bottomColor.b && topColor.a == bottomColor.a);
        ID2D1GradientStopCollection* stops = nullptr; ID2D1LinearGradientBrush* gradient = nullptr;
        if (!solid) {
            const D2D1_GRADIENT_STOP s[2] = {{0.f, topColor}, {1.f, bottomColor}};
            if (SUCCEEDED(t->CreateGradientStopCollection(s, 2, &stops)) && stops)
                t->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({0, y1}, {0, y2}), stops, &gradient);
        }
        if (gradient) t->FillGeometry(g, gradient); else { b->SetColor(topColor); t->FillGeometry(g, b); }
        if (gradient) gradient->Release();
        if (stops) stops->Release();
        t->SetTransform(old);
    }
    // 16 px radio (B08 certificate rows): 1.5 px ring, filled 8 px dot when selected; `opacity` dims disabled rows.
    void Radio(D2D1_RECT_F box, bool on, float opacity) {
        auto* t = Target(); auto* b = Brush(); if (!t || !b) return;
        const float cx = (box.left + box.right) / 2, cy = (box.top + box.bottom) / 2;
        D2D1_COLOR_F ring = on ? D2D1_COLOR_F(Design::Lavender(opacity)) : White(.45f * opacity); b->SetColor(ring); t->DrawEllipse(D2D1::Ellipse({cx, cy}, 7.f, 7.f), b, 1.5f);
        if (on) { b->SetColor(ring); t->FillEllipse(D2D1::Ellipse({cx, cy}, 4.f, 4.f), b); }
    }
    // design 16 px spinner: r 6.5 track #FFFFFF26, quarter arc #FFFFFFB3, 1.5 px, round caps.
    void Spinner(D2D1_RECT_F box, float turn, D2D1_COLOR_F arc = White(0xB3 / 255.f)) {   // `arc`: « À propos » B draws it in the profile ink
        auto* t = Target(); auto* b = Brush(); if (!t || !b || !chrome_ || !chrome_->Factory()) return;
        const float cx = (box.left + box.right) / 2, cy = (box.top + box.bottom) / 2;
        b->SetColor(White(0x26 / 255.f)); t->DrawEllipse(D2D1::Ellipse({cx, cy}, 6.5f, 6.5f), b, 1.5f);
        if (!spinner_) {
            if (SUCCEEDED(chrome_->Factory()->CreatePathGeometry(&spinner_))) {
                ID2D1GeometrySink* s = nullptr;
                if (SUCCEEDED(spinner_->Open(&s))) { s->BeginFigure({0, -6.5f}, D2D1_FIGURE_BEGIN_HOLLOW); s->AddArc(D2D1::ArcSegment({6.5f, 0}, {6.5f, 6.5f}, 0, D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL)); s->EndFigure(D2D1_FIGURE_END_OPEN); s->Close(); s->Release(); }
            }
        }
        if (!spinner_) return;
        ID2D1StrokeStyle* round = nullptr; chrome_->Factory()->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND), nullptr, 0, &round);
        D2D1_MATRIX_3X2_F old; t->GetTransform(&old);
        t->SetTransform(D2D1::Matrix3x2F::Rotation(turn * 360.f) * D2D1::Matrix3x2F::Translation(cx, cy) * old);
        b->SetColor(arc); t->DrawGeometry(spinner_, b, 1.5f, round); t->SetTransform(old);
        if (round) round->Release();
    }
    // Dialog buttons (A1 « Boutons de dialogue »): role, hover/press 0..1, focus, disabled.
    enum class Tone { Primary, Secondary, Danger, Quiet };
    // `room` > 0: the label is cut with « … » to that width (a capped button, QA Adresse 19); 0: the whole label.
    void Button(D2D1_RECT_F r, const std::wstring& label, Tone tone, float hover, float press, bool focus, bool disabled, float room = 0) {
        auto* t = Target(); if (!t) return;
        if (disabled) hover = press = 0;
        D2D1_COLOR_F fill{}, ink = White(1);
        switch (tone) {
        case Tone::Primary: { const auto c = Design::Accent::StateColor(Design::Accent::Get(), hover, press); fill = D2D1::ColorF(c.r, c.g, c.b, 1); ink = Design::Accent::OnFillA(Design::Accent::Get()); break; }   // the main action, peach; dark ink
        case Tone::Secondary: fill = Mix(Mix(Gray(Design::Surface::raised), Gray(Design::Surface::hover), hover), Gray(Design::Surface::pressed), press); break;
        case Tone::Danger: fill = Danger(Board::dangerPlate + (Board::dangerHover - Board::dangerPlate) * hover + (Board::dangerPressed - Board::dangerHover) * press); ink = Mix(Danger(), Rgb(Board::dangerLift), std::max(hover, press)); break;
        case Tone::Quiet: fill = Gray(Design::Surface::hover, hover); fill = Mix(fill, Gray(Design::Surface::pressed), press); ink = White(focus ? 1 : Board::quietText + (1 - Board::quietText) * std::max(hover, press)); break;
        }
        ID2D1Layer* layer = nullptr;
        if (disabled && SUCCEEDED(t->CreateLayer(nullptr, &layer))) t->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), .5f), layer);
        if (fill.a > 0) Fill(r, Board::buttonRadius, fill);
        const float w = room > 0 ? std::min(Width(label, Type::button), room) : Width(label, Type::button);
        Text(label, Type::button, (r.left + r.right - w) / 2, (r.top + r.bottom - Type::button.line) / 2, room > 0 ? w : w + 2, ink);
        if (layer) { t->PopLayer(); layer->Release(); }
        if (focus && !disabled) FocusFrame(r, Board::buttonRadius);
    }
    // The keyboard's focus, 3 outside a filled control (Kit::Button, src/fae-kit.h).
    void FocusFrame(D2D1_RECT_F r, float radius) { if (chrome_) chrome_->FocusRing({r.left - 3, r.top - 3, r.right + 3, r.bottom + 3}, radius + 3); }
    void Switch(D2D1_RECT_F row, float on, float hover) { if (chrome_) NativeChrome::Kit::Switch(*chrome_, SwitchBox(row), on, {hover}); }
    static D2D1_RECT_F SwitchBox(D2D1_RECT_F row) { const float y = (row.top + row.bottom - NativeChrome::Kit::switchHeight) / 2; return {row.right - NativeChrome::Kit::switchWidth, y, row.right, y + NativeChrome::Kit::switchHeight}; }
    float ButtonWidth(const std::wstring& label) { return std::max(Board::buttonMin, Width(label, Type::button) + 2 * Board::buttonPad); }
    // Check box: a ring, lavender once ticked (Fae's « on »).
    void CheckBox(D2D1_RECT_F box, bool checked, float hover) {
        if (checked) { Fill(box, Board::checkRadius, Design::Lavender()); DrawGlyph(DialogKit::Glyph::check, box, Board::checkGlyph, Rgb(Design::Palette::onLavender)); }
        else Ring(box, Board::checkRadius, White(Board::checkRing + (Board::checkRingHover - Board::checkRing) * hover));
    }
    // « Démonstration » chip, badge: split tint 16 %, 24 px, 14/18 Medium.
    float BadgeWidth(const std::wstring& label) { return Width(label, Type::badge) + 2 * Board::badgePad; }
    void Badge(float left, float top, const std::wstring& label) {
        const float w = BadgeWidth(label);
        Fill({left, top, left + w, top + Board::badge}, Design::Radius::control, AccentColor(Board::badgeTint));
        Text(label, Type::badge, left + Board::badgePad, top + (Board::badge - Type::badge.line) / 2, w, White(1));
    }
};

// Native EDIT for a dialog field: Inter Display 16, colours from the field state (fill 8 %,
// hover 12 %, invalid danger 8 %), accent caret, placeholder drawn when empty, ES_PASSWORD.
struct EditField {
    HWND edit = nullptr; HBRUSH brush = nullptr; COLORREF color = 0; std::wstring placeholder; bool password = false;
    NativeUI::AccentCaret caret;
    void Destroy() { if (edit && IsWindow(edit)) DestroyWindow(edit); edit = nullptr; if (brush) DeleteObject(brush); brush = nullptr; }
    void SetColor(COLORREF c) { if (brush && c == color) return; if (brush) DeleteObject(brush); brush = CreateSolidBrush(c); color = c; if (edit) InvalidateRect(edit, nullptr, FALSE); }
    std::wstring Text() const { if (!edit) return {}; const int n = GetWindowTextLengthW(edit); std::wstring s(static_cast<size_t>(n) + 1, L'\0'); GetWindowTextW(edit, s.data(), n + 1); s.resize(static_cast<size_t>(n)); return s; }
    // Best effort for secrets: overwrite the EDIT buffer before clearing it.
    void Wipe() { if (!edit) return; const int n = GetWindowTextLengthW(edit); if (n > 0) { std::wstring fill(static_cast<size_t>(n), L'\x2022'); SetWindowTextW(edit, fill.c_str()); } SetWindowTextW(edit, L""); }
};
// The placeholder, drawn into the field's composed image while it is empty (NativeUI::EditBuffer:
// the field is recomposed when it becomes empty or stops being empty; no repaint per keystroke).
inline void DrawPlaceholder(const EditField& f, HWND h, HDC dc, const RECT& client) {
    if (f.placeholder.empty() || GetWindowTextLengthW(h) != 0) return;
    RECT rc = client;
    HFONT font = reinterpret_cast<HFONT>(SendMessageW(h, WM_GETFONT, 0, 0)); auto old = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT); SetTextColor(dc, NativeUI::AccentCaret::Mix(f.color, NativeUI::EditText(), .5f)); // #FFFFFF80
    DrawTextW(dc, f.placeholder.c_str(), -1, &rc, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(dc, old);
}
} // namespace DialogKit

// ---------------------------------------------------------------------------------------
// Glyphs of the origin popovers (B01–B08), design exports, viewBox 0 0 256 256.
namespace DialogKit { namespace Glyph {
inline constexpr const char* camera = SiteRequest::Path::camera;
inline constexpr const char* microphone = SiteRequest::Path::microphone;
inline constexpr const char* position = SiteRequest::Path::position;
inline constexpr const char* bell = SiteRequest::Path::bell;
inline constexpr const char* clipboard = SiteRequest::Path::clipboard;
inline constexpr const char* storage = SiteRequest::Path::storage;
inline constexpr const char* info = SiteRequest::Path::info;
inline constexpr const char* lockOpen = "fae:cadenasouvert";
inline constexpr const char* external = "fae:ouvrir";
inline constexpr const char* triangle = "fae:alerte";
inline constexpr const char* file = SiteRequest::Path::file;
inline constexpr const char* key = "fae:cle";
inline constexpr const char* eye = "fae:oeil";
// Not exported grid (MIDI, screen, certificate, generic): closest Phosphor shapes drawn from the same set.
inline constexpr const char* screen = SiteRequest::Path::screen;
inline constexpr const char* tabs = SiteRequest::Path::tabs;   // QA Fenêtres 18 « Onglets » row
// #121 screen-share confirmation row: Phosphor « monitor » (bold), exported verbatim.
inline constexpr const char* monitor = "fae:ecran";
}}

namespace Modal {
namespace P = DialogKit::Board;
enum class Kind { Generic, Alert, Confirm, Prompt, BeforeUnload, ClearData, CloseWindow, OpenManyTabs, DeleteBookmarks, About, Private, Origin, Passwords, ReleaseNotes, EnginePasswords };
enum class Role { Primary, Secondary, Danger, Quiet };
// Page: scrim on `area`, 16 DIP under its top. Window: scrim on the owner's client area,
// centred. Anchor: no scrim, attached under the toolbar (src/attached.h) below Spec::anchor (light dismiss).
// Corner (« Nouveautés », user request 2026-11-16): bottom-right of the owner's client area (14 DIP from its right and
// bottom edges, like the update toast's bottom-left inset), no scrim, never dismissed by a click elsewhere.
enum class Scope { Page, Window, Anchor, Corner };
inline constexpr int CancelButton = 0, AcceptButton = 1;
inline constexpr int PrivateClearDataButton = 2;                        // A9 « Effacer les données… »
inline constexpr int AboutLicenses = 102, AboutCopy = 103;              // « À propos »
struct Button {
    int id = CancelButton; std::wstring label; Role role = Role::Secondary;
    bool isDefault = false, isCancel = false, disabled = false, initialFocus = false;
    bool closes = true;            // false: Spec::onButton(id), the dialog stays open
    bool leading = false;          // placed at the start of the row (B04 « Jamais pour ce site »)
    float maxWidth = 0;            // > 0: at most this wide (DIP) and never past the row's other buttons; the label ends in « … »
                                   // and its tooltip gives it whole (QA Adresse 19, Designer 17/12: « Ouvrir Microsoft Teams », 240)
    std::wstring automationId;
};
struct Field {
    std::wstring label, value, placeholder, error; bool password = false, required = false, reveal = false;
    std::wstring automationId; int maxLength = 4096;
};
struct Check { std::wstring label, detail; bool value = false, disabled = false; };
struct Select {
    std::wstring label; std::vector<std::wstring> options; int index = 0;
    std::function<std::vector<std::wstring>(int)> details;   // new check details for an option (A5 counts)
    std::function<std::vector<Check>(int)> checks;           // or the whole check list for an option (availability per import source)
    // Optional, per option (import sources): a decorative logo (else the `icons` glyph), a second line in the list,
    // and options shown but not selectable (they say why on their second line).
    std::vector<std::shared_ptr<const FaviconImage>> images; std::vector<std::wstring> icons, descriptions; std::vector<bool> disabled;
    bool Enabled(int i) const { return i >= 0 && i < static_cast<int>(options.size()) && !(i < static_cast<int>(disabled.size()) && disabled[static_cast<size_t>(i)]); }
};
enum class StatusIcon { None, Check, Download, Warning, Busy };
struct Status { StatusIcon icon = StatusIcon::None; std::wstring title, detail; Button button; bool hasButton = false; };
struct Info { std::wstring text, trailing; const char* glyph = nullptr; };   // A6 download row (glyph: null = download)
struct Link { int id = 0; std::wstring label; std::wstring automationId; };   // a 32 DIP row « label  › » (A10 popups)
struct Notice { const char* glyph = nullptr; std::wstring text; bool boxed = false; }; // B06 lock box / info line
// B01/B02 request rows. `toggle` (B02 « Clic sur la puce »): -1 none, 1 on, 0 off. A toggle
// only ever switches off from here (revoking); an off toggle is inert, re-granting needs the site
// to ask again. Its row calls Spec::onButton(Dialog::RowHit(i)) and the dialog stays open.
// `note` (#121 screen-share confirmation, the owner's final retouch): a description right
// under the row (no gap), on the label's column (36), 14/20 regular at 50 %, wrapping; the row block grows with it.
// `sentence` (QA Fenêtres 24 / 18, « état du site », Designer's design values): a line under the label inside the row
// (padding 6, label 16/20, 2 gap, 14/18 at 50 % wrapping before the state), the state 14/20 at 50 % on the right.
struct Row { const char* glyph = nullptr; std::wstring label, trailing; int toggle = -1; std::wstring detail, note, sentence; };
// B03 fill list: `masked` is the password as dots (tracked 0.08em) unless `plain`;
// a plain second line (certificate issuer) is ordinary 14 px secondary text, tracking 0.
struct Account { std::wstring user, masked; bool plain = false, disabled = false; };   // disabled: shown at 32 %, not selectable (expired certificate)
struct DangerCard { std::wstring title, subtitle, text; bool shown = false; };       // B07
// B08 screen share picker (Démonstration): categories in a segmented control, the
// sources of the current one as thumbnails drawn locally from `art` (fictitious content,
// never a capture). Selecting only marks a source; the accept button stays disabled until one is.
struct Source { std::wstring title; int category = 0, art = 0; };
struct SourcePicker {
    std::vector<std::wstring> categories; std::vector<Source> items; int category = 0, selected = -1;
    std::wstring empty = TR(share_no_source);
    bool shown = false; int acceptId = 1;   // Modal::AcceptButton
};
// « Nouveautés » release notes (Mini, Full opened; src/release-notes.h).
// Sections are a heading (20 DIP glyph + 16/20 Medium) and items (16 DIP bullet + 16/20 regular,
// balanced wrapping). `collapsed`: the Mini (fixed 218 DIP, clipped, bottom fade with « Voir tout »,
// which expands in place to the Full view, height to content). Fae's logo sits left of the title.
// Full view (catch-up of several versions): at most 480 DIP high; past that the body scrolls under the
// head with a 48 DIP fade at the bottom and a thin bar shown only while scrolling. `subtitle` (« Depuis la version
// 0.3.646 »): under the title, in the Full view only, with the head then fixed above its own rule.
struct NoteSection { bool fixed = false; std::wstring title; std::vector<std::wstring> items; };
struct Notes {
    std::vector<NoteSection> sections; std::wstring showAll, spoken, subtitle; bool collapsed = false;
    bool Shown() const { return !sections.empty(); }
};
namespace NotesBoard {
inline constexpr float width = 343, pad = 17 /* padding 16 inside the 1 px border (border-box) */, gap = 16, row = 20, logo = 20, indent = 26 /* 20 + gap 6 */;
inline constexpr float itemGap = 6, bullet = 16, miniHeight = 218, footer = 128, footerSolid = .5598f, footerInset = .2f;
inline constexpr float closeTop = 11.8f, closeRight = 11.4f, close = 24;   // absolute 10.8 / 10.4 in the padding box
inline constexpr float border = 0x0D / 255.f, rule = .10f /* #DDDDDD at --opacity-browser-focus */;
inline constexpr float title = .9f * .9f /* #FFFFFFE6, opacity .9 */, heading = .9f /* #FFFFFFE6 */, item = .5f * .9f /* 50 %, opacity .9 */, glyph = .5f;
inline constexpr DialogKit::Style titleStyle{16, 20, true, -.01f, true}, headingStyle{16, 20, true, .01f, true}, itemStyle{16, 20, false, .01f, true};
// « rattrapage de plusieurs versions »: max height 480; head = title row, gap 4, subtitle 13/18 Regular white 50 %
// indented 26, gap 4, 12, gap 4, the rule; body padding 16 / bottom 40 when it scrolls; fade 48
// (#171717 transparent to opaque); bar 3 wide #3A3A3A radius 2, 4 from the right, from 84 in the padding box.
inline constexpr DialogKit::Style subtitleStyle{13, 18, false, 0, true};
inline constexpr float subtitle = .5f, fullMax = 480, headGap = 4, subtitleSpace = 12, scrollBottom = 40, fade = 48;
inline constexpr float bar = 3, barRight = 4, barRadius = 1.5f;   // its track starts 5 under the head (84 in the padding box)
inline constexpr unsigned barInk = 0x3A3A3A;
inline constexpr int barHoldMs = 700, barFadeMs = 200;   // not in the design: shown while scrolling, then a short fade
// QC Téléchargements N4 (« Voir tout » grows the card without a jump): the update card's no-bounce spring (response 0.3 s,
// damping 1, about 441 ms) for the height and the body's descent; 120 ms fades (button out at the click, subtitle in,
// the 128 footer fade to the 48 one and the thin bar at the arrival). Reduced motion: the height at once, fades kept.
inline constexpr float growResponse = .3f;
inline constexpr int growFadeMs = 120;
// design SVG exports, verbatim (viewBox origin and size beside each).
inline constexpr const char* added = "M80 60.5A67.5 67.5 0 1 0 147.5 128 67.575 67.575 0 0 0 80 60.5Zm0 120a52.5 52.5 0 1 1 52.5-52.5A52.556 52.556 0 0 1 80 180.5Zm32.5-52.5a7.5 7.5 0 0 1-7.5 7.5H87.5v17.5a7.5 7.5 0 0 1-15 0V135.5H55a7.5 7.5 0 0 1 0-15h17.5V103a7.5 7.5 0 0 1 15 0v17.5h17.5A7.5 7.5 0 0 1 112.5 128Z";   // 1.6 49.704 160
inline constexpr const char* fixed = "M110.306 59.694a7.5 7.5 0 0 1 0 10.625l-35 35a7.5 7.5 0 0 1-10.625 0l-15-15a7.5 7.5 0 1 1 10.625-10.625L70 89.375l29.694-29.7A7.5 7.5 0 0 1 110.306 59.694ZM147.5 80A67.5 67.5 0 1 1 80 12.5 67.575 67.575 0 0 1 147.5 80Zm-15 0a52.5 52.5 0 1 0-52.5 52.5A52.556 52.556 90 0 0 132.5 80Z";   // 0 0 160
inline constexpr const char* plus = "fae:plus";   // 0 0 128
inline constexpr const char* check = "fae:ok";   // 0 0 128
}
struct Spec {
    Kind kind = Kind::Generic; Scope scope = Scope::Window;
    std::wstring automationId, title, subtitle, body, origin /* « exemple.com indique » */, message /* page text */, footnote;
    std::shared_ptr<const FaviconImage> favicon;               // page dialogs: the site icon (else a neutral glyph)
    bool logoTile = false;                                     // « À propos »: Fae's icon (112) above a centred head
    bool closeButton = false;
    const char* headGlyph = nullptr;                           // 16 DIP glyph left of the title (B02)
    const char* tileGlyph = nullptr;                           // 32 DIP raised tile left of the title (B06 app)
    float width = 0, padding = 0, gap = 0;                     // 0: design defaults (400 / 16 / 16)
    RECT anchor{}; bool anchorRight = false;                   // Scope::Anchor
    // #121 « Page qui ne répond plus »: a multi-colour icon on its own row above the head, its SVG
    // layers verbatim (viewBox 0 0 heroView, drawn heroSize), each a solid fill or a vertical gradient (userSpaceOnUse
    // y1..y2, top colour -> bottom colour).
    struct HeroLayer { const char* d = nullptr; unsigned long top = 0, bottom = 0; float y1 = 0, y2 = 0; };
    std::vector<HeroLayer> hero; float heroSize = 32, heroView = 24;
    // Scope::Page variants (#121 frozen page): the veil's opacity (0: the A1 40 %), its bottom corners
    // rounded like the page area, and the window centred in the owner's client area instead of 16 under the page top.
    float scrimAlpha = 0, scrimBottomRadius = 0; bool centerInOwner = false;
    std::vector<Field> fields;
    std::wstring checkLabel; bool checkValue = false, originCheck = false; // single row check (A2/A6; B0x style)
    // A6 420 (comment c-npdt3g): key caps after the body (padding-left 4,
    // gap 4; cap #FFFFFF0F radius 4, padding 2/6, 14/16 tabular at 50 %).
    std::vector<std::wstring> bodyKeys; 
    // B06 (user override): the check row shares the head's lanes — box centred in the
    // 32 DIP tile lane, label on the description's left edge, same 14/18 regular role, 70 % white.
    bool checkInHeadLane = false;
    std::vector<Check> checks;                                 // detailed list (A5)
    Select select; bool hasSelect = false;
    std::vector<Notice> notices; std::vector<Row> rows; std::vector<Info> infos;
    std::wstring infosMore;                                    // « + 2 autres » under the info lines (#FFFFFF80)
    Status status; bool hasStatus = false;
    std::vector<Link> links;                                   // links close with done(link.id)
    std::wstring accountsTitle; std::vector<Account> accounts; std::wstring manageLabel; int manageId = -1; // B03
    std::wstring accountsHint;   // QC Réglages 22: a line 4 under accountsTitle (14/18 regular, 50 %, same lane, wraps), e.g. B05's empty list
    DangerCard danger;
    SourcePicker sources;
    bool accountsNavigate = false;                             // B05: account rows call onButton(Dialog::AccountHit(i)) and stay open
    // B08 certificate (E1): rows are radios. A click/arrow/Espace only selects; the AcceptButton
    // (« Envoyer ») stays disabled until a valid row is selected and alone transmits the choice.
    bool accountsSelect = false; int accountSelected = -1;
    std::vector<Button> buttons; bool stretchButtons = false;   // stretch: equal widths even when a label is cut
    bool actionsUnderRows = false;                             // QA Fenêtres 24 / 18 (« état du site »): the buttons right under the rows, left-aligned, before the links
    // QA Fenêtres 18 (scene 2): addresses listed under the rows, indented 32 (the row
    // text's column), 28 high, padding 4, radius 4, 14/18 at 70 % on one line ending « … », the external-link glyph 14 at
    // 50 % 6 after it. Each calls onButton(Dialog::AddressHit(i)) and the dialog stays open. `columnGap` (>= 0): the
    // gap between the rows, this list and actionsUnderRows buttons (else the dialog's gap); stretchButtons with
    // actionsUnderRows: the buttons share the column's whole width.
    std::vector<std::wstring> addresses; float columnGap = -1;
    bool demo = false;                                         // badge « Démonstration »
    // Review F3/V5: no button acts before the dialog has been shown, still and in a foreground window, for
    // `armMs` (credential prompts: 500). A page cannot make a click or Entrée land on it by surprise.
    int armMs = 0;
    std::function<std::wstring(const std::vector<std::wstring>&)> validate; // inline error or ""
    std::function<void(int)> onButton;                         // buttons with closes = false
    std::function<void()> onShown;                             // after Show really put the dialog on screen (not when queued)
    bool activate = true;                                      // false (Scope::Corner only): shown without taking focus or activation
    Notes notes;                                               // « Nouveautés » (Kind::ReleaseNotes)
    // Input that opened the dialog. Focus always lands on the initial control (Entrée / Échap work);
    // only the RING depends on it: Keyboard shows it at once, Pointer hides it until Tab / arrows /
    // Espace, Host asks Hooks::keyboard (the host's last chrome input). Page-originated requests
    // (permissions, JavaScript dialogs) say Pointer: the page's own input is not visible to us.
    enum class Modality { Host, Pointer, Keyboard } modality = Modality::Host;
};
struct Result { int button = -1; std::vector<std::wstring> values; bool checked = false; std::vector<bool> checks; int select = -1; };

// The select's list: the shared native menu (rows, region-rounded and
// shadowless), dropped under the field with the right edges aligned, the current option checked
// and, from the keyboard, highlighted. Returns the chosen index, -1 when dismissed.
// Second line of an account row: password dots keep the design's 0.08em; any other text is not tracked.
inline DialogKit::Style AccountHintStyle(const Account& a) { return {14, 16, false, a.plain ? 0.f : .08f}; }

inline std::vector<ContextMenu::Item> SelectItems(const Select& select) {
    std::vector<ContextMenu::Item> items;
    const auto& options = select.options;
    for (size_t i = 0; i < options.size(); ++i) {
        std::wstring label; for (wchar_t c : options[i]) { label += c; if (c == L'&') label += L'&'; }   // no mnemonics
        auto item = ContextMenu::Command(static_cast<int>(i) + 1, std::move(label), L"", select.Enabled(static_cast<int>(i)), static_cast<int>(i) == select.index);
        if (i < select.images.size()) item.image = select.images[i];
        if (i < select.icons.size()) item.icon = select.icons[i];
        if (i < select.descriptions.size()) item.description = select.descriptions[i];
        items.push_back(std::move(item));
    }
    return items;
}
inline int ChooseFromMenu(ContextMenu::Menu& menu, const Select& select, RECT anchor, bool keyboard, bool reduced) {
    const int id = menu.Track(SelectItems(select), {anchor.right, anchor.bottom}, &anchor, keyboard, reduced, true, true);
    return id > 0 && id <= static_cast<int>(select.options.size()) && select.Enabled(id - 1) ? id - 1 : -1;
}

class Dialog {
public:
    struct Hooks {
        std::function<void()> wake;   // ask the host clock for a frame (NextWake changed)
        // Native list for the Période select (B07 « Plus d'options »): chosen index or -1. Hosts with a
        // shared ContextMenu::Menu pass ChooseFromMenu on it; without a hook the dialog opens its own
        // (same shadowless menu). Choosing only changes the value: it never triggers the action.
        std::function<int(const Select&, RECT anchorScreen, bool keyboard)> choose;
        std::function<void()> dismiss;   // with `choose` / `menu`: end that list now (the dialog closed while it was open)
        // Command list (B07 « Plus d'options »): chosen id, 0 when dismissed. Hosts pass their shared
        // ContextMenu::Menu; without it the dialog opens its own (same shadowless menu).
        std::function<int(const std::vector<ContextMenu::Item>&, RECT anchorScreen, bool keyboard)> menu;
        std::function<bool()> keyboard;   // Spec::Modality::Host: was the host's last input the keyboard?
    };
    // Focus/hit ids (stable; exposed for tests and UIA).
    static int ButtonHit(size_t i) { return 1000 + static_cast<int>(i); }
    static int CheckHit(size_t i) { return 2000 + static_cast<int>(i); }
    static constexpr int SimpleCheckHit = 2999, SelectHit = 3000, StatusHit = 5000, CloseHit = 6000, ManageHit = 6100;
    static int LinkHit(size_t i) { return 4000 + static_cast<int>(i); }
    static int AccountHit(size_t i) { return 6200 + static_cast<int>(i); }
    static int RevealHit(size_t i) { return 6900 + static_cast<int>(i); }
    static int FieldStop(size_t i) { return 7000 + static_cast<int>(i); }
    static int RowHit(size_t i) { return 9000 + static_cast<int>(i); }
    static bool IsRow(int hit) { return hit >= 9000 && hit < 9100; }
    static int AddressHit(size_t i) { return 9100 + static_cast<int>(i); }
    static bool IsAddress(int hit) { return hit >= 9100 && hit < 9200; }
    static int CategoryHit(size_t i) { return 8000 + static_cast<int>(i); }
    static int SourceHit(size_t i) { return 8100 + static_cast<int>(i); }   // index into Spec::sources.items
    static bool IsCategory(int hit) { return hit >= 8000 && hit < 8100; }
    static bool IsSource(int hit) { return hit >= 8100 && hit < 8900; }
    static constexpr int NotesExpandHit = 6150;                     // « Voir tout » (Mini)
    static constexpr long long NoteTextKey = 9500;                   // UIA text nodes of the notes (not hits)
private:
    using Kit = DialogKit::Kit;
    enum class B { Badge, Hero, Head, Message, Select, Segments, Sources, Checks, Field, Notice, Rows, Addresses, Info, InfoMore, Status, Links, Check, Accounts, Danger, Error, Actions, NoteHead, NoteRule, NoteText, NoteSubtitle, NoteHeadRule };
    struct Block { B type; size_t index; D2D1_RECT_F r; };
    struct Box { int hit = 0; D2D1_RECT_F r{}; };
    HWND hwnd_ = nullptr, scrim_ = nullptr, owner_ = nullptr, restore_ = nullptr; HINSTANCE instance_ = nullptr;
    int scrimRadius_ = 0; SIZE scrimSize_{};   // the veil's current rounded region (Spec::scrimBottomRadius)
    Chrome chrome_; Kit kit_; Motion::State motion_; Hooks hooks_; Accessibility::Bridge uia_; Tooltip::Tools tips_;
    Chrome* pc_ = &chrome_;   // paint target (the window, or an offscreen bitmap for RenderForTest)
    std::wstring root_;
    Spec spec_; std::function<void(const Result&)> done_; RECT area_{};
    std::unique_ptr<ContextMenu::Menu> menu_;   // the select's list when no Hooks::choose
    unsigned generation_ = 0;                   // bumped by Show/Update: a list answer for an older spec is dropped
    bool hostMenu_ = false;                     // the open list belongs to the host (Hooks::choose / menu)
    std::vector<DialogKit::EditField> edits_; std::vector<bool> revealed_; HFONT font_ = nullptr;
    std::vector<Block> blocks_; std::vector<Box> boxes_; std::vector<float> fieldTops_;
    float width_ = P::width, height_ = 0;
    float messageHeight_ = 0, messageFull_ = 0, scroll_ = 0; int messageLines_ = P::messageLines;
    // The account rows' viewport (B05 with many saved passwords): at most accountRows_ rows shown, the rest scrolls.
    int accountRows_ = P::accountRows; float accountsScroll_ = 0; D2D1_RECT_F accountsView_{};
    bool open_ = false, opening_ = false /* no key moved the focus yet */, closing_ = false, keyboard_ = true, busy_ = false, submitted_ = false, reduced_ = false, choosing_ = false;
    std::wstring busyLabel_, error_, fieldError_;
    int hover_ = 0, pressed_ = 0, focus_ = 0;
    float thumbScale_ = 1; int sourceColumns_ = 2;   // B08 grid: shrinks thumbnails before overflowing
    Motion::Tween fade_; Motion::Time spinStart_{};
    // QA Fenêtres 24 / 18 (after « Ne plus bloquer » / « Toujours autoriser »): Morph() keeps the
    // frame before the change and its height; the new content fades in over it and the height follows, both 120 ms
    // ease-out (the popovers' state change), the top fixed. Reduced motion: opacity only, the height at once.
    ID2D1Bitmap* morphFrom_ = nullptr; float morphHeight_ = 0; Motion::Tween morph_;
    static constexpr int morphMs = 120;
    float MorphMix(Motion::Time now) const { return morphFrom_ ? morph_.Value(now) : 1.f; }
    int MorphHeight(int to) const { if (!morphFrom_ || reduced_) return to; const float k = morph_.Value(Motion::Now()); return static_cast<int>(std::lround(Px(morphHeight_) + (to - Px(morphHeight_)) * k)); }
    void ReleaseMorph() { if (morphFrom_) { morphFrom_->Release(); morphFrom_ = nullptr; } }
    // « Nouveautés »: measured lines (parallel to the B::NoteText blocks) of an open notes dialog.
    struct NoteLine { size_t section = 0; int item = -1; float width = 0; };   // item -1: the heading
    std::vector<NoteLine> noteLines_;
    float notesAvail_ = 1e9f, notesFull_ = 0, notesBodyTop_ = 0;
    Motion::Time notesBarAt_{}; bool notesBarShown_ = false;   // the thin scroll bar: last scroll, shown since
    // N4: the Mini -> Full growth. The card's height and the body's offset (its descent under the subtitle) follow
    // springs; the click and the arrival start the 120 ms fades (epoch: nothing fading, as a card opened Full).
    Motion::Spring notesGrow_{.25f}, notesShift_{.05f}; bool notesGrowing_ = false; float notesTarget_ = 0, notesMiniButtonTop_ = 0;
    Motion::Time notesExpandAt_{}, notesArriveAt_{}, notesClock_{};   // notesClock_: the frame's instant while it places
    static constexpr long long GroupKey = 1, DangerKey = 7500;   // DangerKey: B07 card group (UIA only, not a hit)
    bool hiddenForTest_ = false, assumeFocusForTest_ = false;   // ShowHiddenForTest: nothing shown or activated
    std::map<int, Motion::Spring> switches_;   // a line's switch sliding (Hit -> 0..1)

    UINT Dpi() const { return GetDpiForWindow(hwnd_ ? hwnd_ : owner_); }
    int Px(float dip) const { return static_cast<int>(std::lround(dip * Dpi() / 96.f)); }
    float Dip(int px) const { return px * 96.f / Dpi(); }
    bool Anchored() const { return spec_.scope == Scope::Anchor; }
    float ButtonH() const { return Anchored() ? 34 : P::button; }
    bool Cornered() const { return spec_.scope == Scope::Corner; }
    bool Scrimmed() const { return !Anchored() && !Cornered(); }
    static constexpr float CornerInset = 14, CornerTopReserve = 81;   // update-toast.h edgeInset / topReserve
    float Pad() const { return spec_.padding > 0 ? spec_.padding : Anchored() ? P::popoverPadding : P::padding; }
    float Gap() const { return spec_.gap > 0 ? spec_.gap : P::gap; }
    float ContentWidth() const { return width_ - 2 * Pad(); }
    bool Invalid() const {
        if (!fieldError_.empty()) return true;
        for (size_t i = 0; i < spec_.fields.size() && i < edits_.size(); ++i) if (spec_.fields[i].required && edits_[i].Text().empty()) return true;
        return false;
    }
    bool ButtonDisabled(const Button& b) const { return busy_ || b.disabled || (b.isDefault && submitted_ && Invalid()); }
    D2D1_RECT_F Find(int hit) const { for (auto& b : boxes_) if (b.hit == hit) return b.r; return {}; }
    const Block* BlockOf(B type, size_t index = 0) const { for (auto& b : blocks_) if (b.type == type && b.index == index) return &b; return nullptr; }
    int HitAt(float x, float y) const { for (auto it = boxes_.rbegin(); it != boxes_.rend(); ++it) if (DialogKit::Inside(it->r, x, y)) return it->hit; return 0; }
    bool Enabled(int hit) const {
        if (busy_ || hit == 0) return false;
        if (hit >= 1000 && hit < 2000) return !ButtonDisabled(spec_.buttons[static_cast<size_t>(hit - 1000)]);
        if (hit >= 2000 && hit < 2999) return !spec_.checks[static_cast<size_t>(hit - 2000)].disabled;
        if (hit == StatusHit) return spec_.hasStatus && spec_.status.hasButton && !spec_.status.button.disabled;
        if (hit >= 6200 && hit < 6900) { const size_t i = static_cast<size_t>(hit - 6200); return i < spec_.accounts.size() && !spec_.accounts[i].disabled; }
        if (IsRow(hit)) { const size_t i = static_cast<size_t>(hit - 9000); return i < spec_.rows.size() && spec_.rows[i].toggle == 1; }
        if (IsAddress(hit)) return static_cast<size_t>(hit - 9100) < spec_.addresses.size();
        if (IsSource(hit)) return spec_.sources.shown && static_cast<size_t>(hit - 8100) < spec_.sources.items.size() && spec_.sources.items[static_cast<size_t>(hit - 8100)].category == spec_.sources.category;
        return true;
    }
    // ---- B08 source picker ----------------------------------------------------------------------
    std::vector<size_t> VisibleSources() const {
        std::vector<size_t> v; const auto& sp = spec_.sources;
        for (size_t i = 0; i < sp.items.size(); ++i) if (sp.items[i].category == sp.category) v.push_back(i);
        return v;
    }
    int SourceStop() const {   // the grid's single Tab stop: the selected source, else the first one
        const auto v = VisibleSources(); if (v.empty()) return 0;
        for (size_t i : v) if (static_cast<int>(i) == spec_.sources.selected) return SourceHit(i);
        return SourceHit(v.front());
    }
    void SyncAccept() {
        if (spec_.accountsSelect) { for (auto& b : spec_.buttons) if (b.id == AcceptButton) b.disabled = spec_.accountSelected < 0; return; }
        for (auto& b : spec_.buttons) if (b.id == spec_.sources.acceptId) b.disabled = spec_.sources.selected < 0;
    }
    void SelectAccount(size_t i, bool keyboard) {
        if (!spec_.accountsSelect || i >= spec_.accounts.size() || spec_.accounts[i].disabled) return;
        spec_.accountSelected = static_cast<int>(i); SyncAccept();
        keyboard_ = keyboard; FocusStop(AccountHit(i)); InvalidateRect(hwnd_, nullptr, FALSE);
        if (uia_.Listening()) { uia_.Raise(AccountHit(i), UIA_SelectionItem_ElementSelectedEventId); uia_.ChildrenChanged(GroupKey); }
    }
    void SetCategory(int c, bool keyboard) {
        auto& sp = spec_.sources; if (!sp.shown || sp.categories.empty()) return;
        c = std::clamp(c, 0, static_cast<int>(sp.categories.size()) - 1);
        if (c != sp.category) {
            sp.category = c;
            // A source of another category is never shared by accident: the choice starts over.
            if (sp.selected >= 0 && (sp.selected >= static_cast<int>(sp.items.size()) || sp.items[static_cast<size_t>(sp.selected)].category != c)) sp.selected = -1;
            SyncAccept(); Relayout();
        }
        keyboard_ = keyboard; FocusStop(CategoryHit(static_cast<size_t>(c)));
        if (uia_.Listening()) uia_.Raise(CategoryHit(static_cast<size_t>(c)), UIA_SelectionItem_ElementSelectedEventId);
    }
    void SelectSource(size_t i, bool keyboard) {
        auto& sp = spec_.sources; if (!sp.shown || i >= sp.items.size() || sp.items[i].category != sp.category) return;
        sp.selected = static_cast<int>(i); SyncAccept();
        keyboard_ = keyboard; FocusStop(SourceHit(i));
        if (uia_.Listening()) { uia_.Raise(SourceHit(i), UIA_SelectionItem_ElementSelectedEventId); uia_.ChildrenChanged(GroupKey); }
    }
    // Arrows move the selection inside the grid (left/right by one, up/down by a row), like a list box.
    bool MoveSource(int step) {
        const auto v = VisibleSources(); if (v.empty()) return true;
        auto it = std::find(v.begin(), v.end(), static_cast<size_t>(focus_ - 8100));
        int i = it == v.end() ? 0 : static_cast<int>(it - v.begin()) + step;
        i = std::clamp(i, 0, static_cast<int>(v.size()) - 1);
        SelectSource(v[static_cast<size_t>(i)], true); return true;
    }
    // ---- layout (DIP) -------------------------------------------------------------------------
    float HeadTextWidth() const {
        float w = ContentWidth();
        if (spec_.tileGlyph) w -= 32 + 12; else if (spec_.headGlyph) w -= 24 + 8;
        if (spec_.closeButton) w -= 24 + 8;
        return w;
    }
    float HeadLeft() const { return Pad() + (spec_.tileGlyph ? 44.f : spec_.headGlyph ? 32.f : 0.f); }
    // A request row: 32 DIP, plus its note (right under it, on the label's 36 DIP column) when it has one.
    float RowHeight(size_t i) {
        const auto& row = spec_.rows[i];
        if (!row.sentence.empty()) return 6 + DialogKit::Type::field.line + 2 + kit_.Height(row.sentence, DialogKit::Type::detail, SentenceWidth(row)) + 6;
        return row.note.empty() ? 32.f : 32.f + kit_.Height(row.note, DialogKit::Type::body, ContentWidth() - 36);
    }
    // A sentence row's text column: from 36 (padding 4, glyph lane 24, gap 8) to 8 before the state, 4 from the right.
    float SentenceWidth(const Row& row) { const float tw = row.trailing.empty() ? 0 : kit_.Width(row.trailing, DialogKit::Type::body); return ContentWidth() - 36 - 4 - (tw > 0 ? tw + 8 : 0); }
    // ---- Popover lanes (B06 rule, generalised 2026-11-09) ----------------------------------
    // A popover's head has a leading lane (32 DIP tile, 24 DIP glyph, or the 24 DIP glyph lane of the
    // request rows, inset 4) and a text column. Secondary lines — the remembering check, notices — put
    // their box / glyph centred in that lane and their text on the description's column, in the
    // description's role (14/18 regular); interactive text is brighter (70 %) than the description (60 %).
    struct Lane { float left = 0, width = 24, text = 32; };   // DIP from the content's left edge
    Lane SecondaryLane() const {
        if (spec_.tileGlyph) return {0, 32, 44};
        if (spec_.headGlyph) return {0, 24, 32};
        for (const auto& r : spec_.rows) if (r.glyph) return {4, 24, 36};
        return {0, 24, 32};
    }
    // The check sits in the lane when the popover has one, or when it is the origin check of a fieldless
    // popover (B01/B02 « Mémoriser pour ce site », B06). Form checks under fields keep their own row.
    bool LaneCheck() const { return spec_.checkInHeadLane || (spec_.originCheck && spec_.fields.empty()); }
    static constexpr float LogoSize = 112, LogoTop = 12;   // « À propos »
    // With a 32 DIP tile, the title's first line is centred on the tile.
    float TileTitleDrop() const { return spec_.tileGlyph && !spec_.title.empty() ? (32 - TitleStyle().line) / 2 : 0; }
    DialogKit::Style TitleStyle() const { if (Anchored()) return {14, 20, !spec_.subtitle.empty()}; return DialogKit::Type::title; }
    static constexpr DialogKit::Style KeyCapStyle{14, 16, false, 0, true};
    float KeyCapWidth(const std::wstring& k) { return std::ceil(kit_.Width(k, KeyCapStyle)) + 12; }
    float BodyKeysWidth() { if (spec_.bodyKeys.empty()) return 0; float w = 4; for (size_t i = 0; i < spec_.bodyKeys.size(); ++i) w += (i ? 4 : 0) + KeyCapWidth(spec_.bodyKeys[i]); return w; }
    // The caps follow the body on its line when it is one line and they fit, else start the next line.
    bool BodyKeysInline(float tw) { return kit_.Height(spec_.body, DialogKit::Type::body, tw) <= DialogKit::Type::body.line && std::ceil(kit_.Width(spec_.body, DialogKit::Type::body)) + BodyKeysWidth() <= tw; }
    void DrawBodyKeys(float x, float y) {
        x += 4;
        for (size_t i = 0; i < spec_.bodyKeys.size(); ++i) {
            const float w = KeyCapWidth(spec_.bodyKeys[i]);
            kit_.Fill({x, y, x + w, y + 20}, Design::Radius::Of(4), DialogKit::White(0x0F / 255.f));
            kit_.Text(spec_.bodyKeys[i], KeyCapStyle, x + 6, y + 2, w - 12 + 1, DialogKit::White(.5f));
            x += w + 4;
        }
    }
    float StatusButtonWidth() { return spec_.status.hasButton ? kit_.Width(spec_.status.button.label, DialogKit::Type::button) + 2 * P::buttonPad : 0; }
    float StatusTextWidth() { return ContentWidth() - 34 - 4 - (spec_.status.hasButton ? StatusButtonWidth() + 8 : 0); }
    float StatusTextHeight() {   // whole 18 DIP detail lines (the measured height can be a little short)
        if (spec_.status.detail.empty()) return 20;
        const float line = DialogKit::Type::detail.line, lines = std::max(1.f, std::ceil(kit_.Height(spec_.status.detail, DialogKit::Type::detail, StatusTextWidth()) / line - .2f));
        return 20 + lines * line;
    }
    float StatusHeight() { const float t = StatusTextHeight(); return t <= 20 + DialogKit::Type::detail.line ? 48.f : t + 12; }   // title + one detail line fit 48; more lines: padding 6
    float HeadHeight() {
        if (spec_.logoTile) return LogoTop + LogoSize + 16 + DialogKit::Type::title.line + 2 + DialogKit::Type::body.line;
        if (!spec_.origin.empty()) return DialogKit::Type::origin.line;
        const float tw = HeadTextWidth(); float h = 0;
        if (!spec_.title.empty()) h += kit_.Height(spec_.title, TitleStyle(), tw);
        if (!spec_.subtitle.empty()) h += (h > 0 ? 4 : 0) + kit_.Height(spec_.subtitle, DialogKit::Type::detail, tw);
        if (!spec_.body.empty()) h += (h > 0 ? 4 : 0) + kit_.Height(spec_.body, DialogKit::Type::body, tw);
        if (!spec_.bodyKeys.empty() && !BodyKeysInline(tw)) h += 4 + 20;
        if (!spec_.footnote.empty()) h += 8 + kit_.Height(spec_.footnote, DialogKit::Type::body, tw);
        if (spec_.tileGlyph) h = std::max(h + TileTitleDrop(), 32.f);
        if (spec_.closeButton) h = std::max(h, 24.f);
        return h;
    }
    float NaturalButtonWidth(const Button& b) { return kit_.ButtonWidth(b.label); }
    float ButtonWidth(const Button& b) {
        const float w = NaturalButtonWidth(b); if (b.maxWidth <= 0 || b.leading) return w;
        float others = 0; for (const auto& o : spec_.buttons) if (&o != &b && !o.leading) others += NaturalButtonWidth(o) + P::buttonGap;
        return std::max(0.f, std::min({w, b.maxWidth, ContentWidth() - others}));
    }
    bool ButtonCut(const Button& b) { return b.maxWidth > 0 && ButtonWidth(b) + .5f < NaturalButtonWidth(b); }
    float ButtonTextRoom(const Button& b) { return ButtonCut(b) ? ButtonWidth(b) - 2 * P::buttonPad : 0; }
    // The tooltips of the buttons whose label is cut (client px), rebuilt with the layout.
    void RefreshButtonTips() {
        if (!tips_) return; tips_.Clear();
        for (size_t i = 0; i < spec_.buttons.size(); ++i) if (ButtonCut(spec_.buttons[i])) { const auto r = Find(ButtonHit(i)); tips_.Add(static_cast<UINT_PTR>(i + 1), {Px(r.left), Px(r.top), Px(r.right), Px(r.bottom)}, spec_.buttons[i].label); }
    }
    void LayoutActions(float top, float left, float right) {
        const float n = static_cast<float>(spec_.buttons.size()), w = (right - left - P::buttonGap * (n - 1)) / std::max(1.f, n);
        if (spec_.stretchButtons || (!Anchored() && std::all_of(spec_.buttons.begin(), spec_.buttons.end(), [&](const Button& b) { return !b.leading && kit_.Width(b.label, DialogKit::Type::button) + 16 <= w; }))) {
            for (size_t i = 0; i < spec_.buttons.size(); ++i) boxes_.push_back({ButtonHit(i), {left + (w + P::buttonGap) * i, top, left + (w + P::buttonGap) * i + w, top + ButtonH()}});
            return;
        }
        // Long labels: each keeps its own width; what the row has left, or lacks, goes to the space around their words (a button with a widest size never gets more).
        float natural = 0; int count = 0, open = 0; bool leading = false; for (const auto& b : spec_.buttons) leading = leading || b.leading; for (const auto& b : spec_.buttons) { natural += b.leading ? kit_.Width(b.label, DialogKit::Type::button) + 8 : ButtonWidth(b); ++count; open += b.maxWidth <= 0; }
        const float spare = right - left - P::buttonGap * (count - 1) - natural, less = std::min(0.f, spare) / std::max(1, count), more = leading || Anchored() ? 0.f : std::max(0.f, spare) / std::max(1, open);
        float x = right;
        for (size_t i = spec_.buttons.size(); i-- > 0;) { if (spec_.buttons[i].leading) continue; const float w = ButtonWidth(spec_.buttons[i]) + less + (spec_.buttons[i].maxWidth > 0 ? 0.f : more); boxes_.push_back({ButtonHit(i), {x - w, top, x, top + ButtonH()}}); x -= w + P::buttonGap; }
        float l = left;
        for (size_t i = 0; i < spec_.buttons.size(); ++i) { if (!spec_.buttons[i].leading) continue; const float w = kit_.Width(spec_.buttons[i].label, DialogKit::Type::button) + 8; boxes_.push_back({ButtonHit(i), {l, top, l + w, top + ButtonH()}}); l += w + P::buttonGap; }
    }
    // ---- « Nouveautés » layout ----------------------------------------------
    bool NotesOn() const { return spec_.notes.Shown(); }
    // CSS text-wrap: balance: the narrowest width (not under the longest word) that keeps the line count
    // the full width gives. One line keeps the full width.
    float BalancedWidth(const std::wstring& text, DialogKit::Style s, float max) {
        const int lines = static_cast<int>(std::lround(kit_.Height(text, s, max) / s.line));
        if (lines <= 1) return max;
        float lo = 0; size_t at = 0;
        while (at < text.size()) { size_t end = text.find(L' ', at); if (end == std::wstring::npos) end = text.size(); if (end > at) lo = std::max(lo, kit_.Width(text.substr(at, end - at), s)); at = end + 1; }
        float hi = max; lo = std::min(lo, max);
        for (int k = 0; k < 14 && hi - lo > .25f; ++k) { const float mid = (lo + hi) / 2; if (std::lround(kit_.Height(text, s, mid) / s.line) <= lines) hi = mid; else lo = mid; }
        return std::min(max, std::ceil(hi));
    }
    float NotesFooterTop() const { return height_ - NotesBoard::footer; }
    void BuildNotes() {
        namespace N = NotesBoard;
        noteLines_.clear(); messageFull_ = messageHeight_ = 0;
        const float left = Pad(), cw = ContentWidth(), right = left + cw;
        const bool sub = !spec_.notes.collapsed && !spec_.notes.subtitle.empty();
        float y = Pad();
        blocks_.push_back({B::NoteHead, 0, {left, y, right, y + N::row}}); y += N::row;
        boxes_.push_back({CloseHit, CloseAround(width_ - N::closeRight - N::close / 2, N::closeTop + N::close / 2)});
        if (sub) {   // the head keeps the subtitle and the first rule; the body starts under that rule
            y += N::headGap; blocks_.push_back({B::NoteSubtitle, 0, {left, y, right, y + N::subtitleStyle.line}}); y += N::subtitleStyle.line;
            y += N::headGap + N::subtitleSpace + N::headGap; blocks_.push_back({B::NoteHeadRule, 0, {left, y, right, y + 1}}); y += 1;
            notesBodyTop_ = y;
        } else notesBodyTop_ = y + N::gap / 2;   // the body (rules, headings, items) scrolls under the head in a long Full view
        for (size_t s = 0; s < spec_.notes.sections.size(); ++s) {
            const auto& sec = spec_.notes.sections[s];
            if (!(sub && s == 0)) { y += N::gap; blocks_.push_back({B::NoteRule, s, {left, y, right, y + 1}}); y += 1; }
            y += N::gap; noteLines_.push_back({s, -1, cw - N::indent}); blocks_.push_back({B::NoteText, noteLines_.size() - 1, {left, y, right, y + N::row}}); y += N::row;
            y += N::gap;
            for (size_t i = 0; i < sec.items.size(); ++i) {
                if (i) y += N::itemGap;
                const float w = BalancedWidth(sec.items[i], N::itemStyle, cw - N::indent);
                const float h = std::max(N::row, kit_.Height(sec.items[i], N::itemStyle, w));
                noteLines_.push_back({s, static_cast<int>(i), w}); blocks_.push_back({B::NoteText, noteLines_.size() - 1, {left, y, right, y + h}}); y += h;
            }
        }
        const float contentEnd = y;
        notesFull_ = y + Pad();
        const float avail = std::max(120.f, notesAvail_);
        if (spec_.notes.collapsed) {
            height_ = std::min(N::miniHeight, avail);
            // Footer overlay: 128 high from the bottom edge, padding 16 from its own edges (left -0.2 / right -0.19
            // past the padding box), the stretched 32 DIP button at its bottom.
            const float bl = 1 - N::footerInset + 16, br = width_ - 1 + N::footerInset - 16;
            boxes_.push_back({NotesExpandHit, {std::round(bl), height_ - 16 - P::button, std::round(br), height_ - 16}});
        } else {
            // At most 480 and never past the window: then the body scrolls (wheel, ↑/↓, Pg↑/Pg↓) between the head
            // and the card's bottom edge, its content ending 40 above it (under the 48 fade).
            height_ = std::min({notesFull_, avail, N::fullMax});
            if (notesFull_ > height_ + .5f) { messageFull_ = contentEnd + N::scrollBottom - notesBodyTop_; messageHeight_ = std::max(0.f, height_ - 1 - notesBodyTop_); }
            if (messageFull_ <= messageHeight_ + .5f) messageFull_ = messageHeight_ = 0;
            notesTarget_ = height_;
            if (notesGrowing_) {   // N4: the bottom stays at its corner, the top rises; the body is revealed from the bottom
                const auto now = notesClock_ != Motion::Time{} ? notesClock_ : Motion::Now();
                if (notesExpandAt_ == Motion::Time{}) notesExpandAt_ = now;   // the growth's clock starts with the spring, after the Full layout
                notesGrow_.Set(height_, now, N::growResponse, reduced_);
                height_ = std::clamp(notesGrow_.Value(now), 1.f, std::max(notesTarget_, N::miniHeight));
            }
        }
    }
    float NotesFade(Motion::Time now, Motion::Time from) const { return Motion::Fraction(now, from, from + Motion::Milliseconds(NotesBoard::growFadeMs)); }
    bool NotesFading(Motion::Time now) const {
        const auto end = Motion::Milliseconds(NotesBoard::growFadeMs);
        return notesGrowing_ || (now >= notesExpandAt_ && now < notesExpandAt_ + end) || (now >= notesArriveAt_ && now < notesArriveAt_ + end);
    }
    float NotesBodyShift(Motion::Time now) const { return notesGrowing_ ? notesShift_.Value(now) : 0.f; }
    // N4: the spring reached the Full height: the 128 footer fade crossfades to the 48 one, the thin bar fades in.
    void ArriveNotes(Motion::Time now) {
        notesGrowing_ = false; notesGrow_.Settle(); notesShift_.Settle(); notesArriveAt_ = now;
        if (messageFull_ > messageHeight_) { notesBarShown_ = true; notesBarAt_ = now; }
        Place(false);
    }
    void ExpandNotes() {
        if (!NotesOn() || !spec_.notes.collapsed) return;
        float miniTop = 0; for (const auto& b : blocks_) if (b.type == B::NoteText) { miniTop = b.r.top; break; }
        notesMiniButtonTop_ = Find(NotesExpandHit).top - height_;   // from the bottom edge: the button leaves where it was
        notesGrow_.Snap(height_); notesGrowing_ = true; notesExpandAt_ = notesArriveAt_ = {};
        spec_.notes.collapsed = false; scroll_ = 0; notesBarShown_ = false; hover_ = pressed_ = 0; motion_.ClearInteractions();
        Place(false);
        const auto now = notesExpandAt_ != Motion::Time{} ? notesExpandAt_ : Motion::Now();   // set by the first Full layout
        float fullTop = miniTop; for (const auto& b : blocks_) if (b.type == B::NoteText) { fullTop = b.r.top; break; }
        notesShift_.Snap(miniTop - fullTop); notesShift_.Set(0, now, NotesBoard::growResponse, reduced_);
        if (reduced_) ArriveNotes(now);
        FocusStop(CloseHit);
        if (uia_.Listening()) uia_.ChildrenChanged(GroupKey);
        if (spec_.onButton) spec_.onButton(NotesExpandHit);
    }
    void Build() {
        if (NotesOn()) { blocks_.clear(); boxes_.clear(); fieldTops_.assign(spec_.fields.size(), 0); BuildNotes(); return; }
        blocks_.clear(); boxes_.clear(); fieldTops_.assign(spec_.fields.size(), 0); messageHeight_ = messageFull_ = 0;
        const float left = Pad(), cw = ContentWidth(), right = left + cw;
        float y = Pad() + (Anchored() && !spec_.title.empty() ? 2 : 0); bool first = true; bool actionsLift = true;
        auto next = [&](B type, size_t index, float h, float gap = -1) { if (!first) y += gap >= 0 ? gap : Gap(); first = false; blocks_.push_back({type, index, {left, y, right, y + h}}); y += h; return blocks_.back().r; };
        if (spec_.demo) next(B::Badge, 0, P::badge);
        if (!spec_.hero.empty()) next(B::Hero, 0, spec_.heroSize);
        if (!spec_.origin.empty() || !spec_.title.empty() || !spec_.subtitle.empty() || !spec_.body.empty()) {
            const auto r = next(B::Head, 0, HeadHeight());
            if (spec_.closeButton) boxes_.push_back({CloseHit, CloseAround(right - 12, spec_.logoTile ? P::popoverPadding + 11 : r.top - 2 + 12)});
            if (!spec_.origin.empty() && !spec_.message.empty()) {
                messageFull_ = kit_.Height(spec_.message, DialogKit::Type::message, cw);
                messageHeight_ = std::min(messageFull_, messageLines_ * DialogKit::Type::message.line);
                next(B::Message, 0, messageHeight_);
            }
        }
        for (size_t i = 0; i < spec_.notices.size(); ++i) {
            const auto& n = spec_.notices[i];
            const float h = n.boxed ? 16 + kit_.Height(n.text, DialogKit::Type::detail, cw - 20 - 22) : kit_.Height(n.text, DialogKit::Type::detail, cw - SecondaryLane().text);
            next(B::Notice, i, h, n.boxed ? 8.f : -1.f);
        }
        if (!spec_.rows.empty()) {
            float h = 0; std::vector<float> tops;
            for (size_t i = 0; i < spec_.rows.size(); ++i) { if (i) h += 4; tops.push_back(h); h += RowHeight(i); }
            const auto r = next(B::Rows, 0, h);
            for (size_t i = 0; i < spec_.rows.size(); ++i) if (spec_.rows[i].toggle >= 0) boxes_.push_back({RowHit(i), {left, r.top + tops[i], right, r.top + tops[i] + 32}});
        }
        const float column = spec_.columnGap >= 0 ? spec_.columnGap : -1;
        if (!spec_.addresses.empty()) {
            const auto r = next(B::Addresses, 0, 28.f * spec_.addresses.size(), column);
            for (size_t i = 0; i < spec_.addresses.size(); ++i) boxes_.push_back({AddressHit(i), {left + 32, r.top + 28 * i, right, r.top + 28 * (i + 1)}});
        }
        if (spec_.actionsUnderRows && !spec_.buttons.empty()) {
            const auto r = next(B::Actions, 0, ButtonH(), column); float x = left;
            const float shared = (cw - P::buttonGap * (spec_.buttons.size() - 1)) / spec_.buttons.size();
            for (size_t i = 0; i < spec_.buttons.size(); ++i) { const float w = spec_.stretchButtons ? shared : ButtonWidth(spec_.buttons[i]); boxes_.push_back({ButtonHit(i), {x, r.top, x + w, r.top + ButtonH()}}); x += w + P::buttonGap; }
        }
        if (spec_.hasSelect) { const auto r = next(B::Select, 0, P::field); boxes_.push_back({SelectHit, {right - 184, r.top, right, r.bottom}}); }
        if (spec_.sources.shown) {
            // #FFFFFF0D track, padding 2, gap 2, segments 28 high.
            const auto& sp = spec_.sources; const size_t n = std::max<size_t>(1, sp.categories.size());
            const auto seg = next(B::Segments, 0, 32);
            const float sw = (cw - 4 - 2.f * (n - 1)) / n;
            for (size_t i = 0; i < sp.categories.size(); ++i) { const float x = left + 2 + i * (sw + 2); boxes_.push_back({CategoryHit(i), {x, seg.top + 2, x + sw, seg.top + 30}}); }
            // tiles 8 apart, padding 6, thumbnail radius 4 then a 14/18 caption 6 below.
            sourceColumns_ = cw >= 480 ? 3 : 2;
            const int cols = sourceColumns_; const float tw = (cw - 8.f * (cols - 1)) / cols;
            const float th = std::max(40.f, std::round((tw - 12) * .55f * thumbScale_));
            const float tile = 6 + th + 6 + 18 + 6;
            const auto vis = VisibleSources();
            const size_t rows = (vis.size() + cols - 1) / cols;
            const auto grid = next(B::Sources, 0, vis.empty() ? 96.f : rows * tile + 8.f * (rows - 1));
            for (size_t k = 0; k < vis.size(); ++k) {
                const float x = left + (k % cols) * (tw + 8), y = grid.top + (k / cols) * (tile + 8);
                boxes_.push_back({SourceHit(vis[k]), {x, y, x + tw, y + tile}});
            }
        }
        if (!spec_.checks.empty()) {
            float h = 0; std::vector<float> tops, heights;
            for (const auto& c : spec_.checks) { tops.push_back(h); heights.push_back(c.detail.empty() ? P::optionRow : P::optionRow + 8); h += heights.back(); }
            const auto r = next(B::Checks, 0, h);
            for (size_t i = 0; i < spec_.checks.size(); ++i) boxes_.push_back({CheckHit(i), {left, r.top + tops[i], right, r.top + tops[i] + heights[i]}});
        }
        for (size_t i = 0; i < spec_.fields.size(); ++i) {
            const auto& f = spec_.fields[i];
            const std::wstring err = i == 0 && !fieldError_.empty() ? fieldError_ : f.error;
            const float label = f.label.empty() ? 0 : DialogKit::Type::detail.line + 6;
            float h = label + P::field;
            if (!err.empty()) h += (f.label.empty() ? 8 : 6) + kit_.Height(err, f.label.empty() ? DialogKit::Type::body : DialogKit::Type::detail, cw - 22);
            const auto r = next(B::Field, i, h, i > 0 && !f.label.empty() ? 8.f : -1.f);
            fieldTops_[i] = r.top + label;
            if (f.reveal) boxes_.push_back({RevealHit(i), {right - 28, fieldTops_[i] + 4, right - 4, fieldTops_[i] + 28}});
        }
        for (size_t i = 0; i < spec_.infos.size(); ++i) { next(B::Info, i, 32, i > 0 ? 8.f : -1.f); actionsLift = false; }   // 8 between info lines
        if (!spec_.infosMore.empty() && !spec_.infos.empty()) next(B::InfoMore, 0, DialogKit::Type::detail.line, 8.f);
        if (spec_.hasStatus) {
            // A8 contract: the row is 48 minimum and grows (padding 6) when the detail needs 2 lines;
            // icon, text block and button stay vertically centred.
            const float h = StatusHeight();
            const auto r = next(B::Status, 0, h);
            if (spec_.status.hasButton) { const float w = StatusButtonWidth(); const float by = r.top + (h - 32) / 2; boxes_.push_back({StatusHit, {right - 4 - w, by, right - 4, by + 32}}); }
        }
        if (!spec_.links.empty()) { const auto r = next(B::Links, 0, 32.f * spec_.links.size()); for (size_t i = 0; i < spec_.links.size(); ++i) boxes_.push_back({LinkHit(i), {left, r.top + 32 * i, right, r.top + 32 * (i + 1)}}); }
        if (!spec_.accountsTitle.empty() || !spec_.accounts.empty()) {
            const float hint = spec_.accountsHint.empty() ? 0.f : 4 + kit_.Height(spec_.accountsHint, DialogKit::Type::detail, cw - 16);
            float h = 6 + DialogKit::Type::detail.line + hint + 4 + 2;
            const size_t shown = AccountsShown();
            h += shown * (48 + 2.f);
            const bool manage = !spec_.manageLabel.empty();
            if (manage) h += 1 + 2 + 32;
            const auto r = next(B::Accounts, 0, h);
            const float listTop = r.top + 6 + DialogKit::Type::detail.line + hint + 4 + 2;
            accountsView_ = {left, listTop, right, listTop + shown * 50.f - (shown ? 2.f : 0.f)};
            accountsScroll_ = std::clamp(accountsScroll_, 0.f, AccountsScrollMax());
            // Rows outside the viewport get an empty box (never hit); a row cut by its edge is hit on its visible part only.
            for (size_t i = 0; i < spec_.accounts.size(); ++i) {
                const D2D1_RECT_F row = AccountRow(i);
                const D2D1_RECT_F seen{left, std::max(row.top, accountsView_.top), right, std::min(row.bottom, accountsView_.bottom)};
                boxes_.push_back({AccountHit(i), seen.bottom > seen.top ? seen : D2D1_RECT_F{}});
            }
            const float ry = listTop + shown * 50.f;
            if (manage) boxes_.push_back({ManageHit, {left, ry + 3, right, ry + 35}});
            actionsLift = false;
        }
        if (!spec_.checkLabel.empty()) {
            if (LaneCheck()) {
                const float lane = SecondaryLane().text; const float h = std::max(DialogKit::Type::detail.line, kit_.Height(spec_.checkLabel, DialogKit::Type::detail, cw - lane));
                const auto r = next(B::Check, 0, h);
                boxes_.push_back({SimpleCheckHit, {left, r.top, right, r.bottom}});
                actionsLift = false;
            } else {
            const bool origin = spec_.originCheck; const auto style = origin && spec_.fields.empty() ? DialogKit::Type::message : DialogKit::Type::detail;
            const float h = origin ? (spec_.fields.empty() ? 20.f : 18.f) : 32.f;
            const auto r = next(B::Check, 0, h);
            const float lead = origin && spec_.fields.empty() ? 4 + 24 + 8 : 16 + 8;
            const float w = std::min(cw, lead + kit_.Width(spec_.checkLabel, origin && spec_.fields.empty() ? DialogKit::Type::field : style) + 8);
            boxes_.push_back({SimpleCheckHit, {left, r.top, left + w, r.bottom}});
            actionsLift = false;
            }
        }
        if (!error_.empty()) next(B::Error, 0, kit_.Height(error_, DialogKit::Type::body, cw - 22));
        if (spec_.danger.shown) {
            // B07: the card holds its header, text and the actions (padding 12, gap 12).
            const float inner = cw - 24;
            const float text = kit_.Height(spec_.danger.text, DialogKit::Type::detail, inner);
            const float h = 12 + 40 + 12 + text + (spec_.buttons.empty() ? 0 : 12 + ButtonH()) + 12;
            const auto r = next(B::Danger, 0, h, 12);
            if (!spec_.buttons.empty()) LayoutActions(r.bottom - 12 - ButtonH(), r.left + 12, r.right - 12);
        } else if (!spec_.buttons.empty() && !spec_.actionsUnderRows) {
            const bool lift = actionsLift && !Anchored();
            const auto r = next(B::Actions, 0, (lift ? P::actionsTop : 0) + ButtonH());
            LayoutActions(r.bottom - ButtonH(), left, right);
        }
        height_ = y + Pad();
        RefreshButtonTips();
    }
    // Fit into the available height: the message viewport shrinks first (min 3 lines).
    void Fit(float available) {
        notesAvail_ = available;
        messageLines_ = P::messageLines; thumbScale_ = 1; accountRows_ = P::accountRows; Build();
        while (height_ > available && spec_.sources.shown && thumbScale_ > .5f) { thumbScale_ -= .1f; Build(); }
        while (!NotesOn() && height_ > available && messageLines_ > 3 && messageFull_ > messageLines_ * DialogKit::Type::message.line - 1) { --messageLines_; Build(); }
        while (height_ > available && accountRows_ > 3 && spec_.accounts.size() > static_cast<size_t>(accountRows_)) { --accountRows_; Build(); }
        scroll_ = std::clamp(scroll_, 0.f, std::max(0.f, messageFull_ - messageHeight_));
    }
    RECT OwnerClient() const { RECT r{}; if (owner_) { GetClientRect(owner_, &r); MapWindowPoints(owner_, nullptr, reinterpret_cast<POINT*>(&r), 2); } return r; }
    RECT ScopeRect() const { return spec_.scope == Scope::Page ? area_ : OwnerClient(); }
    void Place(bool entering) {
        const float rise = entering && !reduced_ && !Anchored() ? P::enterRise * (1 - Fade()) : 0;
        if (Cornered()) {
            RECT client = OwnerClient(); MONITORINFO mi{sizeof(mi)};
            // A maximised custom-frame window extends past the monitor: keep the card on the work area (as the update toast).
            if (owner_ && GetMonitorInfoW(MonitorFromWindow(owner_, MONITOR_DEFAULTTONEAREST), &mi)) { RECT c{}; if (IntersectRect(&c, &client, &mi.rcWork)) client = c; }
            const float availW = Dip(client.right - client.left), availH = Dip(client.bottom - client.top);
            width_ = std::clamp(availW - 2 * CornerInset, P::minWidth, spec_.width > 0 ? spec_.width : P::width);
            Fit(std::max(120.f, availH - CornerTopReserve - 2 * CornerInset));
            const int w = Px(width_), h = Px(height_);
            const int x = client.right - Px(CornerInset) - w, y = client.bottom - Px(CornerInset) - h + Px(rise);
            SetWindowPos(hwnd_, HWND_TOP, x, y, w, h, SWP_NOACTIVATE);
        } else if (Anchored()) {
            RECT work{}; MONITORINFO mi{sizeof(mi)};
            if (GetMonitorInfoW(MonitorFromRect(&spec_.anchor, MONITOR_DEFAULTTONEAREST), &mi)) work = mi.rcWork; else work = OwnerClient();
            width_ = spec_.width > 0 ? spec_.width : P::width;
            // Attached under the toolbar, at the page's top: under the address, or at the page's right end like
            // the extensions; under its anchor when that one floats over the page (Mode Focus) or the page is unknown.
            const bool page = area_.right > area_.left; const int top = page && spec_.anchor.bottom <= area_.top + 1 ? area_.top : spec_.anchor.bottom + Px(8);
            Fit(std::max(120.f, Dip(work.bottom - top) - 16));
            const int w = Px(width_), h = MorphHeight(Px(height_));
            int x = spec_.anchorRight ? (page ? area_.right : spec_.anchor.right) - w : spec_.anchor.left - Px(20), y = top;
            if (page) x = std::max<int>(area_.left, std::min<int>(x, area_.right - w));
            x = std::max<int>(work.left, std::min<int>(x, work.right - w));
            if (y + h > work.bottom - Px(6)) y = std::max<int>(work.top + Px(6), work.bottom - Px(6) - h);
            SetWindowPos(hwnd_, HWND_TOP, x, y, w, h, SWP_NOACTIVATE);
        } else {
            const RECT scope = ScopeRect();
            // #121 frozen page: the veil stays on the page area, the window is centred in the owner's client area.
            const bool centred = spec_.scope == Scope::Page && spec_.centerInOwner;
            const RECT box = centred ? OwnerClient() : scope;
            const float availW = Dip(box.right - box.left), availH = Dip(box.bottom - box.top);
            width_ = std::clamp(availW - 2 * P::padding, P::minWidth, spec_.width > 0 ? spec_.width : P::width);
            Fit(std::max(120.f, availH - (spec_.scope == Scope::Page && !centred ? P::pageTop : 0) - 2 * P::padding));
            const int w = Px(width_), h = Px(height_);
            const int x = box.left + (box.right - box.left - w) / 2;
            int y = spec_.scope == Scope::Page && !centred ? box.top + Px(P::pageTop) : box.top + (box.bottom - box.top - h) / 2;
            y += Px(rise);
            const int sw = std::max<int>(1, scope.right - scope.left), sh = std::max<int>(1, scope.bottom - scope.top);
            SetWindowPos(scrim_, HWND_TOP, scope.left, scope.top, sw, sh, SWP_NOACTIVATE);
            // Rounded bottom corners like the page area under it; the top edge stays square.
            const int r = spec_.scrimBottomRadius > 0 ? Px(spec_.scrimBottomRadius) : 0;
            if (r != scrimRadius_ || sw != scrimSize_.cx || sh != scrimSize_.cy) {
                scrimRadius_ = r; scrimSize_ = {sw, sh};
                SetWindowRgn(scrim_, r > 0 ? CreateRoundRectRgn(0, -2 * r, sw + 1, sh + 1, 2 * r, 2 * r) : nullptr, TRUE);
            }
            SetWindowPos(hwnd_, HWND_TOP, x, y, w, h, SWP_NOACTIVATE);
        }
        chrome_.Resize(); PlaceEdits(); InvalidateRect(hwnd_, nullptr, FALSE);
    }
    float Fade() const { return fade_.Value(Motion::Now()); }
    void ApplyAlpha() {
        const float a = Fade();
        if (Scrimmed()) SetLayeredWindowAttributes(scrim_, 0, static_cast<BYTE>(std::lround(255 * (spec_.scrimAlpha > 0 ? spec_.scrimAlpha : P::scrim) * a)), LWA_ALPHA);
        SetLayeredWindowAttributes(hwnd_, 0, static_cast<BYTE>(std::lround(255 * a)), LWA_ALPHA); NativeUI::Attached::Alpha(hwnd_, a);
    }
    // ---- fields ---------------------------------------------------------------------------------
    bool FieldDanger(size_t i) const { return (i == 0 && !fieldError_.empty()) || !spec_.fields[i].error.empty(); }
    COLORREF FieldColor(size_t i) const {
        (void)i; return Design::NativeGray(Design::Surface::field);
    }
    void PlaceEdits() {
        if (!font_) return;
        for (size_t i = 0; i < edits_.size(); ++i) {
            HWND e = edits_[i].edit; if (!e) continue;
            HDC dc = GetDC(e); auto old = SelectObject(dc, font_); TEXTMETRICW m{}; GetTextMetricsW(dc, &m); SelectObject(dc, old); ReleaseDC(e, dc);
            const int lineH = m.tmHeight + m.tmExternalLeading;
            const int top = Px(fieldTops_[i]) + (Px(P::field) - lineH) / 2;
            const float inset = spec_.fields[i].reveal ? 28 + 6 - P::fieldPad + P::fieldPad : P::fieldPad;
            MoveWindow(e, Px(Pad() + P::fieldPad), top, Px(ContentWidth() - P::fieldPad - inset), lineH, TRUE);
            edits_[i].SetColor(FieldColor(i));
        }
    }
    void MakeFont() {
        if (font_) DeleteObject(font_);
        font_ = CreateFontW(-Px(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Geist");
        for (auto& e : edits_) if (e.edit) SendMessageW(e.edit, WM_SETFONT, reinterpret_cast<WPARAM>(font_), TRUE);
    }
    void DestroyEdits() { for (auto& e : edits_) { if (e.password) e.Wipe(); e.Destroy(); } edits_.clear(); revealed_.clear(); }
    void CreateEdits() {
        DestroyEdits();
        edits_.resize(spec_.fields.size()); revealed_.assign(spec_.fields.size(), false);
        for (size_t i = 0; i < spec_.fields.size(); ++i) {
            const auto& f = spec_.fields[i]; auto& e = edits_[i];
            e.password = f.password; e.placeholder = f.placeholder;
            e.edit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | (f.password ? ES_PASSWORD : 0), 0, 0, 1, 1, hwnd_, nullptr, instance_, nullptr); NativeUI::SelectAllOnCtrlA(e.edit);
            if (!e.edit) continue;
            SendMessageW(e.edit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0);
            SendMessageW(e.edit, EM_SETLIMITTEXT, static_cast<WPARAM>(std::max(1, f.maxLength)), 0);
            if (f.password) SendMessageW(e.edit, EM_SETPASSWORDCHAR, 0x2022, 0);
            SetWindowTextW(e.edit, f.value.c_str());
            DialogKit::EditField* field = &e;
            NativeUI::EditBuffer::Attach(e.edit, [field](HWND h, HDC dc, const RECT& client) { DialogKit::DrawPlaceholder(*field, h, dc, client); });
            SetWindowSubclass(e.edit, EditProc, 0x4D44, reinterpret_cast<DWORD_PTR>(this));
            e.SetColor(FieldColor(i));
        }
        MakeFont();
    }
    int EditIndex(HWND h) const { if (!h) return -1; for (size_t i = 0; i < edits_.size(); ++i) if (edits_[i].edit == h) return static_cast<int>(i); return -1; }
    void RefreshCaret() {
        const int i = EditIndex(GetFocus()); if (i < 0) return;
        const auto c = FieldDanger(static_cast<size_t>(i)) ? Design::DangerRgb() : Design::Accent::Get();
        auto& e = edits_[static_cast<size_t>(i)];
        e.caret.Apply(e.edit, e.color, NativeUI::AccentCaret::Mix(e.color, RGB(std::lround(c.r * 255), std::lround(c.g * 255), std::lround(c.b * 255)), Design::Accent::caretOpacity), std::max(1, Px(1)), Px(18));
    }
    std::vector<std::wstring> Values() const { std::vector<std::wstring> v; for (auto& e : edits_) v.push_back(e.Text()); return v; }
    void Revalidate() {
        if (!spec_.validate || !submitted_) { InvalidateRect(hwnd_, nullptr, FALSE); return; }
        const std::wstring err = spec_.validate(Values());
        if (err != fieldError_) { fieldError_ = err; Relayout(); }
        else InvalidateRect(hwnd_, nullptr, FALSE);
        RefreshCaret();
    }
    void Relayout() { if (!open_) return; Place(false); if (uia_.Listening()) uia_.ChildrenChanged(GroupKey); }
    void ToggleReveal(size_t i) {
        if (i >= edits_.size() || !edits_[i].edit) return;
        revealed_[i] = !revealed_[i];
        SendMessageW(edits_[i].edit, EM_SETPASSWORDCHAR, revealed_[i] ? 0 : 0x2022, 0); InvalidateRect(edits_[i].edit, nullptr, TRUE); InvalidateRect(hwnd_, nullptr, FALSE);
    }
    // ---- focus ----------------------------------------------------------------------------------
    std::vector<int> Order() const {
        std::vector<int> o;
        if (NotesOn() && spec_.notes.collapsed) o.push_back(NotesExpandHit);
        for (size_t i = 0; i < spec_.fields.size(); ++i) { o.push_back(FieldStop(i)); if (spec_.fields[i].reveal) o.push_back(RevealHit(i)); }
        if (spec_.hasSelect) o.push_back(SelectHit);
        for (size_t i = 0; i < spec_.rows.size(); ++i) if (spec_.rows[i].toggle == 1) o.push_back(RowHit(i));
        for (size_t i = 0; i < spec_.addresses.size(); ++i) o.push_back(AddressHit(i));
        if (spec_.actionsUnderRows) for (size_t i = 0; i < spec_.buttons.size(); ++i) if (!ButtonDisabled(spec_.buttons[i])) o.push_back(ButtonHit(i));   // drawn above the links
        if (spec_.sources.shown) { if (!spec_.sources.categories.empty()) o.push_back(CategoryHit(static_cast<size_t>(spec_.sources.category))); if (const int s = SourceStop()) o.push_back(s); }
        for (size_t i = 0; i < spec_.checks.size(); ++i) if (!spec_.checks[i].disabled) o.push_back(CheckHit(i));
        if (spec_.hasStatus && spec_.status.hasButton && !spec_.status.button.disabled) o.push_back(StatusHit);
        for (size_t i = 0; i < spec_.links.size(); ++i) o.push_back(LinkHit(i));
        for (size_t i = 0; i < spec_.accounts.size(); ++i) if (!spec_.accounts[i].disabled) o.push_back(AccountHit(i));
        if (!spec_.manageLabel.empty()) o.push_back(ManageHit);
        if (!spec_.checkLabel.empty()) o.push_back(SimpleCheckHit);
        if (!spec_.actionsUnderRows) {
            for (size_t i = 0; i < spec_.buttons.size(); ++i) if (spec_.buttons[i].leading && !ButtonDisabled(spec_.buttons[i])) o.push_back(ButtonHit(i));
            for (size_t i = 0; i < spec_.buttons.size(); ++i) if (!spec_.buttons[i].leading && !ButtonDisabled(spec_.buttons[i])) o.push_back(ButtonHit(i));
        }
        if (spec_.closeButton) o.push_back(CloseHit);
        return o;
    }
    int CurrentStop() const { const int i = EditIndex(GetFocus()); return i >= 0 ? FieldStop(static_cast<size_t>(i)) : focus_; }
    void FocusStop(int stop) {
        if (stop >= 7000 && stop < 8000) {   // field stops (7000..7999); 8000+ are B08 picker ids
            focus_ = 0; const size_t i = static_cast<size_t>(stop - 7000);
            if (i < edits_.size() && edits_[i].edit) { SetFocus(edits_[i].edit); SendMessageW(edits_[i].edit, EM_SETSEL, 0, -1); }
        } else { focus_ = stop; AccountIntoView(stop); if (!hiddenForTest_) SetFocus(hwnd_); }
        InvalidateRect(hwnd_, nullptr, FALSE);
        if (uia_.Listening() && stop > 0 && (stop < 7000 || stop >= 8000)) uia_.Raise(stop, UIA_AutomationFocusChangedEventId);
    }
    void Cycle(bool back) {
        const auto o = Order(); if (o.empty()) return;
        const auto it = std::find(o.begin(), o.end(), CurrentStop());
        int i = it == o.end() ? (back ? -1 : 0) : static_cast<int>(it - o.begin()) + (back ? -1 : 1);
        i = (i + static_cast<int>(o.size())) % static_cast<int>(o.size());
        keyboard_ = true; opening_ = false; FocusStop(o[static_cast<size_t>(i)]);
    }
    int InitialStop() const {
        if (NotesOn()) return spec_.notes.collapsed ? NotesExpandHit : CloseHit;   // the Mini's action, else Fermer
        for (size_t i = 0; i < spec_.fields.size(); ++i) if (spec_.fields[i].value.empty() || i + 1 == spec_.fields.size()) return FieldStop(i);
        for (size_t i = 0; i < spec_.accounts.size(); ++i) if (!spec_.accounts[i].disabled) return AccountHit(i);
        for (size_t i = 0; i < spec_.rows.size(); ++i) if (spec_.rows[i].toggle == 1) return RowHit(i);
        if (spec_.sources.shown) { if (const int s = SourceStop()) return s; if (!spec_.sources.categories.empty()) return CategoryHit(static_cast<size_t>(spec_.sources.category)); }
        for (size_t i = 0; i < spec_.buttons.size(); ++i) if (spec_.buttons[i].initialFocus && !ButtonDisabled(spec_.buttons[i])) return ButtonHit(i);
        for (size_t i = 0; i < spec_.buttons.size(); ++i) if (spec_.buttons[i].isCancel && !ButtonDisabled(spec_.buttons[i])) return ButtonHit(i);
        for (size_t i = 0; i < spec_.buttons.size(); ++i) if (!ButtonDisabled(spec_.buttons[i])) return ButtonHit(i);
        if (spec_.hasStatus && spec_.status.hasButton && !spec_.status.button.disabled) return StatusHit;   // A8: focus on the status action
        if (spec_.closeButton) return CloseHit;
        return 0;
    }
    // ---- actions --------------------------------------------------------------------------------
    ULONGLONG armedFrom_ = 0; bool foregroundForTest_ = false;   // set only by unit tests (ArmNowForTest)
    bool Armed() const {
        if (spec_.armMs <= 0) return true;
        if (GetTickCount64() < armedFrom_) return false;
#ifdef BROWSER_E2E_VAULT_HOST
        return true;   // TEST HOST ONLY: automation cannot bring a window forward without SendInput; the 500 ms arming still applies
#endif
        if (foregroundForTest_) return true;
        HWND fg = GetForegroundWindow(); return fg == hwnd_ || fg == owner_ || (owner_ && GetAncestor(fg, GA_ROOTOWNER) == owner_);
    }
public:
    void ArmNowForTest(bool asForeground = false) { armedFrom_ = 0; foregroundForTest_ = asForeground; }
    bool ArmedForTest() const { return Armed(); }
private:
    Result Collect(int button) const {
        Result r; r.button = button; r.values = Values(); r.checked = spec_.checkValue;
        for (auto& c : spec_.checks) r.checks.push_back(c.value);
        r.select = spec_.accountsSelect ? spec_.accountSelected : spec_.sources.shown ? spec_.sources.selected : spec_.hasSelect ? spec_.select.index : -1;
        return r;
    }
    void Close(Result result) {
        if (!open_) return;
        if (choosing_) { if (hostMenu_) { if (hooks_.dismiss) hooks_.dismiss(); } else if (menu_) menu_->Cancel(); }
        open_ = false; busy_ = false; choosing_ = false;
        auto done = std::move(done_); done_ = nullptr;
        // Secrets never outlive the answer: the EDIT buffers and the spec's password values are overwritten now (F6).
        for (size_t i = 0; i < edits_.size(); ++i) if (spec_.fields[i].password) edits_[i].Wipe();
        for (auto& f : spec_.fields) if (f.password && !f.value.empty()) { SecureZeroMemory(f.value.data(), f.value.size() * sizeof(wchar_t)); f.value.clear(); }
        if (uia_.Listening()) uia_.Raise(GroupKey, UIA_Window_WindowClosedEventId);
        closing_ = true; fade_.Set(0, Motion::Now(), Motion::Milliseconds(static_cast<int>(P::exitMs)), false, Motion::Curve::EaseOut);
        EnableWindow(hwnd_, FALSE);
        HWND back = restore_ && IsWindow(restore_) ? restore_ : owner_;
        const bool hadFocus = !Cornered() || GetForegroundWindow() == hwnd_ || GetFocus() == hwnd_;
        if (hadFocus && !hiddenForTest_) { if (owner_) SetForegroundWindow(owner_); if (back) SetFocus(back); }
        if (hooks_.wake) hooks_.wake();
        if (done) done(result);
        for (auto& v : result.values) SecureZeroMemory(v.data(), v.size() * sizeof(wchar_t));
    }
    void FinishClosing() {
        closing_ = false; fade_.Snap(0); ReleaseMorph();
        if (hwnd_) ShowWindow(hwnd_, SW_HIDE);
        if (scrim_) ShowWindow(scrim_, SW_HIDE);
        if (hwnd_) EnableWindow(hwnd_, TRUE);
        DestroyEdits();
    }
    void Press(size_t index) {
        if (index >= spec_.buttons.size()) return;
        if (!Armed()) return;
        const Button b = spec_.buttons[index];
        if (ButtonDisabled(b)) return;
        if ((b.isDefault || b.id == AcceptButton) && (spec_.validate || !spec_.fields.empty())) {   // « Mettre à jour » (not default) is validated too
            submitted_ = true;
            if (spec_.validate) { fieldError_ = spec_.validate(Values()); if (!fieldError_.empty()) { Relayout(); FocusStop(FieldStop(0)); RefreshCaret(); return; } }
            if (Invalid()) { Relayout(); return; }
        }
        if (!b.closes) { if (spec_.onButton) spec_.onButton(b.id); return; }
        Close(Collect(b.id));
    }
    void Cancel() {
        if (busy_) return;
        for (auto& b : spec_.buttons) if (b.isCancel) { Close(Collect(b.id)); return; }
        Close(Collect(-1));
    }
    RECT ScreenOf(D2D1_RECT_F r) const { RECT s{Px(r.left), Px(r.top), Px(r.right), Px(r.bottom)}; MapWindowPoints(hwnd_, nullptr, reinterpret_cast<POINT*>(&s), 2); return s; }
    // Opens the list under the field (modal, like TrackPopupMenu). Échap / a click outside leave the
    // value as it was; the dialog may be closed or replaced meanwhile, then the answer is dropped.
    void ChooseSelect(bool keyboard) {
        if (!open_ || busy_ || choosing_ || !spec_.hasSelect || spec_.select.options.empty()) return;
        const Select select = spec_.select; const unsigned generation = generation_;
        const RECT anchor = ScreenOf(Find(SelectHit));
        keyboard_ = keyboard; focus_ = SelectHit; InvalidateRect(hwnd_, nullptr, FALSE);
        choosing_ = true; hostMenu_ = static_cast<bool>(hooks_.choose);
        int next = -1;
        if (hooks_.choose) next = hooks_.choose(select, anchor, keyboard);
        else {
            if (!menu_) { menu_ = std::make_unique<ContextMenu::Menu>(); menu_->Init(instance_, hwnd_, root_); }
            next = ChooseFromMenu(*menu_, select, anchor, keyboard, reduced_);
        }
        choosing_ = false;
        if (!open_ || generation != generation_ || !hwnd_ || !IsWindowVisible(hwnd_)) return;
        SetForegroundWindow(hwnd_); keyboard_ = keyboard; FocusStop(SelectHit);
        SetSelect(next);
    }
    void SetSelect(int index) {
        if (!spec_.select.Enabled(index) || index == spec_.select.index) return;
        spec_.select.index = index;
        if (spec_.select.details) { const auto d = spec_.select.details(index); for (size_t i = 0; i < d.size() && i < spec_.checks.size(); ++i) spec_.checks[i].detail = d[i]; }
        if (spec_.select.checks) {
            auto next = spec_.select.checks(index);
            if (next.size() == spec_.checks.size()) spec_.checks = std::move(next);   // same rows (stable hit ids), new state
        }
        error_.clear();
        Relayout();
        if (uia_.Listening()) for (size_t i = 0; i < spec_.checks.size(); ++i) uia_.Raise(CheckHit(i), UIA_ToggleToggleStatePropertyId);
    }
    void Activate(int hit, bool keyboard) {
        keyboard_ = keyboard;
        if (!open_ || !Enabled(hit)) return;
        if (hit >= 1000 && hit < 2000) Press(static_cast<size_t>(hit - 1000));
        else if (hit >= 2000 && hit < 2999) { auto& c = spec_.checks[static_cast<size_t>(hit - 2000)]; c.value = !c.value; focus_ = hit; InvalidateRect(hwnd_, nullptr, FALSE); if (uia_.Listening()) uia_.Raise(hit, UIA_ToggleToggleStatePropertyId); }
        else if (hit == SimpleCheckHit) { spec_.checkValue = !spec_.checkValue; focus_ = hit; InvalidateRect(hwnd_, nullptr, FALSE); }
        else if (hit == SelectHit) ChooseSelect(keyboard);
        else if (hit == StatusHit) { const Button b = spec_.status.button; if (b.closes) Close(Collect(b.id)); else if (spec_.onButton) spec_.onButton(b.id); }
        else if (hit >= 4000 && hit < 5000) Close(Collect(spec_.links[static_cast<size_t>(hit - 4000)].id));
        else if (hit >= 6200 && hit < 6900 && spec_.accountsSelect) {
            // Entrée on the selected row sends it (as the default button would); a click, ↑/↓ or Espace only select.
            const size_t i = static_cast<size_t>(hit - 6200);
            if (keyboard && static_cast<int>(i) == spec_.accountSelected && GetKeyState(VK_SPACE) >= 0) { for (size_t b = 0; b < spec_.buttons.size(); ++b) if (spec_.buttons[b].id == AcceptButton && !spec_.buttons[b].disabled) { Press(b); return; } }
            SelectAccount(i, keyboard);
        }
        else if (hit >= 6200 && hit < 6900) { if (spec_.accountsNavigate) { if (spec_.onButton) spec_.onButton(hit); } else { if (!Armed()) return; Result r = Collect(AcceptButton); r.select = hit - 6200; Close(r); } }   // a row that answers is armed like a button
        else if (hit == ManageHit) { if (!Armed()) return; Close(Collect(spec_.manageId)); }
        else if (hit >= 6900 && hit < 7000) ToggleReveal(static_cast<size_t>(hit - 6900));
        else if (hit == CloseHit) Cancel();
        else if (hit == NotesExpandHit) ExpandNotes();
        else if (IsRow(hit) || IsAddress(hit)) { if (spec_.onButton) spec_.onButton(hit); }
        else if (IsCategory(hit)) SetCategory(hit - 8000, keyboard);
        else if (IsSource(hit)) {
            const size_t i = static_cast<size_t>(hit - 8100);
            // Entrée / Espace on the selected source shares it (as the default button would); a click only selects.
            if (keyboard && static_cast<int>(i) == spec_.sources.selected) { for (size_t b = 0; b < spec_.buttons.size(); ++b) if (spec_.buttons[b].id == spec_.sources.acceptId) { Press(b); return; } }
            SelectSource(i, keyboard);
        }
    }
    bool Key(WPARAM key) {
        if (!open_) return false;
        const bool inEdit = EditIndex(GetFocus()) >= 0;
        switch (key) {
        case VK_ESCAPE: Cancel(); return true;
        case VK_TAB: Cycle(GetKeyState(VK_SHIFT) < 0); return true;
        case VK_RETURN: {
            keyboard_ = true;
            if (!inEdit && focus_ == SelectHit) { Activate(SelectHit, true); return true; }   // opens the list
            if (!inEdit && focus_ && !(focus_ >= 2000 && focus_ <= 2999)) { Activate(focus_, true); return true; }
            for (size_t i = 0; i < spec_.buttons.size(); ++i) if (spec_.buttons[i].isDefault && spec_.buttons[i].role != Role::Danger) { Press(i); return true; }
            return true;
        }
        case VK_SPACE: if (!inEdit && focus_) { Activate(focus_, true); return true; } return false;
        case VK_DOWN: case VK_UP: {
            const int step = key == VK_DOWN ? 1 : -1;
            if (!inEdit && IsSource(focus_)) return MoveSource(step * sourceColumns_);
            if (!inEdit && focus_ == SelectHit) { Activate(SelectHit, true); return true; }   // ↑/↓ open the list, never change silently
            if (!inEdit && ((focus_ >= 6200 && focus_ < 6900) || focus_ == ManageHit)) {   // B03: ↓ then Entrée
                std::vector<int> list; for (size_t i = 0; i < spec_.accounts.size(); ++i) if (!spec_.accounts[i].disabled) list.push_back(AccountHit(i)); if (!spec_.manageLabel.empty()) list.push_back(ManageHit);
                auto it = std::find(list.begin(), list.end(), focus_); int i = static_cast<int>(it - list.begin()) + step; i = std::clamp(i, 0, static_cast<int>(list.size()) - 1);
                if (spec_.accountsSelect && list[static_cast<size_t>(i)] != ManageHit) { SelectAccount(static_cast<size_t>(list[static_cast<size_t>(i)] - 6200), true); return true; }   // radio group: arrows move the selection, never send
                keyboard_ = true; FocusStop(list[static_cast<size_t>(i)]); return true;
            }
            if (!inEdit) { Scroll(step * DialogKit::Type::message.line); return true; }
            return false;
        }
        case VK_F4: if (!inEdit && focus_ == SelectHit) { Activate(SelectHit, true); return true; } return false;
        case VK_NEXT: case VK_PRIOR: if (!inEdit && AccountsScroll((key == VK_NEXT ? 1.f : -1.f) * (accountsView_.bottom - accountsView_.top - 50.f))) return true; if (!inEdit) { Scroll((key == VK_NEXT ? 1 : -1) * std::max(DialogKit::Type::message.line, messageHeight_ - DialogKit::Type::message.line)); return true; } return false;
        case VK_LEFT: case VK_RIGHT:
            if (!inEdit && IsCategory(focus_)) { SetCategory(focus_ - 8000 + (key == VK_LEFT ? -1 : 1), true); return true; }
            if (!inEdit && IsSource(focus_)) return MoveSource(key == VK_LEFT ? -1 : 1);
            if (!inEdit && focus_ >= 1000 && focus_ < 2000) { Cycle(key == VK_LEFT); return true; } return false;
        case VK_HOME: case VK_END: if (!inEdit && IsSource(focus_)) return MoveSource(key == VK_HOME ? -1000 : 1000); return false;
        }
        return false;
    }
    // Alt+↓ / Alt+↑ on the select open its list (combo box convention).
    bool AltKey(WPARAM key) {
        if (!open_ || (key != VK_DOWN && key != VK_UP) || focus_ != SelectHit || EditIndex(GetFocus()) >= 0) return false;
        Activate(SelectHit, true); return true;
    }
    // B05: the account rows shown at once, a row's rectangle at the current scroll, the scroll's end.
    size_t AccountsShown() const { return std::min(spec_.accounts.size(), static_cast<size_t>(std::max(1, accountRows_))); }
    D2D1_RECT_F AccountRow(size_t i) const { const float top = accountsView_.top + 50.f * static_cast<float>(i) - accountsScroll_; return {accountsView_.left, top, accountsView_.right, top + 48}; }
    float AccountsScrollMax() const { return std::max(0.f, 50.f * static_cast<float>(spec_.accounts.size() - AccountsShown())); }
    bool AccountsScroll(float dy) {
        if (AccountsScrollMax() <= 0) return false;
        const float s = std::clamp(accountsScroll_ + dy, 0.f, AccountsScrollMax());
        if (s != accountsScroll_) { accountsScroll_ = s; Build(); InvalidateRect(hwnd_, nullptr, FALSE); if (uia_.Listening()) uia_.ChildrenChanged(GroupKey); }
        return true;
    }
    // A focused row is brought fully into the viewport (Tab, ↑/↓).
    void AccountIntoView(int hit) {
        if (hit < 6200 || hit >= 6900 || AccountsScrollMax() <= 0) return;
        const D2D1_RECT_F row = AccountRow(static_cast<size_t>(hit - 6200));
        if (row.top < accountsView_.top) AccountsScroll(row.top - accountsView_.top);
        else if (row.bottom > accountsView_.bottom) AccountsScroll(row.bottom - accountsView_.bottom);
    }
    void Scroll(float dy) { if (notesGrowing_) return; const float max = std::max(0.f, messageFull_ - messageHeight_); const float s = std::clamp(scroll_ + dy, 0.f, max); if (s != scroll_) { scroll_ = s; notesBarAt_ = Motion::Now(); notesBarShown_ = true; InvalidateRect(hwnd_, nullptr, FALSE); } }
    // The notes' thin scroll bar: opaque while scrolling, then fades (reduced motion: hidden at once after the hold).
    float NotesBarAlpha(Motion::Time now) const {
        if (!notesBarShown_ || !NotesOn() || spec_.notes.collapsed || messageFull_ <= messageHeight_) return 0;
        const auto hold = notesBarAt_ + Motion::Milliseconds(NotesBoard::barHoldMs);
        if (now <= hold) return NotesFade(now, notesArriveAt_);   // N4: 120 ms in after the growth (1 otherwise)
        if (reduced_) return 0;
        return 1 - Motion::Fraction(now, hold, hold + Motion::Milliseconds(NotesBoard::barFadeMs));
    }
public:
    // --workspace-test runtime QA only: the pointer state of the button whose role is `role` (the real paint path
    // then renders it; a synthetic WM_MOUSEMOVE would be undone by TrackMouseEvent as the real cursor is elsewhere).
    bool PointerForTest(Role role, bool hover, bool press) {
        if (!hwnd_) return false;
        for (size_t i = 0; i < spec_.buttons.size(); ++i) if (spec_.buttons[i].role == role) { hover_ = hover || press ? ButtonHit(i) : 0; pressed_ = press ? ButtonHit(i) : 0; keyboard_ = false; Interact(); return true; }
        return false;
    }
private:
    void Interact() { motion_.SetInteraction(hover_, pressed_ == hover_ ? pressed_ : 0, Motion::Now()); for (size_t i = 0; i < edits_.size(); ++i) edits_[i].SetColor(FieldColor(i)); InvalidateRect(hwnd_, nullptr, FALSE); if (hooks_.wake) hooks_.wake(); }
    // ---- window procedures ----------------------------------------------------------------------
    static LRESULT CALLBACK EditProc(HWND h, UINT msg, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR data) {
        auto* self = reinterpret_cast<Dialog*>(data);
        switch (msg) {
        case WM_NCDESTROY: RemoveWindowSubclass(h, EditProc, 0x4D44); break;
        case WM_GETDLGCODE: return DefSubclassProc(h, msg, w, l) | DLGC_WANTALLKEYS;
        case WM_KEYDOWN: if (w == VK_RETURN && (l & (1 << 30))) return 0;   // review R4: a held Entrée (e.g. from the page's submit) never answers from a field
            if ((w == VK_ESCAPE || w == VK_TAB || w == VK_RETURN) && self->Key(w)) return 0; break;
        case WM_CHAR: if (w == L'\t' || w == L'\r' || w == 27) return 0; break;
        case WM_SETFOCUS: { const LRESULT r = DefSubclassProc(h, msg, w, l); self->focus_ = 0; self->RefreshCaret(); InvalidateRect(self->hwnd_, nullptr, FALSE); return r; }
        case WM_KILLFOCUS: InvalidateRect(self->hwnd_, nullptr, FALSE); break;
        case WM_LBUTTONDOWN: self->keyboard_ = false; break;
        case WM_MOUSEMOVE: { const int i = self->EditIndex(h); if (i >= 0 && self->hover_ != FieldStop(static_cast<size_t>(i))) { self->hover_ = FieldStop(static_cast<size_t>(i)); TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, h, 0}; TrackMouseEvent(&t); self->Interact(); } break; }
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
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); SetDCBrushColor(dc, Design::NativeGray(0)); FillRect(dc, &ps.rcPaint, static_cast<HBRUSH>(GetStockObject(DC_BRUSH))); EndPaint(h, &ps); return 0; }
        case WM_MOUSEACTIVATE: return MA_NOACTIVATEANDEAT;
        case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN:
            if (self && self->open_) { SetForegroundWindow(self->hwnd_); if (!self->focus_ && self->EditIndex(GetFocus()) < 0) self->FocusStop(self->InitialStop()); }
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
        case WM_PAINT: { PAINTSTRUCT ps; BeginPaint(h, &ps); Paint(); EndPaint(h, &ps); for (auto& e : edits_) NativeUI::EditBuffer::Flush(e.edit); return 0; }
        case WM_CTLCOLOREDIT: {
            HDC dc = reinterpret_cast<HDC>(w); const int i = EditIndex(reinterpret_cast<HWND>(l));
            if (i < 0) break;
            NativeUI::EditBuffer::Clip(reinterpret_cast<HWND>(l), dc);
            SetTextColor(dc, NativeUI::EditText()); SetBkColor(dc, edits_[static_cast<size_t>(i)].color); SetBkMode(dc, OPAQUE);
            return reinterpret_cast<LRESULT>(edits_[static_cast<size_t>(i)].brush);
        }
        case WM_COMMAND: if (HIWORD(w) == EN_CHANGE) Revalidate(); if (HIWORD(w) == EN_SETFOCUS || HIWORD(w) == EN_KILLFOCUS) InvalidateRect(h, nullptr, FALSE); return 0;
        case WM_MOUSEACTIVATE: return MA_ACTIVATE;
        case WM_ACTIVATE:
            // Anchored popovers dismiss when the user goes elsewhere (not for our own menu).
            if (LOWORD(w) == WA_INACTIVE && open_ && Anchored() && !choosing_) PostMessageW(h, WM_APP + 2, 0, 0);
            // A corner card shown without activation takes the keyboard once the user activates it (click, Alt+Tab).
            if (LOWORD(w) != WA_INACTIVE && open_ && Cornered() && GetFocus() != hwnd_) { if (!focus_) focus_ = InitialStop(); SetFocus(hwnd_); }
            return 0;
        case WM_APP + 2: if (open_ && Anchored() && !choosing_ && GetForegroundWindow() != hwnd_) Close(Collect(-1)); return 0;
        case WM_MOUSEMOVE: { TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, h, 0}; TrackMouseEvent(&t); int hit = HitAt(GET_X_LPARAM(l) * scale, GET_Y_LPARAM(l) * scale); if (!Enabled(hit)) hit = 0; if (hit != hover_) { hover_ = hit; Interact(); } return 0; }
        case WM_MOUSELEAVE: hover_ = 0; Interact(); return 0;
        case WM_LBUTTONDOWN: { keyboard_ = false; int hit = HitAt(GET_X_LPARAM(l) * scale, GET_Y_LPARAM(l) * scale); if (!Enabled(hit)) hit = 0; pressed_ = hit; if (hit) SetCapture(h); Interact(); return 0; }
        case WM_LBUTTONUP: { const int hit = HitAt(GET_X_LPARAM(l) * scale, GET_Y_LPARAM(l) * scale); const int was = pressed_; pressed_ = 0; if (GetCapture() == h) ReleaseCapture(); Interact(); if (was && was == hit) Activate(hit, false); return 0; }
        case WM_MOUSEWHEEL: if (AccountsScroll(-static_cast<float>(GET_WHEEL_DELTA_WPARAM(w)) / WHEEL_DELTA * 100.f)) return 0; Scroll(-static_cast<float>(GET_WHEEL_DELTA_WPARAM(w)) / WHEEL_DELTA * 3 * DialogKit::Type::message.line); return 0;
        case WM_KEYDOWN: if ((l & (1 << 30)) && (w == VK_RETURN || w == VK_SPACE)) return 0; if (Key(w)) return 0; break;   // auto-repeat of Entrée / Espace never activates
        case WM_SYSKEYDOWN: if (AltKey(w)) return 0; break;
        case WM_SETFOCUS: if (open_ && Cornered() && !restore_) { HWND from = reinterpret_cast<HWND>(w); restore_ = from && from != hwnd_ && !IsChild(hwnd_, from) ? from : nullptr; } InvalidateRect(h, nullptr, FALSE); return 0;
        case WM_DPICHANGED: if (open_) { MakeFont(); Place(false); } return 0;
        case WM_APP + 1: Activate(static_cast<int>(w), true); return 0;
        case WM_APP + 3: { const int k = static_cast<int>(w); if (IsCategory(k)) SetCategory(k - 8000, true); else if (IsSource(k)) SelectSource(static_cast<size_t>(k - 8100), true); return 0; }   // UIA Select: never shares
        case WM_DESTROY: if (open_) { open_ = false; auto done = std::move(done_); done_ = nullptr; if (done) done(Result{}); } uia_.Detach(); return 0;
        }
        return DefWindowProcW(h, msg, w, l);
    }
    // ---- paint ----------------------------------------------------------------------------------
    static Kit::Tone ToneOf(Role r) { switch (r) { case Role::Primary: return Kit::Tone::Primary; case Role::Danger: return Kit::Tone::Danger; case Role::Quiet: return Kit::Tone::Quiet; default: return Kit::Tone::Secondary; } }
    float SwitchOn(int hit, bool on, Motion::Time now) { const auto [it, first] = switches_.try_emplace(hit, .004f); if (first) it->second.Snap(on ? 1.f : 0.f); else if ((it->second.Target() > .5f) != on) it->second.Set(on ? 1.f : 0.f, now, .22f, reduced_); return it->second.Value(now); }
    float SpinTurn(Motion::Time now) const { return static_cast<float>(std::fmod(std::chrono::duration<double>(now - spinStart_).count(), 1.0)); }
    bool HasFocus() const { return assumeFocusForTest_ || GetFocus() == hwnd_; }
    bool Focused(int hit) const { return keyboard_ && focus_ == hit && HasFocus(); }
    D2D1_COLOR_F RowFill(int hit, Motion::Time now) const { const auto v = motion_.Visual(hit, now); return DialogKit::Mix(DialogKit::Gray(Design::Surface::hover, v.hover), DialogKit::Gray(Design::Surface::pressed), v.press); }
    void PaintHead(const Block& b, Motion::Time now) {
        const float left = b.r.left, cw = b.r.right - b.r.left; float y = b.r.top;
        if (spec_.logoTile) {
            auto centred = [&](const std::wstring& text, DialogKit::Style st, float top, D2D1_COLOR_F ink) { const float w = std::min(cw, kit_.Width(text, st)); kit_.Text(text, st, left + (cw - w) / 2, top, w + 1, ink); };
            const float x = left + (cw - LogoSize) / 2, top = y + LogoTop; FaeLogo::DrawTile(pc_->RenderTarget(), pc_->Factory(), {x, top, x + LogoSize, top + LogoSize});
            y = top + LogoSize + 16; centred(spec_.title, DialogKit::Type::title, y, DialogKit::White(1));
            centred(spec_.body, DialogKit::Type::body, y + DialogKit::Type::title.line + 2, DialogKit::White(P::body));
        } else if (!spec_.origin.empty()) {
            const D2D1_RECT_F icon{left, y + 2, left + 16, y + 18};
            if (!pc_->DrawSiteImage(spec_.favicon, icon)) pc_->Icon(L"favicon", icon, 16, P::body);
            kit_.Text(spec_.origin, DialogKit::Type::origin, left + 24, y, cw - 24 - (spec_.closeButton ? 32 : 0), DialogKit::White(P::origin));
        } else {
            if (spec_.tileGlyph) { kit_.Fill({left, y, left + 32, y + 32}, Design::Radius::control, DialogKit::Gray(Design::Surface::raised)); kit_.DrawGlyph(spec_.tileGlyph, {left, y, left + 32, y + 32}, 16, DialogKit::White(.8f)); }
            else if (spec_.headGlyph) kit_.DrawGlyph(spec_.headGlyph, {left, y + 2, left + 24, y + 18}, 16, DialogKit::White(P::body));
            const float tx = HeadLeft(), tw = HeadTextWidth(); y += TileTitleDrop();
            if (!spec_.title.empty()) { kit_.Text(spec_.title, TitleStyle(), tx, y, tw, DialogKit::White(1), true); y += kit_.Height(spec_.title, TitleStyle(), tw); }
            if (!spec_.subtitle.empty()) { y += 4; kit_.Text(spec_.subtitle, DialogKit::Type::detail, tx, y, tw, DialogKit::White(P::origin), true); y += kit_.Height(spec_.subtitle, DialogKit::Type::detail, tw); }
            if (!spec_.body.empty()) { y += 4; kit_.Text(spec_.body, DialogKit::Type::body, tx, y, tw, DialogKit::White(P::body), true);
                if (!spec_.bodyKeys.empty()) { if (BodyKeysInline(tw)) DrawBodyKeys(tx + std::ceil(kit_.Width(spec_.body, DialogKit::Type::body)), y); else DrawBodyKeys(tx - 4, y + kit_.Height(spec_.body, DialogKit::Type::body, tw) + 4); }
                y += kit_.Height(spec_.body, DialogKit::Type::body, tw); if (!spec_.bodyKeys.empty() && !BodyKeysInline(tw)) y += 4 + 20; }
            if (!spec_.footnote.empty()) { y += 8; kit_.Text(spec_.footnote, DialogKit::Type::body, tx, y, tw, DialogKit::White(P::muted), true); }
        }
        if (spec_.closeButton) {
            PaintClose(now);
        }
    }
    void PaintActions(Motion::Time now) {
        for (size_t i = 0; i < spec_.buttons.size(); ++i) {
            const auto& b = spec_.buttons[i]; const auto v = motion_.Visual(ButtonHit(i), now); const auto r = Find(ButtonHit(i));
            if (b.leading) {   // text action (B04 « Jamais pour ce site »): 14 Medium 70 %, white on hover
                if (Focused(ButtonHit(i))) kit_.Ring(r, P::buttonRadius, DialogKit::Focus());
                kit_.Text(b.label, DialogKit::Type::button, r.left + 4, r.top + 7, r.right - r.left, b.role == Role::Danger ? DialogKit::Mix(DialogKit::Danger(), DialogKit::Rgb(P::dangerLift), v.hover) : DialogKit::White(P::quietText + (1 - P::quietText) * v.hover));
                continue;
            }
            const bool working = busy_ && b.id == AcceptButton && !busyLabel_.empty();
            if (working) {   // « Effacement… » in the button that started it
                kit_.Button(r, L"", Kit::Tone::Secondary, 0, 0, false, false);
                const float tw = std::min(kit_.Width(busyLabel_, DialogKit::Type::button), r.right - r.left - 40), x = (r.left + r.right - tw - 24) / 2, my = (r.top + r.bottom) / 2;
                kit_.Spinner({x, my - 8, x + 16, my + 8}, reduced_ ? .125f : SpinTurn(now), Design::Lavender());
                kit_.Text(busyLabel_, DialogKit::Type::button, x + 24, my - DialogKit::Type::button.line / 2, tw + 1, DialogKit::White(1));
            } else kit_.Button(r, b.label, ToneOf(b.role), v.hover, v.press, Focused(ButtonHit(i)), ButtonDisabled(b), ButtonTextRoom(b));
        }
    }
    // Fictitious thumbnails (B08 demo), drawn locally: no capture of the desktop or of any window.
    // 0 document, 1 dark app, 2 desktop, 3 spreadsheet, 4 browser, 5 call.
    void PaintThumbnail(int art, D2D1_RECT_F t) {
        auto hex = [](unsigned v) { return DialogKit::Rgb(v); };
        const float w = t.right - t.left, h = t.bottom - t.top;
        auto bar = [&](float x, float y, float bw, float bh, unsigned c) { if (y + bh > h - 2) return; kit_.Fill({t.left + x, t.top + y, t.left + x + bw, t.top + y + bh}, 2, hex(c)); };
        switch (art % 6) {
        case 0: kit_.Fill(t, Design::Radius::Of(4), hex(0xE9ECEF)); bar(8, 8, std::round(w * .7f) - 16, 8, 0xC5CBD3); bar(8, 22, std::round(w * .9f) - 16, 6, 0xD6DBE1); bar(8, 34, std::round(w * .8f) - 16, 6, 0xD6DBE1); bar(8, 46, std::round(w * .6f) - 16, 6, 0xD6DBE1); break;
        case 1: kit_.Fill(t, Design::Radius::Of(4), hex(0x2B2D31)); bar(8, 8, std::round(w * .5f) - 16, 8, 0x4A4D55); bar(8, 22, std::round(w * .85f) - 16, 6, 0x3A3D44); break;
        case 2: kit_.Fill(t, Design::Radius::Of(4), hex(0x1F3A5F)); kit_.Fill({t.left, t.bottom - 10, t.right, t.bottom}, 0, hex(0x14243B)); bar(8, 8, 14, 14, 0x3D5A80); bar(8, 28, 14, 14, 0x3D5A80); bar(w / 2 - 20, h * .25f, 40, h * .35f, 0x2E4B73); break;
        case 3: { kit_.Fill(t, Design::Radius::Of(4), hex(0xF4F6F8)); kit_.Fill({t.left, t.top, t.right, t.top + 10}, 0, hex(0x2F6B4F)); for (float y = 16; y < h - 4; y += 9) kit_.Fill({t.left + 4, t.top + y, t.right - 4, t.top + y + 1}, 0, hex(0xD6DBE1)); for (float x = w / 4; x < w - 4; x += w / 4) kit_.Fill({t.left + x, t.top + 12, t.left + x + 1, t.bottom - 4}, 0, hex(0xD6DBE1)); break; }
        case 4: kit_.Fill(t, Design::Radius::Of(4), hex(0x1D1D1D /* Surface::panel level */)); kit_.Fill({t.left, t.top, t.right, t.top + 12}, 0, hex(0x292929)); bar(6, 3, 30, 6, 0x3E3E3E); bar(8, 20, std::round(w * .55f), 8, 0x3E3E3E); bar(8, 34, w - 16, std::max(8.f, h - 42), 0x232323); break;
        default: { kit_.Fill(t, Design::Radius::Of(4), hex(0x202124)); const float cwh = (w - 18) / 2, chh = (h - 18) / 2; bar(6, 6, cwh, chh, 0x3C4043); bar(12 + cwh, 6, cwh, chh, 0x35363A); bar(6, 12 + chh, cwh, chh, 0x35363A); bar(12 + cwh, 12 + chh, cwh, chh, 0x3C4043); break; }
        }
    }
    // ---- « Nouveautés » paint ------------------------------------------------------------------------
    void PaintNotes(Motion::Time now) {
        namespace N = NotesBoard;
        auto* t = pc_->RenderTarget(); const bool mini = spec_.notes.collapsed;
        // Head: logo slot, title (design line box 14 centred in the 20 row: same baseline as a 20 line), close.
        for (const auto& b : blocks_) if (b.type == B::NoteHead) {
            const D2D1_RECT_F slot{b.r.left, b.r.top, b.r.left + N::logo, b.r.top + N::logo};
            FaeLogo::Draw(t, pc_->Factory(), slot, N::logo);
            kit_.Text(spec_.title, N::titleStyle, b.r.left + N::indent, b.r.top, b.r.right - b.r.left - N::indent - (N::close + 8), DialogKit::White(N::title));
        }
        const float subIn = NotesFade(now, notesExpandAt_);   // N4: 120 ms in from the click (1 for a card opened Full)
        for (const auto& b : blocks_) {   // fixed under the title, never scrolled
            if (b.type == B::NoteSubtitle) kit_.Text(spec_.notes.subtitle, N::subtitleStyle, b.r.left + N::indent, b.r.top, b.r.right - b.r.left - N::indent, DialogKit::White(N::subtitle * subIn));
            else if (b.type == B::NoteHeadRule) kit_.Fill(b.r, 0, DialogKit::Rgb(0xDDDDDD, N::rule * subIn));
        }
        {
            PaintClose(now);
        }
        // Body: clipped inside the border (Mini: overflow clip) or under the head when the Full view scrolls.
        const bool scrolls = !mini && messageFull_ > messageHeight_;
        const float shift = NotesBodyShift(now);   // N4: the body descends under the subtitle with the height's spring
        const D2D1_RECT_F clip = scrolls ? D2D1_RECT_F{1, notesBodyTop_ + std::min(0.f, shift), width_ - 1, height_ - 1} : D2D1_RECT_F{1, 1, width_ - 1, height_ - 1};
        t->PushAxisAlignedClip(clip, D2D1_ANTIALIAS_MODE_ALIASED);
        const float dy = (scrolls ? -scroll_ : 0) + shift;
        for (const auto& b : blocks_) {
            const D2D1_RECT_F r{b.r.left, b.r.top + dy, b.r.right, b.r.bottom + dy};
            if (r.bottom < clip.top || r.top > clip.bottom) continue;
            if (b.type == B::NoteRule) kit_.Fill(r, 0, DialogKit::Rgb(0xDDDDDD, N::rule));
            else if (b.type == B::NoteText) {
                const auto& line = noteLines_[b.index]; const auto& sec = spec_.notes.sections[line.section];
                if (line.item < 0) {
                    if (sec.fixed) kit_.DrawGlyph(N::fixed, {r.left, r.top, r.left + 20, r.top + 20}, 20, DialogKit::White(N::glyph), 0, 160);
                    else kit_.DrawGlyph(N::added, {r.left, r.top, r.left + 20, r.top + 20}, 20, DialogKit::White(N::glyph), 1.6f, 160, 49.704f);
                    kit_.Text(sec.title, N::headingStyle, r.left + N::indent, r.top, line.width, DialogKit::White(N::heading));
                } else {
                    kit_.DrawGlyph(sec.fixed ? N::check : N::plus, {r.left + 2, r.top + 2, r.left + 2 + N::bullet, r.top + 2 + N::bullet}, N::bullet, DialogKit::White(N::glyph), 0, 128);
                    kit_.Text(sec.items[static_cast<size_t>(line.item)], N::itemStyle, r.left + N::indent, r.top, line.width + 1, DialogKit::White(N::item), true);
                }
            }
        }
        t->PopAxisAlignedClip();
        // N4: the Mini's 128 footer fade stays at the bottom while the card grows (the text fades into it, never cut),
        // then crossfades in 120 ms to the 48 one; the « Voir tout » button fades out in 120 ms from the click.
        const float arrived = notesGrowing_ ? 0.f : NotesFade(now, notesArriveAt_);
        if (scrolls && arrived > 0) {
            // 48 DIP at the bottom inside the border, #171717 from transparent to opaque, over the body.
            const float c = Design::Surface::panel, top = height_ - 1 - N::fade;
            const D2D1_GRADIENT_STOP stops[] = {{0, Design::Tone(c, 0)}, {1, Design::Tone(c, arrived)}};
            ID2D1GradientStopCollection* list = nullptr; ID2D1LinearGradientBrush* fade = nullptr;
            if (SUCCEEDED(t->CreateGradientStopCollection(stops, 2, &list)) && SUCCEEDED(t->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({0, top}, {0, height_ - 1}), list, &fade)))
                t->FillRectangle({1, top, width_ - 1, height_ - 1}, fade);
            if (fade) fade->Release();
            if (list) list->Release();
            // the thin bar, 4 from the right edge, from 84 in the padding box (5 under the head's rule) to 4 above
            // the bottom, only while scrolling.
            const float alpha = NotesBarAlpha(now);
            if (alpha > 0) {
                const float x1 = width_ - 1 - N::barRight, trackTop = notesBodyTop_ + 5, trackBottom = height_ - 1 - N::barRight;
                const float track = std::max(0.f, trackBottom - trackTop), thumb = std::min(track, std::max(16.f, track * messageHeight_ / messageFull_));
                const float at = (track - thumb) * scroll_ / std::max(1.f, messageFull_ - messageHeight_);
                kit_.Fill({x1 - N::bar, trackTop + at, x1, trackTop + at + thumb}, N::barRadius, DialogKit::Rgb(N::barInk, alpha));
            }
        }
        if (mini || arrived < 1) {
            // #171717 from transparent (top of the 128 DIP overlay) to opaque at 55.98 %, over the content.
            const float top = NotesFooterTop(), c = Design::Surface::panel, a = mini ? 1.f : 1 - arrived;
            const D2D1_GRADIENT_STOP stops[] = {{0, Design::Tone(c, 0)}, {N::footerSolid, Design::Tone(c, a)}, {1, Design::Tone(c, a)}};
            ID2D1GradientStopCollection* list = nullptr; ID2D1LinearGradientBrush* fade = nullptr;
            if (SUCCEEDED(t->CreateGradientStopCollection(stops, 3, &list)) && SUCCEEDED(t->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({0, top}, {0, height_}), list, &fade)))
                t->FillRectangle({1 - N::footerInset, top, width_ - 1 + N::footerInset, height_}, fade);
            if (fade) fade->Release();
            if (list) list->Release();
        }
        if (mini) {
            const auto r = Find(NotesExpandHit); const auto v = motion_.Visual(NotesExpandHit, now);
            kit_.Button(r, spec_.notes.showAll, Kit::Tone::Secondary, v.hover, v.press, Focused(NotesExpandHit), false);
        } else if (const float out = 1 - NotesFade(now, notesExpandAt_); out > 0) {   // leaving: drawn only, no longer a hit
            const float bl = 1 - N::footerInset + 16, br = width_ - 1 + N::footerInset - 16, top = height_ + notesMiniButtonTop_;
            ID2D1Layer* layer = nullptr;
            if (SUCCEEDED(t->CreateLayer(nullptr, &layer))) {
                t->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), out), layer);
                kit_.Button({std::round(bl), top, std::round(br), top + P::button}, spec_.notes.showAll, Kit::Tone::Secondary, 0, 0, false, false);
                t->PopLayer(); layer->Release();
            }
        }
    }
    // The one close of the dialogs and panels: bare, a 32 DIP target, a plate only under the pointer and a ring
    // only once the keyboard is on it (opening from the keyboard focuses it without framing it).
    static D2D1_RECT_F CloseAround(float cx, float cy) { const float h = Design::Size::control / 2; return {cx - h, cy - h, cx + h, cy + h}; }
    void PaintClose(Motion::Time now) {
        const auto r = Find(CloseHit); const auto v = motion_.Visual(CloseHit, now);
        if (v.hover > 0 || v.press > 0) kit_.Fill(r, Design::Radius::r8, RowFill(CloseHit, now));
        kit_.DrawGlyph(DialogKit::Glyph::close, r, 14, DialogKit::White(Design::Text::secondary + (1 - Design::Text::secondary) * std::max(v.hover, v.press)));
        if (Focused(CloseHit) && !opening_) kit_.Ring(r, Design::Radius::r8, DialogKit::Focus());
    }
    void Paint() {
        if (pc_ == &chrome_ && !chrome_.RenderTarget()) chrome_.Resize();
        auto* t = pc_->RenderTarget(); if (!t || !pc_->SolidBrush()) return;
        const auto now = Motion::Now(); const float c = Design::Surface::panel;
        t->BeginDraw(); t->Clear(Design::Tone(c, 1));
        if (NotesOn()) {
            // Mini: the overlay covers the bottom border row (design bottom -1), so the frame is drawn first.
            if (spec_.notes.collapsed) if (!NativeUI::EdgeByWindows()) kit_.Ring({0, 0, width_, height_}, P::radius, DialogKit::White(NotesBoard::border));
            PaintNotes(now);
            if (!spec_.notes.collapsed) if (!NativeUI::EdgeByWindows()) kit_.Ring({0, 0, width_, height_}, P::radius, DialogKit::White(NotesBoard::border));
            if (t->EndDraw() == D2DERR_RECREATE_TARGET && pc_ == &chrome_) { kit_.Release(); chrome_.RecreateTarget(); }
            return;
        }
        const bool morphing = morphFrom_ && pc_ == &chrome_;
        if (morphing) {   // QA Fenêtres 24 / 18: the content before, whole; the new one fades in over it (same pixels stay put)
            t->DrawBitmap(morphFrom_, D2D1::RectF(0, 0, morphFrom_->GetSize().width, morphFrom_->GetSize().height));
            t->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), MorphMix(now)), nullptr);
            const float c2 = Design::Surface::panel; t->FillRectangle(D2D1::RectF(0, 0, width_, std::max(height_, morphHeight_)), (pc_->SolidBrush()->SetColor(Design::Tone(c2, 1)), pc_->SolidBrush()));
        }
        for (const auto& b : blocks_) {
            const float left = b.r.left, right = b.r.right, cw = right - left;
            switch (b.type) {
            case B::Badge: kit_.Badge(left, b.r.top, TR(demo_badge)); break;
            case B::Head: PaintHead(b, now); break;
            case B::Hero: for (const auto& l : spec_.hero) kit_.DrawLayer(l.d, b.r.left, b.r.top, spec_.heroSize, spec_.heroView, DialogKit::Rgb(l.top), DialogKit::Rgb(l.bottom), l.y1, l.y2); break;
            case B::Message: {
                const D2D1_RECT_F clip = b.r;
                kit_.Text(spec_.message, DialogKit::Type::message, left, b.r.top - scroll_, cw, DialogKit::White(1), true, &clip);
                if (messageFull_ > messageHeight_) {   // discreet scroll position (not in the design: says more text exists)
                    const float track = messageHeight_, thumb = std::max(16.f, track * messageHeight_ / messageFull_);
                    const float at = (track - thumb) * scroll_ / std::max(1.f, messageFull_ - messageHeight_);
                    kit_.Fill({right + 6, b.r.top + at, right + 8, b.r.top + at + thumb}, 1, DialogKit::White(.2f));
                }
                break;
            }
            case B::Notice: {
                const auto& n = spec_.notices[b.index];
                if (n.boxed) {
                    kit_.Fill(b.r, P::fieldRadius, DialogKit::Hollow());
                    if (n.glyph) kit_.DrawGlyph(n.glyph, {left + 10, b.r.top + 8 + 2, left + 24, b.r.top + 8 + 16}, 14, DialogKit::White(P::body));
                    kit_.Text(n.text, DialogKit::Type::detail, left + 32, b.r.top + 8, cw - 42, DialogKit::White(P::secondaryText), true);
                } else {
                    const auto ln = SecondaryLane();
                    kit_.DrawGlyph(n.glyph ? n.glyph : DialogKit::Glyph::info, {left + ln.left, b.r.top + 2, left + ln.left + ln.width, b.r.top + 16}, 14, DialogKit::White(P::muted));
                    kit_.Text(n.text, DialogKit::Type::detail, left + ln.text, b.r.top, cw - ln.text, DialogKit::White(P::origin), true);
                }
                break;
            }
            case B::Rows: {
                float ry = b.r.top;
                for (size_t i = 0; i < spec_.rows.size(); ++i) {
                    const auto& row = spec_.rows[i];
                    if (row.toggle >= 0) {   // row: hover / focus on the whole row, 28 x 16 switch at its end
                        const D2D1_RECT_F rr{left, ry, right, ry + 32}; const auto v = motion_.Visual(RowHit(i), now);
                        if (row.toggle == 1 && (v.hover > 0 || v.press > 0)) kit_.Fill(rr, P::rowRadius, RowFill(RowHit(i), now));
                        kit_.Switch({left, ry, right - 4, ry + 32}, SwitchOn(RowHit(i), row.toggle == 1, now), v.hover);
                        if (Focused(RowHit(i))) kit_.Ring(rr, P::rowRadius, DialogKit::Focus());
                    }
                    if (row.glyph) kit_.DrawGlyph(row.glyph, {left + 4, ry + 4, left + 28, ry + 28}, 16, DialogKit::White(row.toggle >= 0 ? 0xB3 / 255.f : P::body));
                    if (!row.sentence.empty()) {   // QA Fenêtres 24 / 18: label, sentence under it, state on the right
                        const float sw = SentenceWidth(row), tw = row.trailing.empty() ? 0 : kit_.Width(row.trailing, DialogKit::Type::body);
                        kit_.Text(row.label, DialogKit::Type::field, left + 36, ry + 6, sw, DialogKit::White(1.f));
                        kit_.Text(row.sentence, DialogKit::Type::detail, left + 36, ry + 6 + DialogKit::Type::field.line + 2, sw, DialogKit::White(P::muted), true);
                        if (tw > 0) kit_.Text(row.trailing, DialogKit::Type::body, right - 4 - tw, ry + 6, tw + 1, DialogKit::White(P::muted));
                        ry += RowHeight(i) + 4;
                        continue;
                    }
                    const float tw = row.trailing.empty() ? 0 : kit_.Width(row.trailing, DialogKit::Type::detail);
                    const float tail = (tw > 0 ? tw + 16 : 0) + (row.toggle >= 0 ? 38 + 12 : 0);
                    kit_.Text(row.label, DialogKit::Type::field, left + 36, ry + 6, cw - 36 - tail, DialogKit::White(row.toggle == 0 ? P::muted : 1.f));
                    if (tw > 0) kit_.Text(row.trailing, DialogKit::Type::detail, right - 8 - tw - (row.toggle >= 0 ? 38 + 8 : 0), ry + 7, tw + 1, row.trailing == TR(demo_in_progress) ? DialogKit::AccentColor() : DialogKit::White(P::origin));
                    if (!row.note.empty()) kit_.Text(row.note, DialogKit::Type::body, left + 36, ry + 32, cw - 36, DialogKit::White(P::muted), true);
                    ry += RowHeight(i) + 4;
                }
                break;
            }
            case B::Segments: {
                const auto& sp = spec_.sources;
                kit_.Fill(b.r, Design::Radius::Of(12), DialogKit::Hollow());
                for (size_t i = 0; i < sp.categories.size(); ++i) {
                    const auto r = Find(CategoryHit(i)); const auto v = motion_.Visual(CategoryHit(i), now); const bool on = static_cast<int>(i) == sp.category;
                    if (on) kit_.Fill(r, Design::Radius::control, DialogKit::Gray(Design::Surface::selected));
                    else if (v.hover > 0) kit_.Fill(r, Design::Radius::control, DialogKit::White(.04f * v.hover));
                    const float tw = kit_.Width(sp.categories[i], DialogKit::Type::button);
                    kit_.Text(sp.categories[i], DialogKit::Type::button, (r.left + r.right - tw) / 2, r.top + 5, tw + 2, DialogKit::White(on ? 1.f : 0x99 / 255.f));
                    if (Focused(CategoryHit(i))) kit_.Ring(r, Design::Radius::Of(4), DialogKit::Focus());
                }
                break;
            }
            case B::Sources: {
                const auto& sp = spec_.sources; const auto vis = VisibleSources();
                if (vis.empty()) {
                    kit_.Fill(b.r, Design::Radius::Of(8), DialogKit::White(.03f));
                    const float tw = std::min(cw - 32, kit_.Width(sp.empty, DialogKit::Type::detail));
                    kit_.Text(sp.empty, DialogKit::Type::detail, left + (cw - tw) / 2, b.r.top + (b.r.bottom - b.r.top - 18) / 2, tw + 2, DialogKit::White(P::muted));
                    break;
                }
                for (size_t i : vis) {
                    const auto r = Find(SourceHit(i)); const auto v = motion_.Visual(SourceHit(i), now); const bool on = static_cast<int>(i) == sp.selected;
                    if (on) { kit_.Fill(r, Design::Radius::field, DialogKit::Gray(Design::Surface::selected)); kit_.Ring(r, Design::Radius::field, DialogKit::Focus()); }
                    else if (v.hover > 0 || v.press > 0) kit_.Fill(r, Design::Radius::field, DialogKit::White(.05f * std::max(v.hover, v.press)));
                    const D2D1_RECT_F thumb{r.left + 6, r.top + 6, r.right - 6, r.bottom - 6 - 18 - 6};
                    PaintThumbnail(sp.items[i].art, thumb);
                    kit_.Text(sp.items[i].title, DialogKit::Type::detail, r.left + 6, thumb.bottom + 6, r.right - r.left - 12, DialogKit::White(on ? 1.f : 0xB3 / 255.f), false, &r);
                    if (Focused(SourceHit(i))) kit_.Ring({r.left - 2, r.top - 2, r.right + 2, r.bottom + 2}, Design::Radius::Of(8), DialogKit::Focus());
                }
                break;
            }
            case B::Select: {
                const auto r = Find(SelectHit); const auto v = motion_.Visual(SelectHit, now);
                kit_.Text(spec_.select.label, DialogKit::Type::body, left, r.top + 6, r.left - left - 8, DialogKit::White(P::body));
                kit_.Fill(r, P::rowRadius, DialogKit::Mix(DialogKit::Mix(DialogKit::Hollow(), DialogKit::Gray(Design::Surface::raised), v.hover), DialogKit::Gray(Design::Surface::hover), v.press));
                const std::wstring value = spec_.select.index >= 0 && spec_.select.index < static_cast<int>(spec_.select.options.size()) ? spec_.select.options[static_cast<size_t>(spec_.select.index)] : L"";
                float textLeft = r.left + 10;
                const size_t at = static_cast<size_t>(std::max(spec_.select.index, 0));
                const bool hasLogo = (at < spec_.select.images.size() && spec_.select.images[at]) || (at < spec_.select.icons.size() && !spec_.select.icons[at].empty());
                if (hasLogo) {   // decorative: the field's UIA name is the option's text
                    const D2D1_RECT_F logo{textLeft, r.top + 8, textLeft + 16, r.top + 24};
                    if (!(at < spec_.select.images.size() && pc_->DrawSiteImage(spec_.select.images[at], logo, busy_ ? P::disabled : 1)) && at < spec_.select.icons.size() && !spec_.select.icons[at].empty())
                        pc_->Icon(spec_.select.icons[at].c_str(), logo, 16, busy_ ? P::disabled : P::body);
                    textLeft += 16 + 8;
                }
                kit_.Text(value, DialogKit::Type::body, textLeft, r.top + 6, r.right - textLeft - 8 - 14 - 8, DialogKit::White(busy_ ? P::disabled : 1));
                kit_.DrawGlyph(DialogKit::Glyph::caretDown, {r.right - 8 - 14, r.top + 9, r.right - 8, r.top + 23}, 14, DialogKit::White(P::muted));
                if (Focused(SelectHit)) kit_.Ring(r, P::rowRadius, DialogKit::Focus());
                break;
            }
            case B::Checks: {
                for (size_t i = 0; i < spec_.checks.size(); ++i) {
                    const auto& ck = spec_.checks[i]; const auto r = Find(CheckHit(i)); const auto v = motion_.Visual(CheckHit(i), now);
                    ID2D1Layer* layer = nullptr;
                    if ((ck.disabled || busy_) && SUCCEEDED(t->CreateLayer(nullptr, &layer))) t->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), .5f), layer);
                    if (i) kit_.Fill({r.left, r.top, r.right, r.top + kit_.Pixel()}, 0, DialogKit::Rule());
                    const float tw = cw - 38 - 12, ty = ck.detail.empty() ? (r.top + r.bottom - 20) / 2 : r.top + 7;
                    kit_.Text(ck.label, DialogKit::Type::body, left, ty, tw, DialogKit::White(1));
                    if (!ck.detail.empty()) kit_.Text(ck.detail, {13, 18}, left, ty + 20, tw, DialogKit::White(P::muted));
                    kit_.Switch(r, SwitchOn(CheckHit(i), ck.value, now), v.hover);
                    if (layer) { t->PopLayer(); layer->Release(); }
                    if (Focused(CheckHit(i))) kit_.FocusFrame(Kit::SwitchBox(r), Design::Radius::Of(10));
                }
                break;
            }
            case B::Field: {
                const size_t i = b.index; const auto& f = spec_.fields[i]; const float top = fieldTops_[i];
                const bool labeled = !f.label.empty();
                if (labeled) kit_.Text(f.label, DialogKit::Type::detail, left, b.r.top, cw, DialogKit::White(P::body));
                const D2D1_RECT_F box{left, top, right, top + P::field};
                const std::wstring err = i == 0 && !fieldError_.empty() ? fieldError_ : f.error;
                const bool focus = i < edits_.size() && GetFocus() == edits_[i].edit;
                kit_.Fill(box, P::fieldRadius, DialogKit::Hollow());
                if (!err.empty()) kit_.Ring(box, P::fieldRadius, DialogKit::Danger()); else if (focus) kit_.Ring(box, P::fieldRadius, DialogKit::Focus());
                if (f.reveal) {
                    const auto r = Find(RevealHit(i)); const auto rv = motion_.Visual(RevealHit(i), now);
                    if (rv.hover > 0 || rv.press > 0) kit_.Fill(r, Design::Radius::inset, RowFill(RevealHit(i), now));
                    kit_.DrawGlyph(DialogKit::Glyph::eye, r, 16, DialogKit::White(i < revealed_.size() && revealed_[i] ? 1 : P::origin));
                    if (Focused(RevealHit(i))) kit_.Ring(r, Design::Radius::inset, DialogKit::Focus());
                }
                if (!err.empty()) {
                    const auto style = labeled ? DialogKit::Type::detail : DialogKit::Type::body; const float g = labeled ? 14.f : 16.f;
                    const float ey = top + P::field + (labeled ? 6 : 8);
                    kit_.DrawGlyph(DialogKit::Glyph::warning, {left, ey + (style.line - g) / 2, left + g, ey + (style.line + g) / 2}, g, DialogKit::Danger());
                    kit_.Text(err, style, left + g + 6, ey, cw - g - 6, DialogKit::Danger(), true);
                }
                break;
            }
            case B::Info: {
                const auto& info = spec_.infos[b.index];
                kit_.Fill(b.r, P::fieldRadius, DialogKit::Hollow());
                kit_.DrawGlyph(info.glyph ? info.glyph : DialogKit::Glyph::download, {left + 8, b.r.top + 8, left + 24, b.r.top + 24}, 16, DialogKit::White(P::muted));
                const float tw = info.trailing.empty() ? 0 : kit_.Width(info.trailing, DialogKit::Type::detailTabular);
                kit_.Text(info.text, DialogKit::Type::detail, left + 32, b.r.top + 7, cw - 40 - tw - 8, DialogKit::White(P::link));
                if (tw > 0) kit_.Text(info.trailing, DialogKit::Type::detailTabular, right - 8 - tw, b.r.top + 7, tw + 1, DialogKit::White(P::muted));
                break;
            }
            case B::InfoMore: kit_.Text(spec_.infosMore, DialogKit::Type::detail, left, b.r.top, cw, DialogKit::White(P::muted)); break;
            case B::Status: {
                const float sy = b.r.top;
                kit_.Fill(b.r, P::fieldRadius, DialogKit::Hollow());
                const float sh = b.r.bottom - b.r.top, iy = sy + (sh - 16) / 2;
                const D2D1_RECT_F icon{left + 10, iy, left + 26, iy + 16};
                switch (spec_.status.icon) {
                case StatusIcon::Check: kit_.DrawGlyph(DialogKit::Glyph::checkCircle, icon, 16, DialogKit::White(.7f)); break;
                case StatusIcon::Download: kit_.DrawGlyph(DialogKit::Glyph::download, icon, 16, DialogKit::White(.7f)); break;
                case StatusIcon::Warning: kit_.DrawGlyph(DialogKit::Glyph::warning, icon, 16, DialogKit::Danger()); break;
                case StatusIcon::Busy: kit_.Spinner(icon, reduced_ ? .125f : SpinTurn(now)); break;
                case StatusIcon::None: break;
                }
                const float tw = StatusTextWidth(), textH = spec_.status.detail.empty() ? 20 : StatusTextHeight(), ty = sy + std::round((sh - textH) / 2);
                kit_.Text(spec_.status.title, DialogKit::Type::body, left + 34, ty, tw, DialogKit::White(1));
                if (!spec_.status.detail.empty()) kit_.Text(spec_.status.detail, DialogKit::Type::detail, left + 34, ty + 20, tw, DialogKit::White(P::muted), true);
                if (spec_.status.hasButton) { const auto v = motion_.Visual(StatusHit, now); const auto& sb = spec_.status.button; kit_.Button(Find(StatusHit), sb.label, ToneOf(sb.role), v.hover, v.press, Focused(StatusHit), sb.disabled || busy_); }
                break;
            }
            case B::Addresses:   // QA Fenêtres 18: hover / press like the other popover rows, radius 4
                for (size_t i = 0; i < spec_.addresses.size(); ++i) {
                    const auto r = Find(AddressHit(i)); const auto v = motion_.Visual(AddressHit(i), now);
                    if (v.hover > 0 || v.press > 0) kit_.Fill(r, Design::Radius::Of(4), RowFill(AddressHit(i), now));
                    const float tw = r.right - r.left - 4 - 6 - 14 - 4;
                    kit_.Text(spec_.addresses[i], DialogKit::Type::detail, r.left + 4, r.top + 5, tw, DialogKit::White(P::body));
                    kit_.DrawGlyph(DialogKit::Glyph::external, {r.right - 4 - 14, r.top + 7, r.right - 4, r.top + 21}, 14, DialogKit::White(P::muted));
                    if (Focused(AddressHit(i))) kit_.Ring(r, Design::Radius::Of(4), DialogKit::Focus());
                }
                break;
            case B::Links:
                for (size_t i = 0; i < spec_.links.size(); ++i) {
                    const auto r = Find(LinkHit(i)); const auto v = motion_.Visual(LinkHit(i), now);
                    if (v.hover > 0 || v.press > 0) kit_.Fill(r, P::rowRadius, RowFill(LinkHit(i), now));
                    kit_.Text(spec_.links[i].label, DialogKit::Type::body, r.left + 8, r.top + 6, cw - 8 - 4 - 14 - 8, DialogKit::White(P::link + (1 - P::link) * v.hover));
                    kit_.DrawGlyph(DialogKit::Glyph::caretRight, {r.right - 4 - 14, r.top + 9, r.right - 4, r.top + 23}, 14, DialogKit::White(P::muted + (P::body - P::muted) * v.hover));
                    if (Focused(LinkHit(i))) kit_.Ring(r, P::rowRadius, DialogKit::Focus());
                }
                break;
            case B::Accounts: {
                const float lane = spec_.accounts.empty() ? 0.f : 8.f;   // rows are indented for their hover plate; an empty list has none: one left edge
                kit_.Text(spec_.accountsTitle, {14, 18, true}, left + lane, b.r.top + 6, cw - 16, DialogKit::White(P::muted));
                if (!spec_.accountsHint.empty()) kit_.Text(spec_.accountsHint, DialogKit::Type::detail, left + lane, b.r.top + 6 + 18 + 4, cw - 16, DialogKit::White(P::muted), true);
                const bool clipRows = AccountsScrollMax() > 0;   // a long list: rows clipped to their viewport (the focus ring's 2 DIP included)
                if (clipRows) pc_->RenderTarget()->PushAxisAlignedClip({accountsView_.left - 2, accountsView_.top - 2, accountsView_.right + 2, accountsView_.bottom + 2}, D2D1_ANTIALIAS_MODE_ALIASED);
                for (size_t i = 0; i < spec_.accounts.size(); ++i) {
                    const auto r = AccountRow(i); if (r.bottom <= accountsView_.top || r.top >= accountsView_.bottom) continue;
                    const auto v = motion_.Visual(AccountHit(i), now); const bool f = Focused(AccountHit(i));
                    if (v.hover > 0 || v.press > 0 || f) kit_.Fill(r, P::rowRadius, f && v.hover == 0 ? DialogKit::Gray(Design::Surface::hover) : RowFill(AccountHit(i), now));
                    if (f) kit_.Ring(r, P::rowRadius, DialogKit::Focus());
                    const D2D1_RECT_F avatar{r.left + 8, r.top + 12, r.left + 32, r.top + 36};
                    kit_.Fill(avatar, 12, DialogKit::Gray(i == 0 ? Design::Surface::pressed : Design::Surface::raised));
                    const std::wstring initial = spec_.accounts[i].user.empty() ? L"?" : std::wstring(1, static_cast<wchar_t>(towupper(spec_.accounts[i].user[0])));
                    const DialogKit::Style letter{12, 12, true};
                    const float lw = kit_.Width(initial, letter);
                    kit_.Text(initial, letter, (avatar.left + avatar.right - lw) / 2, avatar.top + 6, lw + 1, DialogKit::White(P::secondaryText));
                    const float dim = spec_.accounts[i].disabled ? .32f : 1.f;   // expired certificate at 32 %
                    kit_.Text(spec_.accounts[i].user, DialogKit::Type::field, r.left + 42, r.top + 5, cw - (spec_.accountsSelect ? 74 : 50), DialogKit::White(dim));   // ends 4 DIP before the radio
                    kit_.Text(spec_.accounts[i].masked, AccountHintStyle(spec_.accounts[i]), r.left + 42, r.top + 27, cw - (spec_.accountsSelect ? 74 : 50), DialogKit::White(P::muted * dim));
                    if (spec_.accountsSelect) kit_.Radio({r.right - 28, r.top + 16, r.right - 12, r.top + 32}, static_cast<int>(i) == spec_.accountSelected, dim);
                }
                if (clipRows) {
                    pc_->RenderTarget()->PopAxisAlignedClip();
                    // The list's position, as the long message shows it (a thin bar in the right margin).
                    const float track = accountsView_.bottom - accountsView_.top, full = track + AccountsScrollMax(), thumb = std::max(16.f, track * track / full);
                    const float at = (track - thumb) * accountsScroll_ / std::max(1.f, AccountsScrollMax());
                    kit_.Fill({right + 4, accountsView_.top + at, right + 6, accountsView_.top + at + thumb}, 1, DialogKit::White(.2f));
                }
                if (!spec_.manageLabel.empty()) {
                    const auto r = Find(ManageHit); const auto v = motion_.Visual(ManageHit, now);
                    kit_.Fill({r.left + 8, r.top - 3, r.right - 8, r.top - 3 + kit_.Pixel()}, 0, DialogKit::Rule());
                    if (v.hover > 0 || v.press > 0) kit_.Fill(r, P::rowRadius, RowFill(ManageHit, now));
                    if (Focused(ManageHit)) kit_.Ring(r, P::rowRadius, DialogKit::Focus());
                    kit_.DrawGlyph(DialogKit::Glyph::key, {r.left + 8, r.top + 8, r.left + 32, r.top + 24}, 16, DialogKit::White(P::origin));
                    kit_.Text(spec_.manageLabel, DialogKit::Type::detail, r.left + 42, r.top + 7, cw - 50, DialogKit::White(P::body + (1 - P::body) * v.hover));
                }
                break;
            }
            case B::Check: {
                const auto r = Find(SimpleCheckHit); const auto v = motion_.Visual(SimpleCheckHit, now);
                if (LaneCheck()) {
                    const auto ln = SecondaryLane(); const float lane = ln.text, line = DialogKit::Type::detail.line, bx = r.left + ln.left + (ln.width - 16) / 2;
                    const D2D1_RECT_F box{bx, r.top + (line - 16) / 2, bx + 16, r.top + (line + 16) / 2};
                    kit_.CheckBox(box, spec_.checkValue, v.hover);
                    kit_.Text(spec_.checkLabel, DialogKit::Type::detail, r.left + lane, r.top, r.right - r.left - lane, DialogKit::White(0xB3 / 255.f + (0xE6 - 0xB3) / 255.f * v.hover), true);
                    if (Focused(SimpleCheckHit)) kit_.Ring({r.left - 4, r.top - 4, r.right + 4, r.bottom + 4}, P::fieldRadius, DialogKit::Focus());
                } else if (spec_.originCheck) {
                    const bool big = spec_.fields.empty(); const float bx = big ? r.left + 8 : r.left;
                    const D2D1_RECT_F box{bx, r.top + (r.bottom - r.top - 16) / 2, bx + 16, r.top + (r.bottom - r.top + 16) / 2};
                    kit_.CheckBox(box, spec_.checkValue, v.hover);
                    if (big) kit_.Text(spec_.checkLabel, DialogKit::Type::field, r.left + 36, r.top, r.right - r.left - 36, DialogKit::White(1));
                    else kit_.Text(spec_.checkLabel, DialogKit::Type::detail, r.left + 24, r.top, r.right - r.left - 24, DialogKit::White(spec_.checkValue || v.hover > 0 ? 1 : P::body));
                    if (Focused(SimpleCheckHit)) kit_.Ring({r.left - 4, r.top - 6, r.right + 4, r.bottom + 6}, P::fieldRadius, DialogKit::Focus());
                } else {
                    kit_.CheckBox({r.left, r.top + 8, r.left + 16, r.top + 24}, spec_.checkValue, v.hover);
                    kit_.Text(spec_.checkLabel, DialogKit::Type::detail, r.left + 24, r.top + 7, r.right - r.left - 24, DialogKit::White(spec_.checkValue || v.hover > 0 ? 1 : P::body));
                    if (Focused(SimpleCheckHit)) kit_.Ring({r.left - 8, r.top, r.right, r.bottom}, P::fieldRadius, DialogKit::Focus());
                }
                break;
            }
            case B::Error:
                kit_.DrawGlyph(DialogKit::Glyph::warning, {left, b.r.top + 2, left + 16, b.r.top + 18}, 16, DialogKit::Danger());
                kit_.Text(error_, DialogKit::Type::body, left + 22, b.r.top, cw - 22, DialogKit::Danger(), true);
                break;
            case B::Danger: {
                kit_.Fill(b.r, P::fieldRadius, DialogKit::Danger(P::dangerFill)); kit_.Ring(b.r, P::fieldRadius, DialogKit::Danger(P::dangerHover));
                const float x = left + 12, y = b.r.top + 12, iw = cw - 24;
                kit_.Fill({x, y + 4, x + 32, y + 36}, P::fieldRadius, DialogKit::Danger(0x26 / 255.f));
                kit_.DrawGlyph(DialogKit::Glyph::triangle, {x, y + 4, x + 32, y + 36}, 16, DialogKit::Danger());
                kit_.Text(spec_.danger.title, DialogKit::Type::cardTitle, x + 42, y, iw - 42, DialogKit::White(1));
                kit_.Text(spec_.danger.subtitle, DialogKit::Type::detail, x + 42, y + 22, iw - 42, DialogKit::Danger());
                kit_.Text(spec_.danger.text, DialogKit::Type::detail, x, y + 40 + 12, iw, DialogKit::White(P::body), true);
                break;
            }
            case B::Actions: case B::NoteHead: case B::NoteRule: case B::NoteText: case B::NoteSubtitle: case B::NoteHeadRule: break;   // notes: PaintNotes
            }
        }
        PaintActions(now);
        if (morphing) t->PopLayer();
        if (!NativeUI::EdgeByWindows()) kit_.Ring({0, 0, width_, Dip(MorphHeight(Px(height_)))}, P::radius, DialogKit::White(P::border));
        if (t->EndDraw() == D2DERR_RECREATE_TARGET && pc_ == &chrome_) { kit_.Release(); ReleaseMorph(); chrome_.RecreateTarget(); }
    }
    // ---- UI Automation --------------------------------------------------------------------------
    // B07 card for UIA (R1): file, real reason title and full text, from the spec (not the drawn, possibly
    // ellipsised lines). Given as the dialog's description, the card group's name/help and each card
    // button's help, so it is read on open and again on every keyboard stop.
    std::wstring DangerSpoken() const {
        std::wstring s = spec_.danger.title;
        if (!spec_.danger.subtitle.empty()) s += (s.empty() ? L"" : L" — ") + spec_.danger.subtitle;
        if (!spec_.danger.text.empty()) s += (s.empty() ? L"" : L". ") + spec_.danger.text;
        return s;
    }
    std::wstring AccessibleName() const { if (spec_.logoTile) return TR(settings_about); if (!spec_.title.empty()) return spec_.title; if (!spec_.origin.empty()) return spec_.origin; if (spec_.danger.shown) return spec_.danger.title; if (!spec_.accountsTitle.empty()) return spec_.accountsTitle; return TR(dialog_name); }
    // « Nouveautés »: the whole text is the dialog's description (read on open, the Mini's hidden part
    // included); each heading / item is a text node whose bounds follow the view (offscreen when clipped).
    void NotesNodes(std::vector<Accessibility::Node>& nodes) {
        const bool mini = spec_.notes.collapsed, scrolls = !mini && messageFull_ > messageHeight_;
        const float top = scrolls ? notesBodyTop_ : 1, bottom = mini ? NotesFooterTop() + NotesBoard::footer * NotesBoard::footerSolid : height_ - 1, dy = scrolls ? -scroll_ : 0;
        for (const auto& b : blocks_) {
            if (b.type != B::NoteText) continue;
            const auto& line = noteLines_[b.index]; const auto& sec = spec_.notes.sections[line.section];
            Accessibility::Node n; n.key = NoteTextKey + static_cast<long long>(b.index); n.parent = GroupKey; n.role = Accessibility::Role::Text; n.focusable = false;
            n.name = line.item < 0 ? sec.title : sec.items[static_cast<size_t>(line.item)];
            const D2D1_RECT_F r{b.r.left, b.r.top + dy, b.r.right, b.r.bottom + dy};
            n.offscreen = r.top >= bottom || r.bottom <= top; n.bounds = ScreenOf(r);
            nodes.push_back(n);
        }
        for (const auto& b : blocks_) if (b.type == B::NoteSubtitle) {
            Accessibility::Node n; n.key = NoteTextKey - 1; n.parent = GroupKey; n.role = Accessibility::Role::Text; n.focusable = false;
            n.name = spec_.notes.subtitle; n.bounds = ScreenOf(b.r); nodes.push_back(n);
        }
        if (mini) { Accessibility::Node n; n.key = NotesExpandHit; n.parent = GroupKey; n.name = spec_.notes.showAll; n.bounds = ScreenOf(Find(NotesExpandHit)); n.automationId = L"ReleaseNotesShowAll"; nodes.push_back(n); }
        Accessibility::Node c; c.key = CloseHit; c.parent = GroupKey; c.name = TR(common_close); c.bounds = ScreenOf(Find(CloseHit)); c.automationId = L"DialogClose"; nodes.push_back(c);
    }
    std::vector<Accessibility::Node> Nodes() {
        std::vector<Accessibility::Node> nodes; if (!open_) return nodes;
        Accessibility::Node g; g.key = GroupKey; g.role = Accessibility::Role::Group; g.name = AccessibleName();
        if (NotesOn()) { g.help = spec_.notes.spoken; g.automationId = spec_.automationId; g.focusable = false; RECT wr{}; GetWindowRect(hwnd_, &wr); g.bounds = wr; nodes.push_back(g); NotesNodes(nodes); return nodes; }
        g.help = !spec_.message.empty() ? spec_.message : !spec_.body.empty() ? spec_.body : spec_.subtitle;
        if (g.help.empty()) for (const auto& row : spec_.rows) if (!row.note.empty()) g.help += (g.help.empty() ? L"" : L" ") + row.label + L". " + row.note;   // what the rows say (share confirmation)
        if (spec_.message.empty() && !spec_.body.empty() && !spec_.bodyKeys.empty()) { g.help += L" "; for (size_t i = 0; i < spec_.bodyKeys.size(); ++i) g.help += (i ? L" + " : L"") + spec_.bodyKeys[i]; g.help += L"."; } if (!error_.empty()) g.help = error_;
        if (spec_.danger.shown && error_.empty()) g.help = DangerSpoken();   // R1: the full reason, never the ellipsised line
        g.automationId = spec_.automationId; g.focusable = false; RECT wr{}; GetWindowRect(hwnd_, &wr); g.bounds = wr; nodes.push_back(g);
        auto add = [&](int key, const std::wstring& name, D2D1_RECT_F r, bool enabled, const std::wstring& id = L"") { Accessibility::Node n; n.key = key; n.parent = GroupKey; n.name = name; n.bounds = ScreenOf(r); n.enabled = enabled; n.automationId = id; nodes.push_back(n); return nodes.size() - 1; };
        for (size_t i = 0; i < spec_.fields.size(); ++i) if (spec_.fields[i].reveal) { const auto at = add(RevealHit(i), TR(dialog_show_password), Find(RevealHit(i)), !busy_); nodes[at].toggle = i < revealed_.size() && revealed_[i] ? 2 : 1; }
        if (spec_.sources.shown) {
            const auto& sp = spec_.sources;
            for (size_t i = 0; i < sp.categories.size(); ++i) { const auto at = add(CategoryHit(i), sp.categories[i], Find(CategoryHit(i)), !busy_, L"ShareCategory"); nodes[at].role = Accessibility::Role::TabItem; nodes[at].selected = static_cast<int>(i) == sp.category; nodes[at].position = static_cast<int>(i) + 1; nodes[at].count = static_cast<int>(sp.categories.size()); }
            const auto vis = VisibleSources();
            for (size_t k = 0; k < vis.size(); ++k) { const size_t i = vis[k]; const auto at = add(SourceHit(i), sp.items[i].title, Find(SourceHit(i)), !busy_, L"ShareSource"); nodes[at].role = Accessibility::Role::ListItem; nodes[at].selected = static_cast<int>(i) == sp.selected; nodes[at].position = static_cast<int>(k) + 1; nodes[at].count = static_cast<int>(vis.size()); nodes[at].help = TR(share_fictitious_preview); }
        }
        for (size_t i = 0; i < spec_.rows.size(); ++i) if (spec_.rows[i].toggle >= 0) {
            const auto at = add(RowHit(i), spec_.rows[i].label, Find(RowHit(i)), spec_.rows[i].toggle == 1 && !busy_, L"SitePermissionToggle");
            nodes[at].toggle = spec_.rows[i].toggle == 1 ? 2 : 1; nodes[at].help = spec_.rows[i].trailing.empty() ? spec_.rows[i].detail : spec_.rows[i].trailing + L" · " + spec_.rows[i].detail;
        }
        for (size_t i = 0; i < spec_.addresses.size(); ++i) add(AddressHit(i), spec_.addresses[i], Find(AddressHit(i)), !busy_, L"BlockedTabAddress");
        if (spec_.hasSelect) { const auto at = add(SelectHit, spec_.select.label, Find(SelectHit), !busy_); nodes[at].expand = 1; if (spec_.select.index >= 0 && spec_.select.index < static_cast<int>(spec_.select.options.size())) nodes[at].help = spec_.select.options[static_cast<size_t>(spec_.select.index)]; }
        for (size_t i = 0; i < spec_.checks.size(); ++i) { const auto at = add(CheckHit(i), spec_.checks[i].label, Find(CheckHit(i)), !spec_.checks[i].disabled && !busy_); nodes[at].toggle = spec_.checks[i].value ? 2 : 1; nodes[at].help = spec_.checks[i].detail; }
        if (spec_.hasStatus && spec_.status.hasButton) { const auto at = add(StatusHit, spec_.status.button.label, Find(StatusHit), Enabled(StatusHit)); nodes[at].help = spec_.status.title + L" · " + spec_.status.detail; }
        for (size_t i = 0; i < spec_.links.size(); ++i) add(LinkHit(i), spec_.links[i].label, Find(LinkHit(i)), !busy_, spec_.links[i].automationId);
        for (size_t i = 0; i < spec_.accounts.size(); ++i) { const auto at = add(AccountHit(i), spec_.accounts[i].user, Find(AccountHit(i)), !spec_.accounts[i].disabled); nodes[at].selected = spec_.accountsSelect && static_cast<int>(i) == spec_.accountSelected; nodes[at].help = spec_.accounts[i].masked; nodes[at].role = Accessibility::Role::ListItem; nodes[at].position = static_cast<int>(i) + 1; nodes[at].count = static_cast<int>(spec_.accounts.size()); }
        if (!spec_.manageLabel.empty()) add(ManageHit, spec_.manageLabel, Find(ManageHit), true);
        if (!spec_.accountsHint.empty()) for (const auto& bl : blocks_) if (bl.type == B::Accounts) { Accessibility::Node t; t.key = 7590; t.parent = GroupKey; t.role = Accessibility::Role::Text; t.focusable = false; t.name = spec_.accountsTitle.empty() ? spec_.accountsHint : spec_.accountsTitle + L". " + spec_.accountsHint; t.automationId = L"DialogAccountsHint"; t.bounds = ScreenOf(bl.r); nodes.push_back(t); }   // QC 22: read, never a hit
        if (!spec_.checkLabel.empty()) { const auto at = add(SimpleCheckHit, spec_.checkLabel, Find(SimpleCheckHit), !busy_); nodes[at].toggle = spec_.checkValue ? 2 : 1; }
        if (spec_.danger.shown) { Accessibility::Node c; c.key = DangerKey; c.parent = GroupKey; c.role = Accessibility::Role::Group; c.focusable = false; c.name = spec_.danger.title + (spec_.danger.subtitle.empty() ? L"" : L" — " + spec_.danger.subtitle); c.help = spec_.danger.text; c.automationId = L"DangerousDownloadCard"; for (const auto& bl : blocks_) if (bl.type == B::Danger) c.bounds = ScreenOf(bl.r); nodes.push_back(c); }
        // Notice lines (B05: the engine-passwords offer and its result, B06 lock box, info lines) are read too (UIA text,
        // not focusable; keys 7600+, never a hit).
        for (const auto& bl : blocks_) if (bl.type == B::Notice && bl.index < spec_.notices.size()) { Accessibility::Node t; t.key = 7600 + static_cast<long long>(bl.index); t.parent = GroupKey; t.role = Accessibility::Role::Text; t.focusable = false; t.name = spec_.notices[bl.index].text; t.automationId = L"DialogNotice"; t.bounds = ScreenOf(bl.r); nodes.push_back(t); }
        for (size_t i = 0; i < spec_.buttons.size(); ++i) { const auto at = add(ButtonHit(i), spec_.buttons[i].label, Find(ButtonHit(i)), !ButtonDisabled(spec_.buttons[i]), spec_.buttons[i].automationId); if (spec_.danger.shown) nodes[at].help = DangerSpoken(); }
        if (spec_.closeButton) add(CloseHit, TR(common_close), Find(CloseHit), true, L"DialogClose");
        return nodes;
    }
public:
    ~Dialog() { Dispose(); }
    bool Create(HINSTANCE instance, HWND owner, const std::wstring& root, Hooks hooks) {
        instance_ = instance; owner_ = owner; hooks_ = std::move(hooks); motion_.EnablePolish(); chrome_.SetMotion(&motion_); kit_.Bind(&chrome_);
        reduced_ = Motion::PreferredReducedMotion(); motion_.SetReducedMotion(reduced_);
        WNDCLASSW wc{}; wc.lpfnWndProc = Proc; wc.hInstance = instance; wc.hCursor = LoadCursor(nullptr, IDC_ARROW); wc.lpszClassName = L"BrowserModalDialog"; RegisterClassW(&wc);
        WNDCLASSW sc{}; sc.lpfnWndProc = ScrimProc; sc.hInstance = instance; sc.hCursor = LoadCursor(nullptr, IDC_ARROW); sc.lpszClassName = L"BrowserModalScrim"; RegisterClassW(&sc);
        scrim_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_LAYERED | WS_EX_NOACTIVATE, sc.lpszClassName, L"", WS_POPUP, 0, 0, 1, 1, owner, nullptr, instance, this);
        CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_LAYERED, wc.lpszClassName, TR(dialog_name), WS_POPUP | WS_CLIPCHILDREN, 0, 0, 1, 1, owner, nullptr, instance, this);
        if (!hwnd_ || !scrim_) return false;
        SetLayeredWindowAttributes(scrim_, 0, 0, LWA_ALPHA); SetLayeredWindowAttributes(hwnd_, 0, 0, LWA_ALPHA);
        NativeUI::ConfigurePopup(scrim_, 0);
        NativeUI::ConfigurePopup(hwnd_, P::radius);
        Accessibility::Host host; host.window = hwnd_;
        host.nodes = [this] { return Nodes(); };
        host.focused = [this]() -> long long { return GetFocus() == hwnd_ ? focus_ : 0; };
        host.invoke = [this](long long key) { PostMessageW(hwnd_, WM_APP + 1, static_cast<WPARAM>(key), 0); };
        host.toggle = [this](long long key) { PostMessageW(hwnd_, WM_APP + 1, static_cast<WPARAM>(key), 0); };
        host.select = [this](long long key) { if (IsCategory(static_cast<int>(key)) || IsSource(static_cast<int>(key))) PostMessageW(hwnd_, WM_APP + 3, static_cast<WPARAM>(key), 0); };
        host.expand = [this](long long key, bool) { PostMessageW(hwnd_, WM_APP + 1, static_cast<WPARAM>(key), 0); };
        host.label = [this](HWND child, Accessibility::Node& n) {
            const int i = EditIndex(child); if (i < 0) return false;
            const auto& f = spec_.fields[static_cast<size_t>(i)];
            n.name = !f.label.empty() ? f.label : !spec_.message.empty() ? spec_.message.substr(0, 200) : spec_.title;
            n.automationId = f.automationId; n.help = i == 0 && !fieldError_.empty() ? fieldError_ : f.error; return true;
        };
        uia_.Attach(std::move(host));
        root_ = root;
        tips_.Create(instance, hwnd_, root);
        return SUCCEEDED(chrome_.Init(hwnd_, root));
    }
    void Dispose() {
        if (open_) { open_ = false; auto done = std::move(done_); done_ = nullptr; if (done) done(Result{}); }
        // A list still tracking (Dispose from inside its loop) is only dismissed: its Track() is on the stack.
        if (choosing_) { if (hostMenu_) { if (hooks_.dismiss) hooks_.dismiss(); } else if (menu_) menu_->Cancel(); }
        else if (menu_) menu_->Dispose();   // its windows go with hwnd_ (their owner) below
        uia_.Detach(); tips_.Dispose(); DestroyEdits(); kit_.Release(); chrome_.Dispose();
        if (font_) DeleteObject(font_);
        font_ = nullptr;
        if (hwnd_ && IsWindow(hwnd_)) DestroyWindow(hwnd_);
        if (scrim_ && IsWindow(scrim_)) DestroyWindow(scrim_);
        hwnd_ = scrim_ = nullptr; closing_ = false; scrimRadius_ = 0; scrimSize_ = {};
        if (!choosing_) menu_.reset();
    }
    bool Show(Spec spec, RECT area, std::function<void(const Result&)> done) { return Open(std::move(spec), area, std::move(done), true); }
    // Native tests only: everything Show does (layout, focus stop, UIA tree, renders) but the window and its veil are
    // never shown, activated or brought forward, and Close gives nothing back to the owner: screen-free.
    bool ShowHiddenForTest(Spec spec, RECT area, std::function<void(const Result&)> done) { return Open(std::move(spec), area, std::move(done), false); }
private:
    bool Open(Spec spec, RECT area, std::function<void(const Result&)> done, bool visible) {
        if (!hwnd_ || open_) return false;
        if (closing_) FinishClosing();
        hiddenForTest_ = !visible;
        spec_ = std::move(spec); done_ = std::move(done); area_ = area; ++generation_;
        busy_ = submitted_ = false; error_.clear(); fieldError_.clear(); busyLabel_.clear(); scroll_ = 0; accountsScroll_ = 0; notesBarShown_ = false; notesGrowing_ = false; notesExpandAt_ = notesArriveAt_ = {}; hover_ = pressed_ = 0; focus_ = 0; switches_.clear(); motion_.ClearInteractions();
        keyboard_ = OpenedFromKeyboard(); opening_ = true; open_ = true; spinStart_ = Motion::Now(); armedFrom_ = GetTickCount64() + static_cast<ULONGLONG>(spec_.armMs); foregroundForTest_ = false;
        HWND f = GetFocus(); restore_ = f && f != hwnd_ && !IsChild(hwnd_, f) ? f : nullptr;
        SetWindowTextW(hwnd_, AccessibleName().c_str());
        EnableWindow(hwnd_, TRUE);
        CreateEdits();
        NativeUI::Attached::Set(hwnd_, false); NativeUI::ConfigurePopup(hwnd_, Anchored() ? 0 : P::radius); if (Anchored()) NativeUI::Attached::Set(hwnd_);
        fade_.Snap(0); fade_.Set(1, Motion::Now(), Motion::Milliseconds(static_cast<int>(P::enterMs)), false, Motion::Curve::EaseOut);
        Place(true); ApplyAlpha();
        if (!visible) {
            focus_ = InitialStop();
            if (uia_.Listening()) uia_.ChildrenChanged(GroupKey);
            return true;
        }
        if (Scrimmed()) ShowWindow(scrim_, SW_SHOWNOACTIVATE); else ShowWindow(scrim_, SW_HIDE);
        if (Cornered() && !spec_.activate) {   // the page keeps the keyboard; a click or UIA reaches the card
            restore_ = nullptr; keyboard_ = false; focus_ = InitialStop();
            ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
        } else {
            ShowWindow(hwnd_, SW_SHOW);
            SetForegroundWindow(hwnd_);
            FocusStop(InitialStop());
        }
        if (uia_.Listening()) { uia_.ChildrenChanged(GroupKey); uia_.Raise(GroupKey, UIA_Window_WindowOpenedEventId); }
        if (hooks_.wake) hooks_.wake();
        if (open_ && IsWindowVisible(hwnd_) && spec_.onShown) { auto shown = spec_.onShown; shown(); }   // really on screen (not queued)
        return true;
    }
public:
    // Replace the content of an open dialog (B05 list ↔ detail ↔ confirmation); keeps `done`.
    void Update(Spec spec) {
        if (!open_) return;
        spec_ = std::move(spec); ++generation_; busy_ = submitted_ = false; error_.clear(); fieldError_.clear(); scroll_ = 0; notesBarShown_ = false; notesGrowing_ = false; notesExpandAt_ = notesArriveAt_ = {}; hover_ = pressed_ = 0; motion_.ClearInteractions();
        SetWindowTextW(hwnd_, AccessibleName().c_str()); CreateEdits(); Place(false); FocusStop(InitialStop());
        if (uia_.Listening()) uia_.ChildrenChanged(GroupKey);
    }
    // QA Fenêtres 24 / 18: Update for an anchored popover whose content changes after an action in it: the new content
    // cross-fades over the old one and the height follows (see morph_). Without a frame on screen: Update.
    // A change still on its way (two addresses clicked quickly) is the start of the next one: its height and its mix as
    // they are on screen at that moment (the snapshot is painted with the change in progress), never its end.
    void Morph(Spec spec) {
        if (!open_) return;
        const float before = morphFrom_ && !reduced_ ? morphHeight_ + (height_ - morphHeight_) * morph_.Value(Motion::Now()) : height_;
        ID2D1Bitmap* shot = nullptr;
        auto* target = chrome_.RenderTarget(); ID2D1BitmapRenderTarget* layer = nullptr;
        if (Anchored() && target && pc_ == &chrome_ && IsWindowVisible(hwnd_) && SUCCEEDED(target->CreateCompatibleRenderTarget(&layer))) {
            chrome_.Redirect(layer); Paint(); chrome_.Redirect(target);
            if (FAILED(layer->GetBitmap(&shot))) shot = nullptr;
            layer->Release();
        }
        ReleaseMorph(); morphFrom_ = shot;
        if (morphFrom_) { morphHeight_ = before; morph_.Snap(0); }   // Update's Place starts from the height on screen
        Update(std::move(spec));
        if (!morphFrom_) return;
        morph_.Set(1, Motion::Now(), Motion::Milliseconds(morphMs), false, Motion::Curve::EaseOut);
        Place(false); if (hooks_.wake) hooks_.wake();
    }
    bool MorphingForTest() const { return morphFrom_ != nullptr; }
    void Abort() { if (open_) Close(Result{}); }
    // Current answers (fields, checks, select, single check) with button = -1, dialog untouched.
    Result Snapshot() const { return Collect(-1); }
    void Finish(int button) { if (open_) Close(Collect(button)); }
    // A command list dropped under the control `hit` (right edges aligned), modal like TrackPopupMenu.
    // The dialog stays open while the list owns activation (no light dismiss towards our own menu);
    // Échap / a click outside close only the list. Returns the chosen id, 0 when dismissed or when
    // the dialog was closed or replaced meanwhile. Focus comes back to `hit`.
    int TrackMenu(const std::vector<ContextMenu::Item>& items, int hit, bool keyboard) {
        if (!open_ || busy_ || choosing_ || items.empty() || !hwnd_) return 0;
        const unsigned generation = generation_; const RECT anchor = ScreenOf(Find(hit));
        keyboard_ = keyboard; focus_ = hit; InvalidateRect(hwnd_, nullptr, FALSE);
        choosing_ = true; hostMenu_ = static_cast<bool>(hooks_.menu);
        int id = 0;
        if (hooks_.menu) id = hooks_.menu(items, anchor, keyboard);
        else {
            if (!menu_) { menu_ = std::make_unique<ContextMenu::Menu>(); menu_->Init(instance_, hwnd_, root_); }
            id = menu_->Track(items, {anchor.right, anchor.bottom}, &anchor, keyboard, reduced_, true);
        }
        choosing_ = false;
        if (!open_ || generation != generation_ || !hwnd_ || !IsWindowVisible(hwnd_)) return 0;
        SetForegroundWindow(hwnd_); keyboard_ = keyboard; FocusStop(hit);
        return id;
    }
    bool KeyboardModality() const { return keyboard_; }
    bool OpenedFromKeyboard() const { return spec_.modality == Spec::Modality::Keyboard || (spec_.modality == Spec::Modality::Host && hooks_.keyboard && hooks_.keyboard()); }
    // Focus a control of the current content (after Update, e.g. back on « Plus d'options »).
    void FocusControl(int hit) { if (open_ && Enabled(hit)) FocusStop(hit); }
    void SetBusy(bool busy, const std::wstring& label = L"") {
        if (!open_) return;
        busy_ = busy; busyLabel_ = label; if (busy) { error_.clear(); spinStart_ = Motion::Now(); hover_ = pressed_ = 0; motion_.ClearInteractions(); }
        for (auto& e : edits_) if (e.edit) EnableWindow(e.edit, busy ? FALSE : TRUE);
        if (!busy && GetFocus() == hwnd_ && !Enabled(focus_)) FocusStop(InitialStop());
        Relayout(); if (hooks_.wake) hooks_.wake();
        if (uia_.Listening() && busy) uia_.Notify(GroupKey, label.c_str(), L"DialogBusy");
    }
    void SetError(const std::wstring& message) { if (!open_) return; error_ = message; Relayout(); if (uia_.Listening() && !message.empty()) uia_.Notify(GroupKey, message.c_str(), L"DialogError"); }
    // A field error set by the host (B06 « Identifiant ou mot de passe refusé »): focus moves there.
    void SetFieldError(size_t field, const std::wstring& message) { if (!open_ || field >= spec_.fields.size()) return; spec_.fields[field].error = message; Relayout(); FocusStop(FieldStop(field)); RefreshCaret(); }
    void SetStatus(const Status& status) { if (!open_) return; spec_.status = status; spec_.hasStatus = true; spinStart_ = Motion::Now(); Relayout(); if (hooks_.wake) hooks_.wake(); }
    void Reposition(RECT area) { area_ = area; if (open_) Place(false); }
    void SetAnchor(RECT anchor) { spec_.anchor = anchor; if (open_) Place(false); }
    bool Visible() const { return open_; }
    HWND Window() const { return hwnd_; }
    HWND Scrim() const { return scrim_; }
    // Covered surface: the page area (Scope::Page), the whole owner window (Scope::Window), none (Anchor).
    bool BlocksWindow() const { return open_ && spec_.scope == Scope::Window; }
    const Spec& CurrentSpec() const { return spec_; }
    Motion::Wake NextWake(Motion::Time now) const {
        if (!open_ && !closing_) return {};
        Motion::Wake w = motion_.NextWake(now);
        if (fade_.Moving(now) || closing_) w = Motion::Earlier(w, Motion::Frame());
        if (morphFrom_ || std::any_of(switches_.begin(), switches_.end(), [now](const auto& l) { return l.second.Moving(now); })) w = Motion::Earlier(w, Motion::Frame());
        if (open_ && !reduced_ && (busy_ || (spec_.hasStatus && spec_.status.icon == StatusIcon::Busy))) w = Motion::Earlier(w, Motion::Frame());

        if (open_ && NotesOn() && NotesFading(now)) w = Motion::Earlier(w, Motion::Frame());   // N4: the growth and its fades
        if (open_ && NotesBarAlpha(now) > 0) {   // the notes' scroll bar: a deadline for its hold, frames for its fade
            const auto hold = notesBarAt_ + Motion::Milliseconds(NotesBoard::barHoldMs);
            w = Motion::Earlier(w, now < hold ? Motion::Deadline(now, hold) : reduced_ ? Motion::Wake{} : Motion::Frame());
        }
        return w;
    }
    void Frame(Motion::Time now) {
        if (!hwnd_) return;
        if (closing_ && !fade_.Moving(now)) { FinishClosing(); return; }
        if (!open_ && !closing_) return;   // closed: no window call, on every frame of any motion (7 ms each)
        if (fade_.Moving(now)) Place(true);   // exit retraces the 4 DIP entrance, shorter
        else if (open_ && notesGrowing_) { if (notesGrow_.Moving(now) || notesShift_.Moving(now)) { notesClock_ = now; Place(false); notesClock_ = {}; } else ArriveNotes(now); }   // N4
        if (morphFrom_) { const bool done = !morph_.Moving(now); if (done) ReleaseMorph(); if (open_ && Anchored()) Place(false); }
        ApplyAlpha();
        if (open_ || closing_) InvalidateRect(hwnd_, nullptr, FALSE);
    }
    void SetReducedMotion(bool reduced) { reduced_ = reduced; motion_.SetReducedMotion(reduced); if (open_) InvalidateRect(hwnd_, nullptr, FALSE); }
    // Test helpers (native harness).
    // Paint focus as if the window had it (hidden test windows never get it), pointer states, the Tab order.
    void AssumeFocusForTest(bool on) { assumeFocusForTest_ = on; }
    void PointerStateForTest(int hover, int press) { hover_ = hover; pressed_ = press; keyboard_ = false; Interact(); }
    std::vector<int> OrderForTest() const { return Order(); }
    bool FocusVisibleForTest() const { return keyboard_ && focus_ != 0; }   // the ring is drawn (window focus aside)
    int FocusForTest() const { return CurrentStop(); }
    float HeadLeftForTest() const { return HeadLeft(); }
    float LaneTextForTest() const { return SecondaryLane().text; }
    float LaneBoxLeftForTest() const { const auto l = SecondaryLane(); return l.left + (l.width - 16) / 2; }
    bool LaneCheckForTest() const { return LaneCheck(); }
    DialogKit::Style TitleStyleForTest() const { return TitleStyle(); }
    float TitleDropForTest() const { return TileTitleDrop(); }
    void KeyForTest(WPARAM key) { Key(key); }
    void KeyMessageForTest(WPARAM key, bool repeat) { SendMessageW(hwnd_, WM_KEYDOWN, key, repeat ? (1 << 30) : 0); }
    void FieldKeyMessageForTest(size_t i, WPARAM key, bool repeat) { if (i < edits_.size() && edits_[i].edit) SendMessageW(edits_[i].edit, WM_KEYDOWN, key, repeat ? (1 << 30) : 0); }
    void AltKeyForTest(WPARAM key) { AltKey(key); }
    bool ChoosingForTest() const { return choosing_; }
    ContextMenu::Menu* MenuForTest() const { return menu_.get(); }
    void ActivateForTest(int hit) { Activate(hit, false); }
    void SetFieldForTest(size_t i, const std::wstring& text) { if (i < edits_.size() && edits_[i].edit) { SetWindowTextW(edits_[i].edit, text.c_str()); Revalidate(); } }
    std::wstring FieldForTest(size_t i) const { return i < edits_.size() ? edits_[i].Text() : L""; }
    HWND EditForTest(size_t i) const { return i < edits_.size() ? edits_[i].edit : nullptr; }
    D2D1_RECT_F BoxForTest(int hit) const { return Find(hit); }
    std::vector<Accessibility::Node> NodesForTest() { return Nodes(); }
    const SourcePicker& SourcesForTest() const { return spec_.sources; }
    bool EnabledForTest(int hit) const { return Enabled(hit); }
    int ColumnsForTest() const { return sourceColumns_; }
    float HeightForTest() const { return height_; }
    float WidthForTest() const { return width_; }
    size_t CutButtonTipsForTest() const { return tips_.CountForTest(); }
    std::wstring CutButtonTipForTest(size_t i) const { const auto* t = tips_.ToolForTest(static_cast<UINT_PTR>(i + 1)); return t ? t->text : L""; }
    bool BusyForTest() const { return busy_; }
    std::wstring ErrorForTest() const { return error_; }
    bool ClosingForTest() const { return closing_; }
    std::wstring FieldErrorForTest() const { return fieldError_; }
    void FinishAnimationsForTest() { fade_.Settle(); ReleaseMorph(); if (closing_) FinishClosing(); else if (open_) { if (notesGrowing_) ArriveNotes(Motion::Now()); Place(false); ApplyAlpha(); } }
    // Paint the current content into a PNG (offscreen Direct2D, works on a locked desktop).
    bool RenderForTest(const std::wstring& png, UINT dpi = 0) {
        if (!open_) return false;
        Chrome off; if (FAILED(off.InitOffscreen(root_, dpi ? dpi : Dpi(), width_, height_))) return false;
        kit_.Release(); kit_.Bind(&off); pc_ = &off;
        Paint();
        const bool ok = SUCCEEDED(off.SavePng(png.c_str()));
        kit_.Release(); kit_.Bind(&chrome_); pc_ = &chrome_; off.Dispose();
        return ok;
    }
    void PaintForTest() { Paint(); }
    // « Nouveautés » (tests/release-notes): the body's measured blocks.
    std::vector<D2D1_RECT_F> NoteBlocksForTest() const { std::vector<D2D1_RECT_F> v; for (auto& b : blocks_) if (b.type == B::NoteText || b.type == B::NoteRule) v.push_back(b.r); return v; }
    bool NotesCollapsedForTest() const { return spec_.notes.collapsed; }
    float ScrollMaxForTest() const { return std::max(0.f, messageFull_ - messageHeight_); }
    D2D1_RECT_F NoteSubtitleForTest() const { for (auto& b : blocks_) if (b.type == B::NoteSubtitle) return b.r; return {}; }
    D2D1_RECT_F NoteHeadRuleForTest() const { for (auto& b : blocks_) if (b.type == B::NoteHeadRule) return b.r; return {}; }
    float NotesBodyTopForTest() const { return notesBodyTop_; }
    float NotesBarAlphaForTest(Motion::Time now) const { return NotesBarAlpha(now); }
    // N4: the growth's clock (the click), whether it still runs, its height and the body's offset at an instant.
    Motion::Time NotesExpandedAtForTest() const { return notesExpandAt_; }
    bool NotesGrowingForTest() const { return notesGrowing_; }
    float NotesTargetForTest() const { return notesTarget_; }
    float NotesHeightAtForTest(Motion::Time t) const { return notesGrowing_ ? notesGrow_.Value(t) : height_; }
    float NotesShiftAtForTest(Motion::Time t) const { return NotesBodyShift(t); }
    void ScrollForTestBy(float dy) { Scroll(dy); }
    float ScrollForTest() const { return scroll_; }
    bool ReducedForTest() const { return reduced_; }
};


// ---------------------------------------------------------------------------------------
// Presets (design text, verbatim). `origin` is the caller frame's host (eTLD+1 for a cross-
// origin subframe), never the page title.
inline Button Make(int id, std::wstring label, Role role, bool isDefault, bool isCancel, bool initial, std::wstring automationId = L"") {
    Button b; b.id = id; b.label = std::move(label); b.role = role; b.isDefault = isDefault; b.isCancel = isCancel; b.initialFocus = initial; b.automationId = std::move(automationId); return b;
}
// A2 alert(): OK only (Entrée and Échap both answer OK); the blocking check appears from the
// 2nd dialog of the same site in the same tab session (`repeated`).
inline Spec AlertSpec(const std::wstring& origin, const std::wstring& message, bool repeated = false) {
    Spec s; s.kind = Kind::Alert; s.scope = Scope::Page; s.automationId = L"ScriptAlert"; s.origin = TRF(script_alert_origin_says, origin); s.message = message;
    if (repeated) s.checkLabel = TR(js_dialog_block_more);
    s.buttons = {Make(AcceptButton, L"OK", Role::Primary, true, true, true, L"DialogOk")};
    return s;
}
// A2 confirm(): OK = default (Entrée), Annuler = Échap, focus on OK.
inline Spec ConfirmSpec(const std::wstring& origin, const std::wstring& message, bool repeated = false) {
    Spec s = AlertSpec(origin, message, repeated); s.kind = Kind::Confirm; s.automationId = L"ScriptConfirm";
    s.buttons = {Make(CancelButton, TR(common_cancel), Role::Secondary, false, true, false, L"DialogCancel"), Make(AcceptButton, TR(common_ok), Role::Primary, true, false, true, L"DialogOk")};
    return s;
}
// A3 prompt(): value selected at opening, no browser validation (empty is a valid answer).
inline Spec PromptSpec(const std::wstring& origin, const std::wstring& message, const std::wstring& defaultText, bool repeated = false) {
    Spec s = ConfirmSpec(origin, message, repeated); s.kind = Kind::Prompt; s.automationId = L"ScriptPrompt";
    Field f; f.value = defaultText; f.automationId = L"DialogPromptField"; f.maxLength = 32767; s.fields.push_back(f);
    return s;
}
// A3 « Variante Fae » (folder, rename, bookmark address): validated at first submit, then
// on every keystroke; while invalid the action is disabled and Entrée does nothing.
inline Spec InputSpec(const std::wstring& title, const std::wstring& subtitle, const std::wstring& value, const std::wstring& action, std::function<std::wstring(const std::vector<std::wstring>&)> validate) {
    Spec s; s.kind = Kind::Generic; s.scope = Scope::Window; s.automationId = L"BrowserInput"; s.title = title; s.body = subtitle;
    Field f; f.value = value; f.automationId = L"DialogInputField"; s.fields.push_back(f); s.validate = std::move(validate);
    s.buttons = {Make(CancelButton, TR(common_cancel), Role::Secondary, false, true, false, L"DialogCancel"), Make(AcceptButton, action, Role::Primary, true, false, false, L"DialogAccept")};
    return s;
}
// A4/A6 beforeunload: the browser's text, never the site's. Focus on « Rester sur la page »;
// the destructive action is never the Entrée default.
inline Spec BeforeUnloadSpec(const std::wstring& origin, bool reload) {
    Spec s; s.kind = Kind::BeforeUnload; s.scope = Scope::Page; s.automationId = L"BeforeUnload";
    s.title = reload ? TR(leave_title_reload) : TR(leave_title);
    s.body = TRF(leave_body, origin);
    s.buttons = {Make(CancelButton, TR(leave_stay), Role::Secondary, false, true, true, L"DialogStay"), Make(AcceptButton, reload ? TR(cmd_reload) : TR(leave_action), Role::Danger, true, false, false, L"DialogLeave")};
    return s;
}
// A5. `details`: per category (history, cookies, cache, downloads, permissions); empty keeps
// the design's static lines. Accepting is AcceptButton; to show the busy footer, set
// buttons[1].closes = false + onButton, call SetBusy(true, L"Effacement…") then Finish().
// Built at each call in the process language (never a static frozen in another language).
inline std::vector<std::wstring> ClearDataPeriods() { return {TR(clear_period_hour), TR(clear_period_day), TR(clear_period_week), TR(clear_period_four_weeks), TR(clear_period_all)}; }
inline Spec ClearDataSpec(std::vector<std::wstring> details = {}, int period = 1, std::vector<bool> chosen = {true, true, true, false, false}) {
    Spec s; s.kind = Kind::ClearData; s.scope = Scope::Window; s.automationId = L"ClearBrowsingData";
    s.title = TR(clear_data_window); s.body = TR(clear_data_device_only);
    s.hasSelect = true; s.select.label = TR(clear_data_period); s.select.options = ClearDataPeriods(); s.select.index = std::clamp(period, 0, 4);
    const wchar_t* labels[] = {TR(clear_item_history), TR(clear_item_cookies), TR(clear_item_cache), TR(clear_item_downloads), TR(settings_site_permissions)};
    const wchar_t* fixed[] = {L"", TR(clear_item_cookies_note), L"", TR(clear_item_downloads_note), TR(clear_item_permissions_note)};
    for (size_t i = 0; i < 5; ++i) { Check c; c.label = labels[i]; c.detail = i < details.size() && !details[i].empty() ? details[i] : fixed[i]; c.value = i < chosen.size() && chosen[i]; s.checks.push_back(c); }
    s.buttons = {Make(CancelButton, TR(common_cancel), Role::Secondary, false, true, true, L"DialogCancel"), Make(AcceptButton, TR(clear_data_window), Role::Danger, true, false, false, L"DialogClearData")};
    return s;
}
// A6 « Fermer la fenêtre » (from 2 tabs). With a download in progress the check disappears and
// the action turns destructive.
// QA 16/12 Téléchargements 2: the downloads the close cancels, running or paused (paused: « En pause · 1,2/3,8 Go »).
// restartable: « Réessayer » will offer it afterwards (an http or https address, not a private window's list).
struct CloseDownload { std::wstring name, size; bool paused = false, restartable = true; };
inline Spec CloseWindowSpec(int tabs, const std::vector<CloseDownload>& downloads);
// Quality review 16/12, « Onglets » 13: the body says what really happens (src/tabs-integration.h CloseWindowNote):
// `note` 3 (another window of the profile stays open) that Ctrl+Maj+T reopens the window; 1 (the last window,
// « Rouvrir les onglets » on) that they come back at the next start; 2 (« Effacer en quittant » on, not reopened) that
// the history goes too, so they cannot be reopened; 0: not reopened, their pages stay in the history.
inline Spec CloseWindowSpec(int tabs, const std::wstring& download = L"", const std::wstring& progress = L"", int note = 0) {
    Spec s; s.kind = Kind::CloseWindow; s.scope = Scope::Window; s.automationId = L"CloseWindow";
    s.width = 420;   // (comment c-npdt3g): this confirmation only; other dialogs keep 400
    s.title = TRP(close_window_title, tabs);
    if (download.empty()) {
        s.body = note == 3 ? TR(close_window_reopen_keys) : note == 1 ? TR(close_window_restore_note) : note == 2 ? TR(close_window_cleared_note) : TR(close_window_history_note);
        if (note == 3) s.bodyKeys = {L"Ctrl", TR(key_shift), L"T"};   // i18n-exempt: key names (« Ctrl » and the letter are the same in every language)
        s.checkLabel = TR(common_dont_ask_again);
        s.buttons = {Make(CancelButton, TR(common_cancel), Role::Secondary, false, true, true, L"DialogCancel"), Make(AcceptButton, TR(chrome_tip_close_window), Role::Primary, true, false, false, L"DialogCloseWindow")};
    } else {
        return CloseWindowSpec(tabs, std::vector<CloseDownload>{{download, progress, false}});
    }
    return s;
}
// One running: the existing sentence; one paused, several of one state, a mix: the drawn sentences. « Ne pas fermer »
// (« annuler » no longer has two meanings in one question), the danger action counts the files; 3 info lines at most,
// then « + 2 autres ».
inline Spec CloseWindowSpec(int tabs, const std::vector<CloseDownload>& downloads) {
    if (downloads.empty()) return CloseWindowSpec(tabs);
    Spec s; s.kind = Kind::CloseWindow; s.scope = Scope::Window; s.automationId = L"CloseWindow";
    s.width = 420; s.title = TRP(close_window_title, tabs);
    const int count = static_cast<int>(downloads.size()), paused = static_cast<int>(std::count_if(downloads.begin(), downloads.end(), [](const CloseDownload& d) { return d.paused; }));
    const std::wstring n = std::to_wstring(count);
    // « Vous pourrez les relancer » only when each of them can be: else the first sentence alone.
    const bool restartable = std::all_of(downloads.begin(), downloads.end(), [](const CloseDownload& d) { return d.restartable; });
    if (count == 1) s.body = !paused ? TR(close_window_download_running) : restartable ? TR(close_window_download_paused) : TR(close_window_download_paused_lost);
    else if (paused > 0 && paused < count) s.body = restartable ? TRF(close_window_downloads_mixed, n, std::to_wstring(paused)) : TRF(close_window_downloads_mixed_lost, n, std::to_wstring(paused));
    else s.body = restartable ? TRF(close_window_downloads_many, n) : TRF(close_window_downloads_many_lost, n);
    for (int i = 0; i < count && i < 3; ++i) {
        const auto& d = downloads[i];
        s.infos.push_back({d.name, d.paused ? (d.size.empty() ? std::wstring(TR(downloads_state_paused)) : TRF(close_window_paused_size, d.size)) : d.size, d.paused ? DialogKit::Glyph::pause : nullptr});
    }
    if (count > 3) s.infosMore = TRP(close_window_more, count - 3);
    const std::wstring danger = count == 1 ? std::wstring(TR(close_window_cancel_download)) : count == 2 ? std::wstring(TR(close_window_cancel_two)) : TRF(close_window_cancel_many, n);
    s.buttons = {Make(CancelButton, TR(close_window_dont_close), Role::Secondary, false, true, true, L"DialogCancel"), Make(AcceptButton, danger, Role::Danger, true, false, false, L"DialogCloseWindow")};
    return s;
}
// A6 « Ouvrir tous les favoris » (from 15). `open` < `count` when the 128-tab limit cuts it.
inline Spec OpenManyTabsSpec(int count, const std::wstring& folder = L"", int open = -1, int existing = 0, int limit = 128) {
    if (open < 0 || open > count) open = count;
    Spec s; s.kind = Kind::OpenManyTabs; s.scope = Scope::Window; s.automationId = L"OpenManyTabs";
    const std::wstring o = std::to_wstring(open), c = std::to_wstring(count);
    if (open < count) {
        s.title = TRF(open_many_partial_title, o, c);
        const std::wstring e = std::to_wstring(existing), l = std::to_wstring(limit), rest = std::to_wstring(count - open);
        s.body = folder.empty() ? TRF(open_many_partial_body, e, l, rest) : TRF(open_many_partial_body_folder, e, l, rest, folder);
    } else {
        s.title = TRF(open_many_title, c);
        s.body = folder.empty() ? TRF(open_many_body, c) : TRF(open_many_body_folder, c, folder);
    }
    s.buttons = {Make(CancelButton, TR(common_cancel), Role::Secondary, false, true, true, L"DialogCancel"), Make(AcceptButton, TRF(open_many_action, o), Role::Primary, true, false, false, L"DialogOpenTabs")};
    return s;
}
// Not drawn in the design (task A6 « supprimer favoris »): A6 vocabulary, destructive action.
inline Spec DeleteBookmarksSpec(int count) {
    Spec s; s.kind = Kind::DeleteBookmarks; s.scope = Scope::Window; s.automationId = L"DeleteBookmarks";
    s.title = count > 1 ? TRF(delete_bookmarks_title, std::to_wstring(count)) : std::wstring(TR(delete_bookmark_title));
    s.body = TR(delete_bookmarks_body);
    s.buttons = {Make(CancelButton, TR(common_cancel), Role::Secondary, false, true, true, L"DialogCancel"), Make(AcceptButton, TR(common_delete), Role::Danger, true, false, false, L"DialogDelete")};
    return s;
}
// Edge's old passwords, owner decision « option A ». No design frame of its own: the small-popup family (A10
// « Récupération WebView2 »: this same surface at its design defaults, 400 wide, padding 16, gap 16, radius
// 10) with the destructive action of A5: the question as title, what is deleted and what is kept, « Annuler »
// first and focused, « Supprimer les mots de passe » (danger, never the default Entrée). The host keeps it open in the
// busy footer while Edge works (buttons[1].closes = false + onButton, SetBusy) and says a failure with SetError.
inline Spec DeleteEnginePasswordsSpec() {
    Spec s; s.kind = Kind::EnginePasswords; s.scope = Scope::Window; s.automationId = L"DeleteEnginePasswords";
    s.title = TR(vault_engine_delete_title); s.body = TR(vault_engine_delete_body);
    s.buttons = {Make(CancelButton, TR(common_cancel), Role::Secondary, false, true, true, L"DialogCancel"), Make(AcceptButton, TR(vault_engine_delete_action), Role::Danger, false, false, false, L"DialogDeleteEnginePasswords")};
    return s;
}
// « À propos »: Fae's icon, its name, the version that runs and its commit; its licences and a copy of the
// version for a report. Both keep the window open (Spec::onButton).
inline Spec AboutSpec(const std::wstring& version, const std::wstring& commit) {
    Spec s; s.kind = Kind::About; s.scope = Scope::Window; s.automationId = L"AboutBrowser";
    s.logoTile = s.closeButton = true; s.title = L"Fae";   // i18n-exempt: product name
    s.body = TRF(about_version, version) + (commit.empty() ? L"" : L" · " + commit.substr(0, 7));
    s.buttons = {Make(AboutLicenses, TR(about_licenses), Role::Secondary, false, false, true, L"AboutLicenses"), Make(AboutCopy, TR(about_copy_version), Role::Secondary, false, false, false, L"AboutCopy")};
    for (auto& b : s.buttons) b.closes = false;
    return s;
}
// A9: the shipped « indisponible » modal; `future` (the concept) marks the future idea as Démonstration.
inline Spec PrivateSpec(bool future = false) {
    Spec s; s.kind = Kind::Private; s.scope = Scope::Window; s.automationId = L"PrivateBrowsing";
    if (!future) {
        s.title = TR(private_unavailable_title);
        s.body = TR(private_unavailable_body);
        s.footnote = TR(private_unavailable_footnote);
    } else {
        s.demo = true; s.title = TR(private_concept_title);
        s.body = TR(private_concept_body);
        s.footnote = TR(private_concept_footnote);
    }
    s.buttons = {Make(PrivateClearDataButton, TR(settings_clear_data), Role::Quiet, false, false, false, L"PrivateClearData"), Make(AcceptButton, TR(common_got_it), Role::Primary, true, true, true, L"DialogOk")};
    return s;
}
// « Nouveautés » (Mini / Full): 343 DIP, no action row; X / Échap close (-1).
// It replaces the « Mise à jour installée » toast when it opens after an update (src/main.cpp ShowUpdateView).
// `collapsed`: the Mini with « Voir les N nouveautés » (N = every line of the card); the Full view otherwise.
// `subtitle`: « Depuis la version … » when the card gathers several versions, else empty.
// Placed bottom-right (Scope::Corner, user request 2026-11-16), not modal: the page stays usable.
inline Spec ReleaseNotesSpec(std::vector<NoteSection> sections, std::wstring spoken, bool collapsed, std::wstring subtitle = L"") {
    Spec s; s.kind = Kind::ReleaseNotes; s.scope = Scope::Corner; s.automationId = L"ReleaseNotes";
    s.title = TR(release_notes_title); s.closeButton = true;
    s.width = NotesBoard::width; s.padding = NotesBoard::pad; s.gap = NotesBoard::gap;
    s.notes.sections = std::move(sections); s.notes.spoken = std::move(spoken);
    std::size_t lines = 0; for (const auto& sec : s.notes.sections) lines += sec.items.size();
    s.notes.collapsed = collapsed; s.notes.showAll = TRP(release_notes_show_count, lines); s.notes.subtitle = std::move(subtitle);
    return s;
}
} // namespace Modal
} // namespace NativeChrome
