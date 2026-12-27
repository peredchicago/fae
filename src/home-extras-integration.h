#pragma once
// Home page extras, the host side (included by main.cpp before HomeDocument). The host owns the state, the file, the
// wallpaper copy, the alarm and the weather requests; assets/home/extras.js only draws what it is told and posts
// commands (through HomePageMessage). At rest: no timer unless a countdown runs, no request unless a home page shows
// the weather widget.
namespace HX = HomeExtras;

struct HomeExtrasLive {
    std::wstring data;                                    // the profile folder these belong to
    HX::State state; bool loaded = false;                 // private windows: kept here, never written
    std::vector<HX::Place> places; std::string found;     // the last search: « », « busy », « none », « error », « ok »
    std::string sky = "none"; double temperature = 0; int code = 0; ULONGLONG fetched = 0; std::string fetchedFor;
    std::wstring at;                                      // when the shown value was received (empty: none yet)
    UINT_PTR alarm = 0; unsigned openPanel = 0;           // the tab whose next « ready » opens the settings panel
    std::wstring message;                                 // a failed wallpaper, said in the panel
} homeExtras;

constexpr UINT HomeExtrasNetMessage = WM_APP + 131;
struct HomeExtrasNet { std::wstring data, url; bool search = false; std::string body, key; HWND target = nullptr; };

long long HomeExtrasNow() {
    FILETIME f; GetSystemTimeAsFileTime(&f);
    return (long long)(((std::uint64_t(f.dwHighDateTime) << 32) | f.dwLowDateTime) / 10000 - 11644473600000ULL);
}
std::wstring HomeExtrasFile() { return dataDir + L"\\home-extras"; }
std::wstring HomeExtrasWallpaper() { return dataDir + L"\\home-wallpaper.jpg"; }
bool HomeExtrasHasWallpaper() { return !smoke && !privateWindow && GetFileAttributesW(HomeExtrasWallpaper().c_str()) != INVALID_FILE_ATTRIBUTES; }
// Read again before every change: another window of this profile writes the same file.
HX::State& HomeExtrasState() {
    auto& h = homeExtras;
    if (h.data != dataDir) { h.data = dataDir; h.loaded = false; h.places.clear(); h.found.clear(); h.sky = "none"; h.at.clear(); h.fetchedFor.clear(); h.message.clear(); }
    if (!smoke && (!privateWindow || !h.loaded)) h.state = HX::Read(ReadSmallFile(HomeExtrasFile(), 8192));
    h.loaded = true; return h.state;
}
void HomeExtrasSave() { if (!smoke && !privateWindow) ProfileStore::WriteAtomic(HomeExtrasFile(), HX::Write(homeExtras.state)); }

