// « Réglages » is a tab (src/settings-tab.h): one per window, at the end of the person's tabs, its page laid where
// a page goes; never pinned, split, duplicated nor kept in the session; Échap goes back to the tab it was opened from; an
// address opened from it makes an ordinary tab of it. The tabs' position chosen in it (Onglets) keeps it on screen, its page
// placed again in the same turn, the focus kept; the other drawers still close on a layout change, as before.
// Drives src/main.cpp itself on a window with the browser's styles, on a Windows desktop of its own that is never displayed.
// A stand-in WebView2 controller: no WebView2, no network, no profile (every file goes to <out>).
// Usage: settings_tab_test.exe <repo root> <out folder>
#ifndef BROWSER_MAIN_HOST_TESTS   // tests/main-host/main_host_tests.cpp includes src/main.cpp once for several tests
#include "../../src/main.cpp"
#endif
#include <cstdio>
#include <fstream>

static int failures = 0, checks = 0;
static void Expect(bool ok, const std::string& what) { ++checks; std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str()); if (!ok) ++failures; }
static std::string Text(const RECT& r) { char b[80]; std::snprintf(b, sizeof b, "(%ld,%ld %ldx%ld)", r.left, r.top, r.right - r.left, r.bottom - r.top); return b; }
static bool Near(float a, float b, float e = .51f) { return std::fabs(a - b) <= e; }

