#pragma once
// Downloads, two pages of the one sheet: the latest (`Page(false)`), what is running large at the left and
// the last files beside it; everything (`Page(true)`), a section per day. One tile for every file: its own picture
// (src/file-preview.h) or its type's icon, its name, then its size and when. A running file is lit up to where it stands,
// a peach line at the edge; a cut one offers its retry along its foot; one Windows could not confirm asks there.
#include "download-panel.h"
#include "file-preview.h"
#include "history.h"
#include "sheet.h"

namespace NativeChrome { namespace DownloadSheet {
using namespace Downloads;
struct Hooks {
    std::function<void(int id, Action)> action;
    std::function<void()> all, folder, clear;                                              // « Tout voir », « Ouvrir le dossier », « Vider la liste »
    std::function<void(int id, POINT at, const RECT* anchor, bool keyboard)> menu;         // the file's own menu
};
// Today, yesterday, a weekday within the week, then the date.
inline std::wstring DayName(std::int64_t t, std::int64_t now, std::int64_t offset) {
    using I = I18n::Id; static const I days[] = {I::weekday_4, I::weekday_5, I::weekday_6, I::weekday_7, I::weekday_1, I::weekday_2, I::weekday_3};   // day 0 was a Thursday
    static const I months[] = {I::month_long_1, I::month_long_2, I::month_long_3, I::month_long_4, I::month_long_5, I::month_long_6, I::month_long_7, I::month_long_8, I::month_long_9, I::month_long_10, I::month_long_11, I::month_long_12};
    if (t <= 0) return TR(period_last_year); const std::int64_t day = 86400000LL, at = FloorDiv(t + offset, day), today = FloorDiv(now + offset, day);
    if (at >= today) return TR(period_today); if (at == today - 1) return TR(period_yesterday); if (today - at < 7) return I18n::T(days[((at % 7) + 7) % 7]);
    const auto c = HistoryView::CivilFromDays(at), n = HistoryView::CivilFromDays(today); const std::wstring month = I18n::T(months[c.month - 1]), d = std::to_wstring(c.day); return c.year == n.year ? TRF(history_date, month, d) : TRF(history_date_year, month, d, std::to_wstring(static_cast<long long>(c.year)));
}
// The same after a comma: « 40 Ko, hier », but a day of the week keeps its capital in English.
inline std::wstring InLine(std::wstring day) { if (!day.empty() && (I18n::Current() == I18n::Locale::Fr || day == TR(period_yesterday))) day[0] = static_cast<wchar_t>(std::towlower(day[0])); return day; }
inline bool Running(const Item& i) { return i.state == State::InProgress || i.state == State::Paused; }
// The line under a name. `whole`: the large one's, sizes included; `day`: the day too, where no section says it.
inline std::wstring Line(const Item& i, bool whole, bool day, std::int64_t now, std::int64_t offset) {
    switch (i.state) {
    case State::InProgress: case State::Paused: {
        if (i.held) return TR(downloads_state_held); if (i.checking) return TR(downloads_state_checking);
        const std::wstring size = whole || i.total <= 0 ? Bytes(i.received, i.total) : I18n::Percent(static_cast<int>(100 * static_cast<double>(std::min(i.received, i.total)) / static_cast<double>(i.total)));
        if (i.state == State::Paused) return TRF(downloads_line, size, TR(downloads_line_paused)); if (i.endTime <= now) return whole ? TRF(downloads_line, size, TR(downloads_line_unknown)) : size;
        return TRF(menu_time_left, size, Remaining((i.endTime - now) / 1000)); }
    case State::Completed: {
        if (i.missing) return TR(downloads_state_file_deleted); const auto size = i.total > 0 || i.received > 0 ? Bytes(i.total > 0 ? i.total : i.received, 0) : std::wstring(); if (i.started <= 0) return size.empty() ? std::wstring(TR(downloads_done)) : size;
        const auto when = !day || FloorDiv(i.started + offset, 86400000LL) == FloorDiv(now + offset, 86400000LL) ? HistoryView::ClockText(i.started, offset) : InLine(DayName(i.started, now, offset)); return size.empty() ? when : TRF(downloads_line, size, when); }
    case State::Failed: { if (i.canResume && i.received > 0 && !KeptAside(i)) return TRF(downloads_cut_at, Bytes(i.received, 0)); return FailureText(i.reason); }
    default: return TR(downloads_state_canceled);
    }
}
class Page final : public Sheet::Page {
    enum Part { Tile, First_, Second, Folder, Parts = 4 };
    static constexpr float gap = 16, text = 44, rowGap = 14, bar = 28; static constexpr int allLimit = 5000;
    const std::vector<Item>* items_ = nullptr; Hooks hooks_; bool all_; FilePreview::Service& previews_; std::int64_t now_ = 0, offset_ = 0; int large_ = 0;
    static int Id(const Item& i, Part p) { return Sheet::FirstId + i.id * Parts + p; }
    const Item* Of(int id) const { if (id < Sheet::FirstId || !items_) return nullptr; const int want = (id - Sheet::FirstId) / Parts; for (auto& i : *items_) if (i.id == want) return &i; return nullptr; }
    std::vector<const Item*> Shown() const {
        std::vector<const Item*> out; if (!items_) return out; std::wstring q = query; for (auto& c : q) c = static_cast<wchar_t>(std::towlower(c));
        for (auto& i : *items_) { if (!q.empty()) { std::wstring in = FileName(i.path) + L" " + HistoryView::HostOf(i.uri); for (auto& c : in) c = static_cast<wchar_t>(std::towlower(c)); if (in.find(q) == std::wstring::npos) continue; } out.push_back(&i); } return out;
    }
    static D2D1_COLOR_F Danger() { return D2D1::ColorF(Design::Danger::r, Design::Danger::g, Design::Danger::b, 1); }
    // The file in its box: a photo or a video fills it, a page or a cover stands whole on the tile, else the type's icon.
    // `foot`: what a choice along the tile's foot takes of it.
    void Look(Sheet::Frame& f, const Item& i, D2D1_RECT_F b, bool dim, float foot) {
        if (!f.Seen(b)) return; const bool finished = i.state == State::Completed && !i.missing; const auto look = previews_.Get(i.path, i.mime, finished, sheet->Handle(), Sheet::RefreshMessage);
        f.Round(b, Design::Radius::field, Design::Surface::raised); if (!look || !look->image) { if (look) f.Icon(L"fichier", {b.left, b.top, b.right, b.bottom - foot}, IconSide(b, foot) * .7f, Design::Text::label); return; }
        const auto& im = *look->image;
        if (!look->picture) {   // its type's icon, large in the tile; a file that is gone is only a shadow of it
            const float side = IconSide(b, foot), cx = std::round((b.left + b.right) / 2), cy = std::round((b.top + b.bottom - foot) / 2); const D2D1_RECT_F at{cx - side / 2, cy - side / 2, cx + side / 2, cy + side / 2}; f.Contained(look->image, at);
            if (i.missing) { auto veil = Design::Tone(Design::Surface::raised); veil.a = .55f; f.Rect(at, veil); } return; }
        const bool page = FilePreview::WayOf(i.path, i.mime, finished) == FilePreview::Way::Pdf || (im.width < 96 && im.height < 96) || static_cast<float>(im.height) / im.width > 1.9f;
        if (page) f.Contained(look->image, b, .8f, 4); else f.Picture(look->image, b, Design::Radius::field, false);
        if (look->seconds >= 1 && !dim) { const auto t = Clock(look->seconds); const float tw = f.Measure(t, 12) + 12; const D2D1_RECT_F at{b.right - 8 - tw, b.bottom - 28, b.right - 8, b.bottom - 8}; f.Fill(at, Design::Radius::Of(5), Design::Tone(Design::Surface::veil, .82f)); f.Text(t, {at.left + 6, at.top, at.right, at.bottom}, 12); }
    }
    static float IconSide(D2D1_RECT_F b, float foot) { return std::round(std::min({96.f, (b.bottom - b.top - foot) * .68f, (b.right - b.left) * .6f})); }
    static std::wstring Clock(double s) { const int n = static_cast<int>(s + .5); wchar_t t[24]; if (n >= 3600) swprintf(t, 24, L"%d:%02d:%02d", n / 3600, n / 60 % 60, n % 60); else swprintf(t, 24, L"%d:%02d", n / 60, n % 60); return t; }
    // Lit up to where it stands: what is still to come is under a veil, a peach line at the edge.
    void Progress(Sheet::Frame& f, const Item& i, D2D1_RECT_F b) {
        const float p = LineProgress(i); if (p < 0 || !f.Seen(b)) return; const float x = std::round(b.left + (b.right - b.left) * p); auto* c = f.c.SolidBrush(); c->SetColor(Design::Tone(Design::Surface::veil, .62f)); const float r = p < .02f ? Design::Radius::field : 0;
        if (x < b.right) f.c.FillRadii({x, b.top, b.right, b.bottom}, r, Design::Radius::field, Design::Radius::field, r);
        const auto a = Design::Accent::Get(); if (p > 0 && p < 1) f.Rect({x - 1, b.top, x + 1, b.bottom}, D2D1::ColorF(a.r, a.g, a.b, 1));
    }
    // A choice along the tile's foot: one, or two side by side.
    void Foot(Sheet::Frame& f, int id, const std::wstring& t, D2D1_RECT_F b, float leftRadius, float rightRadius, const std::wstring& name) {
        if (f.Seen(b)) { const auto s = f.State(id); f.c.SolidBrush()->SetColor(Kit::Between(Design::Surface::pressed, Design::Surface::selected, std::max(s.hover, s.press))); f.c.FillRadii(b, 0, 0, rightRadius, leftRadius); Kit::Centred(f.c, t, b, Design::Tone(1), true); if (s.focus) f.c.FocusRing(b, Design::Radius::Of(4)); }
        auto& s = f.Hot(id, b, name); s.automation = L"Download.Foot";
    }
    void Mark(Sheet::Frame& f, const Item& i, Part p, Action a, D2D1_RECT_F b) {
        const wchar_t* icon = a == Action::Pause ? L"pause" : a == Action::Resume ? L"lire" : a == Action::ShowInFolder ? L"dossier" : L"croix"; const std::wstring name = p == Folder && a == Action::Remove ? std::wstring(TR(downloads_action_remove)) : std::wstring(TipFor(a));
        auto& s = f.IconButton(Id(i, p), b, icon, name + L", " + FileName(i.path), a == Action::ShowInFolder ? 16.f : Design::Size::glyphSmall); s.tip = name; s.automation = p == Folder ? L"Download.Folder" : p == First_ ? L"Download.First" : L"Download.Second";
    }
    void File(Sheet::Frame& f, const Item& i, D2D1_RECT_F b, bool whole) {
        const auto name = FileName(i.path); const auto acts = ActionsFor(i); const bool failed = i.state == State::Failed, over = failed || i.state == State::Cancelled, gone = i.state == State::Completed && i.missing; const auto line = Line(i, whole, !all_, now_, offset_); const auto help = FailureTip(i);
        if (whole && i.held) f.Round(b, Design::Radius::field, Design::Surface::raised); else Look(f, i, b, Running(i), i.held || (over && (KeptAside(i) ? acts.second : acts.first) != Action::None) ? bar : 0); Progress(f, i, b);
        auto& t = f.Hot(Id(i, Tile), b, TRF(downloads_line, name, line)); t.automation = L"Download.Tile"; t.focusable = true; t.help = help.sentence; if (!help.sentence.empty()) { t.tip = help.sentence; t.help = help.code; } else if (i.held) t.help = HeldBody(i); if (DownloadsUI::Openable(i)) t.cursor = IDC_HAND;
        if (f.Seen(b)) { const auto s = f.State(t.id); if (DownloadsUI::Openable(i) && s.hover > 0) f.Fill(b, Design::Radius::field, Design::Tone(1, .07f * s.hover)); f.Ring(t.id, b, Design::Radius::field); }
        const D2D1_RECT_F foot{b.left, b.bottom - bar, b.right, b.bottom};
        if (i.held) {
            if (whole) { f.Tinted(L"alerte", {b.left, b.top + (b.bottom - b.top) * .5f - 74, b.right, b.top + (b.bottom - b.top) * .5f - 42}, 28, Danger()); }
            const float mid = std::round((b.left + b.right) / 2); Foot(f, Id(i, First_), TR(downloads_action_discard), {foot.left, foot.top, mid - .5f, foot.bottom}, Design::Radius::field, 0, std::wstring(TR(downloads_action_discard)) + L", " + name); Foot(f, Id(i, Second), TR(downloads_action_keep), {mid + .5f, foot.top, foot.right, foot.bottom}, 0, Design::Radius::field, std::wstring(TR(downloads_action_keep)) + L", " + name);
        } else if (over) {
            const Action a = KeptAside(i) ? acts.second : acts.first; if (a != Action::None) { const std::wstring label = a == Action::Retry && i.canResume ? TR(downloads_action_resume) : TipFor(a); Foot(f, Id(i, First_), label, foot, Design::Radius::field, Design::Radius::field, label + L", " + name); }
        }
        // Under it: the name and its line, what can be done at the right.
        float right = b.right; const float y = b.bottom + 6; auto mark = [&](Part p, Action a) { const D2D1_RECT_F at{right - 28, y + 5, right, y + 33}; right = at.left - 2; Mark(f, i, p, a, {at.left + 6, at.top, at.right + 6, at.bottom}); };
        if (Running(i) && !i.held) { if (acts.second != Action::None) mark(Second, acts.second); if (acts.first != Action::None) mark(First_, acts.first); }
        else if (gone || (over && !KeptAside(i))) mark(Folder, Action::Remove); else if (i.state == State::Completed) mark(Folder, Action::ShowInFolder);
        right -= right < b.right ? 2 : 0; if (!f.Seen({b.left, y, b.right, y + 40})) return;
        const auto cut = MiddleCut(name, [&](const std::wstring& s) { return f.Measure(s) <= right - b.left; }); f.Text(cut, {b.left, y, right, y + 20}, 14, gone || i.state == State::Cancelled ? Design::Text::label : 1);
        if (failed) f.TextInk(line, {b.left, y + 20, right, y + 36}, 12, Danger()); else f.Text(line, {b.left, y + 20, right, y + 36}, 12, Design::Text::label);
    }
    void Large(Sheet::Frame& f, const Item& i, D2D1_RECT_F b) {
        File(f, i, b, true); if (!i.held || !f.Seen(b)) return; const float w = std::min(360.f, b.right - b.left - 48), x = std::round((b.left + b.right - w) / 2); f.Lines(HeldBody(i), {x, b.top + (b.bottom - b.top) * .5f - 30, x + w, b.bottom - bar}, 14, 20, 1, 5, true);
    }
    void Nothing(Sheet::Frame& f) { const auto t = query.empty() ? std::wstring(TR(downloads_empty)) : TRF(downloads_no_match, query); f.Text(t, {f.left, f.top, f.right, f.top + 22}); if (query.empty()) f.Text(TR(downloads_empty_hint), {f.left, f.top + 22, f.right, f.top + 40}, 12, Design::Text::label); f.bottom = f.top + (query.empty() ? 42.f : 24.f); }
    float Free(const Sheet::Frame& f) const { return sheet->Room() - (f.top + sheet->Scrolled()) - Sheet::padBottom; }
    void Latest(Sheet::Frame& f) {
        auto rows = Shown(); if (rows.empty()) { Nothing(f); return; } const bool wide = f.Width() >= 1480;
        // The one at the left: what waits for a decision, else what runs; kept while it lives.
        const Item* lead = nullptr; for (auto* i : rows) if (Running(*i) && i->held) { lead = i; break; } if (!lead) for (auto* i : rows) if (i->id == large_ && Running(*i)) lead = i; if (!lead) for (auto* i : rows) if (Running(*i)) { lead = i; break; }
        large_ = lead ? lead->id : 0; if (lead) rows.erase(std::find(rows.begin(), rows.end(), lead)); const float big = lead ? std::min(wide ? 620.f : 440.f, f.Width() * .46f) : 0, left = lead ? f.left + big + 20 : f.left, w = f.right - left;
        const int columns = std::max(1, static_cast<int>((w + gap) / (wide ? 250.f : 230.f))), lines = std::clamp((static_cast<int>(rows.size()) + columns - 1) / columns, 1, 2); const float cell = (w - (columns - 1) * gap) / columns;
        const float tall = std::floor(std::clamp((Free(f) - lines * text - (lines - 1) * rowGap) / lines, 100.f, lines == 1 && lead ? 260.f : wide ? 167.f : 200.f)), foot = f.top + lines * (tall + text) + (lines - 1) * rowGap;
        for (int n = 0; n < static_cast<int>(rows.size()) && n < columns * lines; ++n) { const float x = left + (n % columns) * (cell + gap), y = f.top + (n / columns) * (tall + text + rowGap); File(f, *rows[n], {std::round(x), y, std::round(x + cell), y + tall}, false); }
        if (lead) Large(f, *lead, {f.left, f.top, f.left + big, foot - text}); f.bottom = foot - 2;
    }
    void Everything(Sheet::Frame& f) {
        const auto rows = Shown(); if (rows.empty()) { Nothing(f); return; } const int columns = std::clamp(static_cast<int>((f.Width() + gap) / 190), 2, 6); const float cell = (f.Width() - (columns - 1) * gap) / columns, tall = std::floor(std::clamp(Free(f) / 3 - 24 - text - 12, 88.f, std::max(88.f, cell * .72f)));
        float y = f.top; int n = 0; std::wstring day; std::vector<const Item*> sorted(rows); std::stable_partition(sorted.begin(), sorted.end(), [](const Item* i) { return Running(*i); });
        for (auto* i : sorted) {
            const auto d = Running(*i) ? std::wstring(TR(period_today)) : DayName(i->started, now_, offset_); if (d != day) { if (n) y += tall + text + 12; day = d; n = 0; Section(f, d, y); y += 24; } else if (n == columns) { y += tall + text + 10; n = 0; }
            const float x = f.left + n++ * (cell + gap); File(f, *i, {std::round(x), y, std::round(x + cell), y + tall}, false);
        }
        f.bottom = y + tall + text - 2;
    }
    static void Section(Sheet::Frame& f, const std::wstring& t, float y) { f.Text(t, {f.left, y, f.right, y + 16}, 12, Design::Text::label); }
public:
    Page(bool all, FilePreview::Service& previews) : all_(all), previews_(previews) {}
    void Bind(const std::vector<Item>* items, Hooks hooks) { items_ = items; hooks_ = std::move(hooks); }
    enum { All = Sheet::HeadBase, OpenFolder, Clear };
    std::wstring Title() override { return TR(downloads_title); }
    const wchar_t* Automation() override { return all_ ? L"DownloadsAll" : L"Downloads"; }
    std::wstring Placeholder() override { return TR(downloads_search); }
    std::vector<Sheet::HeadButton> Buttons() override {
        const bool any = items_ && !items_->empty(), done = any && std::any_of(items_->begin(), items_->end(), [](const Item& i) { return !Running(i) && !KeptAside(i); });
        if (all_) return {{Clear, TR(downloads_clear), L"corbeille", done}, {OpenFolder, TR(downloads_open_folder), L"dossier"}}; return {{All, TR(downloads_see_all), L"suite", any}, {OpenFolder, TR(downloads_open_folder), L"dossier"}};
    }
    void Body(Sheet::Frame& f) override { now_ = DownloadsUI::UnixNowMs(); offset_ = DownloadsUI::LocalOffsetMs(); if (all_) Everything(f); else Latest(f); }
    void Closed(bool) override { previews_.Clear(); }
    int First() override { return items_ && !items_->empty() ? Id(items_->front(), Tile) : Sheet::CloseId; }
    void Activate(int id, bool, bool) override {
        if (id == All) { if (hooks_.all) hooks_.all(); return; } if (id == OpenFolder) { if (hooks_.folder) hooks_.folder(); return; } if (id == Clear) { if (hooks_.clear) hooks_.clear(); return; }
        const auto* i = Of(id); if (!i || !hooks_.action) return; const auto acts = ActionsFor(*i); Action a = Action::None; const bool over = i->state == State::Failed || i->state == State::Cancelled;
        switch ((id - Sheet::FirstId) % Parts) {
        case Tile: a = DownloadsUI::Openable(*i) ? Action::Open : Action::None; break;
        case First_: a = over && KeptAside(*i) ? acts.second : acts.first; break;
        case Second: a = acts.second; break;
        default: a = i->state == State::Completed && !i->missing ? Action::ShowInFolder : Action::Remove; break;
        }
        if (a != Action::None) hooks_.action(i->id, a);
    }
    void Context(int id, POINT at, bool keyboard) override { const auto* i = Of(id); if (!i || !hooks_.menu) return; const RECT r = sheet->ScreenBox(id); sheet->Hold(true); hooks_.menu(i->id, at, keyboard ? &r : nullptr, keyboard); sheet->Hold(false); }
    bool Key(int id, WPARAM key) override {   // Delete takes the row away
        const auto* i = Of(id); if (!i || key != VK_DELETE || Running(*i) || KeptAside(*i)) return false; if (hooks_.action) hooks_.action(i->id, Action::Remove); return true;
    }
};
}}  // namespace NativeChrome::DownloadSheet
