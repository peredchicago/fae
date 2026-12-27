#pragma once
// History, a page of the sheet: a day hour by hour. Seven days to choose from (older weeks one step away),
// then a lane per site, its address at the left, a bar for each page over the time it was in front; pages too close to
// tell apart share one bar, whose pages the foot then shows. At the foot, the day's last pages: a card for each one that
// has a picture, a line for the others. « Liste » shows the same day as rows, newest first.
// Searching turns the sheet into the plain list, newest first. The archive is read on a worker, never on the UI thread.
#include <atomic>
#include <condition_variable>
#include <map>
#include <mutex>
#include <set>
#include <thread>
#include "download-sheet.h"
#include "history.h"
#include "history-archive.h"

namespace NativeChrome { namespace HistorySheet {
using HistoryArchive::Span; using HistoryView::Entry;
constexpr std::int64_t DayMs = 86400000LL, HourMs = 3600000LL;
struct Ask { std::wstring dir, query; std::int64_t from = 0, to = 0; std::vector<std::int64_t> edges; std::size_t limit = 200; };
// The names of the pictures kept beside the archive: what has one is a card, the rest a line. Reads a folder.
inline std::set<std::wstring> Pictured(const std::wstring& dir) {
    std::set<std::wstring> names; WIN32_FIND_DATAW f{}; if (dir.empty()) return names;
    if (HANDLE h = FindFirstFileExW((HistoryArchive::PictureDir(dir) + L"\\*.jpg").c_str(), FindExInfoBasic, &f, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH); h != INVALID_HANDLE_VALUE) { do names.insert(f.cFileName); while (FindNextFileW(h, &f)); FindClose(h); } return names;
}
inline std::wstring PictureName(const std::wstring& dir, const std::wstring& url) { const auto file = HistoryArchive::PictureFile(dir, url); return file.substr(file.find_last_of(L'\\') + 1); }
struct Answer { std::vector<Span> day; std::vector<int> counts; std::vector<Entry> found; std::size_t total = 0; std::int64_t oldest = 0; std::set<std::wstring> kept; bool ok = false; };
inline Answer Read(const Ask& a) {
    Answer r; HistoryArchive::Queue().Flush();
    if (!a.query.empty()) { std::vector<AddressBar::Visit> rows; r.ok = HistoryArchive::Search(a.dir, a.query, a.limit, rows, r.total); for (auto& v : rows) r.found.push_back(HistoryView::MakeEntry(v)); return r; }
    r.ok = HistoryArchive::Day(a.dir, a.from, a.to, r.day); HistoryArchive::Counts(a.dir, a.edges, r.counts); r.oldest = HistoryArchive::Oldest(a.dir); r.kept = Pictured(a.dir); return r;
}
struct Hooks {
    std::function<void(const std::wstring& url, bool newTab)> open; std::function<void(const std::wstring& url)> remove; std::function<void()> clear;
    std::function<Sheet::Image(const std::wstring& site)> icon; std::function<std::wstring()> current; std::function<std::wstring()> archive;   // the profile's folder, "" without an archive
    std::function<void(const std::wstring& url, POINT, const RECT*, bool keyboard)> menu; std::function<void()> settle;                      // settle: what is in front now is written
};
// One bar: one page, or several too close to tell apart.
struct Bar { std::vector<int> spans; std::int64_t start = 0, stop = 0; float left = 0, right = 0; };
struct Lane { std::wstring host, site; std::int64_t last = 0; std::vector<int> spans; std::vector<Bar> bars; };

// A page's picture from the small store beside the archive (`dir`) under a 1 px edge, else its site's icon on the tile.
// False: the file is there and shows nothing (kept before pictures were sorted, src/page-sight.h).
inline bool PagePicture(Sheet::Frame& f, FilePreview::Service& pictures, const std::wstring& dir, const std::wstring& url, D2D1_RECT_F b, const Sheet::Image& icon, HWND notify) {
    const auto look = dir.empty() ? nullptr : pictures.Get(HistoryArchive::PictureFile(dir, url), L"", true, notify, Sheet::RefreshMessage);
    if (look && look->picture && !look->plain && f.Picture(look->image, b, Design::Radius::field)) { if (f.Seen(b)) { f.c.SolidBrush()->SetColor(Design::Tone(Design::Surface::pressed)); f.c.StrokeCorners(b, Design::Radius::field, 1); } return true; }
    f.Round(b, Design::Radius::field, Design::Surface::raised); f.Site(icon, b, 40); return !(look && look->picture && look->plain);
}

class Page final : public Sheet::Page {
    static constexpr int DayBase = Sheet::FirstId, Before = DayBase + 8, After = DayBase + 9, BarBase = 1000, CardBase = 50000, RowBase = 100000, RowDrop = 600000, More = 99999, ListButton = Sheet::HeadBase + 1;
    static constexpr float column = 168, laneSmall = 30, laneLarge = 56, cardText = 42, lineTall = 34, rowTall = 34;
    const AddressBar::History* memory_ = nullptr; Hooks hooks_; FilePreview::Service& pictures_; std::int64_t now_ = 0, offset_ = 0; int week_ = 0, day_ = 0, chosen_ = 0, page_ = 0; std::size_t limit_ = 200;
    std::vector<Span> spans_; std::vector<Lane> lanes_; std::vector<int> counts_; std::vector<Entry> found_; std::size_t total_ = 0; std::int64_t oldest_ = 0; std::vector<std::wstring> cards_; std::map<int, const Bar*> bars_; bool known_ = false, jumped_ = false, list_ = true;   // list_: the day as rows, as long as Fae runs
    std::wstring dir_; std::set<std::wstring> kept_; std::vector<std::wstring> latest_; bool pictures_day_ = false; int pictured_ = 0;   // latest_: the day's pages, newest first; pictured_: how many of cards_ are cards
    std::mutex lock_; std::shared_ptr<Answer> answer_; std::atomic<unsigned> turn_{0}; int working_ = 0; std::condition_variable idle_;
    std::int64_t DayStart(int back) const { return (Downloads::FloorDiv(now_ + offset_, DayMs) - back) * DayMs - offset_; }
    void Times() { now_ = DownloadsUI::UnixNowMs(); offset_ = DownloadsUI::LocalOffsetMs(); }
    Ask Question() const { Ask a; a.query = AddressBar::Trim(query); a.from = DayStart(day_); a.to = a.from + DayMs; for (int i = 6; i >= -1; --i) a.edges.push_back(DayStart(week_ * 7 + i)); a.limit = limit_; return a; }
    void Load() {
        Times(); Ask a = Question(); a.dir = dir_ = hooks_.archive ? hooks_.archive() : L""; const unsigned turn = ++turn_;
        if (a.dir.empty() || immediate) { Take(a.dir.empty() ? Remembered(a) : Read(a)); return; }
        { std::lock_guard<std::mutex> hold(lock_); ++working_; }
        std::thread([this, a, turn, to = sheet->Handle()] {
            auto r = std::make_shared<Answer>(turn == turn_ ? Read(a) : Answer{}); if (turn == turn_ && !r->ok) *r = Answer{};
            { std::lock_guard<std::mutex> hold(lock_); if (turn == turn_) answer_ = r; } PostMessageW(to, Sheet::RefreshMessage, 0, 0);
            { std::lock_guard<std::mutex> hold(lock_); --working_; idle_.notify_all(); }
        }).detach();
    }
    // Without the archive (a private window): the pages in memory, each at its last visit.
    Answer Remembered(const Ask& a) const {
        Answer r; r.ok = true; if (!memory_) return r; if (!a.query.empty()) { r.found = HistoryView::Entries(*memory_, a.query); r.total = r.found.size(); return r; } r.counts.assign(7, 0);
        for (const auto& v : memory_->Items()) { if (v.last >= a.from && v.last < a.to) r.day.push_back({v.url, v.title, v.visits, v.last, v.last}); for (int i = 0; i < 7; ++i) if (v.last >= a.edges[i] && v.last < a.edges[i + 1]) ++r.counts[i]; if (v.last > 0 && (!r.oldest || v.last < r.oldest)) r.oldest = v.last; }
        std::stable_sort(r.day.begin(), r.day.end(), [](const Span& x, const Span& y) { return x.start < y.start; }); return r;
    }
    void Take(Answer a) { known_ = true; if (!query.empty()) { found_ = std::move(a.found); total_ = std::max(a.total, found_.size()); return; } spans_ = std::move(a.day); counts_ = std::move(a.counts); kept_ = std::move(a.kept); if (a.oldest) oldest_ = a.oldest; Group(); Rows();
        // An older week opens on its last day that has pages.
        if (std::exchange(jumped_, false) && week_ && counts_.size() == 7 && !counts_[6]) for (int i = 5; i >= 0; --i) if (counts_[i]) { day_ = week_ * 7 + 6 - i; Load(); return; } }
    void Group() {
        lanes_.clear(); chosen_ = page_ = 0; std::map<std::wstring, size_t> at;
        for (int i = 0; i < static_cast<int>(spans_.size()); ++i) { auto& s = spans_[i]; const auto host = HistoryView::HostOf(s.url); auto [it, fresh] = at.emplace(host, lanes_.size()); if (fresh) lanes_.push_back({host, AddressBar::SiteOf(s.url), 0, {}, {}}); auto& l = lanes_[it->second]; l.spans.push_back(i); l.last = std::max(l.last, s.stop); }
        std::stable_sort(lanes_.begin(), lanes_.end(), [](const Lane& a, const Lane& b) { return a.last > b.last; });
        latest_.clear(); std::set<std::wstring> seen; for (auto s = spans_.rbegin(); s != spans_.rend() && latest_.size() < 200; ++s) if (seen.insert(AddressBar::Key(s->url)).second) latest_.push_back(s->url);
        Pictures();
    }
    void Pictures() { pictures_day_ = std::any_of(latest_.begin(), latest_.end(), [this](const std::wstring& u) { return HasPicture(u); }); }
    void Rows() {   // the day's pages, newest first
        found_.clear(); total_ = 0; if (!list_) return; std::set<std::wstring> seen; for (auto s = spans_.rbegin(); s != spans_.rend(); ++s) if (seen.insert(AddressBar::Key(s->url)).second) found_.push_back(HistoryView::MakeEntry({s->url, s->title, s->visits, s->stop}));
        std::stable_sort(found_.begin(), found_.end(), [](const Entry& a, const Entry& b) { return a.last > b.last; });   // in the order of the times they show
        total_ = found_.size();
    }
    bool HasPicture(const std::wstring& url) const { return !dir_.empty() && kept_.count(PictureName(dir_, url)) > 0; }
    // What the foot shows: the pages that have a picture as cards, the others by name in the columns left.
    void Choose(int rows) {
        const auto c = bars_.find(chosen_); const bool picked = c != bars_.end(); const auto all = picked ? Pages(*c->second) : latest_; const size_t most = picked && all.size() > 4 ? 2 : 4; std::set<std::wstring> hosts; cards_.clear();
        for (auto& u : all) if (cards_.size() < most && HasPicture(u) && (hosts.insert(HistoryView::HostOf(u)).second || picked || lanes_.size() < 4)) cards_.push_back(u);
        pictured_ = static_cast<int>(cards_.size()); const size_t room = static_cast<size_t>(4 - pictured_) * rows;
        for (auto& u : all) if (std::find(cards_.begin(), cards_.begin() + pictured_, u) == cards_.begin() + pictured_) { if (!picked && cards_.size() - pictured_ >= room) break; cards_.push_back(u); }
    }
    static std::wstring TitleOf(const Span& s) { return HistoryView::MakeEntry({s.url, s.title, s.visits, s.stop}).title; }
    std::wstring When(std::int64_t a, std::int64_t b) const { const auto x = HistoryView::ClockText(a, offset_), y = HistoryView::ClockText(b, offset_); return x == y ? x : TRF(history_from_to, x, y); }
    std::wstring ShortDay(int back) const {
        if (!back) return TR(period_today); using I = I18n::Id; static const I days[] = {I::weekday_short_4, I::weekday_short_5, I::weekday_short_6, I::weekday_short_7, I::weekday_short_1, I::weekday_short_2, I::weekday_short_3};
        const auto z = Downloads::FloorDiv(now_ + offset_, DayMs) - back; const auto c = HistoryView::CivilFromDays(z); return week_ ? HistoryView::DateText(DayStart(back) + 12 * HourMs, now_, offset_) : TRF(history_short_day, I18n::T(days[((z % 7) + 7) % 7]), std::to_wstring(c.day));
    }
    Sheet::Image Icon(const std::wstring& site) const { return hooks_.icon ? hooks_.icon(site) : nullptr; }
    // The bars of a lane over `x(t)`: at least 14 wide, two that touch are one.
    template <class X> void Bars(Lane& l, X x) {
        l.bars.clear(); for (int i : l.spans) { const auto& s = spans_[i]; const float a = x(s.start), b = std::max(a + 14, x(s.stop)); if (!l.bars.empty() && a < l.bars.back().right + 2) { auto& p = l.bars.back(); p.spans.push_back(i); p.right = std::max(p.right, b); p.stop = std::max(p.stop, s.stop); } else l.bars.push_back({{i}, s.start, s.stop, a, b}); }
    }
    std::vector<std::wstring> Pages(const Bar& b) const { std::vector<std::wstring> out; for (auto i = b.spans.rbegin(); i != b.spans.rend(); ++i) { const auto& u = spans_[*i].url; if (std::none_of(out.begin(), out.end(), [&](const std::wstring& o) { return AddressBar::Key(o) == AddressBar::Key(u); })) out.push_back(u); } return out; }
    const Span* Last(const std::wstring& url) const { const Span* s = nullptr; for (auto& x : spans_) if (x.url == url) s = &x; return s; }

