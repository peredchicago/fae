// One field for everything: what the address suggestions add to the visited pages. The open tabs, the bookmarks and
// Fae's own actions join the list AddressBar::Suggest made; its first row never changes, so Enter still opens what the
// field shows. Pure (no window, no disk, no network): tests/omni_test.cpp checks every rule.
#pragma once
#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>
#include "address.h"

namespace Omni {
using AddressBar::Kind; using AddressBar::Suggestion; using AddressBar::Suggestions;
constexpr size_t MaxTabs = 3, MaxPages = 4, MaxActions = 2;
struct Tab { unsigned serial = 0; std::wstring title, url; std::uint64_t used = 0; };
struct Action { int id = 0; std::wstring label; const wchar_t* icon = L""; std::wstring keys, words; };   // `words`: other names it answers to

// Lower case without accents, one character for one (« reglages » finds « Réglages », and a match keeps its place).
inline std::wstring Fold(const std::wstring& s) {
    std::wstring out = s;
    for (auto& c : out) {
        if (c < 128) { if (c >= L'A' && c <= L'Z') c += 32; continue; }
        if (c == 0x2019) { c = L'\''; continue; }
        wchar_t parts[8]; if (FoldStringW(MAP_COMPOSITE, &c, 1, parts, 8) > 1) c = parts[0];
        c = static_cast<wchar_t>(std::towlower(c));
    }
    return out;
}
inline std::vector<std::wstring> Words(const std::wstring& folded) {
    std::vector<std::wstring> out; std::wstring word;
    for (wchar_t c : folded + L" ") if (c == L' ' || c == L'\t') { if (!word.empty()) out.push_back(word); word.clear(); } else word += c;
    return out;
}
// Where `word` stands in `text`: 0 its beginning, 1 the beginning of a word, 2 inside one, -1 nowhere.
inline int Place(const std::wstring& text, const std::wstring& word) {
    int best = -1;
    for (size_t at = text.find(word); at != std::wstring::npos; at = text.find(word, at + 1)) {
        if (at == 0) return 0;
        if (!std::iswalnum(text[at - 1])) return 1;
        best = 2;
    }
    return best;
}
// Every word typed must be in the title or the address (host and path: a token in a query says nothing). The rank is the
// worst word's, except that the first one may open the name; -1: not this page.
inline int Rank(const std::vector<std::wstring>& words, const std::wstring& title, const std::wstring& url) {
    const std::wstring name = Fold(title), text = AddressBar::MatchText(url), address = Fold(text.substr(0, text.find_first_of(L"?#")));
    int rank = 0;
    for (size_t i = 0; i < words.size(); ++i) {
        const int a = Place(name, words[i]), b = Place(address, words[i]); int one = a < 0 ? b : b < 0 ? a : std::min(a, b);
        if (one < 0) return -1;
        if (i && one == 1) one = 0;
        rank = std::max(rank, one);
    }
    return rank;
}
// An action answers to the beginning of its words only (« imp », not « rim »). 0: its name begins so, 1: a word of its
// name, 2: another name it has.
inline int RankAction(const std::vector<std::wstring>& words, const Action& action) {
    const std::wstring label = Fold(action.label), others = Fold(action.words); int rank = 0;
    for (size_t i = 0; i < words.size(); ++i) {
        const int a = Place(label, words[i]), b = Place(others, words[i]);
        const int one = a == 0 || (i && a == 1) ? 0 : a == 1 ? 1 : b == 0 || b == 1 ? 2 : -1;
        if (one < 0) return -1;
        rank = std::max(rank, one);
    }
    return rank;
}
// The typed text, where it reads in `row.text` (drawn medium).
inline void Mark(Suggestion& row, const std::wstring& query) {
    const auto at = Fold(row.text).find(query);
    if (at != std::wstring::npos) row.match = at, row.matchLength = query.size();
}

// `favorites(add)` calls add(title, url) for each bookmark, in their order.
template <class Favorites> void Add(Suggestions& out, const std::wstring& typed, const std::vector<Tab>& tabs, Favorites&& favorites, const std::vector<Action>& actions) {
    const std::wstring query = Fold(AddressBar::Trim(typed)); const auto words = Words(query);
    if (words.empty() || out.rows.empty()) return;
    const bool one = query.size() < 2;   // one letter: names that begin with it, nothing else
    std::vector<Suggestion> first{out.rows.front()}, pages(out.rows.begin() + 1, out.rows.end()), search;
    if (!pages.empty() && pages.back().kind == Kind::Search) { search.push_back(pages.back()); pages.pop_back(); }

    struct Ranked { Suggestion row; int rank; std::uint64_t used; };
    std::vector<Ranked> open;
    for (const auto& t : tabs) {
        const int rank = Rank(words, t.title, t.url); if (rank < 0 || (one && rank)) continue;
        Suggestion row; row.kind = Kind::Tab; row.tab = t.serial; row.url = t.url; row.text = AddressBar::MatchText(t.url); row.title = t.title; row.site = AddressBar::SiteOf(t.url); Mark(row, query);
        open.push_back({std::move(row), rank, t.used});
    }
    std::stable_sort(open.begin(), open.end(), [](const Ranked& a, const Ranked& b) { return a.rank != b.rank ? a.rank < b.rank : a.used > b.used; });
    // The same page open twice is one row, the tab used last.
    std::vector<Suggestion> shown; std::vector<std::wstring> keys;
    for (auto& t : open) {
        if (shown.size() == MaxTabs) break;
        const auto key = AddressBar::Key(t.row.url); if (std::find(keys.begin(), keys.end(), key) != keys.end()) continue;
        keys.push_back(key); shown.push_back(std::move(t.row));
    }
    // A page already offered as a tab is not offered again as a page.
    pages.erase(std::remove_if(pages.begin(), pages.end(), [&](const Suggestion& p) { return p.kind == Kind::Site && !p.host && std::find(keys.begin(), keys.end(), AddressBar::Key(p.url)) != keys.end(); }), pages.end());

    std::vector<Ranked> kept; std::vector<std::wstring> seen = keys;
    auto known = [&](Suggestion& p, const std::wstring& key) { if (p.kind != Kind::Site || p.host || AddressBar::Key(p.url) != key) return false; p.favorite = true; return true; };
    favorites([&](const std::wstring& title, const std::wstring& url) {
        const int rank = Rank(words, title, url); if (rank < 0 || (one && rank)) return;
        const auto key = AddressBar::Key(url); bool here = known(first.front(), key); for (auto& p : pages) here = known(p, key) || here;
        if (here || std::find(seen.begin(), seen.end(), key) != seen.end()) return;
        seen.push_back(key); Suggestion row; row.kind = Kind::Site; row.favorite = row.unvisited = true; row.url = url; row.text = AddressBar::MatchText(url); row.title = title; row.site = AddressBar::SiteOf(url); Mark(row, query);
        kept.push_back({std::move(row), rank, 0});
    });
    std::stable_sort(kept.begin(), kept.end(), [](const Ranked& a, const Ranked& b) { return a.rank < b.rank; });
    // Visited pages, then the bookmarks not visited lately (two at least when there are), then the sites Fae only knows by name.
    std::vector<Suggestion> known_, popular; for (auto& p : pages) (p.popular ? popular : known_).push_back(std::move(p));
    const size_t room = MaxPages - std::min<size_t>(kept.size(), 2); if (known_.size() > room) known_.resize(room);
    for (auto& k : kept) if (known_.size() < MaxPages) known_.push_back(std::move(k.row));
    for (auto& p : popular) if (known_.size() < MaxPages) known_.push_back(std::move(p));

    std::vector<std::pair<int, Suggestion>> does;
    if (!one && !AddressBar::LooksLikeAddress(AddressBar::Trim(typed))) for (const auto& a : actions) {
        const int rank = RankAction(words, a); if (rank < 0 || (rank && query.size() < 3)) continue;
        Suggestion row; row.kind = Kind::Action; row.action = a.id; row.text = a.label; row.icon = a.icon; row.keys = a.keys; Mark(row, query); does.push_back({rank, std::move(row)});
    }
    std::stable_sort(does.begin(), does.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    if (does.size() > MaxActions) does.resize(MaxActions);

    // An action called by its name comes before the pages, one found by another name after them.
    out.rows = std::move(first);
    for (auto& r : shown) out.rows.push_back(std::move(r));
    for (auto& d : does) if (!d.first) out.rows.push_back(std::move(d.second));
    for (auto& r : known_) out.rows.push_back(std::move(r));
    for (auto& d : does) if (d.first) out.rows.push_back(std::move(d.second));
    for (auto& r : search) out.rows.push_back(std::move(r));
}
// `most` rows on screen: the last ones go first, never the first row nor the search at the foot.
inline void Fit(Suggestions& out, size_t most) {
    most = std::max<size_t>(most, 2);
    while (out.rows.size() > most) out.rows.erase(out.rows.end() - (out.rows.back().kind == Kind::Search ? 2 : 1));
}
} // namespace Omni