void HomeExtrasSay(const wchar_t* message);   // the toast (main.cpp, with the others)
void HomeExtrasPush();
void HomeExtrasAlarm();
// A Windows alarm file played by name: MessageBeep's "Asterisk" is silent in many sound schemes. winmm bound at run time.
void HomeExtrasSound() {
    static const auto play = [] { HMODULE m = LoadLibraryExW(L"winmm.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        return m ? (BOOL(WINAPI*)(LPCWSTR, HMODULE, DWORD))(void*)GetProcAddress(m, "PlaySoundW") : nullptr; }();
    wchar_t dir[MAX_PATH]{}; const UINT n = GetWindowsDirectoryW(dir, MAX_PATH);
    bool ok = false;
    if (play && n && n < MAX_PATH) for (const wchar_t* file : {L"\\Media\\Alarm01.wav", L"\\Media\\Windows Notify System Generic.wav"})
        if ((ok = play((std::wstring(dir) + file).c_str(), nullptr, 0x00020000 /*SND_FILENAME*/ | 0x0001 /*SND_ASYNC*/ | 0x0002 /*SND_NODEFAULT*/) != FALSE)) break;
    if (!ok) ok = MessageBeep(MB_OK) != FALSE;
    Log(ok ? L"HOME alarm sound played" : L"HOME alarm sound failed");
}

// What just ended is saved, heard and shown, once: whoever settles first writes it down.
void HomeExtrasSettle() {
    HX::State& s = HomeExtrasState();
    const HX::Ended e = HX::Settle(s, HomeExtrasNow());
    if (!e.timer && !e.pomodoro) return;
    HomeExtrasSave(); HomeExtrasSound();
    HomeExtrasSay(e.timer ? TR(home_timer_ended) : s.phase == HX::Work ? TR(home_break_ended) : TR(home_work_ended));
    if (GetForegroundWindow() != window) FlashWindow(window, TRUE);
    Log(e.timer ? L"HOME countdown ended" : L"HOME pomodoro period ended");
}
void CALLBACK HomeExtrasRing(HWND, UINT, UINT_PTR id, DWORD) {
    KillTimer(nullptr, id); if (id != homeExtras.alarm) return; homeExtras.alarm = 0;
    if (halted) return;
    HomeExtrasSettle(); HomeExtrasAlarm(); HomeExtrasPush();
}
// One one-shot timer for the next end, none when nothing runs.
void HomeExtrasAlarm() {
    auto& h = homeExtras; if (h.alarm) { KillTimer(nullptr, h.alarm); h.alarm = 0; }
    const long long end = HX::NextEnd(h.state); if (!end) return;
    h.alarm = SetTimer(nullptr, 0, (UINT)std::clamp(end - HomeExtrasNow(), 10LL, 3600000LL), HomeExtrasRing);
}
// At startup: a countdown left running rings even if no home page is opened.
void HomeExtrasResume() { if (smoke || privateWindow) return; HomeExtrasSettle(); HomeExtrasAlarm(); }

// ---- Weather: a plain GET (no cookie, no credentials: ImportIcons::Get) on a worker thread -------------------
std::wstring HomeExtrasService(const wchar_t* host) {
#ifndef BROWSER_CHANNEL_RELEASE
    // Preview builds only: tests point the service at a closed port to see the offline state.
    wchar_t other[200]{}; if (GetEnvironmentVariableW(L"FAE_WEATHER_BASE", other, 200)) return other;
#endif
    return std::wstring(L"https://") + host;
}
DWORD WINAPI HomeExtrasWorker(LPVOID param) {
    std::unique_ptr<HomeExtrasNet> job(static_cast<HomeExtrasNet*>(param));
    HINTERNET session = ImportIcons::OpenSession();
    job->body = ImportIcons::Get(session, job->url, 64 * 1024, false, L"application/json");
    ImportIcons::CloseSession(session);
    if (PostMessageW(job->target, HomeExtrasNetMessage, 0, reinterpret_cast<LPARAM>(job.get()))) job.release();
    return 0;
}
void HomeExtrasRequest(const std::wstring& url, bool search, const std::string& key) {
    auto job = std::make_unique<HomeExtrasNet>(); job->data = dataDir; job->url = url; job->search = search; job->key = key; job->target = window;
    HANDLE t = CreateThread(nullptr, 0, HomeExtrasWorker, job.get(), 0, nullptr);
    if (t) { job.release(); CloseHandle(t); }
}
void HomeExtrasForecast(bool force) {
    auto& h = homeExtras; const HX::State& s = h.state;
    if (smoke || !HX::MayFetchWeather(s, privateWindow)) return;
    const std::string where = s.lat + "," + s.lon;
    if (!force && h.fetchedFor == where && GetTickCount64() - h.fetched < (h.sky == "error" ? 60000u : 900000u)) return;
    if (h.fetchedFor != where) h.at.clear();   // another place: its old value goes
    h.fetchedFor = where; h.fetched = GetTickCount64(); h.sky = "busy";
    HomeExtrasRequest(HomeExtrasService(L"api.open-meteo.com") + L"/v1/forecast?latitude=" + std::wstring(s.lat.begin(), s.lat.end())
        + L"&longitude=" + std::wstring(s.lon.begin(), s.lon.end()) + L"&current=temperature_2m,weather_code", false, where);
}
void HomeExtrasArrived(LPARAM l) {
    std::unique_ptr<HomeExtrasNet> job(reinterpret_cast<HomeExtrasNet*>(l));
    auto& h = homeExtras; if (halted || !job || job->data != dataDir) return;
    if (job->search) {
        h.found = !HX::ParsePlaces(job->body, h.places) ? "error" : h.places.empty() ? "none" : "ok";
    } else {
        if (job->key != h.fetchedFor) return;   // another place since
        h.sky = HX::ParseForecast(job->body, h.temperature, h.code) ? "ok" : "error";
        if (h.sky == "ok") { wchar_t t[8]{}; SYSTEMTIME now{}; GetLocalTime(&now); swprintf(t, 8, L"%02u:%02u", (unsigned)now.wHour, (unsigned)now.wMinute); h.at = t; }
        Log(h.sky == "ok" ? L"HOME weather received" : L"HOME weather unavailable");
    }
    HomeExtrasPush();
}

// ---- Wallpaper: our own copy in the profile, re-encoded (a real image, 2560 px at most) ------------------------
bool HomeExtrasCopyWallpaper(const std::wstring& from) {
    const std::wstring temp = HomeExtrasWallpaper() + L".tmp"; bool ok = false;
    {   // every WIC object released (the file closed) before the rename
    Com<IWICImagingFactory> f; Com<IWICBitmapDecoder> d; Com<IWICBitmapFrameDecode> frame; Com<IWICBitmapScaler> scaler; Com<IWICFormatConverter> rgb; Com<IWICBitmapFlipRotator> turn;
    int orientation = 1; Com<IWICMetadataQueryReader> exif;
    Com<IWICStream> out; Com<IWICBitmapEncoder> enc; Com<IWICBitmapFrameEncode> page;
    UINT w = 0, hgt = 0;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f.p)))
        || FAILED(f->CreateDecoderFromFilename(from.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &d.p))
        || FAILED(d->GetFrame(0, &frame.p)) || FAILED(frame->GetSize(&w, &hgt)) || !w || !hgt) return false;
    const double k = std::min(1.0, 2560.0 / std::max(w, hgt)); const UINT nw = std::max(1u, (UINT)(w * k)), nh = std::max(1u, (UINT)(hgt * k));
    if (SUCCEEDED(frame->GetMetadataQueryReader(&exif.p))) {   // phone photos: the EXIF turn is lost by re-encoding
        PROPVARIANT value; PropVariantInit(&value);
        for (const wchar_t* name : {L"/app1/ifd/{ushort=274}", L"/ifd/{ushort=274}"})
            if (SUCCEEDED(exif->GetMetadataByName(name, &value))) { if (value.vt == VT_UI2) orientation = value.uiVal; PropVariantClear(&value); break; }
    }
    const bool side = orientation >= 5 && orientation <= 8;
    WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
    ok = SUCCEEDED(f->CreateBitmapScaler(&scaler.p)) && SUCCEEDED(scaler->Initialize(frame.p, nw, nh, WICBitmapInterpolationModeFant))
        && SUCCEEDED(f->CreateFormatConverter(&rgb.p)) && SUCCEEDED(rgb->Initialize(scaler.p, format, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))
        && SUCCEEDED(f->CreateBitmapFlipRotator(&turn.p)) && SUCCEEDED(turn->Initialize(rgb.p, NativeChrome::Downloads::Thumbnails::Upright(orientation)))
        && SUCCEEDED(f->CreateStream(&out.p)) && SUCCEEDED(out->InitializeFromFilename(temp.c_str(), GENERIC_WRITE))
        && SUCCEEDED(f->CreateEncoder(GUID_ContainerFormatJpeg, nullptr, &enc.p)) && SUCCEEDED(enc->Initialize(out.p, WICBitmapEncoderNoCache))
        && SUCCEEDED(enc->CreateNewFrame(&page.p, nullptr)) && SUCCEEDED(page->Initialize(nullptr)) && SUCCEEDED(page->SetSize(side ? nh : nw, side ? nw : nh))
        && SUCCEEDED(page->SetPixelFormat(&format)) && SUCCEEDED(page->WriteSource(turn.p, nullptr)) && SUCCEEDED(page->Commit()) && SUCCEEDED(enc->Commit());
    }
    ok = ok && MoveFileExW(temp.c_str(), HomeExtrasWallpaper().c_str(), MOVEFILE_REPLACE_EXISTING);
    if (!ok) DeleteFileW(temp.c_str());
    return ok;
}
void RefreshHomeTabs();
void HomeExtrasPickWallpaper(unsigned serial) {
    if (privateWindow || smoke) return;
    Com<IFileOpenDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog.p))) || !dialog.p) return;
    const COMDLG_FILTERSPEC filter{TR(home_wallpaper_files), L"*.jpg;*.jpeg;*.png;*.bmp;*.webp;*.gif;*.tif;*.tiff"};
    dialog->SetFileTypes(1, &filter); dialog->SetTitle(TR(home_wallpaper_choose));
    if (FAILED(dialog->Show(window))) return;
    Com<IShellItem> item; LPWSTR path = nullptr;
    if (FAILED(dialog->GetResult(&item.p)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) || !path) return;
    const std::wstring from = path; CoTaskMemFree(path);
    const bool ok = HomeExtrasCopyWallpaper(from);
    Log(ok ? L"HOME wallpaper set" : L"HOME wallpaper refused: not a readable image");
    homeExtras.message = ok ? L"" : TR(home_wallpaper_failed); homeExtras.openPanel = serial;
    if (ok) RefreshHomeTabs(); else HomeExtrasPush();
}

