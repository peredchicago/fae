// Browsing history: model checks (filter, order, periods, labels). The page: src/history-sheet.h.
// Usage: history_panel_test.exe
#ifndef UNICODE
#define UNICODE
#endif
#include <windows.h>
#include <cstdio>
#include <sstream>
#include "../../src/history.h"

using namespace NativeChrome;
using namespace NativeChrome::HistoryView;
static int failures = 0;
static void Expect(bool ok, const char* what) { if (!ok) { std::fprintf(stderr, "FAIL %s\n", what); ++failures; } }

static const std::int64_t day = 86400000LL, hour = 3600000LL, minute = 60000LL;
static const std::int64_t noon = 20000 * day + 11 * hour; // local 12:00 with a +1h offset (2024-10-04)

static AddressBar::History Sample(std::int64_t now) {
    AddressBar::History h;
    h.Record(L"https://www.github.com/", L"GitHub", now - 2 * hour);
    h.Record(L"https://github.com/Exemple/browser/issues", L"Issues \u00b7 Exemple/browser", now - 10 * minute);
    h.Record(L"https://developer.mozilla.org/en-US/docs/Web/CSS", L"CSS: Cascading Style Sheets | MDN", now - day - hour);
    h.Record(L"https://news.ycombinator.com/", L"", now - 3 * day);
    h.Record(L"file:///C:/Users/a/notes.html", L"", now - 20 * day);
    h.Record(L"http://example.com/caf%C3%A9", L"Caf\u00e9 \u00e0 Paris", now - 400 * day);
    return h;
}

static void ModelChecks() {
    const auto history = Sample(noon);
    auto all = Entries(history);
    Expect(all.size() == 6, "every visited page is listed");
    Expect(all.size() == 6 && all[0].url == L"https://github.com/Exemple/browser/issues" && all[1].url == L"https://www.github.com/", "newest visit first");
    Expect(all.size() == 6 && all[5].url == L"http://example.com/caf%C3%A9", "oldest last");
    // Titles fall back to the readable address; hosts drop "www."; local files say so.
    const auto hn = std::find_if(all.begin(), all.end(), [](const Entry& e) { return e.url == L"https://news.ycombinator.com/"; });
    Expect(hn != all.end() && hn->title == L"news.ycombinator.com" && hn->host == L"news.ycombinator.com" && hn->site == L"news.ycombinator.com", "untitled page shows its address");
    Expect(all[1].host == L"github.com" && all[1].site == L"github.com", "www dropped from host");
    const auto file = std::find_if(all.begin(), all.end(), [](const Entry& e) { return e.url.rfind(L"file:", 0) == 0; });
    Expect(file != all.end() && file->host == L"Local file" && file->local && file->title == L"notes.html" && file->site.empty(), "local file entry reads as its file name");
    // Search: every term, in title or address, case-insensitive; accents kept.
    Expect(Entries(history, L"GIT").size() == 2, "search is case-insensitive over title and address");
    Expect(Entries(history, L"git issues").size() == 1, "every term must match");
    Expect(Entries(history, L"  mdn  ").size() == 1, "query is trimmed");
    Expect(Entries(history, L"caf\u00e9").size() == 1, "non-ASCII titles match");
    Expect(Entries(history, L"ycombinator.com").size() == 1, "address text matches");
    Expect(Entries(history, L"zzz").empty(), "no match");
    Expect(Entries(history, L"").size() == 6 && Entries(history, L"   ").size() == 6, "blank query keeps everything");
    // Periods: local calendar days, like the download drawer.
    const auto groups = Group(all, noon, hour);
    Expect(groups[0].size() == 2 && groups[1].size() == 1 && groups[2].size() == 1 && groups[3].size() == 1 && groups[4].size() == 1, "grouped by period");
    Expect(groups[0].size() == 2 && groups[0][0] == 0 && groups[0][1] == 1, "groups keep newest first");
    // Detail line.
    Expect(ClockText(noon, hour) == L"12:00" && ClockText(noon - 10 * minute, hour) == L"11:50", "local clock");
    Expect(ClockText(0, 0) == L"00:00" && ClockText(-minute, 0) == L"23:59", "clock wraps before the epoch");
    Expect(Detail(all[0], noon, hour) == L"github.com \u00b7 11:50", "today: host and time");
    const auto mdn = std::find_if(all.begin(), all.end(), [](const Entry& e) { return e.host == L"developer.mozilla.org"; });
    Expect(mdn != all.end() && Detail(*mdn, noon, hour) == L"developer.mozilla.org \u00b7 11:00", "yesterday: time");
    const std::int64_t may1 = Downloads::DaysFromCivil(2024, 5, 1) * day + 12 * hour, jan9 = Downloads::DaysFromCivil(2024, 1, 9) * day;
    Expect(DateText(jan9, may1, 0) == L"Jan 9", "same year: month and day");
    Expect(DateText(Downloads::DaysFromCivil(2023, 12, 31) * day, may1, 0) == L"Dec 31, 2023", "other year: with the year");
    Expect(WhenText(jan9, may1, 0) == L"Jan 9" && WhenText(0, may1, 0).empty(), "older visits show the date; unknown nothing");
    for (std::int64_t d : {-1000000LL, -1LL, 0LL, 59LL, 60LL, 365LL, 11016LL, 19844LL, 2932896LL}) {
        const auto c = CivilFromDays(d);
        Expect(Downloads::DaysFromCivil(c.year, c.month, c.day) == d, "civil date round trip");
    }
    Expect(EmptyText(L"") == L"No history yet" && EmptyText(L" rust ") == L"No results for \u201crust\u201d", "empty states");
    // Removing a page (row action) is the address history's own removal.
    auto copy = history; Expect(copy.Remove(all[0].url) && Entries(copy).size() == 5, "remove from history");
    std::stringstream io; history.Write(io); auto back = AddressBar::History::Read(io);
    Expect(Entries(back).size() == 6 && Entries(back)[0].last == all[0].last, "persisted history lists the same pages");
}

int main() {
    // This drawer's design copy is English: its strings are checked in an English process, set explicitly
    // (never the OS language). The French wording is checked in tests/i18n_test.cpp.
    I18n::SetForProcess(I18n::Locale::En);
    ModelChecks();
    if (failures) { std::fprintf(stderr, "%d history check(s) failed\n", failures); return 1; }
    std::printf("history panel checks passed\n");
    return 0;
}
