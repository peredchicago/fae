// The whole history (src/history-archive.h), the panel's merge (src/history.h), the engine keywords and Brave's default
// engine (src/settings.h, src/switchover.h). Synthetic addresses only, in a NEW work folder given by the caller.
// Usage: history_archive_test.exe <new work folder>
#include "history-archive.h"
#include "history.h"
#include "trace-erase.h"
#include "switchover.h"
#include <cstdio>
#include <fstream>
namespace HA = HistoryArchive; using AddressBar::Visit;
static int checks = 0, bad = 0;
#define OK(x) do { ++checks; if (!(x)) { ++bad; std::printf("FAIL %d: %s\n", __LINE__, #x); } } while (0)
static std::vector<Visit> Find(const std::wstring& dir, const std::wstring& q, std::size_t limit = 500, std::size_t* total = nullptr) { std::vector<Visit> r; std::size_t t = 0; if (!HA::Search(dir, q, limit, r, t)) return {}; if (total) *total = t; return r; }
static double Ms(const std::function<void()>& f) { LARGE_INTEGER a, b, q; QueryPerformanceFrequency(&q); QueryPerformanceCounter(&a); f(); QueryPerformanceCounter(&b); return (b.QuadPart - a.QuadPart) * 1000.0 / q.QuadPart; }
static std::size_t Damaged(const std::wstring& dir) { std::size_t n = 0; for (const auto& e : std::filesystem::directory_iterator(dir)) n += e.path().filename().wstring().rfind(L"history-archive.damaged-", 0) == 0; return n; }

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    const std::wstring work(argv[1], argv[1] + std::strlen(argv[1]));
    if (!CreateDirectoryW(work.c_str(), nullptr)) { std::printf("the work folder must be new\n"); return 2; }
    auto folder = [&](const wchar_t* n) { const std::wstring d = work + L"\\" + n; CreateDirectoryW(d.c_str(), nullptr); return d; };
    const std::wstring d = folder(L"a"); auto& q = HA::Queue();
    {   // absent: nothing read, nothing created
        std::vector<Visit> r; std::size_t t = 0; OK(!HA::Search(d, L"", 10, r, t)); OK(HA::Take(d, L"https://x.example/", L"").empty()); OK(HA::Wipe(d, 0));
        OK(GetFileAttributesW(HA::File(d).c_str()) == INVALID_FILE_ATTRIBUTES);
    }
    q.Visit(d, L"https://www.Site.example/Page", L"", 1000); q.Title(d, L"https://www.site.example/Page", L"\u00c9t\u00e9 \u00e0 Paris"); q.Visit(d, L"https://www.site.example/Page", L"", 3000);
    q.Visit(d, L"https://other.example:8080/", L"Autre", 2000); q.Flush();
    {
        auto all = Find(d, L""); OK(all.size() == 2 && all[0].visits == 2 && all[0].last == 3000 && all[0].title == L"\u00c9t\u00e9 \u00e0 Paris" && all[0].url == L"https://www.Site.example/Page");
        OK(Find(d, L"\u00c9T\u00c9 paris").size() == 1 && Find(d, L"site.example/page \u00e9t\u00e9").size() == 1 && Find(d, L"\u00e9t\u00e9 absent").empty() && Find(d, L"100%_'").empty());
        OK(HA::HasSite(d, L"other.example") && HA::HasSite(d, L"site.example") && !HA::HasSite(d, L"example"));
        OK(HA::HostPages(d, L"site.example") == 1);
    }
    q.Seed(d, {{L"https://www.site.example/Page", L"Older title", 1, 500}, {L"https://seed.example/", L"Seed", 4, 700}}); q.Flush();
    { auto r = Find(d, L"site.example"); OK(r.size() == 1 && r[0].visits == 2 && r[0].last == 3000 && r[0].title == L"\u00c9t\u00e9 \u00e0 Paris"); OK(Find(d, L"seed").size() == 1 && Find(d, L"seed")[0].visits == 4); }
    {   // « Annuler »
        auto taken = HA::Take(d, L"https://www.site.example/Page", L""); OK(taken.size() == 1 && Find(d, L"").size() == 2);
        OK(HA::PutBack(d, taken)); auto r = Find(d, L"paris"); OK(r.size() == 1 && r[0].visits == 2 && r[0].last == 3000);
        for (int i = 0; i < 5; ++i) q.Visit(d, L"https://many.example/" + std::to_wstring(i), L"", 4000 + i);
        OK(HA::Take(d, L"", L"many.example").size() == 5 && !HA::HasSite(d, L"many.example"));   // what was only queued is taken too
    }
    {   // a period: only what was visited since; then everything
        std::vector<std::wstring> gone; OK(HA::Wipe(d, 2000, &gone) && gone.size() == 2 && Find(d, L"").size() == 1);
        OK(HA::Wipe(d, 0) && GetFileAttributesW(HA::File(d).c_str()) == INVALID_FILE_ATTRIBUTES);
    }
    {   // erased while another window has the file open: emptied, and no address left in its bytes
        q.Visit(d, L"https://secret.example/address", L"Secret", 5); q.Flush();
        { HA::Db other(d, false); OK(bool(other)); { HA::Query z(other.get(), "SELECT count(*) FROM pages"); z.Row(); } OK(HA::Wipe(d, 0)); }
        std::string bytes; ProfileStore::ReadAll(HA::File(d), bytes); OK(!bytes.empty() && bytes.find("secret") == std::string::npos); OK(Find(d, L"").empty());
    }
    {   // damaged: set aside, started again; « Effacer » drops the copy set aside
        const std::wstring c = folder(L"damaged"); { std::ofstream f(std::filesystem::path(HA::File(c)), std::ios::binary); f << std::string(9000, 'x'); }
        OK(Find(c, L"").empty()); q.Visit(c, L"https://new.example/", L"New", 9); q.Flush(); OK(Find(c, L"new").size() == 1);
        OK(Damaged(c) == 1); TraceErase::DropDamagedBackups(HA::File(c)); OK(Damaged(c) == 0);
    }
    {   // a newer version's file is never touched
        const std::wstring c = folder(L"newer"); { HA::Db db(c, true); OK(db.Exec("PRAGMA user_version=2")); }
        const unsigned before = q.Failures(); q.Visit(c, L"https://n.example/", L"", 1); q.Flush(); OK(q.Failures() == before + 1); OK(!HA::Db(c, false));
    }
    // ---- 30,000 imported pages: nothing left out, twice changes nothing, and fast enough for the UI thread
    const std::wstring big = folder(L"big"); std::vector<BrowserImport::Visit> visits;
    for (int i = 0; i < 30000; ++i) visits.push_back({L"https://host" + std::to_wstring(i % 700) + L".example/some/long/path/of/a/page/number-" + std::to_wstring(i) + L"?query=value&other=" + std::to_wstring(i * 7), L"Page " + std::to_wstring(i) + L" with a title of ordinary length", i == 29000 ? 900 : 1 + i % 5, 2000000000000LL - i * 60000LL});
    visits.push_back({L"chrome://settings/", L"", 1, 5}); visits.push_back({L"https://search.example/?q=x", L"", 1, 5});
    const std::function<bool(const std::wstring&)> excluded = [](const std::wstring& u) { return u.rfind(L"https://search.example/", 0) == 0; };
    AddressBar::History base, mine; BrowserImport::Committed c;
    const double import = Ms([&] { c = HA::CommitImport(big, big + L"\\history", base, mine, visits, 0, 2100000000000LL, excluded); });
    OK(c.Saved() && c.counts.imported == 30000 && c.counts.present == 0 && c.counts.full == 0 && c.counts.unsupported == 2);
    OK(mine.Items().size() == AddressBar::History::Limit);
    bool newest = false, most = false; for (const auto& v : mine.Items()) { newest = newest || v.url == visits[0].url; most = most || v.url == visits[29000].url; } OK(newest && most);
    std::string one, two; ProfileStore::ReadAll(big + L"\\history", one);
    c = HA::CommitImport(big, big + L"\\history", base, mine, visits, 0, 2100000000000LL, excluded); ProfileStore::ReadAll(big + L"\\history", two);
    OK(c.Saved() && c.counts.imported == 0 && c.counts.present == 30000 && one == two);
    std::size_t total = 0; OK(Find(big, L"", 500, &total).size() == 500 && total == 30000); OK(Find(big, L"number-29999", 500, &total).size() == 1 && total == 1);
    auto median = [&](const std::function<void()>& f) { std::vector<double> t; for (int i = 0; i < 15; ++i) t.push_back(Ms(f)); std::sort(t.begin(), t.end()); return t[7]; };
    std::printf("30,000 pages, ms (median of 15): import %.0f | panel open %.1f | search, common word %.1f | search, one result %.1f | host count %.2f | queue a visit %.3f\n", import,
                median([&] { Find(big, L""); }), median([&] { Find(big, L"page"); }), median([&] { Find(big, L"number-29999"); }), median([&] { HA::HostPages(big, L"host5.example"); }), median([&] { q.Visit(big, visits[3].url, L"", 1); }));
    q.Flush();
    {   // the panel: a visit the archive does not hold yet, a title newer in memory, nothing older than the page shown
        using namespace NativeChrome::HistoryView; AddressBar::History h; h.Record(L"https://b.example/", L"B newer", 60); h.Record(L"https://now.example/", L"Now", 70); h.Record(L"https://old.example/", L"Old", 5);
        const std::vector<Visit> rows{{L"https://b.example/", L"B", 1, 50}, {L"https://c.example/", L"C", 1, 40}};
        auto m = Merged(rows, true, Entries(h)); OK(m.size() == 3 && m[0].title == L"Now" && m[1].title == L"B newer" && m[1].last == 60 && m[2].title == L"C");
        OK(Merged(rows, false, Entries(h)).size() == 4);
    }
    {   // « :b recette »
        using namespace BrowserSettings; Engine e = Engine::Google; std::wstring t = L"unchanged";
        OK(KeywordEngine(L" :B  deux mots", e, t) && e == Engine::Bing && t == L"deux mots"); OK(KeywordEngine(L":br x", e, t) && e == Engine::BraveSearch);
        e = Engine::Google; t = L"unchanged";
        OK(!KeywordEngine(L":b", e, t) && !KeywordEngine(L":b ", e, t) && !KeywordEngine(L"b x", e, t) && !KeywordEngine(L":zz x", e, t) && !KeywordEngine(L"", e, t) && e == Engine::Google && t == L"unchanged");
    }
    {   // Brave's default engine
        auto read = [](const std::string& url, BrowserSettings::Engine& e, std::wstring& custom) {
            StrictJson::Value v; std::wstring k; const std::string json = "{\"default_search_provider_data\":{\"mirrored_template_url_data\":{\"keyword\":\":x\",\"url\":\"" + url + "\"}}}";
            return StrictJson::Parse(json, v, nullptr, StrictJson::Limits{}) && Switchover::EngineFromPreferences(v, e, custom, k) && k == L":x";
        };
        BrowserSettings::Engine e{}; std::wstring custom;
        OK(read("{google:baseURL}search?q={searchTerms}&{google:RLZ}ie={inputEncoding}", e, custom) && e == BrowserSettings::Engine::Google);
        OK(read("https://www.qwant.com/?q={searchTerms}&client=brz", e, custom) && e == BrowserSettings::Engine::Qwant);
        OK(read("https://find.example/?a={x:y}&q={searchTerms}", e, custom) && e == BrowserSettings::Engine::Custom && custom == L"https://find.example/?a=&q=%s");
        OK(!read("https://find.example/", e, custom) && !read("javascript:{searchTerms}", e, custom));
        StrictJson::Value none; std::wstring k; StrictJson::Parse("{}", none, nullptr, StrictJson::Limits{}); OK(!Switchover::EngineFromPreferences(none, e, custom, k));
    }
    {   // when a page was in front, and its small picture; both go with the page, by every way of erasing
        const std::wstring s = folder(L"spans"); const wchar_t* a = L"https://a.example/1"; const wchar_t* b = L"https://b.example/2"; const wchar_t* c3 = L"https://c.example/3"; std::vector<HA::Span> day; std::vector<int> n;
        const auto picture = [&](const wchar_t* url) { CreateDirectoryW(HA::PictureDir(s).c_str(), nullptr); std::ofstream f(HA::PictureFile(s, url).c_str(), std::ios::binary); f << "x"; };
        const auto pictured = [&](const wchar_t* url) { return GetFileAttributesW(HA::PictureFile(s, url).c_str()) != INVALID_FILE_ATTRIBUTES; };
        const auto fill = [&] { q.Visit(s, a, L"A", 1000); q.Visit(s, b, L"B", 2000); q.Visit(s, c3, L"C", 9000); q.Span(s, a, 1000, 1500); q.Span(s, a, 1000, 1900); q.Span(s, b, 2000, 2600); q.Flush(); picture(a); picture(b); picture(c3); };
        fill(); OK(HA::Day(s, 0, 5000, day) && day.size() == 2 && day[0].url == a && day[0].title == L"A" && day[0].start == 1000 && day[0].stop == 1900 && day[1].url == b);
        OK(HA::Day(s, 5000, 10000, day) && day.size() == 1 && day[0].url == c3 && day[0].start == 9000 && day[0].stop == 9000);   // no span: a moment
        OK(HA::Counts(s, {0, 5000, 10000}, n) && n.size() == 2 && n[0] == 2 && n[1] == 1); OK(HA::Oldest(s) == 1000);
        HA::Take(s, a, L""); OK(HA::Day(s, 0, 5000, day) && day.size() == 1 && day[0].url == b && !pictured(a) && pictured(b));
        fill(); HA::Take(s, L"", L"b.example"); OK(HA::Day(s, 0, 5000, day) && day.size() == 1 && day[0].url == a && !pictured(b) && pictured(a));
        fill(); OK(HA::Wipe(s, 2000) && HA::Day(s, 0, 10000, day) && day.size() == 1 && day[0].url == a && pictured(a) && !pictured(b) && !pictured(c3));
        fill(); HA::Day(s, 0, 1, day); OK(HA::Wipe(s, 0) && !HA::Day(s, 0, 10000, day) && day.empty() && !pictured(a) && !pictured(b) && !pictured(c3));
    }
    q.Stop();
    std::printf("history archive: %d checks, %d failures\n", checks, bad); return bad ? 1 : 0;
}