// ---- What the page is told ---------------------------------------------------------------------------------
std::wstring HomeExtrasWide(const std::string& s) { std::wstring w; if (!NativeChrome::Downloads::FromUtf8(s, w)) w.clear(); return w; }
std::wstring HomeExtrasHex(float level) {
    const auto c = NativeChrome::Design::ToneRgb(level); wchar_t t[8];
    swprintf(t, 8, L"#%02X%02X%02X", (int)std::lround(c.r * 255), (int)std::lround(c.g * 255), (int)std::lround(c.b * 255)); return t;
}
std::wstring HomeExtrasInk(const NativeChrome::Design::Rgba& c) {
    wchar_t t[8]; swprintf(t, 8, L"#%02X%02X%02X", (int)std::lround(c.r * 255), (int)std::lround(c.g * 255), (int)std::lround(c.b * 255)); return t;
}
// « On » is the theme's success colour where the theme has one (another branch adds it), else the lavender of state.
template <class Live> auto HomeExtrasSuccess(const Live& live, int) -> decltype((void)live.success, NativeChrome::Design::Rgba{}) {
    return live.success >= 0 ? NativeChrome::Design::HexA((unsigned long)live.success, 1) : NativeChrome::Design::Lavender();
}
template <class Live> NativeChrome::Design::Rgba HomeExtrasSuccess(const Live&, long) { return NativeChrome::Design::Lavender(); }
std::wstring HomeExtrasJson(bool openPanel, bool boot) {
    namespace D = NativeChrome::Design;
    const HX::State& s = HomeExtrasState(); const auto& h = homeExtras;
    auto q = [](const std::wstring& v) { return HomeJs(v); };
    auto n = [](long long v) { return std::to_wstring(v); };
    auto b = [](bool v) { return std::wstring(v ? L"true" : L"false"); };
    auto clock = [&](const HX::Clock& c, int seconds) { return L"{\"end\":" + n(c.end) + L",\"left\":" + n(HX::Left(c, seconds, HomeExtrasNow())) + L"}"; };
    std::wstring j = L"{\"reduce\":" + b(motion.ReducedMotion()) + L",\"private\":" + b(privateWindow) + L",\"open\":" + b(openPanel) + L",\"dim\":" + n(s.dim) + L",\"blur\":" + n(s.blur)
        + L",\"hasWallpaper\":" + b(HomeExtrasHasWallpaper()) + L",\"weather\":" + b(s.weather && !privateWindow) + L",\"timer\":" + b(s.timer) + L",\"pomodoro\":" + b(s.pomodoro)
        + L",\"place\":" + q(HomeExtrasWide(s.place)) + L",\"sky\":" + q(HomeExtrasWide(h.sky)) + L",\"found\":" + q(HomeExtrasWide(h.found))
        + L",\"message\":" + q(h.message) + L",\"duration\":" + n(s.duration) + L",\"work\":" + n(s.work) + L",\"short\":" + n(s.shortBreak) + L",\"long\":" + n(s.longBreak)
        + L",\"cycles\":" + n(s.cycles) + L",\"auto\":" + b(s.autoStart) + L",\"phase\":" + n(s.phase) + L",\"done\":" + n(s.done)
        + L",\"countdown\":" + clock(s.countdown, s.duration) + L",\"pomo\":" + clock(s.pomo, s.Seconds(s.phase));
    if (!h.at.empty()) {   // the last value received stays up while offline
        const wchar_t* words[] = {TR(home_sky_clear), TR(home_sky_cloudy), TR(home_sky_fog), TR(home_sky_drizzle), TR(home_sky_rain), TR(home_sky_snow), TR(home_sky_storm)};
        j += L",\"temp\":" + n(std::lround(h.temperature)) + L",\"skyText\":" + q(words[(int)HX::SkyOf(h.code)]) + L",\"at\":" + q(TRF(home_at, h.at));
    }
    j += L",\"places\":[";
    for (size_t i = 0; i < h.places.size(); ++i) j += (i ? L"," : L"") + (L"[" + q(HomeExtrasWide(h.places[i].name)) + L"," + q(HomeExtrasWide(h.places[i].detail)) + L"]");
    j += L"]";
    if (boot) {   // once per document: the theme, the words, the picture
        const auto& family = D::FontFamily();
        const auto piece = D::ToneRgb(D::Surface::piece);
        auto lin = [](float v) { return v <= .04045f ? v / 12.92f : std::pow((v + .055f) / 1.055f, 2.4f); };
        const bool dark = 1.05f / (.2126f * lin(piece.r) + .7152f * lin(piece.g) + .0722f * lin(piece.b) + .05f) >= 4.5f;   // white reads on it
        j += L",\"theme\":{\"--fx-bg\":" + q(PieceHex()) + L",\"--fx-field\":" + q(HomeExtrasHex(D::Surface::field)) + L",\"--fx-line\":" + q(HomeExtrasHex(D::Surface::line))
            + L",\"--fx-hover\":" + q(HomeExtrasHex(D::Surface::hover)) + L",\"--fx-text\":" + q(HomeExtrasHex(D::Text::primary)) + L",\"--fx-label\":" + q(HomeExtrasHex(D::Text::label))
            + L",\"--fx-accent\":" + q(HomeExtrasInk(D::Peach())) + L",\"--fx-state\":" + q(HomeExtrasInk(D::Lavender()))
            + L",\"--fx-on\":" + q(HomeExtrasInk(HomeExtrasSuccess(D::Palette::Current(), 0))) + L",\"--fx-danger\":\"" + (dark ? L"#FF968A" : L"#B3261E") + L"\",\"--fx-scheme\":\"" + (dark ? L"dark" : L"light") + L"\""
            + L",\"--fx-r\":" + q(n(std::lround(D::Radius::control)) + L"px") + L",\"--fx-rp\":" + q(n(std::lround(D::Radius::panel)) + L"px")
            + L",\"--fx-font\":" + q((family.empty() ? std::wstring() : L"\"" + family + L"\",") + L"\"Fae Geist\",system-ui,sans-serif") + L"}";
        static const std::wstring geist = DataUri(base + L"\\assets\\fonts\\Geist.ttf", L"font/ttf", 1024 * 1024);
        j += L",\"font\":" + q(geist);
        j += L",\"words\":{";
        const std::pair<const wchar_t*, const wchar_t*> words[] = {
            {L"sheet", TR(home_sheet_title)}, {L"pick", TR(home_choose)}, {L"close", TR(home_close)}, {L"wallpaper", TR(home_wallpaper)}, {L"choose", TR(home_wallpaper_choose)}, {L"remove", TR(home_wallpaper_remove)},
            {L"dim", TR(home_dim)}, {L"blur", TR(home_blur)}, {L"widgets", TR(home_widgets)}, {L"weather", TR(home_weather)}, {L"timer", TR(home_timer)}, {L"pomodoro", TR(home_pomodoro)},
            {L"city", TR(home_city)}, {L"search", TR(home_search)}, {L"none", TR(home_city_none)}, {L"busy", TR(home_busy)}, {L"error", TR(home_offline)}, {L"retry", TR(home_retry)},
            {L"nocity", TR(home_city_choose)}, {L"credit", TR(home_weather_credit)}, {L"start", TR(home_start)}, {L"pause", TR(home_pause)}, {L"reset", TR(home_reset)}, {L"skip", TR(home_skip)},
            {L"duration", TR(home_duration)}, {L"work", TR(home_work)}, {L"short", TR(home_short)}, {L"long", TR(home_long)}, {L"cycles", TR(home_cycles)}, {L"auto", TR(home_auto)},
            {L"done", TR(home_time_up)}, {L"h", TR(home_hours)}, {L"m", TR(home_minutes)}, {L"s", TR(home_seconds)}};
        bool first = true; for (const auto& [k, v] : words) { j += (first ? L"\"" : L",\"") + std::wstring(k) + L"\":" + q(v); first = false; }
        j += L"}";
        if (HomeExtrasHasWallpaper()) j += L",\"wallpaper\":" + q(DataUri(HomeExtrasWallpaper(), L"image/jpeg", 8 * 1024 * 1024));
    }
    return j + L"}";
}
// The page's entry point is named after the token: a document that is not ours cannot define it, so nothing reaches it
// even if the tab left the home page between the check and the script.
void HomeExtrasTell(const std::shared_ptr<Tab>& t, bool boot) {
    if (!t || t->closed || !t->home || !t->view.p || HomeToken().empty()) return;
    const bool open = boot && homeExtras.openPanel == t->serial; if (open) homeExtras.openPanel = 0;
    const std::wstring call = L"window._fx" + HomeToken();
    t->view->ExecuteScript((call + L"&&" + call + L"(" + HomeExtrasJson(open, boot) + L")").c_str(), nullptr);
}
void HomeExtrasPush() { for (const auto& t : pages) HomeExtrasTell(t, false); }

