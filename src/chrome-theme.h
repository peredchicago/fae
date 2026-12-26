#pragma once
// The look of the native interface: Nuit violette, a Chrome theme over it, fae-theme.json over both.
// Pure: no window, no drawing. The host (src/extensions.h) reads the files, calls Build, and hands the result to
// Design::Palette::Current(), Design::Radius, Design::FontFamily/FontScale.
//
// Fae's window is a frame and one piece on it (the open tab, the address and the bookmarks, the panels), and
// every colour of the interface is a LEVEL on one ramp (src/design-system.h). A Chrome theme is laid on that model:
//   frame              -> the frame (canvas level): tab row and window edges; theme_frame tiled under the top bar
//   toolbar            -> the piece (piece level), as Chrome's own; without it, theme_toolbar's average colour
//   omnibox_background -> the address field (field level)
//   tab_text / tab_background_text / bookmark_text -> the text (the top of the ramp): the one that reads best on both
//                         the frame and the plate (Fae has one text colour; muted and secondary texts are mixes of it)
//   toolbar_button_icon, else tints.buttons -> the icons' ink
//   tints.frame        -> the default frame when the theme gives no frame colour and no frame image
// Levels between are mixed from those, in Nuit violette's proportions, so menus, panels, hovers and fields follow.
// ntp_* (the new tab page) are not used: Fae's new tab page is its own (ASCII / Calme).
#include "design-system.h"
#include "extension-package.h"
#include <map>
#include <optional>
#include <string>

