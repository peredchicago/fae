#pragma once
// The WHOLE browsing history of a profile: every page ever visited or imported, without a limit,
// in <data>\history-archive (SQLite, Windows' own winsqlite3.dll, already used to read other browsers).
//
// Why beside `history` and not instead: AddressBar::History (at most 1,000 pages, in memory, rewritten whole at each
// visit) is what the address bar, the new tab page and the merges between windows read; it stays exactly as fast. An
// imported history has tens of thousands of pages: read, merged and rewritten on the UI thread at every navigation it
// would cost the fluidity. The archive takes one small row per visit, written by a background thread, and is read only
// by the History panel (a page of rows at a time) and by the removals.
//
// Rules
//  * Visits and titles are queued (Visit, Title) and written in one transaction 300 ms later. Seed: the 1,000 pages in
//    memory at start, applied as « at least this » (nothing is written when nothing is missing): an archive that is
//    absent, was moved aside, or missed the last moments before a crash repairs itself.
//  * Removals (Take, Wipe) first write what is queued, then delete at once, on the caller's thread.
//  * Another window's removals hold for all: one file, one truth. A connection never outlives its operation, so a
//    profile's folder can always be deleted.
//  * A private window or the smoke run never calls any of this (the host checks).
//  * secure_delete: an erased row is overwritten in the file.
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "address.h"
#include "browser-import.h"