// Settings › « Fond et widgets de l'accueil »: a home tab with the panel open.
void NewTab(std::wstring uri, int index, std::wstring title);
void HomeExtrasOpen() {
    NewTab(L"", -1, TR(tab_new));
    if (auto t = Active(); t && t->home) { homeExtras.openPanel = t->serial; t->homeFocus = false; }
}

// A command from a home page (already through HX::Gate).
void HomeExtrasCommand(const std::shared_ptr<Tab>& t, const std::wstring& payload) {
    if (smoke || payload.size() > 300) return;
    const std::string text = Utf8(payload);
    const auto colon = text.find(':'); const std::string name = text.substr(0, colon), arg = colon == std::string::npos ? "" : text.substr(colon + 1);
    HomeExtrasSettle();
    HX::State& s = HomeExtrasState(); auto& h = homeExtras; h.message.clear();
    if (name == "ready") { HomeExtrasForecast(false); HomeExtrasTell(t, true); HomeExtrasAlarm(); return; }
    if (name == "pick") { const unsigned serial = t->serial; Defer([serial] { HomeExtrasPickWallpaper(serial); }); return; }   // never a modal loop inside the engine's event
    if (name == "remove") { if (privateWindow) return; DeleteFileW(HomeExtrasWallpaper().c_str()); h.openPanel = t->serial; Log(L"HOME wallpaper removed"); RefreshHomeTabs(); return; }
    if (name == "set") {
        const auto c2 = arg.find(':'); if (c2 == std::string::npos || !HX::Set(s, arg.substr(0, c2), arg.substr(c2 + 1))) return;
        HomeExtrasSave(); if (arg.rfind("weather:", 0) == 0) { h.places.clear(); h.found.clear(); HomeExtrasForecast(false); }
    } else if (name == "timer" || name == "pomo") {
        if (!HX::Press(s, name, arg, HomeExtrasNow())) return;
        HomeExtrasSave();
    } else if (name == "city") {
        if (!s.weather || privateWindow || arg.size() < 2 || arg.size() > 200) return;
        static const char* hex = "0123456789ABCDEF"; std::wstring q;
        for (unsigned char c : arg) if (std::isalnum(c) && c < 128) q += (wchar_t)c; else { q += L'%'; q += (wchar_t)hex[c >> 4]; q += (wchar_t)hex[c & 15]; }
        h.places.clear(); h.found = "busy";
        HomeExtrasRequest(HomeExtrasService(L"geocoding-api.open-meteo.com") + L"/v1/search?count=6&language=" + (I18n::Current() == I18n::Locale::En ? L"en" : L"fr") + L"&name=" + q, true, "");
    } else if (name == "place") {
        long long i = 0; if (!HX::Number(arg, 0, (long long)h.places.size() - 1, i)) return;
        const auto p = h.places[(size_t)i]; s.place = p.name; s.lat = p.lat; s.lon = p.lon; h.places.clear(); h.found.clear();
        HomeExtrasSave(); HomeExtrasForecast(true);
    } else if (name == "weather") HomeExtrasForecast(true);
    else return;
    HomeExtrasAlarm(); HomeExtrasPush();
}

