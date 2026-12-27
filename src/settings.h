#pragma once
// Browser settings: model, search engines and persistence. Pure C++17 (no
// HWND, Direct2D or WebView2), so the fixture in tests/settings_test.cpp
// exercises it directly. Stored as UTF-8 `key=value` lines in `settings`,
// next to `session`; unknown keys and malformed values keep their defaults.
#include <cstdint>
#include <cstdlib>
#include <istream>
#include <ostream>
#include <string>
#include <vector>
#include <cwctype>
#include "downloads.h" // ToUtf8 / FromUtf8
#include "i18n.h"     // display labels; stored keys never pass through the catalog

namespace BrowserSettings {
// Display labels are read from the catalog at each call (src/i18n.h): Info() returns values,
// never a table frozen in one language. Keys and URLs below are stable identifiers.
// Display order of the panel: the first three are always listed, the rest
// sit behind "Voir plus…". Custom is last: its URL template is State::customSearch.
enum class Engine { DuckDuckGo, Google, BraveSearch, Bing, Ecosia, Qwant, Custom };
constexpr int EngineCount = 7, PrimaryEngines = 3;
struct EngineInfo {
    const wchar_t* name;   // shown in the panel
    const char* key;       // persisted identifier
    const wchar_t* search; // query URL prefix; the percent-encoded terms are appended
};
inline EngineInfo Info(Engine engine) {
    static const EngineInfo engines[EngineCount] = {
        {L"DuckDuckGo", "duckduckgo", L"https://duckduckgo.com/?q="},
        {L"Google", "google", L"https://www.google.com/search?q="},
        {L"Brave Search", "brave", L"https://search.brave.com/search?q="},
        {L"Bing", "bing", L"https://www.bing.com/search?q="},
        {L"Ecosia", "ecosia", L"https://www.ecosia.org/search?q="},
        {L"Qwant", "qwant", L"https://www.qwant.com/?q="},
        {nullptr, "custom", L""},   // name: TR(engine_custom)
    };
    const int i = static_cast<int>(engine);
    EngineInfo e = engines[i >= 0 && i < EngineCount ? i : 0];
    if (!e.name) e.name = TR(engine_custom);
    return e;
}
inline bool Primary(Engine engine) { return static_cast<int>(engine) < PrimaryEngines; }

// WebView2 tracking prevention levels (COREWEBVIEW2_TRACKING_PREVENTION_LEVEL order).
enum class Tracking { Off, Basic, Balanced, Strict };
constexpr int TrackingCount = 4;
struct ChoiceInfo { const wchar_t* label; const wchar_t* description; const char* key; };
// A choice as stored (key) with its catalog ids; Info() resolves the labels in the process language.
struct ChoiceIds { I18n::Id label, description; const char* key; };
inline ChoiceInfo Resolve(const ChoiceIds& c) { return {I18n::T(c.label), I18n::T(c.description), c.key}; }
inline ChoiceInfo Info(Tracking t) {
    using I = I18n::Id;
    static const ChoiceIds levels[TrackingCount] = {
        {I::tracking_off, I::tracking_off_note, "off"},
        {I::tracking_basic, I::tracking_basic_note, "basic"},
        {I::tracking_balanced, I::tracking_balanced_note, "balanced"},
        {I::tracking_strict, I::tracking_strict_note, "strict"},
    };
    const int i = static_cast<int>(t); return Resolve(levels[i >= 0 && i < TrackingCount ? i : 2]);
}
// Background tabs go to sleep after this many minutes out of sight (0 = never).
constexpr int SleepChoices[] = {0, 15, 30, 60, 120, 360};
constexpr int SleepCount = 6;
// « 30 min », « 2 h »: the choices side by side, the line of time under the picture.
inline std::wstring SleepShort(int minutes) { return minutes <= 0 ? std::wstring(TR(sleep_never)) : minutes < 60 ? TRF(settings_short_minutes, std::to_wstring(minutes)) : TRF(settings_short_hours, std::to_wstring(minutes / 60)); }
inline std::wstring SleepLabel(int minutes) {
    if (minutes <= 0) return TR(sleep_never);
    if (minutes < 60) return TRF(sleep_after_minutes, std::to_wstring(minutes));
    return TRF(sleep_after_hours, std::to_wstring(minutes / 60));
}
// ---- How much Fae keeps in memory (Réglages › Performances; src/tab-memory.h applies it) ----
// Three presets. Plume is « Mode Plume » (State::plume: the feather and Ctrl+Maj+P switch it, then back to the preset
// left); Smooth unloads nothing by itself; Balanced, the default, unloads the tabs left longest ago.
enum class Performance { Smooth, Balanced, Plume };
constexpr int PerformanceCount = 3;
// What a preset allows. `live`: tabs out of sight that keep their page (NoLimit: all). `softMb` / `hardMb`: Fae and its
// engine together, 0 none; past the first, tabs unseen for a while go one by one, past the second any tab does.
constexpr int NoLimit = 1000;
struct MemoryPlan { int live, softMb, hardMb; };
inline constexpr MemoryPlan PresetPlan(Performance p) {
    return p == Performance::Plume ? MemoryPlan{2, 1000, 1500} : p == Performance::Balanced ? MemoryPlan{6, 1500, 2250} : MemoryPlan{NoLimit, 0, 0};
}
// Both thresholds can be set by hand; -1 follows the preset.
constexpr int KeepTabsChoices[] = {-1, 1, 2, 4, 6, 10, 20, NoLimit};
constexpr int MemoryBudgetChoices[] = {-1, 750, 1000, 1500, 2000, 3000, 4000, 0};
inline std::wstring KeepTabsLabel(int n) { return n >= NoLimit ? std::wstring(TR(perf_keep_all)) : std::to_wstring(n); }
inline std::wstring MemoryBudgetLabel(int mb) { return mb <= 0 ? std::wstring(TR(perf_budget_none)) : TRF(perf_megabytes, std::to_wstring(mb)); }
// Default page zoom, in percent.
constexpr int ZoomChoices[] = {80, 90, 100, 110, 125, 150};
constexpr int ZoomCount = 6;
inline std::wstring ZoomLabel(int percent) { return I18n::Percent(percent); }
// What a new tab shows: « ASCII » (the default: the wind, Fae's wings and its name in characters, a search field),
// « Calme » (the time, a search field, the last pages, a dock of bookmarks and frequent sites) or an address.
// The built-in default page keeps the key « blank » (the old empty page, then Calme): a profile that never
// chose gets ASCII; Calme is « calm ». The retired « frequent » (a grid of sites) reads as the default too.
enum class NewTabPage { Ascii, Calm, Custom };
constexpr int NewTabPageCount = 3;
inline ChoiceInfo Info(NewTabPage p) {
    using I = I18n::Id;
    static const ChoiceIds pages[NewTabPageCount] = {
        {I::newtab_ascii, I::newtab_ascii_note, "blank"},
        {I::newtab_calm, I::newtab_calm_note, "calm"},
        {I::newtab_custom, I::newtab_custom_note, "custom"},
    };
    const int i = static_cast<int>(p); return Resolve(pages[i >= 0 && i < NewTabPageCount ? i : 0]);
}
// Where a new tab (Ctrl+T, "+") opens.
enum class TabPosition { End, NextToActive };
constexpr int TabPositionCount = 2;
inline ChoiceInfo Info(TabPosition p) {
    using I = I18n::Id;
    static const ChoiceIds positions[TabPositionCount] = {
        {I::tabpos_end, I::tabpos_end_note, "end"},
        {I::tabpos_next, I::tabpos_next_note, "next"},
    };
    const int i = static_cast<int>(p); return Resolve(positions[i >= 0 && i < TabPositionCount ? i : 0]);
}
// « Position des onglets » (#127, Réglages › Onglets › Disposition):
// the tab bar at the top (default, existing profiles and new installs), or the side panel, complete or compact. One
// source of truth: the panel's fold button and Ctrl+Maj+, switch Side <-> Compact by changing this value.
enum class TabsPosition { Top, Side, Compact };
constexpr int TabsPositionCount = 3;
inline ChoiceInfo Info(TabsPosition p) {
    using I = I18n::Id;
    static const ChoiceIds positions[TabsPositionCount] = {
        {I::tabs_position_top, I::settings_tabs_position_note, "top"},
        {I::tabs_position_side, I::settings_tabs_position_note, "side"},
        {I::tabs_position_compact, I::settings_tabs_position_note, "compact"},
    };
    const int i = static_cast<int>(p); return Resolve(positions[i >= 0 && i < TabsPositionCount ? i : 0]);
}
inline bool SidePanel(TabsPosition p) { return p != TabsPosition::Top; }
// « Disposition » (Réglages › Apparence): the interface's direction, src/design-system.h UiDirection in the same
// order. Rail goes with the compact column: choosing it moves the tabs there, leaving it brings them back to the top.
enum class Direction { Classic, Frameless, Rail };
constexpr int DirectionCount = 3;
inline ChoiceInfo Info(Direction d) {
    using I = I18n::Id;
    static const ChoiceIds directions[DirectionCount] = {
        {I::direction_classic, I::direction_classic_note, "classic"},
        {I::direction_frameless, I::direction_frameless_note, "frameless"},
        {I::direction_rail, I::direction_rail_note, "rail"},
    };
    const int i = static_cast<int>(d); return Resolve(directions[i >= 0 && i < DirectionCount ? i : 0]);
}
// « Couleurs » (Réglages › Apparence): the interface's colours, src/design-system.h Palette::themes in the same
// order. A private window keeps its own; a Chrome theme or fae-theme.json goes over it.
constexpr int ColorThemeCount = 6;
inline ChoiceInfo ColorThemeInfo(int i) {
    using I = I18n::Id;
    static const ChoiceIds themes[ColorThemeCount] = {
        {I::theme_night, I::theme_night, "nuit"}, {I::color_plum, I::color_plum, "prune"}, {I::color_aubergine, I::color_aubergine, "aubergine"},
        {I::color_lavender, I::color_lavender, "lavande"}, {I::color_midnight, I::color_midnight, "minuit"}, {I::color_ink, I::color_ink, "encre"},
    };
    return Resolve(themes[i >= 0 && i < ColorThemeCount ? i : 0]);
}
// Side panel width (#127 « Redimensionner »; src/sidebar.h Resize): 248 by default, held between 220 and 360.
inline constexpr int SideWidthDefault = 248, SideWidthMin = 220, SideWidthMax = 360;
inline int SideWidth(int w) { return w < SideWidthMin ? SideWidthMin : w > SideWidthMax ? SideWidthMax : w; }
// Media autoplay (engine policy: applied when the browser starts).
enum class Autoplay { Muted, Allowed };
constexpr int AutoplayCount = 2;
inline ChoiceInfo Info(Autoplay a) {
    using I = I18n::Id;
    static const ChoiceIds choices[AutoplayCount] = {
        {I::autoplay_muted, I::autoplay_muted_note, "muted"},
        {I::autoplay_allowed, I::autoplay_allowed_note, "allowed"},
    };
    const int i = static_cast<int>(a); return Resolve(choices[i >= 0 && i < AutoplayCount ? i : 0]);
}
// The ad blocker at work: uBlock Origin Lite, or Fae's own rules (main.cpp, adBlockers).
enum class AdBlocker { Ubol, Fae };
constexpr int AdBlockerCount = 2;
inline ChoiceInfo Info(AdBlocker a) {
    using I = I18n::Id;
    static const ChoiceIds choices[AdBlockerCount] = {
        {I::ad_blocker_ubol, I::ad_blocker_ubol_note, "ubol"},
        {I::ad_blocker_fae, I::ad_blocker_fae_note, "fae"},
    };
    const int i = static_cast<int>(a); return Resolve(choices[i >= 0 && i < AdBlockerCount ? i : 0]);
}
inline std::wstring TrimText(const std::wstring& v) {
    size_t a = 0, b = v.size();
    while (a < b && iswspace(v[a])) ++a;
    while (b > a && iswspace(v[b - 1])) --b;
    return v.substr(a, b - a);
}
inline bool StartsWithNoCase(const std::wstring& v, const wchar_t* prefix) {
    for (size_t i = 0; prefix[i]; ++i) if (i >= v.size() || towlower(v[i]) != towlower(prefix[i])) return false;
    return true;
}
// A custom search engine: an http(s) URL with %s where the query goes. Returns
// the cleaned template, or empty when it cannot be used.
inline std::wstring SearchTemplate(const std::wstring& raw) {
    std::wstring v = TrimText(raw);
    if (v.empty() || v.size() > 2048 || v.find(L"%s") == std::wstring::npos) return L"";
    if (!StartsWithNoCase(v, L"https://") && !StartsWithNoCase(v, L"http://")) {
        if (v.find(L"://") != std::wstring::npos) return L"";
        v = L"https://" + v;
    }
    for (wchar_t c : v) if (iswspace(c) || c < 0x20) return L"";
    const size_t host = v.find(L"://") + 3;
    if (host >= v.size() || v[host] == L'/' || v[host] == L'%') return L"";
    return v;
}
// The custom new tab page: an http(s) address ("exemple.fr" gets https://). Empty when invalid.
inline std::wstring HomepageUrl(const std::wstring& raw) {
    std::wstring v = TrimText(raw);
    if (v.empty() || v.size() > 2048) return L"";
    if (!StartsWithNoCase(v, L"https://") && !StartsWithNoCase(v, L"http://")) {
        if (v.find(L"://") != std::wstring::npos) return L"";
        v = L"https://" + v;
    }
    for (wchar_t c : v) if (iswspace(c) || c < 0x20) return L"";
    const size_t host = v.find(L"://") + 3; size_t end = v.find_first_of(L"/?#", host); if (end == std::wstring::npos) end = v.size();
    const std::wstring name = v.substr(host, end - host);
    if (name.empty() || (name.find(L'.') == std::wstring::npos && !StartsWithNoCase(name, L"localhost"))) return L"";
    return v;
}
// Bookmarks bar under the toolbar: shown once it holds a bookmark (default), always, or never.
enum class BookmarksBar { Auto, Always, Never };
constexpr int BookmarksBarCount = 3;
inline ChoiceInfo Info(BookmarksBar b) {
    using I = I18n::Id;
    static const ChoiceIds choices[BookmarksBarCount] = {
        {I::bookmarksbar_auto, I::bookmarksbar_auto_note, "auto"},
        {I::bookmarksbar_always, I::bookmarksbar_always_note, "always"},
        {I::bookmarksbar_never, I::bookmarksbar_never_note, "never"},
    };
    const int i = static_cast<int>(b); return Resolve(choices[i >= 0 && i < BookmarksBarCount ? i : 0]);
}
inline const wchar_t* ShortLabel(BookmarksBar b) { return b == BookmarksBar::Always ? TR(bookmarksbar_always) : b == BookmarksBar::Never ? TR(bookmarksbar_never) : TR(bookmarksbar_auto_short); }
// Accent colour (#RRGGBB): groundwork for a future choice; the caret reads it today.
constexpr std::uint32_t DefaultAccent = 0xFFA98A;        // the logo's peach (Design::Accent::defaultRgb)
constexpr std::uint32_t LegacyDefaultAccent = 0x3E67FF;  // the old default blue, written to every settings file before
constexpr std::uint32_t FormerDefaultAccent = 0xF7C9A8;  // the paler peach, written the same way
inline std::string AccentText(std::uint32_t rgb) { char t[8]; const char* hex = "0123456789ABCDEF"; t[0] = '#'; for (int i = 0; i < 6; ++i) t[1 + i] = hex[(rgb >> (20 - 4 * i)) & 15]; t[7] = 0; return t; }
inline bool ParseAccent(const std::string& v, std::uint32_t& out) {
    if (v.size() != 7 || v[0] != '#') return false;
    std::uint32_t x = 0;
    for (size_t i = 1; i < 7; ++i) { const char c = v[i]; int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; if (d < 0) return false; x = x * 16 + static_cast<std::uint32_t>(d); }
    out = x; return true;
}

struct State {
    Engine engine = Engine::Google;   // the default (:g); the choice is in Réglages
    bool restoreTabs = true;       // reopen the previous session's tabs at launch
    std::wstring downloadFolder;   // empty: the system Downloads folder
    bool askWhereToSave = false;   // a save dialog for every download
    bool reduceMotion = false;     // on top of Windows' own "animation effects" switch
    bool focusMode = false;        // « Mode Focus » (src/focus-mode.h): no chrome; the tabs and toolbar float in at the top edge
    bool searchSuggestions = true; // the address bar's suggestion list
    Tracking tracking = Tracking::Balanced;
    bool passwords = true;         // offer to save and fill passwords
    bool autofill = true;          // fill forms (name, address, e-mail)
    bool clearOnExit = false;      // clear browsing data when the browser closes
    int sleepMinutes = 120;        // one of SleepChoices
    int zoomPercent = 100;         // one of ZoomChoices
    BookmarksBar bookmarksBar = BookmarksBar::Auto;
    bool bookmarksBarRow = false;        // side tabs: the bar stays a row above the page instead of the column's grid
    bool bookmarkGrid = false;           // a bar folder opens as a classic list, else as tiles
    int pinnedSize = 0;                  // a pinned tab's tile: 0 the design's, 32 small, 58 large
    int sleepLook = 0;                   // an unloaded tab: 0 dimmed, 1 greyed, 2 struck through, 3 as the others (Motion::TabSleep::Look)
    bool sideToolbar = false;            // side tabs: the toolbar stays a row above the page instead of the column's controls
    // Window layout (#127, 2026-11-24): « Position des onglets ». Applied live, no restart; a narrow window shows
    // the panel compact without touching it.
    TabsPosition tabsPosition = TabsPosition::Top;
    Direction direction = Direction::Classic;
    bool addressFullWidth = false; // the address field takes all the room between the navigation and the tools
    int colorTheme = 0;            // an index of ColorThemeInfo
    // The side panel's width (#127 « Redimensionner »): dragged on its edge, 220 .. 360 DIP, 248 by default; per profile
    // (this file is the profile's). Read back clamped; anything else keeps 248.
    int sideWidth = SideWidthDefault;
    std::uint32_t accent = DefaultAccent; // #RRGGBB
    std::wstring customSearch;     // Engine::Custom: http(s) template with %s (SearchTemplate)
    NewTabPage newTabPage = NewTabPage::Ascii;
    std::wstring homepage;         // NewTabPage::Custom (HomepageUrl)
    TabPosition tabPosition = TabPosition::End;
    bool confirmCloseTabs = true;  // ask before closing a window with several tabs
    bool closeWithLastTab = false; // closing the last tab closes the window (else a blank tab stays)
    bool adBlock = true;           // bundled content blocker
    AdBlocker adBlocker = AdBlocker::Ubol;   // which one
    bool youtubeCap = true;        // YouTube plays no more quality than its player shows (src/youtube-cap.h)
    bool httpsOnly = false;        // upgrade to https, warn before an http-only site
    bool blockThirdPartyCookies = false;
    bool extensionUpdates = true;  // the store's extensions looked at once a day (src/extension-update.h)
    bool faeUpdates = true;        // Fae itself, once a day (src/self-update-host.h)
    bool cleanLinks = true;        // tracking parameters dropped from the links opened and copied
    bool memorySaver = true;       // background tabs ask the engine to trim memory
    bool unloadCollapsed = false;  // collapsing a tab group unloads its pages
    // « Mode Plume »: the least memory. Only the tab on screen keeps its page; a tab left is unloaded and
    // reloads when it comes back; a restored session loads only the visible tab; a leaner engine (its arguments apply
    // at the next start of the profile's engine); the ad blocker's extra lists; the interface trimmed when minimized.
    bool plume = false;
    bool smooth = false;           // the preset outside « Mode Plume »: Fluide, else Équilibré (PerformanceOf)
    int keepTabs = -1;             // one of KeepTabsChoices
    int memoryBudget = -1;         // one of MemoryBudgetChoices (MB)
    bool plumeButton = false;      // the feather that switches the mode, shown in the toolbar / the column: in the main menu, there when asked for
    bool hermesBridge = false;     // Hermès may drive its own tabs through 127.0.0.1 (src/hermes-bridge.h)
    bool muteBackground = false;   // only the active tab plays sound
    Autoplay autoplay = Autoplay::Muted;
    bool grayscaleText = false;    // page text in grayscale antialiasing, like the chrome (engine flag)
    // Annotations (dev/preview builds with the annotation mode; read by src/annotation-mode.h).
    bool annotationConnectPrompt = true; // « Connecter un agent » opens at the mode's launch while no agent is connected
    int annotationConnectDeclines = 0;   // « Plus tard » answers, 0..MaxConnectDeclines (at the max the modal stops opening)
    int annotationRetentionDays = 30;    // done annotations kept that long: one of RetentionChoices (Réglages › Annotations · B « Garder les annotations terminées »; 30 by default)
    bool annotationOnboarded = false;    // the mode's onboarding (#125, src/annotation-onboarding.h) was finished or skipped: never shown again
    // « Plus tard » on the Réglages card « Voulez-vous avoir Fae comme navigateur par défaut ? »: when (UTC seconds,
    // 0 = never). The card stays away DefaultBrowserLaterDays from then (DefaultBrowserCardDue).
    long long defaultBrowserLaterAt = 0;
    bool sideTabsOffered = false;        // « Mettre les onglets sur le côté » was offered, once, on a crowded strip
    bool operator==(const State& o) const {
        return engine == o.engine && restoreTabs == o.restoreTabs && downloadFolder == o.downloadFolder &&
               askWhereToSave == o.askWhereToSave && reduceMotion == o.reduceMotion && focusMode == o.focusMode && searchSuggestions == o.searchSuggestions &&
               tracking == o.tracking && passwords == o.passwords && autofill == o.autofill && clearOnExit == o.clearOnExit &&
               sleepMinutes == o.sleepMinutes && zoomPercent == o.zoomPercent && customSearch == o.customSearch &&
               newTabPage == o.newTabPage && homepage == o.homepage && tabPosition == o.tabPosition &&
               confirmCloseTabs == o.confirmCloseTabs && closeWithLastTab == o.closeWithLastTab && adBlock == o.adBlock && adBlocker == o.adBlocker && youtubeCap == o.youtubeCap &&
               httpsOnly == o.httpsOnly && blockThirdPartyCookies == o.blockThirdPartyCookies && cleanLinks == o.cleanLinks && extensionUpdates == o.extensionUpdates && faeUpdates == o.faeUpdates && memorySaver == o.memorySaver && unloadCollapsed == o.unloadCollapsed && plume == o.plume && smooth == o.smooth && keepTabs == o.keepTabs && memoryBudget == o.memoryBudget && plumeButton == o.plumeButton && hermesBridge == o.hermesBridge &&
               muteBackground == o.muteBackground && autoplay == o.autoplay && grayscaleText == o.grayscaleText &&
               bookmarksBar == o.bookmarksBar && bookmarksBarRow == o.bookmarksBarRow && sideToolbar == o.sideToolbar && pinnedSize == o.pinnedSize && sleepLook == o.sleepLook && bookmarkGrid == o.bookmarkGrid && tabsPosition == o.tabsPosition && direction == o.direction && addressFullWidth == o.addressFullWidth && colorTheme == o.colorTheme && sideWidth == o.sideWidth && accent == o.accent &&
               annotationConnectPrompt == o.annotationConnectPrompt && annotationConnectDeclines == o.annotationConnectDeclines &&
               annotationRetentionDays == o.annotationRetentionDays && annotationOnboarded == o.annotationOnboarded && defaultBrowserLaterAt == o.defaultBrowserLaterAt && sideTabsOffered == o.sideTabsOffered;
    }
};
// What a panel interaction changed; the host applies and saves it.
enum class Change { Engine, RestoreTabs, DownloadFolder, AskWhereToSave, ReduceMotion,
                    SearchSuggestions, Tracking, Passwords, Autofill, ClearOnExit, Sleep, Zoom,
                    CustomSearch, NewTabPage, Homepage, TabPosition, ConfirmCloseTabs, CloseWithLastTab,
                    AdBlock, YouTubeCap, ExtensionUpdates, FaeUpdates, HttpsOnly, ThirdPartyCookies, MemorySaver, UnloadCollapsed, MuteBackground, Autoplay, BookmarksBar, GrayscaleText,
                    AnnotationConnectPrompt, DefaultBrowserLater, TabsPosition, FocusMode,
                    AnnotationRetention,   // Réglages › Annotations · B: « Garder les annotations terminées »
                    UiDirection,           // Réglages › Apparence › Disposition: the direction and the tabs' place, chosen as one
                    AddressWidth,          // Réglages › Apparence › the address bar's width
                    ColorTheme,            // Réglages › Apparence › Couleurs
                    Plume,          // « Mode Plume »
                    Performance,    // Réglages › Performances: the preset (Fluide, Équilibré) or a threshold
                    HermesBridge }; // Réglages › Hermès
inline Performance PerformanceOf(const State& s) { return s.plume ? Performance::Plume : s.smooth ? Performance::Smooth : Performance::Balanced; }
inline MemoryPlan PlanOf(const State& s) {
    MemoryPlan p = PresetPlan(PerformanceOf(s));
    if (s.keepTabs > 0) p.live = s.keepTabs;
    if (s.memoryBudget >= 0) { p.softMb = s.memoryBudget; p.hardMb = s.memoryBudget * 3 / 2; }
    return p;
}
// Annotations: the connect modal stops opening by itself after this many « Plus tard » (src/annotation-mode.h).
inline constexpr int MaxConnectDeclines = 3;
inline constexpr int RetentionChoices[] = {7, 30, 90};
// « Proposer de connecter un agent au lancement du mode » as the switch shows it: on while the modal would
// still open by itself (not turned off, and fewer than MaxConnectDeclines « Plus tard »).
inline bool ConnectPromptActive(const State& s) { return s.annotationConnectPrompt && s.annotationConnectDeclines < MaxConnectDeclines; }
// Flipping that switch: off = no more prompts; on again = prompts back and the « Plus tard » count restarts at 0.
inline void SetConnectPrompt(State& s, bool on) { s.annotationConnectPrompt = on; if (on) s.annotationConnectDeclines = 0; }
// The « navigateur par défaut » card (while Browser is not the default): hidden for 30 days after « Plus tard ». A clock
// set back before the answer counts as within the 30 days (the card does not come back early).
inline constexpr long long DefaultBrowserLaterDays = 30;
inline bool DefaultBrowserCardDue(const State& s, long long now) {
    if (s.defaultBrowserLaterAt <= 0) return true;
    return now - s.defaultBrowserLaterAt >= DefaultBrowserLaterDays * 24 * 60 * 60;
}

inline void Write(std::ostream& out, const State& s) {
    out << "browser-settings 1\n"
        << "engine=" << Info(s.engine).key << '\n'
        << "restore-tabs=" << (s.restoreTabs ? 1 : 0) << '\n'
        << "download-folder=" << NativeChrome::Downloads::ToUtf8(s.downloadFolder) << '\n'
        << "ask-where-to-save=" << (s.askWhereToSave ? 1 : 0) << '\n'
        << "reduce-motion=" << (s.reduceMotion ? 1 : 0) << '\n'
        << "focus-mode=" << (s.focusMode ? 1 : 0) << '\n'
        << "search-suggestions=" << (s.searchSuggestions ? 1 : 0) << '\n'
        << "tracking=" << Info(s.tracking).key << '\n'
        << "passwords=" << (s.passwords ? 1 : 0) << '\n'
        << "autofill=" << (s.autofill ? 1 : 0) << '\n'
        << "clear-on-exit=" << (s.clearOnExit ? 1 : 0) << '\n'
        << "sleep-minutes=" << s.sleepMinutes << '\n'
        << "zoom-percent=" << s.zoomPercent << '\n'
        << "custom-search=" << NativeChrome::Downloads::ToUtf8(s.customSearch) << '\n'
        << "new-tab-page=" << Info(s.newTabPage).key << '\n'
        << "homepage=" << NativeChrome::Downloads::ToUtf8(s.homepage) << '\n'
        << "tab-position=" << Info(s.tabPosition).key << '\n'
        << "confirm-close-tabs=" << (s.confirmCloseTabs ? 1 : 0) << '\n'
        << "close-with-last-tab=" << (s.closeWithLastTab ? 1 : 0) << '\n'
        << "ad-block=" << (s.adBlock ? 1 : 0) << '\n'
        << "ad-blocker=" << Info(s.adBlocker).key << '\n'
        << "youtube-cap=" << (s.youtubeCap ? 1 : 0) << '\n'
        << "https-only=" << (s.httpsOnly ? 1 : 0) << '\n'
        << "block-third-party-cookies=" << (s.blockThirdPartyCookies ? 1 : 0) << '\n'
        << "extension-updates=" << (s.extensionUpdates ? 1 : 0) << '\n'
        << "fae-updates=" << (s.faeUpdates ? 1 : 0) << '\n'
        << "clean-links=" << (s.cleanLinks ? 1 : 0) << '\n'
        << "memory-saver=" << (s.memorySaver ? 1 : 0) << '\n'
        << "unload-collapsed=" << (s.unloadCollapsed ? 1 : 0) << '\n'
        << "plume=" << (s.plume ? 1 : 0) << '\n'
        << "performance=" << (s.smooth ? "smooth" : "balanced") << '\n'
        << "keep-tabs=" << s.keepTabs << '\n'
        << "memory-budget=" << s.memoryBudget << '\n'
        << "feather-button=" << (s.plumeButton ? 1 : 0) << '\n'
        << "hermes-bridge=" << (s.hermesBridge ? 1 : 0) << '\n'
        << "mute-background=" << (s.muteBackground ? 1 : 0) << '\n'
        << "autoplay=" << Info(s.autoplay).key << '\n'
        << "grayscale-text=" << (s.grayscaleText ? 1 : 0) << '\n'
        << "bookmarks-bar=" << Info(s.bookmarksBar).key << '\n'
        << "bookmarks-bar-row=" << (s.bookmarksBarRow ? 1 : 0) << '\n'
        << "bookmark-folders=" << (s.bookmarkGrid ? "grid" : "list") << '\n'
        << "pinned-size=" << s.pinnedSize << '\n'
        << "sleep-look=" << s.sleepLook << '\n'
        << "side-toolbar=" << (s.sideToolbar ? 1 : 0) << '\n'
        << "tabs-position=" << Info(s.tabsPosition).key << '\n'
        << "ui-direction=" << Info(s.direction).key << '\n'
        << "address-full-width=" << (s.addressFullWidth ? 1 : 0) << '\n'
        << "color-theme=" << ColorThemeInfo(s.colorTheme).key << '\n'
        << "side-width=" << s.sideWidth << '\n'
        << "accent=" << AccentText(s.accent) << '\n'
        << "annotation-connect-prompt=" << (s.annotationConnectPrompt ? 1 : 0) << '\n'
        << "annotation-connect-declines=" << s.annotationConnectDeclines << '\n'
        << "annotation-retention-days=" << s.annotationRetentionDays << '\n'
        << "annotation-onboarded=" << (s.annotationOnboarded ? 1 : 0) << '\n'
        << "default-browser-later=" << s.defaultBrowserLaterAt << '\n'
        << "side-tabs-offered=" << (s.sideTabsOffered ? 1 : 0) << '\n';
}
inline State Read(std::istream& in) {
    State s; std::string line;
    // #127 trial builds wrote the layout as two keys (« layout=top-bar|side-panel », « sidebar=complete|compact »): read
    // when « tabs-position » is absent, never written back.
    bool position = false, legacySide = false, legacyCompact = false;
    if (!std::getline(in, line)) return s;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line != "browser-settings 1") return s;
    auto flag = [](const std::string& v, bool& out) { if (v == "1") out = true; else if (v == "0") out = false; };
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto eq = line.find('='); if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq), value = line.substr(eq + 1);
        if (key == "engine") { for (int i = 0; i < EngineCount; ++i) if (value == Info(static_cast<Engine>(i)).key) s.engine = static_cast<Engine>(i); }
        else if (key == "restore-tabs") flag(value, s.restoreTabs);
        else if (key == "ask-where-to-save") flag(value, s.askWhereToSave);
        else if (key == "reduce-motion") flag(value, s.reduceMotion);
        else if (key == "focus-mode") flag(value, s.focusMode);
        else if (key == "search-suggestions") flag(value, s.searchSuggestions);
        else if (key == "passwords") flag(value, s.passwords);
        else if (key == "autofill") flag(value, s.autofill);
        else if (key == "clear-on-exit") flag(value, s.clearOnExit);
        else if (key == "tracking") { for (int i = 0; i < TrackingCount; ++i) if (value == Info(static_cast<Tracking>(i)).key) s.tracking = static_cast<Tracking>(i); }
        else if (key == "sleep-minutes") { for (int m : SleepChoices) if (value == std::to_string(m)) s.sleepMinutes = m; }
        else if (key == "zoom-percent") { for (int z : ZoomChoices) if (value == std::to_string(z)) s.zoomPercent = z; }
        else if (key == "confirm-close-tabs") flag(value, s.confirmCloseTabs);
        else if (key == "close-with-last-tab") flag(value, s.closeWithLastTab);
        else if (key == "ad-block") flag(value, s.adBlock);
        else if (key == "ad-blocker") { for (int i = 0; i < AdBlockerCount; ++i) if (value == Info(static_cast<AdBlocker>(i)).key) s.adBlocker = static_cast<AdBlocker>(i); }
        else if (key == "youtube-cap") flag(value, s.youtubeCap);
        else if (key == "https-only") flag(value, s.httpsOnly);
        else if (key == "extension-updates") flag(value, s.extensionUpdates);
        else if (key == "fae-updates") flag(value, s.faeUpdates);
        else if (key == "clean-links") flag(value, s.cleanLinks);
        else if (key == "block-third-party-cookies") flag(value, s.blockThirdPartyCookies);
        else if (key == "memory-saver") flag(value, s.memorySaver);
        else if (key == "unload-collapsed") flag(value, s.unloadCollapsed);
        else if (key == "plume") flag(value, s.plume);
        else if (key == "performance") { if (value == "smooth") s.smooth = true; else if (value == "balanced") s.smooth = false; }
        else if (key == "keep-tabs") { for (int n : KeepTabsChoices) if (value == std::to_string(n)) s.keepTabs = n; }
        else if (key == "memory-budget") { for (int n : MemoryBudgetChoices) if (value == std::to_string(n)) s.memoryBudget = n; }
        // « plume-button » (earlier versions) said « shown » in every file, chosen or not: not read back.
        else if (key == "feather-button") flag(value, s.plumeButton);
        else if (key == "hermes-bridge") flag(value, s.hermesBridge);
        else if (key == "mute-background") flag(value, s.muteBackground);
        else if (key == "grayscale-text") flag(value, s.grayscaleText);
        else if (key == "annotation-launcher") {}   // V2 « Afficher le lanceur d'annotations »: since V3 the launcher only exists in the mode (read, ignored, not written back)
        else if (key == "annotation-connect-prompt") flag(value, s.annotationConnectPrompt);
        else if (key == "annotation-onboarded") flag(value, s.annotationOnboarded);
        else if (key == "bookmarks-bar-row") flag(value, s.bookmarksBarRow);
        else if (key == "bookmark-folders") s.bookmarkGrid = value == "grid";
        else if (key == "side-toolbar") flag(value, s.sideToolbar);
        else if (key == "pinned-size") s.pinnedSize = value == "32" ? 32 : value == "58" ? 58 : 0;
        else if (key == "sleep-look") s.sleepLook = value.size() == 1 && value[0] >= '0' && value[0] <= '3' ? value[0] - '0' : 0;
        else if (key == "side-tabs-offered") flag(value, s.sideTabsOffered);
        else if (key == "address-full-width") flag(value, s.addressFullWidth);
        else if (key == "annotation-connect-declines") { for (int n = 0; n <= MaxConnectDeclines; ++n) if (value == std::to_string(n)) s.annotationConnectDeclines = n; }
        else if (key == "default-browser-later") { char* end = nullptr; const long long t = value.empty() || value.size() > 18 ? 0 : std::strtoll(value.c_str(), &end, 10); if (end && !*end && t > 0) s.defaultBrowserLaterAt = t; }
        else if (key == "annotation-retention-days") { for (int d : RetentionChoices) if (value == std::to_string(d)) s.annotationRetentionDays = d; }
        else if (key == "new-tab-page") { for (int i = 0; i < NewTabPageCount; ++i) if (value == Info(static_cast<NewTabPage>(i)).key) s.newTabPage = static_cast<NewTabPage>(i); }
        else if (key == "tab-position") { for (int i = 0; i < TabPositionCount; ++i) if (value == Info(static_cast<TabPosition>(i)).key) s.tabPosition = static_cast<TabPosition>(i); }
        else if (key == "autoplay") { for (int i = 0; i < AutoplayCount; ++i) if (value == Info(static_cast<Autoplay>(i)).key) s.autoplay = static_cast<Autoplay>(i); }
        else if (key == "custom-search") { std::wstring v; if (value.size() < 4096 && NativeChrome::Downloads::FromUtf8(value, v)) s.customSearch = SearchTemplate(v); }
        else if (key == "homepage") { std::wstring v; if (value.size() < 4096 && NativeChrome::Downloads::FromUtf8(value, v)) s.homepage = HomepageUrl(v); }
        else if (key == "bookmarks-bar") { for (int i = 0; i < BookmarksBarCount; ++i) if (value == Info(static_cast<BookmarksBar>(i)).key) s.bookmarksBar = static_cast<BookmarksBar>(i); }
        else if (key == "tabs-position") { for (int i = 0; i < TabsPositionCount; ++i) if (value == Info(static_cast<TabsPosition>(i)).key) { s.tabsPosition = static_cast<TabsPosition>(i); position = true; } }
        else if (key == "ui-direction") { for (int i = 0; i < DirectionCount; ++i) if (value == Info(static_cast<Direction>(i)).key) s.direction = static_cast<Direction>(i); }
        else if (key == "color-theme") { for (int i = 0; i < ColorThemeCount; ++i) if (value == ColorThemeInfo(i).key) s.colorTheme = i; }
        else if (key == "side-width") { char* end = nullptr; const long w = value.empty() || value.size() > 4 ? 0 : std::strtol(value.c_str(), &end, 10); if (end && !*end && w > 0) s.sideWidth = SideWidth(static_cast<int>(w)); }
        else if (key == "layout") { if (value == "side-panel") legacySide = true; else if (value == "top-bar") legacySide = false; }
        else if (key == "sidebar") { if (value == "compact") legacyCompact = true; else if (value == "complete") legacyCompact = false; }
        else if (key == "accent") { std::uint32_t rgb = 0; if (ParseAccent(value, rgb)) s.accent = rgb == LegacyDefaultAccent || rgb == FormerDefaultAccent ? DefaultAccent : rgb; }   // no setting ever chose it: the old default follows the new one
        else if (key == "download-folder") { std::wstring folder; if (value.size() < 32768 && NativeChrome::Downloads::FromUtf8(value, folder)) s.downloadFolder = folder; }
    }
    if (!position && legacySide) s.tabsPosition = legacyCompact ? TabsPosition::Compact : TabsPosition::Side;
    // A custom choice without its address falls back to the default.
    if (s.engine == Engine::Custom && s.customSearch.empty()) s.engine = Engine::Google;
    if (s.newTabPage == NewTabPage::Custom && s.homepage.empty()) s.newTabPage = NewTabPage::Ascii;
    return s;
}
// ---- Site permissions (settings › Autorisations) ----------------------------
// What a site may use. The host maps these to COREWEBVIEW2_PERMISSION_KIND, except ScreenShare (#121 « Toujours bloquer
// ce site »): WebView2 has no kind for screen capture, so Browser keeps it (Block only, never Allow) in its own file; and
// ExternalApp (« Toujours autoriser ce site à ouvrir les liens … », src/external-app-grants.h): Allow only, never Block;
// Tabs (QA Fenêtres 18 « Toujours autoriser ce site », src/popup-allows.h: tabs opened without a click): Allow only too.
// Order = the rows of a site's page. Everything the engine can remember has its own name: « Autre » said nothing.
enum class Permission { Camera, Microphone, Location, Notifications, Clipboard, Downloads, Files, Autoplay, Midi, Storage, Windows, Fonts, Sensors, Other, ScreenShare, ExternalApp, Tabs };
enum class PermissionState { Ask, Allow, Block };
struct SitePermission { Permission kind = Permission::Other; PermissionState state = PermissionState::Ask; };
struct Site { std::wstring origin; std::vector<SitePermission> permissions; };
inline const wchar_t* PermissionName(Permission p) {
    switch (p) {
    case Permission::Camera: return TR(permission_camera);
    case Permission::Microphone: return TR(permission_microphone);
    case Permission::Location: return TR(permission_location);
    case Permission::Notifications: return TR(permission_notifications);
    case Permission::Clipboard: return TR(permission_clipboard);
    case Permission::ScreenShare: return TR(permission_screen_share);
    case Permission::ExternalApp: return TR(permission_external_apps);
    case Permission::Tabs: return TR(permission_tabs);
    case Permission::Downloads: return TR(perm_noun_downloads);
    case Permission::Files: return TR(perm_noun_files);
    case Permission::Autoplay: return TR(perm_noun_autoplay);
    case Permission::Midi: return TR(perm_noun_midi);
    case Permission::Storage: return TR(perm_noun_storage);
    case Permission::Windows: return TR(perm_noun_windows);
    case Permission::Fonts: return TR(perm_noun_fonts);
    case Permission::Sensors: return TR(perm_noun_sensors);
    default: return TR(permission_kind_misc);
    }
}
// The value shown in a row agrees with the noun in French: « Caméra · Autorisée », « Micro · Autorisé »
// (one catalog message per agreement; English has a single form).
inline std::wstring PermissionValue(Permission p, PermissionState s) {
    if (s == PermissionState::Ask) return TR(permission_ask);
    const bool allow = s == PermissionState::Allow;
    if (p == Permission::Notifications || p == Permission::ExternalApp || p == Permission::Fonts) return allow ? TR(permission_allowed_fem_plural) : TR(permission_blocked_fem_plural);
    if (p == Permission::Tabs || p == Permission::Downloads || p == Permission::Files || p == Permission::Midi || p == Permission::Sensors) return allow ? TR(permission_allowed_plural) : TR(permission_blocked_plural);   // « Onglets · Autorisés »
    if (p == Permission::Camera || p == Permission::Location || p == Permission::Autoplay || p == Permission::Windows || p == Permission::Other) return allow ? TR(permission_allowed_fem) : TR(permission_blocked_fem);
    return allow ? TR(permission_allowed) : TR(permission_blocked);
}
// The choices of a site's permission row (Réglages › Autorisations des sites), in menu order, each a state the row can
// show. Camera, micro, position…: Autoriser / Demander / Bloquer with their notes. Screen sharing (#121, only ever
// remembered as « Bloquer »): Demander / Bloquer. External apps (Designer, 27/11: two states like the row's value, not
// actions, no notes): « Autorisées » / « Demander à chaque fois », which forgets what « Toujours autoriser ce site à ouvrir
// les liens … » remembered.
struct PermissionChoice { PermissionState state; const wchar_t* label; const wchar_t* note; };
inline std::vector<PermissionChoice> PermissionChoices(Permission p) {
    if (p == Permission::ExternalApp)
        return {{PermissionState::Allow, TR(permission_allowed_fem_plural), L""}, {PermissionState::Ask, TR(permission_ask_every_time), L""}};
    // Tabs (QA Fenêtres 18): the popover's two states; « Bloqués » forgets « Toujours autoriser ce site » (refused without a
    // click again, the default).
    if (p == Permission::Tabs)
        return {{PermissionState::Allow, TR(permission_allowed_plural), L""}, {PermissionState::Block, TR(permission_blocked_plural), L""}};
    std::vector<PermissionChoice> out;
    if (p != Permission::ScreenShare) out.push_back({PermissionState::Allow, TR(permission_choice_allow), TR(permission_choice_allow_note)});
    out.push_back({PermissionState::Ask, TR(permission_ask), TR(permission_choice_ask_note)});
    out.push_back({PermissionState::Block, TR(permission_choice_block), TR(permission_choice_block_note)});
    return out;
}
// "Caméra, micro" / "Notifications bloquées": the list's second line for a site.
inline std::wstring SiteSummary(const Site& site) {
    std::wstring allowed, blocked;
    for (const auto& perm : site.permissions) {
        std::wstring name = PermissionName(perm.kind);
        if (perm.state == PermissionState::Allow) { if (!allowed.empty()) { name[0] = static_cast<wchar_t>(towlower(name[0])); allowed += L", "; } allowed += name; }
        else if (perm.state == PermissionState::Block) { if (!blocked.empty()) { name[0] = static_cast<wchar_t>(towlower(name[0])); blocked += L", "; } blocked += name; }
    }
    if (!blocked.empty()) blocked = site.permissions.size() > 1 ? TRF(permission_summary_blocked_many, blocked) : TRF(permission_summary_blocked, blocked);
    if (allowed.empty()) return blocked;
    return blocked.empty() ? allowed : allowed + L" · " + blocked;
}