namespace HistoryArchive {
namespace Sql = BrowserImport::Sql;
using AddressBar::Visit;

inline std::wstring File(const std::wstring& dataDir) { return dataDir + L"\\history-archive"; }

// When each page was in front of the person (`spans`: page id, start, stop, Unix ms), for the history's
// timeline. Joined to `pages`: without its page a span says nothing, and it is erased with it (Take, Wipe). The small
// picture of a page (page-picture.h) is a file named by the same id, erased with it too.
struct Span { std::wstring url, title; int visits = 1; std::int64_t start = 0, stop = 0; };   // stop == start: a moment
inline std::wstring PictureDir(const std::wstring& dataDir) { return dataDir + L"\\page-pictures"; }

// The write side of the API (the import only reads): loaded once from the same system library.
struct Api {
    int(__stdcall* bind_text16)(Sql::sqlite3_stmt*, int, const void*, int, void(__stdcall*)(void*)) = nullptr;
    int(__stdcall* bind_int64)(Sql::sqlite3_stmt*, int, long long) = nullptr;
    int(__stdcall* reset)(Sql::sqlite3_stmt*) = nullptr;
    bool Ready() const { return Sql::Get().Ready() && bind_text16 && bind_int64 && reset; }
};
inline const Api& Get() {
    static const Api api = [] {
        Api a; const HMODULE dll = Sql::Get().dll; if (!dll) return a;
        auto get = [&](auto& fn, const char* name) { fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(reinterpret_cast<void*>(GetProcAddress(dll, name))); };
        get(a.bind_text16, "sqlite3_bind_text16"); get(a.bind_int64, "sqlite3_bind_int64"); get(a.reset, "sqlite3_reset");
        return a;
    }();
    return api;
}

class Query {
public:
    Query(Sql::sqlite3* db, const std::string& sql) { rc_ = Sql::Get().prepare_v2(db, sql.c_str(), -1, &s_, nullptr); }
    ~Query() { if (s_) Sql::Get().finalize(s_); }
    Query(const Query&) = delete; Query& operator=(const Query&) = delete;
    explicit operator bool() const { return rc_ == Sql::OK && s_; }
    Query& Text(int at, const std::wstring& v) { Get().bind_text16(s_, at, v.c_str(), static_cast<int>(v.size() * sizeof(wchar_t)), reinterpret_cast<void(__stdcall*)(void*)>(static_cast<INT_PTR>(-1))); return *this; }   // copied by SQLite
    Query& Int(int at, std::int64_t v) { Get().bind_int64(s_, at, v); return *this; }
    bool Row() { return (rc_ = Sql::Get().step(s_)) == Sql::ROW; }
    bool Run() { rc_ = Sql::Get().step(s_); const bool ok = rc_ == Sql::DONE || rc_ == Sql::ROW; Get().reset(s_); return ok; }
    bool Done() const { return rc_ == Sql::DONE; }   // after Row() said false: the end, not an error
    std::wstring GetText(int col) const {
        const auto& a = Sql::Get(); const auto* p = static_cast<const wchar_t*>(a.column_text16(s_, col)); if (!p) return L"";
        return std::wstring(p, static_cast<std::size_t>(a.column_bytes16(s_, col)) / sizeof(wchar_t));
    }
    Sql::sqlite3_stmt* Raw() const { return s_; }
    std::int64_t GetInt(int col) const { return Sql::Get().column_int64(s_, col); }
private:
    Sql::sqlite3_stmt* s_ = nullptr; int rc_ = 0;
};

// A page is one row: its id is a 64-bit hash (FNV-1a) of AddressBar::Key, so no second copy of the address is needed as an index.
inline std::int64_t IdOf(const std::wstring& url) {
    std::uint64_t h = 1469598103934665603ull;
    for (wchar_t c : AddressBar::Key(url)) { h = (h ^ (c & 0xFF)) * 1099511628211ull; h = (h ^ (c >> 8)) * 1099511628211ull; }
    return static_cast<std::int64_t>(h);
}
inline std::wstring PictureFile(const std::wstring& dataDir, const std::wstring& url) { wchar_t name[24]; swprintf(name, 24, L"%016llx.jpg", static_cast<unsigned long long>(IdOf(url))); return PictureDir(dataDir) + L"\\" + name; }
inline void ErasePictures(const std::wstring& dataDir) {
    const auto dir = PictureDir(dataDir); WIN32_FIND_DATAW f{}; HANDLE h = FindFirstFileW((dir + L"\\*.jpg").c_str(), &f); if (h == INVALID_HANDLE_VALUE) return;
    do DeleteFileW((dir + L"\\" + f.cFileName).c_str()); while (FindNextFileW(h, &f)); FindClose(h); RemoveDirectoryW(dir.c_str());
}
inline std::wstring HostOf(const std::wstring& url) { AddressBar::Parts p; return AddressBar::Split(url, p) && (p.scheme == L"https" || p.scheme == L"http") ? AddressBar::ReadableHost(p.host) : L""; }
// Lower case of every script (« É » too): what is stored to be searched and the words searched go through the same.
inline std::wstring Fold(std::wstring s) { if (!s.empty()) CharLowerBuffW(&s[0], static_cast<DWORD>(s.size())); return s; }
inline std::wstring Clean(std::wstring s) { for (auto& c : s) if (c < 0x20) c = L' '; return s; }

class Db {
public:
    // create = false: an absent archive is not made (Exists() false). A damaged file is set aside by a writer
    // (« history-archive.damaged-… », as the profile store does) and a new one is started; the pages in memory seed it.
    Db(const std::wstring& dataDir, bool create) {
        const std::wstring file = File(dataDir);
        if (!Get().Ready() || (!create && GetFileAttributesW(file.c_str()) == INVALID_FILE_ATTRIBUTES)) return;
        const int rc = Open(file, create);
        if (create && ((rc & 0xFF) == Sql::CORRUPT || (rc & 0xFF) == Sql::NOTADB)) {
            Close();
            if (MoveFileExW(file.c_str(), (file + L".damaged-" + std::to_wstring(GetTickCount64())).c_str(), 0)) Open(file, true);
        }
    }
    ~Db() { Close(); }
    Db(const Db&) = delete; Db& operator=(const Db&) = delete;
    explicit operator bool() const { return db_ && ready_; }
    Sql::sqlite3* get() const { return db_; }
    bool Exec(const char* sql) { return (last_ = Sql::Get().exec(db_, sql, nullptr, nullptr, nullptr)) == Sql::OK; }
private:
    int Open(const std::wstring& file, bool create) {
        const auto& a = Sql::Get();
        last_ = a.open_v2(Sql::FileUri(file, "").c_str(), &db_, Sql::OPEN_READWRITE | (create ? 0x4 /* CREATE */ : 0) | Sql::OPEN_URI | Sql::OPEN_NOMUTEX | Sql::OPEN_PRIVATECACHE, nullptr);
        if (last_ != Sql::OK) return last_;
        a.busy_timeout(db_, create ? 5000 : 250);   // a reader (the panel) never waits long for a writer
        if (!Exec("PRAGMA secure_delete=ON; PRAGMA synchronous=NORMAL; PRAGMA temp_store=MEMORY; PRAGMA mmap_size=134217728; PRAGMA cache_size=-16000")) return last_;
        std::int64_t version = -1;
        { Query q(db_, "PRAGMA user_version"); if (q && q.Row()) version = q.GetInt(0); else { Query probe(db_, "SELECT count(*) FROM sqlite_master"); return last_ = Sql::CORRUPT; } }
        if (version == 0 && create) {
            if (!Exec("BEGIN IMMEDIATE; CREATE TABLE IF NOT EXISTS pages(id INTEGER PRIMARY KEY, url TEXT NOT NULL, host TEXT NOT NULL, title TEXT NOT NULL, text TEXT NOT NULL, visits INTEGER NOT NULL, last INTEGER NOT NULL);"
                      "CREATE INDEX IF NOT EXISTS by_last ON pages(last); CREATE INDEX IF NOT EXISTS by_host ON pages(host); PRAGMA user_version=1; COMMIT")) return last_;
            version = 1;
        }
        // An index beside the version-1 tables: an older Fae opens the file as before.
        if (version == 1 && create && !Exec("CREATE TABLE IF NOT EXISTS spans(start INTEGER NOT NULL, page INTEGER NOT NULL, stop INTEGER NOT NULL, PRIMARY KEY(start,page)) WITHOUT ROWID; CREATE INDEX IF NOT EXISTS spans_page ON spans(page)")) return last_;
        ready_ = version == 1;   // another version's file: never read nor written
        return last_;
    }
    void Close() { if (db_) Sql::Get().close(db_); db_ = nullptr; ready_ = false; }
    Sql::sqlite3* db_ = nullptr; int last_ = 0; bool ready_ = false;
};

// Visited: counts add up, the newest date and title win. AtLeast (seed, import): the largest count and date, the
// title already known is kept, and a row that would not change is not written: applying it twice changes nothing.
enum class Mode { Visited, AtLeast };
class Writer {
public:
    Writer(Db& db, Mode mode) : q_(db.get(), std::string("INSERT INTO pages(id,url,host,title,text,visits,last) VALUES(?1,?2,?3,?4,?5,?6,?7) ON CONFLICT(id) DO UPDATE SET ") +
        (mode == Mode::Visited
            ? "visits=visits+excluded.visits, last=max(last,excluded.last), text=CASE WHEN excluded.title='' THEN text ELSE excluded.text END, title=CASE WHEN excluded.title='' THEN title ELSE excluded.title END"
            : "visits=max(visits,excluded.visits), last=max(last,excluded.last), text=CASE WHEN title='' THEN excluded.text ELSE text END, title=CASE WHEN title='' THEN excluded.title ELSE title END "
              "WHERE excluded.visits>visits OR excluded.last>last OR (title='' AND excluded.title<>'')")) {}
    bool Put(const Visit& v) {
        if (!q_ && !started_) return false;
        started_ = true;
        const std::wstring title = Clean(v.title);
        q_.Int(1, IdOf(v.url)).Text(2, v.url).Text(3, HostOf(v.url)).Text(4, title).Text(5, SearchText(title, v.url)).Int(6, std::max(1, v.visits)).Int(7, v.last);
        return q_.Run();
    }
    static std::wstring SearchText(const std::wstring& title, const std::wstring& url) { return Fold(title) + L"\n" + Fold(AddressBar::MatchText(url)); }
private:
    Query q_; bool started_ = false;
};
inline std::int64_t Count(Db& db) { Query q(db.get(), "SELECT count(*) FROM pages"); return q && q.Row() ? q.GetInt(0) : 0; }

// ---- The background writer ------------------------------------------------------------------------------
class Worker {
    enum class Kind { Visit, Title, Seed, Span };
    struct Op { std::wstring dir; Kind kind; std::vector<AddressBar::Visit> pages; std::int64_t start = 0, stop = 0; };
    std::mutex lock_; std::condition_variable wake_, idle_;
    std::deque<Op> ops_; ULONGLONG due_ = 0; bool busy_ = false, stop_ = false, hurry_ = false; std::thread thread_;
    std::atomic<unsigned> failures_{0};

