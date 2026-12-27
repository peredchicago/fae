// Tab drag and drop (reorder, groups, whole group, multi-selection) and openings from the chrome, through the host's own
// window messages on a never-shown window; tabs carry no WebView. Points are DIP, sent as the pixels of this screen's DPI.
#ifndef BROWSER_MAIN_HOST_TESTS
#include "../../src/main.cpp"
#endif
#include <cstdio>
#include <cstdlib>

static void DragCheckAt(bool ok, int line) { if (!ok) { std::fprintf(stderr, "FAIL line %d\n  tabs:", line); for (auto& t : pages) std::fprintf(stderr, " %ls:%d%s", t->title.c_str(), t->label, t->picked ? "*" : ""); std::fprintf(stderr, "\n"); std::exit(1); } }
#define Check_(x) DragCheckAt((x), __LINE__)
static std::map<wchar_t, std::shared_ptr<Tab>> T;
static LPARAM Px(float x, float y) { const float k = GetDpiForWindow(window) / 96.f; return MAKELPARAM((int)std::lround(x * k), (int)std::lround(y * k)); }
struct Pt { float x, y; };
static void Press(Pt p, WPARAM keys = 0) { BuildChrome(); WndProc(window, WM_LBUTTONDOWN, MK_LBUTTON | keys, Px(p.x, p.y)); }
static void Move(Pt p) { WndProc(window, WM_MOUSEMOVE, MK_LBUTTON, Px(p.x, p.y)); BuildChrome(); }
static void Release(Pt p, WPARAM keys = 0) { WndProc(window, WM_LBUTTONUP, keys, Px(p.x, p.y)); BuildChrome(); }
static void Drag(Pt from, Pt to) { Press(from); for (int i = 1; i <= 12; ++i) Move({from.x + (to.x - from.x) * i / 12, from.y + (to.y - from.y) * i / 12}); Release(to); }
static void Click(Pt p, WPARAM keys = 0) { Press(p, keys); Release(p, keys); }
static Pt RegionMid(int id) { for (auto& r : chrome.regions) if (r.id == id) return {(r.rect.left + r.rect.right) / 2, (r.rect.top + r.rect.bottom) / 2}; Check_(!"region"); return {}; }
static int At(wchar_t n) { return TabIndexOf(T[n]); }
static Pt Mid(wchar_t n) { BuildChrome(); return RegionMid(NativeChrome::TabBase + At(n)); }
static Pt Chip(int group) { BuildChrome(); for (size_t i = 0; i < chrome.groupChips.size(); ++i) if (chrome.groupChips[i] == group) return RegionMid(NativeChrome::TabGroupBase + (int)i); Check_(!"chip"); return {}; }
static std::wstring Order() { std::wstring s; for (auto& t : pages) s += t->title; return s; }
static int Label(wchar_t n) { return T[n]->label; }
// The strip afresh: tabs a.. in order, `members` in one group (its id returned).
static int Fresh(const wchar_t* names, const wchar_t* members, bool folded = false) {
    CancelTabDrag(); pages.clear(); tabGroups.clear(); T.clear(); closedTabs.clear();
    for (const wchar_t* n = names; *n; ++n) { auto t = std::make_shared<Tab>(); t->title = std::wstring(1, *n); t->home = false; t->uri = L"https://" + t->title + L".test/"; t->revealed = true; pages.push_back(t); T[*n] = t; }
    current = 0; ApplyPages(); int g = 0;
    for (const wchar_t* n = members; *n; ++n) g = AddToTabGroup(T[*n], g);
    if (folded) ToggleTabGroup(g);
    motion.ClearInteractions(); chrome.animateTabLayout = false; BuildChrome(); return g;
}

