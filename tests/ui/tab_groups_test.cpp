// Tab groups through the host's own state (src/groups-integration.h), on a never-shown window; tabs carry no WebView.
#ifndef BROWSER_MAIN_HOST_TESTS
#include "../../src/main.cpp"
#endif
#include <cstdio>
#include <cstdlib>

static void GroupCheckAt(bool ok, int line) { if (!ok) { std::fprintf(stderr, "Tab group assertion failed (line %d)\n", line); std::exit(1); } }
#define Check_(x) GroupCheckAt((x), __LINE__)
static std::shared_ptr<Tab> GroupTab(const wchar_t* name) { auto t = std::make_shared<Tab>(); t->title = name; t->home = false; t->uri = std::wstring(L"https://") + name + L".test/"; t->revealed = true; return t; }

int main() {
    Check_(TabGroups::Gather({1, 0, 1, 2, 2, 1}) == std::vector<int>({0, 2, 5, 1, 3, 4}));
    Check_(TabGroups::Moved(3, 0, 3, false) == 3 && TabGroups::Moved(0, 3, 0, false) == 0 && TabGroups::Moved(0, 3, 0, true) == 3 && TabGroups::Moved(3, 3, 0, false) == 3);

    window = CreateWindowExW(0, L"STATIC", L"tab groups test", WS_POPUP, 0, 0, 1180, 815, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    Check_(window != nullptr); chrome.width = 1180; chrome.height = 815;
    auto a = GroupTab(L"a"), b = GroupTab(L"b"), c = GroupTab(L"c"), d = GroupTab(L"d");
    pages = {a, b, c, d}; current = 0; ApplyPages();

    // Create, then add a tab that is not beside: it comes to the group's end.
    const int g = AddToTabGroup(b, 0); Check_(g && b->label == g);
    AddToTabGroup(d, g); Check_(pages == (std::vector<std::shared_ptr<Tab>>{a, b, d, c}) && d->label == g && Active() == a);
    // A pinned tab is in no group.
    a->pinned = true; Check_(AddToTabGroup(a, g) == 0 && !a->label); a->pinned = false;
    // Drag: between two members joins; past a non-member leaves.
    MoveTab(3, 2); Check_(pages[2] == c && c->label == g);
    MoveTab(2, 0); Check_(pages[0] == c && !c->label && b->label == g && d->label == g);
    RemoveFromTabGroup(b); Check_(!b->label && d->label == g && pages == (std::vector<std::shared_ptr<Tab>>{c, a, d, b}));
    AddToTabGroup(b, g); Check_(pages == (std::vector<std::shared_ptr<Tab>>{c, a, d, b}) && b->label == g);

    // The top bar: a chip before the first member; folded members take no room and have no hit region.
    Select(TabIndexOf(a)); BuildChrome();
    auto region = [](int id) { for (auto& r : chrome.regions) if (r.id == id) return true; return false; };
    Check_(chrome.groupChips == std::vector<int>({g}) && region(NativeChrome::TabGroupBase) && region(NativeChrome::TabBase + 2) && region(NativeChrome::TabBase + 3));
    const float open = chrome.strip.Content();
    Check_(chrome.strip.Surface(2).left - chrome.strip.Surface(1).right > 22);   // the chip's room
    ToggleTabGroup(g); BuildChrome();
    Check_(tabGroups[g].collapsed && Active() == a && region(NativeChrome::TabGroupBase) && !region(NativeChrome::TabBase + 2) && !region(NativeChrome::TabBase + 3) && chrome.strip.Content() < open);
    // A drop never lands among folded tabs.
    MoveTab(0, 2); Check_(!c->label && pages == (std::vector<std::shared_ptr<Tab>>{a, d, b, c}));
    MoveTab(TabIndexOf(c), 0);
    // Showing a folded tab unfolds its group.
    Select(TabIndexOf(d)); BuildChrome(); Check_(!tabGroups[g].collapsed);
    // Folding the group of the tab on screen moves to a tab in sight first.
    ToggleTabGroup(g); Check_(tabGroups[g].collapsed && Active() == a);

    // Side tabs: a head above the first member, folded rows flat.
    settings.tabsPosition = BrowserSettings::TabsPosition::Side; ApplyLayout(); BuildChrome();
    {const auto& L = chrome.SideColumn(); Check_(L.tabs.size() == 4 && L.heads.size() == 4 && !L.heads[2].Empty() && L.tabs[2].Height() < 1 && L.tabs[3].Height() < 1 && L.tabs[1].Height() > 1);
     Check_(L.heads[2].top >= L.tabs[1].bottom && region(NativeChrome::TabGroupBase) && !region(NativeChrome::TabBase + 3)); }
    ToggleTabGroup(g); BuildChrome(); Check_(chrome.SideColumn().tabs[3].Height() > 1);

    // Saved and restored with the session.
    tabGroups[g].name = L"Été"; tabGroups[g].colour = 5; tabGroups[g].collapsed = true;
    BrowserSession::State s; for (auto& t : pages) s.urls.push_back(Utf8(t->uri)); FillSessionGroups(s, (int)pages.size());
    Check_(s.tabGroups.size() == 1 && s.tabGroups[0].members == std::vector<int>({2, 3}));
    std::stringstream f; BrowserSession::Write(f, s); const auto r = BrowserSession::Read(f);
    tabGroups.clear(); for (auto& t : pages) t->label = 0; ApplySessionTabGroups(r.tabGroups);
    Check_(tabGroups.size() == 1 && tabGroups.begin()->second.name == L"Été" && tabGroups.begin()->second.colour == 5 && tabGroups.begin()->second.collapsed && pages[2]->label && pages[2]->label == pages[3]->label);
    // The last member gone, the group goes.
    for (auto& t : pages) t->label = 0; NormalizeTabGroups(); Check_(tabGroups.empty());

    pages.clear(); current = -1; DestroyWindow(window); window = nullptr;
    std::puts("Tab group checks passed");
    return 0;
}