    void Push(Op op, ULONGLONG delay) {
        std::lock_guard<std::mutex> g(lock_);
        if (stop_) return;
        const ULONGLONG due = GetTickCount64() + delay;
        due_ = ops_.empty() ? due : std::min(due_, due);
        ops_.push_back(std::move(op));
        if (!thread_.joinable()) thread_ = std::thread([this] { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); Loop(); });
        wake_.notify_all();
    }
    void Loop() {
        std::unique_lock<std::mutex> g(lock_);
        for (;;) {
            if (ops_.empty()) { if (stop_) return; wake_.wait(g); continue; }
            const ULONGLONG now = GetTickCount64();
            if (!stop_ && !hurry_ && now < due_) { wake_.wait_for(g, std::chrono::milliseconds(due_ - now)); continue; }
            std::deque<Op> batch; batch.swap(ops_); busy_ = true;
            g.unlock();
            for (std::size_t i = 0; i < batch.size();) {   // one transaction per run of operations on the same profile
                std::size_t end = i; while (end < batch.size() && batch[end].dir == batch[i].dir) ++end;
                if (!Apply(batch, i, end)) ++failures_;
                i = end;
            }
            g.lock(); busy_ = false; if (ops_.empty()) hurry_ = false; idle_.notify_all();
        }
    }
    static bool Apply(const std::deque<Op>& ops, std::size_t from, std::size_t to) {
        Db db(ops[from].dir, true); if (!db || !db.Exec("BEGIN IMMEDIATE")) return false;
        bool ok = true;
        {
            Writer visited(db, Mode::Visited), atLeast(db, Mode::AtLeast); Query title(db.get(), "UPDATE pages SET title=?2, text=?3 WHERE id=?1"), span(db.get(), "INSERT INTO spans(start,page,stop) VALUES(?1,?2,?3) ON CONFLICT(start,page) DO UPDATE SET stop=max(stop,excluded.stop)");
            for (std::size_t i = from; i < to; ++i) for (const auto& v : ops[i].pages) {
                if (ops[i].kind == Kind::Span) { span.Int(1, ops[i].start).Int(2, IdOf(v.url)).Int(3, ops[i].stop); ok = span.Run() && ok; }
                else if (ops[i].kind == Kind::Title) { const auto t = Clean(v.title); title.Int(1, IdOf(v.url)).Text(2, t).Text(3, Writer::SearchText(t, v.url)); ok = title.Run() && ok; }
                else ok = (ops[i].kind == Kind::Visit ? visited : atLeast).Put(v) && ok;
            }
        }
        return db.Exec("COMMIT") && ok;
    }
public:
    void Visit(const std::wstring& dir, const std::wstring& url, const std::wstring& title, std::int64_t now) { Push({dir, Kind::Visit, {{url, title, 1, now}}}, 300); }
    void Title(const std::wstring& dir, const std::wstring& url, const std::wstring& title) { Push({dir, Kind::Title, {{url, title, 0, 0}}}, 300); }
    // The page was in front from `start` to `stop`; the same start again: it lasted longer.
    void Span(const std::wstring& dir, const std::wstring& url, std::int64_t start, std::int64_t stop) { Push({dir, Kind::Span, {{url, L"", 0, 0}}, start, stop}, 300); }
    // The pages in memory at start, once the start is over (5 s), so it costs the start nothing.
    void Seed(const std::wstring& dir, std::vector<AddressBar::Visit> pages) { if (!pages.empty()) Push({dir, Kind::Seed, std::move(pages)}, 5000); }
    // Everything queued is on disk when it returns.
    void Flush() { std::unique_lock<std::mutex> g(lock_); if (ops_.empty() && !busy_) return; hurry_ = true; wake_.notify_all(); idle_.wait(g, [&] { return ops_.empty() && !busy_; }); }
    void Stop() { { std::lock_guard<std::mutex> g(lock_); stop_ = true; wake_.notify_all(); } if (thread_.joinable()) thread_.join(); }
    unsigned Failures() const { return failures_; }   // batches that could not be written (counts only, for the log)
};
// Never destroyed: a start that ends early (an error return) must not terminate on a joinable thread.
inline Worker& Queue() { static Worker* w = new Worker; return *w; }

