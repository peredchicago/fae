#pragma once
#include "i18n.h"
// The star's popover (« Favori ajouté » / « Modifier le favori »: the window's accessible name carries it):
// an owned popup under the bar, 12 around, fields 36 high 8 apart, their names spoken and not drawn.
//  - on the left, for the page showing, its picture (src/page-picture.h) until then its site's icon on a plate;
//  - the name: native EDIT, text selected and focused at opening;
//  - the address (a link): native EDIT. Validated at "Terminé"; once an error is shown it is re-checked on every
//    keystroke. While invalid the caret and the outline turn danger and a help line names the fix;
//  - the folder: a row that opens the folder list (native menu, accessible);
//  - Retirer (left) and Terminé (accent fill, right), of equal width.
// The bookmark already exists when the popover opens (Ctrl+D saves at once): Escape keeps it and
// drops only the popover's edits; Enter, Terminé and a
// click elsewhere apply them. Entrance 180 ms fade + 6 DIP slide from the anchor;
// reduced motion: immediate.
// The address help folds open and shut on the drawers' section fold (Downloads::DrawerMotion::fold): the window's
// height, the fields below and the buttons glide; the help fades in under its own clip and tucks up 8 DIP as it
// folds (as a History section's rows). Interrupted, it turns from where it is; reduced motion: at once.
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <commctrl.h>
#include <algorithm>
#include <tuple>
#include <functional>
#include <string>
#include <vector>
#include "chrome.h"
#include "native-ui.h"
#include "tooltip.h"
#include "fae-kit.h"
#include "accessibility.h"
#include "context-menu.h"

namespace NativeChrome {
namespace BookmarkPopover {
namespace Layout {
inline constexpr float width = 320, wide = 392, padding = 12, gap = 8, radius = NativeUI::nativeCornerRadius;
inline constexpr float field = 36, fieldPad = 12, help = 32, helpGap = 6, button = 34, picture = 132, pictureGap = 14;
inline constexpr float caretHeight = 18, enterMs = 180, enterSlide = 6;
inline float Height(bool address, bool folder, bool error) {
    return padding + field + gap + (address ? field + gap + (error ? helpGap + help : 0) : 0) + (folder ? field + gap : 0) + button + padding;
}
}
// What the host shows and receives. `folders`: (id, depth, name) in tree order.
struct Request {
    unsigned id = 0; bool folder = false, added = false;
    std::wstring title, url;
    unsigned parent = 0;
    bool pictured = false; std::shared_ptr<const FaviconImage> picture, icon;   // the page showing: its picture (null: still coming) and its site's icon
    std::vector<std::tuple<unsigned, int, std::wstring>> folders;
};
struct Hooks {
    std::function<void(unsigned id, const std::wstring& title, const std::wstring& url, unsigned parent)> commit; // url already normalized
    std::function<void(unsigned id)> remove;
    std::function<unsigned(unsigned parent)> newFolder; // creates "Nouveau dossier" in parent, returns it (0 = refused)
    std::function<std::vector<std::tuple<unsigned, int, std::wstring>>(unsigned id)> folders; // refreshed list (excluding id's subtree)
    std::function<int(const std::vector<ContextMenu::Item>&, RECT, bool)> choose; // native menu under a screen rect
    std::function<void(bool keyboard)> closed;
    std::function<FolderStyle::Look(unsigned id)> look;  // #138: a folder's icon and colour (the Dossier field and its list)
    std::function<void(const std::wstring&)> announce;
    std::function<void()> addressKept;   // QA Adresse 9: closed by a click elsewhere with an invalid address, the old one kept
};

class Popover {
    enum Hit { None = 0, FolderHit = 2, DeleteHit = 3, DoneHit = 4 };
    HWND hwnd_ = nullptr, owner_ = nullptr, name_ = nullptr, url_ = nullptr; HINSTANCE instance_ = nullptr;
    Chrome chrome_; Motion::State motion_; Hooks hooks_; Request request_;
    HFONT font_ = nullptr; HBRUSH fieldBrush_ = nullptr;
    NativeUI::AccentCaret caret_;
    Accessibility::Bridge uia_;
    unsigned parent_ = 0; std::wstring parentName_;
    bool error_ = false, shownError_ = false, visible_ = false, keyboard_ = false, committing_ = false, entering_ = false;
    int hover_ = 0, pressed_ = 0, focus_ = 0; // focus_: drawn control holding the keyboard (0 = an EDIT)
    POINT final_{}; Motion::Time opened_{};
    Downloads::Lane help_;   // the address help's fold: 0 folded, 1 open (target follows shownError_)
    float helpShown_ = 0;    // its value for this frame: the window's height, the layout and the hit tests agree
    static constexpr UINT_PTR FrameTimer = 1;
    int appliedHeight_ = 0;   // the window height last set (px)