// ---- The ASCII drawing in the theme's colours ------------------------------------------------------------------
std::optional<NativeChrome::Design::Rgb> HomeThemeInk(const char* key);   // a « home_… » colour of fae-theme.json (extensions.h)
bool HomeThemed() {
    const auto& live = NativeChrome::Design::Palette::Current();
    for (const char* k : {"home_field_from", "home_field_to", "home_wing_from", "home_wing_to", "home_name_from", "home_name_to", "home_spark"}) if (HomeThemeInk(k)) return true;
    return live.ramp.size() >= 2 || live.peach >= 0 || live.lavender >= 0 || live.neon >= 0;
}
// The seven inks of assets/home/ascii.html as a JSON array, or « null »: Nuit violette keeps the drawing's own.
std::wstring HomeAsciiInks() {
    namespace D = NativeChrome::Design; using C = D::Rgb;
    if (privateWindow || !HomeThemed()) return L"null";
    const auto& live = D::Palette::Current(); const long glow = live.info >= 0 ? live.info : live.neon;   // « neon » lights the drawing, with « info » as its second ink
    const D::Rgba a = live.neon >= 0 ? D::HexA(live.neon) : D::Peach(), l = live.neon >= 0 ? D::HexA(glow) : D::Lavender(); const C accent{a.r, a.g, a.b}, state{l.r, l.g, l.b}, text = D::ToneRgb(D::Text::primary), piece = D::ToneRgb(D::Surface::piece);
    auto mix = [](C x, C y, float k) { return C{x.r + (y.r - x.r) * k, x.g + (y.g - x.g) * k, x.b + (y.b - x.b) * k}; };
    // On a light page the bright inks are deepened with the text's own, or the drawing fades into it.
    const float deep = .2126f * piece.r + .7152f * piece.g + .0722f * piece.b > .5f ? .4f : 0;
    const std::pair<const char*, C> inks[] = {
        {"home_field_from", mix(state, text, deep)}, {"home_field_to", mix(accent, text, deep)},
        {"home_wing_from", mix(accent, text, deep ? deep / 2 : .35f)}, {"home_wing_to", mix(accent, text, deep)},
        {"home_name_from", text}, {"home_name_to", mix(state, text, deep)}, {"home_spark", text}};
    std::wstring j = L"[";
    for (const auto& [key, derived] : inks) {
        const C c = HomeThemeInk(key).value_or(derived); j += (j.size() > 1 ? L",\"" : L"\"") + HomeExtrasInk({c.r, c.g, c.b, 1}) + L"\"";
    }
    return j + L"]";
}
// The ASCII page's own words and field, in the theme too.
std::wstring HomeAsciiStyle() {
    namespace D = NativeChrome::Design;
    if (privateWindow) return L"";
    // The field's own 2 px until the file gives « radius.field ».
    if (!HomeThemed()) return D::Radius::field == 14 ? L"" : L"<style>.recherche{border-radius:" + std::to_wstring(std::lround(D::Radius::field)) + L"px}</style>";
    return L"<style>:root{--texte:" + HomeExtrasHex(D::Text::primary) + L";--attenue:" + HomeExtrasHex(D::Text::muted) + L";--peche:" + HomeExtrasInk(D::Peach()) + L";--lavande:" + HomeExtrasInk(D::Lavender())
        + L"}.recherche,.recherche:hover{border-color:" + HomeExtrasHex(D::Surface::line) + L";border-radius:" + std::to_wstring(std::lround(D::Radius::field)) + L"px}.recherche:focus-within{border-color:var(--peche);background:" + HomeExtrasHex(D::Surface::field)
        + L"}.heure b{color:" + HomeExtrasHex(D::Text::label) + L"}::selection{background:var(--lavande);color:var(--cadre)}</style>";
}