// ---- Reading (the History panel) -------------------------------------------------------------------------
// The newest `limit` pages holding every word of `query` (lower case, title or readable address), and how many there are.
// False: no archive to read (absent, busy for more than 250 ms, damaged): the caller shows the pages in memory.
inline std::vector<std::wstring> Words(const std::wstring& query) {
    std::vector<std::wstring> out; std::wstring word;
    for (wchar_t c : Fold(query) + L" ") { if (c == L' ' || c == L'\t') { if (!word.empty() && out.size() < 16) out.push_back(word); word.clear(); } else word += c; }
    return out;
}
inline bool Search(const std::wstring& dataDir, const std::wstring& query, std::size_t limit, std::vector<Visit>& rows, std::size_t& total) {
    rows.clear(); total = 0;
    Db db(dataDir, false); if (!db) return false;
    const auto words = Words(query);
    std::string where; for (std::size_t i = 0; i < words.size(); ++i) where += (i ? " AND instr(text,?" : " WHERE instr(text,?") + std::to_string(i + 1) + ")>0";
    // With words every row is read anyway: in the file's own order (« +last »: not through the date index, whose order
    // jumps all over the file).
    Query q(db.get(), "SELECT url,title,visits,last FROM pages" + where + (words.empty() ? " ORDER BY last DESC LIMIT " : " ORDER BY +last DESC LIMIT ") + std::to_string(limit)); if (!q) return false;
    for (std::size_t i = 0; i < words.size(); ++i) q.Text(static_cast<int>(i + 1), words[i]);
    while (q.Row()) rows.push_back({q.GetText(0), q.GetText(1), static_cast<int>(q.GetInt(2)), q.GetInt(3)});
    if (!q.Done()) { rows.clear(); return false; }
    total = rows.size();
    if (rows.size() == limit) {
        Query n(db.get(), "SELECT count(*) FROM pages" + where); if (!n) return true;
        for (std::size_t i = 0; i < words.size(); ++i) n.Text(static_cast<int>(i + 1), words[i]);
        if (n.Row()) total = static_cast<std::size_t>(n.GetInt(0));
    }
    return true;
}
// What was in front between `from` and `to`, oldest first; a page known only by its last visit (an import, before the
// spans) is a moment. False: no archive to read.
inline bool Day(const std::wstring& dataDir, std::int64_t from, std::int64_t to, std::vector<Span>& out) {
    out.clear(); Db db(dataDir, false); if (!db) return false;
    { Query q(db.get(), "SELECT p.url,p.title,p.visits,s.start,s.stop FROM spans s JOIN pages p ON p.id=s.page WHERE s.start>=?1 AND s.start<?2 ORDER BY s.start"); if (q) { q.Int(1, from).Int(2, to); while (q.Row()) out.push_back({q.GetText(0), q.GetText(1), static_cast<int>(q.GetInt(2)), q.GetInt(3), q.GetInt(4)}); } }
    const bool spans = [&] { Query q(db.get(), "SELECT 1 FROM sqlite_master WHERE name='spans'"); return q && q.Row(); }();
    Query q(db.get(), std::string("SELECT url,title,visits,last FROM pages WHERE last>=?1 AND last<?2") + (spans ? " AND NOT EXISTS(SELECT 1 FROM spans WHERE page=pages.id AND start>=?1 AND start<?2)" : "") + " ORDER BY last"); if (!q) return !out.empty();
    q.Int(1, from).Int(2, to); while (q.Row()) out.push_back({q.GetText(0), q.GetText(1), static_cast<int>(q.GetInt(2)), q.GetInt(3), q.GetInt(3)});
    std::stable_sort(out.begin(), out.end(), [](const Span& a, const Span& b) { return a.start < b.start; }); return true;
}
// How many different pages between each edge and the next.
inline bool Counts(const std::wstring& dataDir, const std::vector<std::int64_t>& edges, std::vector<int>& out) {
    out.assign(edges.empty() ? 0 : edges.size() - 1, 0); Db db(dataDir, false); if (!db) return false; const bool spans = [&] { Query q(db.get(), "SELECT 1 FROM sqlite_master WHERE name='spans'"); return q && q.Row(); }();
    Query q(db.get(), spans ? "SELECT count(*) FROM (SELECT id FROM pages WHERE last>=?1 AND last<?2 UNION SELECT s.page FROM spans s JOIN pages p ON p.id=s.page WHERE s.start>=?1 AND s.start<?2)" : "SELECT count(*) FROM pages WHERE last>=?1 AND last<?2"); if (!q) return false;
    for (std::size_t i = 0; i < out.size(); ++i) { q.Int(1, edges[i]).Int(2, edges[i + 1]); if (q.Row()) out[i] = static_cast<int>(q.GetInt(0)); Get().reset(q.Raw()); } return true;
}
inline std::int64_t Oldest(const std::wstring& dataDir) { Db db(dataDir, false); if (!db) return 0; Query q(db.get(), "SELECT min(last) FROM pages WHERE last>0"); return q && q.Row() ? q.GetInt(0) : 0; }
inline std::size_t HostPages(const std::wstring& dataDir, const std::wstring& host) {
    Db db(dataDir, false); if (!db) return 0;
    Query q(db.get(), "SELECT count(*) FROM pages WHERE host=?1"); if (!q) return 0;
    q.Text(1, host); return q.Row() ? static_cast<std::size_t>(q.GetInt(0)) : 0;
}
// Whether a page of `site` (AddressBar::SiteOf: the host without its port) is still remembered.
inline bool HasSite(const std::wstring& dataDir, const std::wstring& site) {
    Db db(dataDir, false); if (!db) return false;
    Query q(db.get(), "SELECT 1 FROM pages WHERE host=?1 OR (host>?1||':' AND host<?1||';') LIMIT 1"); if (!q) return false;
    q.Text(1, site); return q.Row();
}