int main() {
    window = CreateWindowExW(0, L"STATIC", L"tab drag test", WS_POPUP, 0, 0, 1600, 1000, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    Check_(window != nullptr); chrome.width = 1180; chrome.height = 815;
    for (const bool side : {false, true}) {
        settings.tabsPosition = side ? BrowserSettings::TabsPosition::Side : BrowserSettings::TabsPosition::Top; ApplyLayout();
        // Along the strip: x; down the column: y. `along(p, d)` moves a point by d that way, `size` is a tab's length.
        auto along = [&](Pt p, float d) { if (side) p.y += d; else p.x += d; return p; };
        auto size = [&] { BuildChrome(); return side ? chrome.SideColumn().tabs[0].Height() : chrome.strip.tab; };

        // Without groups: a plain reorder, the dragged tab stays inactive.
        Fresh(L"abc", L""); Drag(Mid(L'c'), Mid(L'a')); Check_(Order() == L"cab" && Active() == T[L'a']);
        // Onto a chip: joins (folded group: and it stays folded). One-tab group too.
        int g = Fresh(L"abcd", L"b"); Drag(Mid(L'd'), Chip(g)); Check_(Label(L'd') == g && Order() == L"abdc");
        g = Fresh(L"abcd", L"bc", true); Drag(Mid(L'd'), Chip(g)); Check_(Label(L'd') == g && Order() == L"abcd" && tabGroups[g].collapsed);
        // Onto a member: joins between the members.
        g = Fresh(L"abcde", L"bc"); Drag(Mid(L'e'), Mid(L'c')); Check_(Label(L'e') == g && Order() == L"abecd");
        // Just past the edge: the last member at the strip's end, the first member at its start.
        g = Fresh(L"abc", L"bc"); Drag(Mid(L'c'), along(Mid(L'c'), 40)); Check_(!Label(L'c') && Label(L'b') == g && Order() == L"abc");
        g = Fresh(L"abc", L"ab"); Drag(Mid(L'a'), along(Mid(L'a'), -30)); Check_(!Label(L'a') && Label(L'b') == g && Order() == L"abc");
        // A few DIP do not leave.
        g = Fresh(L"abc", L"bc"); Drag(Mid(L'c'), along(Mid(L'c'), 9)); Check_(Label(L'c') == g);
        // The only tab of its group: a nudge keeps it, a real drag takes it out.
        g = Fresh(L"abc", L"b"); Drag(Mid(L'b'), along(Mid(L'b'), 9)); Check_(Label(L'b') == g);
        g = Fresh(L"abc", L"c"); Drag(Mid(L'c'), Mid(L'a')); Check_(!Label(L'c') && Order() == L"cab" && tabGroups.empty());
        // The whole group by its chip, folded or not; a click on the chip still folds.
        for (const bool folded : {false, true}) {
            g = Fresh(L"abcd", L"ab", folded); if (folded) Select(At(L'c'));
            BuildChrome(); Drag(Chip(g), along(Mid(L'd'), size() / 2)); Check_(Order() == L"cdab" && Label(L'a') == g && Label(L'b') == g && tabGroups[g].collapsed == folded);
        }
        g = Fresh(L"abc", L"bc"); Click(Chip(g)); Check_(tabGroups[g].collapsed);
        // Escape / a lost capture: order and groups as before.
        g = Fresh(L"abcd", L"cd"); Press(Mid(L'd')); Move(Mid(L'a')); Check_(Order() != L"abcd"); WndProc(window, WM_CANCELMODE, 0, 0); Check_(Order() == L"abcd" && Label(L'd') == g && !tabDrag.tab);

        // Selection: Ctrl toggles, Shift takes a range, a plain click resets.
        Fresh(L"abcde", L"");
        Click(Mid(L'c'), MK_CONTROL); Check_(T[L'a']->picked && T[L'c']->picked && !T[L'b']->picked && Active() == T[L'c']);
        Click(Mid(L'c'), MK_CONTROL); Check_(PickedTabs().empty() && Active() == T[L'a']);
        Click(Mid(L'b')); Click(Mid(L'd'), MK_SHIFT); Check_(PickedTabs().size() == 3 && T[L'b']->picked && T[L'd']->picked);
        Click(Mid(L'e')); Check_(PickedTabs().empty() && Active() == T[L'e']);
        // Dragging moves all the selected together, into a group and out of it.
        g = Fresh(L"abcde", L"e"); Click(Mid(L'c'), MK_CONTROL); Drag(Mid(L'c'), Chip(g)); Check_(Label(L'a') == g && Label(L'c') == g && Label(L'e') == g && !Label(L'd') && At(L'c') == At(L'a') + 1);
        g = Fresh(L"abcde", L""); Click(Mid(L'c'), MK_CONTROL); Drag(Mid(L'a'), along(Mid(L'e'), size())); Check_(Order() == L"bdeac" && PickedTabs().size() == 2);
        g = Fresh(L"abcd", L"abc"); Click(Mid(L'b')); Click(Mid(L'c'), MK_SHIFT); Drag(Mid(L'c'), along(Mid(L'd'), size())); Check_(!Label(L'b') && !Label(L'c') && Label(L'a') == g && Order() == L"adbc");
        // Ctrl+W closes the selection.
        Fresh(L"abcd", L""); Click(Mid(L'b'), MK_CONTROL); Click(Mid(L'd'), MK_CONTROL); Command('W'); Check_(Order() == L"c");
    }

    // Opened from the chrome (bookmark, history): outside any group, at the end. The page link case passes its group.
    settings.tabsPosition = BrowserSettings::TabsPosition::Top; ApplyLayout();
    const int g = Fresh(L"abc", L"ab"); Select(At(L'a'));
    environment.p = reinterpret_cast<ICoreWebView2Environment*>(1); createUnloaded = true;   // tabs without a WebView
    OpenBookmarkUrl(L"https://x.test/", 1); Check_(pages.size() == 4 && !pages.back()->label && Active() == T[L'a']);
    OpenBookmarkUrl(L"https://y.test/", 2); Check_(pages.size() == 5 && !pages.back()->label && Active() == pages.back());
    Select(At(L'a')); OpenUrls({L"https://z.test/"}); Check_(pages.size() == 6 && !pages.back()->label);
    Select(At(L'b')); OpenFromHistory(L"https://h.test/", true); Check_(pages.size() == 7 && !pages.back()->label);
    Select(At(L'b')); NewTab(L"https://n.test/", current + 1); Check_(!Active()->label && At(L'b') == 1);
    Select(At(L'b')); nextTabLabel = g; NewTab(L"https://l.test/", current + 1); nextTabLabel = -1; Check_(Active()->label == g);
    environment.p = nullptr; createUnloaded = false;

    // Naming a group: its chip makes room for the field, the tabs move over.
    const int named = Fresh(L"abc", L"b"); const float narrow = chrome.ChipWidth(named);
    RenameTabGroup(named); BuildChrome(); Check_(chrome.ChipWidth(named) > narrow && chrome.strip.Surface(At(L'b')).left >= chrome.ChipRect(At(L'b')).right);
    tabGroupRename.Cancel(); chrome.renamingGroup = 0;

    CancelTabDrag(); pages.clear(); current = -1; DestroyWindow(window); window = nullptr;
    std::puts("PASS: tab drag, groups, whole group, multi-selection (top and side), openings outside groups");
    return 0;
}
