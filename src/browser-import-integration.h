// Réglages › Confidentialité › « Importer depuis un navigateur… » (part of main.cpp, included near its end so
// it sees every profile-scoped global). Model, readers and rules: src/browser-import.h; plan and availability:
//
//Flow
//  1. The row opens one window dialog (src/modal.h): source select (discovered profiles + « Fichier de favoris
//     HTML… »), three checks (Favoris, Historique, Cookies — the last always disabled with the reason), and the
//     destination named in the body (this window's profile). Discovery reads directory metadata only.
//  2. « Importer » (closes = false): an HTML source first asks for the file (IFileOpenDialog). The dialog goes
//     busy and a worker thread reads the source (no global touched). The result comes back to the UI thread by
//     a posted message.
//  3. On the UI thread, only if this window still shows the same profile (workspace, profile id, data folder):
//     one profile-store transaction per category (BrowserImport::CommitBookmarks / CommitHistory). If nothing
//     could be imported the dialog stays open with the reason (retry); otherwise it closes and a summary dialog
//     reports each category honestly (terminée / partielle).
// Logs carry counts and the source brand only: never a URL, a title or a path of the person's data.
#include "browser-import.h"
#include "browser-catalog.h"
#include "import-icons.h"
#include "password-csv.h"

namespace BI = BrowserImport;
// ---- Site icons of the imported bookmarks (src/import-icons.h) --------------------------------------------------
// After a saved bookmarks import (Réglages here, the onboarding in onboarding-integration.h) the source's own icons are
// already on disk, and the sites still without one are fetched by a few worker threads. Each icon a worker saves comes
// back to the UI thread (ImportIconsMessage) as its site: that profile's negative cache forgets it and, if the profile
// is on screen, the bar, its menus and the drawer are rebuilt with it. Counts only in the log.
struct IconArrival { Workspace* owner = nullptr; std::wstring data, site; bool done = false; std::size_t fetched = 0, asked = 0; };
struct IconMailbox { std::mutex lock; std::vector<IconArrival> arrived; bool posted = false; };
// Never destroyed: a worker may still be fetching while the process runs its static destructors at exit.
IconMailbox& ImportIconMailbox() { static IconMailbox* box = new IconMailbox; return *box; }
void PostIconArrival(IconArrival a) {
    auto& box = ImportIconMailbox(); bool post = false;
    { std::lock_guard<std::mutex> guard(box.lock); if (box.arrived.size() < 4096) box.arrived.push_back(std::move(a)); if (!box.posted) box.posted = post = true; }
    if (!post) return;
    const HWND target = window;   // none yet during the onboarding: the files are on disk, read when the bar first asks
    if (!target || !PostMessageW(target, ImportIconsMessage, 0, 0)) { std::lock_guard<std::mutex> guard(box.lock); box.posted = false; }
}
struct IconFetchJob {
    std::vector<ImportIcons::Want> wants; std::wstring data; Workspace* owner = nullptr; HINTERNET session = nullptr;
    std::atomic<std::size_t> next{0}, fetched{0}; std::atomic<int> running{0};
    ~IconFetchJob() { ImportIcons::CloseSession(session); }
};
void FinishIconFetch(IconFetchJob& job) { IconArrival last; last.owner = job.owner; last.data = job.data; last.done = true; last.fetched = job.fetched; last.asked = job.wants.size(); PostIconArrival(std::move(last)); }
DWORD WINAPI IconFetchWorker(LPVOID param) {
    std::unique_ptr<std::shared_ptr<IconFetchJob>> holder(static_cast<std::shared_ptr<IconFetchJob>*>(param));
    IconFetchJob& job = **holder;
    for (std::size_t i = job.next++; i < job.wants.size(); i = job.next++) {
        const ImportIcons::Want& w = job.wants[i];
        std::string bytes;
        try { bytes = ImportIcons::Fetch(job.session, w.origin); } catch (...) { bytes.clear(); }
        if (ImportIcons::SaveOne(job.data, w.site, bytes)) { ++job.fetched; IconArrival a; a.owner = job.owner; a.data = job.data; a.site = w.site; PostIconArrival(std::move(a)); }
    }
    if (--job.running == 0) FinishIconFetch(job);
    return 0;
}
// The imported sites that still have no icon (none on disk, none remembered, none shipped): fetched in the background.
void FetchImportIcons(const std::vector<BI::Item>& roots, const wchar_t* who) {
    if (smoke || privateWindow) return;
    auto job = std::make_shared<IconFetchJob>();
    job->wants = ImportIcons::Missing(dataDir, roots, [](const std::wstring& site) { return siteIcons.count(site) > 0 || !BundledIconFile(site).empty(); });
    Log(std::wstring(who) + L" icons to fetch: " + std::to_wstring(job->wants.size()));
    if (job->wants.empty()) return;
    job->data = dataDir; job->owner = WorkspaceNow(); job->session = ImportIcons::OpenSession();
    if (!job->session) { Log(std::wstring(who) + L" icons not fetched: no network session"); return; }
    const int threads = static_cast<int>(std::min<std::size_t>(4, job->wants.size()));
    job->running = threads;
    for (int i = 0; i < threads; ++i) {
        auto* param = new std::shared_ptr<IconFetchJob>(job);
        if (HANDLE t = CreateThread(nullptr, 0, IconFetchWorker, param, 0, nullptr)) { CloseHandle(t); continue; }
        delete param;
        if (--job->running == 0) FinishIconFetch(*job);
    }
}
// UI thread: the icons the workers saved since the last message.
void ImportIconsArrived() {
    std::vector<IconArrival> arrived;
    { auto& box = ImportIconMailbox(); std::lock_guard<std::mutex> guard(box.lock); arrived.swap(box.arrived); box.posted = false; }
    std::vector<std::pair<Workspace*, std::wstring>> refresh;
    for (const IconArrival& a : arrived) {
        if (a.done) { Log(L"IMPORT icons fetched: " + std::to_wstring(a.fetched) + L" of " + std::to_wstring(a.asked)); continue; }
        if (halted || WorkspaceDead(a.owner)) continue;
        WorkspaceScope scope(a.owner);
        if (dataDir != a.data) continue;   // that profile is not in this window any more
        siteIconsMissing.erase(a.site);
        if (std::find(refresh.begin(), refresh.end(), std::make_pair(a.owner, a.data)) == refresh.end()) refresh.push_back({a.owner, a.data});
    }
    for (const auto& [owner, data] : refresh) {
        if (halted || WorkspaceDead(owner)) continue;
        WorkspaceScope scope(owner);
        if (dataDir == data && !WorkspaceParked()) BookmarksChanged();   // a parked profile rebuilds its bar when it comes back
    }
}
// The destination named in the dialog: pinned when the dialog opens, checked again when « Importer » is pressed and
// when the read comes back. If this window shows another profile at either moment, nothing is written.
struct ImportDestination {
    Workspace* owner = nullptr; std::wstring profile, data;
    static ImportDestination Now() { return {WorkspaceNow(), profileId, dataDir}; }
    bool Current() const { return !WorkspaceDead(owner) && WorkspaceNow() == owner && !WorkspaceParked() && profileId == profile && dataDir == data; }
};
struct ImportJob {
    BI::Source source; BI::Options options; BI::ReadResult result;
    ImportDestination destination;
    std::optional<HistoryArchive::ImportPlan> plan; std::wstring dataDir;   // the history's archive: written by the worker, before the rest
};
std::shared_ptr<ImportJob> importRunning;        // the worker's job (UI thread owns the pointer)
std::shared_ptr<ImportJob> importFinished;        // handed back by the worker, under importLock
std::mutex importLock;
bool importDialogOpen = false;
std::wstring importRootsOverride;                 // --import-sources <dir>: synthetic roots (tests); never set otherwise

