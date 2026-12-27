#pragma once
// Réglages: a page of Fae's own, shown in a tab (it was a drawer). The host opens the tab and gives the page's
// place (src/settings-tab.h); this window is a child of the main one, painted with Direct2D through its own Chrome.
//  - The head: every section by its name, and the search, which finds a setting wherever it is.
//  - A section says one thing, six rows at most at first sight; the rest is behind « Plus d'options ».
//  - Two columns (Apparence, Onglets, Raccourcis: a picture of what the setting changes, then the settings) when the window
//    is wide enough, else one. Layout::Place decides, from the page's size, before anything is laid out or painted.
//  - A choice among a few is a segmented control; among many, the native menu; a yes or no, a switch.
//
// Motion: every lane retargets from the value on screen, so a toggle flicked twice never jumps. Switch knobs and the
// segments' plate slide on a short spring; a section fades in; a page of a section (Autorisations › site) pushes in from
// the right (iOS navigation) and pops back the same way; address fields unfold under the choice that needs them, edited in
// a native EDIT laid over the field. Reduced motion keeps every state change and drops the travel.
#include <windowsx.h>
#include <dwmapi.h>
#include "resize-border.h"     // the window's resize border wins over the drawer on the window's edges
#include <commctrl.h>
#include <array>
#include <ctime>
#include <map>
#include <functional>
#include <vector>
#include "chrome.h"
#include "fae-kit.h"
#include "settings-visuals.h"
#include "shortcuts-panel.h"
#include "downloads.h"
#include "settings.h"
#include "context-menu.h"
#include "native-ui.h"
#include "tooltip.h"
#include "accessibility.h"
#include "svg-path.h"
#include "profile-editor.h"
#include "i18n.h"
#include "ui-language.h"