struct FakeController final : ICoreWebView2Controller {
    LONG refs = 1; RECT bounds{}; BOOL visible = FALSE;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override { if (!out) return E_POINTER; if (id == IID_IUnknown) { *out = static_cast<IUnknown*>(this); AddRef(); return S_OK; } *out = nullptr; return E_NOINTERFACE; }
    ULONG STDMETHODCALLTYPE AddRef() override { return (ULONG)InterlockedIncrement(&refs); }
    ULONG STDMETHODCALLTYPE Release() override { const LONG n = InterlockedDecrement(&refs); if (!n) delete this; return (ULONG)n; }
    HRESULT STDMETHODCALLTYPE get_IsVisible(BOOL* v) override { if (v) *v = visible; return S_OK; }
    HRESULT STDMETHODCALLTYPE put_IsVisible(BOOL v) override { visible = v; return S_OK; }
    HRESULT STDMETHODCALLTYPE get_Bounds(RECT* r) override { if (r) *r = bounds; return S_OK; }
    HRESULT STDMETHODCALLTYPE put_Bounds(RECT r) override { bounds = r; return S_OK; }
    HRESULT STDMETHODCALLTYPE get_ZoomFactor(double* z) override { if (z) *z = 1; return S_OK; }
    HRESULT STDMETHODCALLTYPE put_ZoomFactor(double) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE add_ZoomFactorChanged(ICoreWebView2ZoomFactorChangedEventHandler*, EventRegistrationToken*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE remove_ZoomFactorChanged(EventRegistrationToken) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE SetBoundsAndZoomFactor(RECT r, double) override { return put_Bounds(r); }
    HRESULT STDMETHODCALLTYPE MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE add_MoveFocusRequested(ICoreWebView2MoveFocusRequestedEventHandler*, EventRegistrationToken*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE remove_MoveFocusRequested(EventRegistrationToken) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE add_GotFocus(ICoreWebView2FocusChangedEventHandler*, EventRegistrationToken*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE remove_GotFocus(EventRegistrationToken) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE add_LostFocus(ICoreWebView2FocusChangedEventHandler*, EventRegistrationToken*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE remove_LostFocus(EventRegistrationToken) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE add_AcceleratorKeyPressed(ICoreWebView2AcceleratorKeyPressedEventHandler*, EventRegistrationToken*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE remove_AcceleratorKeyPressed(EventRegistrationToken) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE get_ParentWindow(HWND* h) override { if (h) *h = window; return S_OK; }
    HRESULT STDMETHODCALLTYPE put_ParentWindow(HWND) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE NotifyParentWindowPositionChanged() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE Close() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE get_CoreWebView2(ICoreWebView2** v) override { if (v) *v = nullptr; return E_NOTIMPL; }
};
static void Pump(int ms = 150) {
    const ULONGLONG end = GetTickCount64() + ms; MSG m;
    do { while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); } Sleep(5); } while (GetTickCount64() < end);
}
static RECT Win(HWND h) { RECT r{}; GetWindowRect(h, &r); return r; }
static const char* Name(BrowserSettings::TabsPosition p) { return p == BrowserSettings::TabsPosition::Top ? "top bar" : p == BrowserSettings::TabsPosition::Side ? "side complete" : "side compact"; }
// The settings' page where a page goes, over nothing else.
static void Placed(const std::string& what) {
    const RECT want = PixelRect(ContentBox()); RECT w = Win(settingsDrawer.Window()); MapWindowPoints(nullptr, window, reinterpret_cast<POINT*>(&w), 2);
    Expect(IsWindowVisible(settingsDrawer.Window()) && EqualRect(&w, &want), what + ": where the page goes " + Text(w));
}

int wmain(int argc, wchar_t** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 3) { std::fputs("usage: settings_tab_test <repo root> <out folder>\n", stderr); return 2; }
    base = argv[1]; const std::wstring out = argv[2]; std::filesystem::create_directories(out);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const std::wstring deskName = L"BrowserSettingsTab" + std::to_wstring(GetCurrentProcessId());
    HDESK desk = CreateDesktopW(deskName.c_str(), nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    if (!desk || !SetThreadDesktop(desk)) { std::fprintf(stderr, "FAIL: own desktop (%lu)\n", GetLastError()); return 1; }
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); instance = GetModuleHandleW(nullptr);
    dataDir = out + L"\\data"; std::filesystem::create_directories(dataDir); logFile = out + L"\\settings-tab.log"; std::filesystem::remove(logFile);
    for (auto name : NativeChrome::FontFiles) AddFontResourceExW((base + L"\\assets\\fonts\\" + name).c_str(), FR_PRIVATE, nullptr);
    paper = CreateSolidBrush(BG());
    WNDCLASSW wc{}; wc.lpfnWndProc = WndProc; wc.hInstance = instance; wc.lpszClassName = L"SettingsTabTest"; wc.hCursor = LoadCursor(nullptr, IDC_ARROW); RegisterClassW(&wc);
    const UINT sys = GetDpiForSystem();
    CreateWindowW(wc.lpszClassName, L"browser", WS_POPUP | WS_CAPTION | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU | WS_CLIPCHILDREN,
                  MulDiv(120, sys, 96), MulDiv(120, sys, 96), MulDiv(1180, sys, 96), MulDiv(740, sys, 96), nullptr, nullptr, instance, nullptr);
    if (!window) { std::fputs("FAIL: window\n", stderr); return 1; }
    NativeUI::ConfigureFullClientFrame(window); NativeUI::RoundNatively(window);
    if (FAILED(chrome.Init(window, base))) { std::fputs("FAIL: chrome\n", stderr); return 1; }
    motion.SetReducedMotion(true); chrome.SetMotion(&motion); UpdateFont();
    CreateSheet(); CreateDownloadPanel(); CreateSettingsPanel(); CreateHistoryPanel(); CreateBookmarkSurfaces();
    auto a = std::make_shared<Tab>(); a->title = L"Planete"; a->home = false; a->uri = L"https://planete.test/"; a->revealed = true; a->controller.p = new FakeController();
    pages = {a}; current = 0; a->usedAt = ++useClock;
    settings.tabsPosition = BrowserSettings::TabsPosition::Top; ApplyLayout();
    ShowWindow(window, SW_SHOWNORMAL); Layout(); Pump();
    std::printf("     window %s, dpi %u (its own desktop's)\n", Text(Win(window)).c_str(), GetDpiForWindow(window));

    using BrowserSettings::TabsPosition; namespace SU = NativeChrome::SettingsUI;
    auto b = std::make_shared<Tab>(); b->title = L"Jardin"; b->home = false; b->uri = L"https://jardin.test/"; b->revealed = true; b->controller.p = new FakeController(); pages.push_back(b); Layout();
    ShowSettings(); Pump(200); auto t = SettingsTab();
    Expect(t && pages.size() == 3 && pages.back() == t && Active() == t && settingsDrawer.Open() && chrome.latched == 'S', "Réglages: a tab at the end, on screen");
    Expect(chrome.address.security == AddressBar::Security::Internal && chrome.address.runs.size() == 1 && chrome.address.runs[0].text == TR(settings_title), "its address: « Réglages »");
    Expect(!chrome.Enabled('R') && !chrome.Enabled('C'), "nothing to reload nor to copy"); Placed("opened");
    ShowSettings(); Expect(pages.size() == 3, "asked again: the same tab"); Select(0); Pump(50); Expect(!settingsDrawer.Visible() && a->shown, "another tab: the settings' page is hidden");
    ShowSettingsAt(SU::View::Extensions); Pump(50); Expect(Active() == t && pages.size() == 3 && settingsDrawer.CurrentViewForTest() == SU::View::Extensions, "asked on a section: that tab, on it");
    SetTabPinned(t, true); Expect(!t->pinned, "never pinned"); DuplicateTab(t); Expect(pages.size() == 3, "never duplicated");
    Expect(!SplitPartner(t) && SplitPartner(a) == b && BuildSplitMenu(t).items.empty(), "never in a split view");
    { sessionReady = true; const auto text = SessionStateText(); sessionReady = false; std::istringstream in(text); const auto state = BrowserSession::Read(in); Expect(state.urls.size() == 2 && state.active == 1, "the session keeps the two pages, not the settings"); }
    // The position of the tabs, several times in a row.
    settingsDrawer.Show(SU::View::Display); const TabsPosition seq[] = {TabsPosition::Side, TabsPosition::Compact, TabsPosition::Top, TabsPosition::Compact, TabsPosition::Side, TabsPosition::Top, TabsPosition::Side, TabsPosition::Top};
    int step = 0;
    for (auto target : seq) {
        const std::string name = std::string("switch #") + std::to_string(++step) + " to « " + Name(target) + " »"; const int hit = SU::OptionHit(SU::DirectionHit, target == TabsPosition::Top ? 0 : target == TabsPosition::Side ? 2 : 3);
        settingsDrawer.FocusForTest(hit, true); settingsDrawer.ActivateForTest(hit, true);
        Expect(settings.tabsPosition == target && chrome.sidebar == BrowserSettings::SidePanel(target), name + ": the layout changed");
        Expect(settingsDrawer.Open() && settingsDrawer.CurrentViewForTest() == SU::View::Display && settingsDrawer.FocusForTest() == hit, name + ": still on « Apparence », the focus kept"); Placed(name + ", in the same turn"); Pump(300); Placed(name + ", settled");
    }
    Command(FindPage); Expect(settingsDrawer.EditForTest() != nullptr, "Ctrl+F: its own search"); settingsDrawer.KeyForTest(VK_ESCAPE);
    Select(0); ShowSettings(); Pump(50); LeaveSettings(); Expect(!SettingsTab() && pages.size() == 2 && Active() == a && !settingsDrawer.Visible() && chrome.latched != 'S', "Échap: closed, back to the tab it was opened from");
    ShowSettings(); Pump(50); t = SettingsTab(); Expect(t && settingsDrawer.CurrentViewForTest() == SU::View::Main, "opened again: on « Général »"); CloseAt(TabIndexOf(t)); Expect(!SettingsTab() && !settingsDrawer.Visible() && pages.size() == 2 && closedTabs.empty(), "closed as a tab; nothing to reopen");
    ShowSettings(); Pump(50); t = SettingsTab(); Navigate(t, L"https://prairie.test/"); Expect(!t->settingsPage && !t->home && t->uri == L"https://prairie.test/" && !settingsDrawer.Visible() && pages.size() == 3, "an address opened from it: an ordinary tab");
    Select(0);
    // The other drawers still close on a layout change (the rule is Réglages' own).
    ShowHistory(false); Pump(700);
    SetTabsPosition(TabsPosition::Side); Pump(500);
    Expect(chrome.sidebar && !historyDrawer.Open(), "Historique open, the layout changed: it closes as before");
    // Quality review 16/12, « Onglets » 20: with motion, the drawer leaves the usual way first (its exit, not removed in
    // the switch's frame), then the tabs change position. Reduced motion (above): at once, as before.
    // The drawer's Show() takes Windows' « animations in windows » again (Motion::PreferredReducedMotion): on a machine
    // where they are off (the GitHub runner), its exit would be instant. So motion is set on it AFTER it opened.
    {   BOOL anim = FALSE; SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &anim, 0);
        std::printf("     Windows animations in windows (SPI_GETCLIENTAREAANIMATION): %s\n", anim ? "on" : "off"); }
    motion.SetReducedMotion(false); Pump(300);
    sheet.stayForTest = true; ShowHistory(false); sheet.SetReducedMotion(false); Pump(900);   // no foreground on a hidden desktop: it would take itself for left
    Expect(chrome.sidebar && historyDrawer.Open(), "motion on: Historique open in the side panel");
    SetTabsPosition(TabsPosition::Top);
    Expect(chrome.sidebar && historyDrawer.Visible() && historyDrawer.Closing(), "motion on, « En haut » chosen: the drawer starts its exit, the tabs still in the column");
    Pump(900);
    Expect(!chrome.sidebar && !historyDrawer.Visible() && settings.tabsPosition == TabsPosition::Top, "motion on: once the drawer is gone, the tabs are at the top");
    motion.SetReducedMotion(true); sheet.SetReducedMotion(true);
    std::printf("%s: %d checks, %d failures\n", failures ? "FAIL" : "PASS", checks, failures);
    std::fflush(stdout); TerminateProcess(GetCurrentProcess(), failures ? 1 : 0); return failures ? 1 : 0;
}