BI::Roots ImportRoots() {
    if (!importRootsOverride.empty()) return BI::Roots{importRootsOverride + L"\\Local", importRootsOverride + L"\\Roaming"};
    return BI::DefaultRoots();
}
// The extensions of Brave's main profile (BI::MainProfile) that Fae does not have, read from their folders (manifest
// only). A click opens the Chrome Web Store page, where Fae offers to add it: nothing is copied from Brave.
std::vector<UserExtension> BraveExtensions(){
    std::vector<UserExtension> out;std::error_code ec;
    const auto brave=BI::MainProfile(BI::Discover(ImportRoots()),BI::Browser::Brave);if(!brave)return out;
    for(std::filesystem::directory_iterator it(std::filesystem::path(brave->dir+L"\\Extensions"),ec),end;!ec&&it!=end;it.increment(ec)){
        UserExtension e;e.id=it->path().filename().wstring();if(e.id.size()!=32||e.id.find_first_not_of(L"abcdefghijklmnop")!=std::wstring::npos)continue;
        std::error_code e2;for(std::filesystem::directory_iterator v(it->path(),e2),stop;!e2&&v!=stop;v.increment(e2)){EP::Manifest m;std::string error;if(!EP::ReadManifest(v->path().wstring(),m,error)||m.theme)continue;e.folder=v->path().wstring();ReadExtensionManifest(e);}
        if(!e.name.empty())out.push_back(e);}
    std::sort(out.begin(),out.end(),[](const UserExtension& a,const UserExtension& b){return _wcsicmp(a.name.c_str(),b.name.c_str())<0;});return out;
}
// Installed browsers (src/browser-catalog.h): the registration Windows lists them by; tests: a synthetic file.
std::vector<BI::Registered> ImportRegistered() {
    if (!importRootsOverride.empty()) return BI::ReadRegisteredFile(importRootsOverride + L"\\startmenuinternet.txt");
    return BI::ReadStartMenuInternet();
}
std::wstring OwnExecutable() { wchar_t path[MAX_PATH * 2]{}; const DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH * 2); return n && n < MAX_PATH * 2 ? std::wstring(path, n) : L""; }
// Logos read once per file and index (data only, see browser-catalog.h); null → the neutral glyph.
std::shared_ptr<const NativeChrome::FaviconImage> ImportLogo(const BI::Row& r) {
    static std::map<std::pair<std::wstring, int>, std::shared_ptr<const NativeChrome::FaviconImage>> cache;
    if (r.icon.empty()) return nullptr;
    const auto key = std::make_pair(r.icon, r.iconIndex);
    const auto it = cache.find(key); if (it != cache.end()) return it->second;
    auto image = BI::LoadLogo(r.icon, r.iconIndex);
    if (cache.size() < 64) cache[key] = image;
    return image;
}
std::wstring ImportProfileName() { if (const auto* p = CurrentProfile()) return p->name; return DefaultProfileLook().name; }
// The check list for a source (Favoris, Historique, Cookies), with each one's availability.
std::vector<MD::Check> ImportChecks(const BI::Source& s) {
    MD::Check bookmarks, history, cookies;
    bookmarks.label = TR(import_item_bookmarks); history.label = TR(import_item_history); cookies.label = TR(import_item_cookies);
    bookmarks.value = s.bookmarks; bookmarks.disabled = !s.bookmarks;
    bookmarks.detail = s.bookmarks ? TRF(import_bookmarks_detail, s.browser == BI::Browser::HtmlFile ? std::wstring(TR(import_source_file_short)) : std::wstring(BI::BrandName(s.browser))) : std::wstring(TR(import_bookmarks_missing));
    if (s.browser == BI::Browser::HtmlFile) { history.disabled = true; history.detail = TR(import_history_html); }
    else { history.value = s.history; history.disabled = !s.history; history.detail = s.history ? TR(import_history_detail) : TR(import_history_missing); }
    cookies.disabled = true; cookies.value = false; cookies.detail = TR(import_cookies_unavailable);
    return {bookmarks, history, cookies};
}
// `owner`: the window the picker belongs to (the onboarding window passes its own); default: the dialog or the browser window.
// `spec`: the files offered (« *.html;*.htm »), named `filter`.
std::wstring PickImportFile(HWND owner, const wchar_t* title, const std::wstring& filter, const wchar_t* spec) {
    IFileOpenDialog* dialog = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))) || !dialog) { Log(L"IMPORT file picker unavailable"); return L""; }
    FILEOPENDIALOGOPTIONS options = 0; dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST | FOS_NODEREFERENCELINKS);
    dialog->SetTitle(title);
    const COMDLG_FILTERSPEC types[] = {{filter.c_str(), spec}};
    dialog->SetFileTypes(1, types);
    std::wstring chosen; const HRESULT hr = dialog->Show(owner ? owner : modal.Window() ? modal.Window() : window);
    if (SUCCEEDED(hr)) { IShellItem* item = nullptr; PWSTR path = nullptr; if (SUCCEEDED(dialog->GetResult(&item)) && item && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) chosen = path; CoTaskMemFree(path); if (item) item->Release(); }
    else if (hr != HRESULT_FROM_WIN32(ERROR_CANCELLED)) Log(L"IMPORT file picker failed hr=" + std::to_wstring(static_cast<unsigned long>(hr)));
    dialog->Release();
    return chosen;
}
std::wstring PickBookmarksFile(HWND owner = nullptr) { return PickImportFile(owner, TR(import_pick_title), TR(import_pick_filter), L"*.html;*.htm"); }