    float Dpi() const { return static_cast<float>(GetDpiForWindow(hwnd_ ? hwnd_ : owner_)); }
    int Px(float dip) const { return static_cast<int>(std::lround(dip * Dpi() / 96.f)); }
    bool HasAddress() const { return !request_.folder; }
    bool HasFolder() const { return true; }
    float HelpOpen() const { return HasAddress() ? helpShown_ : 0.f; }
    float HelpBlock() const { return HelpOpen() * (Layout::helpGap + Layout::help); }   // the help's height as shown now
    float Height() const { return Layout::Height(HasAddress(), HasFolder(), false) + HelpBlock(); }
    // Vertical layout (DIP, client).
    float Wide() const { return request_.pictured ? Layout::wide : Layout::width; }
    float Left() const { return Layout::padding + (request_.pictured ? Layout::picture + Layout::pictureGap : 0); }
    float NameField() const { return Layout::padding; }
    float UrlField() const { return NameField() + Layout::field + Layout::gap; }
    float FolderField() const { return HasAddress() ? UrlField() + Layout::field + HelpBlock() + Layout::gap : UrlField(); }
    float ActionsTop() const { return FolderField() + Layout::field + Layout::gap; }
    D2D1_RECT_F Field(float top) const { return {Left(), top, Wide() - Layout::padding, top + Layout::field}; }
    D2D1_RECT_F DeleteBox() const { const float t = ActionsTop(); return {Left(), t, (Left() + Wide() - Layout::padding - Layout::gap) / 2, t + Layout::button}; }
    D2D1_RECT_F DoneBox() const { const float t = ActionsTop(); return {(Left() + Wide() - Layout::padding + Layout::gap) / 2, t, Wide() - Layout::padding, t + Layout::button}; }
    static bool Inside(D2D1_RECT_F r, float x, float y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }
    int HitAt(float x, float y) {
        if (Inside(Field(FolderField()), x, y)) return FolderHit;
        if (Inside(DeleteBox(), x, y)) return DeleteHit;
        if (Inside(DoneBox(), x, y)) return DoneHit;
        return None;
    }
    std::wstring Text(HWND edit) const { const int n = GetWindowTextLengthW(edit); std::wstring s(n + 1, 0); GetWindowTextW(edit, s.data(), n + 1); s.resize(n); return s; }
    // Validity of what the Adresse field holds now (empty result = invalid).
    std::wstring NormalizedUrl() const { return HasAddress() ? AddressBar::Normalize(Text(url_)) : std::wstring(); }
    COLORREF FieldGray() const { return Design::NativeGray(Design::Surface::field); }
    COLORREF CaretColor(bool danger) const {
        const auto c = danger ? Design::DangerRgb() : Design::Accent::Get();
        return NativeUI::AccentCaret::Mix(FieldGray(), RGB(std::lround(c.r * 255), std::lround(c.g * 255), std::lround(c.b * 255)), Design::Accent::caretOpacity);
    }
    void RefreshCaret() {
        HWND f = GetFocus(); if (f != name_ && f != url_) return;
        caret_.Apply(f, FieldGray(), CaretColor(f == url_ && error_ && shownError_), std::max(1, Px(1)), Px(Layout::caretHeight));
    }
    void PlaceEdits() {
        if (!hwnd_) return;
        auto place = [&](HWND edit, float top) {
            if (!edit) return;
            HDC dc = GetDC(edit); auto old = SelectObject(dc, font_); TEXTMETRICW m{}; GetTextMetricsW(dc, &m); SelectObject(dc, old); ReleaseDC(edit, dc);
            const int h = m.tmHeight + m.tmExternalLeading; const int y = Px(top) + (Px(Layout::field) - h) / 2;
            MoveWindow(edit, Px(Left() + Layout::fieldPad), y, Px(Wide() - Layout::padding - Left() - 2 * Layout::fieldPad), h, TRUE);
        };
        place(name_, NameField());
        if (url_) { ShowWindow(url_, HasAddress() ? SW_SHOW : SW_HIDE); if (HasAddress()) place(url_, UrlField()); }
    }
    // `announce`: the content changed (UIA hears it once, not on every frame of the fold).
    void Resize(bool announce = true) {
        RECT r{}; GetWindowRect(hwnd_, &r);
        const int w = Px(Wide()), h = Px(Height());
        appliedHeight_ = h;
        SetWindowPos(hwnd_, nullptr, 0, 0, w, h, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        chrome_.Resize(); PlaceEdits(); InvalidateRect(hwnd_, nullptr, FALSE);
        if (announce && uia_.Listening()) uia_.ChildrenChanged(GroupKey);
    }
    void SetError(bool error) {
        error_ = error;
        const bool show = error && (shownError_ || committing_);
        if (show != shownError_) {
            shownError_ = show; const auto now = Motion::Now();
            help_.Set(show ? 1.f : 0.f, now, Motion::Milliseconds(0), motion_.ReducedMotion() || !visible_ ? Motion::Milliseconds(0) : Downloads::DrawerMotion::fold, Downloads::DrawerMotion::foldSpring);
            helpShown_ = Motion::Clamp(help_.Value(now)); Resize(); if (help_.Moving(now)) SetTimer(hwnd_, FrameTimer, 10, nullptr);
        }
        InvalidateRect(url_, nullptr, TRUE); InvalidateRect(hwnd_, nullptr, FALSE); RefreshCaret();
    }
    void Validate() { if (shownError_) SetError(NormalizedUrl().empty()); }
    void Commit() {
        if (!visible_) return;
        std::wstring url;
        if (HasAddress()) {
            url = NormalizedUrl();
            if (url.empty()) {
                committing_ = true; SetError(true); committing_ = false;
                SetFocus(url_); SendMessageW(url_, EM_SETSEL, 0, -1);
                if (hooks_.announce) hooks_.announce(TR(bookmark_invalid_address_full));
                return;
            }
        }
        const unsigned id = request_.id; const std::wstring title = Text(name_); const unsigned parent = parent_;
        Close(false);
        if (hooks_.commit) hooks_.commit(id, title, url, parent);
    }
    // A click elsewhere applies the edits. QA 16/12 Adresse 9: with an invalid address the new name and folder are kept
    // with the old address (an empty url keeps it), and the host says so; nothing typed is thrown away silently.
    void ClickedAway() {
        if (!visible_) return;
        if (!HasAddress() || !NormalizedUrl().empty()) { Commit(); return; }
        const unsigned id = request_.id; const std::wstring title = Text(name_); const unsigned parent = parent_;
        Close(false);
        if (hooks_.commit) hooks_.commit(id, title, L"", parent);
        if (hooks_.addressKept) hooks_.addressKept();
    }
    void Close(bool keyboard) {
        if (!visible_) return;
        visible_ = false; KillTimer(hwnd_, FrameTimer);
        if (uia_.Listening()) uia_.Raise(GroupKey, UIA_Window_WindowClosedEventId);
        ShowWindow(hwnd_, SW_HIDE);
        if (hooks_.closed) hooks_.closed(keyboard);
    }
    void ChooseFolder(bool keyboard) {
        if (!hooks_.choose) return;
        choosing_ = true;
        auto folders = hooks_.folders ? hooks_.folders(request_.id) : request_.folders;
        std::vector<ContextMenu::Item> items;
        for (size_t i = 0; i < folders.size(); ++i) {
            const auto& [id, depth, name] = folders[i];
            auto item = ContextMenu::Command(static_cast<int>(i) + 1, std::wstring(static_cast<size_t>(std::max(0, depth)) * 2, L' ') + NativeUI::EscapeMenuText(name), L"", true, id == parent_);
            item.icon = L"folder-closed"; if (hooks_.look) item.look = hooks_.look(id); item.folderName = true; items.push_back(item);
        }
        items.push_back(ContextMenu::Separator());
        auto add = ContextMenu::Command(100000, TR(bookmark_new_folder_menu)); add.icon = L"folder-plus"; items.push_back(add);
        RECT r{}; const auto f = Field(FolderField()); r = {Px(f.left), Px(f.top), Px(f.right), Px(f.bottom)}; MapWindowPoints(hwnd_, nullptr, reinterpret_cast<POINT*>(&r), 2);
        const int chosen = hooks_.choose(items, r, keyboard);
        choosing_ = false;
        if (chosen == 100000 && hooks_.newFolder) {
            if (const unsigned id = hooks_.newFolder(parent_)) { parent_ = id; parentName_ = TR(bookmark_new_folder_name); if (hooks_.announce) hooks_.announce(TRF(bookmark_folder_created, TR(bookmark_new_folder_name))); }
        } else if (chosen > 0 && chosen <= static_cast<int>(folders.size())) {
            parent_ = std::get<0>(folders[chosen - 1]); parentName_ = std::get<2>(folders[chosen - 1]);
        }
        for (const auto& f2 : (hooks_.folders ? hooks_.folders(request_.id) : folders)) if (std::get<0>(f2) == parent_) parentName_ = std::get<2>(f2);
        if (IsWindowVisible(hwnd_)) { SetForegroundWindow(hwnd_); SetFocus(keyboard ? hwnd_ : name_); focus_ = keyboard ? FolderHit : 0; }
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
    void Activate(int hit, bool keyboard) {
        switch (hit) {
        case FolderHit: ChooseFolder(keyboard); break;
        case DeleteHit: { const unsigned id = request_.id; Close(keyboard); if (hooks_.remove) hooks_.remove(id); break; }
        case DoneHit: Commit(); break;
        default: break;
        }
    }
    // Tab order: Nom, Adresse, Dossier, Retirer, Terminé.
    std::vector<int> Order() const { std::vector<int> o{-1}; if (HasAddress()) o.push_back(-2); o.push_back(FolderHit); o.push_back(DeleteHit); o.push_back(DoneHit); return o; }
    int Current() const { HWND f = GetFocus(); return f == name_ ? -1 : f == url_ ? -2 : focus_; }
    void FocusStop(int stop) {
        keyboard_ = true;
        if (stop == -1) { focus_ = 0; SetFocus(name_); SendMessageW(name_, EM_SETSEL, 0, -1); }
        else if (stop == -2) { focus_ = 0; SetFocus(url_); SendMessageW(url_, EM_SETSEL, 0, -1); }
        else { focus_ = stop; SetFocus(hwnd_); }
        InvalidateRect(hwnd_, nullptr, FALSE); if (uia_.Listening()) uia_.Raise(focus_ ? focus_ : 0, UIA_AutomationFocusChangedEventId);
    }
    void Cycle(bool back) {
        const auto o = Order(); const int at = Current(); auto it = std::find(o.begin(), o.end(), at);
        int i = it == o.end() ? 0 : static_cast<int>(it - o.begin()) + (back ? -1 : 1);
        i = (i + static_cast<int>(o.size())) % static_cast<int>(o.size()); FocusStop(o[i]);
    }
    // Keys shared by the EDITs and the drawn controls. True when handled.
    bool Key(WPARAM key) {
        if (key == VK_ESCAPE) { Close(true); return true; }
        if (key == VK_TAB) { Cycle(GetKeyState(VK_SHIFT) < 0); return true; }
        if (key == VK_RETURN) { if (focus_ && GetFocus() == hwnd_) Activate(focus_, true); else Commit(); return true; }
        if (key == VK_SPACE && focus_ && GetFocus() == hwnd_) { Activate(focus_, true); return true; }
        if ((key == VK_DOWN || key == VK_F4) && focus_ == FolderHit && GetFocus() == hwnd_) { ChooseFolder(true); return true; }
        return false;
    }
    static LRESULT CALLBACK EditProc(HWND h, UINT msg, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR data) {
        auto* self = reinterpret_cast<Popover*>(data);
        switch (msg) {
        case WM_GETDLGCODE: return DefSubclassProc(h, msg, w, l) | DLGC_WANTALLKEYS;
        case WM_KEYDOWN: if (self->Key(w)) return 0; break;
        case WM_CHAR: if (w == L'\t' || w == L'\r' || w == 27) return 0; break;
        case WM_SETFOCUS: { const LRESULT r = DefSubclassProc(h, msg, w, l); self->focus_ = 0; self->RefreshCaret(); InvalidateRect(self->hwnd_, nullptr, FALSE); return r; }
        case WM_KILLFOCUS: InvalidateRect(self->hwnd_, nullptr, FALSE); break;
        case WM_LBUTTONDOWN: self->keyboard_ = false; break;
        }
        return DefSubclassProc(h, msg, w, l);
    }
    static LRESULT CALLBACK Proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
        auto* self = reinterpret_cast<Popover*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (msg == WM_NCCREATE) { self = static_cast<Popover*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams); SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self)); self->hwnd_ = h; }
        // Destroyed with its owner (or by Dispose): the object never hears from this window again.
        if (msg == WM_NCDESTROY) { SetWindowLongPtrW(h, GWLP_USERDATA, 0); if (self && self->hwnd_ == h) self->hwnd_ = self->name_ = self->url_ = nullptr; return DefWindowProcW(h, msg, w, l); }
        return self ? self->Handle(h, msg, w, l) : DefWindowProcW(h, msg, w, l);
    }
    LRESULT Handle(HWND h, UINT msg, WPARAM w, LPARAM l) {
        const float scale = 96.f / Dpi();
        switch (msg) {
        case WM_GETOBJECT: { LRESULT result; if (uia_.OnGetObject(h, w, l, result)) return result; break; }
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: { PAINTSTRUCT ps; BeginPaint(h, &ps); Paint(); EndPaint(h, &ps); NativeUI::EditBuffer::Flush(name_); NativeUI::EditBuffer::Flush(url_); return 0; }
        case WM_CTLCOLOREDIT: {
            HDC dc = reinterpret_cast<HDC>(w); const bool danger = reinterpret_cast<HWND>(l) == url_ && error_ && shownError_;
            NativeUI::EditBuffer::Clip(reinterpret_cast<HWND>(l), dc);
            SetTextColor(dc, danger ? RGB(0xFF, 0x7B, 0x6E) : NativeUI::EditText()); SetBkColor(dc, FieldGray()); SetBkMode(dc, OPAQUE);
            return reinterpret_cast<LRESULT>(fieldBrush_);
        }
        case WM_COMMAND: if (reinterpret_cast<HWND>(l) == url_ && HIWORD(w) == EN_CHANGE) Validate(); if (HIWORD(w) == EN_SETFOCUS || HIWORD(w) == EN_KILLFOCUS) InvalidateRect(h, nullptr, FALSE); return 0;
        case WM_ACTIVATE:
            // A click elsewhere applies the edits (the menu it opens itself is not "elsewhere").
            if (LOWORD(w) == WA_INACTIVE && visible_ && !choosing_) { HWND to = reinterpret_cast<HWND>(l); if (!to || (GetWindow(to, GW_OWNER) != hwnd_)) PostMessageW(h, WM_APP + 1, 0, 0); }
            return 0;
        case WM_APP + 1: if (visible_ && GetForegroundWindow() != hwnd_ && !choosing_) ClickedAway(); return 0;
        case WM_MOUSEACTIVATE: return MA_ACTIVATE;
        case WM_APP + 2: keyboard_ = true; Activate(static_cast<int>(w), true); return 0;
        case WM_TIMER: if (w == FrameTimer) Step(); return 0;
        case WM_MOUSEMOVE: { TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, h, 0}; TrackMouseEvent(&t); const int hit = HitAt(GET_X_LPARAM(l) * scale, GET_Y_LPARAM(l) * scale); if (hit != hover_) { hover_ = hit; Interact(); } return 0; }
        case WM_MOUSELEAVE: hover_ = 0; Interact(); return 0;
        case WM_LBUTTONDOWN: { keyboard_ = false; const int hit = HitAt(GET_X_LPARAM(l) * scale, GET_Y_LPARAM(l) * scale); pressed_ = hit; if (hit) SetCapture(h); Interact(); return 0; }
        case WM_LBUTTONUP: { const int hit = HitAt(GET_X_LPARAM(l) * scale, GET_Y_LPARAM(l) * scale); const int was = pressed_; pressed_ = 0; if (GetCapture() == h) ReleaseCapture(); Interact(); if (was && was == hit) Activate(hit, false); return 0; }
        case WM_KEYDOWN: if (Key(w)) return 0; break;
        case WM_SETFOCUS: InvalidateRect(h, nullptr, FALSE); return 0;
        case WM_DPICHANGED: if (visible_) Resize(); return 0;
        }
        return DefWindowProcW(h, msg, w, l);
    }
    bool choosing_ = false;
    void Interact() { motion_.SetInteraction(hover_, pressed_ == hover_ ? pressed_ : 0, Motion::Now()); InvalidateRect(hwnd_, nullptr, FALSE); if (motion_.NextWake(Motion::Now()).delay) SetTimer(hwnd_, FrameTimer, 10, nullptr); }
    void Step() {
        const auto now = Motion::Now();
        if (entering_) {
            const float u = Motion::Clamp(static_cast<float>(std::chrono::duration<double, std::milli>(now - opened_).count()) / Layout::enterMs);
            const float e = 1 - (1 - u) * (1 - u) * (1 - u);
            PopupKit::SetAlpha(hwnd_, Motion::Clamp(e * 1.4f));
            SetWindowPos(hwnd_, nullptr, final_.x, final_.y - Px(Layout::enterSlide * (1 - e)), 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            if (u >= 1) entering_ = false;
        }
        const bool folding = help_.Moving(now); helpShown_ = Motion::Clamp(help_.Value(now));
        if (Px(Height()) != appliedHeight_) Resize(false);   // the help's fold: one size per frame, its last one exact
        InvalidateRect(hwnd_, nullptr, FALSE);
        if (!entering_ && !folding && !motion_.NextWake(now).delay) KillTimer(hwnd_, FrameTimer);
    }
    void FieldFrame(D2D1_RECT_F box, HWND edit, bool danger) { Kit::Field(chrome_, box, edit && GetFocus() == edit, danger); }
    void Paint() {
        if (!chrome_.RenderTarget()) chrome_.Resize();
        auto* t = chrome_.RenderTarget(); if (!t || !chrome_.SolidBrush()) return;
        const auto now = Motion::Now(); const float h = Height();
        t->BeginDraw(); t->Clear(Design::Tone(Design::Surface::panel, 1));
        chrome_.keyboardModality = keyboard_;
        if (request_.pictured) {
            const D2D1_RECT_F box{Layout::padding, Layout::padding, Layout::padding + Layout::picture, h - Layout::padding};
            chrome_.Round(box, Design::Radius::field, Design::Surface::raised);
            if (!chrome_.ImageCover(request_.picture, box, Design::Radius::field, true) && !chrome_.DrawSiteImage(request_.icon, box, 1, 32)) chrome_.Icon(L"favicon", box, 28, Design::Text::muted);
        }
        FieldFrame(Field(NameField()), name_, false);
        if (HasAddress()) {
            const bool danger = error_ && shownError_;
            FieldFrame(Field(UrlField()), url_, danger);
            const float open = HelpOpen();
            if (open > .002f) {   // the help, shown while open or folding: clipped to its open part, fading, tucked up as it folds
                const float clipTop = UrlField() + Layout::field, clipBottom = clipTop + HelpBlock();
                const float y = clipTop + Layout::helpGap - (1 - open) * Downloads::DrawerMotion::foldTravel, x = Left() + Layout::fieldPad, end = Wide() - Layout::padding;
                const bool clipped = open < 1, layered = open < .998f;
                if (clipped) t->PushAxisAlignedClip(D2D1::RectF(0, clipTop, Wide(), clipBottom), D2D1_ANTIALIAS_MODE_ALIASED);
                if (layered) t->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), open), nullptr);
                chrome_.ink = chrome_.DangerColor(); chrome_.Text(TR(bookmark_invalid_address), {x, y, end, y + 16}, 12, 1); chrome_.ink = Design::Tone(1, 1);
                chrome_.Text(TR(bookmark_address_example), {x, y + 16, end, y + Layout::help}, 12, Design::Text::muted);
                if (layered) t->PopLayer();
                if (clipped) t->PopAxisAlignedClip();
            }
        }
        {   // The folder: icon, name, caret; a drawn control (focus ring when it holds the keyboard).
            const auto box = Field(FolderField());
            const auto v = motion_.Visual(FolderHit, now);
            chrome_.FillBox(box, Design::Radius::field, Kit::Between(Design::Surface::field, Design::Surface::hover, v.hover));
            if (focus_ == FolderHit && GetFocus() == hwnd_) chrome_.FocusRing(box, Design::Radius::field);
            const float cy = (box.top + box.bottom) / 2;
            const auto look = hooks_.look ? hooks_.look(parent_) : FolderStyle::Look{}; const D2D1_RECT_F icon{box.left + 11, cy - 9, box.left + 29, cy + 9};
            if (look.styled) chrome_.FolderLook(look, icon, FolderStyle::Size::For(FolderStyle::Size::menu, FolderStyle::Size::menuPlain, look)); else chrome_.Icon(L"folder-closed", icon, 18, Design::Text::label);   // #138
            chrome_.Text(parentName_, {box.left + 38, box.top, box.right - 34, box.bottom}, 14, 1);
            chrome_.Icon(L"caret", {box.right - 28, cy - 8, box.right - 12, cy + 8}, 16, Design::Text::label);
        }
        auto action = [&](int hit, D2D1_RECT_F box, const wchar_t* text, bool main) { const auto v = motion_.Visual(hit, now); Kit::Button(chrome_, box, text, {v.hover, v.press, focus_ == hit && GetFocus() == hwnd_}, main); };
        action(DeleteHit, DeleteBox(), TR(bookmark_popover_remove), false);
        action(DoneHit, DoneBox(), TR(common_done), true);
        // Hairline border (design #FFFFFF0F) on the rounded outline.
        const float px = t->GetSize().width / std::max(1.f, static_cast<float>(t->GetPixelSize().width));
        auto* b = chrome_.SolidBrush(); b->SetColor(Design::Tone(1, 15 / 255.f));
        if (!NativeUI::EdgeByWindows()) t->DrawRoundedRectangle(NativeUI::Rounded(D2D1::RectF(px / 2, px / 2, Wide() - px / 2, h - px / 2), NativeUI::PopupRadius(Layout::radius), NativeUI::PopupRadius(Layout::radius)), b, px);
        if (t->EndDraw() == D2DERR_RECREATE_TARGET) chrome_.RecreateTarget();
    }
    // ---- UI Automation: a named group (the window), its drawn buttons; the EDITs are named through `label`.
    static constexpr long long GroupKey = 10;
    std::vector<Accessibility::Node> Nodes() {
        std::vector<Accessibility::Node> nodes; if (!visible_) return nodes;
        auto screen = [&](D2D1_RECT_F r) { RECT p{Px(r.left), Px(r.top), Px(r.right), Px(r.bottom)}; MapWindowPoints(hwnd_, nullptr, reinterpret_cast<POINT*>(&p), 2); return p; };
        Accessibility::Node g; g.key = GroupKey; g.role = Accessibility::Role::Group; g.name = Title(); g.automationId = L"BookmarkPopover"; g.focusable = false; RECT w{}; GetWindowRect(hwnd_, &w); g.bounds = w; nodes.push_back(g);
        auto button = [&](int key, const wchar_t* name, D2D1_RECT_F r, const std::wstring& value = L"", const wchar_t* id = L"") {
            Accessibility::Node n; n.key = key; n.parent = GroupKey; n.name = name; n.help = value; n.automationId = id; n.bounds = screen(r); nodes.push_back(n);
        };
        button(FolderHit, TR(bookmark_field_folder), Field(FolderField()), parentName_, L"BookmarkFolder");
        button(DeleteHit, TR(bookmark_popover_remove), DeleteBox(), L"", L"BookmarkDelete");
        button(DoneHit, TR(common_done), DoneBox(), L"", L"BookmarkDone");
        return nodes;
    }