namespace NativeChrome {
namespace SettingsUI {
using Downloads::Lane; using Downloads::Spring; using Downloads::Easing; using Downloads::Settle;
using BrowserSettings::Engine;

// ---- Hit identifiers ----------------------------------------------------------
// ---- Hit identifiers ----------------------------------------------------------
enum Hit : int {
    None = 0, Back = 2, EngineBase = 10, More = 20,   // More: « Plus d'options »
    RestoreTabs = 30, Folder = 31, AskWhere = 32, ReduceMotion = 33, Suggestions = 34, Passwords = 35, Autofill = 36, ClearOnExit = 37,
    ConfirmClose = 38, CloseWithLastTab = 39, AdBlock = 60, HttpsOnly = 61, ThirdPartyCookies = 62, MemorySaver = 63, MuteBackground = 64, GrayscaleText = 65,
    ClearData = 40, ResetAll = 42, ResetSite = 43, ManagePasswords = 44, ImportData = 46, ImportPasswords = 74, DefaultMake = 48, HomeExtrasHit = 41,
    AboutVersion = 49,   // « À propos de Fae »
    Tracking = 50, Sleep = 51, Zoom = 52, Permissions = 53, HomePageHit = 54, TabPositionHit = 55, AutoplayHit = 56, BookmarksBarHit = 57, BookmarksRowHit = 45, SideToolbarHit = 47,
    CustomSearchField = 70, HomepageField = 71, SearchField = 72, SearchDismiss = 73,
    CatEngine = 80, CatProfiles = 85, ProfileDelete = 86, ProfileEditorHit = 87, ProfileClearData = 88, ProfileRowBase = 700,   // the engine's choice; Général › Profils
    LanguageHit = 66,      // « Langue »: browser-wide interface language, applied at next start
    FocusModeHit = 68,
    SiteBase = 100, PermissionBase = 400, ResultBase = 600,
    // QC Réglages 3: Mots de passe › « Adresses e‑mail » (its row 58, its « Tout retirer » 59), one hit per e-mail and one
    // per ✕ (Forms::Store::Limit = 500 each).
    EmailsHit = 58, EmailsResetAll = 59, EmailBase = 1000, EmailRemoveBase = 1600,
    // Confidentialité › « Zoom par site » (its row 75), one hit per site and one per ✕ (1000 each).
    ZoomsHit = 75, ZoomBase = 3000, ZoomRemoveBase = 4000,
    AdBlockerHit = 7000, YouTubeCap = 7001, AdSitesHit = 7002, AdSiteAdd = 7003, AdSiteBase = 5000, AdSiteRemoveBase = 6000,
    EmailsStartEmpty = 67, EmailsTroubleTip = 69,   // QC Réglages 3 (Designer 17/12): the unusable file's button, its sentence's tooltip
    // Extensions (the store, a folder, a .crx, one row per extension) and Apparence (the theme, « Revenir à Nuit
    // violette », the personalisation file). Performances (the preset, its two thresholds).
    PresetHit = 7101, KeepTabsHit = 7102, MemoryBudgetHit = 7103, TasksHit = 7104,
    ExtAutoUpdate = 7200, ExtCheckNow = 7201,   // the store's extensions kept up to date
    FaeAutoUpdate = 7202, FaeCheckNow = 7203, FaeRestartHit = 7204,   // Fae itself
    UnloadCollapsed = 7105,
    ExtStoreHit = 77, ExtUnpackedHit = 78, ExtCrxHit = 79, ThemeHit = 99, ThemeResetHit = 808, ThemeFileHit = 809, DirectionHit = 810, ColorThemeHit = 815, ExtensionRowBase = 2100, ScriptRowBase = 2200,
    HermesBridgeHit = 812, AddressWidthHit = 813, PinSizeHit = 814, SleepLookHit = 816,
    BookmarkFoldersHit = 7410, ImportHtmlHit = 7411, ExportBookmarksHit = 7412,   // Réglages › Favoris
    // Conteneurs (the section): a row per container, « Nouveau conteneur », then the rows of one container's page.
    ContainerRowBase = 2300, ContainerAdd = 7400, ContainerNameHit = 7401, ContainerColourHit = 7402, ContainerClear = 7403, ContainerDelete = 7404,
    // The sections, the rows of the shortcuts, the options of the choices (16 each).
    SectionBase = 7300, ShortcutBase = 8000, OptionBase = 20000,
};
inline bool IsSectionHit(int hit) { return hit >= SectionBase && hit < SectionBase + 12; }
inline bool IsShortcutRow(int hit) { return hit >= ShortcutBase && hit < ShortcutBase + 200; }
inline bool IsScriptRow(int hit) { return hit >= ScriptRowBase && hit < ScriptRowBase + 64; }
inline bool IsField(int hit) { return hit == CustomSearchField || hit == HomepageField || hit == SearchField; }
inline bool IsResult(int hit) { return hit >= ResultBase && hit < ResultBase + 32; }
inline int EngineHit(int index) { return EngineBase + index; }
inline bool IsEngine(int hit) { return hit >= EngineBase && hit < EngineBase + BrowserSettings::EngineCount; }
inline bool IsSite(int hit) { return hit >= SiteBase && hit < PermissionBase; }
inline bool IsEmail(int hit) { return hit >= EmailBase && hit < EmailBase + 500; }
inline bool IsEmailRemove(int hit) { return hit >= EmailRemoveBase && hit < EmailRemoveBase + 500; }
inline bool IsZoom(int hit) { return hit >= ZoomBase && hit < ZoomBase + 1000; }
inline bool IsAdSite(int hit) { return hit >= AdSiteBase && hit < AdSiteBase + 1000; }
inline bool IsAdSiteRemove(int hit) { return hit >= AdSiteRemoveBase && hit < AdSiteRemoveBase + 1000; }
// A Kind::ZoomRow (a site, its zoom or nothing) and its ✕.
inline int RowRemove(int hit) { return hit - ZoomBase + ZoomRemoveBase; }
static_assert(AdSiteRemoveBase - AdSiteBase == ZoomRemoveBase - ZoomBase);
inline bool IsZoomRemove(int hit) { return hit >= ZoomRemoveBase && hit < ZoomRemoveBase + 1000; }
inline bool IsPermission(int hit) { return hit >= PermissionBase && hit < PermissionBase + 100; }
inline bool IsProfileRow(int hit) { return hit >= ProfileRowBase && hit < ProfileRowBase + 64; }
inline bool IsContainerRow(int hit) { return hit >= ContainerRowBase && hit < ContainerRowBase + 64; }
inline bool IsExtensionRow(int hit) { return hit >= ExtensionRowBase && hit < ExtensionRowBase + 64; }
constexpr int SwitchHits[] = {RestoreTabs, AskWhere, ReduceMotion, Suggestions, Passwords, Autofill, ClearOnExit,
                              ConfirmClose, CloseWithLastTab, AdBlock, YouTubeCap, HttpsOnly, ThirdPartyCookies, MemorySaver, MuteBackground,
                              GrayscaleText, FocusModeHit, ExtAutoUpdate, FaeAutoUpdate, HermesBridgeHit, BookmarksRowHit, SideToolbarHit, UnloadCollapsed};
constexpr int SwitchCount = 23;
static_assert(sizeof(SwitchHits) / sizeof(SwitchHits[0]) == SwitchCount, "one animated switch per entry");
inline int SwitchIndex(int hit) { for (int i = 0; i < SwitchCount; ++i) if (SwitchHits[i] == hit) return i; return -1; }

// ---- Geometry (DIP, page-local) -----------
// ---- Geometry (DIP, page-local) -----------
// The boxes follow the page's size: Place() sets them before a view is laid out, painted or hit-tested (UI thread only).
namespace Layout {
using Design::Box;
// The head: the sections and the search on one line (on two when the window is narrow).
inline constexpr float navTop = 8, navItem = 32, navPad = 7, navGap = 2, margin = 12, searchWidth = 120, searchOpen = 300;
inline constexpr float columnGap = 28, platePad = 10, columnMax = 1156, singleWidth = 820, splitMin = 860;
inline float columnLeft = 12, columnRight = 888;                 // the page's column: the sections, the search and what they open share its edges
inline float width = 900, height = 600, navHeight = 40;          // the page; the head's height as wrapped
inline bool split = false, large = false;                        // two columns; the wide window's sizes (Design::Size::large)
inline float textLeft = 40, slotRight = 860, rowLeft = 30, rowRight = 870, iconLeft = 40, nameLeft = 72;   // the settings' column; a row's plate goes past it
inline float sideLeft = 12, sideRight = 12;                      // the picture's column (split)
inline float row = 44, rowText = 12, pitch = 44, viewTop = 62, clipTop = 54, descriptionWidth = 760;
inline float previewHeight = 0, previewRatio = .592f;   // the window it shows: its height for its width
inline constexpr float slot = Design::Size::compact, iconSize = Design::Size::icon;
inline constexpr float subHeader = 48;                           // « retour », the page's title
inline bool Stacked(float options) { return split || options > .62f * (slotRight - textLeft); }   // a choice: its options under its name, or beside it
inline constexpr float label = 32, rowGap = 0, groupGap = 24, padBottom = 24;   // label: 20 + 12 below
inline constexpr float folderRow = 60, twoLinePad = 10, descriptionLine = 18, siteRow = 60;
inline constexpr float emailRow = 44, emailRemove = 24, emailRemoveGlyph = 12;
inline constexpr float field = 34, fieldHint = 6, fieldRow = field + fieldHint + descriptionLine, searchField = 32;
inline constexpr float choiceTitle = 28, choiceNote = 6, choiceAfter = 14;       // a stacked choice: its title, the control, its note
inline constexpr float tile = 58, tileName = 26, tileGap = 8;
inline constexpr float keyHeight = 34, keyGap = 4, capHeight = 24, capPad = 8, capGap = 4;
inline constexpr float timeline = 92;
inline void PlaceColumn(float pageWidth) {
    const float w = std::min(pageWidth - 2 * margin, columnMax); columnLeft = std::round((pageWidth - w) / 2); columnRight = columnLeft + w;
}
inline void Place(float pageWidth, float pageHeight, bool twoColumns, bool sub) {
    PlaceColumn(pageWidth); width = pageWidth; height = pageHeight; large = width >= Design::Size::large;
    row = large ? 52.f : 44.f; rowText = (row - 20) / 2; pitch = row;
    split = twoColumns && width >= splitMin;
    if (split) {
        const float gap = large ? 36.f : columnGap;
        sideLeft = columnLeft; sideRight = std::round(columnLeft + (columnRight - columnLeft - gap) * .5536f);   // 1.24fr / 1fr
        textLeft = sideRight + gap; slotRight = columnRight;
    } else {
        const float w = std::min(columnRight - columnLeft - 2 * platePad, large ? columnMax : singleWidth);
        textLeft = std::round((width - w) / 2); slotRight = textLeft + w; sideLeft = textLeft; sideRight = slotRight;
    }
    rowLeft = textLeft - platePad; rowRight = slotRight + platePad; iconLeft = textLeft; nameLeft = iconLeft + iconSize + 12;
    viewTop = navHeight + 14 + (sub ? subHeader : 0); clipTop = viewTop - 8;
    previewHeight = std::round(std::clamp((sideRight - sideLeft) * previewRatio, 120.f, std::max(120.f, height - viewTop - 150)));
    descriptionWidth = slotRight - Kit::switchWidth - 24 - textLeft;
}
inline constexpr float TwoLine(size_t lines) { return 2 * twoLinePad + 20 + 2 + lines * descriptionLine; }
inline Box Row(float y, float h) { return {rowLeft, y, rowRight, y + h}; }
inline Box Row(float y) { return Row(y, row); }
inline Box EmailRemoveBox(float y) { return {slotRight - emailRemove, y + (emailRow - emailRemove) / 2, slotRight, y + (emailRow + emailRemove) / 2}; }
inline constexpr float cardButton = 34, cardButtonPad = 14;   // a neutral button in the list
// Search results: a card under the field, at the right; rows of title + path (8 / 10 / 12 padding).
inline constexpr float resultWidth = 380, resultGap = 6, resultRow = 8 + 20 + 2 + 18 + 8, resultPadLeft = 12, resultPadRight = 12, maxResults = 7;
inline constexpr float searchDim = .32f;                                                           // the section behind the results
inline constexpr float switchWidth = Kit::switchWidth, switchHeight = Kit::switchHeight;
inline constexpr float topFade = 16, bottomFade = 48;
inline Box Header(float top, float x0, float x1, float size) { return {x0, top + (36 - size) / 2, x1, top + (36 + size) / 2}; }
inline float HeaderTop() { return navHeight + 14; }
inline Box BackButton() { return Header(HeaderTop(), textLeft - 4, textLeft - 4 + slot + 8, slot + 8); }
inline Box Title() { return Header(HeaderTop(), textLeft + 40, slotRight, 36); }
inline Box Trailing(float y, float h) { return {slotRight - slot, y + (h - slot) / 2, slotRight, y + (h + slot) / 2}; }
inline Box Trailing(float y) { return Trailing(y, row); }
inline Box Switch(float y, float h) { return {slotRight - switchWidth, y + (h - switchHeight) / 2, slotRight, y + (h + switchHeight) / 2}; }
inline Box Icon(float y, float h) { return {iconLeft, y + (h - iconSize) / 2, iconLeft + iconSize, y + (h + iconSize) / 2}; }
inline Box Icon(float y) { return Icon(y, row); }
inline Box Chevron(float y, float h) { return {slotRight - 16, y + (h - 24) / 2, slotRight, y + (h + 24) / 2}; }
inline Box Chevron(float y) { return Chevron(y, row); }
}

namespace Timing {
inline constexpr Spring selectSpring{.26f}, switchSpring{.2f}, pageSpring{.34f};
inline constexpr Motion::Milliseconds select = Settle(.26f), toggle = Settle(.2f), press{120}, page = Settle(.34f), section{140};
}

// The sections (roots, in the head's order), then the pages a section opens.
enum class View { Main, Display, Tabs, Bookmarks, Privacy, Containers, Passwords, Downloads, Extensions, Performance, Hermes, Shortcuts,
                  Engine, Sites, Site, Profiles, Profile, Emails, Zooms, AdSites, Container };
constexpr int SectionCount = 12;
inline bool IsSection(View v) { return static_cast<int>(v) < SectionCount; }
inline int SectionHit(View v) { return SectionBase + static_cast<int>(v); }
inline View SectionOf(View v) {
    switch (v) {
    case View::Engine: case View::Profiles: case View::Profile: return View::Main;
    case View::Sites: case View::Site: case View::Zooms: case View::AdSites: return View::Privacy;
    case View::Emails: return View::Passwords;
    case View::Container: return View::Containers;
    default: return v;
    }
}
// Two columns: what the setting changes is shown beside it.
inline bool TwoColumns(View v) { return v == View::Display || v == View::Tabs || v == View::Shortcuts; }
inline const wchar_t* Title(View v) {
    switch (v) {
    case View::Main: return TR(settings_general);
    case View::Bookmarks: return TR(bookmarks_title);
    case View::Engine: return TR(settings_engine); case View::Tabs: return TR(settings_tabs); case View::Privacy: return TR(settings_privacy);
    case View::Passwords: return TR(settings_passwords);
    case View::Downloads: return TR(settings_downloads); case View::Display: return TR(settings_display); case View::Sites: return TR(settings_sites_use);
    case View::Profiles: return TR(settings_profiles);
    case View::Emails: return TR(settings_emails);
    case View::Zooms: return TR(settings_site_zoom);
    case View::Performance: return TR(settings_performance);
    case View::AdSites: return TR(settings_ad_sites);
    case View::Extensions: return TR(settings_extensions);
    case View::Hermes: return TR(settings_hermes);
    case View::Shortcuts: return TR(settings_shortcuts);
    case View::Containers: case View::Container: return TR(settings_containers);
    default: return TR(settings_title);
    }
}
// The row that opened a page (focus lands back on it when the page is popped).
inline int Opener(View v) {
    switch (v) {
    case View::Engine: return CatEngine; case View::Sites: return Permissions; case View::Profiles: return CatProfiles;
    case View::Emails: return EmailsHit; case View::Zooms: return ZoomsHit; case View::AdSites: return AdSitesHit; default: return None;
    }
}
inline const wchar_t* PresetLabel(BrowserSettings::Performance p) { return p == BrowserSettings::Performance::Plume ? TR(settings_plume) : p == BrowserSettings::Performance::Smooth ? TR(perf_smooth) : TR(perf_balanced); }

// ---- Choices among a few: a segmented control (Kit), or the colours' tiles ----
constexpr int ChoiceHits[] = {CatEngine, HomePageHit, BookmarksBarHit, Zoom, DirectionHit, ColorThemeHit, Sleep, TabPositionHit, AutoplayHit, Tracking, AdBlockerHit, PresetHit, AddressWidthHit, BookmarkFoldersHit, PinSizeHit, SleepLookHit};
constexpr int OptionsEach = 16;
inline int ChoiceNumber(int choice) { for (int i = 0; i < static_cast<int>(std::size(ChoiceHits)); ++i) if (ChoiceHits[i] == choice) return i; return -1; }
inline int OptionHit(int choice, int k) { return OptionBase + ChoiceNumber(choice) * OptionsEach + k; }
inline bool IsOption(int hit) { return hit >= OptionBase && hit < OptionBase + OptionsEach * static_cast<int>(std::size(ChoiceHits)); }
inline int ChoiceOf(int option) { return ChoiceHits[(option - OptionBase) / OptionsEach]; }
inline int OptionIndex(int option) { return (option - OptionBase) % OptionsEach; }
// The engines a click away; the others, and an address of one's own, on their page.
inline constexpr Engine QuickEngines[] = {Engine::Google, Engine::DuckDuckGo, Engine::BraveSearch, Engine::Qwant};
inline std::vector<std::wstring> ChoiceOptions(int choice) {
    using namespace BrowserSettings; std::vector<std::wstring> v;
    auto all = [&](int n, auto label) { for (int i = 0; i < n; ++i) v.push_back(label(i)); };
    switch (choice) {
    case CatEngine: for (auto e : QuickEngines) v.push_back(e == Engine::BraveSearch ? L"Brave" : Info(e).name); v.push_back(TR(settings_engine_other)); break;   // i18n-exempt: a brand
    case HomePageHit: v = {L"ASCII", TR(newtab_calm), TR(settings_home_address)}; break;   // i18n-exempt: the page's name
    case BookmarksBarHit: all(BookmarksBarCount, [](int i) { return std::wstring(ShortLabel(static_cast<BrowserSettings::BookmarksBar>(i))); }); break;
    case Zoom: all(ZoomCount, [](int i) { return ZoomLabel(ZoomChoices[i]); }); break;
    case DirectionHit: v = {TR(tabs_position_top), TR(direction_frameless_short), TR(settings_tabs_side), TR(layout_icons)}; break;   // LayoutOf's order
    case ColorThemeHit: all(ColorThemeCount, [](int i) { return std::wstring(ColorThemeInfo(i).label); }); break;
    case Sleep: all(SleepCount, [](int i) { return SleepShort(SleepChoices[i]); }); break;
    case TabPositionHit: v = {TR(settings_tab_end), TR(settings_tab_next)}; break;
    case AddressWidthHit: v = {TR(settings_address_centered), TR(settings_address_full)}; break;
    case BookmarkFoldersHit: v = {TR(settings_folders_list), TR(settings_folders_grid)}; break;
    case PinSizeHit: v = {TR(settings_pin_small), TR(settings_pin_medium), TR(settings_pin_large)}; break;
    case SleepLookHit: v = {TR(settings_sleep_dimmed), TR(settings_sleep_greyed), TR(settings_sleep_struck), TR(settings_sleep_plain)}; break;
    case AutoplayHit: all(AutoplayCount, [](int i) { return std::wstring(Info(static_cast<BrowserSettings::Autoplay>(i)).label); }); break;
    case Tracking: all(TrackingCount, [](int i) { return std::wstring(Info(static_cast<BrowserSettings::Tracking>(i)).label); }); break;
    case AdBlockerHit: all(AdBlockerCount, [](int i) { return std::wstring(Info(static_cast<AdBlocker>(i)).label); }); break;
    case PresetHit: all(PerformanceCount, [](int i) { return std::wstring(PresetLabel(static_cast<BrowserSettings::Performance>(i))); }); break;
    }
    return v;
}
// « Disposition »: where the tabs are and how the bars are laid, chosen as one (SetLayout in the same order).
inline int LayoutOf(const BrowserSettings::State& s) {
    using namespace BrowserSettings;
    return s.tabsPosition == TabsPosition::Side ? 2 : s.tabsPosition == TabsPosition::Compact ? 3 : s.direction == Direction::Frameless ? 1 : 0;
}
inline void SetLayout(BrowserSettings::State& s, int layout) {
    using namespace BrowserSettings;
    s.direction = layout == 1 ? Direction::Frameless : layout == 3 ? Direction::Rail : Direction::Classic;
    s.tabsPosition = layout == 2 ? TabsPosition::Side : layout == 3 ? TabsPosition::Compact : TabsPosition::Top;
}
// Which one is chosen (-1: none of those shown).
// The one choice whose options add up: each is a toggle, ChoiceIndex is its first one on.
inline bool AddsUp(int choice) { return choice == SleepLookHit; }
inline int ChoiceIndex(int choice, const BrowserSettings::State& s) {
    auto at = [](const auto& list, int value) { for (int i = 0; i < static_cast<int>(std::size(list)); ++i) if (list[i] == value) return i; return -1; };
    switch (choice) {
    case CatEngine: for (int i = 0; i < static_cast<int>(std::size(QuickEngines)); ++i) if (QuickEngines[i] == s.engine) return i; return static_cast<int>(std::size(QuickEngines));
    case HomePageHit: return static_cast<int>(s.newTabPage); case BookmarksBarHit: return static_cast<int>(s.bookmarksBar);
    case Zoom: return at(BrowserSettings::ZoomChoices, s.zoomPercent); case DirectionHit: return LayoutOf(s);
    case ColorThemeHit: return s.colorTheme; case Sleep: return at(BrowserSettings::SleepChoices, s.sleepMinutes);
    case TabPositionHit: return static_cast<int>(s.tabPosition); case AutoplayHit: return static_cast<int>(s.autoplay); case Tracking: return static_cast<int>(s.tracking);
    case AdBlockerHit: return static_cast<int>(s.adBlocker); case PresetHit: return static_cast<int>(BrowserSettings::PerformanceOf(s));
    case AddressWidthHit: return s.addressFullWidth ? 1 : 0; case BookmarkFoldersHit: return s.bookmarkGrid ? 1 : 0; case PinSizeHit: return s.pinnedSize == 32 ? 0 : s.pinnedSize == 58 ? 2 : 1; case SleepLookHit: return s.sleepLook == SleepLook::Normal ? 3 : s.sleepLook & SleepLook::Dimmed ? 0 : s.sleepLook & SleepLook::Greyed ? 1 : 2; default: return -1;
    }
}
// What the one chosen does, said under the control where its name is not enough.
inline std::wstring ChoiceNote(int choice, const BrowserSettings::State& s) {
    if (choice == Tracking) return BrowserSettings::Info(s.tracking).description;
    if (choice == AdBlockerHit) return BrowserSettings::Info(s.adBlocker).description;
    if (choice == SleepLookHit) return TR(settings_sleep_look_note);
    if (choice == PresetHit) { const auto p = BrowserSettings::PerformanceOf(s); return p == BrowserSettings::Performance::Smooth ? TR(perf_smooth_note) : p == BrowserSettings::Performance::Plume ? TR(settings_plume_note) : TR(perf_balanced_note); }
    return L"";
}
inline const wchar_t* ChoiceTitle(int choice) {
    switch (choice) {
    case CatEngine: return TR(settings_engine); case HomePageHit: return TR(settings_homepage); case BookmarksBarHit: return TR(settings_bookmarks_bar); case Zoom: return TR(settings_page_size);
    case DirectionHit: return TR(settings_direction); case ColorThemeHit: return TR(settings_color); case Sleep: return TR(settings_sleep_after);
    case TabPositionHit: return TR(settings_new_tabs_open); case AutoplayHit: return TR(settings_autoplay_videos); case Tracking: return TR(settings_tracking);
    case AdBlockerHit: return TR(settings_ad_blocker_choice); case PresetHit: return TR(settings_perf_choice); case AddressWidthHit: return TR(settings_address_width); case BookmarkFoldersHit: return TR(settings_bookmark_folders); case PinSizeHit: return TR(settings_pin_size); case SleepLookHit: return TR(settings_sleep_look); default: return L"";
    }
}

// One laid-out element of a view's scrolling list (content coordinates).
enum class Kind { Label, Engine, Switch, Folder, Value, Nav, SiteRow, Note, Field, Danger, ProfileRow, Editor, EmailRow, Button, ZoomRow,   // Button: neutral
                  Choice, Tiles, Preview, Timeline, Keyboard, Keys, More };
// A row: its plate under the pointer, a hairline between it and the one above.
inline bool IsRow(Kind k) { return k == Kind::Engine || k == Kind::Switch || k == Kind::Folder || k == Kind::Value || k == Kind::Nav || k == Kind::SiteRow || k == Kind::EmailRow || k == Kind::ZoomRow || k == Kind::ProfileRow || k == Kind::Keys || k == Kind::More || k == Kind::Danger; }
struct ContainerItem { int id = 0; std::wstring name, colourName; unsigned rgb = 0; bool builtin = false; };
enum ContainerAction { ContainerCreate = 1, ContainerRename, ContainerRecolour, ContainerWipe, ContainerRemove };
inline constexpr const char* ContainerDot = "M232,128A104,104,0,1,1,128,24,104.13,104.13,0,0,1,232,128Z";
struct Slot {
    Kind kind = Kind::Label; int hit = 0, index = -1;
    float top = 0, height = 44, opacity = 1;
    float clipTop = -1e6f, clipBottom = 1e6f;
    std::wstring text, value;              // label; value/summary/description text
    std::vector<std::wstring> lines;       // wrapped description
    const char* path = nullptr;            // a leading 256-unit Phosphor path (profile rows)
    const char* valueGlyph = nullptr;      // a glyph before the value (« Profils » → the current profile)
    D2D1_COLOR_F ink{1, 1, 1, 1}; bool current = false;   // profile rows: identity ink, this window's profile; More: open
    bool disabled = false;                 // shown, not actionable (no hover, not in the Tab order)
    bool error = false;                    // its lines say what went wrong (danger ink)
    bool side = false, stacked = false, rule = false;     // in the picture's column; a choice under its title; a hairline above
    std::vector<std::wstring> options;     // Choice, Tiles
    unsigned chosen = 0;                   // Choice: the options that are on, a bit each (more than one when AddsUp)
    bool tall = false; float alpha = Design::Text::secondary, padTop = 0;   // Note: plain lines from `padTop`; EmailRow: a title
    // A note folding in or out under the row (QC Réglages 5): `lines` from `noteAt` on are drawn at `noteAlpha`, `noteShift`
    // DIP from their place (they arrive from 8 DIP above as the row opens).
    size_t noteAt = SIZE_MAX; float noteAlpha = 1, noteShift = 0;
};
// « Langue »: why its last save failed, wrapped under the label (QC Réglages 6: the cause and what to do take two lines).
inline constexpr int LanguageFailedKey = -5;
// « Fermez toutes les fenêtres de Fae pour l’appliquer. » (QC Réglages 13), wrapped where it shows: under a switch's
// description, or under a value row's label.
inline constexpr int PendingSwitchKey = -6, PendingValueKey = -7, SitesNoteKey = -8, EmailsNoteKey = -9, ProfileNoteKey = -10, LastProfileNoteKey = -11;
// One profile as the page lists it.
struct ProfileItem { std::wstring id, name; const char* glyph = nullptr; D2D1_COLOR_F ink{1, 1, 1, 1}; bool current = false; };
// One installed extension as Réglages › Extensions lists it, one user script.
enum class ExtensionUpdateState { None, Ready, Rights };   // a version waits for the next start, or for an answer (more rights)
struct ExtensionItem { std::wstring name, version; bool enabled = true, options = false, pinned = false, popup = false; ExtensionUpdateState update = ExtensionUpdateState::None; std::wstring icon; };
struct ScriptItem { std::wstring name; bool enabled = true; };
inline constexpr float DrawerNoteTravel = 8;   // QC Réglages 5 (design): the note glides 8 DIP down as its row opens
// A row's note as drawn (QC Réglages 5): its lines (kept while it leaves), the row's share of their height, their opacity.
struct NoteFold { std::vector<std::wstring> lines; float h = 0, a = 0; };
// Per-frame inputs of the pure layout.
// What Fae knows of Hermès (Réglages › Hermès): the connection in a word, its last tasks, the latest first.
struct HermesInfo { struct Task { std::wstring name, state; }; std::wstring state; std::vector<Task> tasks; };
// Fae's own updates (Réglages › Général): when they were last looked for (empty: no such rows here), the version that waits.
struct FaeUpdates { std::wstring checked, ready; };
struct LayoutInput {
    const HermesInfo* hermes = nullptr;
    int openHit = 0; float openRoom = 0;                        // the value row whose list of choices is open, the room the list takes under it (animated)
    const std::map<int, std::vector<std::wstring>>* lines = nullptr; // wrapped descriptions by hit
    const std::map<int, float>* choiceWidth = nullptr;          // a choice's control at its natural width
    bool more = false; float moreAlpha = 1;                     // « Plus d'options » of this section: open, its rows' fade
    std::vector<std::wstring> noSitesLines;                     // "Ce que les sites utilisent" with nothing to manage
    float customReveal = 0, homeReveal = 0;                     // address fields unfolding (0..1)
    float customLines = 1, homeLines = 1;                       // lines under each address field (hint or error; animated)
    bool autoplayPending = false, cookiesPending = false, grayscalePending = false; // differ from what the engine started with
    const BrowserSettings::State* state = nullptr;
    const std::vector<BrowserSettings::Site>* sites = nullptr; bool sitesLoaded = false;
    bool sitesQuiet = false;   // first load still within its grace period: no « Chargement… » flash
    bool vaultManager = false; std::size_t vaultCount = 0;   // E8: the vault is active (entry shown) and its account count
    bool homeExtras = false;                                   // the home page's own settings
    bool importData = false;                                   // « Importer depuis un navigateur… » (not in a private window)
    bool importPasswords = false;                              // « Importer des mots de passe (.csv)… » (src/password-csv.h): the vault active, not private
    int site = -1;                                             // Site view: index into sites
    const std::vector<ProfileItem>* profiles = nullptr;        // Réglages › Profils
    const std::vector<ContainerItem>* containers = nullptr; int container = -1;   // Réglages › Conteneurs; the one whose page is shown
    bool readOnlyProfiles = false;
    int defaultBrowser = -1;                                   // Hooks::defaultBrowser
    FaeUpdates faeUpdates; std::wstring version; bool memory = false; int memoryMb = 0;   // « À propos »; Performances: what Fae holds now
    bool extensions = false; const std::vector<ExtensionItem>* extensionItems = nullptr; std::wstring extensionsChecked;   // Réglages › Extensions (not in a private window)
    const std::vector<ScriptItem>* scripts = nullptr;
    bool appearance = false; std::wstring themeName;          // the Chrome theme's name (empty: Nuit violette)
    float editorHeight = 0;                                    // Profils › <profil>: the editor block
    // « Langue » (shown when the host can save the preference): the saved language, and whether the last save failed.
    bool language = false; I18n::Locale languageSaved = I18n::Locale::Fr; bool languageFailed = false;
    // QC Réglages 1: « Autorisations retirées pour … » while « Annuler » stands (wrapped; its fade), the rows « Tout retirer »
    // took leaving (`ghost`, fading), the rows an undo brought back entering (ms since they landed; -1: none).
    std::vector<std::wstring> removedLines; float removedAlpha = 1;
    const std::vector<BrowserSettings::Site>* ghost = nullptr; float ghostAlpha = 0, sitesEnterMs = -1; bool reduced = false;
    // QC Réglages 3: « Adresses e‑mail » (shown: the host can read them, normal windows), most recently used first; its notes
    // wrapped; the ones « Retirer » / « Tout retirer » took, leaving where they stood (index in the list before; fade, fold).
    bool emailsShown = false, autofillOff = false, emailsRemovable = false; const std::vector<std::wstring>* emails = nullptr;
    const std::vector<std::wstring>* adSites = nullptr; bool adSiteAdd = false;   // the sites left alone (null: no row); the page on screen can join them
    const std::vector<std::pair<std::wstring, int>>* zooms = nullptr;   // « Zoom par site » (host, percent); null: no row
    int emailsTrouble = 0; std::vector<std::wstring> emailsTroubleTitle, emailsTroubleNote;   // 1 damaged, 2 newer
    std::vector<std::wstring> emailsOffLines, emailsEmptyLines; std::vector<std::pair<int, std::wstring>> emailsLeaving; float emailsLeaveA = 0, emailsLeaveH = 0;
    // The notes of « Langue », « Lecture automatique », « Bloquer les cookies tiers », « Affichage lissé » as they fold (by
    // hit). No entry: the note as it stands, fully open.
    std::map<int, NoteFold> noteFold;
};
// Phosphor regular « envelope » (the list under a field's, src/field-list.h): « Adresses e‑mail » rows (QC Réglages 3).
inline std::wstring Host(const std::wstring& origin) {
    std::wstring h = origin; const auto scheme = h.find(L"://"); if (scheme != std::wstring::npos) h = h.substr(scheme + 3);
    while (!h.empty() && h.back() == L'/') h.pop_back();
    return h;
}

// The shortcuts of the page (src/shortcuts-panel.h's list, one source): the ones used most first, the rest under « Plus d'options ».
struct ShortcutRow { const ShortcutsPanel::Shortcut* shortcut; bool first; };
inline std::vector<ShortcutRow> ShortcutRows() {
    const wchar_t* common[] = {TR(tab_new), TR(cmd_close_tab), TR(cmd_reopen_tab), TR(shortcut_go_to_address), TR(find_title), TR(focus_mode_title)};
    std::vector<ShortcutRow> first, rest;
    for (const auto* label : common) for (const auto& sec : ShortcutsPanel::Sections()) for (const auto& r : sec.rows) if (r.label == label) first.push_back({&r, true});
    for (const auto& sec : ShortcutsPanel::Sections()) for (const auto& r : sec.rows) if (ShortcutsPanel::RowShown(r) && std::none_of(first.begin(), first.end(), [&](const ShortcutRow& f) { return f.shortcut == &r; })) rest.push_back({&r, false});
    first.insert(first.end(), rest.begin(), rest.end()); return first;
}

inline std::vector<Slot> ContentSlots(View view, const LayoutInput& in, float scroll, float* contentBottom = nullptr) {
    using namespace Layout;
    std::vector<Slot> slots; float y = viewTop - scroll, sideY = y;
    static const BrowserSettings::State defaults; const auto& st = in.state ? *in.state : defaults;
    auto labelAt = [&](std::wstring text) { Slot s; s.kind = Kind::Label; s.top = y; s.height = label; s.text = std::move(text); slots.push_back(s); y += label; };
    auto add = [&](Kind kind, int hit, float h, std::wstring text = L"", std::wstring value = L"") {
        Slot s; s.kind = kind; s.hit = hit; s.top = y; s.height = h; s.text = std::move(text); s.value = std::move(value);
        s.rule = IsRow(kind) && !slots.empty() && !slots.back().side && (IsRow(slots.back().kind) || slots.back().kind == Kind::Choice || slots.back().kind == Kind::Field || (slots.back().kind == Kind::Note && slots.back().rule)) && slots.back().top + slots.back().height >= y - 1;
        slots.push_back(s); y += h; if (hit && hit == in.openHit) y += in.openRoom; return &slots.back();
    };
    auto endGroup = [&] { y += groupGap; };
    auto described = [&](int hit) -> std::vector<std::wstring> {
        if (!in.lines) return {};
        const auto it = in.lines->find(hit); return it == in.lines->end() ? std::vector<std::wstring>{} : it->second;
    };
    auto rowFor = [&](size_t lines) { return lines ? std::max(row, TwoLine(lines)) : row; };
    auto described2 = [&](Kind kind, int hit, const wchar_t* text, std::wstring value = L"") { auto lines = described(hit); auto* s = add(kind, hit, rowFor(lines.size()), text, std::move(value)); s->lines = std::move(lines); return s; };
    // A switch: one line; with its description where the name does not say what it costs.
    auto toggle = [&](int hit, const wchar_t* text) { return add(Kind::Switch, hit, row, text); };
    auto note = [&](std::vector<std::wstring> lines, float padTop = 0, float padBottom = 0) { std::wstring t; for (const auto& l : lines) t += (t.empty() ? L"" : L" ") + l; auto* s = add(Kind::Note, None, padTop + lines.size() * descriptionLine + padBottom, t); s->lines = std::move(lines); s->tall = true; s->padTop = padTop; return s; };
    auto choice = [&](int hit) {
        auto options = ChoiceOptions(hit); auto lines = described(hit); float w = 0;
        if (in.choiceWidth) { const auto it = in.choiceWidth->find(hit); if (it != in.choiceWidth->end()) w = it->second; }
        if (w <= 0) { size_t longest = 0; for (const auto& o : options) longest = std::max(longest, o.size()); w = 2 * Kit::segmentPad + options.size() * (longest * 7.5f + 28); }
        const bool stacked = Stacked(w);
        if (stacked && !slots.empty() && IsRow(slots.back().kind)) y += choiceAfter;
        const float h = stacked ? choiceTitle + Kit::segmentHeight + (lines.empty() ? 0.f : choiceNote + lines.size() * descriptionLine) + choiceAfter : rowFor(lines.size());
        const bool after = !stacked && !slots.empty() && IsRow(slots.back().kind);
        auto* s = add(Kind::Choice, hit, h, ChoiceTitle(hit)); s->rule = after || (!stacked && slots.size() > 1 && slots[slots.size() - 2].kind == Kind::Choice);
        s->lines = std::move(lines); s->options = std::move(options); s->index = ChoiceIndex(hit, st); s->chosen = AddsUp(hit) ? SleepLook::Options(st.sleepLook) : s->index >= 0 ? 1u << s->index : 0; s->stacked = stacked; return s;
    };
    // The picture's column: beside the settings, never without room for it.
    auto side = [&](Kind kind, int hit, float h, std::wstring text = L"") { Slot s; s.kind = kind; s.hit = hit; s.side = true; s.top = sideY; s.height = h; s.text = std::move(text); sideY += h; slots.push_back(s); return &slots.back(); };
    // « Plus d'options »: what is not needed at first sight.
    auto more = [&](auto rows, const wchar_t* closed = nullptr) {
        auto* s = add(Kind::More, More, row, in.more ? TR(settings_less_options) : closed ? closed : TR(settings_more_options)); s->current = in.more; if (!in.more) return;
        const size_t from = slots.size(); rows(); for (size_t i = from; i < slots.size(); ++i) slots[i].opacity *= in.moreAlpha;
    };
    // An address field unfolding under its choice: clipped to its share of the reveal.
    auto fieldAt = [&](int hit, float reveal) {
        const float r = Motion::Clamp(reveal); if (r <= .001f) return;
        // Its hint or error may take a second line (QC Réglages 7): the row grows with it, on the fold (as it unfolds).
        const float rowH = field + fieldHint + std::max(1.f, hit == CustomSearchField ? in.customLines : in.homeLines) * descriptionLine + 8;
        Slot s; s.kind = Kind::Field; s.hit = hit; s.top = y - (1 - r) * 8; s.height = rowH; s.opacity = r; s.clipTop = y; s.clipBottom = y + r * rowH;
        slots.push_back(s); y += r * rowH;
    };
    auto pendingNote = [&](int key) { auto lines = described(key); if (lines.empty()) lines.push_back(TR(language_pending)); return lines; };
    auto noteOf = [&](int hit, std::vector<std::wstring> current) { NoteFold f; const auto it = in.noteFold.find(hit); if (it != in.noteFold.end()) f = it->second; else { f.lines = std::move(current); f.h = f.a = f.lines.empty() ? 0.f : 1.f; } return f; };
    auto withNote = [](Slot* s, const NoteFold& f) { s->noteAt = s->lines.size(); s->lines.insert(s->lines.end(), f.lines.begin(), f.lines.end()); s->noteAlpha = f.a; s->noteShift = -(1 - f.h) * DrawerNoteTravel; };
    // A switch whose note folds under its description; a value row whose note folds under its label.
    auto switchNoted = [&](int hit, const wchar_t* text, bool on) {
        auto desc = described(hit); const auto f = noteOf(hit, on ? pendingNote(PendingSwitchKey) : std::vector<std::wstring>{});
        auto* s = add(Kind::Switch, hit, TwoLine(desc.size()) + f.h * f.lines.size() * descriptionLine, text); s->lines = std::move(desc); withNote(s, f); return s;
    };
    auto valueNoted = [&](int hit, const wchar_t* text, std::wstring value, std::vector<std::wstring> current) {
        const auto f = noteOf(hit, std::move(current));
        auto* s = add(Kind::Value, hit, f.lines.empty() ? row : row + f.h * (std::max(row, TwoLine(f.lines.size())) - row), text, std::move(value)); withNote(s, f); return s;
    };
    if (view == View::Main) {
        choice(CatEngine);
        toggle(RestoreTabs, TR(settings_reopen_tabs));
        if (in.defaultBrowser >= 0) { auto* s = add(Kind::Nav, DefaultMake, row, TR(settings_default_browser), in.defaultBrowser ? L"Fae" : TR(settings_default_browser_other)); s->disabled = in.defaultBrowser == 1; }   // i18n-exempt: the browser's name
        // « Langue »: the saved language by its own name; a note while it differs from this process's language (applied at
        // the next start), or why it could not be saved (danger ink).
        if (in.language) {
            std::vector<std::wstring> lines;
            if (in.languageFailed) { lines = described(LanguageFailedKey); if (lines.empty()) lines.push_back(TR(language_save_failed)); }
            else if (in.languageSaved != I18n::Current()) lines = pendingNote(PendingValueKey);
            valueNoted(LanguageHit, TR(language_label), UiLanguage::Autonym(in.languageSaved), std::move(lines))->error = in.languageFailed;
        }
        // « Profils » is always listed, even with one profile: its value is the current profile, glyph in its ink then its name.
        if (in.profiles && !in.profiles->empty()) {
            const ProfileItem* cur = &in.profiles->front(); for (const auto& p : *in.profiles) if (p.current) cur = &p;
            auto* s = add(Kind::Nav, CatProfiles, row, TR(settings_profiles), cur->name); s->valueGlyph = cur->glyph; s->ink = cur->ink;
        }
        if (!in.version.empty()) add(Kind::Nav, AboutVersion, row, TR(settings_about), in.version);
        if (!in.faeUpdates.ready.empty()) add(Kind::Nav, FaeRestartHit, row, TRF(fae_updates_restart, in.faeUpdates.ready));
        more([&] {
            described2(Kind::Switch, Suggestions, TR(settings_suggestions));
            if (in.importData) add(Kind::Nav, ImportData, row, TR(settings_import_data));
            if (!in.faeUpdates.checked.empty()) {
                described2(Kind::Switch, FaeAutoUpdate, TR(fae_updates_auto));
                auto* s = add(Kind::Nav, FaeCheckNow, rowFor(1), TR(fae_updates_check)); s->lines = {in.faeUpdates.checked};
            }
        });
    } else if (view == View::Engine) {
        for (int i = 0; i < BrowserSettings::EngineCount; ++i) { auto* s = add(Kind::Engine, EngineHit(i), row); s->index = i; }
        y += 8; fieldAt(CustomSearchField, in.customReveal);
    } else if (view == View::Display) {
        auto tiles = [&](int hit, bool beside) { const float h = choiceTitle + tile + tileName; auto* s = beside ? side(Kind::Tiles, hit, h, ChoiceTitle(hit)) : add(Kind::Tiles, hit, h + choiceAfter, ChoiceTitle(hit)); s->options = ChoiceOptions(hit); s->index = ChoiceIndex(hit, st); };
        if (split) side(Kind::Preview, None, previewHeight + 14);
        tiles(DirectionHit, false); tiles(ColorThemeHit, split);
        choice(Zoom); choice(HomePageHit);
        if (in.homeExtras) add(Kind::Nav, HomeExtrasHit, row, TR(home_settings_title));
        fieldAt(HomepageField, in.homeReveal);
        toggle(FocusModeHit, TR(settings_focus_mode));
        toggle(ReduceMotion, TR(settings_reduce_motion));
        more([&] {
            choice(AddressWidthHit);
            choice(PinSizeHit);
            toggle(SideToolbarHit, TR(settings_side_toolbar));
            if (in.appearance) {   // the Chrome theme and the personalisation file (fae-theme.json)
                add(Kind::Value, ThemeHit, row, TR(settings_theme), in.themeName.empty() ? std::wstring(TR(theme_night)) : in.themeName);
                if (!in.themeName.empty()) add(Kind::Nav, ThemeResetHit, row, TR(settings_theme_reset));
                described2(Kind::Nav, ThemeFileHit, TR(settings_theme_file));
            }
            switchNoted(GrayscaleText, TR(settings_grayscale_text), in.grayscalePending);
        });
    } else if (view == View::Tabs) {
        if (split) { side(Kind::Preview, None, previewHeight + 14); side(Kind::Timeline, None, timeline, st.sleepMinutes > 0 ? TRF(settings_asleep_after, BrowserSettings::SleepShort(st.sleepMinutes)) : std::wstring(TR(settings_asleep_never))); }
        choice(Sleep); choice(TabPositionHit);
        toggle(ConfirmClose, TR(settings_confirm_close_tabs));
        toggle(CloseWithLastTab, TR(settings_close_with_last_tab));
        toggle(MuteBackground, TR(settings_mute_background));
        more([&] { choice(SleepLookHit); auto* s = choice(AutoplayHit); (void)s; const auto f = noteOf(AutoplayHit, in.autoplayPending ? pendingNote(PendingValueKey) : std::vector<std::wstring>{}); if (f.h > .001f && !f.lines.empty()) { auto* n = note(f.lines); n->opacity = f.a; n->height *= f.h; y -= n->lines.size() * descriptionLine * (1 - f.h); } });
    } else if (view == View::Bookmarks) {
        choice(BookmarksBarHit); toggle(BookmarksRowHit, TR(settings_bookmarks_row)); choice(BookmarkFoldersHit);
        if (in.importData) { add(Kind::Nav, ImportData, row, TR(settings_import_data)); add(Kind::Nav, ImportHtmlHit, row, TR(settings_import_html)); }
        add(Kind::Nav, ExportBookmarksHit, row, TR(settings_export_bookmarks));
    } else if (view == View::Privacy) {
        choice(Tracking);
        toggle(AdBlock, TR(settings_ad_blocker));
        toggle(HttpsOnly, TR(settings_https_only));
        described2(Kind::Switch, ClearOnExit, TR(settings_clear_on_exit));
        if (in.sitesLoaded && in.sites && in.sites->empty()) {
            // Nothing to manage yet: an inert row says why instead of opening an empty view.
            auto* s = add(Kind::Nav, None, rowFor(in.noSitesLines.size()), TR(settings_sites_use)); s->lines = in.noSitesLines;
        } else add(Kind::Nav, Permissions, row, TR(settings_sites_use), in.sitesLoaded && in.sites ? TRP(settings_sites_count, in.sites->size()) : std::wstring());
        add(Kind::Danger, ClearData, row, TR(settings_clear_data));
        more([&] {
            choice(AdBlockerHit);
            if (in.adSites) add(Kind::Nav, AdSitesHit, row, TR(settings_ad_sites), std::to_wstring(in.adSites->size()));
            switchNoted(ThirdPartyCookies, TR(settings_third_party_cookies), in.cookiesPending);
            // « Zoom par site » (reachable even when no site asked for anything).
            if (in.zooms) add(Kind::Nav, ZoomsHit, row, TR(settings_site_zoom), std::to_wstring(in.zooms->size()));
        });
    } else if (view == View::Passwords) {
        described2(Kind::Switch, Passwords, TR(settings_passwords_offer));
        // E8: the vault's manager, a separate entry from the switch (shown only while the vault is active).
        if (in.vaultManager) add(Kind::Nav, ManagePasswords, row, TR(settings_manage_passwords), in.vaultCount == SIZE_MAX ? std::wstring(TR(settings_vault_unreadable)) : std::to_wstring(in.vaultCount));
        if (in.importPasswords) add(Kind::Nav, ImportPasswords, row, TR(settings_import_passwords));
        described2(Kind::Switch, Autofill, TR(settings_autofill));
        // QC Réglages 3: always there, even with the switch off (to empty the list).
        if (in.emailsShown) add(Kind::Nav, EmailsHit, row, TR(settings_emails), in.emailsTrouble ? std::wstring(TR(settings_emails_unreadable)) : std::to_wstring(in.emails ? in.emails->size() : 0));
    } else if (view == View::Performance) {   // the preset, its thresholds (« Auto » follows it)
        const auto plan = BrowserSettings::PlanOf(st);
        choice(PresetHit);
        described2(Kind::Switch, MemorySaver, TR(settings_memory_saver));
        described2(Kind::Switch, UnloadCollapsed, TR(settings_unload_collapsed));
        described2(Kind::Switch, YouTubeCap, TR(settings_youtube_cap));
        if (in.memory) add(Kind::Nav, TasksHit, row, TR(tools_tasks), in.memoryMb > 0 ? TRF(settings_memory_now, std::to_wstring(in.memoryMb)) : std::wstring());
        more([&] {
            add(Kind::Value, KeepTabsHit, row, TR(perf_keep_tabs), st.keepTabs < 0 ? TRF(perf_auto, BrowserSettings::KeepTabsLabel(plan.live)) : BrowserSettings::KeepTabsLabel(plan.live));
            add(Kind::Value, MemoryBudgetHit, row, TR(perf_budget), st.memoryBudget < 0 ? TRF(perf_auto, BrowserSettings::MemoryBudgetLabel(plan.softMb)) : BrowserSettings::MemoryBudgetLabel(plan.softMb));
        });
    } else if (view == View::Downloads) {
        add(Kind::Folder, Folder, folderRow);
        described2(Kind::Switch, AskWhere, TR(settings_ask_where));
    } else if (view == View::Hermes) {
        described2(Kind::Switch, HermesBridgeHit, TR(settings_hermes_bridge));
        if (in.hermes && !in.hermes->state.empty()) {
            add(Kind::Nav, None, row, TR(hermes_connection), in.hermes->state);
            if (in.state && in.state->hermesBridge) {
                endGroup(); labelAt(TR(hermes_recent)); if (in.hermes->tasks.empty()) add(Kind::Nav, None, row, TR(hermes_no_task));
                for (const auto& t : in.hermes->tasks) add(Kind::Nav, None, row, t.name, t.state);
            }
        }
    } else if (view == View::Extensions) {
        const size_t n = in.extensionItems ? in.extensionItems->size() : 0, scripts = in.scripts ? in.scripts->size() : 0;
        if (n) labelAt(TRP(settings_extensions_count, n)); else { auto* s = add(Kind::Nav, None, row, TR(settings_extensions_none)); s->disabled = true; }
        for (size_t i = 0; i < n && i < 64; ++i) {
            const auto& e = (*in.extensionItems)[i];
            auto* s = add(Kind::Value, ExtensionRowBase + static_cast<int>(i), row, e.name, e.enabled ? TR(extension_on) : TR(extension_off)); s->index = static_cast<int>(i);
            if (e.update != ExtensionUpdateState::None) { s->lines = {e.update == ExtensionUpdateState::Ready ? TR(extension_update_ready) : TR(extension_update_rights)}; const float h = rowFor(1); y += h - s->height; s->height = h; }
        }
        if (scripts) {
            endGroup(); labelAt(TR(settings_scripts));
            for (size_t i = 0; i < scripts && i < 64; ++i) { const auto& e = (*in.scripts)[i]; auto* s = add(Kind::Value, ScriptRowBase + static_cast<int>(i), row, e.name, e.enabled ? TR(script_on) : TR(script_off)); s->index = static_cast<int>(i); }
        }
        if (scripts) endGroup();
        described2(Kind::Nav, ExtStoreHit, TR(settings_extensions_store));
        more([&] {
            if (!in.extensionsChecked.empty()) {
                described2(Kind::Switch, ExtAutoUpdate, TR(extension_updates_auto));
                auto* s = add(Kind::Nav, ExtCheckNow, rowFor(1), TR(extension_updates_check)); s->lines = {in.extensionsChecked};
            }
            described2(Kind::Nav, ExtUnpackedHit, TR(settings_extensions_unpacked)); described2(Kind::Nav, ExtCrxHit, TR(settings_extensions_crx));
        });
    } else if (view == View::Shortcuts) {
        if (split) side(Kind::Keyboard, None, 6 * keyHeight + 5 * keyGap);
        const auto rows = ShortcutRows(); int i = 0;
        auto keys = [&](bool first) { i = 0; for (const auto& r : rows) { if (r.first == first) { auto* s = add(Kind::Keys, ShortcutBase + i, row, r.shortcut->label, ShortcutsPanel::KeysText(*r.shortcut)); s->index = i; } ++i; } };
        keys(true); more([&] { keys(false); }, TR(shortcuts_all));
    } else if (view == View::Emails) {
        // QC Réglages 3: the switch-off note (12 above the count), « N adresses », rows (envelope 16, the address, ✕ 24 on
        // hover / focus); empty: « Aucune adresse retenue » and how it fills. A removed row fades out (Reveal exit 140 ms),
        // then the rows under it rise on DrawerMotion::fold.
        const size_t n = in.emails ? in.emails->size() : 0, leaving = in.emailsLeaving.size();
        if (in.autofillOff) { note(in.emailsOffLines); y += 12; }
        if (in.emailsTrouble) {   // Designer 17/12: in place of the list, the empty state's styles; damaged: « Repartir d'une liste vide »
            auto* t = add(Kind::EmailRow, None, 20 + (std::max<size_t>(1, in.emailsTroubleTitle.size()) - 1) * 22.f, in.emailsTrouble == 1 ? TR(settings_emails_damaged_title) : TR(settings_emails_newer_title));
            t->tall = true; t->index = -1; t->rule = false; t->lines = in.emailsTroubleTitle; y += 4;
            note(in.emailsTroubleNote)->index = EmailsTroubleTip; y += 12;
            if (in.emailsTrouble == 1) { add(Kind::Button, EmailsStartEmpty, cardButton, TR(settings_emails_start_empty)); y += 12; }
        } else if (n || leaving) {
            labelAt(TRP(settings_emails_count, n ? n : leaving)); if (!n) slots.back().opacity = in.emailsLeaveA;
            size_t kept = 0, gone = 0;
            for (size_t k = 0; k < n + leaving; ++k) {
                if (gone < leaving && in.emailsLeaving[gone].first == static_cast<int>(k)) {
                    const float h = emailRow * in.emailsLeaveH;
                    Slot s; s.kind = Kind::EmailRow; s.top = y; s.height = emailRow; s.text = in.emailsLeaving[gone].second; s.opacity = in.emailsLeaveA;
                    s.clipTop = y; s.clipBottom = y + h; slots.push_back(s); y += h; ++gone; continue;
                }
                if (kept >= n) break;
                auto* s = add(Kind::EmailRow, EmailBase + static_cast<int>(kept), emailRow, (*in.emails)[kept]); s->index = static_cast<int>(kept); ++kept;
            }
        } else {
            auto* t = add(Kind::EmailRow, None, 20, TR(settings_emails_empty)); t->tall = true; t->index = -1; y += 4;
            note(in.emailsEmptyLines);
        }
        y += 14; note(described(EmailsNoteKey)); y += 6;
        if (in.emailsRemovable) add(Kind::Danger, EmailsResetAll, row, TR(settings_remove_all));
    } else if (view == View::AdSites) {   // the sites the ad blocker leaves alone, their ✕, the page on screen
        const size_t n = in.adSites ? in.adSites->size() : 0;
        if (!n) { auto* s = add(Kind::Note, None, 2 * descriptionLine, TR(settings_ad_sites_empty)); s->tall = true; }
        else {
            labelAt(TRP(settings_sites_count, n));
            for (size_t i = 0; i < n; ++i) { auto* s = add(Kind::ZoomRow, AdSiteBase + static_cast<int>(i), emailRow, (*in.adSites)[i]); s->index = static_cast<int>(i); }
        }
        if (in.adSiteAdd) { y += 14; add(Kind::Button, AdSiteAdd, cardButton, TR(settings_ad_sites_add)); }
    } else if (view == View::Zooms) {   // one row per site with its own zoom, its ✕ forgets it
        const size_t n = in.zooms ? in.zooms->size() : 0;
        if (!n) { auto* s = add(Kind::Note, None, 2 * descriptionLine, TR(settings_site_zoom_empty)); s->tall = true; }
        else {
            labelAt(TRP(settings_sites_count, n));
            for (size_t i = 0; i < n; ++i) { auto* s = add(Kind::ZoomRow, ZoomBase + static_cast<int>(i), emailRow, (*in.zooms)[i].first, TRF(zoom_pill, std::to_wstring((*in.zooms)[i].second))); s->index = static_cast<int>(i); }
        }
    } else if (view == View::Sites) {
        const size_t n = in.sites ? in.sites->size() : 0;
        namespace RV = Downloads::Reveal;
        // QC Réglages 1: the removed rows leave where they were (fade, 24 DIP up, 140 ms; reduced motion: a 100 ms fade), then
        // the sentence fades in (100 ms) in their place; an undo brings the rows back (240 ms, 35 ms apart, rising 24 DIP).
        if (in.ghost && in.ghostAlpha > .002f) {
            const float y0 = y; y -= (1 - in.ghostAlpha) * (in.reduced ? 0.f : RV::maskTravel);
            labelAt(TRP(settings_sites_count, in.ghost->size())); slots.back().opacity = in.ghostAlpha;
            for (const auto& site : *in.ghost) { auto* s = add(Kind::SiteRow, None, siteRow, Host(site.origin), BrowserSettings::SiteSummary(site)); s->opacity = in.ghostAlpha; }
            y = y0;
        }
        if (!in.removedLines.empty()) {
            auto* s = note(in.removedLines); s->alpha = .7f; s->opacity = in.removedAlpha;
            if (n) y += 20;   // the list that stays, 20 under it
        }
        auto entering = [&](size_t i) { if (in.sitesEnterMs < 0) return 1.f; if (in.reduced) return Motion::Clamp(in.sitesEnterMs / static_cast<float>(RV::fade.count()));
            return Downloads::Curves::emphasized.At(Motion::Clamp((in.sitesEnterMs - i * static_cast<float>(RV::stagger.count())) / static_cast<float>(RV::enter.count()))); };
        if (!in.sitesLoaded) { if (!in.sitesQuiet && in.removedLines.empty()) add(Kind::Note, None, row, TR(settings_loading))->tall = true; }
        else if (!n) { if (in.removedLines.empty()) add(Kind::Note, None, 2 * descriptionLine, TR(settings_no_sites))->tall = true; }
        else {
            labelAt(TRP(settings_sites_count, n)); slots.back().opacity = entering(0);
            for (size_t i = 0; i < n; ++i) {
                auto* s = add(Kind::SiteRow, SiteBase + static_cast<int>(i), siteRow, Host((*in.sites)[i].origin), BrowserSettings::SiteSummary((*in.sites)[i]));
                s->index = static_cast<int>(i);
                const float v = entering(i); s->opacity = v; s->top += (1 - v) * (in.reduced ? 0.f : RV::maskTravel);
            }
            y += 14; note(described(SitesNoteKey)); y += 6;
            add(Kind::Danger, ResetAll, row, TR(settings_remove_all));
        }
    } else if (view == View::Profiles) {
        const size_t n = in.profiles ? in.profiles->size() : 0;
        for (size_t i = 0; i < n; ++i) {
            const auto& p = (*in.profiles)[i];
            auto* s = add(Kind::ProfileRow, ProfileRowBase + static_cast<int>(i), row, p.name); s->index = static_cast<int>(i); s->path = p.glyph; s->ink = p.ink; s->current = p.current;
        }
    } else if (view == View::Containers && in.containers) {
        for (size_t i = 0; i < in.containers->size(); ++i) {
            const auto& c = (*in.containers)[i];
            auto* s = add(Kind::ProfileRow, ContainerRowBase + static_cast<int>(i), row, c.name); s->index = static_cast<int>(i); s->path = ContainerDot;
            s->ink = D2D1::ColorF(c.rgb);
        }
        add(Kind::Nav, ContainerAdd, row, TR(container_new));
    } else if (view == View::Container && in.containers && in.container >= 0 && in.container < static_cast<int>(in.containers->size())) {
        const auto& c = (*in.containers)[in.container];
        if (c.builtin) { note({ TR(container_private_note), TR(container_private_note2), TR(container_private_note3) }); } else {
        add(Kind::Value, ContainerNameHit, row, TR(container_name_field), c.name);
        add(Kind::Value, ContainerColourHit, row, TR(tab_group_colour), c.colourName);
        add(Kind::Nav, ContainerClear, row, TR(settings_clear_data));
        add(Kind::Danger, ContainerDelete, row, TR(container_delete));
        }
    } else if (view == View::Profile) {
        add(Kind::Editor, ProfileEditorHit, in.editorHeight); y += 14;
        const bool last = !in.profiles || in.profiles->size() < 2;   // the last profile is never deleted: its data can be
        if (last) add(Kind::Nav, ProfileClearData, row, TR(settings_clear_data));
        else add(Kind::Danger, ProfileDelete, row, TR(settings_delete_profile))->disabled = in.readOnlyProfiles;
        note(described(last ? LastProfileNoteKey : ProfileNoteKey));   // what it deletes, under what deletes it
    } else if (view == View::Site && in.sites && in.site >= 0 && in.site < static_cast<int>(in.sites->size())) {
        const auto& site = (*in.sites)[in.site];
        for (size_t i = 0; i < site.permissions.size(); ++i) {
            const auto& p = site.permissions[i];
            auto* s = add(Kind::Value, PermissionBase + static_cast<int>(i), row, BrowserSettings::PermissionName(p.kind), BrowserSettings::PermissionValue(p.kind, p.state));
            s->index = static_cast<int>(i);
        }
        y += groupGap; add(Kind::Danger, ResetSite, row, TR(settings_remove_permissions));
    }
    if (contentBottom) *contentBottom = std::max(y, sideY) + scroll;
    return slots;
}
inline std::wstring FolderText(const std::wstring& path) {
    std::wstring p = path; while (p.size() > 3 && (p.back() == L'\\' || p.back() == L'/')) p.pop_back();
    const auto slash = p.find_last_of(L"\\/");
    if (p.empty()) return TR(settings_downloads_folder_default);
    if (slash == std::wstring::npos || slash + 1 >= p.size()) return p;
    if (slash <= 2) return p; // "C:\Users" stays readable
    return L"…\\" + p.substr(slash + 1);   // i18n-exempt: path elision mark
}
// Quality review 16/12, « Onglets » 8: « Mode Focus »'s note names where the pointer brings the bars back: the window's
// top (tabs at the top) or its left edge (the side panel and the compact one: the column comes back from there).
inline const wchar_t* FocusModeNote(BrowserSettings::TabsPosition p) { return BrowserSettings::SidePanel(p) ? TR(settings_focus_mode_note_side) : TR(settings_focus_mode_note); }
// Second lines of the two-line switches.
inline const std::pair<int, I18n::Text> Descriptions[] = {
    {Suggestions, {I18n::Id::settings_suggestions_note}},
    {RestoreTabs, {I18n::Id::settings_restore_tabs_note}},
    {ConfirmClose, {I18n::Id::settings_confirm_close_note}},
    {CloseWithLastTab, {I18n::Id::settings_close_with_last_tab_note}},
    {MemorySaver, {I18n::Id::settings_memory_saver_note}},
    {UnloadCollapsed, {I18n::Id::settings_unload_collapsed_note}},
    {AdBlock, {I18n::Id::settings_ad_blocker_note}},
    {YouTubeCap, {I18n::Id::settings_youtube_cap_note}},
    {HttpsOnly, {I18n::Id::settings_https_only_note}},
    {ThirdPartyCookies, {I18n::Id::settings_third_party_cookies_note}},
    {Passwords, {I18n::Id::settings_passwords_note}},
    {Autofill, {I18n::Id::settings_autofill_note}},
    {ClearOnExit, {I18n::Id::settings_clear_on_exit_note}},
    {AskWhere, {I18n::Id::settings_ask_where_note}},
    {ReduceMotion, {I18n::Id::settings_reduce_motion_note}},
    {FocusModeHit, {I18n::Id::settings_focus_mode_note}},
    {MuteBackground, {I18n::Id::settings_mute_background_note}},
    {GrayscaleText, {I18n::Id::settings_grayscale_text_note}},
    {HermesBridgeHit, {I18n::Id::settings_hermes_bridge_note}},
    {ExtStoreHit, {I18n::Id::settings_extensions_store_note}},
    {ExtUnpackedHit, {I18n::Id::settings_extensions_unpacked_note}},
    {ExtCrxHit, {I18n::Id::settings_extensions_crx_note}},
    {ThemeFileHit, {I18n::Id::settings_theme_file_note}},
    {ExtAutoUpdate, {I18n::Id::extension_updates_auto_note}},
    {FaeAutoUpdate, {I18n::Id::fae_updates_auto_note}},
};
// Settings search: every row a query can reach, with its section and the words it answers to.
// Titles, paths and keywords are catalog ids (I18n::Text converts at use): the index is never frozen in one language.
struct Searchable { int hit; I18n::Text title, path; View view; I18n::Text keywords; };
using I = I18n::Id;
inline const Searchable SearchIndex[] = {
    {CatEngine, {I::settings_engine}, {I::settings_general}, View::Main, {I::search_kw_engine}},
    {RestoreTabs, {I::settings_reopen_tabs}, {I::settings_general}, View::Main, {I::search_kw_restore_tabs}},
    {DefaultMake, {I::settings_default_browser}, {I::settings_general}, View::Main, {I::search_kw_default_browser}},
    {LanguageHit, {I::language_label}, {I::settings_general}, View::Main, {I::language_keywords}},
    {CatProfiles, {I::settings_profiles}, {I::settings_general}, View::Main, {I::search_kw_profiles}},
    {AboutVersion, {I::settings_about}, {I::settings_general}, View::Main, {I::search_kw_about}},
    {FaeCheckNow, {I::fae_updates_check}, {I::settings_general}, View::Main, {I::search_kw_fae_updates}},
    {FaeAutoUpdate, {I::fae_updates_auto}, {I::settings_general}, View::Main, {I::search_kw_fae_updates}},
    {Suggestions, {I::settings_suggestions}, {I::settings_general}, View::Main, {I::search_kw_suggestions}},
    {ImportData, {I::settings_import_data}, {I::settings_general}, View::Main, {I::search_kw_import_data}},
    {ColorThemeHit, {I::settings_color}, {I::settings_display}, View::Display, {I::search_kw_colors}},
    {BookmarksBarHit, {I::settings_bookmarks_bar}, {I::bookmarks_title}, View::Bookmarks, {I::search_kw_bookmarks_bar}},
    {BookmarksRowHit, {I::settings_bookmarks_row}, {I::bookmarks_title}, View::Bookmarks, {I::search_kw_bookmarks_bar}},
    {BookmarkFoldersHit, {I::settings_bookmark_folders}, {I::bookmarks_title}, View::Bookmarks, {I::search_kw_bookmarks_bar}},
    {ImportHtmlHit, {I::settings_import_html}, {I::bookmarks_title}, View::Bookmarks, {I::search_kw_import_data}},
    {ExportBookmarksHit, {I::settings_export_bookmarks}, {I::bookmarks_title}, View::Bookmarks, {I::search_kw_bookmarks_bar}},
    {SideToolbarHit, {I::settings_side_toolbar}, {I::settings_display}, View::Display, {I::search_kw_direction}},
    {Zoom, {I::settings_page_size}, {I::settings_display}, View::Display, {I::search_kw_zoom}},
    {DirectionHit, {I::settings_direction}, {I::settings_display}, View::Display, {I::search_kw_direction}},
    {AddressWidthHit, {I::settings_address_width}, {I::settings_display}, View::Display, {I::search_kw_address_width}},
    {PinSizeHit, {I::settings_pin_size}, {I::settings_display}, View::Display, {I::search_kw_direction}},
    {HomePageHit, {I::settings_homepage}, {I::settings_display}, View::Display, {I::search_kw_homepage}},
    {HomeExtrasHit, {I::home_settings_title}, {I::settings_display}, View::Display, {I::search_kw_homepage}},
    {FocusModeHit, {I::settings_focus_mode}, {I::settings_display}, View::Display, {I::search_kw_focus_mode}},
    {ReduceMotion, {I::settings_reduce_motion}, {I::settings_display}, View::Display, {I::search_kw_reduce_motion}},
    {ThemeHit, {I::settings_theme}, {I::settings_display}, View::Display, {I::search_kw_theme}},
    {ThemeFileHit, {I::settings_theme_file}, {I::settings_display}, View::Display, {I::search_kw_theme_file}},
    {GrayscaleText, {I::settings_grayscale_text}, {I::settings_display}, View::Display, {I::search_kw_grayscale_text}},
    {Sleep, {I::settings_sleep_after}, {I::settings_tabs}, View::Tabs, {I::search_kw_sleep}},
    {SleepLookHit, {I::settings_sleep_look}, {I::settings_tabs}, View::Tabs, {I::search_kw_sleep}},
    {TabPositionHit, {I::settings_new_tabs_open}, {I::settings_tabs}, View::Tabs, {I::search_kw_new_tabs}},
    {ConfirmClose, {I::settings_confirm_close_tabs}, {I::settings_tabs}, View::Tabs, {I::search_kw_confirm_close}},
    {CloseWithLastTab, {I::settings_close_with_last_tab}, {I::settings_tabs}, View::Tabs, {I::search_kw_close_with_last_tab}},
    {MuteBackground, {I::settings_mute_background}, {I::settings_tabs}, View::Tabs, {I::search_kw_mute_background}},
    {AutoplayHit, {I::settings_autoplay_videos}, {I::settings_tabs}, View::Tabs, {I::search_kw_autoplay}},
    {Tracking, {I::settings_tracking}, {I::settings_privacy}, View::Privacy, {I::search_kw_tracking}},
    {AdBlock, {I::settings_ad_blocker}, {I::settings_privacy}, View::Privacy, {I::search_kw_ad_blocker}},
    {HttpsOnly, {I::settings_https_only}, {I::settings_privacy}, View::Privacy, {I::search_kw_https_only}},
    {ClearOnExit, {I::settings_clear_on_exit}, {I::settings_privacy}, View::Privacy, {I::search_kw_clear_on_exit}},
    {Permissions, {I::settings_sites_use}, {I::settings_privacy}, View::Privacy, {I::search_kw_site_permissions}},
    {ClearData, {I::settings_clear_data}, {I::settings_privacy}, View::Privacy, {I::search_kw_clear_data}},
    {AdBlockerHit, {I::settings_ad_blocker_choice}, {I::settings_privacy}, View::Privacy, {I::search_kw_ad_blocker}},
    {AdSitesHit, {I::settings_ad_sites}, {I::settings_privacy}, View::Privacy, {I::search_kw_ad_sites}},
    {ThirdPartyCookies, {I::settings_third_party_cookies}, {I::settings_privacy}, View::Privacy, {I::search_kw_third_party_cookies}},
    {ZoomsHit, {I::settings_site_zoom}, {I::settings_privacy}, View::Privacy, {I::search_kw_zoom}},
    {Passwords, {I::settings_passwords_offer}, {I::settings_passwords}, View::Passwords, {I::search_kw_passwords}},
    {ManagePasswords, {I::settings_manage_passwords}, {I::settings_passwords}, View::Passwords, {I::search_kw_manage_passwords}},
    {ImportPasswords, {I::settings_import_passwords}, {I::settings_passwords}, View::Passwords, {I::search_kw_import_passwords}},
    {Autofill, {I::settings_autofill}, {I::settings_passwords}, View::Passwords, {I::search_kw_autofill}},
    {EmailsHit, {I::settings_emails}, {I::settings_passwords}, View::Passwords, {I::search_kw_emails}},
    {Folder, {I::settings_save_in}, {I::settings_downloads}, View::Downloads, {I::search_kw_folder}},
    {AskWhere, {I::settings_ask_where}, {I::settings_downloads}, View::Downloads, {I::search_kw_folder}},
    {ExtStoreHit, {I::settings_extensions_store}, {I::settings_extensions}, View::Extensions, {I::search_kw_extensions}},
    {ExtAutoUpdate, {I::extension_updates_auto}, {I::settings_extensions}, View::Extensions, {I::search_kw_extension_updates}},
    {ExtCheckNow, {I::extension_updates_check}, {I::settings_extensions}, View::Extensions, {I::search_kw_extension_updates}},
    {PresetHit, {I::settings_perf_choice}, {I::settings_performance}, View::Performance, {I::search_kw_performance}},
    {MemorySaver, {I::settings_memory_saver}, {I::settings_performance}, View::Performance, {I::search_kw_memory_saver}},
    {UnloadCollapsed, {I::settings_unload_collapsed}, {I::settings_performance}, View::Performance, {I::search_kw_performance}},
    {YouTubeCap, {I::settings_youtube_cap}, {I::settings_performance}, View::Performance, {I::search_kw_youtube_cap}},
    {TasksHit, {I::tools_tasks}, {I::settings_performance}, View::Performance, {I::search_kw_performance}},
    {KeepTabsHit, {I::perf_keep_tabs}, {I::settings_performance}, View::Performance, {I::search_kw_memory_saver}},
    {MemoryBudgetHit, {I::perf_budget}, {I::settings_performance}, View::Performance, {I::search_kw_memory_saver}},
    {HermesBridgeHit, {I::settings_hermes_bridge}, {I::settings_hermes}, View::Hermes, {I::search_kw_hermes}},
    // The sections themselves, by their name.
    {SectionBase + static_cast<int>(View::Main), {I::settings_general}, {I::settings_title}, View::Main, {I::settings_general}},
    {SectionBase + static_cast<int>(View::Display), {I::settings_display}, {I::settings_title}, View::Display, {I::settings_display}},
    {SectionBase + static_cast<int>(View::Tabs), {I::settings_tabs}, {I::settings_title}, View::Tabs, {I::settings_tabs}},
    {SectionBase + static_cast<int>(View::Bookmarks), {I::bookmarks_title}, {I::settings_title}, View::Bookmarks, {I::bookmarks_title}},
    {SectionBase + static_cast<int>(View::Privacy), {I::settings_privacy}, {I::settings_title}, View::Privacy, {I::settings_privacy}},
    {SectionBase + static_cast<int>(View::Containers), {I::settings_containers}, {I::settings_title}, View::Containers, {I::settings_containers}},
    {SectionBase + static_cast<int>(View::Passwords), {I::settings_passwords}, {I::settings_title}, View::Passwords, {I::settings_passwords}},
    {SectionBase + static_cast<int>(View::Downloads), {I::settings_downloads}, {I::settings_title}, View::Downloads, {I::settings_downloads}},
    {SectionBase + static_cast<int>(View::Extensions), {I::settings_extensions}, {I::settings_title}, View::Extensions, {I::search_kw_scripts}},
    {SectionBase + static_cast<int>(View::Performance), {I::settings_performance}, {I::settings_title}, View::Performance, {I::settings_performance}},
    {SectionBase + static_cast<int>(View::Hermes), {I::settings_hermes}, {I::settings_title}, View::Hermes, {I::settings_hermes}},
    {SectionBase + static_cast<int>(View::Shortcuts), {I::settings_shortcuts}, {I::settings_title}, View::Shortcuts, {I::search_kw_shortcuts}},
};
// Case- and accent-insensitive form for matching ("Économiseur" ~ "economiseur").
inline std::wstring Folded(const std::wstring& text) {
    std::wstring out; out.reserve(text.size());
    for (wchar_t c : text) {
        c = static_cast<wchar_t>(towlower(c));
        switch (c) {
        case L'à': case L'â': case L'ä': c = L'a'; break; case L'é': case L'è': case L'ê': case L'ë': c = L'e'; break;
        case L'î': case L'ï': c = L'i'; break; case L'ô': case L'ö': c = L'o'; break; case L'ù': case L'û': case L'ü': c = L'u'; break;
        case L'ç': c = L'c'; break; case L'’': c = L'\''; break; case L'\u2010': case L'\u2011': c = L'-'; break; default: break;   // « e‑mail » typed with a normal or a no-break hyphen
        }
        out += c;
    }
    return out;
}
// Results: title matches first (with the matched span), then keyword matches.
struct SearchResult { const Searchable* entry; size_t at = std::wstring::npos, length = 0; };
// The rows this window does not have are never found (a private window, no vault, no e-mail kept…).
struct Reach { bool importData = true, extensions = true, profiles = true, vault = false, emails = false, defaultBrowser = true, importPasswords = true, memory = true, updates = true, faeUpdates = true, zooms = true, adSites = true, containers = true; };
inline bool Reachable(const Searchable& e, const Reach& r) {
    if (!r.extensions && (e.view == View::Extensions || e.view == View::Hermes || e.hit == ThemeHit || e.hit == ThemeFileHit)) return false;
    if (!r.containers && e.view == View::Containers) return false;
    switch (e.hit) {
    case ImportData: case ImportHtmlHit: return r.importData; case CatProfiles: return r.profiles; case ManagePasswords: return r.vault; case EmailsHit: return r.emails;
    case ImportPasswords: return r.vault && r.importPasswords; case DefaultMake: return r.defaultBrowser; case TasksHit: return r.memory;
    case FaeAutoUpdate: case FaeCheckNow: return r.faeUpdates; case ExtAutoUpdate: case ExtCheckNow: return r.updates; case ZoomsHit: return r.zooms; case AdSitesHit: return r.adSites; default: return true;
    }
}
inline std::vector<SearchResult> SearchSettings(const std::wstring& query, const Reach& reach = {}) {
    std::vector<SearchResult> titled, keyed; const std::wstring q = Folded(BrowserSettings::TrimText(query));
    if (q.empty()) return {};
    for (const auto& e : SearchIndex) {
        if (!Reachable(e, reach)) continue;
        const size_t at = Folded(I18n::T(e.title.id)).find(q);
        if (at != std::wstring::npos) titled.push_back({&e, at, q.size()});
        else if (Folded(I18n::T(e.keywords.id)).find(q) != std::wstring::npos) keyed.push_back({&e});
    }
    titled.insert(titled.end(), keyed.begin(), keyed.end());
    if (titled.size() > static_cast<size_t>(Layout::maxResults)) titled.resize(static_cast<size_t>(Layout::maxResults));
    return titled;
}
// Address fields: placeholder, hint, error.
struct FieldText { const wchar_t* placeholder; const wchar_t* hint; const wchar_t* error; };
// The custom search address refused (QC Réglages 7): « %s » missing, or the address itself not usable (spaces, another
// scheme, no site name) — two different fixes, two messages.
inline const wchar_t* CustomSearchError(const std::wstring& typed) { return typed.find(L"%s") == std::wstring::npos ? TR(settings_custom_search_error) : TR(settings_custom_search_invalid); }
inline FieldText FieldTexts(int hit) {
    if (hit == SearchField) return {TR(settings_search_short), L"", L""};
    if (hit == CustomSearchField) return {TR(settings_custom_search_placeholder), TR(settings_custom_search_hint), TR(settings_custom_search_error)};
    return {TR(settings_homepage_placeholder), TR(settings_homepage_hint), TR(settings_homepage_error)};
}
inline const wchar_t* NoSitesDescription() { return TR(settings_no_sites_description); }
inline const wchar_t* SitesNote() { return TR(settings_sites_note); }

class Drawer {
public:
    struct Hooks {
        std::function<void(Motion::Time)> schedule;                 // display-paced frames
        std::function<RECT()> page;                                 // where the page stands (client pixels of the window); absent: all of it
        std::function<void()> leave;                                // Échap on a section: the host closes the tab
        std::function<void(BrowserSettings::Change)> changed;       // the state changed: apply + save
        std::function<void()> pickFolder;                           // modal folder picker (may change the state)
        std::function<void(bool keyboard)> managePasswords;          // E8: the vault manager (B05)
        std::function<std::pair<bool, std::size_t>()> vaultInfo;     // E8: {vault active here, account count}
        std::function<std::wstring()> clearOnExitNote;               // « Effacer en quittant »: what it really deletes (depends on the vault)
        std::function<void(bool keyboard)> clearData;               // modal confirmation + clear; `keyboard`: how the row was activated (focus ring)
        std::function<void()> homeExtras;                           // the home page's own settings (wallpaper, widgets); absent: no row
        std::function<void(bool keyboard)> importData;              // « Importer depuis un navigateur… » (src/browser-import.h); absent: no row
        std::function<void(bool keyboard)> importHtml;              // Favoris: the same dialog, the HTML file preselected
        std::function<void(bool keyboard)> exportBookmarks;         // Favoris: Netscape HTML file
        std::function<void(bool keyboard)> importPasswords;         // « Importer des mots de passe (.csv)… » (src/password-csv.h); absent: no row
        std::function<std::wstring()> version;                       // « 0.3.x · À jour »; empty or absent: no « À propos » row
        std::function<void(bool keyboard)> about;                   // « À propos de Fae »
        std::function<std::wstring()> downloadFolder;               // effective folder (default resolved)
        std::function<bool()> reducedMotion;                        // system || setting
        std::function<void(std::function<void(std::vector<BrowserSettings::Site>)>)> loadSites; // async, UI thread
        std::function<void(const std::wstring&, BrowserSettings::Permission, BrowserSettings::PermissionState)> setPermission;
        std::function<void(const std::wstring&)> resetSites;                                       // empty origin: all
        // QC Réglages 1: remove at once and offer « Annuler » 10 s (the host keeps a copy in memory, shows the toast and calls
        // PermissionsUndoEnded); `sites`: how many the list showed. Replaces resetSites when given. undoPermissions: Ctrl+Z.
        std::function<void(const std::wstring& origin, std::size_t sites)> removePermissions;
        std::function<void()> undoPermissions;
        // F6 while « Annuler » stands: focus the toast's button (true when it took it).
        std::function<bool()> focusToast;
        // QC Réglages 3: the e-mails Browser keeps for the list under a field, most recently used first (false: none to show —
        // a private window, an unreadable file: no row). removeEmails: gone at once, « Annuler » 10 s in the host's toast (false:
        // nothing removed, the host said why); undoEmails: Ctrl+Z. The host calls EmailsUndoEnded.
        std::function<bool(std::vector<std::wstring>&)> emails;
        // Designer 17/12: why the file cannot be used when `emails` said no (1 damaged, 2 newer, 0 neither: the row hides) and
        // its raw detail for the tooltip; « Repartir d'une liste vide » (the drawer reads the file again after it).
        std::function<int(std::wstring& tip)> emailsTrouble; std::function<void()> emailsStartEmpty;
        std::function<bool(const std::vector<std::wstring>&)> removeEmails;
        std::function<void()> undoEmails;
        // The sites with their own zoom (host, percent), and « forget this one » (the site goes back to the default).
        std::function<std::vector<std::pair<std::wstring, int>>()> siteZooms; std::function<void(const std::wstring& host)> removeSiteZoom;
        // The sites the ad blocker leaves alone (absent: private window), one added or taken out, and the page on
        // screen's site while it can join them (« »: none, or already there).
        std::function<std::vector<std::wstring>()> adSites; std::function<void(const std::wstring& host, bool off)> setAdSite; std::function<std::wstring()> adSiteShown;
        // Modal native menu, 0 = dismissed. `placed` gets the list's rectangle (screen) as it opens.
        std::function<int(const std::vector<ContextMenu::Item>&, RECT, bool, const std::function<void(const RECT&)>& placed)> choose;
        // Réglages › Profils. Empty `profiles` hides the row (private window).
        std::function<std::vector<ProfileItem>()> profiles;
        // Réglages › Conteneurs (absent: a private window, no section). `row`: the activated row (screen), where the host
        // puts its name field or colour menu; it asks its own confirmations. The host calls ContainersChanged().
        std::function<std::vector<ContainerItem>()> containers;
        std::function<void(int id, ContainerAction, RECT row, bool keyboard)> containerAction;
        std::function<Profiles::Profile(const std::wstring&)> profile;                          // full record of one profile
        std::function<bool(const Profiles::Profile&, Profiles::NameError*)> saveProfile;          // name/icon/colour edit
        std::function<Profiles::NameError(const std::wstring& name, const std::wstring& id)> validateProfileName;
        std::function<void(const std::wstring&, bool keyboard)> deleteProfile;                  // P04 confirmation + undo
        std::function<bool()> profilesReadOnly;                                                   // registry not writable: no edit/delete
        // « Langue » (both optional; no row without saveLanguage). savedLanguage: the preference as stored now;
        // saveLanguage: write it (true only once it is on disk). The process keeps its language until restarted.
        std::function<I18n::Locale()> savedLanguage;
        std::function<bool(I18n::Locale)> saveLanguage;
        // « Navigateur par défaut »: -1 this copy is not registered with Windows (no row), 0 not the default, 1 the default.
        // setDefaultBrowser: open Windows' Default apps page.
        std::function<int()> defaultBrowser;
        std::function<void()> setDefaultBrowser;
        // ---- Extensions (no row without its hook; none in a private window). extensions: the installed ones, in order;
        // extensionAction: index + ExtensionAction; extensionCommand: ExtStoreHit / ExtUnpackedHit / ExtCrxHit / ThemeResetHit /
        // ThemeFileHit or a ThemeChoice; themeName: the Chrome theme in use (empty: Nuit violette). The host calls ExtensionsChanged().
        std::function<std::vector<ExtensionItem>()> extensions;
        std::function<void(int index, int action)> extensionAction;
        std::function<void(int what)> extensionCommand;
        std::function<std::wstring()> themeName;
        // An extension's icon file, decoded off the UI thread: null until it is there, `message` posted to `notify` then.
        std::function<std::shared_ptr<const FaviconImage>(const std::wstring& path, HWND notify, UINT message)> extensionIcon;
        std::function<std::wstring()> extensionsChecked;   // when the store was last asked (or « … » while it is); no group without it
        // The user scripts (Extensions), what Fae holds in memory (Performances) and its task manager, the picture of
        // the window beside the settings that change it (`w` x `h` pixels, made off the UI thread, given back on it), how long
        // each tab has been left (Onglets).
        std::function<std::vector<ScriptItem>()> scripts; std::function<void(int index, bool remove)> scriptAction;
        std::function<int()> memory; std::function<void(bool keyboard)> openTasks;
        std::function<FaeUpdates()> faeUpdates; std::function<void(int what)> faeUpdateCommand;   // Général: FaeCheckNow / FaeRestartHit; no rows without them
        std::function<HermesInfo()> hermes;   // its connection and last tasks; no row without it
        using Image = std::shared_ptr<const FaviconImage>;
        std::function<void(UINT w, UINT h, std::function<void(Image)>)> preview;
        std::function<std::vector<SettingsVisuals::Dozer>()> dozers;
    };
    enum ExtensionAction { ExtToggle = 1, ExtOptions, ExtPin, ExtRemove, ExtPopup, ExtRights };
    enum ThemeChoice { ThemeNight = 9001, ThemeStore, ThemeCrx };
private:
    HWND hwnd_ = nullptr, owner_ = nullptr;
    Tooltip::Tools tip_;
    Chrome chrome_; Chrome* pc_ = &chrome_; Motion::State motion_;   // pc_: the surface painted (chrome_, or an offscreen one for RenderForTest)
    BrowserSettings::State* state_ = nullptr; Hooks hooks_;
    ID2D1GradientStopCollection* stops_ = nullptr; ID2D1LinearGradientBrush* fade_ = nullptr;
    static constexpr int ChoiceCount = static_cast<int>(std::size(ChoiceHits)), MaxDepth = 4;
    Lane plate_, page_, section_, more_, keysLit_;   // the engine's plate; the page in the stack; a section or « Plus d'options » coming in; the lit keys
    std::array<Lane, MaxDepth> scrolls_;       // one per page of the stack
    std::array<Lane, SwitchCount> switches_, knobPress_; std::array<Lane, ChoiceCount> picks_;
    std::array<View, MaxDepth> views_{View::Main, View::Main, View::Main, View::Main}; int depth_ = 0; // the section, then what it opened
    std::array<bool, SectionCount> moreOpen_{};
    // The head: the sections and the search.
    struct NavBox { View view; Design::Box box; }; std::vector<NavBox> nav_; Design::Box search_{};
    std::map<int, float> choiceWidth_; float measured_ = 0;   // the controls' natural widths; the column the texts were wrapped for
    Hooks::Image preview_; unsigned previewTicket_ = 0; std::vector<SettingsVisuals::Dozer> dozers_; SettingsVisuals::Rows keyboard_rows_; int litRow_ = 0; bool offered_ = false;
    std::vector<ScriptItem> scripts_; int memoryMb_ = 0; HermesInfo hermes_;
    std::wstring query_; std::vector<SearchResult> results_; NativeUI::AccentCaret caret_;
    std::vector<BrowserSettings::Site> sites_; bool sitesLoaded_ = false; int site_ = -1; unsigned loadTicket_ = 0;
    // QC Réglages 1: the site whose permissions were just removed, kept for its own page while that page slides away
    // (the list underneath has already lost it). Dropped once the page is still, or when another page is pushed.
    std::vector<BrowserSettings::Site> leavingSite_;
    // QC Réglages 1: a removal waiting for its « Annuler » (its sentence, wrapped), the rows leaving, the rows coming back.
    bool removalPending_ = false; std::vector<std::wstring> removedLines_; Lane removedFade_, ghost_; std::vector<BrowserSettings::Site> ghostSites_;
    bool sitesEnterPending_ = false, sitesEntering_ = false; Motion::Time sitesEnterAt_{};
    float SitesEnterMs(Motion::Time now) const { return sitesEntering_ ? std::chrono::duration<float, std::milli>(now - sitesEnterAt_).count() : -1.f; }
    bool SitesEnterMoving(Motion::Time now) const { const float ms = SitesEnterMs(now); return ms >= 0 && ms < (Reduced() ? Downloads::Reveal::fade.count() : Downloads::Reveal::enter.count() + Downloads::Reveal::stagger.count() * static_cast<float>(sites_.size())); }
    void StartRemoval(const std::wstring& text) {
        const auto now = Motion::Now(); removalPending_ = true; sitesEnterPending_ = sitesEntering_ = false;
        if (!pc_->RenderTarget()) pc_->Resize();
        removedLines_ = Wrap(text, Layout::slotRight - Layout::textLeft);
        removedFade_.Snap(0); removedFade_.Set(1, now, Reduced() ? Motion::Milliseconds(0) : Downloads::Reveal::exit, Downloads::Reveal::fade);
        Announce(TRF(settings_permissions_undo_hint, text));   // polite, once
    }
    // A first permissions load answered within this grace shows the list (or « Aucun site ») directly.
    static constexpr int loadGraceMs = 250; Motion::Time loadStart_{};
    bool LoadQuiet(Motion::Time now) const { return !sitesLoaded_ && now < loadStart_ + Motion::Milliseconds(loadGraceMs); }
    std::map<int, std::vector<std::wstring>> lines_; std::vector<std::wstring> noSitesLines_;
    // QC Réglages 3: the e-mails (most recently used first), whether the host can show them, their notes, the rows leaving.
    std::vector<std::wstring> emails_, emailsOffLines_, emailsEmptyLines_; bool emailsShown_ = false, emailsUndoPending_ = false;
    std::wstring announced_;   // the last sentence said to screen readers (tests)
    int emailsTrouble_ = 0; std::wstring emailsTroubleTip_; std::vector<std::wstring> emailsDamagedLines_[2], emailsNewerLines_[2];   // [0] title, [1] note
    std::vector<std::pair<int, std::wstring>> emailsLeaving_; Lane emailsLeaveA_, emailsLeaveH_;
    std::vector<std::wstring> adSites_; std::wstring adSiteShown_;
    void LoadAdSites() { adSites_ = hooks_.adSites ? hooks_.adSites() : std::vector<std::wstring>{}; adSiteShown_ = hooks_.adSiteShown && hooks_.setAdSite ? hooks_.adSiteShown() : std::wstring(); }
    void SetAdSite(std::wstring host, bool off) {
        if (host.empty() || !hooks_.setAdSite) return;
        const int at = IsAdSite(focus_) ? focus_ - AdSiteBase : IsAdSiteRemove(focus_) ? focus_ - AdSiteRemoveBase : -1;
        hooks_.setAdSite(host, off); LoadAdSites();
        if (at >= 0) focus_ = adSites_.empty() ? Back : AdSiteBase + std::min(at, static_cast<int>(adSites_.size()) - 1); else if (focus_ == AdSiteAdd) focus_ = Back;
        if (uia_.Listening()) uia_.ChildrenChanged(DrawerKey);
        RefreshTips(); Changed();
    }
    void RemoveAdSite(int i) { if (i >= 0 && i < static_cast<int>(adSites_.size())) SetAdSite(adSites_[static_cast<size_t>(i)], false); }
    std::vector<std::pair<std::wstring, int>> zooms_;
    void LoadZooms() { zooms_ = hooks_.siteZooms ? hooks_.siteZooms() : std::vector<std::pair<std::wstring, int>>{}; }
    void RemoveZoom(int i) {
        if (i < 0 || i >= static_cast<int>(zooms_.size()) || !hooks_.removeSiteZoom) return;
        hooks_.removeSiteZoom(zooms_[static_cast<size_t>(i)].first); zooms_.erase(zooms_.begin() + i);
        if (focus_ && (IsZoom(focus_) || IsZoomRemove(focus_))) focus_ = zooms_.empty() ? Back : ZoomBase + std::min(i, static_cast<int>(zooms_.size()) - 1);
        if (uia_.Listening()) uia_.ChildrenChanged(DrawerKey); RefreshTips(); Changed();
    }
    void LoadEmails() {
        emails_.clear(); emailsTrouble_ = 0; emailsTroubleTip_.clear();
        emailsShown_ = hooks_.emails && hooks_.emails(emails_);
        if (!emailsShown_) { emails_.clear(); if (hooks_.emailsTrouble) { emailsTrouble_ = hooks_.emailsTrouble(emailsTroubleTip_); emailsShown_ = emailsTrouble_ != 0; } }   // Designer 17/12: the row stays, « Illisible »
    }
    // « Retirer » (one) or « Tout retirer » (all): gone from the store at once (the host keeps a copy for « Annuler »), the
    // rows fade out where they stood (140 ms; reduced: 100 ms) and fold (DrawerMotion::fold; reduced: at once after).
    void RemoveEmails(std::vector<int> which, Motion::Time now) {
        if (!hooks_.removeEmails || which.empty()) return;
        std::vector<std::wstring> values; for (const int i : which) if (i >= 0 && i < static_cast<int>(emails_.size())) values.push_back(emails_[static_cast<size_t>(i)]);
        if (values.empty() || !hooks_.removeEmails(values)) return;   // not removed: the host says why (its toast), the list stays
        emailsLeaving_.clear(); for (const int i : which) emailsLeaving_.push_back({i, emails_[static_cast<size_t>(i)]});
        std::sort(emailsLeaving_.begin(), emailsLeaving_.end());
        for (auto it = emailsLeaving_.rbegin(); it != emailsLeaving_.rend(); ++it) emails_.erase(emails_.begin() + it->first);
        emailsUndoPending_ = true;
        Announce(TRF(settings_permissions_undo_hint, std::wstring(values.size() == 1 ? TR(toast_email_removed) : TR(toast_emails_removed)) + L"."));   // said once, here: the notice stays silent
        emailsLeaveA_.Snap(1); emailsLeaveH_.Snap(1);
        if (Reduced()) { emailsLeaveA_.Set(0, now, Motion::Milliseconds(0), Downloads::Reveal::fade); emailsLeaveH_.Set(0, now, Downloads::Reveal::fade, Motion::Milliseconds(1)); }
        else { emailsLeaveA_.Set(0, now, Motion::Milliseconds(0), Downloads::Reveal::exit); emailsLeaveH_.Set(0, now, Downloads::Reveal::exit, Downloads::DrawerMotion::fold, Downloads::DrawerMotion::foldSpring); }
        if (focus_ && (IsEmail(focus_) || IsEmailRemove(focus_))) focus_ = emails_.empty() ? Back : EmailBase + std::min(which.front(), static_cast<int>(emails_.size()) - 1);
        if (uia_.Listening()) uia_.ChildrenChanged(DrawerKey);
        Repoint(); RefreshTips(); Invalidate(); Schedule(now);
    }