    void Days(Sheet::Frame& f, float y) {
        const float gap = 6, w = (f.Width() - 6 * gap) / 7;
        for (int i = 0; i < 7; ++i) {
            const int back = week_ * 7 + 6 - i; const float x = f.left + i * (w + gap); const D2D1_RECT_F b{std::round(x), y, std::round(x + w), y + 32}; const bool on = back == day_; const int n = i < static_cast<int>(counts_.size()) ? counts_[i] : 0; const auto name = ShortDay(back); const auto s = f.State(DayBase + i);
            if (f.Seen(b)) { f.Fill(b, Design::Radius::control, on ? D2D1_COLOR_F(Design::Tone(Design::Surface::selected)) : D2D1_COLOR_F(Kit::Between(Design::Surface::raised, Design::Surface::hover, std::max(s.hover, s.press)))); f.Ring(DayBase + i, b, Design::Radius::control); }
            f.Text(name, {b.left + 12, b.top, b.right - 40, b.bottom}, 14, n || on ? 1 : Design::Text::label); if (known_) f.TextRight(std::to_wstring(n), {b.right - 50, b.top, b.right - 12, b.bottom}, 12, on ? 1 : Design::Text::secondary);
            auto& spot = f.Hot(DayBase + i, b, TRF(history_day_pages, name, TRP(history_pages_count, n)), Accessibility::Role::TabItem); spot.selected = on; spot.automation = L"HistoryDay" + std::to_wstring(i);
        }
    }
    // The older weeks, in the corner the hours leave free.
    bool Older() const { return oldest_ && oldest_ < DayStart(week_ * 7 + 6); }
    void Weeks(Sheet::Frame& f, float hours) {
        const bool older = Older(); float bx = f.left - 6;
        if (older) { const auto t = std::wstring(TR(history_week_before)); const float w = 22 + f.Measure(t, 12) + 8; const D2D1_RECT_F b{bx, hours - 5, bx + w, hours + 19}; Link(f, Before, b, L"gauche", t); bx += w; }
        if (week_) { const auto t = std::wstring(TR(history_week_after)); const float w = older ? 24.f : 22 + f.Measure(t, 12) + 8; Link(f, After, {bx, hours - 5, bx + w, hours + 19}, L"droite", older ? L"" : t); }
    }
    // The day as rows, under the days which stay in place.
    void DayList(Sheet::Frame& f) {
        const float at = sheet->Scrolled(), y0 = f.top + at, room = sheet->Room() - y0 - Sheet::padBottom, hours = y0 + 44; Days(f, y0); Weeks(f, hours); const float first = week_ || Older() ? hours + 26 : y0 + 40; f.Rect({f.left, first, f.right, first + 1}, Design::Tone(Design::Surface::line));
        if (known_ && found_.empty()) f.Text(day_ || week_ ? std::wstring(TR(history_day_empty)) : HistoryView::EmptyText(L""), {f.left, first + 14, f.right, first + 36}, 14, Design::Text::label);
        float y = first + 6 - at; if (f.paint) f.c.RenderTarget()->PushAxisAlignedClip({0, first + 1, f.right + 20, f.viewBottom}, D2D1_ANTIALIAS_MODE_ALIASED);
        for (int i = 0; i < static_cast<int>(found_.size()); ++i, y += rowTall) if (y + rowTall > first) Row(f, i, {f.left - 8, y, f.right + 6, y + rowTall}, first + 1);
        if (f.paint) f.c.RenderTarget()->PopAxisAlignedClip(); f.bottom = f.top + std::max(room, y + at - y0);
    }
    void Timeline(Sheet::Frame& f) {
        const float at = sheet->Scrolled(), y0 = f.top + at, room = sheet->Room() - y0 - Sheet::padBottom; const bool wide = f.Width() >= 1480, tight = room < 330; Days(f, y0);
        const float hours = y0 + 32 + 12, first = hours + 20, xs = f.left + column; const int n = static_cast<int>(lanes_.size());
        Weeks(f, hours);
        if (!known_) { f.bottom = f.top + room; return; }
        if (!n) { f.Text(day_ || week_ ? std::wstring(TR(history_day_empty)) : HistoryView::EmptyText(L""), {f.left, first + 14, f.right, first + 36}, 14, Design::Text::label); f.bottom = f.top + room; return; }
        // The foot, then what is left for the lanes.
        const float cell = (f.Width() - 3 * 16) / 4; float pics = std::round(std::min(cell * (wide ? .77f : .62f), room - (first - y0) - (wide ? 7 * laneLarge : 6.9f * laneSmall) - 14 - cardText)); if (wide) pics = std::max(pics, std::min(cell * .5f, room * .3f)); const bool foot = !tight && (!pictures_day_ || pics >= 90); const float footTall = pictures_day_ ? pics + cardText : 3 * lineTall;
        const float laneFoot = foot ? y0 + room - footTall - 14 : y0 + room, space = laneFoot - first, tall = std::clamp(std::floor(space / n), laneSmall, wide ? laneLarge : 40.f), more = std::max(0.f, n * tall - space);
        // The hours of the day that hold something, eight at least.
        const std::int64_t day = DayStart(day_); std::int64_t a = DayMs, b = 0; for (auto& s : spans_) { a = std::min(a, s.start - day); b = std::max(b, std::min(s.stop, day + DayMs) - day); } if (!day_) b = std::max(b, now_ - day);
        int h0 = static_cast<int>(a / HourMs), h1 = std::min(24, static_cast<int>((b + HourMs - 1) / HourMs)); if (h1 - h0 < 8) { h0 = std::max(0, h1 - 8); h1 = h0 + 8; } const float per = (f.right - xs) / (h1 - h0); auto x = [&](std::int64_t t) { return xs + static_cast<float>(static_cast<double>(t - day) / HourMs - h0) * per; };
        const int step = per < 44 ? 2 : 1; for (int h = h0; h < h1; h += step) { const auto t = TRF(history_hour, std::to_wstring(h)); const float w = f.Measure(t, 12), hx = xs + (h - h0) * per; f.Text(t, {h == h0 ? hx : hx - w / 2, hours, hx + w + 2, hours + 16}, 12, Design::Text::label); }
        const auto line = Design::Tone(Design::Surface::line); f.Rect({f.left, first, f.right, first + 1}, line); const float end = std::min(first + n * tall - at, laneFoot);
        for (int h = h0; h < h1; ++h) { const float hx = std::round(xs + (h - h0) * per); f.Rect({hx, first, hx + 1, end}, line); }
        bars_.clear(); int id = BarBase; const auto here = AddressBar::Key(hooks_.current ? hooks_.current() : L""); const auto peach = Design::Accent::Get(); auto* t = f.c.RenderTarget();
        if (f.paint) t->PushAxisAlignedClip({0, first, f.right + 20, laneFoot}, D2D1_ANTIALIAS_MODE_ALIASED);
        const auto ground = Design::Tone(Design::Surface::panel);
        for (int i = 0; i < n; ++i) {
            float used = xs;   // where the names written so far in this lane end
            auto& l = lanes_[i]; Bars(l, x); const float y = first + i * tall - at, mid = y + tall / 2; const bool out = y + tall <= first || y >= laneFoot; if (i) f.Rect({f.left, y, f.right, y + 1}, line);
            f.Site(Icon(l.site), {f.left, mid - 8, f.left + 16, mid + 8}); f.Text(l.host, {f.left + 26, mid - 10, xs - 12, mid + 10});
            for (size_t k = 0; k < l.bars.size(); ++k, ++id) {
                const auto& bar = l.bars[k]; bars_[id] = &bar; const auto pages = Pages(bar); const bool one = pages.size() == 1, now = one && !day_ && AddressBar::Key(pages[0]) == here; const D2D1_RECT_F box{std::round(bar.left), y + 4, std::min(f.right, std::round(bar.right)), y + tall - 3}; const auto& s0 = spans_[bar.spans.back()];
                const auto title = one ? TitleOf(s0) : TRP(history_pages_count, static_cast<int>(pages.size())), when = When(bar.start, bar.stop);
                if (!out && f.Seen(box)) {
                    const auto s = f.State(id); const float lit = std::max(s.hover, s.press); const bool chosen = chosen_ == id; D2D1_COLOR_F fill = now ? D2D1_COLOR_F(D2D1::ColorF(peach.r, peach.g, peach.b, 1)) : D2D1_COLOR_F(Kit::Between(Design::Surface::selected, Design::Surface::pressed, chosen ? 1 : lit)); const float w = box.right - box.left, r = std::min(Design::Radius::Of(12), w / 2);
                    f.c.SolidBrush()->SetColor(chosen ? D2D1_COLOR_F(Design::Lavender()) : fill); f.c.FillRadii(box, r, r, r, r); f.Ring(id, box, Design::Radius::control);
                    const auto ink = now ? D2D1_COLOR_F(Design::Accent::OnFillA(peach)) : chosen ? D2D1_COLOR_F(Design::HexA(Design::Palette::onLavender)) : D2D1_COLOR_F(Design::Tone(1)); const float needs = f.Measure(title, 14) + 24;
                    // A name is written whole or not at all (its tip has it): in its bar, else after it, else before it. The hours' lines stop behind it.
                    const float next = k + 1 < l.bars.size() ? l.bars[k + 1].left : f.right; float named = -1; if (w >= needs - 4) f.TextInk(title, {box.left + 12, box.top, box.right - 6, box.bottom}, 14, ink); else if (box.right + needs - 8 <= next) named = box.right + 8; else if (box.left - (needs - 8) >= used) named = box.left - (needs - 16);
                    if (named >= 0) { f.Rect({named - 4, mid - 9, named + needs - 20, mid + 9}, ground); f.Text(title, {named, box.top, named + needs - 20, box.bottom}, 14, Design::Text::secondary); used = std::max(box.right, named + needs - 16); } else used = box.right;
                }
                if (out) continue; const D2D1_RECT_F seen{box.left, std::max(box.top, first), box.right, std::min(box.bottom, laneFoot)}; auto& spot = f.Hot(id, seen, TRF(downloads_line, title, when)); spot.tip = title; spot.help = when + (one ? L"\n" + AddressBar::MatchText(pages[0]) : std::wstring()); spot.automation = L"HistoryBar"; spot.cursor = IDC_HAND; spot.selected = chosen_ == id;
            }
        }
        if (f.paint) t->PopAxisAlignedClip(); if (!foot) { f.bottom = f.top + room + more; return; }
        // The foot: the chosen bar's pages, else the day's last ones.
        const float top = laneFoot + 14; Choose(static_cast<int>(footTall / lineTall)); for (int i = 0; i < pictured_; ++i) Card(f, i, {std::round(f.left + i * (cell + 16)), top, std::round(f.left + i * (cell + 16) + cell), top + pics});
        if (static_cast<int>(cards_.size()) > pictured_) Many(f, top, top + footTall, cell);
        f.bottom = f.top + room + more;
    }
    void Link(Sheet::Frame& f, int id, D2D1_RECT_F b, const wchar_t* icon, const std::wstring& t) { const auto s = f.State(id); if (f.Seen(b)) Kit::RowPlate(f.c, b, s); f.Icon(icon, {b.left + 4, b.top, b.left + 18, b.bottom}, 12, Design::Text::secondary); if (!t.empty()) f.Text(t, {b.left + 22, b.top, b.right, b.bottom}, 12, Design::Text::secondary); auto& spot = f.Hot(id, b, id == Before ? TR(history_week_before) : TR(history_week_after)); spot.automation = id == Before ? L"HistoryBefore" : L"HistoryAfter"; if (t.empty()) spot.tip = spot.name; }
    void Card(Sheet::Frame& f, int i, D2D1_RECT_F b) {
        const auto& url = cards_[i]; const auto* s = Last(url); const auto title = s ? TitleOf(*s) : url; Picture(f, url, b); const int id = CardBase + i; if (f.Seen(b)) { const auto v = f.State(id); if (v.hover > 0) f.Fill(b, Design::Radius::field, Design::Tone(1, .06f * v.hover)); } f.Ring(id, b, Design::Radius::field);
        f.Text(title, {b.left, b.bottom + 6, b.right, b.bottom + 26}); f.Text(AddressBar::MatchText(url), {b.left, b.bottom + 25, b.right, b.bottom + 41}, 12, Design::Text::label); auto& spot = f.Hot(id, {b.left, b.top, b.right, b.bottom + cardText}, TRF(downloads_line, title, AddressBar::MatchText(url))); spot.automation = L"HistoryCard"; spot.cursor = IDC_HAND;
    }
    void Many(Sheet::Frame& f, float top, float foot, float cell) {   // the pages without a card, by name, in the columns the cards leave
        const int rows = std::max(1, static_cast<int>((foot - top) / lineTall)), fit = rows * (4 - pictured_), all = static_cast<int>(cards_.size()) - pictured_, from = page_ * (fit - 1) < all ? page_ * (fit - 1) : (page_ = 0), shown = all > fit ? std::min(fit - 1, all - from) : all;
        for (int k = 0; k < shown + (all > fit ? 1 : 0); ++k) {
            const float x = std::round(f.left + (pictured_ + k / rows) * (cell + 16)), y = top + (k % rows) * lineTall; const D2D1_RECT_F b{x - 8, y, x + cell + 6, y + 32}; const bool last = k == shown; const int id = last ? More : CardBase + pictured_ + from + k; const auto s = f.State(id); if (f.Seen(b)) Kit::RowPlate(f.c, b, s);
            if (last) { const auto t = TRP(history_more_pages, std::max(0, all - from - shown) ? all - from - shown : all - shown); f.Text(t, {x, b.top, b.right - 8, b.bottom}, 14, Design::Text::secondary); f.Hot(id, b, t).automation = L"HistoryMore"; continue; }
            const auto& url = cards_[pictured_ + from + k]; const auto* sp = Last(url); const auto title = sp ? TitleOf(*sp) : url, when = sp ? HistoryView::ClockText(sp->start, offset_) : std::wstring(); f.Site(Icon(AddressBar::SiteOf(url)), {x, b.top + 8, x + 16, b.top + 24}); f.TextRight(when, {x + cell - 44, b.top, x + cell, b.bottom}, 12, Design::Text::label); f.Text(title, {x + 26, b.top, x + cell - 48, b.bottom});
            auto& spot = f.Hot(id, b, TRF(downloads_line, title, when)); spot.tip = title; spot.help = AddressBar::MatchText(url); spot.automation = L"HistoryCard";
        }
    }
    // One page: its icon, its title, its address, its time, a cross to forget it. Nothing answers above `top`.
    void Row(Sheet::Frame& f, int i, D2D1_RECT_F b, float top) {
        const auto& e = found_[i]; const float titleRight = f.left + f.Width() * .5f; const int id = RowBase + i, drop = RowDrop + i; const auto when = HistoryView::ClockText(e.last, offset_); const auto seen = [top](D2D1_RECT_F r) { r.top = std::max(r.top, top); r.bottom = std::max(r.bottom, r.top); return r; };
        if (f.Seen(b)) { const auto s = f.State(id), x = f.State(drop); Kit::RowPlate(f.c, b, {std::max(s.hover, x.hover), s.press, s.focus, false}); f.Site(Icon(e.site), {f.left, b.top + 9, f.left + 16, b.top + 25}); f.Text(e.title, {f.left + 26, b.top, titleRight, b.bottom}); f.Text(AddressBar::MatchText(e.url), {titleRight + 16, b.top, f.right - 90, b.bottom}, 12, Design::Text::label); f.TextRight(when, {f.right - 80, b.top, f.right - 32, b.bottom}, 12, Design::Text::label); if (s.hover + x.hover > 0 || s.focus || x.focus) f.Icon(L"croix", {f.right - 24, b.top + 5, f.right, b.top + 29}, 12, x.hover > 0 ? 1 : Design::Text::label); f.Ring(drop, {f.right - 24, b.top + 5, f.right, b.top + 29}, 6); }
        auto& row = f.Hot(id, seen(b), TRF(downloads_line, e.title, HistoryView::Detail(e, now_, offset_))); row.automation = L"HistoryRow"; auto& x = f.Hot(drop, seen({f.right - 24, b.top + 5, f.right, b.top + 29}), TR(history_announce_delete)); x.automation = L"HistoryRemove"; x.tip = x.name; x.focusable = false;
    }
    void Found(Sheet::Frame& f) {
        if (found_.empty()) { if (known_) f.Text(HistoryView::EmptyText(query), {f.left, f.top, f.right, f.top + 22}, 14, Design::Text::label); f.bottom = f.top + sheet->Room() - (f.top + sheet->Scrolled()) - Sheet::padBottom; return; }
        float y = f.top; std::wstring day;
        for (int i = 0; i < static_cast<int>(found_.size()); ++i) {
            const auto& e = found_[i]; const auto d = DownloadSheet::DayName(e.last, now_, offset_); if (d != day) { if (i) y += 10; f.Text(d, {f.left, y, f.right, y + 16}, 12, Design::Text::label); y += 22; day = d; } const D2D1_RECT_F b{f.left - 8, y, f.right + 6, y + 34}; y += 34;
            Row(f, i, b, f.viewTop);
        }
        f.bottom = std::max(y, f.top + sheet->Room() - (f.top + sheet->Scrolled()) - Sheet::padBottom);
    }
    std::wstring UrlOf(int id) const {
        if (id >= RowDrop && id - RowDrop < static_cast<int>(found_.size())) return found_[id - RowDrop].url; if (id >= RowBase && id < RowDrop && id - RowBase < static_cast<int>(found_.size())) return found_[id - RowBase].url;
        if (id >= CardBase && id < More && id - CardBase < static_cast<int>(cards_.size())) return cards_[id - CardBase]; if (const auto b = bars_.find(id); b != bars_.end()) { const auto p = Pages(*b->second); if (p.size() == 1) return p[0]; } return L"";
    }
public:
    bool immediate = false;   // the smoke run and the tests read on the spot
    explicit Page(FilePreview::Service& pictures) : pictures_(pictures) {}
    ~Page() { ++turn_; std::unique_lock<std::mutex> hold(lock_); idle_.wait_for(hold, std::chrono::seconds(5), [this] { return working_ == 0; }); }
    void Bind(const AddressBar::History* memory, Hooks hooks) { memory_ = memory; hooks_ = std::move(hooks); }
    void Picture(Sheet::Frame& f, const std::wstring& url, D2D1_RECT_F b) {   // one that shows nothing becomes a line
        const auto dir = hooks_.archive ? hooks_.archive() : L""; if (!PagePicture(f, pictures_, dir, url, b, Icon(AddressBar::SiteOf(url)), sheet->Handle()) && kept_.erase(PictureName(dir, url))) { Pictures(); PostMessageW(sheet->Handle(), Sheet::RefreshMessage, 0, 0); }
    }
    std::wstring Title() override { return TR(history_title); }
    const wchar_t* Automation() override { return L"History"; }
    std::wstring Placeholder() override { return TR(history_search); }
    std::vector<Sheet::HeadButton> Buttons() override { return {{ListButton, list_ ? TR(history_view_hours) : TR(history_view_list), list_ ? L"histo" : L"texte"}, {Sheet::HeadBase, TR(history_clear), L"corbeille"}}; }
    bool Whole() const override { return true; }
    void Body(Sheet::Frame& f) override { std::shared_ptr<Answer> a; { std::lock_guard<std::mutex> hold(lock_); a.swap(answer_); } if (a) Take(std::move(*a)); if (!AddressBar::Trim(query).empty()) Found(f); else if (list_) DayList(f); else Timeline(f); }
    void Opening(bool) override { week_ = day_ = 0; limit_ = 200; known_ = jumped_ = false; spans_.clear(); lanes_.clear(); found_.clear(); counts_.clear(); if (hooks_.settle) hooks_.settle(); Load(); }
    void Closed(bool) override { ++turn_; pictures_.Clear(); }
    void Searched() override { limit_ = 200; chosen_ = 0; Load(); }
    void Shown(float at, float most) override { if (!query.empty() && found_.size() < total_ && at > most - 400) { limit_ += 400; const auto was = found_.size(); if (was + 400 >= limit_) Load(); } }
    // A page's picture was just written (its file's name).
    void PictureCame(const std::wstring& name) { if (dir_.empty()) return; kept_.insert(name); pictures_day_ = pictures_day_ || std::any_of(latest_.begin(), latest_.end(), [this](const std::wstring& u) { return HasPicture(u); }); if (sheet && sheet->Shows(*this)) sheet->Refresh(); }
    void Changed() { if (sheet && sheet->Shows(*this)) { Load(); sheet->Refresh(); } }
    int First() override { return DayBase + 6; }
    const std::vector<Entry>& FoundForTest() const { return found_; }
    const std::vector<Span>& SpansForTest() const { return spans_; }
    void Activate(int id, bool keyboard, bool newTab) override {
        if (id == Sheet::HeadBase) { if (hooks_.clear) hooks_.clear(); return; }
        if (id == ListButton) { list_ = !list_; sheet->Reveal(id); if (AddressBar::Trim(query).empty()) { Rows(); sheet->Refresh(); } else { query.clear(); Searched(); sheet->Refresh(); } return; }
        if (id >= DayBase && id < DayBase + 7) { day_ = week_ * 7 + 6 - (id - DayBase); Load(); sheet->Refresh(); return; }
        if (id == Before || id == After) { week_ = std::max(0, week_ + (id == Before ? 1 : -1)); day_ = week_ * 7; jumped_ = true; Load(); sheet->Refresh(); return; }
        if (id == More) { ++page_; sheet->Refresh(); return; } if (id >= RowDrop) { const auto u = UrlOf(id); if (!u.empty() && hooks_.remove) hooks_.remove(u); return; }
        const auto url = UrlOf(id); if (!url.empty()) { if (hooks_.open) hooks_.open(url, newTab); return; } if (bars_.count(id)) { chosen_ = chosen_ == id ? 0 : id; page_ = 0; sheet->Refresh(); (void)keyboard; }
    }
    void Middle(int id) override { const auto u = UrlOf(id); if (!u.empty() && id < RowDrop && hooks_.open) hooks_.open(u, true); }
    void Context(int id, POINT at, bool keyboard) override { const auto u = UrlOf(id); if (u.empty() || !hooks_.menu) return; const RECT r = sheet->ScreenBox(id); sheet->Hold(true); hooks_.menu(u, at, keyboard ? &r : nullptr, keyboard); sheet->Hold(false); }
    bool Key(int id, WPARAM key) override { if (key != VK_DELETE) return false; const auto u = UrlOf(id); if (u.empty()) return false; if (hooks_.remove) hooks_.remove(u); return true; }
};
}}  // namespace NativeChrome::HistorySheet