// ---- Removing -------------------------------------------------------------------------------------------
// The page, or every page of a host, taken out at once; what was taken comes back (for « Annuler »: PutBack).
inline std::vector<Visit> Take(const std::wstring& dataDir, const std::wstring& url, const std::wstring& host) {
    std::vector<Visit> out; Queue().Flush();
    if (GetFileAttributesW(File(dataDir).c_str()) == INVALID_FILE_ATTRIBUTES) return out;
    Db db(dataDir, true); if (!db || !db.Exec("BEGIN IMMEDIATE")) return out;
    const std::string where = host.empty() ? " FROM pages WHERE id=?1" : " FROM pages WHERE host=?1";
    auto bind = [&](Query& q) { if (host.empty()) q.Int(1, IdOf(url)); else q.Text(1, host); };
    { Query q(db.get(), "SELECT url,title,visits,last" + where); if (q) { bind(q); while (q.Row()) out.push_back({q.GetText(0), q.GetText(1), static_cast<int>(q.GetInt(2)), q.GetInt(3)}); } }
    { Query s(db.get(), "DELETE FROM spans WHERE page IN (SELECT id" + where + ")"); if (s) { bind(s); s.Run(); } }
    { Query q(db.get(), "DELETE" + where); if (q) { bind(q); q.Run(); } }
    for (const auto& v : out) DeleteFileW(PictureFile(dataDir, v.url).c_str());
    if (!db.Exec("COMMIT")) { db.Exec("ROLLBACK"); out.clear(); }
    return out;
}
inline bool PutBack(const std::wstring& dataDir, const std::vector<Visit>& pages) {
    if (pages.empty()) return true;
    Db db(dataDir, true); if (!db || !db.Exec("BEGIN IMMEDIATE")) return false;
    bool ok = true; { Writer w(db, Mode::Visited); for (const auto& v : pages) ok = w.Put(v) && ok; }
    return db.Exec("COMMIT") && ok;
}
// « Effacer les données »: the pages last visited at or after `since` (0: all). True only when they are gone from the
// file. `gone`: their addresses (a period only: the icons of sites no longer remembered go too).
inline bool Wipe(const std::wstring& dataDir, std::int64_t since, std::vector<std::wstring>* gone = nullptr) {
    Queue().Flush(); const std::wstring file = File(dataDir); if (since <= 0) ErasePictures(dataDir);
    if (GetFileAttributesW(file.c_str()) == INVALID_FILE_ATTRIBUTES) return true;
    if (since <= 0 && DeleteFileW(file.c_str())) { DeleteFileW((file + L"-journal").c_str()); return true; }   // in use by another window: emptied below
    Db db(dataDir, true); if (!db) return false;
    const std::string where = " FROM pages WHERE last>=?1";
    if (gone) { Query q(db.get(), "SELECT url" + where); if (q) { q.Int(1, since); while (q.Row()) gone->push_back(q.GetText(0)); } }
    if (since > 0) { Query q(db.get(), "SELECT url" + where); if (q) { q.Int(1, since); while (q.Row()) DeleteFileW(PictureFile(dataDir, q.GetText(0)).c_str()); } }
    { Query s(db.get(), "DELETE FROM spans WHERE start>=?1 OR stop>=?1 OR page IN (SELECT id" + where + ")"); if (!s) return false; s.Int(1, since <= 0 ? INT64_MIN : since); if (!s.Run()) return false; }
    { Query q(db.get(), "DELETE" + where); if (!q) return false; q.Int(1, since <= 0 ? INT64_MIN : since); if (!q.Run()) return false; }
    if (since <= 0) db.Exec("VACUUM");
    return true;
}