    // Address fields: reveal lanes, a choice waiting for its address, the edit in progress.
    Lane openRoom_; int openHit_ = 0; bool listOpen_ = false;   // Choose()
    Lane customReveal_, homeReveal_; bool customPending_ = false, homePending_ = false;
    Lane customLines_, homeLines_; mutable float customLinesValue_ = 1, homeLinesValue_ = 1;   // lines under each field (hint or error)
    // QC Réglages 5: the notes that come and go under four rows (« Fermez toutes les fenêtres… », or why the language was not
    // saved) fold their row open on DrawerMotion::fold and fade in gliding 8 DIP down; reduced motion: the height at once, a
    // 100 ms fade (leaving: the fade first, then the height).
    struct NoteLane { Lane h, a; std::vector<std::wstring> lines; bool on = false; };
    static constexpr int NoteHits[] = {LanguageHit, AutoplayHit, ThirdPartyCookies, GrayscaleText};
    std::map<int, NoteLane> noteLanes_; mutable Motion::Time revealNow_{}; mutable bool revealTarget_ = false;
    std::vector<std::wstring> Measured(int key, const wchar_t* text) const { const auto it = lines_.find(key); return it != lines_.end() && !it->second.empty() ? it->second : std::vector<std::wstring>{text}; }
    std::vector<std::wstring> NoteNow(int hit) const {
        if (!state_) return {};
        if (hit == LanguageHit) { if (!hooks_.saveLanguage) return {}; if (languageFailed_) return Measured(LanguageFailedKey, TR(language_save_failed)); return languageSaved_ != I18n::Current() ? Measured(PendingValueKey, TR(language_pending)) : std::vector<std::wstring>{}; }
        const bool pending = hit == AutoplayHit ? state_->autoplay != launchAutoplay_ : hit == ThirdPartyCookies ? state_->blockThirdPartyCookies != launchCookies_ : state_->grayscaleText != launchGrayscale_;
        if (!pending) return {};
        return hit == AutoplayHit ? Measured(PendingValueKey, TR(language_pending)) : Measured(PendingSwitchKey, TR(language_pending));
    }
    void SyncNotes(Motion::Time now, bool snap = false) {
        for (const int hit : NoteHits) {
            auto& n = noteLanes_[hit]; auto current = NoteNow(hit); const bool on = !current.empty(); if (on) n.lines = std::move(current);
            const float v = on ? 1.f : 0.f;
            if (snap) { n.on = on; n.h.Snap(v); n.a.Snap(v); continue; }
            if (on == n.on) continue;
            n.on = on;
            if (!Reduced()) { n.h.Set(v, now, Motion::Milliseconds(0), Downloads::DrawerMotion::fold, Downloads::DrawerMotion::foldSpring); n.a.Set(v, now, Motion::Milliseconds(0), Downloads::DrawerMotion::fold, Downloads::DrawerMotion::foldSpring); }
            else if (on) { n.h.Snap(1); n.a.Set(1, now, Motion::Milliseconds(0), Downloads::Reveal::fade); }
            else { n.a.Set(0, now, Motion::Milliseconds(0), Downloads::Reveal::fade); n.h.Set(0, now, Downloads::Reveal::fade, Motion::Milliseconds(1)); }
        }
        Invalidate(); Schedule(now);
    }
    HWND edit_ = nullptr; int editing_ = 0; RECT editRect_{}; bool editShown_ = false; bool cancelEdit_ = false; HFONT editFont_ = nullptr; UINT editDpi_ = 0;
    HBRUSH editBrush_ = nullptr; COLORREF editBrushColor_ = 0; std::map<int, std::wstring> drafts_; std::map<int, bool> errors_;
    BrowserSettings::Autoplay launchAutoplay_ = BrowserSettings::Autoplay::Muted; bool launchCookies_ = false, launchGrayscale_ = false; // engine flags of this run
    int hover_ = 0, pressed_ = 0, focus_ = 0;
    I18n::Locale languageSaved_ = I18n::Current(); bool languageFailed_ = false;   // « Langue »: preference as saved, last save failed
    int defaultBrowser_ = -1;   // the host's last answer (Hooks::defaultBrowser)
    // Profiles: the list as last read, the profile open in the detail view and its editor block.
    std::vector<ExtensionItem> extensions_; std::wstring extensionsChecked_; FaeUpdates faeUpdates_;   // Réglages › Extensions; Général
    std::vector<ProfileItem> profiles_; int profileIndex_ = -1; std::wstring profileId_; ProfileEditor::Editor editor_;
    std::vector<ContainerItem> containers_; int containerId_ = 0;
    bool LastProfile() const { return profiles_.size() < 2; }
    bool ProfilesReadOnly() const { return hooks_.profilesReadOnly && hooks_.profilesReadOnly(); }
    bool keyboard_ = false, visible_ = false, tracking_ = false, animatingPainted_ = false; RECT applied_{};
    bool* SwitchField(int hit) const {
        if (!state_) return nullptr;
        switch (hit) {
        case RestoreTabs: return &state_->restoreTabs; case AskWhere: return &state_->askWhereToSave; case ReduceMotion: return &state_->reduceMotion;
        case Suggestions: return &state_->searchSuggestions; case Passwords: return &state_->passwords; case Autofill: return &state_->autofill;
        case ClearOnExit: return &state_->clearOnExit; case ConfirmClose: return &state_->confirmCloseTabs; case CloseWithLastTab: return &state_->closeWithLastTab;
        case AdBlock: return &state_->adBlock; case HttpsOnly: return &state_->httpsOnly; case ThirdPartyCookies: return &state_->blockThirdPartyCookies;
        case MemorySaver: return &state_->memorySaver; case UnloadCollapsed: return &state_->unloadCollapsed; case MuteBackground: return &state_->muteBackground; case YouTubeCap: return &state_->youtubeCap; case ExtAutoUpdate: return &state_->extensionUpdates; case FaeAutoUpdate: return &state_->faeUpdates;
        case GrayscaleText: return &state_->grayscaleText; case FocusModeHit: return &state_->focusMode; case BookmarksRowHit: return &state_->bookmarksBarRow; case HermesBridgeHit: return &state_->hermesBridge; case SideToolbarHit: return &state_->sideToolbar; default: return nullptr;
        }
    }
    static BrowserSettings::Change SwitchChange(int hit) {
        using C = BrowserSettings::Change;
        switch (hit) {
        case RestoreTabs: return C::RestoreTabs; case AskWhere: return C::AskWhereToSave; case ReduceMotion: return C::ReduceMotion;
        case Suggestions: return C::SearchSuggestions; case Passwords: return C::Passwords; case Autofill: return C::Autofill;
        case ConfirmClose: return C::ConfirmCloseTabs; case CloseWithLastTab: return C::CloseWithLastTab; case AdBlock: return C::AdBlock;
        case HttpsOnly: return C::HttpsOnly; case ThirdPartyCookies: return C::ThirdPartyCookies; case MemorySaver: return C::MemorySaver; case UnloadCollapsed: return C::UnloadCollapsed;
        case MuteBackground: return C::MuteBackground; case YouTubeCap: return C::YouTubeCap; case ExtAutoUpdate: return C::ExtensionUpdates; case FaeAutoUpdate: return C::FaeUpdates; case GrayscaleText: return C::GrayscaleText;
        case FocusModeHit: return C::FocusMode; case BookmarksRowHit: case SideToolbarHit: return C::BookmarksBar; case HermesBridgeHit: return C::HermesBridge; default: return C::ClearOnExit;
        }
    }
    bool SwitchValue(int hit) const { auto* f = SwitchField(hit); return f && *f; }
    bool Reduced() const { return motion_.ReducedMotion(); }
    float Dpi() const { return static_cast<float>(GetDpiForWindow(hwnd_ ? hwnd_ : owner_)); }
    int Px(float dip) const { return static_cast<int>(std::lround(dip * Dpi() / 96.f)); }
    float Width() const { if (widthOverride_ > 0) return widthOverride_; RECT r{}; if (hwnd_) GetClientRect(hwnd_, &r); return r.right * 96.f / Dpi(); }
    float Height() const { if (heightOverride_ > 0) return heightOverride_; RECT r{}; if (hwnd_) GetClientRect(hwnd_, &r); return r.bottom * 96.f / Dpi(); }
    float widthOverride_ = 0, heightOverride_ = 0;       // RenderForTest: the offscreen page (DIP)
    View Current() const { return views_[depth_]; }
    View Section() const { return views_[0]; }
    int DepthOf(View v) const { for (int d = depth_; d >= 0; --d) if (views_[d] == v) return d; return -1; }
    bool Searching() const { return !BrowserSettings::TrimText(query_).empty(); }
    bool EmailsRemovable() const { return !emails_.empty() && hooks_.removeEmails; }   // « Tout retirer » shows only with something to remove
    std::wstring VersionText() const { return hooks_.about && hooks_.version ? hooks_.version() : std::wstring(); }
    void PlaceFor(View v) const { Layout::Place(Width(), Height(), TwoColumns(v), !IsSection(v)); }
    LayoutInput Input() const {
        LayoutInput in; in.lines = &lines_; in.choiceWidth = &choiceWidth_; in.openHit = openHit_; in.openRoom = revealTarget_ ? openRoom_.Target() : openRoom_.Value(revealNow_);
        in.more = moreOpen_[static_cast<size_t>(Section())]; in.moreAlpha = revealTarget_ ? 1.f : Motion::Clamp(more_.Value(revealNow_)); in.noSitesLines = noSitesLines_;
        in.customReveal = customRevealValue_; in.homeReveal = homeRevealValue_; in.customLines = customLinesValue_; in.homeLines = homeLinesValue_;
        for (const auto& [hit, n] : noteLanes_) { NoteFold f; f.lines = n.lines; f.h = revealTarget_ ? n.h.Target() : n.h.Value(revealNow_); f.a = revealTarget_ ? n.a.Target() : n.a.Value(revealNow_); if (f.h <= 0 && f.a <= 0 && !n.on) f.lines.clear(); in.noteFold[hit] = std::move(f); }
        in.language = static_cast<bool>(hooks_.saveLanguage); in.languageSaved = languageSaved_; in.languageFailed = languageFailed_;
        in.autoplayPending = state_ && state_->autoplay != launchAutoplay_;
        in.cookiesPending = state_ && state_->blockThirdPartyCookies != launchCookies_;
        in.grayscalePending = state_ && state_->grayscaleText != launchGrayscale_;
        in.profiles = &profiles_; in.editorHeight = editor_.Height(); in.containers = &containers_; in.container = ContainerIndex();
        in.extensions = static_cast<bool>(hooks_.extensions); in.extensionItems = &extensions_; in.extensionsChecked = extensionsChecked_; in.faeUpdates = faeUpdates_;
        in.appearance = static_cast<bool>(hooks_.extensionCommand); if (hooks_.themeName) in.themeName = hooks_.themeName();
        in.adSites = hooks_.adSites ? &adSites_ : nullptr; in.adSiteAdd = !adSiteShown_.empty();
        in.state = state_; in.zooms = hooks_.siteZooms ? &zooms_ : nullptr; in.sites = &sites_; in.sitesLoaded = sitesLoaded_; in.sitesQuiet = LoadQuiet(Motion::Now()); in.site = site_;
        in.homeExtras = static_cast<bool>(hooks_.homeExtras); in.importData = static_cast<bool>(hooks_.importData); in.defaultBrowser = defaultBrowser_; in.version = VersionText(); in.memory = static_cast<bool>(hooks_.openTasks); in.memoryMb = memoryMb_; in.hermes = hooks_.hermes ? &hermes_ : nullptr; in.scripts = &scripts_; in.readOnlyProfiles = ProfilesReadOnly();
        in.emailsShown = emailsShown_; in.emails = &emails_; in.emailsRemovable = EmailsRemovable(); in.emailsTrouble = emailsTrouble_; { const auto* t = emailsTrouble_ == 1 ? emailsDamagedLines_ : emailsNewerLines_; in.emailsTroubleTitle = t[0]; in.emailsTroubleNote = t[1]; } in.autofillOff = state_ && !state_->autofill; in.emailsOffLines = emailsOffLines_; in.emailsEmptyLines = emailsEmptyLines_;
        if (!emailsLeaving_.empty()) { in.emailsLeaveA = revealTarget_ ? emailsLeaveA_.Target() : emailsLeaveA_.Value(revealNow_); in.emailsLeaveH = revealTarget_ ? emailsLeaveH_.Target() : emailsLeaveH_.Value(revealNow_); if (in.emailsLeaveH > .001f || in.emailsLeaveA > .002f) in.emailsLeaving = emailsLeaving_; }
        if (removalPending_) { in.removedLines = removedLines_; in.removedAlpha = revealTarget_ ? 1.f : removedFade_.Value(revealNow_); }
        if (!ghostSites_.empty()) { const float g = revealTarget_ ? ghost_.Target() : ghost_.Value(revealNow_); if (g > .002f) { in.ghost = &ghostSites_; in.ghostAlpha = g; } }
        in.sitesEnterMs = revealTarget_ ? -1.f : SitesEnterMs(revealNow_); in.reduced = Reduced();
        if (hooks_.vaultInfo) { const auto v = hooks_.vaultInfo(); in.vaultManager = v.first; in.vaultCount = v.second; }
        in.importPasswords = static_cast<bool>(hooks_.importPasswords) && in.vaultManager; return in;
    }
    mutable float customRevealValue_ = 0, homeRevealValue_ = 0;
    void Reveals(Motion::Time now, bool target) const {
        revealNow_ = now; revealTarget_ = target;
        customRevealValue_ = target ? customReveal_.Target() : customReveal_.Value(now);
        homeRevealValue_ = target ? homeReveal_.Target() : homeReveal_.Value(now);
        customLinesValue_ = target ? customLines_.Target() : customLines_.Value(now); homeLinesValue_ = target ? homeLines_.Target() : homeLines_.Value(now);
    }
    LayoutInput InputFor(View v) const { LayoutInput in = Input(); if (v == View::Site && !leavingSite_.empty()) { in.sites = &leavingSite_; in.site = 0; } return in; }
    std::wstring SiteTitle() const { return !leavingSite_.empty() ? Host(leavingSite_.front().origin) : site_ >= 0 && site_ < static_cast<int>(sites_.size()) ? Host(sites_[site_].origin) : L""; }
    std::vector<Slot> Slots(View v, Motion::Time now, bool target = false) const {
        const int d = std::max(0, DepthOf(v)); PlaceFor(v); Reveals(now, target);
        return ContentSlots(v, InputFor(v), target ? scrolls_[d].Target() : scrolls_[d].Value(now));
    }
    float MaxScroll(View v, Motion::Time now, bool target) const {
        float bottom = 0; PlaceFor(v); Reveals(now, target); ContentSlots(v, InputFor(v), 0, &bottom);
        return std::max(0.f, bottom + Layout::padBottom - Height());
    }
    int SelectedIndex() const { return state_ ? static_cast<int>(state_->engine) : 0; }
    // Selection plate: content y of the selected row (animated), unscrolled.
    float EngineTop(int index) const {
        PlaceFor(View::Engine); Reveals(Motion::Now(), true);
        for (const auto& s : ContentSlots(View::Engine, Input(), 0)) if (s.kind == Kind::Engine && s.index == index) return s.top;
        return Layout::viewTop;
    }
    template<class T> static void Drop(T*& p) { if (p) { p->Release(); p = nullptr; } }
    void PushOpacity(float opacity) {
        ID2D1Layer* layer = nullptr; auto* t = pc_->RenderTarget();
        if (FAILED(t->CreateLayer(&layer))) return;
        t->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), opacity), layer);
        layer->Release();
    }
    void Fill(Design::Box b, float radius, float r, float g, float bl, float a) {
        auto* brush = pc_->SolidBrush(); brush->SetColor(r == g && g == bl ? Design::Tone(r, a) : Design::Rgba{r, g, bl, a});   // a neutral level goes on the night ramp
        pc_->RenderTarget()->FillRoundedRectangle(NativeUI::Rounded({b.left, b.top, b.right, b.bottom}, radius, radius), brush);
    }
    void White(Design::Box b, float radius, float a) { if (a > .001f) Fill(b, radius, 1, 1, 1, a); }
    static D2D1_RECT_F R(Design::Box b) { return {b.left, b.top, b.right, b.bottom}; }
    Motion::InteractionVisual Interaction(int hit, Motion::Time now) const { return motion_.Visual(hit, now); }
    Kit::State StateOf(int hit, Motion::Time now) const { const auto v = Interaction(hit, now); return {v.hover, v.press, hit && focus_ == hit && keyboard_}; }
    // Balanced wrap (CSS text-wrap: balance): the greedy line count, at the narrowest width that keeps it.
    std::vector<std::wstring> Wrap(const std::wstring& text, float width, float size = 13, bool medium = false) const {
        if (pc_->TextWidth(text, size, medium) <= width) return text.empty() ? std::vector<std::wstring>{} : std::vector<std::wstring>{text};
        auto lines = Greedy(text, width, size, medium);
        if (lines.size() < 2) return lines;
        float lo = width / lines.size(), hi = width;
        for (int k = 0; k < 10 && hi - lo > .5f; ++k) { const float mid = (lo + hi) / 2; if (Greedy(text, mid, size, medium).size() == lines.size()) hi = mid; else lo = mid; }
        return Greedy(text, hi, size, medium);
    }
    std::vector<std::wstring> Greedy(const std::wstring& text, float width, float size = 14, bool medium = false) const {
        std::vector<std::wstring> lines; std::wstring line, word;
        for (size_t i = 0; i <= text.size(); ++i) {
            if (i < text.size() && text[i] != L' ') { word += text[i]; continue; }
            if (word.empty()) continue;
            const std::wstring candidate = line.empty() ? word : line + L" " + word;
            if (!line.empty() && pc_->TextWidth(candidate, size, medium) > width) { lines.push_back(line); line = word; } else line = candidate;
            word.clear();
        }
        if (!line.empty()) lines.push_back(line);
        return lines;
    }
    void MeasureChoices() {
        const float full = Layout::slotRight - Layout::textLeft; if (!state_) return;
        for (const int hit : ChoiceHits) {   // beside its options, or the whole column under them
            const auto options = ChoiceOptions(hit); float& w = choiceWidth_[hit];
            if (w <= 0) { float widest = 0; for (const auto& o : options) widest = std::max(widest, std::ceil(pc_->TextWidth(o, 14))); w = 2 * Kit::segmentPad + options.size() * (widest + 28); }
            lines_[hit] = Wrap(ChoiceNote(hit, *state_), Layout::Stacked(w) ? full : full - w - 24);
        }
    }
    // Every text that wraps, for the column of the page on screen (done again when that column changes).
    void MeasureDescriptions() {
        if (!pc_->RenderTarget()) pc_->Resize();
        PlaceFor(Current()); lines_.clear(); measured_ = Layout::slotRight - Layout::textLeft; const float full = measured_, beside = Layout::descriptionWidth;
        for (const auto& [hit, text] : Descriptions) lines_[hit] = Wrap(I18n::T(text.id), beside);
        noSitesLines_ = Wrap(NoSitesDescription(), full);
        if (hooks_.clearOnExitNote) lines_[ClearOnExit] = Wrap(hooks_.clearOnExitNote(), beside);
        lines_[SitesNoteKey] = Wrap(SitesNote(), full); lines_[EmailsNoteKey] = Wrap(TR(settings_emails_note), full);   // QC Réglages 3
        emailsOffLines_ = Wrap(TR(settings_emails_off), full); emailsEmptyLines_ = Wrap(TR(settings_emails_empty_note), full);
        emailsDamagedLines_[0] = Wrap(TR(settings_emails_damaged_title), full, 14); emailsDamagedLines_[1] = Wrap(TR(settings_emails_damaged_note), full);
        emailsNewerLines_[0] = Wrap(TR(settings_emails_newer_title), full, 14); emailsNewerLines_[1] = Wrap(TR(settings_emails_newer_note), full);
        lines_[ProfileNoteKey] = Wrap(TR(settings_profile_delete_note), full); lines_[LastProfileNoteKey] = Wrap(TR(settings_last_profile_note), full);
        lines_[LanguageFailedKey] = Wrap(TR(language_save_failed), full - 32); lines_[PendingValueKey] = Wrap(TR(language_pending), full - 32); lines_[PendingSwitchKey] = Wrap(TR(language_pending), beside);
        MeasureChoices();
        SyncNotes(Motion::Now(), true);
    }
    // The head's boxes, wrapped to the page: the search at the right end of the first line, wider when there is room.
    std::vector<View> Sections() const {
        std::vector<View> v; for (int i = 0; i < SectionCount; ++i) { const auto s = static_cast<View>(i); if (((s == View::Extensions || s == View::Hermes) && !hooks_.extensions) || (s == View::Containers && !hooks_.containers)) continue; v.push_back(s); } return v;
    }
    void LayoutHead() {
        using namespace Layout; nav_.clear(); if (!pc_->RenderTarget()) pc_->Resize();
        PlaceColumn(Width()); const float w = columnRight - columnLeft, right = columnRight; std::vector<std::pair<View, float>> items; float total = -navGap;
        for (const View v : Sections()) { items.push_back({v, std::ceil(pc_->TextWidth(Title(v), 14)) + 2 * navPad}); total += items.back().second + navGap; }
        const float free = w - total - 24, sw = std::clamp(free, std::min(searchWidth, std::max(80.f, w / 3)), 240.f);
        search_ = {right - sw, navTop, right, navTop + searchField};
        float x = columnLeft, y = navTop;
        for (const auto& [v, iw] : items) {
            if (x > columnLeft && x + iw > (y == navTop ? search_.left - 12 : right + navPad)) { x = columnLeft; y += navItem + 4; }
            nav_.push_back({v, {x, y, x + iw, y + navItem}}); x += iw + navGap;
        }
        navHeight = y + navItem;
    }
    // The page's size, its section or the texts' column changed.
    void Relayout() { LayoutHead(); PlaceFor(Current()); if (measured_ != Layout::slotRight - Layout::textLeft || lines_.empty()) { MeasureDescriptions(); SyncFieldLines(Motion::Now(), true); } editor_.SetWidth(std::min(420.f, Layout::slotRight - Layout::textLeft)); }

    // ---- Painting ----------------------------------------------------------------------------------------------------
    void IconButton(const wchar_t* icon, Design::Box box, int hit, Motion::Time now) {
        const auto v = Interaction(hit, now); if (v.hover > 0 || v.press > 0) { auto fill = Design::Tone(Design::Surface::hover + (Design::Surface::pressed - Design::Surface::hover) * v.press); fill.a = std::max(v.hover, v.press); pc_->FillBox(R(box), Design::Radius::button, fill); }
        if (focus_ == hit) pc_->FocusRing(R(box), Design::Radius::button);
        pc_->Icon(icon, R(box), 18 * Motion::PressScale(v.press, Reduced(), true), .8f + .2f * v.hover);
    }
    // Opaque equivalent of `amount` of the ink over the page: the fields' native edits take the same colour.
    static float Tint(float amount) { const float c = Design::Surface::panel; return c + (1 - c) * amount; }
    static constexpr float searchFill = (Design::Surface::field - Design::Surface::panel) / (1 - Design::Surface::panel);
    void RowSurface(Design::Box box, int hit, Motion::Time now) { if (hit) { const auto v = Interaction(hit, now); if (v.hover > .001f || v.press > .001f) { auto fill = Design::Tone(Design::Surface::raised + (Design::Surface::hover - Design::Surface::raised) * v.press); fill.a = std::max(v.hover, v.press); pc_->FillBox(R(box), Design::Radius::control, fill); } } }
    void RowFocus(Design::Box box, int hit) { if (hit && focus_ == hit && keyboard_ && !(listOpen_ && openHit_ == hit) /* the list has the focus: its option shows the ring */) pc_->FocusRing(R(box), Design::Radius::control); }
    void Label14(const std::wstring& text, float left, float top, float right, float opacity = 1, bool medium = false) { pc_->Text(text, {left, top, std::max(left + 1, right), top + 20}, 14, opacity, false, medium); }
    void Label13(const std::wstring& text, float left, float top, float right, float opacity = Design::Text::secondary, float height = 18) { pc_->Text(text, {left, top, std::max(left + 1, right), top + height}, 13, opacity); }
    void Chevron(Design::Box box, float hover, float turn = 0) {   // `turn`: 1 points down
        auto* t = pc_->RenderTarget(); D2D1_MATRIX_3X2_F base; t->GetTransform(&base);
        if (turn > 0) t->SetTransform(D2D1::Matrix3x2F::Rotation(90 * turn, {(box.left + box.right) / 2, (box.top + box.bottom) / 2}) * base);
        pc_->PathGlyph("fae:droite", R(box), 16, Design::Tone(1, .66f + .34f * hover)); t->SetTransform(base);
    }
    void Hairline(float y) { auto* t = pc_->RenderTarget(); const float px = t->GetSize().width / std::max(1.f, static_cast<float>(t->GetPixelSize().width)); y = std::round(y / px) * px; pc_->Color(Design::Surface::hover); t->FillRectangle(D2D1::RectF(Layout::textLeft, y, Layout::slotRight, y + px), pc_->SolidBrush()); }
    // The engine's own favicon (assets\engines\<key>.png), dimmed like its name until selected.
    void EngineTile(int index, float y, float strength) {
        const auto box = Layout::Icon(y);
        if (static_cast<Engine>(index) == Engine::Custom) { pc_->TintedIcon(L"favicon-mask", R(box), 16, Design::Tone(1, .6f + .3f * strength)); return; }
        const std::string key = BrowserSettings::Info(static_cast<Engine>(index)).key;
        if (auto* favicon = pc_->AssetBitmap(L"engines\\" + std::wstring(key.begin(), key.end()) + L".png")) {
            pc_->RenderTarget()->DrawBitmap(favicon, R(box), .75f + .25f * strength, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
            return;
        }
        White(box, Design::Radius::Of(4), .7f + .3f * strength);
    }
    void EngineRow(const Slot& s, Motion::Time now) {
        RowFocus(Layout::Row(s.top), s.hit);
        const float closeness = Motion::Clamp(1 - std::abs(plate_.Value(now) - (s.top + paintScroll_)) / Layout::pitch);
        EngineTile(s.index, s.top, closeness);
        Label14(BrowserSettings::Info(static_cast<Engine>(s.index)).name, Layout::nameLeft, s.top + Layout::rowText, Layout::slotRight - Layout::slot - 4, .86f + .14f * closeness);
    }
    float paintScroll_ = 0; // scroll of the view being painted (the plate rides on it)
    // A row's label over its lines: centred alone, from the row's edge with them (between the two as a note folds in).
    float LabelTop(const Slot& s) const { if (s.lines.empty()) return s.top + (s.height - 20) / 2; const float full = std::max(Layout::row, Layout::TwoLine(s.lines.size())); const float k = full > Layout::row ? Motion::Clamp((s.height - Layout::row) / (full - Layout::row)) : 1.f; return s.top + Layout::rowText + ((full - 22 - s.lines.size() * Layout::descriptionLine) / 2 - Layout::rowText) * k; }
    void Lines(const Slot& s, float top, float right) {
        if (s.error) pc_->ink = D2D1::ColorF(Design::Danger::r, Design::Danger::g, Design::Danger::b, 1);
        for (size_t k = 0; k < s.lines.size(); ++k) {
            const bool note = k >= s.noteAt; const float a = note ? s.noteAlpha : 1.f; if (a <= .002f) continue;
            Label13(s.lines[k], Layout::textLeft, top + 22 + k * Layout::descriptionLine + (note ? s.noteShift : 0.f), right, (s.error ? 1.f : Design::Text::secondary) * a);
        }
        pc_->ink = Design::Tone(1, 1);
    }
    void SwitchRow(const Slot& s, Motion::Time now) {
        RowFocus(Layout::Row(s.top, s.height), s.hit);
        const int i = SwitchIndex(s.hit); const auto track = Layout::Switch(s.top, s.height); const float top = LabelTop(s);
        Label14(s.text, Layout::textLeft, top, track.left - 16); Lines(s, top, track.left - 12);
        Kit::Switch(*pc_, R(track), Motion::Clamp(switches_[i].Value(now)), {Interaction(s.hit, now).hover, knobPress_[i].Value(now)});
    }
    // Label + value + chevron: where each ends. The label keeps its natural width, the value (a profile name, a folder) gets
    // the rest and trims; when that leaves under 48 DIP, the value keeps 48 and the label trims instead.
    struct TrailingSpan { float labelLeft, labelRight, valueLeft, valueRight; };
    TrailingSpan Trailing(const Slot& s) const {
        const float right = s.disabled ? Layout::slotRight + 8 : Layout::Chevron(s.top).left, glyph = s.valueGlyph ? 16 + 6.f : 0.f; TrailingSpan t; t.labelLeft = Layout::textLeft;
        float w = std::ceil(pc_->TextWidth(s.value, 14)); w = std::min(w, std::max(std::min(w, 48.f), right - 8 - glyph - 12 - t.labelLeft - std::ceil(pc_->TextWidth(s.text, 14))));
        t.valueRight = right - 8; t.valueLeft = t.valueRight - w; t.labelRight = t.valueLeft - glyph - 12; return t;
    }
    // A row that opens something: a list of choices, a page, a window.
    void OpenRow(const Slot& s, Motion::Time now) {
        RowFocus(Layout::Row(s.top, s.height), s.hit); const auto v = Interaction(s.hit, now); const float top = LabelTop(s);
        if (!s.hit) {   // inert: a fact and its value, or why there is nothing to open
            float right = Layout::slotRight; if (!s.value.empty()) { right -= pc_->TextWidth(s.value, 14); Label14(s.value, right - 1, top, Layout::slotRight + 1, Design::Text::secondary); right -= 16; }
            Label14(s.text, Layout::textLeft, top, right, s.value.empty() ? Design::Text::label : 1.f); Lines(s, top, Layout::slotRight); return; }
        const auto t = Trailing(s); Label14(s.text, t.labelLeft, top, s.value.empty() ? Layout::Chevron(s.top).left - 8 : t.labelRight); Lines(s, top, Layout::Chevron(s.top).left - 8);
        if (!s.value.empty()) Label14(s.value, t.valueLeft - 1, s.lines.empty() ? top : s.top + (s.height - 20) / 2, t.valueRight + 1, Design::Text::secondary + (1 - Design::Text::secondary) * v.hover);
        if (s.valueGlyph) { const float x = t.valueLeft - 6 - 16; pc_->PathGlyph(s.valueGlyph, {x, top + 2, x + 16, top + 18}, 16, D2D1::ColorF(s.ink.r, s.ink.g, s.ink.b, 1)); }
        if (!s.disabled) Chevron(Layout::Chevron(s.top, s.height), v.hover);
    }
    // An installed extension: its own icon (the puzzle piece without one), then the row, its words after the icon.
    void ExtensionRow(const Slot& s, Motion::Time now) {
        constexpr float side = 24, room = side + 12; const float left = Layout::textLeft, cy = s.top + s.height / 2; const D2D1_RECT_F box{left, cy - side / 2, left + side, cy + side / 2};
        if (s.index >= 0 && s.index < static_cast<int>(extensions_.size())) {
            const auto& e = extensions_[static_cast<size_t>(s.index)];
            const auto image = e.icon.empty() || !hooks_.extensionIcon ? nullptr : hooks_.extensionIcon(e.icon, hwnd_, ExtensionIconReady);
            if (!pc_->DrawSiteImage(image, box, e.enabled ? 1.f : .5f, side)) pc_->Icon(L"ext", box, side, e.enabled ? 1.f : .5f);
        }
        Layout::textLeft = left + room; OpenRow(s, now); Layout::textLeft = left;
    }
    void MoreRow(const Slot& s, Motion::Time now) {
        RowFocus(Layout::Row(s.top, s.height), s.hit); const auto v = Interaction(s.hit, now);
        Label14(s.text, Layout::textLeft, LabelTop(s), Layout::Chevron(s.top).left - 8, Design::Text::label + (1 - Design::Text::label) * v.hover); Chevron(Layout::Chevron(s.top, s.height), v.hover, s.current ? 1.f : 0.f);
    }
    // ---- A choice among a few --------------------------------------------------------------------------------------------
    D2D1_RECT_F ChoiceBox(const Slot& s) const {
        if (s.stacked) return {Layout::textLeft, s.top + Layout::choiceTitle, Layout::slotRight, s.top + Layout::choiceTitle + Kit::segmentHeight};
        const auto it = choiceWidth_.find(s.hit); const float w = it == choiceWidth_.end() ? 0.f : it->second, y = s.top + (s.height - Kit::segmentHeight) / 2; return {Layout::slotRight - w, y, Layout::slotRight, y + Kit::segmentHeight};
    }
    D2D1_RECT_F OptionBox(const Slot& s, int k) const {
        const int n = static_cast<int>(s.options.size()); if (s.kind == Kind::Choice) return Kit::SegmentBox(ChoiceBox(s), n, k);
        const float left = s.side ? Layout::sideLeft : Layout::textLeft, right = s.side ? Layout::sideRight : Layout::slotRight, w = (right - left - Layout::tileGap * (n - 1)) / n, x = left + k * (w + Layout::tileGap), y = s.top + Layout::choiceTitle;
        return {x, y, x + w, y + Layout::tile};
    }
    void ChoiceRow(const Slot& s, Motion::Time now) {
        const auto box = ChoiceBox(s); const int n = static_cast<int>(s.options.size());
        if (s.stacked) { Label14(s.text, Layout::textLeft, s.top, Layout::slotRight, 1, true); for (size_t k = 0; k < s.lines.size(); ++k) Label13(s.lines[k], Layout::textLeft, box.bottom + Layout::choiceNote + k * Layout::descriptionLine, Layout::slotRight); }
        else { const float top = LabelTop(s); Label14(s.text, Layout::textLeft, top, box.left - 16); Lines(s, top, box.left - 16); }
        Kit::Segments(*pc_, box);
        if (AddsUp(s.hit)) { for (int k = 0; k < n; ++k) if (s.chosen >> k & 1) pc_->Round(Kit::SegmentBox(box, n, k), Design::Radius::control, Design::Surface::selected); }   // a plate each
        else if (s.index >= 0) {   // one plate: it glides from one to the other
            const float at = std::clamp(picks_[static_cast<size_t>(ChoiceNumber(s.hit))].Value(now), 0.f, static_cast<float>(n - 1)); const auto first = Kit::SegmentBox(box, n, 0); const float w = first.right - first.left;
            pc_->Round({first.left + at * w, first.top, first.right + at * w, first.bottom}, Design::Radius::control, Design::Surface::selected);
        }
        for (int k = 0; k < n; ++k) {
            const auto b = OptionBox(s, k); const auto state = StateOf(OptionHit(s.hit, k), now); const bool on = s.chosen >> k & 1;
            Kit::Centred(*pc_, s.options[static_cast<size_t>(k)], b, Design::Tone(1, on ? 1.f : Design::Text::label + (1 - Design::Text::label) * state.hover), false);
            if (state.focus) pc_->FocusRing(b, Design::Radius::control);
        }
    }
    void TilesRow(const Slot& s, Motion::Time now) {
        Label14(s.text, s.side ? Layout::sideLeft : Layout::textLeft, s.top, s.side ? Layout::sideRight : Layout::slotRight, 1, true);
        for (int k = 0; k < static_cast<int>(s.options.size()); ++k) {
            const auto b = OptionBox(s, k); const auto state = StateOf(OptionHit(s.hit, k), now);
            if (s.hit == DirectionHit) SettingsVisuals::LayoutTile(*pc_, b, k, k == s.index, state); else if (k < Design::Palette::themeCount) SettingsVisuals::ThemeTile(*pc_, b, Design::Palette::themes[k], k == s.index, state);
            Kit::Centred(*pc_, s.options[static_cast<size_t>(k)], {b.left - 4, b.bottom + 4, b.right + 4, b.bottom + 24}, Design::Tone(1, k == s.index ? 1.f : Design::Text::label), false, 13);
        }
    }
    void PreviewBox(const Slot& s) {
        const D2D1_RECT_F box{Layout::sideLeft, s.top, Layout::sideRight, s.top + Layout::previewHeight};
        if (!pc_->ImageCover(preview_, box, Design::Radius::field, true)) pc_->Round(box, Design::Radius::field, Design::Surface::field);
        pc_->Color(Design::Surface::pressed); pc_->StrokeCorners(box, Design::Radius::field, 1);
    }
    void KeysRow(const Slot& s, Motion::Time now) {
        const auto rows = ShortcutRows(); if (s.index < 0 || s.index >= static_cast<int>(rows.size())) return;
        RowFocus(Layout::Row(s.top, s.height), s.hit); const float left = SettingsVisuals::Caps(*pc_, rows[static_cast<size_t>(s.index)].shortcut->keys, Layout::slotRight, s.top + s.height / 2, Layout::split && LitRow() == s.index && keysLit_.Value(now) > .5f);
        Label14(s.text, Layout::textLeft, LabelTop(s), left - 12);
    }
    int LitRow() const { return IsShortcutRow(focus_) && keyboard_ ? focus_ - ShortcutBase : litRow_; }
    // Address field: the value (or its placeholder) in its well, a hint under it. While editing, a native EDIT sits on the
    // text and this paints the well around it.
    Design::Box FieldBox(const Slot& s) const { return {Layout::textLeft, s.top, Layout::slotRight, s.top + Layout::field}; }
    void FieldRow(const Slot& s, Motion::Time) {
        const bool editing = editing_ == s.hit, error = errors_[s.hit]; const auto box = FieldBox(s);
        Kit::Field(*pc_, R(box), editing, error); if (focus_ == s.hit && !editing) pc_->FocusRing(R(box), Design::Radius::field);
        if (!editing) { const std::wstring value = FieldValue(s.hit); Label14(value.empty() ? std::wstring(FieldTexts(s.hit).placeholder) : value, box.left + Kit::fieldPad, box.top + 7, box.right - Kit::fieldPad, value.empty() ? Design::Text::muted : 1); }
        const float hint = s.top + Layout::field + Layout::fieldHint; const auto lines = FieldLines(s.hit);
        if (error) pc_->ink = D2D1::ColorF(Design::Danger::r, Design::Danger::g, Design::Danger::b, 1);
        for (size_t k = 0; k < lines.size(); ++k) Label13(lines[k], Layout::textLeft, hint + k * Layout::descriptionLine, Layout::slotRight, error ? 1.f : Design::Text::secondary);
        pc_->ink = Design::Tone(1, 1);
    }
    // ---- The head: the sections, the search, its results ------------------------------------------------------------------
    static constexpr float searchText = 36;   // the glass, then the words
    Design::Box ClearBox() const { return {search_.right - 6 - 20, search_.top + 4, search_.right - 6, search_.bottom - 4}; }
    Design::Box ResultCard() const { const float w = std::min(Layout::resultWidth, Width() - 2 * Layout::margin), top = search_.bottom + Layout::resultGap; return {search_.right - w, top, search_.right, top + 8 + std::max<size_t>(1, results_.size()) * Layout::resultRow}; }
    void Head(Motion::Time now) {
        for (const auto& n : nav_) {
            const bool on = n.view == Section(); const int hit = SectionHit(n.view); const auto state = StateOf(hit, now);
            if (on) pc_->Round(R(n.box), Design::Radius::control, Design::Surface::selected); else if (state.hover > 0) { auto fill = Design::Tone(Design::Surface::raised); fill.a = state.hover; pc_->FillBox(R(n.box), Design::Radius::control, fill); }
            Kit::Centred(*pc_, Title(n.view), {n.box.left - 4, n.box.top, n.box.right + 4, n.box.bottom}, Design::Tone(1, on ? 1.f : Design::Text::label + (1 - Design::Text::label) * state.hover), false);
            if (state.focus) pc_->FocusRing(R(n.box), Design::Radius::control);
        }
        const bool editing = editing_ == SearchField; Kit::Field(*pc_, R(search_), editing);
        if (focus_ == SearchField && !editing) pc_->FocusRing(R(search_), Design::Radius::field);
        pc_->Icon(L"search", {search_.left + 10, search_.top + 7, search_.left + 28, search_.top + 25}, 18, editing || Searching() ? 1.f : .7f);
        if (!editing) Label14(query_.empty() ? std::wstring(FieldTexts(SearchField).placeholder) : query_, search_.left + searchText, search_.top + 6, (Searching() ? ClearBox().left : search_.right) - 6, query_.empty() ? Design::Text::muted : 1);
        if (Searching()) pc_->PathGlyph("fae:croix", R(ClearBox()), 14, Design::Tone(1, .66f + .34f * Interaction(SearchDismiss, now).hover));
    }
    void ResultCardPaint(Motion::Time now) {
        const auto card = ResultCard(); auto* t = pc_->RenderTarget();
        pc_->Round(R(card), Design::Radius::popup, Design::Surface::menu); pc_->Color(Design::Surface::pressed); pc_->StrokeCorners(R(card), Design::Radius::popup, 1);
        if (results_.empty()) { Label14(TRF(settings_search_no_result, BrowserSettings::TrimText(query_)), card.left + 16, card.top + (card.bottom - card.top - 20) / 2, card.right - 16, Design::Text::secondary); return; }
        for (size_t i = 0; i < results_.size(); ++i) {
            const auto& r = results_[i]; const int hit = ResultBase + static_cast<int>(i); const auto row = ResultBox(i); const auto state = StateOf(hit, now);
            Kit::RowPlate(*pc_, R(row), state); const int sw = SwitchIndex(r.entry->hit);
            const float right = row.right - 12 - (sw >= 0 ? Layout::switchWidth : 16) - 12, x = row.left + 12, y = row.top + 8;
            const std::wstring title = I18n::T(r.entry->title.id);
            if (r.at == std::wstring::npos) Label14(title, x, y, right, Design::Text::label);
            else {   // the words found in full ink
                const std::wstring a = title.substr(0, r.at), m = title.substr(r.at, r.length), b = title.substr(r.at + r.length); const float wa = pc_->TextWidth(a, 14), wm = pc_->TextWidth(m, 14, true);
                Label14(a, x, y, x + wa + 1, Design::Text::label); Label14(m, x + wa, y, std::min(right, x + wa + wm + 1), 1, true); if (x + wa + wm < right) Label14(b, x + wa + wm, y, right, Design::Text::label);
            }
            Label13(I18n::T(r.entry->path.id), x, y + 22, right);
            if (sw >= 0) Kit::Switch(*pc_, {row.right - 12 - Layout::switchWidth, row.top + (Layout::resultRow - Layout::switchHeight) / 2, row.right - 12, row.top + (Layout::resultRow + Layout::switchHeight) / 2}, Motion::Clamp(switches_[sw].Value(now)), {state.hover, 0});   // it works from here
            else Chevron({row.right - 28, row.top + (Layout::resultRow - 24) / 2, row.right - 12, row.top + (Layout::resultRow + 24) / 2}, state.hover);
        }
        (void)t;
    }
    Design::Box ResultBox(size_t i) const { const auto card = ResultCard(); return {card.left + 4, card.top + 4 + i * Layout::resultRow, card.right - 4, card.top + 4 + (i + 1) * Layout::resultRow}; }
    // ---- The rows of the sub-pages ----------------------------------------------------------------------------------------
    // « Enregistrer dans », its folder under it.
    void FolderRow(const Slot& s, Motion::Time now) {
        const auto v = Interaction(s.hit, now); RowFocus(Layout::Row(s.top, Layout::folderRow), s.hit); const auto box = Layout::Trailing(s.top, Layout::folderRow);
        Label14(TR(settings_save_in), Layout::textLeft, s.top + 10, box.left - 8);
        Label13(FolderText(hooks_.downloadFolder ? hooks_.downloadFolder() : (state_ ? state_->downloadFolder : L"")), Layout::textLeft, s.top + 32, box.left - 8);
        pc_->Icon(L"dossier", R(box), 20 * Motion::PressScale(v.press, Reduced()), .75f + .25f * v.hover);
    }
    // The ✕ that takes a row out (a site, an e-mail): on hover or focus.
    void RemoveButton(Design::Box box, int hit, float lit, float hover) {
        if (lit <= .001f) return; auto fill = Design::Tone(Design::Surface::hover + (Design::Surface::pressed - Design::Surface::hover) * hover); fill.a = lit; pc_->FillBox(R(box), Design::Radius::Of(8), fill);
        if (focus_ == hit) pc_->FocusRing(R(box), Design::Radius::Of(8)); pc_->PathGlyph("fae:croix", R(box), 14, Design::Tone(1, (.7f + .3f * hover) * lit));
    }
    // « site ··· 125 % » and its ✕.
    void ZoomRow(const Slot& s, Motion::Time now) {
        const int x = RowRemove(s.hit); const auto v = Interaction(s.hit, now), xv = Interaction(x, now); if (xv.hover > .001f) RowSurface(Layout::Row(s.top, s.height), x, now);
        RowFocus(Layout::Row(s.top, s.height), s.hit); const float lit = std::max({v.hover, xv.hover, focus_ == s.hit || focus_ == x ? 1.f : 0.f}); const auto box = Layout::EmailRemoveBox(s.top);
        const float right = lit > .001f ? box.left - 10 : Layout::slotRight, w = std::ceil(pc_->TextWidth(s.value, 14, false, true));
        Label14(s.text, Layout::textLeft, LabelTop(s), right - w - 12); pc_->Text(s.value, {right - w, s.top, right + 1, s.top + s.height}, 14, Design::Text::secondary, true); RemoveButton(box, x, lit, xv.hover);
    }
    // An e-mail kept for the forms and its ✕; `tall`: a title in place of the list.
    void EmailRow(const Slot& s, Motion::Time now) {
        if (s.tall) { if (s.lines.empty()) Label14(s.text, Layout::textLeft, s.top, Layout::slotRight); else for (size_t k = 0; k < s.lines.size(); ++k) Label14(s.lines[k], Layout::textLeft, s.top + k * 22, Layout::slotRight); return; }
        const int x = s.hit ? EmailRemoveBase + s.index : None; const auto v = Interaction(s.hit, now), xv = x ? Interaction(x, now) : Motion::InteractionVisual{}; if (xv.hover > .001f) RowSurface(Layout::Row(s.top, s.height), x, now);
        RowFocus(Layout::Row(s.top, s.height), s.hit); const float lit = x ? std::max({v.hover, xv.hover, focus_ == s.hit || focus_ == x ? 1.f : 0.f}) : 0.f;
        Label14(s.text, Layout::textLeft, s.top + (Layout::emailRow - 20) / 2, (lit > .001f ? Layout::EmailRemoveBox(s.top).left : Layout::slotRight) - 8); if (x) RemoveButton(Layout::EmailRemoveBox(s.top), x, lit, xv.hover);
    }
    // A site and, in words, what it may use.
    void SiteRow(const Slot& s, Motion::Time now) {
        RowFocus(Layout::Row(s.top, s.height), s.hit); const auto v = Interaction(s.hit, now); const auto chevron = Layout::Chevron(s.top, s.height);
        Label14(s.text, Layout::textLeft, s.top + 10, chevron.left - 8); Label13(s.value, Layout::textLeft, s.top + 32, chevron.left - 8); if (s.hit) Chevron(chevron, v.hover);
    }
    // A profile: its glyph in its ink, its name, a check on this window's.
    void ProfileRow(const Slot& s, Motion::Time now) {
        const auto v = Interaction(s.hit, now); RowFocus(Layout::Row(s.top, s.height), s.hit); const float cy = s.top + s.height / 2; const auto chevron = Layout::Chevron(s.top, s.height);
        if (s.path) pc_->PathGlyph(s.path, {Layout::textLeft, cy - 10, Layout::textLeft + 20, cy + 10}, 18, D2D1::ColorF(s.ink.r, s.ink.g, s.ink.b, 1));
        Label14(s.text, Layout::textLeft + 32, cy - 10, chevron.left - 36); if (s.current) pc_->Icon(L"check", {chevron.left - 28, cy - 10, chevron.left - 8, cy + 10}, 16, 1); Chevron(chevron, v.hover);
    }
    void Plate(Motion::Time now, float scroll) { const float y = plate_.Value(now) - scroll; pc_->Round(R(Layout::Row(y)), Design::Radius::control, Design::Surface::selected); pc_->Icon(L"check", R(Layout::Trailing(y)), 16, 1); }   // the engine chosen: one plate, it glides
    void DangerRow(const Slot& s, Motion::Time now) {
        const auto v = Interaction(s.hit, now); const auto row = Layout::Row(s.top, s.height); const D2D1_COLOR_F ink{Design::Danger::r, Design::Danger::g, Design::Danger::b, 1};
        if (!s.disabled && (v.hover > 0 || v.press > 0)) pc_->FillBox(R(row), Design::Radius::control, D2D1::ColorF(ink.r, ink.g, ink.b, Design::Danger::plate * (.7f * v.hover + .3f * v.press)));
        RowFocus(row, s.hit); pc_->ink = ink; Label14(s.text, Layout::textLeft, LabelTop(s), Layout::slotRight, s.disabled ? Design::Text::disabled : 1); pc_->ink = Design::Tone(1, 1);
    }
    Design::Box ButtonBox(const Slot& s) const { return {Layout::textLeft, s.top, Layout::textLeft + Kit::ButtonWidth(*pc_, s.text), s.top + Layout::cardButton}; }
    // Scroll edge fades (DIP): reach grows with the content hidden on that side, capped by Layout.
    static std::pair<float, float> FadeReach(float scroll, float max) {
        return {std::clamp(scroll, 0.f, Layout::topFade), std::clamp(max - scroll, 0.f, Layout::bottomFade)};
    }
    // One page of the stack, `x` DIP from its place while it comes in or goes.
    void PaintView(int depth, float x, float opacity, Motion::Time now) {
        auto* target = pc_->RenderTarget(); const View view = views_[depth]; if (opacity <= .002f) return; const auto slots = Slots(view, now);
        D2D1_MATRIX_3X2_F base; target->GetTransform(&base); target->SetTransform(D2D1::Matrix3x2F::Translation(x, 0) * base);
        const bool layered = opacity < .998f; if (layered) PushOpacity(opacity);
        if (!IsSection(view)) { IconButton(L"retour", Layout::BackButton(), Back, now); pc_->PanelTitle(view == View::Container ? ContainerTitle() : view == View::Site ? SiteTitle() : view == View::Profile ? editor_.Value().name : Title(view), R(Layout::Title())); }
        // Clip and fades share device-pixel-aligned edges (no unfaded sliver at 125/150 %).
        const float dip = target->GetSize().width / std::max(1.f, static_cast<float>(target->GetPixelSize().width));
        const float viewTop = std::ceil(Layout::clipTop / dip) * dip, viewBottom = Height(), scroll = scrolls_[depth].Value(now), max = MaxScroll(view, now, false); paintScroll_ = scroll;
        target->PushAxisAlignedClip(D2D1::RectF(0, viewTop, Layout::width, viewBottom), D2D1_ANTIALIAS_MODE_ALIASED);
        // The rows' plates, the hairlines between them (none beside a lit plate), then their contents.
        auto each = [&](auto draw) { for (const auto& s : slots) {
            if (s.top + s.height < viewTop || s.top > viewBottom || s.opacity <= .002f) continue;
            const bool clipped = s.clipTop > -1e5f, fading = s.opacity < .998f;
            if (clipped) target->PushAxisAlignedClip(D2D1::RectF(0, std::max(s.clipTop, viewTop), Layout::width, std::min(s.clipBottom, viewBottom)), D2D1_ANTIALIAS_MODE_ALIASED);
            if (fading) PushOpacity(s.opacity); draw(s); if (fading) target->PopLayer(); if (clipped) target->PopAxisAlignedClip();
        } };
        each([&](const Slot& s) { if (IsRow(s.kind) && s.kind != Kind::Danger) RowSurface(Layout::Row(s.top, s.height), s.disabled ? 0 : s.hit, now); if (s.rule) Hairline(s.top); });
        if (view == View::Engine) Plate(now, scroll);
        each([&](const Slot& s) { switch (s.kind) {
            case Kind::Label: Label14(s.text, Layout::textLeft, s.top, Layout::slotRight, 1, true); break;
            case Kind::Note: { const auto lines = s.lines.empty() ? Wrap(s.text, Layout::slotRight - Layout::textLeft) : s.lines; for (size_t k = 0; k < lines.size(); ++k) Label13(lines[k], Layout::textLeft, s.top + s.padTop + k * Layout::descriptionLine, Layout::slotRight, s.alpha); break; }
            case Kind::Engine: EngineRow(s, now); break; case Kind::Danger: DangerRow(s, now); break; case Kind::Switch: SwitchRow(s, now); break; case Kind::Folder: FolderRow(s, now); break;
            case Kind::Value: case Kind::Nav: if (IsExtensionRow(s.hit)) ExtensionRow(s, now); else OpenRow(s, now); break; case Kind::More: MoreRow(s, now); break; case Kind::Choice: ChoiceRow(s, now); break; case Kind::Tiles: TilesRow(s, now); break;
            case Kind::Preview: PreviewBox(s); break; case Kind::Keys: KeysRow(s, now); break;
            case Kind::Timeline: Label14(s.text, Layout::sideLeft, s.top, Layout::sideRight, 1, true); SettingsVisuals::SleepLine(*pc_, {Layout::sideLeft, s.top + 24, Layout::sideRight, s.top + s.height}, state_ ? state_->sleepMinutes : 0, dozers_); break;
            case Kind::Keyboard: { const auto rows = ShortcutRows(); const int lit = LitRow(); static const std::vector<const wchar_t*> none; SettingsVisuals::PaintKeyboard(*pc_, {Layout::sideLeft, s.top, Layout::sideRight, s.top + s.height}, keyboard_rows_, lit >= 0 && lit < static_cast<int>(rows.size()) ? rows[static_cast<size_t>(lit)].shortcut->keys : none, Motion::Clamp(keysLit_.Value(now))); break; }
            case Kind::SiteRow: SiteRow(s, now); break; case Kind::EmailRow: EmailRow(s, now); break; case Kind::ZoomRow: ZoomRow(s, now); break; case Kind::ProfileRow: ProfileRow(s, now); break;
            case Kind::Button: Kit::Button(*pc_, R(ButtonBox(s)), s.text, StateOf(s.hit, now)); break; case Kind::Field: FieldRow(s, now); break; case Kind::Editor: editor_.Paint(*pc_, {Layout::textLeft, s.top}); break;
        } });
        // Content dissolves at the bottom where more lies below; under the head it is cut on a hairline.
        const auto [topReach, bottomReach] = FadeReach(scroll, max);
        if (fade_ && bottomReach > 0) { fade_->SetStartPoint({0, viewBottom - bottomReach}); fade_->SetEndPoint({0, viewBottom}); target->FillRectangle(D2D1::RectF(0, viewBottom - bottomReach, Layout::width, viewBottom), fade_); }
        target->PopAxisAlignedClip();
        if (topReach > 0) { auto c = Design::Tone(Design::Surface::hover); c.a = topReach / Layout::topFade; pc_->SolidBrush()->SetColor(c); target->FillRectangle(D2D1::RectF(0, viewTop - dip, Layout::width, viewTop), pc_->SolidBrush()); }
        if (layered) target->PopLayer(); target->SetTransform(base);
    }
    void Paint(Motion::Time now) {
        auto* target = pc_->RenderTarget(); if (!target || !pc_->SolidBrush()) return; const float c = Design::Surface::panel;
        if (!fade_) {
            D2D1_GRADIENT_STOP stops[] = {{0, Design::Tone(c, 0)}, {1, Design::Tone(c, 1)}};
            if (FAILED(target->CreateGradientStopCollection(stops, 2, &stops_)) || FAILED(target->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({0, 0}, {0, 1}), stops_, &fade_))) { Drop(fade_); Drop(stops_); }
        }
        target->Clear(Design::Tone(c, 1)); pc_->keyboardModality = keyboard_;
        // A page opened by a section comes in over it: a short travel and a fade (Réduire les animations: at once).
        const float pos = page_.Value(now); const int lo = std::clamp(static_cast<int>(std::floor(pos)), 0, MaxDepth - 1), hi = std::min(MaxDepth - 1, lo + 1); const float t = pos - lo;
        const float dim = Searching() ? Layout::searchDim : 1.f, in = dim * Motion::Clamp(section_.Value(now));   // the results own the page while a query stands
        if (t < .001f || lo == hi) PaintView(lo, 0, in, now); else { PaintView(lo, 0, dim * Motion::Clamp(1 - 2 * t), now); PaintView(hi, 24 * (1 - t), dim * Motion::Clamp(2 * t - .5f), now); }
        PlaceFor(Current()); Head(now); if (Searching()) ResultCardPaint(now);
    }
    void PaintNow() {
        if (!pc_->RenderTarget()) pc_->Resize();
        auto* target = pc_->RenderTarget(); if (!target) return;
        target->BeginDraw(); target->SetTransform(D2D1::Matrix3x2F::Identity()); Paint(Motion::Now());
        if (target->EndDraw() == D2DERR_RECREATE_TARGET) { Drop(fade_); Drop(stops_); pc_->RecreateTarget(); }
    }

    // ---- Input -----------------------------------------------------------------
    int HitAt(float x, float y) const {
        auto in = [x, y](Design::Box b) { return x >= b.left && x < b.right && y >= b.top && y < b.bottom; };
        if (Searching()) {   // the results stand over everything; a click elsewhere leaves them
            if (in(ClearBox())) return SearchDismiss; if (in(search_)) return SearchField;
            for (size_t i = 0; i < results_.size(); ++i) if (in(ResultBox(i))) return ResultBase + static_cast<int>(i);
            if (in(ResultCard())) return None;
            for (const auto& n : nav_) if (in(n.box)) return SectionHit(n.view);
            return SearchDismiss;
        }
        for (const auto& n : nav_) if (in(n.box)) return SectionHit(n.view);
        if (in(search_)) return SearchField;
        if (page_.Moving(Motion::Now())) return None;
        const auto slots = Slots(Current(), Motion::Now());
        if (!IsSection(Current()) && in(Layout::BackButton())) return Back;
        if (y < Layout::clipTop) return None;
        for (const auto& s : slots) {
            if (!s.hit || s.opacity < .5f || s.disabled || y < s.clipTop || y >= s.clipBottom) continue;
            if (s.kind == Kind::Choice || s.kind == Kind::Tiles) { for (int k = 0; k < static_cast<int>(s.options.size()); ++k) { const auto b = OptionBox(s, k); if (in({b.left, b.top, b.right, b.bottom + (s.kind == Kind::Tiles ? Layout::tileName : 0)})) return OptionHit(s.hit, k); } continue; }
            if (s.kind == Kind::EmailRow && in(Layout::EmailRemoveBox(s.top))) return EmailRemoveBase + s.index;   // its ✕
            if (s.kind == Kind::ZoomRow && in(Layout::EmailRemoveBox(s.top))) return RowRemove(s.hit);
            if (s.kind == Kind::Button) { if (in(ButtonBox(s))) return s.hit; continue; }
            if (s.kind == Kind::Field) { if (in(FieldBox(s))) return s.hit; continue; }
            if (in(Layout::Row(s.top, s.height))) return s.hit;
        }
        return None;
    }
    // The stops of Tab. The sections are one, a choice is one: their arrows move inside.
    std::vector<int> FocusOrder() const {
        const View view = Current(); std::vector<int> order{IsSectionHit(focus_) ? focus_ : SectionHit(Section()), SearchField};
        if (Searching()) { for (size_t i = 0; i < results_.size(); ++i) order.push_back(ResultBase + static_cast<int>(i)); return order; }
        if (!IsSection(view)) order.push_back(Back);
        for (const auto& s : Slots(view, Motion::Now())) {
            if (!s.hit || s.opacity <= .5f || s.disabled) continue;
            if (s.kind == Kind::Choice || s.kind == Kind::Tiles) order.push_back(IsOption(focus_) && ChoiceOf(focus_) == s.hit ? focus_ : OptionHit(s.hit, std::max(0, s.index)));
            else order.push_back(s.hit);
        }
        return order;
    }
    void KeepFocus() { if (!focus_) return; const auto order = FocusOrder(); if (std::find(order.begin(), order.end(), focus_) == order.end()) focus_ = 0; }
    void Interact(int hover, int pressed) {
        hover_ = hover; pressed_ = pressed; const auto now = Motion::Now();
        motion_.SetInteraction(hover_, pressed_ == hover_ ? pressed_ : 0, now);
        for (int i = 0; i < SwitchCount; ++i)
            knobPress_[i].Set(pressed_ == SwitchHits[i] && hover_ == SwitchHits[i] ? 1.f : 0.f, now, Motion::Milliseconds(0), Reduced() ? Motion::Milliseconds(0) : Timing::press, Downloads::Curves::emphasized);
        if (IsShortcutRow(hover_)) Light(hover_ - ShortcutBase, now);
        Invalidate(); Schedule(now);
    }
    // The keyboard shows the shortcut under the pointer (or the focus): its keys light up.
    void Light(int row, Motion::Time now) { if (row == litRow_ && !(keyboard_ && IsShortcutRow(focus_))) return; litRow_ = row; keysLit_.Snap(0); keysLit_.Set(1, now, Motion::Milliseconds(0), Reduced() ? Motion::Milliseconds(0) : Timing::section, Downloads::Curves::emphasized); }
    void Repoint() {
        if (!hwnd_ || !visible_) return;
        POINT p; GetCursorPos(&p); ScreenToClient(hwnd_, &p); RECT client; GetClientRect(hwnd_, &client);
        const float s = 96.f / Dpi(); Interact(PtInRect(&client, p) ? HitAt(p.x * s, p.y * s) : 0, pressed_);
    }
    void Schedule(Motion::Time now) { if (hooks_.schedule) hooks_.schedule(now); }
    void ScrollTo(float target, Motion::Time now) {
        target = std::clamp(target, 0.f, MaxScroll(Current(), now, true));
        scrolls_[depth_].Set(target, now, Motion::Milliseconds(0), Reduced() ? Motion::Milliseconds(0) : Downloads::DrawerMotion::scroll);
    }
    void Reveal(int hit) {
        if (IsSectionHit(hit) || hit == SearchField || hit == Back || IsResult(hit)) return;
        const int row = IsOption(hit) ? ChoiceOf(hit) : hit; const auto now = Motion::Now(); const float scroll = scrolls_[depth_].Target();
        for (const auto& s : Slots(Current(), now, true)) {
            if (s.hit != row) continue;
            // Clear of the edge fades, so a focused row never sits half dissolved.
            const float top = Layout::viewTop + (scroll > 0 ? Layout::topFade / 2 : 0), bottom = Height() - Layout::bottomFade;
            if (s.top < top) ScrollTo(scroll - (top - s.top), now); else if (s.top + s.height > bottom) ScrollTo(scroll + (s.top + s.height - bottom), now);
            return;
        }
    }
    // Modal work (folder picker, confirmation, lists of choices): the page takes the keyboard back after it.
    template<class F> void Modal(F f) { f(); if (visible_) { Activated(); Changed(); } }
    // A value row's choices, right-aligned under it (screen pixels). The rows below make room for the list instead of
    // showing through around it; a list flipped above its row moves nothing.
    void MakeRoom(float room) {
        const auto now = Motion::Now();
        openRoom_.Set(std::max(0.f, room), now, Motion::Milliseconds(0), Reduced() ? Motion::Milliseconds(0) : Downloads::DrawerMotion::fold, Downloads::DrawerMotion::foldSpring);
        Invalidate(); Schedule(now);
    }
    int Choose(const std::vector<ContextMenu::Item>& items, int hit, bool keyboard) {
        if (!hooks_.choose) return 0;
        for (const auto& s : Slots(Current(), Motion::Now())) {
            if (s.hit != hit) continue;
            const auto row = Layout::Row(s.top, s.height);
            RECT r{Px(row.left), Px(row.top), Px(row.right), Px(row.bottom)}; MapWindowPoints(hwnd_, nullptr, reinterpret_cast<POINT*>(&r), 2);
            int chosen = 0; Modal([&] { chosen = hooks_.choose(items, r, keyboard, [&](const RECT& list) {
                listOpen_ = true; openHit_ = hit; if (list.top >= r.top + (r.bottom - r.top) / 2) MakeRoom((list.bottom - r.bottom) * 96.f / Dpi()); else MakeRoom(0);
            }); });
            listOpen_ = false; MakeRoom(0);
            return chosen;
        }
        return 0;
    }
    void Navigate(int depth, Motion::Time now) {
        depth = std::clamp(depth, 0, MaxDepth - 1);
        if (depth > depth_) scrolls_[depth].Snap(0);
        // Popping back lands keyboard focus on the row that pushed the view.
        const int from = depth_; const View left = views_[from]; depth_ = depth; motion_.ClearInteractions();
        if (editing_) Commit(false);
        if (left == View::Profile && depth < from) { editor_.Blur(); editor_.Hide(); }
        const int opener = left == View::Site ? SiteBase + std::max(0, site_) : left == View::Profile ? ProfileRowBase + std::max(0, profileIndex_) : left == View::Container ? ContainerRowBase + std::max(0, ContainerIndex()) : left == View::Engine ? OptionHit(CatEngine, static_cast<int>(std::size(QuickEngines))) : Opener(left);
        focus_ = depth < from && keyboard_ ? opener : 0; KeepFocus(); Relayout();
        if (uia_.Listening()) uia_.ChildrenChanged(DrawerKey);
        page_.Set(static_cast<float>(depth), now, Motion::Milliseconds(0), Reduced() ? Motion::Milliseconds(0) : Timing::page, Timing::pageSpring);
    }
    // What a page shows, read as it opens.
    void Load(View v) {
        switch (v) {
        case View::Main: RefreshProfiles(); defaultBrowser_ = hooks_.defaultBrowser ? hooks_.defaultBrowser() : -1; break;
        case View::Privacy: LoadSites(); LoadAdSites(); LoadZooms(); break;
        case View::Sites: LoadSites(); break; case View::AdSites: LoadAdSites(); break; case View::Zooms: LoadZooms(); break;
        case View::Passwords: case View::Emails: LoadEmails(); break;
        case View::Extensions: RefreshExtensions(); break; case View::Profiles: RefreshProfiles(); break;
        case View::Containers: RefreshContainers(); break;
        case View::Performance: memoryMb_ = hooks_.memory ? hooks_.memory() : 0; break;
        case View::Hermes: if (hooks_.hermes) hermes_ = hooks_.hermes(); break;
        case View::Tabs: dozers_ = hooks_.dozers ? hooks_.dozers() : std::vector<SettingsVisuals::Dozer>{}; break;
        case View::Shortcuts: keyboard_rows_ = SettingsVisuals::Keyboard(); litRow_ = 0; keysLit_.Snap(1); break;
        case View::Engine: plate_.Snap(EngineTop(SelectedIndex())); break;
        default: break;
        }
    }
    void Push(View v, Motion::Time now) {
        if (depth_ + 1 >= MaxDepth) return;
        views_[depth_ + 1] = v; leavingSite_.clear();   // a new page: never the removed site's copy
        Load(v); Navigate(depth_ + 1, now);
    }
    // Another section (or back to this one's first page): at once, its content fading in.
    void SetSection(View v, Motion::Time now) {
        if (!IsSection(v)) return; if (editing_) Commit(false); if (Searching()) ClearSearch();
        if (Section() == v && depth_ > 0) { Navigate(0, now); return; }
        editor_.Blur(); editor_.Hide(); const bool other = Section() != v; views_.fill(v); depth_ = 0; page_.Snap(0); for (auto& lane : scrolls_) lane.Snap(0);
        site_ = -1; leavingSite_.clear(); profileId_.clear(); motion_.ClearInteractions(); hover_ = pressed_ = 0; focus_ = IsSectionHit(focus_) ? SectionHit(v) : 0;   // the ring follows the section shown
        Load(v); Relayout(); more_.Snap(1);
        if (other) { if (Reduced() || !visible_) section_.Snap(1); else { section_.Snap(.35f); section_.Set(1, now, Motion::Milliseconds(0), Timing::section, Downloads::Curves::emphasized); } RefreshPreview(); }
        if (uia_.Listening()) uia_.ChildrenChanged(DrawerKey);
    }
    // To a page wherever it lives: its section, then what leads to it.
    void Go(View v, Motion::Time now) {
        if (Current() == v) { Load(v); return; }
        const View section = SectionOf(v); for (int d = depth_; d >= 0; --d) if (views_[d] == v) { Navigate(d, now); return; }
        if (Section() != section || depth_ > 0) { SetSection(section, now); if (depth_ > 0) { depth_ = 0; page_.Snap(0); Relayout(); } }
        if (v != section) { Push(v, now); if (!visible_) page_.Snap(static_cast<float>(depth_)); }
    }
    void OpenMore(Motion::Time now, bool open) {
        moreOpen_[static_cast<size_t>(Section())] = open; more_.Snap(open && !Reduced() ? 0.f : 1.f); more_.Set(1, now, Motion::Milliseconds(0), Reduced() ? Motion::Milliseconds(0) : Timing::section, Downloads::Curves::emphasized);
        if (!open) scrolls_[depth_].Snap(std::clamp(scrolls_[depth_].Target(), 0.f, MaxScroll(Current(), now, true)));
        if (uia_.Listening()) uia_.ChildrenChanged(DrawerKey);
    }
    // The picture beside the settings: asked again when they change or the page does; the last one asked for is the one kept.
    void RefreshPreview() {
        const unsigned ticket = ++previewTicket_; if (Section() != View::Display && Section() != View::Tabs) { SetPreview(nullptr); return; }
        PlaceFor(Section()); if (!visible_ || !hooks_.preview || !Layout::split || depth_ > 0) return;
        const float k = Dpi() / 96.f; const UINT w = static_cast<UINT>((Layout::sideRight - Layout::sideLeft) * k), h = static_cast<UINT>(Layout::previewHeight * k); if (!w || !h) return;
        hooks_.preview(w, h, [this, ticket](Hooks::Image image) { if (ticket == previewTicket_ && hwnd_ && visible_) { SetPreview(std::move(image)); Invalidate(); } });
    }
    void SetPreview(Hooks::Image image) { preview_ = std::move(image); std::vector<Hooks::Image> kept; if (preview_) kept.push_back(preview_); for (const auto& d : dozers_) if (d.image) kept.push_back(d.image); chrome_.SetFavicons(std::move(kept)); }
    // Search ---------------------------------------------------------------------------
    void SetQuery(std::wstring q) {
        query_ = std::move(q); results_ = Find();
        motion_.ClearInteractions(); if (IsResult(focus_)) focus_ = 0;
        Invalidate(); Schedule(Motion::Now());
    }
    // The rows a query can reach here: those this page has.
    std::vector<SearchResult> Find() const {
        Reach r; r.importData = static_cast<bool>(hooks_.importData); r.extensions = static_cast<bool>(hooks_.extensions); r.profiles = !profiles_.empty(); r.vault = hooks_.vaultInfo && hooks_.vaultInfo().first; r.emails = emailsShown_;
        r.defaultBrowser = defaultBrowser_ == 0; r.importPasswords = static_cast<bool>(hooks_.importPasswords); r.memory = static_cast<bool>(hooks_.openTasks); r.updates = !extensionsChecked_.empty(); r.faeUpdates = !faeUpdates_.checked.empty(); r.zooms = static_cast<bool>(hooks_.siteZooms); r.adSites = static_cast<bool>(hooks_.adSites); r.containers = static_cast<bool>(hooks_.containers);
        return SearchSettings(query_, r);
    }
    void ClearSearch() { if (edit_ && editing_ == SearchField) SetWindowTextW(edit_, L""); SetQuery(L""); }
    // A result: a switch turns where it is; anything else opens its section on the row (« Plus d'options » opened if it is there).
    void OpenResult(int index, bool keyboard) {
        if (index < 0 || index >= static_cast<int>(results_.size())) return;
        const auto& e = *results_[static_cast<size_t>(index)].entry; const auto now = Motion::Now();
        if (SwitchIndex(e.hit) >= 0) { Activate(e.hit, keyboard); return; }
        if (editing_) EndEdit(); ClearSearch(); Go(e.view, now);
        if (IsSectionHit(e.hit)) { focus_ = e.hit; keyboard_ = keyboard; }
        else {
            auto has = [&] { const auto slots = Slots(Current(), now, true); return std::any_of(slots.begin(), slots.end(), [&](const Slot& s) { return s.hit == e.hit; }); };
            if (!has()) OpenMore(now, true);
            const int choice = ChoiceNumber(e.hit); keyboard_ = true; focus_ = choice >= 0 && e.hit != EngineBase ? OptionHit(e.hit, std::max(0, state_ ? ChoiceIndex(e.hit, *state_) : 0)) : e.hit; KeepFocus(); Reveal(e.hit);
        }
        Repoint(); RefreshTips(); Invalidate(); Schedule(now);
    }
    void LoadSites() {
        if (!hooks_.loadSites) { sitesLoaded_ = true; return; }
        const unsigned ticket = ++loadTicket_; loadStart_ = Motion::Now();
        hooks_.loadSites([this, ticket](std::vector<BrowserSettings::Site> sites) {
            if (ticket != loadTicket_ || !hwnd_) return; // a newer load superseded this one
            sites_ = std::move(sites); sitesLoaded_ = true;
            if (sitesEnterPending_) { sitesEnterPending_ = false; sitesEntering_ = !sites_.empty(); sitesEnterAt_ = Motion::Now(); }   // « Annuler »: the rows come back
            if (Current() == View::Site && (site_ < 0 || site_ >= static_cast<int>(sites_.size()))) Navigate(depth_ - 1, Motion::Now());
            if (visible_) { KeepFocus(); RefreshTips(); Invalidate(); Schedule(Motion::Now()); }
        });
    }
    void Announce(const std::wstring& text) { announced_ = text; if (uia_.Listening()) uia_.Notify(DrawerKey, text.c_str(), L"Reglages"); }   // i18n-exempt: UIA activity id
    // ---- UI Automation: the whole page --------------------------------------------------------------------
    // The page (Pane), its sections (tabs), the search, « Retour »; Réglages › Profils: the profile list and the detail editor;
    // every other page: one node per row in reading order. Controls are keyed HitBase + hit, static text from TextBase.
    Accessibility::Bridge uia_;
    static constexpr long long DrawerKey = 1, ListKey = 2, EditorBase = 3000, HitBase = 10000, TextBase = 100000;
    static constexpr UINT UiaInvoke = WM_APP + 52, ExtensionIconReady = WM_APP + 53;
    long long FocusKey() const {
        if (focus_ == ProfileEditorHit) { const int f = editor_.Focus(); return f ? EditorBase + (f == ProfileEditor::Icons ? 100 + editor_.IconIndex() : f) : 0; }
        return focus_ ? HitBase + focus_ : 0;
    }
    void RaiseFocus() { if (uia_.Listening() && FocusKey()) uia_.Raise(FocusKey(), UIA_AutomationFocusChangedEventId); }
    RECT ScreenOf(Design::Box b) const {
        RECT w{}; GetWindowRect(hwnd_, &w); const float k = Dpi() / 96.f;
        return {w.left + static_cast<LONG>(b.left * k), w.top + static_cast<LONG>(b.top * k), w.left + static_cast<LONG>(b.right * k), w.top + static_cast<LONG>(b.bottom * k)};
    }
    std::vector<Accessibility::Node> UiaNodes() const {
        using Accessibility::Role;
        std::vector<Accessibility::Node> nodes; if (!hwnd_ || !visible_) return nodes;
        const View view = Current(); RECT win{}; GetWindowRect(hwnd_, &win);
        Accessibility::Node pane; pane.key = DrawerKey; pane.role = Role::Group; pane.focusable = false; pane.bounds = win; pane.automationId = L"SettingsPage";
        pane.name = view == View::Container ? ContainerTitle() : view == View::Profile ? editor_.Value().name : IsSection(view) ? std::wstring(TR(settings_title)) : std::wstring(Title(view)); nodes.push_back(pane);
        auto add = [&](int hit, Role role, const std::wstring& name, Design::Box box, const wchar_t* id) -> Accessibility::Node& { Accessibility::Node n; n.key = HitBase + hit; n.parent = DrawerKey; n.role = role; n.name = name; n.automationId = id; n.bounds = ScreenOf(box); nodes.push_back(n); return nodes.back(); };
        int i = 0; for (const auto& t : nav_) { auto& n = add(SectionHit(t.view), Role::TabItem, Title(t.view), t.box, L"SettingsSection"); n.selected = t.view == Section(); n.position = ++i; n.count = static_cast<int>(nav_.size()); }
        add(SearchField, Role::Edit, TR(settings_search_placeholder), search_, L"SettingsSearch").value = query_;
        if (Searching()) {
            for (size_t k = 0; k < results_.size(); ++k) { const auto& e = *results_[k].entry; auto& n = add(ResultBase + static_cast<int>(k), Role::Button, I18n::T(e.title.id), ResultBox(k), L"SettingsResult"); n.help = I18n::T(e.path.id); if (SwitchIndex(e.hit) >= 0) n.toggle = SwitchValue(e.hit) ? 2 : 1; }
            return nodes;
        }
        const auto now = Motion::Now();
        if (!IsSection(view)) { PlaceFor(view); add(Back, Role::Button, TR(common_back), Layout::BackButton(), L"SettingsBack").accelerator = TR(key_backspace); }
        if (view == View::Profiles) {
            Accessibility::Node list; list.key = ListKey; list.parent = DrawerKey; list.role = Role::List; list.name = TRP(settings_profiles_count, profiles_.size()); list.focusable = false; list.automationId = L"ProfileList"; list.bounds = win; nodes.push_back(list);
            for (const auto& sl : Slots(View::Profiles, now)) {
                if (sl.kind != Kind::ProfileRow) continue;
                auto& n = add(sl.hit, Role::ListItem, sl.current ? TRF(settings_profile_this_window, sl.text) : sl.text, Layout::Row(sl.top, sl.height), L"ProfileListItem"); n.parent = ListKey;
                n.selected = sl.current; n.position = sl.index + 1; n.count = static_cast<int>(profiles_.size()); n.help = TR(settings_profile_open_detail);
            }
            return nodes;
        }
        if (view == View::Profile) { auto ed = editor_.Nodes(EditorBase, DrawerKey, win); nodes.insert(nodes.end(), ed.begin(), ed.end()); }
        SlotNodes(nodes, view); return nodes;
    }
    static const wchar_t* AutomationId(int hit) {
        switch (hit) {
        case CatProfiles: return L"SettingsProfiles"; case ImportData: return L"SettingsImportData"; case ImportHtmlHit: return L"SettingsImportHtml"; case ExportBookmarksHit: return L"SettingsExportBookmarks"; case ImportPasswords: return L"SettingsImportPasswords"; case DefaultMake: return L"SettingsDefaultBrowser";
        case AboutVersion: return L"SettingsAbout"; case FaeCheckNow: return L"SettingsFaeCheck"; case FaeRestartHit: return L"SettingsFaeRestart"; case More: return L"SettingsMore"; case ProfileDelete: return L"ProfileDelete"; case ProfileClearData: return L"ProfileClearData"; case TasksHit: return L"SettingsTasks"; default: return L"";
        }
    }
    void SlotNodes(std::vector<Accessibility::Node>& out, View view) const {
        using Accessibility::Role; const auto slots = Slots(view, Motion::Now());
        auto add = [&](long long hitOrText, Role role, std::wstring name, Design::Box b) -> Accessibility::Node& {
            Accessibility::Node n; n.key = hitOrText >= TextBase ? hitOrText : HitBase + hitOrText; n.parent = DrawerKey; n.role = role; n.name = std::move(name); n.bounds = ScreenOf(b); out.push_back(std::move(n)); return out.back();
        };
        auto join = [](const std::vector<std::wstring>& lines) { std::wstring t; for (const auto& l : lines) t += (t.empty() ? L"" : L" ") + l; return t; };
        long long textKey = TextBase;
        const float top = Layout::clipTop, bottom = Height();
        for (const auto& s : slots) {
            if (s.opacity < .5f) continue;
            const auto box = Layout::Row(s.top, s.height); const bool offscreen = s.top + s.height <= top || s.top >= bottom;
            Accessibility::Node* n = nullptr;
            switch (s.kind) {
            case Kind::Label: case Kind::Note: n = &add(textKey++, Role::Text, s.text, box); n->focusable = false; break;
            case Kind::Timeline: n = &add(textKey++, Role::Text, s.text, {Layout::sideLeft, s.top, Layout::sideRight, s.top + s.height}); n->focusable = false; break;
            case Kind::Preview: case Kind::Keyboard: case Kind::Editor: break;   // pictures; the profiles' own nodes
            case Kind::ProfileRow: if (IsContainerRow(s.hit)) n = &add(s.hit, Role::Button, s.text, box); break;   // profiles have their own list
            case Kind::Field: n = &add(s.hit, Role::Edit, s.hit == CustomSearchField ? TR(settings_custom_search_name) : TR(settings_homepage_name), FieldBox(s)); n->value = FieldValue(s.hit); n->help = FieldMessage(s.hit); break;   // a displayed error is what is read (QC Réglages 8)
            case Kind::Engine: n = &add(s.hit, Role::Button, BrowserSettings::Info(static_cast<Engine>(s.index)).name, box); n->selected = s.index == SelectedIndex(); break;
            case Kind::Switch: { n = &add(s.hit, Role::Button, s.text, box); n->toggle = SwitchValue(s.hit) ? 2 : 1; const auto it = lines_.find(s.hit); n->help = s.hit == FocusModeHit && state_ ? std::wstring(FocusModeNote(state_->tabsPosition)) : s.lines.empty() && it != lines_.end() ? join(it->second) : join(s.lines); break; }   // what it does is always said
            case Kind::Choice: case Kind::Tiles: {   // a radio group: « Icône et nom, 1 sur 3, sélectionné »
                auto& list = add(textKey++, Role::List, s.text, box); list.focusable = false; list.help = join(s.lines); list.offscreen = offscreen; const long long key = list.key; const int count = static_cast<int>(s.options.size());
                for (int k = 0; k < count; ++k) { const auto b = OptionBox(s, k); auto& item = add(OptionHit(s.hit, k), Role::ListItem, s.options[static_cast<size_t>(k)], {b.left, b.top, b.right, b.bottom}); item.parent = key; item.selected = s.kind == Kind::Choice ? s.chosen >> k & 1 : k == s.index; if (AddsUp(s.hit)) item.toggle = item.selected ? 2 : 1; item.position = k + 1; item.count = count; item.offscreen = offscreen; item.focusable = k == std::max(0, s.index); }
                break;
            }
            case Kind::More: n = &add(s.hit, Role::Button, s.text, box); n->expand = s.current ? 2 : 1; break;
            case Kind::Keys: n = &add(s.hit, Role::Button, s.text, box); n->status = s.value; break;
            case Kind::Value: n = &add(s.hit, Role::Button, s.text, box); n->status = s.value; n->expand = 1; n->help = join(s.lines); break;
            case Kind::Nav: if (!s.hit) { n = &add(textKey++, Role::Text, s.text + (s.value.empty() ? L"" : L" : " + s.value) + (s.lines.empty() ? L"" : L" : " + join(s.lines)), box); n->focusable = false; break; }
                n = &add(s.hit, Role::Button, s.hit == CatProfiles ? TRF(settings_profiles_name, s.value) : s.text, box); if (s.hit == CatProfiles) n->help = TR(settings_profiles_help); else { n->status = s.value; n->help = s.hit == DefaultMake ? std::wstring(TR(settings_default_browser_help)) : join(s.lines); } n->enabled = !s.disabled; break;
            case Kind::Folder: n = &add(s.hit, Role::Button, TR(settings_save_in), box); n->help = hooks_.downloadFolder ? hooks_.downloadFolder() : L""; break;
            case Kind::SiteRow: if (!s.hit) break; n = &add(s.hit, Role::Button, s.text, box); n->help = s.value; break;
            case Kind::ZoomRow:   // « site, 125 % », the ✕ as its button (Suppr removes too)
                n = &add(s.hit, Role::Button, IsAdSite(s.hit) ? s.text : s.text + L", " + s.value, box); n->help = IsAdSite(s.hit) ? TR(settings_ad_sites_a11y) : TR(settings_site_zoom_a11y);
                n->offscreen = offscreen; n = &add(RowRemove(s.hit), Role::Button, TR(settings_email_remove), Layout::EmailRemoveBox(s.top)); n->help = s.text; n->focusable = false; break;
            case Kind::EmailRow:   // « adresse, 1 sur 4, Suppr pour retirer » (the value read as the name); the ✕ as its button
                if (s.tall) { n = &add(textKey++, Role::Text, s.text, box); n->focusable = false; break; }
                if (!s.hit) break;
                n = &add(s.hit, Role::Button, s.text, box); n->help = TRF(settings_email_a11y, std::to_wstring(s.index + 1), std::to_wstring(emails_.size()));
                n->offscreen = offscreen; n = &add(EmailRemoveBase + s.index, Role::Button, TR(settings_email_remove), Layout::EmailRemoveBox(s.top)); n->help = s.text; n->focusable = false; break;   // a removed row leaving is not read
            case Kind::Danger: n = &add(s.hit, Role::Button, s.text, box); n->enabled = n->focusable = !s.disabled; if (s.hit == ProfileDelete) n->help = TR(settings_profile_delete_note); break;
            case Kind::Button: n = &add(s.hit, Role::Button, s.text, ButtonBox(s)); break;
            }
            if (n) { n->offscreen = offscreen; if (s.hit && n->automationId.empty()) n->automationId = AutomationId(s.hit); }
        }
    }
    void AttachUia() {
        Accessibility::Host host; host.window = hwnd_;
        host.nodes = [this] { return UiaNodes(); };
        host.focused = [this]() -> long long { return visible_ ? FocusKey() : 0; };
        // Actions never run inside the provider call: they are posted back to the drawer.
        host.invoke = [this](long long key) { PostMessageW(hwnd_, UiaInvoke, 0, static_cast<LPARAM>(key)); };
        host.select = [this](long long key) { PostMessageW(hwnd_, UiaInvoke, 1, static_cast<LPARAM>(key)); };
        host.focus = [this](long long key) { PostMessageW(hwnd_, UiaInvoke, 2, static_cast<LPARAM>(key)); };
        host.toggle = [this](long long key) { PostMessageW(hwnd_, UiaInvoke, 0, static_cast<LPARAM>(key)); };            // switches
        host.expand = [this](long long key, bool) { PostMessageW(hwnd_, UiaInvoke, 0, static_cast<LPARAM>(key)); };   // value rows open their list
        host.setRange = [this](long long key, double v) { if (key > EditorBase && key < HitBase) { editor_.Accessible(EditorBase, key, 2, v); Invalidate(); } };
        host.setValue = [this](long long key, const std::wstring& v) { if (key > EditorBase && key < HitBase) { editor_.AccessibleValue(EditorBase, key, v); Invalidate(); } };
        uia_.Attach(std::move(host));
    }
    void UiaAction(int kind, long long key) {
        keyboard_ = true;
        if (key > EditorBase && key < HitBase) { focus_ = ProfileEditorHit; editor_.Accessible(EditorBase, key, kind == 1 ? 1 : 0, 0); Invalidate(); return; }
        if (key <= HitBase) return; const int hit = static_cast<int>(key - HitBase);
        if (kind == 2) { focus_ = hit; Reveal(hit); Interact(hover_, pressed_); return; }
        focus_ = hit; Activate(hit, true);
        if (!visible_) return;   // closed by the action: no focus event from a page that is gone
        if (uia_.Listening()) uia_.ChildrenChanged(DrawerKey); RaiseFocus();
    }
    // ---- Containers ----------------------------------------------------------------------
    int ContainerIndex() const { for (size_t i = 0; i < containers_.size(); ++i) if (containers_[i].id == containerId_) return static_cast<int>(i); return -1; }
    std::wstring ContainerTitle() const { const int i = ContainerIndex(); return i < 0 ? std::wstring(TR(settings_containers)) : containers_[static_cast<size_t>(i)].name; }
    void RefreshContainers() {
        containers_ = hooks_.containers ? hooks_.containers() : std::vector<ContainerItem>{};
        // The one shown is gone (deleted): back to the list.
        if (ContainerIndex() < 0 && DepthOf(View::Container) >= 0 && Current() == View::Container) Navigate(depth_ - 1, Motion::Now());
    }
    void ContainerAct(int id, ContainerAction action, int hit, bool keyboard) {
        if (!hooks_.containerAction) return;
        for (const auto& s : Slots(Current(), Motion::Now())) {
            if (s.hit != hit) continue;
            RECT r = ScreenOf(Layout::Row(s.top, s.height));
            Modal([&] { hooks_.containerAction(id, action, r, keyboard); });
            break;
        }
        ContainersChanged();
    }
    // ---- Profiles -----------------------------------------------------------------------
    void RefreshExtensions() { extensions_ = hooks_.extensions ? hooks_.extensions() : std::vector<ExtensionItem>{}; extensionsChecked_ = hooks_.extensionsChecked ? hooks_.extensionsChecked() : L""; faeUpdates_ = hooks_.faeUpdates ? hooks_.faeUpdates() : FaeUpdates{}; scripts_ = hooks_.scripts ? hooks_.scripts() : std::vector<ScriptItem>{}; }
    void RefreshProfiles() {
        profiles_ = hooks_.profiles ? hooks_.profiles() : std::vector<ProfileItem>{};
        profileIndex_ = -1; for (size_t i = 0; i < profiles_.size(); ++i) if (profiles_[i].id == profileId_) profileIndex_ = static_cast<int>(i);
        if (!profileId_.empty() && hooks_.profile && editor_.Focus() == ProfileEditor::None && !editor_.Dragging()) {
            if (profileIndex_ >= 0) editor_.SetValue(hooks_.profile(profileId_));
        }
        // The profile shown was deleted elsewhere: back to the list.
        if (profileIndex_ < 0 && !profileId_.empty() && DepthOf(View::Profile) >= 0 && Current() == View::Profile) { profileId_.clear(); editor_.Hide(); Navigate(depth_ - 1, Motion::Now()); }
    }
    void OpenProfile(int index) {
        if (index < 0 || index >= static_cast<int>(profiles_.size()) || !hooks_.profile) { profileIndex_ = -1; return; }
        profileIndex_ = index; profileId_ = profiles_[index].id; editor_.SetValue(hooks_.profile(profileId_));
    }
    D2D1_POINT_2F EditorOrigin() const {
        for (const auto& s : Slots(View::Profile, Motion::Now())) if (s.kind == Kind::Editor) return {Layout::textLeft, s.top};
        return {Layout::textLeft, Layout::viewTop};
    }
    // The editor's native edits sit on their painted fields only while the page is still and the block is in sight.
    void SyncEditor(Motion::Time now) {
        if (!visible_ || Current() != View::Profile || page_.Moving(now) || Searching()) { editor_.Hide(); return; }
        const auto o = EditorOrigin(); editor_.Place(o, Dpi() / 96.f, o.y >= Layout::clipTop && o.y + editor_.FieldsBottom() <= Height() + .5f);   // a colour code's error line below may be cut
    }
    void AttachEditor() {
        ProfileEditor::Editor::Hooks h;
        h.invalidate = [this] { Invalidate(); Schedule(Motion::Now()); };
        h.validateName = [this](const std::wstring& n) { return hooks_.validateProfileName ? hooks_.validateProfileName(n, profileId_) : Profiles::NameError::None; };
        h.changed = [this](const Profiles::Profile& p, ProfileEditor::Stop) {
            if (ProfilesReadOnly() || !hooks_.saveProfile) return;
            Profiles::NameError ne = Profiles::NameError::None;
            // Not written (the host's notice says why): the field shows what is saved, like the list (QC Réglages 10).
            if (!hooks_.saveProfile(p, &ne)) { if (ne != Profiles::NameError::None) editor_.ShowNameError(ne); else if (hooks_.profile && !editor_.Dragging()) editor_.SetValue(hooks_.profile(profileId_)); }
            profiles_ = hooks_.profiles ? hooks_.profiles() : profiles_; Invalidate();
        };
        h.announce = [this](const std::wstring& text) { Announce(text); };   // a refused name / colour code, once
        h.reduced = [this] { return Reduced(); };
        h.focusChanged = [this](ProfileEditor::Stop s) { if (s != ProfileEditor::None) { focus_ = ProfileEditorHit; Invalidate(); RaiseFocus(); } };
        h.tabOut = [this](int dir) {
            const auto order = FocusOrder(); auto it = std::find(order.begin(), order.end(), static_cast<int>(ProfileEditorHit)); if (it == order.end() || order.empty()) return;
            int index = static_cast<int>(it - order.begin()) + dir; index = (index + static_cast<int>(order.size())) % static_cast<int>(order.size());
            focus_ = order[index]; keyboard_ = true; if (hwnd_) SetFocus(hwnd_); Reveal(focus_); Interact(hover_, pressed_); RaiseFocus();
        };
        editor_.Attach(hwnd_, std::move(h), ProfileEditor::Style::Drawer);
    }
    // An option of a choice: applied at once, its plate gliding there.
    void Pick(int option, bool keyboard) {
        using namespace BrowserSettings; if (!state_) return;
        const int choice = ChoiceOf(option), k = OptionIndex(option); const auto now = Motion::Now(); auto changed = [&](Change c) { if (hooks_.changed) hooks_.changed(c); };
        (void)keyboard; if (!AddsUp(choice) && k == ChoiceIndex(choice, *state_) && !(choice == CatEngine && k == static_cast<int>(std::size(QuickEngines))) && !(choice == HomePageHit && homePending_)) return;
        switch (choice) {
        case CatEngine: if (k >= static_cast<int>(std::size(QuickEngines))) { Push(View::Engine, now); return; } state_->engine = QuickEngines[k]; customPending_ = false; changed(Change::Engine); break;
        case HomePageHit: {
            const auto page = static_cast<NewTabPage>(k);
            if (page == NewTabPage::Custom && HomepageUrl(state_->homepage).empty()) { homePending_ = true; SyncReveals(now); StartEdit(HomepageField); }   // its address first: the field opens
            else { homePending_ = false; if (page != state_->newTabPage) { state_->newTabPage = page; changed(Change::NewTabPage); } SyncReveals(now); }
            break;
        }
        case BookmarksBarHit: state_->bookmarksBar = static_cast<BrowserSettings::BookmarksBar>(k); changed(Change::BookmarksBar); break;
        case BookmarkFoldersHit: state_->bookmarkGrid = k == 1; changed(Change::BookmarksBar); break;
        case Zoom: state_->zoomPercent = ZoomChoices[k]; changed(Change::Zoom); break;
        case DirectionHit: SetLayout(*state_, k); changed(Change::UiDirection); break;
        case ColorThemeHit: state_->colorTheme = k; changed(Change::ColorTheme); break;
        case AddressWidthHit: state_->addressFullWidth = k == 1; changed(Change::AddressWidth); break;
        case PinSizeHit: state_->pinnedSize = k == 0 ? 32 : k == 2 ? 58 : 0; changed(Change::AddressWidth); break;   // same effect: the chrome is laid out again
        case SleepLookHit: { const int marks = SleepLook::Toggled(state_->sleepLook, k); if (marks == state_->sleepLook) return; state_->sleepLook = marks; } changed(Change::AddressWidth); break;   // same effect: the chrome is painted again
        case Sleep: state_->sleepMinutes = SleepChoices[k]; changed(Change::Sleep); break;
        case TabPositionHit: state_->tabPosition = static_cast<BrowserSettings::TabPosition>(k); changed(Change::TabPosition); break;
        case AutoplayHit: state_->autoplay = static_cast<BrowserSettings::Autoplay>(k); changed(Change::Autoplay); break;
        case Tracking: state_->tracking = static_cast<BrowserSettings::Tracking>(k); changed(Change::Tracking); break;
        case AdBlockerHit: state_->adBlocker = static_cast<AdBlocker>(k); changed(Change::AdBlock); break;
        case PresetHit: {   // a preset comes with its own thresholds; Plume remembers the one it replaces
            const auto p = static_cast<BrowserSettings::Performance>(k); const bool plume = state_->plume; state_->plume = p == BrowserSettings::Performance::Plume; if (!state_->plume) state_->smooth = p == BrowserSettings::Performance::Smooth;
            state_->keepTabs = state_->memoryBudget = -1; changed(Change::Performance); if (state_->plume != plume) changed(Change::Plume); break;
        }
        }
        SyncPicks(Motion::Now()); MeasureChoices(); RefreshPreview(); if (uia_.Listening()) uia_.ChildrenChanged(DrawerKey);
    }
    void SyncPicks(Motion::Time now, bool snap = false) {
        for (int i = 0; i < ChoiceCount; ++i) { const float at = static_cast<float>(std::max(0, ChoiceIndex(ChoiceHits[i], *state_))); if (snap || Reduced()) picks_[static_cast<size_t>(i)].Snap(at); else picks_[static_cast<size_t>(i)].Set(at, now, Motion::Milliseconds(0), Timing::select, Timing::selectSpring); }
    }
    void Activate(int hit, bool keyboard) {
        if (!state_) return;
        const auto now = Motion::Now(); using namespace BrowserSettings;
        if (IsSectionHit(hit)) SetSection(static_cast<View>(hit - SectionBase), now);
        else if (hit == Back) { Navigate(depth_ - 1, now); }
        else if (IsOption(hit)) Pick(hit, keyboard);
        else if (hit == More) OpenMore(now, !moreOpen_[static_cast<size_t>(Section())]);
        else if (IsEngine(hit)) {
            const auto engine = static_cast<Engine>(hit - EngineBase);
            // The custom engine needs its address first: unfold the field and edit it.
            if (engine == Engine::Custom && SearchTemplate(state_->customSearch).empty()) { customPending_ = true; SyncReveals(now); StartEdit(CustomSearchField); }
            else if (state_->engine != engine) {
                state_->engine = engine;
                plate_.Set(EngineTop(static_cast<int>(engine)), now, Motion::Milliseconds(0), Reduced() ? Motion::Milliseconds(0) : Timing::select, Timing::selectSpring);
                if (hooks_.changed) hooks_.changed(Change::Engine);
                if (engine != Engine::Custom) customPending_ = false;
                SyncReveals(now);
            }
        } else if (SwitchIndex(hit) >= 0) {
            { bool* value = SwitchField(hit); if (!value) return; *value = !*value; }
            switches_[SwitchIndex(hit)].Set(SwitchValue(hit) ? 1.f : 0.f, now, Motion::Milliseconds(0), Reduced() ? Motion::Milliseconds(0) : Timing::toggle, Timing::switchSpring);
            if (hooks_.changed) hooks_.changed(SwitchChange(hit));
            if (hit == ReduceMotion) SyncReducedMotion();
        } else if (hit == KeepTabsHit || hit == MemoryBudgetHit) {
            const bool tabs = hit == KeepTabsHit; int& value = tabs ? state_->keepTabs : state_->memoryBudget;
            const auto preset = PresetPlan(BrowserSettings::PerformanceOf(*state_)); const auto label = [&](int n) { return tabs ? KeepTabsLabel(n) : MemoryBudgetLabel(n); };
            std::vector<int> choices; if (tabs) choices.assign(std::begin(KeepTabsChoices), std::end(KeepTabsChoices)); else choices.assign(std::begin(MemoryBudgetChoices), std::end(MemoryBudgetChoices));
            std::vector<ContextMenu::Item> items;
            for (size_t i = 0; i < choices.size(); ++i) items.push_back(ContextMenu::Command(static_cast<int>(i) + 1, choices[i] < 0 ? TRF(perf_auto, label(tabs ? preset.live : preset.softMb)) : label(choices[i]), L"", true, value == choices[i]));
            const int chosen = Choose(items, hit, keyboard);
            if (chosen > 0 && choices[static_cast<size_t>(chosen) - 1] != value) { value = choices[static_cast<size_t>(chosen) - 1]; if (hooks_.changed) hooks_.changed(Change::Performance); }
        } else if (hit == LanguageHit && hooks_.saveLanguage) {
            // Two autonyms, the saved one checked; nothing switches now (applied at the next start).
            // The preference is browser-wide: another window may have saved it since this drawer read it. The
            // check mark shows what is on disk now, and an explicit choice is always written (atomically), even
            // when it equals what this drawer last saw: the file may have changed while the menu was open.
            const auto onDisk = [&] { return hooks_.savedLanguage ? hooks_.savedLanguage() : languageSaved_; };
            const auto before = languageSaved_; languageSaved_ = onDisk();
            std::vector<ContextMenu::Item> items;
            for (int i = 0; i < I18n::LocaleCount; ++i) { const auto l = static_cast<I18n::Locale>(i); items.push_back(ContextMenu::Command(i + 1, UiLanguage::Autonym(l), L"", true, languageSaved_ == l)); }
            const int chosen = Choose(items, hit, keyboard);
            bool changed = languageSaved_ != before;
            if (chosen > 0) {
                const auto want = static_cast<I18n::Locale>(chosen - 1);
                if (hooks_.saveLanguage(want)) { changed |= languageSaved_ != want || languageFailed_; languageSaved_ = want; languageFailed_ = false; }
                else { languageSaved_ = onDisk(); languageFailed_ = true; changed = true; Announce(TR(language_save_failed)); }   // never « saved » on failure: the value stays what is on disk; heard once (QC Réglages 8)
            }
            if (changed) { if (uia_.Listening()) uia_.ChildrenChanged(DrawerKey); Invalidate(); }
        } else if (IsField(hit)) { if (editing_ != hit) StartEdit(hit); return; }
        else if (hit == SearchDismiss) { if (editing_) EndEdit(); ClearSearch(); }
        else if (IsResult(hit)) { OpenResult(hit - ResultBase, keyboard); if (Searching()) results_ = Find(); }
        else if (hit == FaeCheckNow || hit == FaeRestartHit) { if (hooks_.faeUpdateCommand) hooks_.faeUpdateCommand(hit); }
        else if (hit == ExtStoreHit || hit == ExtUnpackedHit || hit == ExtCrxHit || hit == ExtCheckNow || hit == ThemeResetHit || hit == ThemeFileHit) { if (hooks_.extensionCommand) { const int what = hit; Modal([&] { hooks_.extensionCommand(what); }); } }
        else if (hit == ThemeHit) {
            const std::wstring name = hooks_.themeName ? hooks_.themeName() : L"";
            std::vector<ContextMenu::Item> items{ContextMenu::Command(ThemeNight, TR(theme_night_default), L"", true, name.empty())};
            if (!name.empty()) items.push_back(ContextMenu::Command(1, name, L"", false, true));
            items.push_back(ContextMenu::Command(ThemeStore, TR(theme_from_store))); items.push_back(ContextMenu::Command(ThemeCrx, TR(theme_from_crx)));
            const int chosen = Choose(items, hit, keyboard);
            if (chosen >= ThemeNight && hooks_.extensionCommand) Modal([&] { hooks_.extensionCommand(chosen); });
        }
        else if (IsExtensionRow(hit)) {
            const int i = hit - ExtensionRowBase; if (i >= static_cast<int>(extensions_.size()) || !hooks_.extensionAction) return;
            const auto& e = extensions_[i];
            std::vector<ContextMenu::Item> items{ContextMenu::Command(ExtToggle, e.enabled ? TR(extension_disable) : TR(extension_enable))};
            if (e.update == ExtensionUpdateState::Rights) items.insert(items.begin(), ContextMenu::Command(ExtRights, TR(extension_rights_see)));
            if (e.popup && e.enabled) items.push_back(ContextMenu::Command(ExtPopup, TR(extension_open_popup)));
            if (e.options && e.enabled) items.push_back(ContextMenu::Command(ExtOptions, TR(extension_options)));
            items.push_back(ContextMenu::Command(ExtPin, TR(extension_pin), L"", true, e.pinned));
            items.push_back(ContextMenu::Separator()); items.push_back(ContextMenu::Command(ExtRemove, TR(extension_remove)));
            const int chosen = Choose(items, hit, keyboard);
            if (chosen > 0) Modal([&] { hooks_.extensionAction(i, chosen); });
        }
        else if (IsScriptRow(hit)) {
            const int i = hit - ScriptRowBase; if (i >= static_cast<int>(scripts_.size()) || !hooks_.scriptAction) return;
            const int chosen = Choose({ContextMenu::Command(1, scripts_[static_cast<size_t>(i)].enabled ? TR(extension_disable) : TR(extension_enable)), ContextMenu::Separator(), ContextMenu::Command(2, TR(script_remove))}, hit, keyboard);
            if (chosen > 0) Modal([&] { hooks_.scriptAction(i, chosen == 2); });
        }
        else if (hit == TasksHit) { if (hooks_.openTasks) hooks_.openTasks(keyboard); }
        else if (IsShortcutRow(hit)) { Light(hit - ShortcutBase, now); }   // the keyboard shows it
        else if (hit == Permissions) Push(View::Sites, now);
        else if (hit == EmailsHit) Push(View::Emails, now);   // QC Réglages 3
        else if (hit == AdSitesHit) Push(View::AdSites, now);
        else if (IsAdSiteRemove(hit)) RemoveAdSite(hit - AdSiteRemoveBase);
        else if (hit == AdSiteAdd) SetAdSite(adSiteShown_, true);
        else if (hit == ZoomsHit) Push(View::Zooms, now);
        else if (IsZoomRemove(hit)) RemoveZoom(hit - ZoomRemoveBase);
        else if (IsEmailRemove(hit)) RemoveEmails({hit - EmailRemoveBase}, now);
        else if (hit == EmailsResetAll && !emails_.empty()) { std::vector<int> all; for (int i = 0; i < static_cast<int>(emails_.size()); ++i) all.push_back(i); RemoveEmails(all, now); }
        else if (IsSite(hit)) { site_ = hit - SiteBase; Push(View::Site, now); }
        else if (IsPermission(hit) && site_ >= 0 && site_ < static_cast<int>(sites_.size())) {
            auto& site = sites_[site_]; const int index = hit - PermissionBase;
            if (index < 0 || index >= static_cast<int>(site.permissions.size())) return;
            auto& perm = site.permissions[index];
            // The row's states (BrowserSettings::PermissionChoices): screen sharing without Autoriser, external apps
            // « Autorisées » / « Demander à chaque fois ».
            const auto choices = BrowserSettings::PermissionChoices(perm.kind);
            std::vector<ContextMenu::Item> items;
            for (std::size_t i = 0; i < choices.size(); ++i) { auto item = ContextMenu::Command(static_cast<int>(i) + 1, choices[i].label, L"", true, perm.state == choices[i].state); item.description = choices[i].note; items.push_back(item); }
            const int chosen = Choose(items, hit, keyboard);
            if (chosen > 0 && chosen <= static_cast<int>(choices.size()) && choices[static_cast<std::size_t>(chosen - 1)].state != perm.state) {
                perm.state = choices[static_cast<std::size_t>(chosen - 1)].state;
                if (hooks_.setPermission) hooks_.setPermission(site.origin, perm.kind, perm.state);
                LoadSites();
            }
        } else if (hit == ResetSite && site_ >= 0 && site_ < static_cast<int>(sites_.size())) {
            // QC Réglages 1: removed at once (never a camera left 10 more seconds), « Annuler » in the toast for 10 s.
            const std::wstring origin = sites_[site_].origin;
            if (hooks_.removePermissions) { StartRemoval(TRF(settings_permissions_removed_site, Host(origin))); hooks_.removePermissions(origin, 1); }
            else if (hooks_.resetSites) hooks_.resetSites(origin);
            leavingSite_.assign(1, sites_[site_]);   // its page still reads it while it slides away
            sites_.erase(sites_.begin() + site_);   // the list the view pops back to has lost it already (no jump when the reload lands)
            Navigate(depth_ - 1, now); LoadSites();
        } else if (hit == ResetAll && !sites_.empty()) {
            const std::size_t n = sites_.size();
            if (hooks_.removePermissions) {
                StartRemoval(TRP(settings_permissions_removed_count, n)); ghostSites_ = sites_;
                ghost_.Snap(1); ghost_.Set(0, now, Motion::Milliseconds(0), Reduced() ? Downloads::Reveal::fade : Downloads::Reveal::exit);
                hooks_.removePermissions(L"", n);
            } else if (hooks_.resetSites) hooks_.resetSites(L"");
            sites_.clear(); LoadSites();
        }
        else if (hit == CatProfiles) Push(View::Profiles, now);
        else if (IsProfileRow(hit)) { OpenProfile(hit - ProfileRowBase); if (profileIndex_ >= 0) Push(View::Profile, now); }
        else if (IsContainerRow(hit)) { const size_t i = static_cast<size_t>(hit - ContainerRowBase); if (i < containers_.size()) { containerId_ = containers_[i].id; Push(View::Container, now); } }
        else if (hit == ContainerAdd) ContainerAct(0, ContainerCreate, hit, keyboard);
        else if (hit >= ContainerNameHit && hit <= ContainerDelete) ContainerAct(containerId_, static_cast<ContainerAction>(ContainerRename + hit - ContainerNameHit), hit, keyboard);
        else if (hit == ProfileDelete) { if (hooks_.deleteProfile && !profileId_.empty() && !LastProfile() && !ProfilesReadOnly()) { const std::wstring id = profileId_; Modal([&] { hooks_.deleteProfile(id, keyboard); }); } }
        else if (hit == ProfileClearData) { if (hooks_.clearData) Modal([&] { hooks_.clearData(keyboard); }); }
        else if (hit == ProfileEditorHit) { editor_.SetFocusStop(ProfileEditor::Name, keyboard); }
        else if (hit == Folder) { if (hooks_.pickFolder) Modal([&] { hooks_.pickFolder(); }); }
        else if (hit == ClearData) { if (hooks_.clearData) Modal([&] { hooks_.clearData(keyboard); }); }
        else if (hit == ManagePasswords) { if (hooks_.managePasswords) Modal([&] { hooks_.managePasswords(keyboard); }); }
        else if (hit == HomeExtrasHit) { if (hooks_.homeExtras) hooks_.homeExtras(); }
        else if (hit == ImportData) { if (hooks_.importData) Modal([&] { hooks_.importData(keyboard); }); }
        else if (hit == ImportHtmlHit) { if (hooks_.importHtml) Modal([&] { hooks_.importHtml(keyboard); }); }
        else if (hit == ExportBookmarksHit) { if (hooks_.exportBookmarks) Modal([&] { hooks_.exportBookmarks(keyboard); }); }
        else if (hit == ImportPasswords) { if (hooks_.importPasswords) Modal([&] { hooks_.importPasswords(keyboard); }); }
        else if (hit == DefaultMake) { if (hooks_.setDefaultBrowser) hooks_.setDefaultBrowser(); }
        else if (hit == EmailsStartEmpty) { if (hooks_.emailsStartEmpty) hooks_.emailsStartEmpty(); LoadEmails(); if (uia_.Listening()) uia_.ChildrenChanged(DrawerKey); RefreshTips(); Changed(); }
        else if (hit == AboutVersion) { if (hooks_.about) { hooks_.about(keyboard); return; } }   // `keyboard`: for that window's focus ring
        SyncNotes(Motion::Now());   // a choice that brings or takes away a note folds its row
        Repoint(); RefreshTips(); Invalidate(); Schedule(Motion::Now());
    }
    // ---- Address fields -----------------------------------------------------------
    std::wstring FieldValue(int hit) const {
        if (hit == SearchField) return query_;
        const auto d = drafts_.find(hit); if (d != drafts_.end()) return d->second;
        if (!state_) return L"";
        return hit == CustomSearchField ? state_->customSearch : state_->homepage;
    }
    // What is read under a field: its error while one stands (the custom search's depends on what was typed), else its hint.
    std::wstring FieldMessage(int hit) const {
        const auto e = errors_.find(hit); const auto texts = FieldTexts(hit);
        if (e == errors_.end() || !e->second) return texts.hint;
        return hit == CustomSearchField ? CustomSearchError(FieldValue(hit)) : texts.error;
    }
    std::vector<std::wstring> FieldLines(int hit) const { return Wrap(FieldMessage(hit), Layout::slotRight - Layout::textLeft); }
    // The field's row follows its message's line count on the fold (reduced motion: at once).
    void SyncFieldLines(Motion::Time now, bool snap = false) {
        if (!pc_->RenderTarget()) pc_->Resize();
        const float c = static_cast<float>(std::max<size_t>(1, FieldLines(CustomSearchField).size())), h = static_cast<float>(std::max<size_t>(1, FieldLines(HomepageField).size()));
        if (snap || Reduced()) { customLines_.Snap(c); homeLines_.Snap(h); }
        else { customLines_.Set(c, now, Motion::Milliseconds(0), Downloads::DrawerMotion::fold, Downloads::DrawerMotion::foldSpring); homeLines_.Set(h, now, Motion::Milliseconds(0), Downloads::DrawerMotion::fold, Downloads::DrawerMotion::foldSpring); }
        Invalidate(); Schedule(now);
    }
    bool CustomVisible() const { return state_ && (state_->engine == Engine::Custom || customPending_); }
    bool HomeVisible() const { return state_ && (state_->newTabPage == BrowserSettings::NewTabPage::Custom || homePending_); }
    void SyncReveals(Motion::Time now, bool snap = false) {
        const auto d = snap || Reduced() ? Motion::Milliseconds(0) : Downloads::DrawerMotion::fold;
        if (snap) { customReveal_.Snap(CustomVisible() ? 1.f : 0.f); homeReveal_.Snap(HomeVisible() ? 1.f : 0.f); plate_.Snap(EngineTop(SelectedIndex())); return; }
        customReveal_.Set(CustomVisible() ? 1.f : 0.f, now, Motion::Milliseconds(0), d, Downloads::DrawerMotion::foldSpring);
        homeReveal_.Set(HomeVisible() ? 1.f : 0.f, now, Motion::Milliseconds(0), d, Downloads::DrawerMotion::foldSpring);
        plate_.Set(EngineTop(SelectedIndex()), now, Motion::Milliseconds(0), d, Downloads::DrawerMotion::foldSpring);
        Invalidate(); Schedule(now); // the lanes need frames even when no other motion runs
    }
    static LRESULT CALLBACK EditProc(HWND h, UINT msg, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR data) {
        auto* self = reinterpret_cast<Drawer*>(data);
        switch (msg) {
        case WM_GETDLGCODE: return DLGC_WANTALLKEYS | DefSubclassProc(h, msg, w, l);
        case WM_KEYDOWN:
            if (self->editing_ == SearchField) {
                // Enter opens the first result, Down walks into them, Escape clears then leaves.
                if (w == VK_RETURN) { if (!self->results_.empty()) self->OpenResult(0, true); return 0; }
                if (w == VK_DOWN && !self->results_.empty()) { self->keyboard_ = true; self->EndEdit(); self->focus_ = ResultBase; self->Invalidate(); return 0; }
                if (w == VK_ESCAPE) { if (GetWindowTextLengthW(h)) self->ClearSearch(); else self->EndEdit(); return 0; }
                if (w == VK_TAB) { self->keyboard_ = true; self->EndEdit(); return 0; }
                break;
            }
            if (w == VK_RETURN) { self->Commit(true); return 0; }
            if (w == VK_ESCAPE) { self->cancelEdit_ = true; self->EndEdit(); return 0; }
            if (w == VK_TAB) { self->Commit(false); return 0; }
            break;
        case WM_SETFOCUS: { const LRESULT r = DefSubclassProc(h, msg, w, l); self->ApplyCaret(); return r; }
        case WM_KILLFOCUS: if (self->editing_ && !self->cancelEdit_) self->Commit(false); break;
        case WM_CHAR: if (w == L'\r' || w == 27 || w == L'\t') return 0; [[fallthrough]];
        case WM_CUT: case WM_PASTE: case WM_CLEAR: case WM_UNDO: case EM_REPLACESEL: {
            // Placeholder and error follow the text as it is typed.
            const LRESULT r = DefSubclassProc(h, msg, w, l);
            if (self->editing_ == SearchField) { // live: results follow every keystroke
                const int n = GetWindowTextLengthW(h); std::wstring text(static_cast<size_t>(n) + 1, L'\0'); GetWindowTextW(h, text.data(), n + 1); text.resize(static_cast<size_t>(n));
                self->SetQuery(std::move(text));
            }
            if (self->errors_[self->editing_]) { self->errors_[self->editing_] = false; self->SyncFieldLines(Motion::Now()); self->Invalidate(); }
            return r;   // the field itself is recomposed by its EditBuffer (placeholder included): no repaint per keystroke
        }
        case WM_NCDESTROY: RemoveWindowSubclass(h, EditProc, 0); break;
        }
        return DefSubclassProc(h, msg, w, l);
    }
    COLORREF Gray(float amount) const { return Design::NativeGray(Tint(amount)); }
    float EditFill() const { return searchFill; }   // both wells are the same colour
    // The accent caret (#3E67FF at 90%), exact over the field's flat fill; danger while an address is invalid.
    void ApplyCaret() {
        if (!edit_) return;
        const bool error = editing_ != SearchField && errors_[editing_];
        const auto c = error ? Design::DangerRgb() : Design::Accent::Get();
        const COLORREF fill = Gray(EditFill());
        caret_.Apply(edit_, fill, NativeUI::AccentCaret::Mix(fill, RGB(std::lround(c.r * 255), std::lround(c.g * 255), std::lround(c.b * 255)), Design::Accent::caretOpacity), std::max(1, Px(1)), Px(18));
    }
    void StartEdit(int hit) {
        if (!hwnd_ || !state_) return;
        if (!edit_) {
            edit_ = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 1, 1, hwnd_, nullptr, reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(hwnd_, GWLP_HINSTANCE)), nullptr); NativeUI::SelectAllOnCtrlA(edit_);
            if (!edit_) return;
            SendMessageW(edit_, EM_SETLIMITTEXT, 2048, 0);
            SetWindowSubclass(edit_, EditProc, 0, reinterpret_cast<DWORD_PTR>(this));
            // No comctl32 v6 (no cue banner): the placeholder is drawn into the empty field's image, as when it rests.
            NativeUI::EditBuffer::Attach(edit_, [this](HWND h, HDC dc, const RECT& client) {
                if (GetWindowTextLengthW(h) != 0 || !editing_) return;
                RECT rc = client; const auto old = SelectObject(dc, editFont_); SetBkMode(dc, TRANSPARENT); SetTextColor(dc, Gray(.35f * .9f));
                DrawTextW(dc, FieldTexts(editing_).placeholder, -1, &rc, DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
                SelectObject(dc, old);
            });
        }
        const UINT dpi = GetDpiForWindow(hwnd_);
        if (!editFont_ || editDpi_ != dpi) {
            if (editFont_) DeleteObject(editFont_);
            editFont_ = CreateFontW(-Px(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Geist"); editDpi_ = dpi;
            SendMessageW(edit_, WM_SETFONT, reinterpret_cast<WPARAM>(editFont_), FALSE);
            SendMessageW(edit_, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0);
        }
        editing_ = hit; cancelEdit_ = false; focus_ = hit; keyboard_ = true;
        const std::wstring value = FieldValue(hit);
        SetWindowTextW(edit_, value.c_str());
        SendMessageW(edit_, EM_SETSEL, hit == SearchField ? value.size() : 0, -1); // a query resumes at its end
        editRect_ = {}; editShown_ = false; PlaceEdit(Motion::Now());
        SetFocus(edit_);
        Reveal(hit); Invalidate(); Schedule(Motion::Now());
    }
    // Lays the EDIT on the field's text line (follows scroll and the unfolding).
    void PlaceEdit(Motion::Time now) {
        if (!edit_ || !editing_) return;
        auto place = [&](Design::Box b, bool shown) {
            const RECT r{Px(b.left), Px(b.top), Px(b.right), Px(b.bottom)};
            if (EqualRect(&r, &editRect_) && shown == editShown_) return;   // moving it repaints: only when it changes
            editRect_ = r; editShown_ = shown; SetWindowPos(edit_, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE | (shown ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
        };
        if (editing_ == SearchField) { place({search_.left + searchText, search_.top + 6, ClearBox().left - 4, search_.top + 26}, true); return; }
        for (const auto& s : Slots(Current(), now)) {
            if (s.hit != editing_) continue;
            const auto b = FieldBox(s); const float top = b.top + 7, bottom = top + 20;
            place({b.left + Kit::fieldPad, top, b.right - Kit::fieldPad, bottom}, !page_.Moving(now) && !Searching() && top >= s.clipTop - .5f && bottom <= s.clipBottom + .5f && top >= Layout::clipTop && bottom <= Height()); return;
        }
        ShowWindow(edit_, SW_HIDE); editShown_ = false;
    }
    // Enter / Tab / focus loss: keep a valid address, flag an invalid one.
    void Commit(bool stay) {
        if (!editing_ || !state_) return;
        if (editing_ == SearchField) { EndEdit(); return; } // the query stays; nothing to validate
        const int hit = editing_; const auto now = Motion::Now(); using namespace BrowserSettings;
        const int n = GetWindowTextLengthW(edit_); std::wstring text(static_cast<size_t>(n) + 1, L'\0'); GetWindowTextW(edit_, text.data(), n + 1); text.resize(static_cast<size_t>(n));
        if (TrimText(text).empty()) { // emptied: drop a pending choice, keep the saved one
            drafts_.erase(hit); errors_[hit] = false;
            if (hit == CustomSearchField) customPending_ = false; else homePending_ = false;
            EndEdit(); SyncReveals(now); SyncFieldLines(now); return;
        }
        const std::wstring clean = hit == CustomSearchField ? SearchTemplate(text) : HomepageUrl(text);
        if (clean.empty()) {
            drafts_[hit] = text; errors_[hit] = true; SyncFieldLines(now);
            if (visible_) { Announce(FieldMessage(hit)); if (uia_.Listening()) uia_.ChildrenChanged(DrawerKey); }   // QC Réglages 8: heard once, then read as the field's help
            if (!stay) EndEdit(); else ApplyCaret(); Invalidate(); Schedule(now); return; }
        drafts_.erase(hit); errors_[hit] = false; SyncFieldLines(now);
        if (hit == CustomSearchField) {
            const bool changedText = clean != state_->customSearch; state_->customSearch = clean; customPending_ = false;
            if (changedText && hooks_.changed) hooks_.changed(Change::CustomSearch);
            if (state_->engine != Engine::Custom) { state_->engine = Engine::Custom; if (hooks_.changed) hooks_.changed(Change::Engine); }
        } else {
            const bool changedText = clean != state_->homepage; state_->homepage = clean; homePending_ = false;
            if (changedText && hooks_.changed) hooks_.changed(Change::Homepage);
            if (state_->newTabPage != NewTabPage::Custom) { state_->newTabPage = NewTabPage::Custom; if (hooks_.changed) hooks_.changed(Change::NewTabPage); }
        }
        EndEdit(); SyncReveals(now); SyncPicks(now);
    }
    void EndEdit() {
        if (!editing_) return;
        const int hit = editing_; editing_ = 0;
        if (cancelEdit_ && hit != SearchField) { drafts_.erase(hit); errors_[hit] = false; if (hit == CustomSearchField) customPending_ = false; else homePending_ = false; SyncReveals(Motion::Now()); SyncFieldLines(Motion::Now()); }
        cancelEdit_ = false;
        if (edit_) { ShowWindow(edit_, SW_HIDE); editShown_ = false; if (GetFocus() == edit_ && hwnd_) SetFocus(hwnd_); }
        focus_ = keyboard_ ? hit : 0; Invalidate(); Schedule(Motion::Now());
    }
    void RefreshTips() {
        if (!tip_) return;
        tip_.Clear();
        auto add = [&](UINT_PTR id, Design::Box b, std::wstring text) { tip_.Add(id, {Px(b.left), Px(b.top), Px(b.right), Px(b.bottom)}, std::move(text)); };
        const View view = Current(); const auto slots = Slots(view, Motion::Now()); if (!IsSection(view)) add(Back, Layout::BackButton(), TR(common_back));
        for (const auto& s : slots) {
            if (s.kind == Kind::Note && s.index == EmailsTroubleTip && !emailsTroubleTip_.empty()) add(EmailsTroubleTip, Layout::Row(s.top, s.height), emailsTroubleTip_);   // the raw detail, never in the text
            if (!s.hit || s.top < Layout::viewTop - 1 || s.top + s.height > Height()) continue;
            if (s.kind == Kind::ZoomRow) add(RowRemove(s.hit), Layout::EmailRemoveBox(s.top), TR(settings_email_remove));
            else if (s.kind == Kind::EmailRow) add(EmailRemoveBase + s.index, Layout::EmailRemoveBox(s.top), TR(settings_email_remove));
            else if (s.kind == Kind::Folder) add(Folder, Layout::Row(s.top, s.height), hooks_.downloadFolder ? hooks_.downloadFolder() : std::wstring(TR(settings_change_folder)));
        }
    }
    void Invalidate() { if (hwnd_ && visible_) InvalidateRect(hwnd_, nullptr, FALSE); }
    void Activated() { if (hwnd_ && visible_ && IsWindowVisible(hwnd_)) SetFocus(hwnd_); }
    void SyncReducedMotion() { motion_.SetReducedMotion(hooks_.reducedMotion ? hooks_.reducedMotion() : Motion::PreferredReducedMotion()); }

    // ---- Window ----------------------------------------------------------------
    // The page's place in the window, given by the host. Returns true when it moved.
    bool ApplyGeometry(bool force = false) {
        if (!hwnd_) return false; RECT r{}; if (hooks_.page) r = hooks_.page(); else GetClientRect(owner_, &r);
        if (!force && EqualRect(&r, &applied_)) return false; applied_ = r;
        { RECT o{}; GetClientRect(owner_, &o); if (o.right > 0 && o.bottom > 0) Layout::previewRatio = std::clamp(static_cast<float>(o.bottom) / o.right, .4f, .9f); }
        SetWindowPos(hwnd_, nullptr, r.left, r.top, std::max(1L, r.right - r.left), std::max(1L, r.bottom - r.top), SWP_NOACTIVATE | SWP_NOZORDER);
        const auto now = Motion::Now(); Relayout(); for (int d = 0; d <= depth_; ++d) scrolls_[d].Snap(std::clamp(scrolls_[d].Target(), 0.f, MaxScroll(views_[d], now, true)));
        PlaceFor(Current()); if (editing_) PlaceEdit(now); RefreshPreview(); RefreshTips(); Invalidate(); return true;
    }
    static LRESULT CALLBACK Proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
        auto* self = reinterpret_cast<Drawer*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (msg == WM_NCCREATE) { self = static_cast<Drawer*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams); SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self)); self->hwnd_ = h; }
        return self ? self->Handle(h, msg, w, l) : DefWindowProcW(h, msg, w, l);
    }
    LRESULT Handle(HWND h, UINT msg, WPARAM w, LPARAM l) {
        const float scale = 96.f / Dpi();
        switch (msg) {
        case WM_ERASEBKGND: return 1;
        case WM_GETOBJECT: { LRESULT r; if (uia_.OnGetObject(h, w, l, r)) return r; break; }
        case UiaInvoke: UiaAction(static_cast<int>(w), static_cast<long long>(l)); return 0;
        case WM_CTLCOLOREDIT: {
            { LRESULT r; if (editor_.CtlColor(reinterpret_cast<HWND>(l), reinterpret_cast<HDC>(w), r)) return r; }
            // The EDIT blends into the field: its exact fill, text at 90% white. One brush per fill.
            HDC dc = reinterpret_cast<HDC>(w); const COLORREF fill = Gray(EditFill());
            NativeUI::EditBuffer::Clip(reinterpret_cast<HWND>(l), dc);
            SetTextColor(dc, Gray(.9f)); SetBkColor(dc, fill);
            if (!editBrush_ || fill != editBrushColor_) { if (editBrush_) DeleteObject(editBrush_); editBrush_ = CreateSolidBrush(fill); editBrushColor_ = fill; }
            return reinterpret_cast<LRESULT>(editBrush_);
        }
        case ExtensionIconReady: Invalidate(); return 0;
        case WM_PAINT: { PAINTSTRUCT ps; BeginPaint(h, &ps); PaintNow(); EndPaint(h, &ps); NativeUI::EditBuffer::Flush(edit_); editor_.Flush(); return 0; }
        case WM_SIZE: pc_->Resize(); Invalidate(); return 0;
        case WM_MOUSEACTIVATE: return MA_ACTIVATE;
        case WM_SETFOCUS: Invalidate(); return 0;
        case WM_MOUSEMOVE: {
            if (!tracking_) { TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, h, 0}; TrackMouseEvent(&track); tracking_ = true; }
            if (Current() == View::Profile) { const auto o = EditorOrigin(); if (editor_.Dragging()) { editor_.PointerMove(GET_X_LPARAM(l) * scale - o.x, GET_Y_LPARAM(l) * scale - o.y); return 0; } editor_.PointerMove(GET_X_LPARAM(l) * scale - o.x, GET_Y_LPARAM(l) * scale - o.y); }
            const int hit = HitAt(GET_X_LPARAM(l) * scale, GET_Y_LPARAM(l) * scale);
            if (hit != hover_) Interact(hit, pressed_);
            return 0;
        }
        case WM_MOUSELEAVE: tracking_ = false; editor_.PointerLeave(); Interact(0, 0); return 0;
        case WM_LBUTTONDOWN: {
            if (Current() == View::Profile && !page_.Moving(Motion::Now())) {
                const auto o = EditorOrigin(); keyboard_ = false;
                if (editor_.PointerDown(GET_X_LPARAM(l) * scale - o.x, GET_Y_LPARAM(l) * scale - o.y)) { if (editor_.Dragging()) SetCapture(h); focus_ = ProfileEditorHit; Invalidate(); return 0; }
                if (editor_.Focus()) editor_.Blur();
            }
            const int hit = HitAt(GET_X_LPARAM(l) * scale, GET_Y_LPARAM(l) * scale); keyboard_ = false; if (editing_ && hit != editing_) Commit(false); if (hit) { SetCapture(h); Interact(hit, hit); } return 0; }
        case WM_LBUTTONUP: {
            if (editor_.Dragging()) { editor_.PointerUp(); if (GetCapture() == h) ReleaseCapture(); return 0; }
            const int hit = HitAt(GET_X_LPARAM(l) * scale, GET_Y_LPARAM(l) * scale), was = pressed_;
            if (GetCapture() == h) ReleaseCapture();
            Interact(hit, 0); if (was && was == hit) Activate(hit, false);
            return 0;
        }
        case WM_XBUTTONUP: if (GET_XBUTTON_WPARAM(w) == XBUTTON1 && depth_ > 0) { Navigate(depth_ - 1, Motion::Now()); Repoint(); RefreshTips(); Schedule(Motion::Now()); } return TRUE;
        case WM_CAPTURECHANGED: if (pressed_) Interact(hover_, 0); return 0;
        case WM_MOUSEWHEEL: { const auto now = Motion::Now(); if (Searching()) return 0; PlaceFor(Current()); ScrollTo(scrolls_[depth_].Target() - GET_WHEEL_DELTA_WPARAM(w) / 120.f * Layout::pitch * 1.5f, now); Repoint(); Schedule(now); return 0; }
        case WM_KEYDOWN: {
            if (focus_ == ProfileEditorHit && Current() == View::Profile && w != VK_ESCAPE && w != VK_BACK && editor_.Key(w)) { keyboard_ = true; Invalidate(); return 0; }
            if (w == VK_DELETE && IsAdSite(focus_) && Current() == View::AdSites) { keyboard_ = true; RemoveAdSite(focus_ - AdSiteBase); return 0; }
            if (w == VK_DELETE && IsZoom(focus_) && Current() == View::Zooms) { keyboard_ = true; RemoveZoom(focus_ - ZoomBase); return 0; }   // Suppr = Retirer
            if (w == VK_DELETE && IsEmail(focus_) && Current() == View::Emails) { keyboard_ = true; RemoveEmails({focus_ - EmailBase}, Motion::Now()); return 0; }   // QC Réglages 3: Suppr = Retirer
            if (w == 'Z' && GetKeyState(VK_CONTROL) < 0 && emailsUndoPending_ && Current() == View::Emails && hooks_.undoEmails) { keyboard_ = true; hooks_.undoEmails(); return 0; }
            if (w == 'Z' && GetKeyState(VK_CONTROL) < 0 && removalPending_ && hooks_.undoPermissions) { keyboard_ = true; hooks_.undoPermissions(); return 0; }   // QC Réglages 1: = « Annuler »
            if (w == VK_F6 && GetKeyState(VK_CONTROL) >= 0 && (removalPending_ || Current() == View::Emails) && hooks_.focusToast && hooks_.focusToast()) return 0;   // to the toast's « Annuler » / « Réessayer » (the host says whether one of ours is up)
            // Échap leaves what is on top: the results, the page a section opened, then the settings.
            if (w == VK_ESCAPE && Searching()) { keyboard_ = true; ClearSearch(); Interact(hover_, pressed_); return 0; }
            if ((w == VK_ESCAPE || w == VK_BACK || (w == VK_LEFT && GetKeyState(VK_MENU) < 0)) && depth_ > 0) { keyboard_ = true; Navigate(depth_ - 1, Motion::Now()); Interact(hover_, pressed_); RefreshTips(); return 0; }
            if (w == VK_ESCAPE) { if (hooks_.leave) hooks_.leave(); return 0; }
            if (w == VK_TAB || w == VK_DOWN || w == VK_UP) {
                keyboard_ = true; const auto order = FocusOrder();
                const bool back = w == VK_UP || (w == VK_TAB && GetKeyState(VK_SHIFT) < 0);
                auto it = std::find(order.begin(), order.end(), focus_);
                int index = it == order.end() ? (back ? static_cast<int>(order.size()) - 1 : 0) : static_cast<int>(it - order.begin()) + (back ? -1 : 1);
                index = (index + static_cast<int>(order.size())) % static_cast<int>(order.size());
                focus_ = order[index]; Reveal(focus_); RaiseFocus();
                if (focus_ == ProfileEditorHit) editor_.SetFocusStop(back ? ProfileEditor::Hex : ProfileEditor::Name, true);
                Interact(hover_, pressed_); return 0;
            }
            if ((w == VK_LEFT || w == VK_RIGHT) && IsSectionHit(focus_)) {   // the sections, the options: the arrows move the focus, Entrée / Espace choose
                keyboard_ = true; int at = 0; for (size_t i = 0; i < nav_.size(); ++i) if (SectionHit(nav_[i].view) == focus_) at = static_cast<int>(i);
                focus_ = SectionHit(nav_[static_cast<size_t>(std::clamp(at + (w == VK_RIGHT ? 1 : -1), 0, static_cast<int>(nav_.size()) - 1))].view); RaiseFocus(); Interact(hover_, pressed_); return 0; }
            if ((w == VK_LEFT || w == VK_RIGHT) && IsOption(focus_)) {
                keyboard_ = true; const int choice = ChoiceOf(focus_), n = static_cast<int>(ChoiceOptions(choice).size()); focus_ = OptionHit(choice, std::clamp(OptionIndex(focus_) + (w == VK_RIGHT ? 1 : -1), 0, n - 1)); RaiseFocus(); Interact(hover_, pressed_); return 0; }
            if (w == VK_PRIOR || w == VK_NEXT || w == VK_HOME || w == VK_END) { const auto now = Motion::Now(); const float page = Height() - Layout::viewTop - Layout::pitch; ScrollTo(w == VK_HOME ? 0 : w == VK_END ? 1e6f : scrolls_[depth_].Target() + (w == VK_NEXT ? page : -page), now); Schedule(now); Invalidate(); return 0; }
            if ((w == VK_RETURN || w == VK_SPACE) && focus_) { keyboard_ = true; Activate(focus_, true); return 0; }
            if ((w == 'F' && GetKeyState(VK_CONTROL) < 0) || w == VK_F3) { Search(); return 0; }
            return 0;
        }
        }
        return DefWindowProcW(h, msg, w, l);
    }
