#pragma once
// Sounds (sizes): the toolbar's speaker opens one block per site that made sound. Every block is
// the same: its picture WHOLE and never larger than it is, its title, its site and where it stands, pause, then the
// speaker, the slider and ONE value. 0..100 % takes the thick lane; past the notch, always drawn and named « 100 % »,
// a thin line says the sound is made louder than its own (300 % at most).
// One source (or none): a small panel attached at the right, like the extensions. Several: equal rows in columns, their
// pictures in one tile, so that every slider of a column starts and ends at the same place.
// « Tout »: a master volume over every site (Audio::Volumes::Master). Positions come only while the sheet is open.
#include "audio-mixer.h"
#include "sheet.h"

namespace NativeChrome { namespace SoundsUI {
struct Item { Audio::Row row; Sheet::Image favicon, picture; };   // picture: the media's artwork, else the page's own picture
struct Hooks {
    std::function<void(const std::wstring& site, int percent, bool commit)> volume;
    std::function<void(int percent, bool commit)> master;
    std::function<void(int tab)> show;
    std::function<void(int tab, bool play)> play;
    std::function<void(bool open)> watch;             // positions wanted, pictures may go
    std::function<std::vector<Item>()> items;
    std::function<int()> masterNow;
};
// 4:01, 1:02:33
inline std::wstring TimeText(double seconds) {
    const long long s = static_cast<long long>(std::max(0., seconds)); wchar_t t[32]; if (s >= 3600) swprintf(t, 32, L"%lld:%02lld:%02lld", s / 3600, s / 60 % 60, s % 60); else swprintf(t, 32, L"%lld:%02lld", s / 60, s % 60); return t;
}
class Page final : public Sheet::Page {
    static constexpr int All = Sheet::HeadBase, Mute = Sheet::HeadBase + 1; static constexpr float gap = 28, rowGap = 20, controls = 88, valueWidth = 48, icon = 28, full = .72f;   // full: where 100 % stands on a site's lane
    static constexpr float small = 400, tileWide = 192, tileTall = 108, column = 520;   // the panel of one source; the rows' picture tile; the narrowest row
    enum Part { Show, Speaker, Lane, Play };
    std::vector<Item> items_; Hooks hooks_; int master_ = 100, unmuted_ = 100; std::map<std::wstring, int> remembered_; bool small_ = false, masterRow_ = false;   // both settled when it opens: a source that comes or goes moves nothing else
    static int Id(int i, Part p) { return Sheet::FirstId + i * 4 + p; }
    Item* Of(int id) { const int i = (id - Sheet::FirstId) / 4; return id >= Sheet::FirstId && i < static_cast<int>(items_.size()) ? &items_[i] : nullptr; }
    static float KnobOf(int percent, int most) { return most <= 100 ? percent / 100.f : percent <= 100 ? percent / 100.f * full : full + (percent - 100.f) / (most - 100) * (1 - full); }
    static int PercentAt(float knob, int most) {   // 100 % holds the knob a little: it is the usual place
        if (most <= 100) return static_cast<int>(std::lround(knob * 100)); if (std::abs(knob - full) < .025f) return 100;
        return static_cast<int>(std::lround(knob < full ? knob / full * 100 : 100 + (knob - full) / (1 - full) * (most - 100)));
    }
    static std::wstring Line(const Audio::Row& r) {
        std::wstring who = r.artist.empty() ? r.site : TRF(sounds_artist_site, r.artist, r.site);
        if (r.duration > 0 && r.position >= 0) return TRF(sounds_position, who, TimeText(r.position), TimeText(r.duration));
        if (r.mutedTab) return who + L", " + TR(sounds_tab_muted);
        if (r.muted) return who + L", " + TR(sounds_muted_tab);
        return r.kind == Audio::Kind::Media ? who : who + L", " + (r.held ? TR(sounds_paused) : r.kind == Audio::Kind::Effect ? TR(sounds_short) : TR(sounds_silent));
    }
    void Picture(Sheet::Frame& f, int i, D2D1_RECT_F b) {
        const auto& it = items_[i]; const auto& r = it.row;
        // Whole, at its own size at most: what is smaller than the tile, or of another shape, stands in the middle of it.
        bool fits = false; float iw = 0, ih = 0; if (it.picture && it.picture->width && it.picture->height) {
            float dx = 96, dy = 96; if (f.c.RenderTarget()) f.c.RenderTarget()->GetDpi(&dx, &dy); const float w = b.right - b.left, h = b.bottom - b.top, k = std::min({w / it.picture->width, h / it.picture->height, 96 / dx});
            iw = std::round(it.picture->width * k); ih = std::round(it.picture->height * k); fits = iw >= w - 2 && ih >= h - 4; }
        if (!fits || !f.Picture(it.picture, b, Design::Radius::field)) {
            f.Round(b, Design::Radius::field, Design::Surface::raised); const float x = std::round((b.left + b.right - iw) / 2), y = std::round((b.top + b.bottom - ih) / 2);
            if (iw <= 0 || !f.Picture(it.picture, {x, y, x + iw, y + ih}, 0)) f.Site(it.favicon, b, 40); }
        if (r.duration > 0 && r.position >= 0 && it.picture) {   // where it stands, along the picture's foot
            const D2D1_RECT_F bar{b.left + 3, b.bottom - 4, b.right - 9, b.bottom}; f.Rect(bar, Design::Tone(1, .45f));
            const auto p = Design::Accent::Get(); f.Rect({bar.left, bar.top, bar.left + (bar.right - bar.left) * static_cast<float>(std::clamp(r.position / r.duration, 0., 1.)), bar.bottom}, D2D1::ColorF(p.r, p.g, p.b, 1));
        }
        if (r.tab < 0) return;   // a muted site without a tab: nothing to show
        auto& s = f.Hot(Id(i, Show), b, TRF(audio_row_show_tab, r.title)); s.automation = L"Sound.Show." + r.site; s.cursor = IDC_HAND; f.Ring(s.id, b, Design::Radius::field);
    }
    // Title, second line and pause; under them speaker, slider, value, and the notch's name. 88 high, whatever the block.
    void Controls(Sheet::Frame& f, int i, D2D1_RECT_F b) {
        const auto& r = items_[i].row; const bool play = r.playingMedia || r.held; const float right = play ? b.right - 40 : b.right;
        f.Text(r.title, {b.left, b.top, right, b.top + 20}); f.Text(Line(r), {b.left, b.top + 20, right, b.top + 38}, 12, Design::Text::label);
        if (play) f.IconButton(Id(i, Play), {b.right - 32, b.top + 3, b.right, b.top + 35}, r.playingMedia ? L"pause" : L"lire", r.playingMedia ? TR(sounds_pause) : TR(sounds_play)).automation = L"Sound.Play." + r.site;
        const float y = b.top + 46; const bool off = r.percent <= 0;
        auto& m = f.IconButton(Id(i, Speaker), {b.left - 5, y, b.left - 5 + icon, y + icon}, off ? L"muet" : L"son", TRF(audio_mute_site, r.site)); m.tip = off ? TR(sounds_unmute) : TR(sounds_mute); m.toggle = off ? 2 : 1; m.automation = L"Sound.Mute." + r.site;
        const D2D1_RECT_F lane{b.left + 30, y, b.right - valueWidth - 8, y + icon}; Level(f, Id(i, Lane), lane, r.percent, Audio::MaxPercent, TRF(audio_volume_site, r.site), L"Sound.Volume." + r.site);
        const auto mark = Audio::PercentText(100); const float at = Kit::SliderX(lane, full), half = f.Measure(mark, 12) / 2; f.Text(mark, {std::round(at - half), y + icon - 2, at + half + 2, y + icon + 14}, 12, Design::Text::label);
        f.TextRight(Audio::PercentText(r.percent), {b.right - valueWidth, y, b.right, y + icon});
    }
    void Level(Sheet::Frame& f, int id, D2D1_RECT_F lane, int percent, int most, const std::wstring& name, const std::wstring& automation) {
        if (f.Seen(lane)) Kit::Slider(f.c, lane, KnobOf(percent, most), f.State(id), most > 100 ? full : 1);
        auto& s = f.Hot(id, lane, name, Accessibility::Role::Slider); s.slider = true; s.at = percent; s.most = most; s.knob = KnobOf(percent, most); s.help = TR(audio_volume_help); s.value = Audio::PercentText(percent); if (most > 100) s.tip = TR(sounds_louder); s.automation = automation;
    }
    // What is being listened to: it takes the focus of a keyboard opening.
    int Lead() const {
        int best = 0, score = -1; for (size_t i = 0; i < items_.size(); ++i) { const auto& r = items_[i].row; const int s = (r.kind == Audio::Kind::Media ? 4 : 0) + (r.playingMedia ? 2 : 0) + (r.video ? 1 : 0); if (s > score) { score = s; best = static_cast<int>(i); } }
        return best;
    }
    void Set(Item& it, int percent, bool commit) {
        auto& r = it.row; const int before = r.percent; percent = Audio::ClampPercent(percent); if (percent > 0) remembered_[r.site] = percent; else if (before > 0) remembered_[r.site] = before;
        r.percent = percent; if (hooks_.volume && (before != percent || commit)) hooks_.volume(r.site, percent, commit); sheet->Invalidate();
    }
    void SetMaster(int percent, bool commit) { percent = std::clamp(percent, 0, 100); if (percent > 0) unmuted_ = percent; else if (master_ > 0) unmuted_ = master_; const bool changed = percent != master_; master_ = percent; if (hooks_.master && (changed || commit)) hooks_.master(percent, commit); sheet->Refresh(); }
public:
    void Bind(Hooks hooks) { hooks_ = std::move(hooks); }
    const std::vector<Item>& Items() const { return items_; }
    void SetItems(std::vector<Item> items) {   // a level being moved is the sheet's, not the last report's
        items_ = std::move(items); if (sheet && sheet->Shows(*this)) sheet->Refresh();
    }
    std::wstring Title() override { return TR(sounds_title); }
    const wchar_t* Automation() override { return L"Sounds"; }
    std::vector<Sheet::HeadButton> Buttons() override { if (items_.empty()) return {}; return {{Mute, master_ > 0 ? TR(sounds_mute_all) : TR(sounds_restore_all), master_ > 0 ? L"muet" : L"son"}}; }
    float HeadExtra(Sheet::Frame& f, float right) override {
        if (items_.empty()) return right; const float lane = std::clamp(right - 260 - 100, 90.f, 172.f), y = Sheet::padTop + (f.right > Design::Size::large - 20 ? 6.f : 0.f), h = Sheet::headHeight;
        f.TextRight(Audio::PercentText(master_), {right - valueWidth, y, right - 4, y + h}); const float end = right - valueWidth - 8;
        Level(f, All, {end - lane, y, end, y + h}, master_, 100, TR(sounds_all_volume), L"SoundsAll"); const float w = f.Measure(TR(sounds_all), 12); f.Text(TR(sounds_all), {end - lane - 10 - w, y, end - lane - 9, y + h}, 12, Design::Text::label);
        return end - lane - 20 - w;
    }
    float Width() const override { return small_ ? small : 0; }
    void Body(Sheet::Frame& f) override {
        const int n = static_cast<int>(items_.size()); if (!n) { f.bottom = f.Lines(TR(audio_empty), {f.left, f.top, f.right, f.top + 20}, 14, 20, Design::Text::label) + 4; return; }
        float y = f.top;
        if (small_) {   // the picture over its controls; several (they came after it opened) one under the other
            const float w = f.Width();
            for (int i = 0; i < n; ++i) {
                const auto& p = items_[i].picture; const float shape = p && p->height ? std::clamp(static_cast<float>(p->width) / p->height, 1.f, 2.f) : 16 / 9.f, tall = n > 1 ? tileTall : std::round(std::min(w / shape, 212.f));
                Picture(f, i, {f.left, y, f.right, y + tall}); y += tall + 10; Controls(f, i, {f.left, y, f.right, y + controls}); y += controls + 14;
            }
            if (masterRow_) {   // « Tout » is not at 100 %, or was not when this opened: it can be put back from here
                f.Rect({f.left, y - 6, f.right, y - 5}, Design::Tone(Design::Surface::line)); y += 4; const bool off = master_ <= 0;
                f.IconButton(Mute, {f.left - 5, y, f.left - 5 + icon, y + icon}, off ? L"muet" : L"son", off ? TR(sounds_restore_all) : TR(sounds_mute_all)).automation = L"SoundsAction11"; const float t = f.Measure(TR(sounds_all)); f.Text(TR(sounds_all), {f.left + 30, y, f.left + 31 + t, y + icon});
                Level(f, All, {f.left + 44 + t, y, f.right - valueWidth - 8, y + icon}, master_, 100, TR(sounds_all_volume), L"SoundsAll"); f.TextRight(Audio::PercentText(master_), {f.right - valueWidth, y, f.right, y + icon}); y += icon + 14;
            }
            f.bottom = y - 14; return;
        }
        const int columns = std::clamp(static_cast<int>((f.Width() + gap) / (column + gap)), 1, 3); const float w = std::floor((f.Width() - (columns - 1) * gap) / columns);
        for (int i = 0; i < n; ++i) {
            const float x = f.left + i % columns * (w + gap); y = f.top + i / columns * (tileTall + rowGap); Picture(f, i, {x, y, x + tileWide, y + tileTall});
            Controls(f, i, {x + tileWide + 16, y + (tileTall - controls) / 2, x + w, y + (tileTall + controls) / 2});
        }
        f.bottom = y + tileTall;
    }
    void Opening(bool) override { master_ = hooks_.masterNow ? hooks_.masterNow() : 100; if (hooks_.watch) hooks_.watch(true); if (hooks_.items) items_ = hooks_.items(); small_ = items_.size() <= 1; masterRow_ = master_ != 100; }
    void Closed(bool) override { if (hooks_.watch) hooks_.watch(false); for (auto& i : items_) i.picture.reset(); }
    int First() override { return items_.empty() ? Sheet::CloseId : Id(Lead(), Lane); }
    std::wstring Said() override { return items_.empty() ? std::wstring(TR(audio_empty)) : TR(sounds_title); }
    void Activate(int id, bool, bool) override {
        if (id == Mute) { SetMaster(master_ > 0 ? 0 : unmuted_, true); return; }
        auto* it = Of(id); if (!it) return; auto& r = it->row;
        switch ((id - Sheet::FirstId) % 4) {
        case Show: if (hooks_.show && r.tab >= 0) { const int tab = r.tab; sheet->Hide(false, true); hooks_.show(tab); } break;
        case Speaker: { const auto known = remembered_.find(r.site); const int next = Audio::ToggleMute(r.percent, known == remembered_.end() ? r.unmuted : known->second); Set(*it, next, true); sheet->Say(next ? TRF(audio_announce_unmuted, r.site, Audio::PercentText(next)) : TRF(audio_announce_muted, r.site)); sheet->Refresh(); break; }
        case Play: if (hooks_.play && r.tab >= 0) hooks_.play(r.tab, !r.playingMedia); break;
        default: break;
        }
    }
    void Slide(int id, float value, bool done) override { if (id == All) SetMaster(PercentAt(value, 100), done); else if (auto* it = Of(id)) Set(*it, PercentAt(value, Audio::MaxPercent), done); }
    void SetValue(int id, int value) override { if (id == All) SetMaster(value, true); else if (auto* it = Of(id)) Set(*it, value, true); }
    bool Wheel(int id, float notches) override { const int by = static_cast<int>(std::lround(notches * Audio::WheelStep)); if (id == All) { SetMaster(master_ + by, true); return true; } auto* it = Of(id); if (!it || (id - Sheet::FirstId) % 4 != Lane) return false; Set(*it, it->row.percent + by, true); return true; }
    bool Key(int id, WPARAM key) override {
        const bool lane = id == All || (Of(id) && (id - Sheet::FirstId) % 4 == Lane); if (!lane || key < VK_PRIOR || key > VK_DOWN) return false;
        const int before = id == All ? master_ : Of(id)->row.percent, next = Audio::KeyStep(before, static_cast<int>(key)); if (id == All) SetMaster(next, true); else Set(*Of(id), next, true);
        sheet->RangeSaid(id, before, id == All ? master_ : Of(id)->row.percent); return true;
    }
};
}}  // namespace NativeChrome::SoundsUI