// Adds the extras to a home document: the stylesheet (assets/home/extras.css, all the look) and the script, under the
// document's own nonce.
std::wstring HomeExtrasInject(std::wstring html) {
    if (smoke || HomeToken().empty()) return html;
    auto load = [](const wchar_t* file) { std::wstring w; const auto bytes = ReadSmallFile(base + L"\\assets\\home\\" + file, 64 * 1024); if (!NativeChrome::Downloads::FromUtf8(bytes, w)) w.clear(); return w; };
    static const std::wstring css = load(L"extras.css"), js = load(L"extras.js");
    const size_t end = html.rfind(L"</body>"); if (js.empty() || end == std::wstring::npos) return html;
    std::wstring nonce; if (const size_t at = html.find(L"nonce=\""); at != std::wstring::npos) nonce = html.substr(at + 7, html.find(L'"', at + 7) - at - 7);
    std::wstring add = L"<style>" + css + L"</style><script" + (nonce.empty() ? L"" : L" nonce=\"" + nonce + L"\"") + L">(" + js + L")(" + HomeJs(HomeToken()) + L")</script>";
    return html.insert(end, add);
}
// « Calme » in the theme: its words, its plates and its glow, once the page or the text is not Nuit violette's.
std::wstring HomeCalmStyle() {
    namespace D = NativeChrome::Design; using P = D::Rgba;
    if (privateWindow || D::Palette::Current().ramp.size() < 2) return L"";
    const std::wstring piece = HomeExtrasHex(D::Surface::piece), text = HomeExtrasHex(D::Text::primary);
    if (piece == HomeExtrasInk(P(D::HexA(D::Palette::piece))) && text == HomeExtrasInk(P(D::HexA(D::Palette::text)))) return L"";
    const auto veil = [](const wchar_t* share) { return std::wstring(L"color-mix(in srgb,var(--t) ") + share + L",transparent)"; };
    return L":root{--t:" + text + L";--t2:" + HomeExtrasHex(D::Text::muted) + L";--a:" + HomeExtrasInk(D::Peach()) + L";--bg:radial-gradient(90% 70% at 50% 108%,color-mix(in srgb,var(--a) 24%," + piece + L") 0,color-mix(in srgb,var(--a) 8%," + piece + L") 45%," + piece + L" 80%) " + piece
        + L"}body,.clock,.t,.search input,.ic.small .l{color:var(--t)}.date,.rh,.m,.search,.search input::placeholder,.search kbd{color:var(--t2)}.hello{color:var(--a)}.search input{caret-color:var(--a)}"
          L".search,.search:focus-within,.card,.ci,.dock{background-color:" + veil(L"5%") + L"}.card:hover,.tile:hover{background-color:" + veil(L"9%") + L"}.card,.dock,.search kbd{border-color:" + veil(L"12%") + L"}.sep{background:" + veil(L"12%")
        + L"}.search,.search:hover{box-shadow:inset 0 0 0 1px " + veil(L"14%") + L"}.search:focus-within{box-shadow:inset 0 0 0 1px var(--a)}.dock{box-shadow:none}a:focus-visible{outline-color:var(--a)}";
}