public:
    Drawer() { openRoom_.Snap(0); page_.Snap(0); section_.Snap(1); more_.Snap(1); keysLit_.Snap(1); customReveal_.Snap(0); homeReveal_.Snap(0); customLines_.Snap(1); homeLines_.Snap(1); }
    // Tests: the navigation stack, the laid-out rows, the Tab order, hit testing, the UIA tree.
    View CurrentViewForTest() const { return Current(); }
    void ActivateForTest(int hit, bool keyboard) { Activate(hit, keyboard); }   // as a click (false) or Entrée / Espace / UIA (true)
    int DepthForTest() const { return depth_; }
    float PageForTest(Motion::Time now) const { return page_.Value(now); }
    bool PageMovingForTest(Motion::Time now) const { return page_.Moving(now); }
    std::wstring SitePageTitleForTest() const { return SiteTitle(); }
    std::vector<Slot> SitePageSlotsForTest() const { return Slots(View::Site, Motion::Now()); }
    static std::pair<float, float> FadeReachForTest(float scroll, float max) { return FadeReach(scroll, max); }
    bool SitesNoteForTest(Motion::Time now) const { return !sitesLoaded_ && !LoadQuiet(now); }   // « Chargement… » drawn
    std::vector<Slot> SlotsForTest() const { return Slots(Current(), Motion::Now(), true); }
    std::vector<int> FocusOrderForTest() const { return FocusOrder(); }
    int HitForTest(float x, float y) const { return HitAt(x, y); }
    int FocusForTest() const { return focus_; }
    void KeyForTest(WPARAM key) { if (hwnd_) Handle(hwnd_, WM_KEYDOWN, key, 0); }
    std::vector<Accessibility::Node> AccessibleNodesForTest() const { return UiaNodes(); }
    static constexpr long long UiaKey(int hit) { return HitBase + hit; }   // a control's UIA key
    TrailingSpan TrailingForTest(const Slot& s) const { return Trailing(s); }
    D2D1_RECT_F OptionForTest(const Slot& s, int k) const { return OptionBox(s, k); }
    std::vector<NavBox> HeadForTest() const { return nav_; }
    Design::Box SearchForTest() const { return search_; }
    float TextWidthForTest(const std::wstring& text, float size, bool medium = false) const { return pc_->TextWidth(text, size, medium); }
    void SettleForTest() {
        page_.Snap(page_.Target()); section_.Snap(1); more_.Snap(1); keysLit_.Snap(1); for (auto& l : scrolls_) l.Snap(l.Target()); for (auto& l : picks_) l.Snap(l.Target()); plate_.Snap(plate_.Target()); openRoom_.Snap(openRoom_.Target());
        for (int i = 0; i < SwitchCount; ++i) { switches_[i].Snap(switches_[i].Target()); knobPress_[i].Snap(0); } customReveal_.Snap(customReveal_.Target()); homeReveal_.Snap(homeReveal_.Target()); customLines_.Snap(customLines_.Target()); homeLines_.Snap(homeLines_.Target()); for (auto& [hit, n] : noteLanes_) { n.h.Snap(n.h.Target()); n.a.Snap(n.a.Target()); }
        removedFade_.Snap(removedFade_.Target()); ghost_.Snap(ghost_.Target()); ghostSites_.clear(); sitesEntering_ = false; emailsLeaveA_.Snap(0); emailsLeaveH_.Snap(0); emailsLeaving_.clear(); if (Current() != View::Site) leavingSite_.clear();
    }
    void ScrollForTest(float y) { scrolls_[depth_].Snap(std::clamp(y, 0.f, MaxScroll(Current(), Motion::Now(), true))); }
    void HoverForTest(int hit) { Interact(hit, 0); }
    void FocusForTest(int hit, bool keyboard) { focus_ = hit; keyboard_ = keyboard; Invalidate(); }
    float HeightForTest() const { return Height(); }
    void SizeForTest(float w, float h) { widthOverride_ = w; heightOverride_ = h; measured_ = 0; Relayout(); }   // the page at that size (DIP), whatever its window's
    void OpenWithoutWindowForTest() { visible_ = true; Relayout(); }   // the UIA tree as when open; the window stays hidden (windowless tests)
    std::pair<RECT, std::wstring> TipForTest(int hit) { RefreshTips(); const auto* t = tip_.ToolForTest(static_cast<UINT_PTR>(hit)); return t ? std::make_pair(t->rect, t->text) : std::make_pair(RECT{}, std::wstring()); }
    // Paints the page as it stands into a PNG (offscreen Direct2D: works on a locked desktop).
    bool RenderForTest(const std::wstring& png, UINT dpi, float width, float height, const std::wstring& root) {
        Chrome off; if (FAILED(off.InitOffscreen(root, dpi, width, height))) return false;
        off.SetMotion(&motion_); off.textCacheLimit = 384;
        auto* keepFade = fade_; auto* keepStops = stops_; fade_ = nullptr; stops_ = nullptr; pc_ = &off; SizeForTest(width, height);
        off.RenderTarget()->BeginDraw(); Paint(Motion::Now()); const HRESULT drawn = off.RenderTarget()->EndDraw();
        const bool ok = SUCCEEDED(drawn) && SUCCEEDED(off.SavePng(png.c_str()));
        Drop(fade_); Drop(stops_); fade_ = keepFade; stops_ = keepStops; pc_ = &chrome_; widthOverride_ = heightOverride_ = 0; measured_ = 0; off.Dispose(); Relayout();
        return ok;
    }
    ~Drawer() { Dispose(); }
    bool Create(HINSTANCE instance, HWND owner, const std::wstring& root, BrowserSettings::State* state, Hooks hooks) {
        owner_ = owner; state_ = state; hooks_ = std::move(hooks);
        if (state_) { launchAutoplay_ = state_->autoplay; launchCookies_ = state_->blockThirdPartyCookies; launchGrayscale_ = state_->grayscaleText; } // engine flags in effect for this run
        motion_.EnablePolish(); pc_->SetMotion(&motion_); pc_->textCacheLimit = 384;
        WNDCLASSW wc{}; wc.lpfnWndProc = Proc; wc.hInstance = instance; wc.hCursor = LoadCursor(nullptr, IDC_ARROW); wc.lpszClassName = L"FaeSettingsDrawer";
        RegisterClassW(&wc);
        CreateWindowExW(0, wc.lpszClassName, TR(settings_title), WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, 1, 1 /* hidden: no backing store until it is shown */, owner, nullptr, instance, this);
        if (!hwnd_) return false;
        tip_.Create(instance, hwnd_, root); AttachEditor(); AttachUia();
        return SUCCEEDED(chrome_.Init(hwnd_, root));
    }
    // Release Direct2D/WIC before CoUninitialize; the owner destroys the window.
    void Dispose() {
        // The window may outlive this object (a scope's end, the owner destroying it later): its messages
        // then go to DefWindowProc, never to freed memory.
        if (hwnd_) SetWindowLongPtrW(hwnd_, GWLP_USERDATA, 0);
        if (editFont_) { DeleteObject(editFont_); editFont_ = nullptr; }
        if (editBrush_) { DeleteObject(editBrush_); editBrush_ = nullptr; }
        edit_ = nullptr; editing_ = 0; uia_.Detach(); editor_.Detach();
        ++previewTicket_; preview_.reset(); dozers_.clear(); Drop(fade_); Drop(stops_); chrome_.Dispose(); tip_.Dispose(); hwnd_ = nullptr; visible_ = false; }
    HWND Window() const { return hwnd_; }
    HWND EditForTest() const { return edit_; }   // the field being edited (search, address fields)
    UINT RenderDpiForTest() const { return chrome_.dpi; }   // the DPI the page is drawn at (tests/ui/address_popup_dpi_test.cpp)
    bool Visible() const { return visible_; }
    bool Open() const { return visible_; }
    // The settings' tab comes on screen, where it was left; or on `target`, whatever it showed.
    void Show() { Appear(nullptr); }
    void Show(View target) { Appear(&target); }
