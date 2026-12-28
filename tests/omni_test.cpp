// One field for everything (src/omni.h): what joins the address suggestions, in which order, and what never changes.
#ifndef UNICODE
#define UNICODE
#endif
#include <chrono>
#include <cstdio>
#include "../src/omni.h"
using namespace Omni;
static int failed = 0, checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++failed; std::printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
using Pair = std::pair<std::wstring, std::wstring>;
static std::vector<Tab> tabs; static std::vector<Pair> marks; static std::vector<Action> actions; static AddressBar::History history;
static Suggestions Ask(const std::wstring& typed, bool inlined = true, const std::vector<AddressBar::PopularSite>* popular = nullptr) {
    auto out = AddressBar::Suggest(typed, history, inlined, popular);
    Add(out, typed, tabs, [](auto&& add) { for (auto& m : marks) add(m.first, m.second); }, actions); return out;
}
static int Find(const Suggestions& s, Kind kind, const std::wstring& what) { for (size_t i = 0; i < s.rows.size(); ++i) if (s.rows[i].kind == kind && (s.rows[i].text == what || s.rows[i].title == what)) return static_cast<int>(i); return -1; }
int main() {
    CHECK(Fold(L"Réglages ÉTÉ Çà l’été") == L"reglages ete ca l'ete"); CHECK(Fold(L"Œuvre Straße").size() == 12);
    CHECK(Place(L"mode lecture", L"mod") == 0 && Place(L"mode lecture", L"lec") == 1 && Place(L"mode lecture", L"ect") == 2 && Place(L"mode", L"x") == -1);
    history.Record(L"https://github.com/", L"GitHub", 1); history.Record(L"https://github.com/", L"GitHub", 2);
    history.Record(L"https://github.com/fae/issues", L"Issues", 3); history.Record(L"https://meteo.fr/lyon", L"Météo de Lyon", 4);
    tabs = {{7, L"Boîte de réception", L"https://mail.google.com/mail/u/0/", 5}, {8, L"Pull requests · GitHub", L"https://github.com/pulls", 9}, {9, L"Issues", L"https://github.com/fae/issues", 3}, {10, L"Pull requests · GitHub", L"https://github.com/pulls", 2}, {11, L"Vidéo", L"https://youtube.com/watch?v=github", 1}};
    marks = {{L"GitHub", L"https://github.com/"}, {L"Recettes d’été", L"https://cuisine.fr/ete"}, {L"Gitlab CI", L"https://gitlab.com/ci"}};
    actions = {{1, L"Imprimer", L"imprimer", L"Ctrl+P", L"papier pdf"}, {2, L"Réglages", L"reg", L"", L"options"}, {3, L"Réglages : Apparence", L"appa", L"", L"thème"}, {4, L"Mode lecture", L"livre", L"", L""}, {5, L"Mode Focus", L"ecran", L"", L""}, {6, L"Mode Plume", L"plume", L"", L""}};

    // Enter does what it did: the first row, and the completion, are AddressBar's.
    for (const wchar_t* typed : {L"g", L"git", L"github.com", L"recettes", L"imp", L"https://x.fr/a", L"météo lyon", L"zzz"}) for (bool inlined : {true, false}) {
        const auto before = AddressBar::Suggest(typed, history, inlined), after = Ask(typed, inlined);
        CHECK(after.completion == before.completion && after.rows[0].kind == before.rows[0].kind && after.rows[0].text == before.rows[0].text && after.rows[0].url == before.rows[0].url);
        int searches = 0; for (auto& r : after.rows) searches += r.kind == Kind::Search; CHECK(searches == 1);
        CHECK(after.rows.size() <= 2 + MaxTabs + MaxPages + MaxActions);
    }
    { // Tabs: the last used first, one row for a page open twice, no page repeated below, no match in a query string.
        const auto s = Ask(L"git"); CHECK(s.rows[0].text == L"github.com" && s.rows[0].favorite);
        CHECK(s.rows[1].kind == Kind::Tab && s.rows[1].tab == 8); CHECK(s.rows[2].kind == Kind::Tab && s.rows[2].tab == 9);
        CHECK(Find(s, Kind::Tab, L"Vidéo") < 0); int issues = 0; for (auto& r : s.rows) issues += r.url == L"https://github.com/fae/issues"; CHECK(issues == 1);
        const int lab = Find(s, Kind::Site, L"Gitlab CI"); CHECK(lab > 2 && s.rows[lab].favorite && s.rows[lab].unvisited); CHECK(s.rows.back().kind == Kind::Search);
    }
    { // Accents, words in any order, words shared between title and address.
        CHECK(Find(Ask(L"boite"), Kind::Tab, L"Boîte de réception") == 1); CHECK(Find(Ask(L"reception google"), Kind::Tab, L"Boîte de réception") == 1);
        CHECK(Find(Ask(L"ete recettes"), Kind::Site, L"Recettes d’été") == 1); CHECK(Find(Ask(L"reception yahoo"), Kind::Tab, L"Boîte de réception") < 0);
    }
    { // Actions: by the beginning of a word; by name before the pages; not for an address, not for one letter; two at most.
        const auto s = Ask(L"imp"); CHECK(s.rows[0].kind == Kind::Search && s.rows[1].kind == Kind::Action && s.rows[1].action == 1 && s.rows[1].keys == L"Ctrl+P" && s.rows[1].match == 0 && s.rows[1].matchLength == 3);
        CHECK(Ask(L"reglages").rows[1].action == 2); CHECK(Ask(L"apparence").rows[1].action == 3); CHECK(Ask(L"theme").rows[1].action == 3); CHECK(Ask(L"mode foc").rows[1].action == 5);
        CHECK(Find(Ask(L"rimer"), Kind::Action, L"Imprimer") < 0); CHECK(Find(Ask(L"i"), Kind::Action, L"Imprimer") < 0); CHECK(Find(Ask(L"imprimer.fr"), Kind::Action, L"Imprimer") < 0);
        int n = 0; for (auto& r : Ask(L"mode").rows) n += r.kind == Kind::Action; CHECK(n == 2);
    }
    { // One letter: names that begin with it only.
        const auto s = Ask(L"b"); CHECK(Find(s, Kind::Tab, L"Boîte de réception") >= 0); CHECK(Find(s, Kind::Tab, L"Pull requests · GitHub") < 0);
    }
    { // A site only known by name comes after the bookmarks.
        std::vector<AddressBar::PopularSite> popular{{L"gitbook.com", L"GitBook", {}}, {L"gitlab.com", L"GitLab", {}}};
        const auto s = Ask(L"gitl", false, &popular); const int mark = Find(s, Kind::Site, L"Gitlab CI"), name = Find(s, Kind::Site, L"gitlab.com"); CHECK(mark > 0 && name > mark);
    }
    { auto s = Ask(L"git"); Fit(s, 3); CHECK(s.rows.size() == 3 && s.rows[0].text == L"github.com" && s.rows.back().kind == Kind::Search); Fit(s, 0); CHECK(s.rows.size() == 2); }
    { Suggestions none; Add(none, L"git", tabs, [](auto&&) {}, actions); CHECK(none.rows.empty()); CHECK(Ask(L"  ").rows.empty()); }
    { // Each key pressed waits for this: the largest bookmark file Fae keeps.
        marks.clear(); for (int i = 0; i < 10000; ++i) marks.push_back({L"Un favori d’été numéro " + std::to_wstring(i), L"https://exemple" + std::to_wstring(i) + L".fr/page/" + std::to_wstring(i)});
        const auto t = std::chrono::steady_clock::now(); const auto s = Ask(L"favori 99"); const auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
        std::printf("10000 bookmarks: %.1f ms (without optimisation)\n", ms); CHECK(s.rows.size() == 1 + MaxPages);
    }
    std::printf("%d checks, %d failed\n", checks, failed); return failed ? 1 : 0;
}
