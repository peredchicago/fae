#pragma once
// Bookmarks, a page of the sheet: a row of the most visited, their page's picture (or their site's icon when it has
// none worth showing: src/page-sight.h), then one card per folder (« Parent › Nom » for one inside another), « Autres favoris »
// for the links of no folder and « Barre de favoris », folded: it is already in sight above.
// A line opens (middle click, Ctrl: a new tab), is dragged to another place or onto the bar, and has its own menu; a
// folder's name is changed where it is. Searching gives the plain list. The store and every change stay the host's.
#include <map>
#include <set>
#include "bookmark-drag.h"
#include "bookmark-folder-style.h"
#include "bookmarks.h"
#include "history-sheet.h"

namespace NativeChrome { namespace BookmarkSheet {
namespace BM = Bookmarks;
struct Hooks {
    std::function<void(const std::wstring& url, bool newTab)> open; std::function<void(BM::Id)> remove; std::function<void(BM::Id, RECT)> edit; std::function<void(BM::Id, int)> move;
    std::function<void(BM::Id, POINT, const RECT*, bool keyboard)> menu; std::function<void(BM::Id)> drag; std::function<void()> import, folder;   // import: null in a private window
    std::function<Sheet::Image(const std::wstring& site)> icon; std::function<std::wstring()> archive; std::function<std::map<std::wstring, int>()> visits;   // AddressBar::Key: how many
};
inline std::wstring PathOf(const BM::Store& s, BM::Id id) {
    std::wstring path; const auto* n = s.Find(id); int guard = 0;
    while (n && n->parent && guard++ < 16) { const auto* p = s.Find(n->parent); if (!p) break; path = path.empty() ? p->title : p->title + L" › " + path; n = p; } return path;
}
inline bool Matches(const BM::Node& n, const std::wstring& query) {   // every word, in the title or the address
    const std::wstring q = AddressBar::Lower(AddressBar::Trim(query)), title = AddressBar::Lower(BM::DisplayTitle(n)), text = AddressBar::Lower(AddressBar::MatchText(n.url)); size_t at = 0;
    while (at < q.size()) { size_t end = q.find_first_of(L" \t", at); if (end == std::wstring::npos) end = q.size(); const auto w = q.substr(at, end - at); if (!w.empty() && title.find(w) == std::wstring::npos && text.find(w) == std::wstring::npos) return false; at = end + 1; } return true;
}
struct Entry { BM::Id id = 0; bool folder = false, header = false; std::wstring title, detail, site, url; int count = 0; FolderStyle::Look look; };
struct Card { int header = 0; std::vector<int> lines; D2D1_RECT_F box{}; };

class Page final : public Sheet::Page {
    static constexpr int TopBase = Sheet::FirstId, MoreBase = 1000, RowBase = 10000;   // a row and its button: RowBase + 2 * entry
    static constexpr float gap = 16, line = 30, head = 30, foot = 6, picture = 236; static constexpr int most = 12;
    const BM::Store* store_ = nullptr; Hooks hooks_; FilePreview::Service& pictures_; std::vector<Entry> entries_; std::vector<Card> cards_; std::vector<BM::Id> tops_; std::set<BM::Id> whole_; std::set<std::wstring> plain_; bool rank_ = false; BM::Id renaming_ = 0;   // plain_: files whose picture shows nothing
    BookmarkDrag::Mark mark_ = BookmarkDrag::Mark::None; int markCard_ = -1, markEntry_ = -1;
    static int RowId(int entry) { return RowBase + 2 * entry; }
    Entry Make(const BM::Node& n) const {
        Entry e; e.id = n.id; e.folder = n.kind == BM::Kind::Folder; e.title = BM::DisplayTitle(n); e.url = n.url; if (e.title.empty()) e.title = e.folder ? std::wstring(TR(bookmarks_unnamed_folder)) : n.url;
        if (e.folder) e.look = FolderStyle::Resolve(n.icon, n.color); else { e.detail = AddressBar::MatchText(n.url); e.site = AddressBar::SiteOf(n.url); } return e;
    }
    bool Searching() const { return !AddressBar::Trim(query).empty(); }
    void Model() {
        entries_.clear(); cards_.clear(); if (!store_) return;
        if (Searching()) {
            for (BM::Id root : {BM::BarRoot, BM::OtherRoot}) for (BM::Id top : store_->Root(root).children) for (BM::Id id : store_->Subtree(top)) if (const auto* n = store_->Find(id); n && !BM::IsSeparator(*n) && Matches(*n, query)) { auto e = Make(*n); e.detail = e.folder ? PathOf(*store_, id) : e.detail; entries_.push_back(std::move(e)); } return;
        }
        const auto card = [&](BM::Id id) {
            const auto* n = store_->Find(id); if (!n) return; Card c; c.header = static_cast<int>(entries_.size()); auto e = Make(*n); e.header = true; if (!BM::Store::IsRoot(id) && !BM::Store::IsRoot(n->parent)) { const auto path = PathOf(*store_, id); const auto cut = path.find(L" › "); if (cut != std::wstring::npos) e.detail = path.substr(cut + 3); }
            int links = 0; entries_.push_back(e); for (BM::Id k : n->children) if (const auto* x = store_->Find(k); x && x->kind == BM::Kind::Link && !BM::IsSeparator(*x)) { ++links; c.lines.push_back(static_cast<int>(entries_.size())); entries_.push_back(Make(*x)); }
            entries_[c.header].count = links; if (links || !BM::Store::IsRoot(id)) cards_.push_back(std::move(c)); };
        for (BM::Id root : {BM::BarRoot, BM::OtherRoot}) for (BM::Id top : store_->Root(root).children) for (BM::Id id : store_->Subtree(top)) if (const auto* n = store_->Find(id); n && n->kind == BM::Kind::Folder) card(id);
        card(BM::OtherRoot); card(BM::BarRoot);
    }
    // The row at the top: the most visited, those with a picture first, one per site while there are others. It is there once two
    // of them have a picture, and it is always whole.
    void Rank() {
        tops_.clear(); if (!store_) return; const auto dir = hooks_.archive ? hooks_.archive() : L""; if (dir.empty()) return; auto kept = HistorySheet::Pictured(dir); for (auto& name : plain_) kept.erase(name); if (kept.empty()) return;
        const auto visits = hooks_.visits ? hooks_.visits() : std::map<std::wstring, int>{}; struct Pick { bool pictured; int visits; BM::Id id; std::wstring site, page; }; std::vector<Pick> all; std::set<std::wstring> pages;
        for (BM::Id root : {BM::BarRoot, BM::OtherRoot}) for (BM::Id top : store_->Root(root).children) for (BM::Id id : store_->Subtree(top)) if (const auto* n = store_->Find(id); n && n->kind == BM::Kind::Link && !BM::IsSeparator(*n)) { auto page = HistorySheet::PictureName(dir, n->url); const auto v = visits.find(AddressBar::Key(n->url)); const bool pictured = kept.count(page) > 0; if (pictured) pages.insert(page); all.push_back({pictured, v == visits.end() ? 0 : v->second, id, AddressBar::SiteOf(n->url), std::move(page)}); }
        if (pages.size() < 2) return; std::stable_sort(all.begin(), all.end(), [](const Pick& a, const Pick& b) { return a.pictured != b.pictured ? a.pictured : a.visits > b.visits; });
        std::set<std::wstring> sites; pages.clear(); for (int pass = 0; pass < 2; ++pass) for (auto& p : all) if (tops_.size() < 4 && std::find(tops_.begin(), tops_.end(), p.id) == tops_.end() && (pass || sites.insert(p.site).second) && pages.insert(p.page).second) tops_.push_back(p.id);   // never one page's picture twice
    }
    Sheet::Image Icon(const std::wstring& site) const { return hooks_.icon ? hooks_.icon(site) : nullptr; }
    bool Folded(const Card& c) const { return entries_[c.header].id == BM::BarRoot && cards_.size() > 1 && !c.lines.empty(); }   // the bar's own links: one line that opens them
    int Shown(const Card& c) const { const int n = static_cast<int>(c.lines.size()); return whole_.count(entries_[c.header].id) ? n : Folded(c) ? 0 : n <= most + 1 ? n : most; }
    float Tall(const Card& c) const { const int n = static_cast<int>(c.lines.size()), extra = n > most + 1 || Folded(c) ? 1 : 0; return head + std::max(1, Shown(c) + extra) * line + foot; }