public:
    ~Popover() { Dispose(); }
    // Also destroys the window: a Popover that goes away (a scope's end) must not leave a window
    // whose timer or pointer messages reach freed memory (edit_flicker_test crashed that way on CI).
    void Dispose() {
        if (hwnd_) { KillTimer(hwnd_, FrameTimer); SetWindowLongPtrW(hwnd_, GWLP_USERDATA, 0); }
        uia_.Detach(); chrome_.Dispose();
        if (hwnd_ && IsWindow(hwnd_)) DestroyWindow(hwnd_);
        if (font_) DeleteObject(font_); font_ = nullptr; if (fieldBrush_) DeleteObject(fieldBrush_); fieldBrush_ = nullptr; hwnd_ = name_ = url_ = nullptr; visible_ = false;
    }
    bool Create(HINSTANCE instance, HWND owner, const std::wstring& root, Hooks hooks) {
        instance_ = instance; owner_ = owner; hooks_ = std::move(hooks); motion_.EnablePolish(); chrome_.SetMotion(&motion_);
        WNDCLASSW wc{}; wc.lpfnWndProc = Proc; wc.hInstance = instance; wc.hCursor = LoadCursor(nullptr, IDC_ARROW); wc.lpszClassName = L"FaeBookmarkPopover";
        RegisterClassW(&wc);
        CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_LAYERED, wc.lpszClassName, TR(bookmark_window_name), WS_POPUP | WS_CLIPCHILDREN, 0, 0, 1, 1, owner, nullptr, instance, this);
        if (!hwnd_) return false;
        SetLayeredWindowAttributes(hwnd_, 0, 255, LWA_ALPHA);
        NativeUI::ConfigurePopup(hwnd_, Layout::radius);
        name_ = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 1, 1, hwnd_, nullptr, instance, nullptr); NativeUI::SelectAllOnCtrlA(name_);
        url_ = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 1, 1, hwnd_, nullptr, instance, nullptr); NativeUI::SelectAllOnCtrlA(url_);
        for (HWND e : {name_, url_}) { SendMessageW(e, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0); SetWindowSubclass(e, EditProc, 7, reinterpret_cast<DWORD_PTR>(this)); NativeUI::EditBuffer::Attach(e); }
        SendMessageW(name_, EM_SETLIMITTEXT, 1024, 0); SendMessageW(url_, EM_SETLIMITTEXT, 4095, 0);
        fieldBrush_ = CreateSolidBrush(FieldGray());
        Accessibility::Host host; host.window = hwnd_;
        host.nodes = [this] { return Nodes(); };
        host.focused = [this]() -> long long { return GetFocus() == hwnd_ ? focus_ : 0; };
        host.invoke = [this](long long key) { PostMessageW(hwnd_, WM_APP + 2, static_cast<WPARAM>(key), 0); };
        host.label = [this](HWND child, Accessibility::Node& n) {
            if (child == name_) { n.name = TR(bookmark_field_name); n.automationId = L"BookmarkName"; return true; }
            if (child == url_) { n.name = TR(bookmark_field_address); n.automationId = L"BookmarkAddress"; if (error_ && shownError_) n.help = TR(bookmark_invalid_address_full); return true; }
            return false;
        };
        uia_.Attach(std::move(host));
        return SUCCEEDED(chrome_.Init(hwnd_, root));
    }
    HWND Window() const { return hwnd_; }
    HWND NameEdit() const { return name_; }
    HWND UrlEdit() const { return url_; }
    bool Visible() const { return visible_; }
    bool ShowsError() const { return error_ && shownError_; }
    float HeightForTest() const { return Height(); }   // DIP, as shown now (the help's fold included)
    bool FoldingForTest() const { return help_.Moving(Motion::Now()); }
    void FrameForTest() { Step(); }   // one frame of the timer, now
    unsigned Editing() const { return visible_ ? request_.id : 0; }
    std::wstring Title() const { return request_.folder ? TR(bookmark_title_rename_folder) : request_.added ? TR(bookmark_title_added) : TR(bookmark_title_edit); }
    // Opens under `anchor` (screen pixels), right edges aligned when `alignRight`
    // (the star), left edges otherwise (a band item); kept 6 DIP inside `bounds`.
    void Show(const Request& request, RECT anchor, RECT bounds, bool alignRight, bool keyboard, bool reduced, bool attached = false) {
        if (!hwnd_) return;
        if (font_) DeleteObject(font_);
        font_ = CreateFontW(-Px(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Geist");
        for (HWND e : {name_, url_}) SendMessageW(e, WM_SETFONT, reinterpret_cast<WPARAM>(font_), FALSE);
        request_ = request; parent_ = request.parent; parentName_.clear();
        for (const auto& f : (hooks_.folders ? hooks_.folders(request.id) : request.folders)) if (std::get<0>(f) == parent_) parentName_ = std::get<2>(f);
        error_ = shownError_ = false; help_.Snap(0); helpShown_ = 0; focus_ = 0; keyboard_ = keyboard; hover_ = pressed_ = 0; motion_.ClearInteractions(); motion_.SetReducedMotion(reduced);
        SetWindowTextW(name_, request.title.c_str()); SetWindowTextW(url_, request.url.c_str());
        SetWindowTextW(hwnd_, Title().c_str());
        const int w = Px(Wide()), h = Px(Height()), margin = Px(Design::Space::sm); appliedHeight_ = h;
        int x = alignRight ? anchor.right - w : anchor.left, y = anchor.bottom + (alignRight ? 0 : Px(Design::Space::xs));
        x = alignRight ? std::max<int>(bounds.left + margin, x) : std::max<int>(bounds.left + margin, std::min<int>(x, bounds.right - margin - w));
        if (y + h > bounds.bottom - margin) y = std::max<int>(bounds.top + margin, anchor.top - Px(Design::Space::md) - h);
        if (const bool now = attached && y == anchor.bottom; now != NativeUI::Attached::Is(hwnd_)) { NativeUI::Attached::Set(hwnd_, false); NativeUI::ConfigurePopup(hwnd_, now ? 0 : Layout::radius); if (now) NativeUI::Attached::Set(hwnd_); }   // it continues the bar's piece
        final_ = {x, y}; visible_ = true; opened_ = Motion::Now(); entering_ = !reduced;
        SetWindowPos(hwnd_, HWND_TOP, x, entering_ ? y - Px(Layout::enterSlide) : y, w, h, SWP_NOACTIVATE);
        PopupKit::SetAlpha(hwnd_, entering_ ? 0.f : 1.f);
        chrome_.Resize(); PlaceEdits();
        ShowWindow(hwnd_, SW_SHOW); Paint(); ValidateRect(hwnd_, nullptr);
        SetForegroundWindow(hwnd_); SetFocus(name_); SendMessageW(name_, EM_SETSEL, 0, -1);
        if (entering_) SetTimer(hwnd_, FrameTimer, 10, nullptr);
        if (uia_.Listening()) { uia_.ChildrenChanged(GroupKey); uia_.Raise(GroupKey, UIA_Window_WindowOpenedEventId); }
    }
    // The page's picture, come after the popover (its place was kept).
    void SetPicture(const std::shared_ptr<const FaviconImage>& picture) { if (!visible_ || !request_.pictured || !picture) return; request_.picture = picture; InvalidateRect(hwnd_, nullptr, FALSE); }
    bool WantsPicture() const { return visible_ && request_.pictured && !request_.picture; }
    void Hide() { Close(false); }
    // Adresse 4 (« Changer de dossier » on the refusal toast): the keyboard on the Dossier menu, as after choosing a folder.
    void FocusFolder() { if (!visible_) return; keyboard_ = true; SetFocus(hwnd_); focus_ = FolderHit; InvalidateRect(hwnd_, nullptr, FALSE); }
    // Test hooks (smoke run): type an address, press a key in a field.
    void SetUrlForTest(const std::wstring& text) { SetWindowTextW(url_, text.c_str()); Validate(); }
    void SetNameForTest(const std::wstring& text) { SetWindowTextW(name_, text.c_str()); }
    void CommitForTest() { Commit(); }
    void ClickedAwayForTest() { ClickedAway(); }
    void KeyForTest(WPARAM key) { Key(key); }
    unsigned ParentForTest() const { return parent_; }
    void PaintForTest() { Paint(); }
    // The popover drawn offscreen (its EDITs are windows: their text is not in it).
    bool RenderForTest(const Request& request, bool error, const std::wstring& root, const wchar_t* png, UINT dpi = 96) {
        request_ = request; error_ = shownError_ = error; helpShown_ = error ? 1.f : 0.f; parentName_ = request.folders.empty() ? L"" : std::get<2>(request.folders.front());
        if (FAILED(chrome_.InitOffscreen(root, dpi, Wide(), Height()))) return false;
        Paint(); const bool ok = SUCCEEDED(chrome_.SavePng(png)); chrome_.Dispose(); return ok;
    }
};
} // namespace BookmarkPopover
} // namespace NativeChrome