// ---- Importing ------------------------------------------------------------------------------------------
// Another browser's history: every page into the archive, and the most useful ones into the 1,000 in memory (the 500
// newest, then the most visited): the address bar proposes the sites used often, not only this week's. `counts` are the
// archive's: imported (new), present (already there), unsupported (search result pages, addresses never recorded).
// Without a writable archive the 1,000 pages are all that is kept and the counts say so (« limite atteinte »).
// In three steps: what to keep; the archive (any thread: tens of thousands of rows, and it waits for the queue); the pages
// of address.h. CommitImport does the three.
struct ImportPlan { std::vector<BrowserImport::Visit> kept; std::size_t refused = 0, beyond = 0, before = 0, after = 0; bool archived = false; std::int64_t now = 0; };
inline ImportPlan PlanImport(const std::vector<BrowserImport::Visit>& visits, std::size_t beyond, std::int64_t now, const std::function<bool(const std::wstring&)>& excluded) {
    ImportPlan p; p.beyond = beyond; p.now = now; auto& kept = p.kept; kept.reserve(visits.size()); std::size_t& refused = p.refused;
    for (const auto& v : visits) { if (!AddressBar::Recordable(v.url) || (excluded && excluded(v.url))) ++refused; else kept.push_back(v); }
    return p;
}
inline void ArchiveImport(const std::wstring& dataDir, ImportPlan& p) {
    auto& kept = p.kept; std::size_t &before = p.before, &after = p.after; bool& archived = p.archived; const std::int64_t now = p.now;
    Queue().Flush();
    {
        Db db(dataDir, true);
        if (db && db.Exec("BEGIN IMMEDIATE")) {
            before = static_cast<std::size_t>(Count(db)); bool ok = true;
            { Writer w(db, Mode::AtLeast); for (const auto& v : kept) ok = ok && w.Put({v.url, v.title, v.visits, std::min(v.last, now)}); }
            after = static_cast<std::size_t>(Count(db));
            archived = ok && db.Exec("COMMIT"); if (!archived) db.Exec("ROLLBACK");
        }
    }
    const std::size_t recent = std::min<std::size_t>(500, kept.size());
    std::stable_sort(kept.begin() + static_cast<std::ptrdiff_t>(recent), kept.end(), [](const auto& a, const auto& b) { return a.visits > b.visits; });
}
inline BrowserImport::Committed CommitPlan(const std::wstring& dataDir, const std::wstring& historyFile, AddressBar::History& base, AddressBar::History& mine, const ImportPlan& p) {
    auto c = BrowserImport::CommitHistory(dataDir, historyFile, base, mine, p.kept, p.beyond, p.now);
    if (!c.Saved()) return c;
    c.counts.unsupported = p.refused;
    if (p.archived) { c.counts.imported = p.after - p.before; c.counts.present = p.kept.size() - (p.after - p.before); c.counts.full = p.beyond; }
    return c;
}
inline BrowserImport::Committed CommitImport(const std::wstring& dataDir, const std::wstring& historyFile, AddressBar::History& base, AddressBar::History& mine,
                                             const std::vector<BrowserImport::Visit>& visits, std::size_t beyond, std::int64_t now, const std::function<bool(const std::wstring&)>& excluded) {
    auto p = PlanImport(visits, beyond, now, excluded); ArchiveImport(dataDir, p); return CommitPlan(dataDir, historyFile, base, mine, p);
}

} // namespace HistoryArchive