    void Row(Sheet::Frame& f, int i, D2D1_RECT_F b, float iconAt, float textAt) {
        const auto& e = entries_[i]; const int id = RowId(i); const D2D1_RECT_F cross{b.right - 30, b.top + 3, b.right - 6, b.bottom - 3}; const auto s = f.State(id), x = f.State(id + 1); const float lit = std::max(s.hover, x.hover);
        if (f.Seen(b)) { Kit::RowPlate(f.c, b, {lit, s.press, s.focus, false}); f.Site(Icon(e.site), {iconAt, (b.top + b.bottom) / 2 - 8, iconAt + 16, (b.top + b.bottom) / 2 + 8}); f.Text(e.title, {textAt, b.top, b.right - (lit > 0 || s.focus ? 34.f : 10.f), b.bottom}); if (lit > 0 || s.focus) f.Icon(L"croix", cross, 12, x.hover > 0 ? 1 : Design::Text::label); }
        auto& row = f.Hot(id, b, e.title, Accessibility::Role::ListItem); row.help = e.detail; row.automation = L"BookmarkRow"; row.cursor = IDC_HAND; if (f.Measure(e.title) > b.right - 10 - textAt) row.tip = e.title;
        auto& del = f.Hot(id + 1, cross, TR(common_delete)); del.automation = L"BookmarkRemove"; del.tip = del.name; del.focusable = false;
    }
    void Folder(Sheet::Frame& f, int at, D2D1_RECT_F b) {
        auto& c = cards_[at]; c.box = b; const auto& e = entries_[c.header]; const int id = RowId(c.header); const auto s = f.State(id); const bool root = BM::Store::IsRoot(e.id); const auto rowOf = [&](int k) { const float y = b.top + head + k * line; return D2D1_RECT_F{b.left + 4, y, b.right - 4, y + line}; };
        if (f.Seen(b)) { f.c.SolidBrush()->SetColor(Design::Tone(Design::Surface::raised)); f.c.FillCorners(b, Design::Radius::field); if (mark_ == BookmarkDrag::Mark::Into && markCard_ == at) f.c.FocusRing(b, Design::Radius::field); }
        const D2D1_RECT_F title = TitleRect(c); const float lit = root ? 0.f : std::max({s.hover, s.press, s.focus ? 1.f : 0.f}); float x = title.left;
        if (e.look.styled && f.Seen(title)) { f.c.FolderLook(e.look, {x, title.top, x + 16, title.bottom}, 14); }
        if (renaming_ != e.id) { const auto parent = e.detail.empty() ? std::wstring() : e.detail + L" › "; const float pw = parent.empty() ? 0.f : std::min(f.Measure(parent, 12), (title.right - TextLeft(c)) * .5f); f.Text(parent, {TextLeft(c), title.top, TextLeft(c) + pw + 1, title.bottom}, 12, Design::Text::muted); f.Text(e.title, {TextLeft(c) + pw, title.top, title.right, title.bottom}, 12, Design::Text::label + (1 - Design::Text::label) * lit); }
        if (lit > 0) f.Icon(L"trois", {b.right - 34, title.top - 3, b.right - 10, title.bottom + 3}, 16, lit); else f.TextRight(std::to_wstring(e.count), {b.right - 60, title.top, b.right - 14, title.bottom}, 12, Design::Text::label);
        auto& h = f.Hot(id, {b.left + 4, b.top + 4, b.right - 4, b.top + head - 1}, TRF(downloads_line, e.title, TRP(bookmarks_count, e.count)), Accessibility::Role::Group); h.automation = L"BookmarkFolder"; h.focusable = h.enabled = !root; f.Ring(id, h.box, Design::Radius::Of(6));
        const int shown = Shown(c), n = static_cast<int>(c.lines.size()); for (int k = 0; k < shown; ++k) Row(f, c.lines[k], rowOf(k), b.left + 14, b.left + 42);
        if (!n) f.Text(TR(bookmarks_folder_empty), {b.left + 14, b.top + head, b.right - 14, b.top + head + line}, 14, Design::Text::muted);
        if (n > most + 1 || Folded(c)) { const auto r = rowOf(shown); const int more = MoreBase + at; const auto t = !shown ? TRP(bookmarks_show, n) : shown < n ? TRP(bookmarks_more, n - shown) : std::wstring(TR(common_collapse)); const auto v = f.State(more); if (f.Seen(r)) Kit::RowPlate(f.c, r, v); f.Icon(shown < n ? L"bas" : L"haut", {b.left + 14, r.top, b.left + 30, r.bottom}, 14, Design::Text::label); f.Text(t, {b.left + 42, r.top, r.right - 8, r.bottom}, 14, Design::Text::label); f.Hot(more, r, t).automation = L"BookmarkMore"; }
        if (markCard_ == at && markEntry_ >= 0) for (int k = 0; k < shown; ++k) if (c.lines[k] == markEntry_) { const auto r = rowOf(k); const float y = mark_ == BookmarkDrag::Mark::Before ? r.top : r.bottom; f.Fill({r.left + 6, y - 1, r.right - 6, y + 1}, 1, Design::Lavender()); }
    }
    static D2D1_RECT_F TitleRect(const Card& c) { return {c.box.left + 14, c.box.top + 9, c.box.right - 40, c.box.top + 27}; }
    float TextLeft(const Card& c) const { return c.box.left + 14 + (entries_[c.header].look.styled ? 22.f : 0.f); }
    void Top(Sheet::Frame& f, int i, D2D1_RECT_F b) {
        const auto* n = store_->Find(tops_[i]); if (!n) return; const auto e = Make(*n); const int id = TopBase + i; const auto dir = hooks_.archive ? hooks_.archive() : L"";
        if (!HistorySheet::PagePicture(f, pictures_, dir, n->url, b, Icon(e.site), sheet->Handle()) && plain_.insert(HistorySheet::PictureName(dir, n->url)).second) { rank_ = true; PostMessageW(sheet->Handle(), Sheet::RefreshMessage, 0, 0); }   // its icon now, another one in its place at once if (const auto s = f.State(id); s.hover > 0) f.Fill(b, Design::Radius::field, Design::Tone(1, .06f * s.hover)); f.Ring(id, b, Design::Radius::field);
        f.Site(Icon(e.site), {b.left, b.bottom + 10, b.left + 16, b.bottom + 26}); f.Text(e.title, {b.left + 24, b.bottom + 8, b.right, b.bottom + 28}); auto& s = f.Hot(id, {b.left, b.top, b.right, b.bottom + 30}, e.title, Accessibility::Role::ListItem); s.help = e.detail; s.automation = L"BookmarkTop"; s.cursor = IDC_HAND;
    }
    void Found(Sheet::Frame& f) {
        float y = f.top; if (entries_.empty()) { f.Text(TRF(history_no_results, AddressBar::Trim(query)), {f.left, y, f.right, y + 22}, 14, Design::Text::label); f.bottom = y + 22; return; } const float titleRight = f.left + f.Width() * .42f, whereAt = f.right - std::max(120.f, f.Width() * .22f);
        for (int i = 0; i < static_cast<int>(entries_.size()); ++i, y += 34) {
            const auto& e = entries_[i]; const D2D1_RECT_F b{f.left - 8, y, f.right + 6, y + 34}, cross{f.right - 24, y + 5, f.right, y + 29}; const int id = RowId(i); const auto s = f.State(id), x = f.State(id + 1); const auto where = e.folder ? e.detail : PathOf(*store_, e.id);
            if (f.Seen(b)) { Kit::RowPlate(f.c, b, {std::max(s.hover, x.hover), s.press, s.focus, false}); if (e.folder && e.look.styled) f.c.FolderLook(e.look, {f.left, y + 9, f.left + 16, y + 25}, 16); else if (e.folder) f.Icon(L"dossier", {f.left, y + 9, f.left + 16, y + 25}, 16); else f.Site(Icon(e.site), {f.left, y + 9, f.left + 16, y + 25});
                f.Text(e.title, {f.left + 26, y, titleRight, y + 34}); if (!e.folder) f.Text(e.detail, {titleRight + 16, y, whereAt - 16, y + 34}, 12, Design::Text::label); f.Text(where, {whereAt, y, f.right - 32, y + 34}, 12, Design::Text::label); if (s.hover + x.hover > 0 || s.focus) f.Icon(L"croix", cross, 12, x.hover > 0 ? 1 : Design::Text::label); }
            auto& row = f.Hot(id, b, e.title, Accessibility::Role::ListItem); row.help = e.folder ? where : TRF(downloads_line, e.detail, where); row.automation = L"BookmarkRow"; auto& del = f.Hot(id + 1, cross, TR(common_delete)); del.automation = L"BookmarkRemove"; del.tip = del.name; del.focusable = false;
        }
        f.bottom = y;
    }
    const Entry* Of(int id) const { const int i = (id - RowBase) / 2; return id >= RowBase && i < static_cast<int>(entries_.size()) ? &entries_[i] : nullptr; }
    BM::Id Which(int id) const { if (id >= TopBase && id < TopBase + static_cast<int>(tops_.size())) return tops_[id - TopBase]; const auto* e = Of(id); return e ? e->id : 0; }
    int SpotOf(BM::Id id) const { for (int i = 0; i < static_cast<int>(entries_.size()); ++i) if (entries_[i].id == id) return RowId(i); return 0; }
public:
    explicit Page(FilePreview::Service& pictures) : pictures_(pictures) {}
    void Bind(const BM::Store* store, Hooks hooks) { store_ = store; hooks_ = std::move(hooks); }
    std::wstring Title() override { return TR(bookmarks_title); }
    const wchar_t* Automation() override { return L"Bookmarks"; }
    std::wstring Placeholder() override { return TR(bookmarks_find); }
    std::vector<Sheet::HeadButton> Buttons() override { std::vector<Sheet::HeadButton> b; if (hooks_.import) b.push_back({Sheet::HeadBase, TR(import_action), L"tele"}); b.push_back({Sheet::HeadBase + 1, TR(bookmark_new_folder_name), L"dossierplus"}); return b; }
    std::wstring Said() override { const int n = store_ ? static_cast<int>(store_->CountLinks(BM::BarRoot) + store_->CountLinks(BM::OtherRoot)) : 0; return n ? TRP(bookmarks_announce_count, n) : std::wstring(TR(bookmarks_announce_none)); }
    void Opening(bool) override { whole_.clear(); plain_.clear(); Rank(); Model(); }
    void Closed(bool) override { pictures_.Clear(); mark_ = BookmarkDrag::Mark::None; markCard_ = markEntry_ = -1; }
    void Searched() override { Model(); }
    void Changed() { plain_.clear(); if (!sheet || !sheet->Shows(*this)) return; Rank(); Model(); sheet->Refresh(); }
    void Body(Sheet::Frame& f) override {
        if (std::exchange(rank_, false)) Rank(); if (Searching()) { Found(f); return; } if (cards_.empty()) { f.Text(TR(bookmarks_empty), {f.left, f.top, f.right, f.top + 20}); f.Text(TR(bookmarks_empty_hint), {f.left, f.top + 22, f.right, f.top + 40}, 12, Design::Text::label); f.bottom = f.top + 40; return; }
        const float wide = f.Width(); const int columns = wide >= 900 ? 4 : wide >= 640 ? 3 : 2; const float cell = (wide - (columns - 1) * gap) / columns; const float y = f.top; std::vector<float> at(columns, y); const auto x = [&](int k) { return std::round(f.left + k * (cell + gap)); };
        if (!tops_.empty()) { const float tall = std::min(picture, std::round(cell * .86f)); for (int i = 0; i < static_cast<int>(tops_.size()) && i < columns; ++i) { Top(f, i, {x(i), y, std::round(x(i) + cell), y + tall}); at[i] = y + tall + 30 + gap; } }   // the first folders stand beside the pictures when there are fewer than four
        const int n = static_cast<int>(cards_.size()); const bool level = tops_.empty() || static_cast<int>(tops_.size()) >= columns; float row = 0; if (n <= columns && level) for (auto& c : cards_) row = std::max(row, Tall(c));   // one row: the same height
        for (int i = 0; i < n; ++i) { const int k = row > 0 ? i : static_cast<int>(std::min_element(at.begin(), at.end()) - at.begin()); const float tall = row > 0 ? row : Tall(cards_[i]); Folder(f, i, {x(k), at[k], std::round(x(k) + cell), at[k] + tall}); at[k] += tall + gap; }
        f.bottom = *std::max_element(at.begin(), at.end()) - gap;
    }
    void Activate(int id, bool keyboard, bool newTab) override {
        if (id == Sheet::HeadBase) { if (hooks_.import) hooks_.import(); return; } if (id == Sheet::HeadBase + 1) { if (hooks_.folder) hooks_.folder(); return; }
        if (id >= MoreBase && id < RowBase) { const int c = id - MoreBase; if (c < static_cast<int>(cards_.size())) { const auto folder = entries_[cards_[c].header].id; if (!whole_.erase(folder)) whole_.insert(folder); sheet->Refresh(); } return; }
        const auto which = Which(id); const auto* n = store_ ? store_->Find(which) : nullptr; if (!n) return; if (id >= RowBase && (id - RowBase) % 2) { if (hooks_.remove) hooks_.remove(which); return; }
        if (n->kind == BM::Kind::Link) { if (hooks_.open) hooks_.open(n->url, newTab); return; }
        if (Searching()) { query.clear(); Model(); sheet->Refresh(); if (const int s = SpotOf(which)) sheet->FocusSpot(s, keyboard); return; }
        const RECT r = sheet->ScreenBox(id); Menu(id, {r.right, r.bottom}, keyboard);   // a folder's name: what can be done with it
    }
    void Menu(int id, POINT at, bool keyboard) { const auto which = Which(id); if (!which || BM::Store::IsRoot(which) || !hooks_.menu) return; const RECT r = sheet->ScreenBox(id); hooks_.menu(which, at, keyboard ? &r : nullptr, keyboard); }
    void Middle(int id) override { const auto* n = store_ ? store_->Find(Which(id)) : nullptr; if (n && n->kind == BM::Kind::Link && hooks_.open && (id < RowBase || (id - RowBase) % 2 == 0)) hooks_.open(n->url, true); }
    void Context(int id, POINT at, bool keyboard) override { Menu(id, at, keyboard); }
    bool Pull(int id, POINT) override { const auto which = Which(id); if (!which || BM::Store::IsRoot(which) || !hooks_.drag || (id >= RowBase && (id - RowBase) % 2)) return false; hooks_.drag(which); return true; }
    bool Key(int id, WPARAM key) override {
        const auto which = Which(id); if (!which || BM::Store::IsRoot(which)) return false; if (key == VK_DELETE) { if (hooks_.remove) hooks_.remove(which); return true; } if (key == VK_F2) { if (hooks_.edit) hooks_.edit(which, sheet->ScreenBox(id)); return true; }
        if ((key == VK_UP || key == VK_DOWN) && GetKeyState(VK_MENU) < 0) { if (hooks_.move) hooks_.move(which, key == VK_UP ? -1 : 1); if (const int s = SpotOf(which)) sheet->FocusSpot(s); return true; } return false;
    }
    int First() override { return entries_.empty() ? 0 : RowId(0); }
    // ---- For the host: renaming in place, dragging ----
    void FocusBookmark(BM::Id id) { if (const int s = SpotOf(id)) sheet->FocusSpot(s); }
    bool Unfold(BM::Id id) { if (!sheet || !sheet->Shows(*this) || Searching()) return false; const int s = SpotOf(id); if (!s) return false; sheet->Reveal(s); return true; }   // in view at once
    void SetRenaming(BM::Id id) { if (id != renaming_) { renaming_ = id; if (sheet && sheet->Shows(*this)) sheet->Invalidate(); } }
    bool TitleBox(BM::Id id, RECT& box) const {   // client pixels, false when it is not in view
        if (!sheet || !sheet->Shows(*this) || Searching()) return false;
        for (auto& c : cards_) if (entries_[c.header].id == id && !BM::Store::IsRoot(id)) { auto r = TitleRect(c); r.left = TextLeft(c); if (!entries_[c.header].detail.empty()) r.left += std::min(sheet->Painter().TextWidth(entries_[c.header].detail + L" › ", 12, false, true) + 1, (r.right - r.left) * .5f); if (r.top < sheet->HeadBottom() || r.bottom > sheet->Foot()) return false; box = sheet->ClientBox(r); return box.right > box.left + 20; }
        return false;
    }
    BookmarkDrag::Drop DropAt(POINT screen, BM::Id dragged) {
        mark_ = BookmarkDrag::Mark::None; markCard_ = markEntry_ = -1; BookmarkDrag::Drop none; if (!sheet || !sheet->Shows(*this) || Searching()) { return none; } const auto p = sheet->ToDip(screen); sheet->Invalidate(); sheet->Nudge(p.y); if (p.y < sheet->HeadBottom()) return none;
        const auto set = [&](int card, int entry, BookmarkDrag::Mark mark, BM::Id parent, std::size_t index) { if (!BookmarkDrag::Accepts(*store_, dragged, parent)) return none; markCard_ = card; markEntry_ = entry; mark_ = mark; return BookmarkDrag::Drop{parent, index, true}; };
        for (int i = 0; i < static_cast<int>(cards_.size()); ++i) {
            auto& c = cards_[i]; if (!PopupKit::Contains(c.box, p.x, p.y)) continue; const float y = p.y - c.box.top - head; const int k = static_cast<int>(std::floor(y / line)); if (y < 0 || k >= Shown(c)) return set(i, -1, BookmarkDrag::Mark::Into, entries_[c.header].id, BM::End);
            const auto id = entries_[c.lines[k]].id; if (id == dragged) return none; const bool after = y - k * line >= line / 2; return set(i, c.lines[k], after ? BookmarkDrag::Mark::After : BookmarkDrag::Mark::Before, entries_[c.header].id, store_->IndexOf(id) + (after ? 1 : 0));
        }
        return none;
    }
    void ClearDrop() { if (markCard_ < 0) return; mark_ = BookmarkDrag::Mark::None; markCard_ = markEntry_ = -1; if (sheet) sheet->Invalidate(); }
    const std::vector<Entry>& Entries() const { return entries_; }
};
}}  // namespace NativeChrome::BookmarkSheet