// « :b recette » : one search with another engine, by the short names Brave gives its built-in engines. `terms` receives
// the words; false when `typed` does not start with one of them followed by words.
inline bool KeywordEngine(const std::wstring& typed, Engine& engine, std::wstring& terms) {
    static const std::pair<const wchar_t*, Engine> known[] = {{L":g", Engine::Google}, {L":d", Engine::DuckDuckGo}, {L":b", Engine::Bing},
                                                              {L":q", Engine::Qwant}, {L":e", Engine::Ecosia}, {L":br", Engine::BraveSearch}};
    const size_t at = typed.find_first_not_of(L" \t"); if (at == std::wstring::npos || typed[at] != L':') return false;
    const size_t end = typed.find_first_of(L" \t", at); if (end == std::wstring::npos) return false;
    const size_t words = typed.find_first_not_of(L" \t", end); if (words == std::wstring::npos) return false;
    std::wstring key = typed.substr(at, end - at); for (auto& c : key) if (c >= L'A' && c <= L'Z') c += 32;
    for (const auto& k : known) if (key == k.first) { engine = k.second; terms = typed.substr(words); return true; }
    return false;
}
// Search URL for already percent-encoded terms. A custom template gets the
// terms at each %s; an unusable one falls back to Google (the default engine).
inline std::wstring SearchUrl(Engine engine, const std::wstring& encodedTerms, const std::wstring& customSearch = L"") {
    if (engine == Engine::Custom) {
        const std::wstring t = SearchTemplate(customSearch);
        if (t.empty()) return std::wstring(Info(Engine::Google).search) + encodedTerms;
        std::wstring out; size_t at = 0, hit;
        while ((hit = t.find(L"%s", at)) != std::wstring::npos) { out += t.substr(at, hit - at) + encodedTerms; at = hit + 2; }
        return out + t.substr(at);
    }
    return std::wstring(Info(engine).search) + encodedTerms;
}
} // namespace BrowserSettings
