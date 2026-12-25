#pragma once
// « Réglages » as a tab: a tab of the strip without a WebView (Tab::settingsPage), whose page is the
// settings' own window (src/settings-panel.h) laid where a page goes. One per window; it is never pinned, split, moved to
// another window, or kept in the session. Échap, or closing it, goes back to the tab it was opened from.
// Included by main.cpp after its Tab, plume.h and fae-tools.h (UI thread, except what a worker is given).
struct SettingsTabState {
    unsigned from = 0;                                              // serial of the tab it was opened from
    std::shared_ptr<const NativeChrome::FaviconImage> page;               // that tab's picture, for the preview
    bool taking = false;                                            // ... being taken: the page stays on screen (under the settings) meanwhile
    bool composing = false; UINT w = 0, h = 0; std::function<void(std::shared_ptr<const NativeChrome::FaviconImage>)> asked;   // the preview: one at a time, the newest request
};
SettingsTabState settingsTab;
template <class T> struct SettingsJob { T result{}; std::atomic<bool> done{false}; };
template <class T> void SettingsWait(std::shared_ptr<SettingsJob<T>> job, std::function<void(T&)> then) {
    if (halted) return;
    if (!job->done.load(std::memory_order_acquire)) { DeferAfter(15, [job, then] { SettingsWait<T>(job, then); }); return; }
    then(job->result);
}
template <class T> void SettingsWork(std::function<T()> work, std::function<void(T&)> then) {
    auto job = std::make_shared<SettingsJob<T>>(); auto run = [job, work] { job->result = work(); job->done.store(true, std::memory_order_release); };
    try { std::thread([run] { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); run(); }).detach(); } catch (...) { run(); }
    SettingsWait<T>(job, std::move(then));
}
std::shared_ptr<Tab> SettingsTab() { for (auto& t : pages) if (t->settingsPage && !t->closed) return t; return nullptr; }
bool SettingsPageOn() { auto t = Active(); return t && t->settingsPage; }
// The page it was opened from is still being pictured: hidden once that is done.
bool SettingsHolds(const Tab& t) { return settingsTab.taking && t.serial == settingsTab.from && SettingsPageOn(); }
void SyncSettingsPage() {   // end of ApplyPages: the settings' window follows its tab
    if (!settingsDrawer.Window()) return;
    if ((chrome.latched == 'S') != SettingsPageOn()) SyncLatch();
    if (!SettingsPageOn() || WorkspaceParked()) { settingsDrawer.Hide(); return; }
    settingsDrawer.Show(); settingsDrawer.Reposition();
}
void SettingsTabGone() { settingsTab.from = 0; settingsTab.page.reset(); settingsTab.asked = nullptr; settingsDrawer.Forget(); }
void SettingsTakePage(const std::shared_ptr<Tab>& from) {
    settingsTab.page.reset(); if (!from || !from->view.p || !from->shown || from->closed || smoke) return;
    // By the engine (the settings already stand over the page), then reduced by a worker.
    IStream* stream = nullptr; if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stream))) return;
    auto taken = std::make_shared<SettingsJob<bool>>(); settingsTab.taking = true;
    auto done = Callback<ICoreWebView2CapturePreviewCompletedHandler, HRESULT>([taken](HRESULT hr) -> HRESULT { taken->result = SUCCEEDED(hr); taken->done.store(true, std::memory_order_release); return S_OK; });
    const HRESULT hr = from->view->CapturePreview(COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_JPEG, stream, done); done->Release();
    if (FAILED(hr)) { taken->done = true; }
    const ULONGLONG until = GetTickCount64() + 1500;   // a page that does not answer is hidden all the same
    DeferAfter(1500, [until] { if (settingsTab.taking && GetTickCount64() >= until) { settingsTab.taking = false; ApplyPages(); settingsDrawer.Changed(); } });
    const UINT side = static_cast<UINT>(std::clamp<LONG>(from->placed.right - from->placed.left, 720, 1400));   // near its own size: reduced once, to the preview's pixels, so its text stays clean
    SettingsWait<bool>(taken, [stream, side](bool& ok) {
        settingsTab.taking = false; ApplyPages(); if (!ok || !SettingsTab()) { stream->Release(); settingsDrawer.Changed(); return; }
        SettingsWork<PagePictures::Image>([stream, side] { auto image = PagePictures::Shrink(stream, side, side); stream->Release(); return image; }, [](PagePictures::Image& image) { if (SettingsTab()) settingsTab.page = std::move(image); settingsDrawer.Changed(); });
    });
}
void OpenSettingsTab() {
    if (auto t = SettingsTab()) { if (t != Active()) { settingsTab.from = Active() ? Active()->serial : 0; Select(TabIndexOf(t)); } return; }
    auto from = Active(); settingsTab.from = from ? from->serial : 0; SettingsTakePage(from);
    auto t = std::make_shared<Tab>(); t->settingsPage = t->home = t->unloaded = true; t->title = TR(settings_title);
    CancelTabDrag(); chrome.animateTabLayout = true; const int at = OwnCount(); if (current >= at) ++current; pages.insert(pages.begin() + at, t);
    KeepContentTransition keep; Select(at); Log(L"SETTINGS tab opened");
}
void ShowSettingsPage(const NativeChrome::SettingsUI::View* view = nullptr) {
    if (!settingsDrawer.Window() || halted || pages.empty()) return;
    if (InFullscreen() && !PageFullscreenActive()) ToggleBrowserFullscreen(); else if (PageFullscreenActive()) ExitPageFullscreen();
    HideSuggestions(); CloseDockedDrawers(); OpenSettingsTab(); if (view) settingsDrawer.Show(*view); settingsDrawer.Focus(keyboardModality, false); SyncLatch();
}
void LeaveSettings() {   // Échap on a section
    auto t = SettingsTab(); if (!t) return; const auto from = TabBySerial(settingsTab.from);
    if (OwnCount() == 1) { Navigate(t, L""); return; }
    if (from && from != t) Select(TabIndexOf(from)); CloseAt(TabIndexOf(t));
}
// An address opened from the settings' tab: it becomes an ordinary one.
bool SettingsTabNavigates(const std::shared_ptr<Tab>& t, const std::wstring& uri) {
    if (!t || !t->settingsPage) return false;
    t->settingsPage = false; t->home = uri.empty(); t->uri = uri; t->title = uri.empty() ? std::wstring(TR(tab_new)) : uri; t->engineRetryAt = 0; SettingsTabGone(); ApplyPages(); Update(); FocusPage(); return true;
}
// ---- The preview: the window as it would be, reduced ------------------------------------------------------------------
// The bar comes from the very code that paints the window; a worker reduces it and lays the page's picture under it.
bool FocusMotionRenderBar(std::vector<UINT32>& out, UINT& w, UINT& h);
struct SettingsScene { std::vector<UINT32> bar; UINT barW = 0, barH = 0; int windowW = 0, windowH = 0; RECT page{}; UINT32 paper = 0; std::shared_ptr<const NativeChrome::FaviconImage> picture; UINT w = 0, h = 0; };
std::shared_ptr<NativeChrome::FaviconImage> ComposeSettingsScene(const SettingsScene& s) {
    std::shared_ptr<NativeChrome::FaviconImage> image; if (s.windowW <= 0 || !s.w || !s.h || !s.barW || !s.barH) return image;
    HDC dc = CreateCompatibleDC(nullptr); auto info = [](int w, int h) { BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB; return bi; };
    void* bits = nullptr; const auto bi = info(static_cast<int>(s.w), static_cast<int>(s.h)); HBITMAP out = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (dc && out) {
        HGDIOBJ old = SelectObject(dc, out); SetStretchBltMode(dc, HALFTONE); SetBrushOrgEx(dc, 0, 0, nullptr);
        const double k = static_cast<double>(s.w) / s.windowW; auto at = [&](LONG v) { return static_cast<int>(std::lround(v * k)); };
        std::fill_n(static_cast<UINT32*>(bits), static_cast<size_t>(s.w) * s.h, s.bar[static_cast<size_t>(s.barH - 1) * s.barW]);
        const auto barInfo = info(static_cast<int>(s.barW), static_cast<int>(s.barH)); StretchDIBits(dc, 0, 0, at(static_cast<LONG>(s.barW)), at(static_cast<LONG>(s.barH)), 0, 0, static_cast<int>(s.barW), static_cast<int>(s.barH), s.bar.data(), &barInfo, DIB_RGB_COLORS, SRCCOPY); GdiFlush();
        const RECT r{at(s.page.left), at(s.page.top), std::min<LONG>(static_cast<LONG>(s.w), at(s.page.right)), std::min<LONG>(static_cast<LONG>(s.h), at(s.page.bottom))};
        for (LONG y = std::max(0L, r.top); y < r.bottom; ++y) for (LONG x = std::max(0L, r.left); x < r.right; ++x) static_cast<UINT32*>(bits)[static_cast<size_t>(y) * s.w + x] = s.paper;
        if (s.picture && s.picture->width && s.picture->height) {
            const int pw = static_cast<int>(s.picture->width), ph = static_cast<int>(s.picture->height); const auto pageInfo = info(pw, ph); // It covers the page's place, from the top: pictured in another « Disposition », it was wider or lower than this one.
            const int width = std::max<int>(r.right - r.left, static_cast<int>(static_cast<long long>(pw) * (r.bottom - r.top) / ph)), height = static_cast<int>(static_cast<long long>(ph) * width / pw);
            IntersectClipRect(dc, r.left, r.top, r.right, r.bottom); StretchDIBits(dc, r.left, r.top, width, height, 0, 0, pw, ph, s.picture->pixels.data(), &pageInfo, DIB_RGB_COLORS, SRCCOPY); GdiFlush();
        }
        image = std::make_shared<NativeChrome::FaviconImage>(); image->width = s.w; image->height = s.h; image->stride = s.w * 4; image->pixels.resize(static_cast<size_t>(image->stride) * s.h);
        memcpy(image->pixels.data(), bits, image->pixels.size()); for (size_t i = 3; i < image->pixels.size(); i += 4) image->pixels[i] = 0xFF;
        SelectObject(dc, old);
    }
    if (out) DeleteObject(out); if (dc) DeleteDC(dc); return image;
}
void SettingsComposePreview() {
    if (settingsTab.composing || settingsTab.taking || !settingsTab.asked || !window || halted || !SettingsPageOn() || IsIconic(window)) return;
    SettingsScene s; s.w = settingsTab.w; s.h = settingsTab.h; RECT client{}; GetClientRect(window, &client); s.windowW = client.right; s.windowH = client.bottom; s.page = PixelRect(ContentBox());
    // The tab it was opened from stands selected in the picture, as it was.
    const auto from = TabBySerial(settingsTab.from), self = Active(); const int real = current, latched = chrome.latched; chrome.latched = 0;
    if (OwnCount() > 1) { pages.erase(pages.begin() + real); current = from && from != self ? TabIndexOf(from) : std::max(0, real - 1); }   // ... without the settings' own tab
    chrome.ResetTabMotion(); const bool ok = FocusMotionRenderBar(s.bar, s.barW, s.barH); chrome.ResetTabMotion();
    if (Active() != self) { pages.insert(pages.begin() + real, self); current = real; } chrome.latched = latched; BuildChrome(); InvalidateChrome(); if (!ok || s.bar.empty()) return;
    const auto paper = NativeChrome::Design::Tone(NativeChrome::Design::Surface::field, 1); auto byte = [](float v) { return static_cast<UINT32>(std::lround(std::clamp(v, 0.f, 1.f) * 255)); }; s.paper = 0xFF000000u | byte(paper.r) << 16 | byte(paper.g) << 8 | byte(paper.b);
    s.picture = settingsTab.page; if (!s.picture && from) s.picture = PagePictures::Of(from);
    auto done = std::move(settingsTab.asked); settingsTab.asked = nullptr; settingsTab.composing = true;
    auto scene = std::make_shared<SettingsScene>(std::move(s));
    SettingsWork<std::shared_ptr<NativeChrome::FaviconImage>>([scene] { return ComposeSettingsScene(*scene); }, [done](std::shared_ptr<NativeChrome::FaviconImage>& image) {
        settingsTab.composing = false; if (!settingsTab.asked) done(image); SettingsComposePreview(); });
}
NativeChrome::SettingsUI::HermesInfo HermesInfoNow();   // src/hermes-space.h
// What the settings' page asks its window (CreateSettingsPanel).
void SettingsPageHooks(NativeChrome::SettingsUI::Drawer::Hooks& hooks) {
    hooks.page = [] { return PixelRect(ContentBox()); };
    hooks.leave = [] { Defer(LeaveSettings); };
    hooks.version = AboutTitle;
    hooks.memory = TreeMemoryMb;
    hooks.openTasks = [](bool) { OpenTasks(); };
    if (!privateWindow) hooks.hermes = HermesInfoNow;
    hooks.preview = [](UINT w, UINT h, std::function<void(std::shared_ptr<const NativeChrome::FaviconImage>)> done) { settingsTab.w = w; settingsTab.h = h; settingsTab.asked = std::move(done); Defer(SettingsComposePreview); };
    hooks.dozers = [] {
        std::vector<NativeChrome::SettingsVisuals::Dozer> out; const auto now = GetTickCount64();
        for (auto& t : pages) if (!t->home && !t->closed && !t->hermesSpace && !t->shown && out.size() < 8) out.push_back({t->favicon.image, static_cast<float>(now - t->hiddenAt) / 60000.f});
        return out; };
    if (!privateWindow) {
        hooks.scripts = [] { std::vector<NativeChrome::SettingsUI::ScriptItem> out; for (const auto& s : Scripts()) out.push_back({s.name, s.enabled}); return out; };
        hooks.scriptAction = [](int index, bool remove) { UserScriptCommand(ScriptCommand + index * 2 + (remove ? 1 : 0)); settingsDrawer.ExtensionsChanged(); };
    }
}