private:
    void Appear(const View* target) {
        if (!hwnd_ || !state_) return;
        SyncReducedMotion(); const auto now = Motion::Now(); const bool cold = !visible_;
        if (cold) {
            hover_ = pressed_ = 0; tracking_ = false; motion_.ClearInteractions();
            if (hooks_.savedLanguage) { languageSaved_ = hooks_.savedLanguage(); languageFailed_ = false; }   // « Langue »: the preference as stored now
            // An address being typed (and its error) survives the page closing while the window lives (QC Réglages 12).
            if (!drafts_.count(CustomSearchField)) customPending_ = false; if (!drafts_.count(HomepageField)) homePending_ = false;
            RefreshProfiles(); RefreshExtensions(); LoadEmails(); for (int d = 0; d <= depth_; ++d) Load(views_[d]); applied_ = {}; measured_ = 0;
        }
        if (target) Go(*target, now);
        visible_ = true;
        if (cold) {
            ApplyGeometry(true); SyncReveals(now, true); SyncFieldLines(now, true); SyncPicks(now, true); SyncNotes(now, true); section_.Snap(1); page_.Snap(static_cast<float>(depth_));
            for (int i = 0; i < SwitchCount; ++i) { switches_[i].Snap(SwitchValue(SwitchHits[i]) ? 1.f : 0.f); knobPress_[i].Snap(0); }
            SetWindowPos(hwnd_, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW); PaintNow(); ValidateRect(hwnd_, nullptr);
        }
        Repoint(); RefreshTips(); Invalidate(); Schedule(now);
    }
