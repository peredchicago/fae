#pragma once
#include "i18n.h"
#include "design-system.h"   // the radii only
// Pending site requests in the address bar
//. Pure C++17: tests/site_request_test.cpp uses it.
//
// While a permission popover is open, the field shows the security slot (lock / warning,
// unchanged) followed by a « Puce permission » chip: #3E3E3E plate (--color-browser-pressed),
// height 24, radius 4 (--radius-browser-3), padding 0 5, glyphs 14 white, 4 apart; 2 after the
// security slot and 4 before the URL's own 4 gap. One glyph per requested kind, camera before
// microphone (B01 groups both). The chip lives exactly as long as the request is pending: no
// state is kept after the answer, because WebView2 exposes no verified capture state (« en
// cours » with the accent dot would need one), and a granted permission is not a capture.
#include <algorithm>
#include <cstddef>
#include <vector>

namespace SiteRequest {
// Phosphor glyphs exactly as exported from the design (viewBox 0 0 256 256), shared with the popovers
// (modal.h DialogKit::Glyph aliases them: the chip and the popover draw the same shapes).
namespace Path {
inline constexpr const char* camera = "fae:camera";
inline constexpr const char* microphone = "fae:micro";
inline constexpr const char* position = "fae:lieu";
inline constexpr const char* bell = "fae:cloche";
inline constexpr const char* clipboard = "fae:coller";
inline constexpr const char* info = "fae:info";
inline constexpr const char* file = "fae:fichier";
inline constexpr const char* screen = "fae:ecran";
// Phosphor « database » (bold): persistent storage (COREWEBVIEW2_PERMISSION_KIND_PERSISTENT_STORAGE).
inline constexpr const char* storage = "M196,35.52C177.62,25.51,153.48,20,128,20S78.38,25.51,60,35.52C39.37,46.79,28,62.58,28,80v96c0,17.42,11.37,33.21,32,44.48,18.35,10,42.49,15.52,68,15.52s49.62-5.51,68-15.52c20.66-11.27,32-27.06,32-44.48V80C228,62.58,216.63,46.79,196,35.52ZM204,128c0,17-31.21,36-76,36s-76-19-76-36v-8.46a88.9,88.9,0,0,0,8,4.94c18.35,10,42.49,15.52,68,15.52s49.62-5.51,68-15.52a88.9,88.9,0,0,0,8-4.94ZM128,44c44.79,0,76,19,76,36s-31.21,36-76,36S52,97,52,80,83.21,44,128,44Zm0,168c-44.79,0-76-19-76-36v-8.46a88.9,88.9,0,0,0,8,4.94c18.35,10,42.49,15.52,68,15.52s49.62-5.51,68-15.52a88.9,88.9,0,0,0,8-4.94V176C204,193,172.79,212,128,212Z";
inline constexpr const char* download = "fae:tele";
// Phosphor « tabs » (bold, assets/icons/phosphor-bold/tabs-bold.svg): QA Fenêtres 18, tabs a page opened without a click.
inline constexpr const char* tabs = "fae:onglet";
}
// COREWEBVIEW2_PERMISSION_KIND values (no WebView2 header needed).
namespace Kind { inline constexpr int Microphone = 1, Camera = 2, Geolocation = 3, Notifications = 4, ClipboardRead = 6, MultipleDownloads = 7, FileReadWrite = 8, WindowManagement = 12, PersistentStorage = 13; }
// QA Fenêtres 24: screen sharing refused by Fae's own « Toujours bloquer ce site » list (src/screen-share-blocks.h).
// Not a WebView2 permission kind (getDisplayMedia goes through ScreenCaptureStarting): a value no engine kind uses.
namespace Kind { inline constexpr int ScreenCapture = 1001; }
// QA Fenêtres 18: tabs a page asked for without a click, refused by Browser (NewWindowRequested, src/popup-allows.h).
namespace Kind { inline constexpr int Popups = 1002; }
// Same mapping as OriginPrompt::Text::Glyph (the popover's row / header glyph).
inline const char* GlyphOf(int kind) {
    switch (kind) {
    case Kind::Camera: return Path::camera; case Kind::Microphone: return Path::microphone;
    case Kind::Geolocation: return Path::position; case Kind::Notifications: return Path::bell;
    case Kind::ClipboardRead: return Path::clipboard; case Kind::MultipleDownloads: return Path::download;
    case Kind::FileReadWrite: return Path::file; case Kind::WindowManagement: case Kind::ScreenCapture: return Path::screen;
    case Kind::PersistentStorage: return Path::storage;
    case Kind::Popups: return Path::tabs;
    default: return Path::info;
    }
}
inline constexpr std::size_t maxGlyphs = 3;
// Glyphs of the chip: camera, then microphone, then the other kinds in request order; one per
// distinct glyph, at most maxGlyphs (a fourth kind is still named by the tooltip).
inline std::vector<const char*> Glyphs(const std::vector<int>& kinds) {
    std::vector<int> order;
    for (int k : kinds) if (k == Kind::Camera) order.push_back(k);
    for (int k : kinds) if (k == Kind::Microphone) order.push_back(k);
    for (int k : kinds) if (k != Kind::Camera && k != Kind::Microphone) order.push_back(k);
    std::vector<const char*> out;
    for (int k : order) { const char* g = GlyphOf(k); if (std::find(out.begin(), out.end(), g) == out.end() && out.size() < maxGlyphs) out.push_back(g); }
    return out;
}
// What the chip says:
//   Pending  a popover is open for this request: #3E3E3E plate, white glyphs;
//   Granted  the site may use it (verified: our own answer or the engine's saved setting), not
//            known to be in use: no plate, glyphs 70 %;
//   Active   in use right now: split tint plate (accent 16 %), 6 px accent dot, white
//            glyphs 6 apart. Only ever set from a verified source: WebView2 has no camera /
//            microphone in-use signal, so in this build only the sandbox demonstration sets it;
//   Blocked  refused for this page: glyph 70 % with a slash.
enum class State { Pending, Granted, Active, Blocked };
// values (get_computed_styles), DIP.
namespace Layout {
inline constexpr float lead = 2, padX = 5, gap = 4, activeGap = 6, dot = 6, icon = 14, height = 24, trail = 4; inline constexpr NativeChrome::Design::Radius::Corner radius{4};
inline constexpr unsigned plate = 0x3E3E3E;   // --color-browser-pressed
inline constexpr float tint = .16f, dimmed = .7f;   // split tint over the field; Granted / Blocked glyphs
inline constexpr int enterMs = 150, exitMs = 120, stateMs = 120;   // motion (design popover timings)
}
inline float ChipWidth(std::size_t glyphs, State s = State::Pending) {
    if (!glyphs) return 0;
    const bool active = s == State::Active; const float g = active ? Layout::activeGap : Layout::gap;
    return 2 * Layout::padX + (active ? Layout::dot + g : 0) + glyphs * Layout::icon + (glyphs - 1) * g;
}
// How far the URL moves right when the chip shows (lead gap + chip + trailing padding).
inline float TextShift(std::size_t glyphs, State s = State::Pending) { return glyphs ? Layout::lead + ChipWidth(glyphs, s) + Layout::trail : 0; }
// Accessible / tooltip wording of a state.
inline const wchar_t* StateLabel(State s) {
    switch (s) { case State::Pending: return TR(site_request_pending); case State::Granted: return TR(site_request_granted);
    case State::Active: return TR(site_request_active); default: return TR(site_request_blocked); }
}
// Which state the bar shows for the active tab: an open request wins; then what the page may
// use (Active only when a verified in-use source says so), then what it was refused.
struct Grants { std::vector<int> granted, active, blocked; };
inline bool Has(const std::vector<int>& v, int k) { return std::find(v.begin(), v.end(), k) != v.end(); }
inline void Add(std::vector<int>& v, int k) { if (!Has(v, k)) v.push_back(k); }
inline void Remove(std::vector<int>& v, int k) { v.erase(std::remove(v.begin(), v.end(), k), v.end()); }
// After an answer: granted kinds leave `blocked` and vice versa; nothing becomes Active here.
inline void Record(Grants& g, const std::vector<int>& kinds, bool allowed) {
    for (int k : kinds) { if (allowed) { Add(g.granted, k); Remove(g.blocked, k); } else { Add(g.blocked, k); Remove(g.granted, k); Remove(g.active, k); } }
}
// Active is only accepted for a kind that is granted (a verified use of a permission).
inline bool SetActive(Grants& g, int k, bool on) { if (on && !Has(g.granted, k)) return false; if (on) Add(g.active, k); else Remove(g.active, k); return true; }
inline void Revoke(Grants& g, int k) { Remove(g.granted, k); Remove(g.active, k); }
struct Shown { State state = State::Granted; std::vector<int> kinds; };
inline Shown Resolve(const Grants& g) {
    if (!g.active.empty()) return {State::Active, g.granted};
    if (!g.granted.empty()) return {State::Granted, g.granted};
    if (!g.blocked.empty()) return {State::Blocked, g.blocked};
    return {State::Granted, {}};
}
}