namespace ChromeTheme {
namespace D = NativeChrome::Design;
using Rgb = D::Rgb;
inline Rgb Mix(Rgb a, Rgb b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }
inline unsigned long Pack(Rgb c) { auto b = [](float v) { return (unsigned long)(std::clamp(v, 0.f, 1.f) * 255 + .5f); }; return (b(c.r) << 16) | (b(c.g) << 8) | b(c.b); }
inline float Contrast(Rgb a, Rgb b) { const float x = D::Accent::Luminance(a), y = D::Accent::Luminance(b); return (std::max(x, y) + .05f) / (std::min(x, y) + .05f); }
// [r,g,b] or [r,g,b,a] (0..255, alpha ignored).
inline std::optional<Rgb> ColorOf(const StrictJson::Value* v) {
    if (!v || !v->IsArray() || v->items.size() < 3) return std::nullopt;
    float c[3]; for (int i = 0; i < 3; ++i) { if (!v->items[i].IsNumber()) return std::nullopt; c[i] = std::clamp((float)v->items[i].number, 0.f, 255.f) / 255; }
    return Rgb{c[0], c[1], c[2]};
}
// "#RRGGBB" / "#RGB" (fae-theme.json).
inline std::optional<Rgb> HexOf(const std::string& s) {
    if (s.size() != 7 && s.size() != 4) return std::nullopt; if (s[0] != '#') return std::nullopt;
    auto nib = [](char c) -> int { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
    int v[6]; const bool shortForm = s.size() == 4;
    for (int i = 0; i < 6; ++i) { v[i] = nib(s[1 + (shortForm ? i / 2 : i)]); if (v[i] < 0) return std::nullopt; }
    return Rgb{(v[0] * 16 + v[1]) / 255.f, (v[2] * 16 + v[3]) / 255.f, (v[4] * 16 + v[5]) / 255.f};
}
// Chrome's HSL shift (color_utils::HSLShift): hue replaced when >= 0; saturation and lightness: 0..0.5 scale toward 0,
// 0.5..1 toward 1; -1 leaves a component as it is.
inline Rgb HslShift(Rgb c, const double t[3]) {
    const float mx = std::max({c.r, c.g, c.b}), mn = std::min({c.r, c.g, c.b}); float h = 0, s = 0, l = (mx + mn) / 2;
    if (mx > mn) { const float d = mx - mn; s = l > .5f ? d / (2 - mx - mn) : d / (mx + mn);
        h = mx == c.r ? (c.g - c.b) / d + (c.g < c.b ? 6 : 0) : mx == c.g ? (c.b - c.r) / d + 2 : (c.r - c.g) / d + 4; h /= 6; }
    if (t[0] >= 0) h = (float)t[0];
    if (t[1] >= 0) s = t[1] <= .5 ? s * (float)t[1] * 2 : s + (1 - s) * (float)(t[1] - .5) * 2;
    if (t[2] >= 0) l = t[2] <= .5 ? l * (float)t[2] * 2 : l + (1 - l) * (float)(t[2] - .5) * 2;
    if (s <= 0) return {l, l, l};
    const float q = l < .5f ? l * (1 + s) : l + s - l * s, p = 2 * l - q;
    auto hue = [&](float x) { if (x < 0) x += 1; if (x > 1) x -= 1; return x < 1.f / 6 ? p + (q - p) * 6 * x : x < .5f ? q : x < 2.f / 3 ? p + (q - p) * (2.f / 3 - x) * 6 : p; };
    return {hue(h + 1.f / 3), hue(h), hue(h - 1.f / 3)};
}
inline bool Tint(const StrictJson::Value* v, double out[3]) {
    if (!v || !v->IsArray() || v->items.size() < 3) return false;
    for (int i = 0; i < 3; ++i) { if (!v->items[i].IsNumber()) return false; out[i] = v->items[i].number; }
    return true;
}

// ---- A Chrome theme (manifest « theme ») ------------------------------------------------------------------------
struct Theme {
    std::wstring name, folder;
    std::optional<Rgb> frame, toolbar, tabText, tabBackgroundText, bookmarkText, omniboxBackground, buttonIcon;
    std::wstring frameImage, toolbarImage;   // absolute paths inside the theme's folder (checked), empty when absent
    double frameTint[3]{-1, -1, -1}, buttonsTint[3]{-1, -1, -1}; bool hasFrameTint = false, hasButtonsTint = false;
};
inline bool ReadTheme(const std::wstring& folder, const ExtensionPackage::Manifest& m, const std::string& uiLanguage, Theme& t) {
    t = {}; const auto* theme = m.json.Get("theme"); if (!theme || !theme->IsObject()) return false;
    t.folder = folder; t.name = ExtensionPackage::Widen(ExtensionPackage::Localized(folder, m, uiLanguage, m.name));
    if (const auto* c = theme->Get("colors"); c && c->IsObject()) {
        t.frame = ColorOf(c->Get("frame")); t.toolbar = ColorOf(c->Get("toolbar")); t.tabText = ColorOf(c->Get("tab_text"));
        t.tabBackgroundText = ColorOf(c->Get("tab_background_text")); t.bookmarkText = ColorOf(c->Get("bookmark_text"));
        t.omniboxBackground = ColorOf(c->Get("omnibox_background")); t.buttonIcon = ColorOf(c->Get("toolbar_button_icon"));
    }
    auto image = [&](const StrictJson::Value* images, const char* key) -> std::wstring {
        if (!images) return {}; std::wstring rel; const auto path = ExtensionPackage::Str(images->Get(key));
        if (path.empty() || !ExtensionPackage::SafeRelative(ExtensionPackage::Clean(path), rel)) return {};
        const std::wstring full = folder + L"\\" + rel; return GetFileAttributesW(full.c_str()) == INVALID_FILE_ATTRIBUTES ? std::wstring() : full;
    };
    if (const auto* i = theme->Get("images"); i && i->IsObject()) { t.frameImage = image(i, "theme_frame"); t.toolbarImage = image(i, "theme_toolbar"); }
    if (const auto* tints = theme->Get("tints"); tints && tints->IsObject()) {
        t.hasFrameTint = Tint(tints->Get("frame"), t.frameTint); t.hasButtonsTint = Tint(tints->Get("buttons"), t.buttonsTint);
    }
    return true;
}

// ---- fae-theme.json --------------------------------------------------------------------------------------------
// Every key is optional; what is absent comes from the Chrome theme, else from Nuit violette.
struct User {
    std::map<std::string, Rgb> colors;     // see Keys below
    std::wstring fontFamily; float fontScale = 0;   // 0: unchanged
    std::map<std::string, float> radius;   // control, field, panel, popup
    float pinned = 0;                      // « size.pinned »: a pinned tab's tile; 0: unchanged
    int sleeping = -1;                     // « sleeping »: an index of SleepingNames; -1: the setting's
    std::wstring frameImage;               // « images.frame »: a PNG / JPEG path
};
// The colour keys of fae-theme.json and the ramp level each one pins (-1: a base colour or an ink, not a level).
struct Key { const char* name; int level; };
inline constexpr Key Keys[] = {
    {"frame", -1}, {"active_tab", -1}, {"text", -1}, {"field", -1},       // the bases: the other levels are mixed from them
    {"panel", 29}, {"back_forward", 31}, {"tab_hover", 24}, {"hover", 51}, {"pressed", 62},
    {"muted_text", 133}, {"secondary_text", 143}, {"bookmark_text", 219},
    {"icon", -1}, {"accent", -1}, {"folder", -1},
    {"line", 27}, {"selected", 58},
    {"neon", -1}, {"success", -1}, {"warning", -1}, {"info", -1},   // state inks; absent: nothing changes
    {"home_field_from", -1}, {"home_field_to", -1}, {"home_wing_from", -1}, {"home_wing_to", -1},   // the ASCII home page's drawing
    {"home_name_from", -1}, {"home_name_to", -1}, {"home_spark", -1},
};
// The order of Motion::TabSleep::Look.
inline constexpr const char* SleepingNames[] = {"dimmed", "greyed", "struck", "normal"};
inline bool ReadUser(std::string_view text, User& u, std::string& error) {
    u = {}; StrictJson::Value v;
    if (!ExtensionPackage::ParseJsonc(text, v, &error)) return false;
    if (!v.IsObject()) { error = "the file is not a JSON object"; return false; }
    if (const auto* c = v.Get("colors"); c) {
        if (!c->IsObject()) { error = "\"colors\" is not an object"; return false; }
        for (const auto& [k, val] : c->members) {
            if (k.rfind("_", 0) == 0) continue;   // a note
            bool known = false; for (const auto& key : Keys) known |= k == key.name;
            if (!known) { error = "unknown colour \"" + k + "\""; return false; }
            const auto rgb = val.IsString() ? HexOf(val.string) : ColorOf(&val);
            if (!rgb) { error = "colour \"" + k + "\": #RRGGBB expected"; return false; }
            u.colors[k] = *rgb;
        }
    }
    if (const auto* f = v.Get("font"); f) {
        if (!f->IsObject()) { error = "\"font\" is not an object"; return false; }
        u.fontFamily = ExtensionPackage::Widen(ExtensionPackage::Str(f->Get("family")));
        if (const auto* s = f->Get("scale"); s) { if (!s->IsNumber() || s->number < .5 || s->number > 2) { error = "\"font.scale\": a number from 0.5 to 2"; return false; } u.fontScale = (float)s->number; }
    }
    if (const auto* r = v.Get("radius"); r) {
        if (!r->IsObject()) { error = "\"radius\" is not an object"; return false; }
        for (const auto& [k, val] : r->members) {
            if (k.rfind("_", 0) == 0) continue;   // a note
            if (k != "control" && k != "field" && k != "panel" && k != "popup") { error = "unknown radius \"" + k + "\""; return false; }
            if (!val.IsNumber() || val.number < 0 || val.number > 24) { error = "\"radius." + k + "\": a number from 0 to 24"; return false; }
            u.radius[k] = (float)val.number;
        }
    }
    if (const auto* z = v.Get("size"); z) {
        if (!z->IsObject()) { error = "\"size\" is not an object"; return false; }
        for (const auto& [k, val] : z->members) {
            if (k.rfind("_", 0) == 0) continue;   // a note
            if (k != "pinned") { error = "unknown size \"" + k + "\""; return false; }
            if (!val.IsNumber()) { error = "\"size.pinned\": a number"; return false; }
            u.pinned = std::clamp((float)val.number, 28.f, 64.f);
        }
    }
    if (const auto* s = v.Get("sleeping"); s) {
        for (int i = 0; i < 4; ++i) if (s->IsString() && s->string == SleepingNames[i]) u.sleeping = i;
        if (u.sleeping < 0) { error = "\"sleeping\": dimmed, greyed, struck or normal"; return false; }
    }
    if (const auto* i = v.Get("images"); i && i->IsObject()) u.frameImage = ExtensionPackage::Widen(ExtensionPackage::Str(i->Get("frame")));
    for (const auto& [k, val] : v.members) {
        (void)val; if (k != "colors" && k != "font" && k != "radius" && k != "size" && k != "sleeping" && k != "images" && k.rfind("_", 0) != 0) { error = "unknown key \"" + k + "\""; return false; }
    }
    return true;
}

// ---- The look --------------------------------------------------------------------------------------------------
struct Look {
    D::Palette::Live live;       // empty ramp: Nuit violette
    std::wstring frameImage;     // under the top bar
    std::wstring fontFamily; float fontScale = 1;
    float radius[4] = {10, 14, 12, 12};   // control, field, panel, popup
    std::wstring themeName;      // the Chrome theme's (empty: none)
    float pinned = 0;            // a pinned tab's tile (0: the design's)
    int sleeping = -1;           // an unloaded tab's look (-1: the setting's)
};
// Nuit violette's bases.
inline constexpr unsigned long NightFrame = D::Palette::frame, NightPlate = D::Palette::piece, NightText = D::Palette::text, NightField = D::Palette::field;
// The ramp mixed from the bases, at Nuit violette's levels and in its proportions.
inline std::vector<D::Palette::Anchor> RampFrom(Rgb f, Rgb t, Rgb x, Rgb field) {
    const Rgb black{0, 0, 0};
    const std::pair<int, Rgb> a[] = {{0, black}, {14, Mix(t, black, .32f)}, {23, f}, {24, Mix(f, x, .08f)}, {25, Mix(f, x, .16f)}, {27, Mix(t, x, .12f)}, {29, t}, {31, Mix(t, field, .5f)}, {33, field},
        {41, Mix(t, x, .1f)}, {51, Mix(t, x, .15f)}, {58, Mix(t, x, .22f)}, {62, Mix(t, x, .24f)}, {128, Mix(t, x, .53f)}, {179, Mix(t, x, .76f)}, {255, x}};
    std::vector<D::Palette::Anchor> r; for (const auto& [level, c] : a) r.push_back({level, Pack(c)}); return r;
}
inline void Pin(std::vector<D::Palette::Anchor>& r, int level, Rgb c) {
    for (auto& a : r) if (a.level == level) { a.rgb = Pack(c); return; }
    auto at = std::find_if(r.begin(), r.end(), [&](const D::Palette::Anchor& a) { return a.level > level; });
    r.insert(at, {level, Pack(c)});
}
// `average`: an image's average colour (the host decodes it), for a theme that gives an image but not its colour.
template <class Average>
Look Build(const Theme* theme, const User* user, Average average) {
    Look look; if (!theme && !user) return look;
    Rgb f = D::Hex(NightFrame), t = D::Hex(NightPlate), x = D::Hex(NightText), field = D::Hex(NightField);
    std::optional<Rgb> icon; bool generated = false;
    if (theme) {
        look.themeName = theme->name; look.frameImage = theme->frameImage;
        const Rgb chromeFrame{0xDE / 255.f, 0xE1 / 255.f, 0xE6 / 255.f};   // Chrome's default (light) frame
        if (theme->frame) f = *theme->frame;
        else if (auto a = theme->frameImage.empty() ? std::nullopt : average(theme->frameImage)) f = *a;
        else f = theme->hasFrameTint ? HslShift(chromeFrame, theme->frameTint) : chromeFrame;
        if (theme->toolbar) t = *theme->toolbar;
        else if (auto a = theme->toolbarImage.empty() ? std::nullopt : average(theme->toolbarImage)) t = *a;
        else t = Rgb{1, 1, 1};
        // One text colour: the one that reads best on both the frame and the plate.
        // The theme's own text colours first; a near-black / near-white only when none of them reads (WCAG 4.5).
        float best = -1; auto consider = [&](Rgb c) { const float k = std::min(Contrast(c, f), Contrast(c, t)); if (k > best + .25f) { best = k; x = c; } };
        for (auto c : {theme->tabText, theme->tabBackgroundText, theme->bookmarkText}) if (c) consider(*c);
        if (best < 4.5f) { consider({.12f, .12f, .12f}); consider({.95f, .95f, .95f}); }
        field = theme->omniboxBackground ? *theme->omniboxBackground : Mix(f, t, .55f);
        if (theme->buttonIcon) icon = *theme->buttonIcon;
        else if (theme->hasButtonsTint) icon = HslShift(Mix(f, x, .88f), theme->buttonsTint);
        else icon = Mix(f, x, .88f);
        generated = true;
    }
    std::optional<Rgb> peach, folder;
    if (user) {
        auto get = [&](const char* k) -> const Rgb* { auto it = user->colors.find(k); return it == user->colors.end() ? nullptr : &it->second; };
        // The file wins over the theme: its frame colour replaces the theme's picture too, and what is mixed from the
        // bases it changes (field, icons) is mixed again from the file's, unless the file gives it.
        const Rgb* uf = get("frame"); const Rgb* ut = get("active_tab"); const Rgb* ux = get("text");
        if (uf) { f = *uf; generated = true; look.frameImage.clear(); }
        if (ut) { t = *ut; generated = true; }
        if (ux) { x = *ux; generated = true; }
        if (const Rgb* c = get("field")) { field = *c; generated = true; }
        else if (uf || ut || (generated && !theme)) field = Mix(f, t, .55f);
        if (const Rgb* c = get("icon")) icon = *c; else if (uf || ux || (generated && !theme)) icon = Mix(f, x, .88f);
        if (const Rgb* c = get("accent")) peach = *c;
        if (const Rgb* c = get("folder")) folder = *c;
        if (!user->frameImage.empty()) look.frameImage = user->frameImage;
        look.pinned = user->pinned; look.sleeping = user->sleeping;
        look.fontFamily = user->fontFamily; if (user->fontScale > 0) look.fontScale = user->fontScale;
        const char* names[4] = {"control", "field", "panel", "popup"};
        for (int i = 0; i < 4; ++i) if (auto it = user->radius.find(names[i]); it != user->radius.end()) look.radius[i] = it->second;
    }
    if (generated) look.live.ramp = RampFrom(f, t, x, field);
    if (user) {
        bool pinned = false; for (const auto& k : Keys) pinned |= k.level >= 0 && user->colors.count(k.name);
        if (pinned && look.live.ramp.empty()) for (const auto& a : D::Palette::night) look.live.ramp.push_back(a);
        for (const auto& k : Keys) if (k.level >= 0) if (auto it = user->colors.find(k.name); it != user->colors.end()) Pin(look.live.ramp, k.level, it->second);
    }
    if (icon) look.live.icon = (long)Pack(*icon);
    if (peach) look.live.peach = (long)Pack(*peach);
    if (folder) look.live.lavender = (long)Pack(*folder);
    if (user) for (auto [k, ink] : {std::pair{"neon", &look.live.neon}, {"success", &look.live.success}, {"warning", &look.live.warning}, {"info", &look.live.info}})
        if (auto it = user->colors.find(k); it != user->colors.end()) *ink = (long)Pack(it->second);
    return look;
}
}