public:
    // `ring`: false when the page has just opened, the first key shows where the keyboard stands.
    void Focus(bool keyboard = false, bool ring = true) { if (!visible_) return; Activated(); if (keyboard) { keyboard_ = ring; if (!focus_) focus_ = SectionHit(Section()); RaiseFocus(); Invalidate(); } }
    // Ctrl+F: the search.
    void Search() { if (visible_) StartEdit(SearchField); }
    // Opens straight on « Ce que les sites utilisent » (B02 « Autorisations du site » link).
    void ShowSites() { Show(View::Sites); }
    // Opens on Général › Profils (profile menu « Gérer les profils… »).
    void ShowProfiles() { Show(View::Profiles); }
    void ContainersChanged() { if (!hooks_.containers) return; RefreshContainers(); Relayout(); Invalidate(); if (uia_.Listening()) uia_.ChildrenChanged(DrawerKey); }
    // The host's extension list (or theme), or its scripts, changed: read it again, the open page relays out.
    void ExtensionsChanged() { RefreshExtensions(); if (hwnd_) { KeepFocus(); RefreshPreview(); Invalidate(); } }
    // QC Réglages 1: the host's « Annuler » window ended — restored (« Annuler », Ctrl+Z: the rows come back) or for good (time-out,
    // ✕, another toast: « Aucun site n’a demandé d’accès. » or the list as it is).
    void PermissionsUndoEnded(bool restored) {
        if (!removalPending_) return;
        removalPending_ = false; removedLines_.clear(); ghostSites_.clear(); ghost_.Snap(0); sitesEnterPending_ = restored;
        if (!hwnd_) return;
        LoadSites();
        if (visible_) { if (uia_.Listening()) uia_.ChildrenChanged(DrawerKey); RefreshTips(); Invalidate(); Schedule(Motion::Now()); }
    }
    bool RemovalPendingForTest() const { return removalPending_; }
    // QC Réglages 3: « Gérer la saisie automatique » under a field opens « Adresses e‑mail » (Retour: Mots de passe).
    void ShowEmails() { Show(hooks_.emails ? View::Emails : View::Passwords); }
    // The host's « Annuler » window for the e-mails ended: restored (the list read again) or for good.
    void EmailsUndoEnded(bool restored) {
        emailsUndoPending_ = false; if (!hwnd_) return;
        if (restored) { emailsLeaving_.clear(); emailsLeaveA_.Snap(0); emailsLeaveH_.Snap(0); }
        LoadEmails();
        if (visible_) { if (uia_.Listening()) uia_.ChildrenChanged(DrawerKey); RefreshTips(); Invalidate(); Schedule(Motion::Now()); }
    }
    const std::vector<std::wstring>& EmailsForTest() const { return emails_; }
    const std::wstring& AnnouncedForTest() const { return announced_; }
    // Another tab is on screen: the page keeps its place, not its pictures.
    void Hide() {
        if (!visible_) return; if (editing_) Commit(false); editor_.Blur(); editor_.Hide(); if (GetCapture() == hwnd_) ReleaseCapture();
        motion_.ClearInteractions(); hover_ = pressed_ = 0; tracking_ = false; visible_ = false; ++previewTicket_; dozers_.clear(); SetPreview(nullptr); ShowWindow(hwnd_, SW_HIDE);
    }
    // Its tab was closed: the next one starts on « Général », and the page's surface goes with it.
    void Forget() {
        Hide(); query_.clear(); results_.clear(); views_.fill(View::Main); depth_ = 0; page_.Snap(0); for (auto& lane : scrolls_) lane.Snap(0); moreOpen_.fill(false); site_ = -1; leavingSite_.clear(); profileId_.clear(); focus_ = 0; keyboard_ = false;
        if (hwnd_) { SetWindowPos(hwnd_, nullptr, 0, 0, 1, 1, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE); applied_ = {}; }
    }
    // The host's layout moved the page (window size, side panel, bars).
    void Reposition() { if (visible_ && ApplyGeometry()) Schedule(Motion::Now()); }
    // The state changed outside the page: follow it.
    void Changed() {
        if (!hwnd_ || !visible_ || !state_) return;
        const auto now = Motion::Now(); const bool reduced = Reduced(); RefreshProfiles(); RefreshExtensions(); if (Current() == View::Performance || Current() == View::Hermes) Load(Current());
        for (int i = 0; i < SwitchCount; ++i) switches_[i].Set(SwitchValue(SwitchHits[i]) ? 1.f : 0.f, now, Motion::Milliseconds(0), reduced ? Motion::Milliseconds(0) : Timing::toggle, Timing::switchSpring);
        SyncReveals(now); SyncNotes(now);
        plate_.Set(EngineTop(SelectedIndex()), now, Motion::Milliseconds(0), reduced ? Motion::Milliseconds(0) : Timing::select, Timing::selectSpring);
        SyncPicks(now); MeasureChoices(); if (Searching()) results_ = Find();
        if (preview_ || Section() == View::Display || Section() == View::Tabs) RefreshPreview();
        KeepFocus(); RefreshTips(); Invalidate(); Schedule(now);
    }
    // The person may have changed the default in Windows' Default apps page: read it again (window back in front).
    void RefreshDefaultBrowser() {
        if (!hwnd_ || !visible_ || !hooks_.defaultBrowser) return;
        const int now = hooks_.defaultBrowser(); if (now == defaultBrowser_) return;
        defaultBrowser_ = now;
        KeepFocus(); Repoint(); RefreshTips(); Invalidate(); Schedule(Motion::Now());
    }
    int DefaultBrowserForTest() const { return defaultBrowser_; }
    Motion::Wake NextWakeForTest() const { return NextWake(Motion::Now()); }
    void SetReducedMotion() { SyncReducedMotion(); Invalidate(); }
    bool Moving(Motion::Time now) const {
        bool moving = openRoom_.Moving(now) || plate_.Moving(now) || section_.Moving(now) || more_.Moving(now) || keysLit_.Moving(now) || removedFade_.Moving(now) || ghost_.Moving(now) || SitesEnterMoving(now) || emailsLeaveA_.Moving(now) || emailsLeaveH_.Moving(now) || page_.Moving(now) || customReveal_.Moving(now) || homeReveal_.Moving(now) || customLines_.Moving(now) || homeLines_.Moving(now) || editor_.Moving(now);
        for (auto& lane : picks_) moving = moving || lane.Moving(now);
        for (auto& lane : scrolls_) moving = moving || lane.Moving(now);
        for (auto& lane : switches_) moving = moving || lane.Moving(now);
        for (auto& lane : knobPress_) moving = moving || lane.Moving(now);
        for (const auto& [hit, n] : noteLanes_) moving = moving || n.h.Moving(now) || n.a.Moving(now);
        return moving;
    }
    Motion::Wake NextWake(Motion::Time now) const {
        if (!visible_) return {};
        auto wake = Motion::Earlier(motion_.NextWake(now), Moving(now) ? Motion::Frame() : Motion::Wake{});
        if (LoadQuiet(now)) wake = Motion::Earlier(wake, Motion::Deadline(now, loadStart_ + Motion::Milliseconds(loadGraceMs)));   // then « Chargement… »
        return wake;
    }
    // Display-paced frame from the host clock; also paints the frame after motion ends.
    void Frame(Motion::Time now) {
        if (!visible_) return;
        if (sitesEntering_ && !SitesEnterMoving(now)) sitesEntering_ = false;
        if (!emailsLeaving_.empty() && !emailsLeaveH_.Moving(now) && emailsLeaveH_.Value(now) <= 0) emailsLeaving_.clear();
        if (!ghostSites_.empty() && !ghost_.Moving(now) && ghost_.Value(now) <= 0) ghostSites_.clear();
        if (!leavingSite_.empty() && !page_.Moving(now) && Current() != View::Site) leavingSite_.clear();
        PlaceEdit(now); SyncEditor(now);
        const bool content = Moving(now) || motion_.NextWake(now).delay.has_value();
        if (content || animatingPainted_) Invalidate();
        // Rows moved under a still pointer (fold, scroll, navigation): hover follows the layout.
        if (!content && animatingPainted_) { RefreshTips(); Repoint(); }
        animatingPainted_ = content;
    }
};
} // namespace SettingsUI
} // namespace NativeChrome