// ---- « Importer des mots de passe (.csv)… » (Réglages › Confidentialité › Données; src/password-csv.h) -------------
// The file Chrome / Brave / Edge export: picked, read whole (32 MB at most), parsed, added to a FRESH read of this
// profile's vault (https only, an account already there never overwritten) and committed once through the profile
// store. Then one dialog gives the counts and offers to delete the file (it holds the passwords in clear): « Supprimer »
// is the default. Every copy of the file's bytes and of each password is wiped once used. The log carries counts only:
// never an address, a username, a password or the file's path.
bool ReadImportFile(const std::wstring& path, std::string& out) {
    out.clear(); HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{}; bool ok = GetFileSizeEx(f, &size) && size.QuadPart >= 0 && size.QuadPart <= (32ll << 20);
    if (ok && size.QuadPart > 0) { out.assign(static_cast<std::size_t>(size.QuadPart), '\0'); DWORD got = 0; ok = ReadFile(f, &out[0], static_cast<DWORD>(out.size()), &got, nullptr) && got == out.size(); }
    CloseHandle(f); if (!ok) PasswordCsv::Wipe(out);
    return ok;
}
void ImportPasswordsCsv(bool) {
    if (halted || privateWindow || !Vault::Active()) return;
    const std::wstring path = PickImportFile(nullptr, TR(pwcsv_pick_title), TR(pwcsv_pick_filter), L"*.csv");
    if (path.empty() || halted || !Vault::Active()) return;   // the picker ran a message loop: checked again
    std::string bytes; std::vector<PasswordCsv::Row> rows;
    if (!ReadImportFile(path, bytes)) { Log(L"VAULT csv import: file not read"); VaultNotice(TR(pwcsv_title), TR(pwcsv_unreadable)); return; }
    const bool parsed = PasswordCsv::Parse(bytes, rows); PasswordCsv::Wipe(bytes);
    if (!parsed) { Log(L"VAULT csv import: not a passwords file"); VaultNotice(TR(pwcsv_title), TR(pwcsv_not_passwords)); return; }
    if (!LoadVault(TR(pwcsv_title))) { PasswordCsv::Wipe(rows); return; }   // F11: a fresh read; busy or damaged is said
    const std::size_t total = rows.size();
    const auto counts = PasswordCsv::Import(vault, rows, NativeChrome::DownloadsUI::UnixNowMs());   // wipes every password
    if (counts.imported) {
        const auto res = Vault::Commit(VaultDir(), VaultFile(), vaultBase, vault);
        if (res != ProfileStore::Result::Written && res != ProfileStore::Result::Unchanged) {
            vault = vaultBase; Log(L"VAULT csv import: NOT saved (busy, damaged or unknown file)");   // F5: memory back to the file
            VaultNotice(TR(pwcsv_title), res == ProfileStore::Result::Busy ? TR(vault_busy) : TR(vault_write_failed)); return;
        }
    }
    Log(L"VAULT csv import: " + std::to_wstring(total) + L" rows, " + std::to_wstring(counts.imported) + L" imported, " + std::to_wstring(counts.skipped) + L" skipped");
    MD::Spec s; s.scope = MD::Scope::Window; s.automationId = L"ImportPasswordsDone";
    s.title = TRP(pwcsv_imported, counts.imported) + L", " + TRP(pwcsv_skipped, counts.skipped) + L".";
    s.body = TR(pwcsv_delete_body);
    s.buttons = {MD::Make(MD::CancelButton, TR(pwcsv_keep), MD::Role::Secondary, false, true, false, L"DialogKeep"),
                 MD::Make(MD::AcceptButton, TR(common_delete), MD::Role::Primary, true, false, true, L"DialogDelete")};
    AskModal(std::move(s), nullptr, [path](const MD::Result& r) {
        if (r.button != MD::AcceptButton) { Log(L"VAULT csv import: file kept"); return; }
        if (DeleteFileW(path.c_str())) Log(L"VAULT csv import: file deleted");
        else { Log(L"VAULT csv import: file NOT deleted, error " + std::to_wstring(GetLastError())); VaultNotice(TR(pwcsv_title), TR(pwcsv_delete_failed)); }
    });
}
// ---- Test seam (E2E only; compiled out of release-channel builds) ------------------------------------------------
// `--import-hold read|snapshot` (with --import-sources): the worker stops right after the read (« read ») or right
// after the private database snapshot is taken (« snapshot »), sets the named event
// Local\\browser-import-reached-<pid> and waits for Local\\browser-import-release-<pid> (60 s at most). A test can thus
// switch profile, delete one or close the window at a known point of the import. No flag: no wait, no event.
std::wstring importHold;
#ifndef BROWSER_CHANNEL_RELEASE
void ImportHoldPoint(const wchar_t* phase) {
    if (importHold != phase) return;
    const std::wstring pid = std::to_wstring(GetCurrentProcessId());
    HANDLE reached = CreateEventW(nullptr, TRUE, FALSE, (L"Local\\browser-import-reached-" + pid).c_str());
    HANDLE release = CreateEventW(nullptr, TRUE, FALSE, (L"Local\\browser-import-release-" + pid).c_str());
    if (reached) SetEvent(reached);
    if (release) WaitForSingleObject(release, 60000);
    if (reached) CloseHandle(reached);
    if (release) CloseHandle(release);
}
#else
void ImportHoldPoint(const wchar_t*) {}
#endif
DWORD WINAPI ImportWorker(LPVOID param) {
    std::unique_ptr<std::shared_ptr<ImportJob>> job(static_cast<std::shared_ptr<ImportJob>*>(param));
#ifndef BROWSER_CHANNEL_RELEASE
    if (importHold == L"snapshot") BI::SnapshotTakenForTest() = [] { ImportHoldPoint(L"snapshot"); };
#endif
    if ((*job)->plan) {   // second round (ImportFinished): the archive
        HistoryArchive::ArchiveImport((*job)->dataDir, *(*job)->plan);
        HWND to = window; { std::lock_guard<std::mutex> guard(importLock); importFinished = *job; }
        if (to) PostMessageW(to, ImportMessage, 0, 0);
        return 0;
    }
    try { (*job)->result = BI::Read((*job)->source, (*job)->options); }
    catch (const std::bad_alloc&) {   // a huge source: refused as too large, the worker still reports back (SEC-17)
        (*job)->result = BI::ReadResult{};
        if ((*job)->options.bookmarks) (*job)->result.bookmarks.failure = BI::Failure::TooLarge;
        if ((*job)->options.history) (*job)->result.history.failure = BI::Failure::TooLarge;
    }
    ImportHoldPoint(L"read");
    HWND target = window;
    { std::lock_guard<std::mutex> guard(importLock); importFinished = *job; }
    if (target) PostMessageW(target, ImportMessage, 0, 0);
    return 0;
}
void StartImport(const std::vector<BI::Source>& sources, const ImportDestination& destination) {
    if (importRunning || !modalOpen) return;
    if (!destination.Current()) { Log(L"IMPORT not started: the profile changed since the dialog opened"); modal.SetError(TR(import_profile_changed)); return; }
    const MD::Result now = modal.Snapshot();
    if (now.select < 0 || now.select >= static_cast<int>(sources.size())) return;
    BI::Source source = sources[static_cast<std::size_t>(now.select)];
    if (!source.bookmarks && !source.history) return;   // a row that only says why it is unavailable (never selectable)
    const bool bookmarks = now.checks.size() > 0 && now.checks[0] && source.bookmarks;
    const bool history = now.checks.size() > 1 && now.checks[1] && source.history;
    if (!bookmarks && !history) { modal.SetError(TR(import_none_selected)); return; }
    if (source.browser == BI::Browser::HtmlFile) {
        source.dir = PickBookmarksFile();
        if (source.dir.empty()) return;   // cancelled: the dialog stays as it was
        if (!destination.Current()) { modal.SetError(TR(import_profile_changed)); return; }   // switched while the file dialog was open
    }
    auto job = std::make_shared<ImportJob>();
    job->source = source; job->options.bookmarks = bookmarks; job->options.history = history;
    job->destination = destination;
    modal.SetBusy(true, TR(import_busy));
    importRunning = job;
    auto* param = new std::shared_ptr<ImportJob>(job);
    // Generous stack: the source's folders are walked recursively (bounded to 256 levels).
    HANDLE t = CreateThread(nullptr, 16u << 20, ImportWorker, param, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
    if (!t) { delete param; importRunning.reset(); modal.SetBusy(false); modal.SetError(TRF(import_result_failed, TR(import_title), TR(import_failure_unreadable))); return; }
    CloseHandle(t);
    Log(std::wstring(L"IMPORT started from ") + (source.browser == BI::Browser::HtmlFile ? L"html" : BI::BrandName(source.browser)) + (bookmarks ? L" bookmarks" : L"") + (history ? L" history" : L""));
}
std::wstring ImportCountsLog(const BI::Counts& c) {
    return L"imported=" + std::to_wstring(c.imported) + L" present=" + std::to_wstring(c.present) + L" unsupported=" + std::to_wstring(c.unsupported) + L" full=" + std::to_wstring(c.full) + L" deep=" + std::to_wstring(c.deep) + L" folders=" + std::to_wstring(c.folders);
}
void ImportFinished() {
    std::shared_ptr<ImportJob> job;
    { std::lock_guard<std::mutex> guard(importLock); job = std::move(importFinished); }
    if (!job || job != importRunning) return;
    importRunning.reset();
    const bool dialog = modalOpen && importDialogOpen;
    // The destination is the profile named in the dialog; if this window shows another one now, nothing is written.
    if (!job->destination.Current()) {
        Log(L"IMPORT cancelled: the profile changed, nothing written");
        if (dialog) { modal.SetBusy(false); modal.SetError(TR(import_profile_changed)); }
        return;
    }
    if (!dialog) { Log(L"IMPORT cancelled: dialog closed, nothing written"); return; }
    const BI::Source& s = job->source; const auto now = NativeChrome::DownloadsUI::UnixNowMs();
    // A long history goes to its archive on the worker first: seconds, during which the window stayed frozen.
    if (job->options.history && job->result.history.failure == BI::Failure::None && !job->plan) {
        job->plan = HistoryArchive::PlanImport(job->result.history.visits, job->result.history.beyond, now, [](const std::wstring& u) { return SearchResultPage(u); });
        job->dataDir = dataDir; importRunning = job; auto* param = new std::shared_ptr<ImportJob>(job);
        if (HANDLE t = CreateThread(nullptr, 0, ImportWorker, param, 0, nullptr)) { CloseHandle(t); return; }
        delete param; importRunning.reset(); HistoryArchive::ArchiveImport(dataDir, *job->plan);
    }
    std::vector<std::wstring> lines; bool anySaved = false, anyFailed = false, anyLeft = false; std::wstring firstError;   // anyLeft: entries not imported (limit, depth)
    auto failed = [&](const wchar_t* category, const std::wstring& why) {
        anyFailed = true; const std::wstring line = TRF(import_result_failed, category, why); lines.push_back(line); if (firstError.empty()) firstError = line;
    };
    if (job->options.bookmarks) {
        const auto& r = job->result.bookmarks;
        if (r.failure != BI::Failure::None) { failed(TR(import_item_bookmarks), BI::FailureText(r.failure, s)); Log(L"IMPORT bookmarks read failed " + std::to_wstring(static_cast<int>(r.failure))); }
        else {
            std::map<BM::Id, BM::Id> remap;
            // Identities first, bookmarks second, one transaction (src/browser-import.h CommitBookmarks): no identity, no import.
            auto c = BI::CommitBookmarks(dataDir, BookmarksFile(), dataDir + L"\\bookmark-imports", bookmarksBase, bookmarks, s, r.roots, now, nullptr, &remap);
            if (!remap.empty()) bookmarkUndo.clear();   // as SaveBookmarks: ids taken in another window were remapped
            c.counts.unreadable = r.ignored;
            if (c.Saved()) {
                anySaved = true; bookmarksSaveFailed = false; if (c.counts.Left()) anyLeft = true;
                if (!bookmarks.Find(lastFolder)) lastFolder = BM::BarRoot;
                lines.push_back(TRF(import_result_bookmarks, BI::CountsText(c.counts)));
                // The source's own icons of these sites, on disk before the bar is rebuilt (src/import-icons.h).
                const std::vector<std::wstring> icons = ImportIcons::Save(dataDir, r.icons);
                for (const auto& site : icons) siteIconsMissing.erase(site);
                Log(L"IMPORT bookmarks saved " + ImportCountsLog(c.counts) + L" ignored=" + std::to_wstring(r.ignored) + L" icons=" + std::to_wstring(icons.size()));
                BookmarksChanged();
                FetchImportIcons(r.roots, L"IMPORT");
            } else { failed(TR(import_item_bookmarks), c.identity == BI::Identity::Newer ? TR(import_map_newer) : c.identity == BI::Identity::Damaged ? TR(import_map_damaged) : c.identity == BI::Identity::Full ? TR(import_map_full) : TR(import_save_failed)); Log(L"IMPORT bookmarks save failed result=" + std::to_wstring(static_cast<int>(c.result)) + L" identity=" + std::to_wstring(static_cast<int>(c.identity))); }
        }
    }
    if (job->options.history) {
        const auto& r = job->result.history;
        if (r.failure != BI::Failure::None) { failed(TR(import_item_history), BI::FailureText(r.failure, s)); Log(L"IMPORT history read failed " + std::to_wstring(static_cast<int>(r.failure))); }
        else {
            auto c = HistoryArchive::CommitPlan(dataDir, HistoryFile(), historyBase, history, *job->plan);
            if (c.Saved()) {
                anySaved = true; c.counts.unreadable = r.ignored; if (c.counts.Left()) anyLeft = true;
                lines.push_back(TRF(import_result_history, BI::CountsText(c.counts)));
                Log(L"IMPORT history saved " + ImportCountsLog(c.counts) + L" ignored=" + std::to_wstring(r.ignored));
                if (!WorkspaceParked()) historyPage.Changed();
            } else { failed(TR(import_item_history), TR(import_save_failed)); Log(L"IMPORT history save failed result=" + std::to_wstring(static_cast<int>(c.result))); }
        }
    }
    if (!anySaved) {   // nothing changed anywhere: the dialog stays, with the reason, for a retry
        modal.SetBusy(false); modal.SetError(firstError);
        return;
    }
    if (s.browser != BI::Browser::HtmlFile) lines.push_back(TR(import_result_cookies));
    modal.Finish(MD::AcceptButton);
    MD::Spec r; r.kind = MD::Kind::Generic; r.scope = MD::Scope::Window; r.automationId = L"ImportResult";
    const bool partial = anyFailed || anyLeft;
    r.title = partial ? TR(import_partial_title) : TR(import_done_title);
    for (const auto& l : lines) { if (!r.body.empty()) r.body += L"\n"; r.body += l; }
    r.buttons = {MD::Make(MD::AcceptButton, TR(common_ok), MD::Role::Primary, true, true, true, L"DialogOk")};
    AskModal(std::move(r), nullptr, [](const MD::Result&) {});
    accessibility.Notify('S', (partial ? TR(import_partial_title) : TR(import_done_title)), L"Import");   // i18n-exempt: UIA activity id
}
void ShowImportDialog(bool keyboard, bool html) {
    if (smoke || privateWindow || importDialogOpen || importRunning) return;
    keyboardModality = keyboard;
    const std::vector<BI::Row> rows = BI::Catalog(ImportRegistered(), BI::Discover(ImportRoots()), OwnExecutable());
    auto sources = std::make_shared<std::vector<BI::Source>>();
    size_t ready = 0, recoverable = 0, unavailable = 0;
    for (const auto& r : rows) { sources->push_back(r.source); if (r.state == BI::RowState::Ready) ++ready; else if (r.state == BI::RowState::Recoverable) ++recoverable; else if (!r.Available()) ++unavailable; }
    Log(L"IMPORT dialog: " + std::to_wstring(ready) + L" profiles, " + std::to_wstring(recoverable) + L" recoverable, " + std::to_wstring(unavailable) + L" browsers unavailable");
    MD::Spec s; s.kind = MD::Kind::Generic; s.scope = MD::Scope::Window; s.automationId = L"ImportBrowserData";
    s.title = TR(import_title); s.body = TRF(import_destination, ImportProfileName());
    s.hasSelect = true; s.select.label = TR(import_source_label); s.select.index = BI::FirstAvailable(rows);
    for (const auto& r : rows) {
        s.select.options.push_back(BI::RowLabel(r)); s.select.descriptions.push_back(BI::RowDetail(r)); s.select.disabled.push_back(!r.Available());
        s.select.images.push_back(ImportLogo(r)); s.select.icons.push_back(r.state == BI::RowState::Html ? L"file" : L"favicon");   // i18n-exempt: icon names
    }
    if (html) for (std::size_t i = 0; i < rows.size(); ++i) if (rows[i].state == BI::RowState::Html) s.select.index = static_cast<int>(i);
    s.select.checks = [sources](int i) { return ImportChecks((*sources)[static_cast<std::size_t>(std::clamp(i, 0, static_cast<int>(sources->size()) - 1))]); };
    s.checks = ImportChecks((*sources)[static_cast<std::size_t>(s.select.index)]);
    s.buttons = {MD::Make(MD::CancelButton, TR(common_cancel), MD::Role::Secondary, false, true, false, L"DialogCancel"),
                 MD::Make(MD::AcceptButton, TR(import_action), MD::Role::Primary, true, false, true, L"DialogImport")};
    s.buttons[1].closes = false;
    s.onButton = [sources, destination = ImportDestination::Now()](int id) { if (id == MD::AcceptButton) StartImport(*sources, destination); };
    importDialogOpen = true;
    AskModal(std::move(s), nullptr, [](const MD::Result&) { importDialogOpen = false; });
}
// Réglages › Favoris › « Exporter » : the whole tree as a Netscape bookmarks file, where the person says.
void ExportBookmarks(bool keyboard) {
    if (smoke || halted) return;
    keyboardModality = keyboard;
    IFileSaveDialog* dialog = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))) || !dialog) { Log(L"EXPORT file picker unavailable"); return; }
    const COMDLG_FILTERSPEC types[] = {{TR(import_pick_filter), L"*.html;*.htm"}};
    dialog->SetFileTypes(1, types); dialog->SetDefaultExtension(L"html"); dialog->SetTitle(TR(export_pick_title)); dialog->SetFileName(L"bookmarks.html");
    std::wstring chosen;
    if (SUCCEEDED(dialog->Show(window))) { IShellItem* item = nullptr; PWSTR path = nullptr; if (SUCCEEDED(dialog->GetResult(&item)) && item && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) chosen = path; CoTaskMemFree(path); if (item) item->Release(); }
    dialog->Release();
    if (chosen.empty()) return;
    const bool ok = ProfileStore::WriteAtomic(chosen, BI::ExportHtmlBookmarks(bookmarks));
    Log(ok ? L"EXPORT bookmarks written" : L"EXPORT bookmarks NOT written");
    ShowBookmarkNotice(ok ? TR(export_done) : TR(export_failed));
}
// A folder an import created: the folder map names that very folder (a validated candidate: same id, kind and time in
// `s`). A folder merely inside an imported one is the person's, even empty (review 9ef33c5). Read-only; never a root.
bool ImportOwnedFolder(const BM::Store& s, BM::Id id) {
    const BM::Node* n = s.Find(id);
    if (!n || n->kind != BM::Kind::Folder || BM::Store::IsRoot(id) || privateWindow) return false;
    std::string bytes; bool known = false, complete = false;
    { ProfileStore::Lock lock(dataDir); if (!lock.Held() || !ProfileStore::ReadAll(dataDir + L"\\bookmark-imports", bytes)) return false; }   // recursive: fine inside the save
    const BI::FolderMap map = BI::FolderMap::Read(bytes, &known, &complete);
    if (!known || !complete) return false;
    return map.Names(s, id);
}
// ---- `--import-brave` (command line, no window) ------------------------------------------------------------------
// Brave's main profile (« Default », else the last used) into the profile this executable opens (--profile, else the default one): its default
// search engine and zoom per site (from « Preferences », copied into memory), its bookmarks, then its whole history (from a copy
// of « History »), through the dialog's own reads and commits: a second run adds nothing twice. Brave may stay open.
// NEVER read: Web Data (the keywords made by hand live there only: said, not imported), Login Data, Cookies.
// `--import-brave-bookmarks`: the same without the history. The log and the output carry counts only, never an address.
// The bar's sites without an icon are fetched (bounded: 40 sites, 45 s).
// Exit code: 0 imported (or nothing new), 1 no Brave profile, 2 a part failed (the others are done).
bool ReadBravePreferences(const BI::Source& brave, StrictJson::Value& prefs) {
    std::string bytes; const bool read = BI::ReadFileBounded(brave.dir + L"\\Preferences", 64u << 20, bytes) == BI::Failure::None;   // copied whole into memory, never locked: no file left behind
    StrictJson::Limits limits; limits.maxBytes = 64u << 20; limits.maxStringBytes = 16u << 20; limits.maxItems = 4u << 20; limits.maxDepth = 64; limits.allowBom = true;
    return read && StrictJson::Parse(bytes, prefs, nullptr, limits) && prefs.IsObject();
}
// Its zoom per site (partition.per_host_zoom_levels, level -> factor 1.2 ^ level) merged into this profile's site-zoom
// file (Brave's value wins for a site both know). The number of sites read, -1 when they could not be saved.
int ImportBraveZoom(const StrictJson::Value& prefs) {
    SiteZoom::Map from; const int n = SiteZoom::FromPreferences(prefs, from);
    ProfileStore::Lock lock(dataDir); if (!lock.Held()) return -1;
    std::string mine; if (!ProfileStore::ReadAll(SiteZoomFile(), mine)) return -1; auto map = SiteZoom::Parse(mine);
    for (const auto& [host, f] : from) map[host] = f;
    if (!ProfileStore::WriteAtomic(SiteZoomFile(), SiteZoom::Serialize(map))) return -1;
    siteZoomCache.valid = false;
    return n;
}
std::size_t FoldersIn(const BI::Item& it) { std::size_t n = 0; for (const auto& c : it.children) if (c.folder) n += 1 + FoldersIn(c); return n; }
int ImportBraveCli(bool withHistory) {
    const auto say = [](const std::wstring& line) { Switchover::Say(line); };
    const std::vector<BI::Source> all = BI::Discover(ImportRoots());
    const auto brave = BI::MainProfile(all, BI::Browser::Brave);
    if (!brave) { Log(L"IMPORT command line: no Brave profile"); say(TR(cli_import_none)); return 1; }
    int code = 0;
    const auto failed = [&](const wchar_t* what, const std::wstring& why) { code = 2; say(TRF(cli_import_failed, what, why)); };
    say(TRF(cli_import_title, ImportProfileName()));
    LoadSettings();
    BI::Options options; options.bookmarks = brave->bookmarks; options.history = withHistory && brave->history;
    BI::ReadResult read;
    try { read = BI::Read(*brave, options); }
    catch (const std::bad_alloc&) { read = BI::ReadResult{}; read.bookmarks.failure = read.history.failure = BI::Failure::TooLarge; }
    if (options.bookmarks) {
        const auto& r = read.bookmarks;
        if (r.failure != BI::Failure::None) { failed(TR(import_item_bookmarks), BI::FailureText(r.failure, *brave)); Log(L"IMPORT command line: bookmarks read failed " + std::to_wstring(static_cast<int>(r.failure))); }
        else {
            LoadBookmarks(); std::map<BM::Id, BM::Id> remap;
            const auto c = BI::CommitBookmarks(dataDir, BookmarksFile(), dataDir + L"\\bookmark-imports", bookmarksBase, bookmarks, *brave, r.roots, NativeChrome::DownloadsUI::UnixNowMs(), nullptr, &remap);
            if (!c.Saved()) { failed(TR(import_item_bookmarks), TR(import_save_failed)); Log(L"IMPORT command line: bookmarks save failed result=" + std::to_wstring(static_cast<int>(c.result)) + L" identity=" + std::to_wstring(static_cast<int>(c.identity))); }
            else {
                std::size_t bar = 0, other = 0, folders = 0;
                for (const auto& root : r.roots) { (root.key == "bookmark_bar" ? bar : other) += BI::detail::Links(root); folders += FoldersIn(root); }
                say(TRF(cli_import_bookmarks, std::to_wstring(bar), std::to_wstring(other), std::to_wstring(folders), BI::CountsText(c.counts)));
                const std::size_t icons = ImportIcons::Save(dataDir, r.icons).size(); std::size_t fetched = 0;
                const auto wants = ImportIcons::Missing(dataDir, r.roots, [](const std::wstring& site) { return !BundledIconFile(site).empty(); }, 40);
                if (!wants.empty()) {
                    HINTERNET session = ImportIcons::OpenSession(); const ULONGLONG until = GetTickCount64() + 45000;
                    for (const auto& w : wants) { if (GetTickCount64() > until) break; std::string bytes; try { bytes = ImportIcons::Fetch(session, w.origin); } catch (...) { bytes.clear(); } if (ImportIcons::SaveOne(dataDir, w.site, bytes)) ++fetched; }
                    ImportIcons::CloseSession(session);
                }
                Log(L"IMPORT command line: bookmarks bar=" + std::to_wstring(bar) + L" other=" + std::to_wstring(other) + L" " + ImportCountsLog(c.counts) + L" icons=" + std::to_wstring(icons) + L" fetched=" + std::to_wstring(fetched));
            }
        }
    }
    if (options.history) {
        const auto& r = read.history;
        if (r.failure != BI::Failure::None) { failed(TR(import_item_history), BI::FailureText(r.failure, *brave)); Log(L"IMPORT command line: history read failed " + std::to_wstring(static_cast<int>(r.failure))); }
        else {
            LoadHistory();
            const auto c = HistoryArchive::CommitImport(dataDir, HistoryFile(), historyBase, history, r.visits, r.beyond, NativeChrome::DownloadsUI::UnixNowMs(), [](const std::wstring& u) { return SearchResultPage(u); });
            if (!c.Saved()) { failed(TR(import_item_history), TR(import_save_failed)); Log(L"IMPORT command line: history save failed result=" + std::to_wstring(static_cast<int>(c.result))); }
            else { say(TRF(cli_import_history, std::to_wstring(r.visits.size() + r.beyond), BI::CountsText(c.counts))); Log(L"IMPORT command line: history read=" + std::to_wstring(r.visits.size()) + L" " + ImportCountsLog(c.counts)); }
        }
    }
    StrictJson::Value prefs;
    if (!ReadBravePreferences(*brave, prefs)) { failed(TR(cli_import_zooms_label), TR(import_failure_unreadable)); Log(L"IMPORT command line: Preferences not read"); }
    else {
        if (const int zooms = ImportBraveZoom(prefs); zooms < 0) { failed(TR(cli_import_zooms_label), TR(import_save_failed)); Log(L"IMPORT command line: zoom per site not saved"); }
        else { say(TRF(cli_import_zooms, std::to_wstring(zooms))); Log(L"IMPORT command line: zoom per site sites=" + std::to_wstring(zooms)); }
        BrowserSettings::Engine engine{}; std::wstring custom, keyword;
        if (Switchover::EngineFromPreferences(prefs, engine, custom, keyword)) {
            if (settings.engine != engine || (engine == BrowserSettings::Engine::Custom && settings.customSearch != custom)) { settings.engine = engine; if (!custom.empty()) settings.customSearch = custom; SaveSettings(); }
            const std::wstring name = BrowserSettings::Info(engine).name;
            say(TRF(cli_import_engine, keyword.empty() ? name : name + L" (" + keyword + L")")); Log(L"IMPORT command line: search engine " + name);
        }
        say(TR(cli_import_keywords));
    }
    HistoryArchive::Queue().Stop();
    return code;
}
