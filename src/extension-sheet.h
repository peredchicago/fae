#pragma once
// Extensions, a page of the sheet in its small width: attached under the toolbar's right end, one card per
// extension with its icon, its state and its switch; a click opens what the extension shows. Page scripts and what Brave
// still has follow, then « Gérer » and « Ajouter ». The list and every action stay the host's (src/extensions.h).
#include "file-preview.h"
#include "sheet.h"

namespace NativeChrome { namespace ExtensionSheet {
struct Item { std::wstring name, detail, icon; bool on = false, card = false, opens = false, more = false; };   // card: Fae's own blocker, set apart
struct Hooks {
    std::function<std::vector<Item>()> list; std::function<void(int, bool on)> turn; std::function<void(int)> open; std::function<void(int, POINT, const RECT*, bool keyboard)> menu;
    std::function<void()> manage, add; std::function<int()> brave; std::function<void(const RECT&, bool keyboard)> fromBrave;   // brave: how many extensions Brave has that Fae has not
};
class Page final : public Sheet::Page {
    static constexpr int RowBase = 1000, Parts = 4, Manage = Sheet::FirstId, Add = Manage + 1, Brave = Manage + 2; static constexpr float row = 60, side = 16;
    Hooks hooks_; FilePreview::Service& pictures_; std::vector<Item> items_; int brave_ = 0;
    static int Index(int id) { return id >= RowBase ? (id - RowBase) / Parts : -1; }
    void Row(Sheet::Frame& f, int i, D2D1_RECT_F b) {
        const auto& e = items_[i]; const int id = RowBase + i * Parts; const auto s = f.State(id), t = f.State(id + 1), m = f.State(id + 2); const float mid = (b.top + b.bottom) / 2, lit = std::max({s.hover, t.hover, m.hover});
        const D2D1_RECT_F toggle{b.right - side - Kit::switchWidth, mid - 10, b.right - side, mid + 10}, dots{toggle.left - 36, mid - 14, toggle.left - 8, mid + 14}, icon{b.left + side, mid - 16, b.left + side + 32, mid + 16};
        if (e.card) f.Round(b, Design::Radius::field, Design::Surface::raised); if (e.opens && f.Seen(b)) { if (e.card) f.Fill(b, Design::Radius::field, Design::Tone(Design::Surface::hover, std::max(lit, s.press))); else Kit::RowPlate(f.c, b, {lit, s.press, false, false}); } f.Ring(id, b, Design::Radius::field);
        const auto look = e.icon.empty() ? nullptr : pictures_.Get(e.icon, L"image/png", true, sheet->Handle(), Sheet::RefreshMessage); if (!look || !f.Contained(look->image, icon)) if (e.icon.empty() || (look && !look->image)) f.Icon(L"ext", icon, 24, Design::Text::label);
        const float left = icon.right + 12, right = (e.more && (lit > 0 || s.focus || m.focus) ? dots.left : toggle.left) - 10; if (e.detail.empty()) f.Text(e.name, {left, mid - 10, right, mid + 10}, 14, e.on ? 1 : Design::Text::label); else { f.Text(e.name, {left, mid - 19, right, mid + 1}, 14, e.on ? 1 : Design::Text::label); f.Text(e.detail, {left, mid + 2, right, mid + 18}, 12, Design::Text::label); }
        if (e.more) { if (lit > 0 || s.focus || m.focus) f.Icon(L"trois", dots, 18, m.hover > 0 || m.focus ? 1 : Design::Text::label); f.Ring(id + 2, dots, Design::Radius::control); }
        if (f.Seen(toggle)) Kit::Switch(f.c, toggle, e.on ? 1.f : 0.f, t);
        auto& r = f.Hot(id, b, e.name, Accessibility::Role::ListItem); r.help = e.detail; r.automation = L"ExtensionRow"; r.focusable = e.opens; if (e.opens) r.cursor = IDC_HAND;
        if (e.more) { auto& d = f.Hot(id + 2, dots, TRF(extension_options_of, e.name)); d.automation = L"ExtensionMore"; d.tip = TR(extension_options); }
        auto& w = f.Hot(id + 1, {toggle.left - 6, toggle.top - 8, toggle.right + 6, toggle.bottom + 8}, TRF(downloads_line, e.name, e.on ? TR(extension_on) : TR(extension_off))); w.automation = L"ExtensionSwitch"; w.toggle = e.on ? 2 : 1;
    }
public:
    explicit Page(FilePreview::Service& pictures) : pictures_(pictures) {}
    void Bind(Hooks hooks) { hooks_ = std::move(hooks); }
    float Width() const override { return 392; }
    std::wstring Title() override { return TR(extensions_title); }
    const wchar_t* Automation() override { return L"Extensions"; }
    void Opening(bool) override { Read(); brave_ = hooks_.brave ? hooks_.brave() : 0; }
    void Closed(bool) override { pictures_.Clear(); }
    void Read() { items_ = hooks_.list ? hooks_.list() : std::vector<Item>{}; }
    void Changed() { if (sheet && sheet->Shows(*this)) { Read(); sheet->Refresh(); } }
    void Body(Sheet::Frame& f) override {
        float y = f.top; if (items_.empty()) { f.Text(TR(extensions_menu_empty), {f.left, y, f.right, y + 20}, 14, Design::Text::label); y += 36; }
        for (int i = 0; i < static_cast<int>(items_.size()); ++i) { const float tall = items_[i].card ? row + 8 : row; Row(f, i, {f.left, y, f.right, y + tall}); y += tall + (items_[i].card ? 8 : 0); }
        if (brave_) { const D2D1_RECT_F b{f.left, y, f.right, y + Kit::rowHeight}; const auto s = f.State(Brave); if (f.Seen(b)) Kit::RowPlate(f.c, b, s); f.Icon(L"tele", {b.left + side + 7, b.top, b.left + side + 25, b.bottom}, 18, Design::Text::label); f.Text(TR(extensions_from_brave), {b.left + side + 44, b.top, b.right - 70, b.bottom}); f.TextRight(std::to_wstring(brave_), {b.right - 80, b.top, b.right - 38, b.bottom}, 12, Design::Text::label); f.Icon(L"droite", {b.right - 32, b.top, b.right - 16, b.bottom}, 14, Design::Text::label); f.Hot(Brave, b, TR(extensions_from_brave)).automation = L"ExtensionsBrave"; y = b.bottom; }
        y += 8; const float w = (f.Width() - Sheet::buttonGap) / 2; f.Button(Manage, {f.left, y, std::round(f.left + w), y + Kit::buttonHeight}, TR(extensions_manage_short)).automation = L"ExtensionsManage"; f.Button(Add, {std::round(f.left + w + Sheet::buttonGap), y, f.right, y + Kit::buttonHeight}, TR(extensions_add_short)).automation = L"ExtensionsAdd"; f.bottom = y + Kit::buttonHeight;
    }
    void Activate(int id, bool keyboard, bool) override {
        if (id == Manage) { if (hooks_.manage) hooks_.manage(); return; } if (id == Add) { if (hooks_.add) hooks_.add(); return; } if (id == Brave) { sheet->Hold(true); if (hooks_.fromBrave) hooks_.fromBrave(sheet->ScreenBox(id), keyboard); sheet->Hold(false); return; }
        const int i = Index(id); if (i < 0 || i >= static_cast<int>(items_.size())) return; const int part = (id - RowBase) % Parts;
        if (part == 1) { items_[i].on = !items_[i].on; sheet->Invalidate(); if (hooks_.turn) hooks_.turn(i, items_[i].on); } else if (part == 2) Menu(i, id, keyboard); else if (items_[i].opens && hooks_.open) hooks_.open(i);
    }
    void Menu(int i, int id, bool keyboard) { const RECT r = sheet->ScreenBox(id); sheet->Hold(true); if (hooks_.menu) hooks_.menu(i, {r.left, r.bottom}, &r, keyboard); sheet->Hold(false); }
    void Context(int id, POINT at, bool keyboard) override { const int i = Index(id); if (i < 0 || i >= static_cast<int>(items_.size()) || !items_[i].more || !hooks_.menu) return; if (keyboard) { Menu(i, id, true); return; } sheet->Hold(true); hooks_.menu(i, at, nullptr, false); sheet->Hold(false); }
    int First() override { return items_.empty() ? Manage : items_[0].opens ? RowBase : RowBase + 1; }
};
}}  // namespace NativeChrome::ExtensionSheet
