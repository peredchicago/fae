// « Réglages », the tab's page (src/settings-panel.h), with SYNTHETIC hooks: its eleven sections (at most six lines at
// first sight, 44 DIP at least, 14 DIP texts, the rest behind « Plus d'options »), the two columns of the sections that have a
// picture, the search, the keyboard, « À propos », the default browser, the scripts; and the quality review of 16/12: the search
// (2), the two custom search errors (7), the texts of 6 / 13 / 14, « Tout retirer » undone (1), « Adresses e-mail » (3).
// Captures (96 / 192 dpi, FR and EN) go to <capture folder>. Nothing on the machine is read or written; the window sits off-screen.
// Usage: settings_page_test.exe <repo root> <capture folder>
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include "../src/chrome.h"
#include "../src/file-preview.h"
#include "../src/settings-panel.h"

using namespace NativeChrome;
using SettingsUI::Kind;
static int failures = 0, checks = 0;
static void Check(bool ok, const char* what) { ++checks; if (!ok) { ++failures; std::printf("FAIL %s\n", what); } else std::printf("ok   %s\n", what); }
static const SettingsUI::Slot* Hit(const std::vector<SettingsUI::Slot>& slots, int hit) { for (auto& s : slots) if (s.hit == hit) return &s; return nullptr; }
static const SettingsUI::Slot* OfKind(const std::vector<SettingsUI::Slot>& slots, Kind k) { for (auto& s : slots) if (s.kind == k) return &s; return nullptr; }
static const Accessibility::Node* Node(const std::vector<Accessibility::Node>& nodes, int hit) { const long long key = SettingsUI::Drawer::UiaKey(hit); for (auto& n : nodes) if (n.key == key) return &n; return nullptr; }
static bool Finds(const std::wstring& q, int hit, bool profiles, bool vault, bool emails = false) {
    SettingsUI::Reach reach; reach.profiles = profiles; reach.vault = vault; reach.emails = emails;
    for (const auto& r : SettingsUI::SearchSettings(q, reach)) if (r.entry->hit == hit) return true;
    return false;
}
static bool InOrder(const SettingsUI::Drawer& dr, int hit) { const auto o = dr.FocusOrderForTest(); return std::find(o.begin(), o.end(), hit) != o.end(); }
static std::wstring Joined(const SettingsUI::Slot& s) { std::wstring t; for (const auto& l : s.lines) t += (t.empty() ? L"" : L" ") + l; return t.empty() ? s.text : t; }

int wmain(int argc, wchar_t** argv) {
    if (argc < 3) { std::printf("usage: settings_page_test <repo root> <capture folder>\n"); return 2; }
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) { std::printf("FAIL native COM initialization\n"); return 1; }
    const std::wstring root = argv[1], shots = argv[2];
    CreateDirectoryW(shots.c_str(), nullptr);
    I18n::SetForProcess(I18n::Locale::Fr);
    HINSTANCE hi = GetModuleHandleW(nullptr);
    WNDCLASSW wc{}; wc.lpfnWndProc = DefWindowProcW; wc.hInstance = hi; wc.lpszClassName = L"SettingsPageOwner"; RegisterClassW(&wc);
    HWND owner = CreateWindowExW(WS_EX_TOOLWINDOW, wc.lpszClassName, L"owner", WS_POPUP | WS_VISIBLE, -32000, -32000, 1100, 1060, nullptr, nullptr, hi, nullptr);

    // ---- Texts (no window) ----------------------------------------------------------------------------------------
    Check(Finds(L"profil", SettingsUI::CatProfiles, true, false) && !Finds(L"profil", SettingsUI::CatProfiles, false, false), "2: « profil » finds « Profils » (only when the root lists it)");
    Check(Finds(L"mots de passe", SettingsUI::ManagePasswords, true, true) && !Finds(L"mots de passe", SettingsUI::ManagePasswords, true, false), "2: « Gérer les mots de passe » found only while the vault is active");
    Check(std::wstring(SettingsUI::CustomSearchError(L"https://exemple.fr/?q=")) == TR(settings_custom_search_error), "7: no %s: the « %s » message");
    Check(std::wstring(SettingsUI::CustomSearchError(L"exemple fr/?q=%s")) == TR(settings_custom_search_invalid) && std::wstring(TR(settings_custom_search_invalid)).find(L"https://") != std::wstring::npos, "7: %s there but not an address: what to fix");
    Check(std::wstring(TR(language_pending)) == L"Fermez toutes les fenêtres de Fae pour l’appliquer.", "13: « Fermez toutes les fenêtres de Fae pour l’appliquer. »");
    Check(std::wstring(TR(settings_no_sites)) == L"Aucun site n’a demandé d’accès.", "14: « Aucun site n’a demandé d’accès. »");
    Check(std::wstring(TR(language_save_failed)).find(L"disque") != std::wstring::npos, "6: the language failure says why (the disk) and what to do");
    I18n::SetForProcess(I18n::Locale::En);
    Check(std::wstring(TR(language_pending)) == L"Close all Fae windows to apply it." && std::wstring(TR(settings_no_sites)) == L"No site has asked for access.", "13 / 14 in English");
    I18n::SetForProcess(I18n::Locale::Fr);

    // ---- The drawer --------------------------------------------------------------------------------------------------
    int status = 0, opened = 0, openedByKeyboard = 0, left = 0, tasks = 0, makeDefault = 0, positionChanges = 0; bool reduced = false;
    std::vector<SettingsUI::ScriptItem> scripts = {{L"Lecture confortable", true}};
    std::vector<BrowserSettings::Site> sites;
    { using namespace BrowserSettings;
      sites = {{L"https://meet.google.com", {{Permission::Camera, PermissionState::Allow}, {Permission::Microphone, PermissionState::Allow}}},
               {L"https://maps.example.com", {{Permission::Location, PermissionState::Allow}}},
               {L"https://news.example.com", {{Permission::Notifications, PermissionState::Block}}}}; }
    std::vector<std::pair<std::wstring, std::size_t>> removedPermissions; int loads = 0;
    std::vector<std::wstring> emails = {L"van@atelier-lumen.example", L"valerian.m@example.com", L"contact@atelier-lumen.example", L"v.martin@studio-nord.example"};
    std::vector<std::vector<std::wstring>> removedEmails; int toastFocus = 0;
    std::vector<SettingsUI::ContainerItem> jars{{1, L"Perso", L"Bleu", 0x4488ff}, {2, L"Travail", L"Rouge", 0xff5555}}; std::vector<std::pair<int, int>> jarAsked;
    auto hooks = [&] {
        SettingsUI::Drawer::Hooks h;
        h.savedLanguage = [] { return I18n::Current(); };
        h.saveLanguage = [](I18n::Locale) { return true; };
        h.defaultBrowser = [&] { return status; };
        h.setDefaultBrowser = [&] { ++makeDefault; };
        h.reducedMotion = [&] { return reduced; };
        h.version = [] { return std::wstring(L"Fae 0.3.79"); }; h.about = [&](bool keyboard) { ++opened; openedByKeyboard += keyboard; }; h.leave = [&] { ++left; };
        h.profiles = [] { SettingsUI::ProfileItem p; p.id = L"p1"; p.name = L"Personnel"; p.current = true; return std::vector<SettingsUI::ProfileItem>{p}; };
        h.extensions = [] { return std::vector<SettingsUI::ExtensionItem>{}; };
        h.scripts = [&] { return scripts; }; h.scriptAction = [&](int i, bool remove) { if (remove) scripts.erase(scripts.begin() + i); else scripts[i].enabled = !scripts[i].enabled; };
        h.memory = [] { return 536; }; h.openTasks = [&](bool) { ++tasks; };
        h.changed = [&](BrowserSettings::Change c) { if (c == BrowserSettings::Change::UiDirection) ++positionChanges; };
        h.loadSites = [&](std::function<void(std::vector<BrowserSettings::Site>)> done) { ++loads; done(sites); };
        h.removePermissions = [&](const std::wstring& origin, std::size_t n) {
            removedPermissions.push_back({origin, n});
            sites.erase(std::remove_if(sites.begin(), sites.end(), [&](const BrowserSettings::Site& s) { return origin.empty() || s.origin == origin; }), sites.end()); };
        h.undoPermissions = [] {};
        h.emails = [&](std::vector<std::wstring>& out) { out = emails; return true; };
        h.removeEmails = [&](const std::vector<std::wstring>& v) { removedEmails.push_back(v); for (const auto& e : v) emails.erase(std::remove(emails.begin(), emails.end(), e), emails.end()); return true; };
        h.undoEmails = [] {};
        h.focusToast = [&] { ++toastFocus; return true; };
        h.containers = [&] { return jars; };
        h.containerAction = [&](int id, SettingsUI::ContainerAction a, RECT, bool) { jarAsked.push_back({id, a}); if (a == SettingsUI::ContainerRemove) jars.erase(jars.begin() + (id == jars[0].id ? 0 : 1)); };
        return h;
    };
    auto shot = [&](SettingsUI::Drawer& dr, const std::wstring& name, float height = 586, float width = 1164) {
        dr.SettleForTest();
        const bool a = dr.RenderForTest(shots + L"\\" + name + L"-96.png", 96, width, height, root), b = dr.RenderForTest(shots + L"\\" + name + L"-192.png", 192, width, height, root);
        Check(a && b, "capture rendered (96 and 192 dpi)");
    };
    BrowserSettings::State st;

    using SettingsUI::View;
    const View sections[] = {View::Main, View::Display, View::Tabs, View::Bookmarks, View::Privacy, View::Containers, View::Passwords, View::Downloads, View::Extensions, View::Performance, View::Hermes, View::Shortcuts};
    for (const auto lang : {I18n::Locale::Fr, I18n::Locale::En}) {
        I18n::SetForProcess(lang); const std::wstring L = lang == I18n::Locale::Fr ? L"fr" : L"en";
        for (const auto [w, h] : {std::pair<float, float>{1164, 586}, {1904, 966}, {744, 446}}) {
            SettingsUI::Drawer dr; Check(dr.Create(hi, owner, root, &st, hooks()), "page created"); dr.SizeForTest(w, h); dr.Show(); dr.SettleForTest();
            const std::wstring size = std::to_wstring(static_cast<int>(w)); int n = 0; bool lines = true, tall = true, inside = true, apart = true, more = true;
            Check(dr.HeadForTest().size() == 12, "head: the twelve sections"); const auto search = dr.SearchForTest();
            for (size_t i = 0; i < dr.HeadForTest().size(); ++i) { const auto b = dr.HeadForTest()[i].box; inside = inside && b.left >= 0 && b.right <= w && !(b.right > search.left && b.top < search.bottom); }
            Check(inside, "head: every section inside the page, beside the search");
            for (const View v : sections) {
                dr.Show(v); dr.SizeForTest(w, h); dr.SettleForTest(); const auto slots = dr.SlotsForTest(); int shown = 0; float bottom = 0;
                for (const auto& s : slots) {
                    if (s.side || s.kind == Kind::Label) continue;
                    const bool row = s.kind != Kind::More && s.kind != Kind::Note && s.kind != Kind::Tiles; shown += row; tall = tall && (!row || s.height >= 44 - .5f); apart = apart && s.top >= bottom - .5f; bottom = s.top + s.height;
                }
                if (shown > 6) { lines = false; std::printf("     %ls %ls: %d lines\n", L.c_str(), SettingsUI::Title(v), shown); }
                if (Hit(slots, SettingsUI::More)) {
                    const size_t before = slots.size(); dr.FocusForTest(SettingsUI::More, true); dr.ActivateForTest(SettingsUI::More, true); dr.SettleForTest(); more = more && dr.SlotsForTest().size() > before && dr.FocusForTest() == SettingsUI::More; dr.ActivateForTest(SettingsUI::More, true); dr.SettleForTest(); more = more && dr.SlotsForTest().size() == before;
                }
                shot(dr, L + L"-" + size + L"-" + std::to_wstring(n++), h, w);
            }
            Check(lines, "at most six lines at first sight"); Check(tall, "every line 44 DIP at least"); Check(apart, "no line over another"); Check(more, "« Plus d'options » unfolds and folds, the focus stays on it");
            dr.Hide(); dr.Dispose();
        }
    }
    I18n::SetForProcess(I18n::Locale::Fr);
    {   // The page: columns, choices, keyboard, « À propos », the default browser, scripts, tasks.
        status = 0; SettingsUI::Drawer dr; dr.Create(hi, owner, root, &st, hooks()); dr.SizeForTest(1164, 586); dr.Show(); dr.SettleForTest(); using SettingsUI::Drawer;
        Check(!Hit(dr.SlotsForTest(), SettingsUI::ClearData) && dr.CurrentViewForTest() == View::Main, "opens on « Général »");
        const auto slots = dr.SlotsForTest(); const auto* make = Hit(slots, SettingsUI::DefaultMake); Check(make && !make->disabled, "« Navigateur par défaut » while Fae is not");
        dr.ActivateForTest(SettingsUI::DefaultMake, false); Check(makeDefault == 1, "it opens Windows' page"); status = 1; dr.RefreshDefaultBrowser(); { const auto now = dr.SlotsForTest(); const auto* s = Hit(now, SettingsUI::DefaultMake); Check(s && s->disabled && s->value == L"Fae", "back from Windows: « Fae », nothing left to do"); }
        status = -1; dr.RefreshDefaultBrowser(); Check(!Hit(dr.SlotsForTest(), SettingsUI::DefaultMake), "a copy Windows does not know: no row");
        dr.ActivateForTest(SettingsUI::AboutVersion, true); Check(opened == 1 && openedByKeyboard == 1, "« À propos de Fae » opens, by the keyboard");
        const auto nodes = dr.AccessibleNodesForTest(); const auto* about = Node(nodes, SettingsUI::AboutVersion); Check(about && about->name == L"À propos de Fae" && about->status == L"Fae 0.3.79", "UIA: its name and the version");
        // The head: one Tab stop, the arrows go round the sections, Entrée opens.
        dr.FocusForTest(SettingsUI::SectionHit(View::Main), true); dr.KeyForTest(VK_RIGHT); Check(dr.FocusForTest() == SettingsUI::SectionHit(View::Display) && dr.CurrentViewForTest() == View::Main, "→ moves to the next section without opening it");
        dr.KeyForTest(VK_RETURN); dr.SettleForTest(); Check(dr.CurrentViewForTest() == View::Display, "Entrée opens it"); dr.KeyForTest(VK_LEFT); dr.KeyForTest(VK_LEFT); Check(dr.FocusForTest() == SettingsUI::SectionHit(View::Main), "← stops at the first");
        const auto order = dr.FocusOrderForTest(); int heads = 0; for (int hit : order) heads += hit >= SettingsUI::SectionHit(View::Main) && hit <= SettingsUI::SectionHit(View::Shortcuts); Check(heads == 1, "the sections are one Tab stop");
        // Onglets: the picture's column beside the settings, one column when the page is narrow; one choice, once.
        dr.Show(View::Tabs); dr.SettleForTest(); Check(OfKind(dr.SlotsForTest(), Kind::Preview) && OfKind(dr.SlotsForTest(), Kind::Timeline), "Onglets: its picture and the line of time");
        dr.SizeForTest(744, 446); Check(!OfKind(dr.SlotsForTest(), Kind::Preview), "a narrow page: one column, no picture"); dr.SizeForTest(1164, 586);
        // Apparence: one « Disposition » for the bars and the tabs' place; no second setting for it in Onglets.
        dr.Show(View::Display); dr.SettleForTest(); const auto option = [](int k) { return SettingsUI::OptionHit(SettingsUI::DirectionHit, k); }; using BrowserSettings::Direction; using BrowserSettings::TabsPosition;
        dr.ActivateForTest(option(2), false); Check(st.tabsPosition == TabsPosition::Side && st.direction == Direction::Classic && positionChanges == 1, "« Disposition »: a click on « Sur le côté » sets it, once"); dr.ActivateForTest(option(2), false); Check(positionChanges == 1, "the chosen one again: nothing changes");
        dr.FocusForTest(option(0), true); for (int i = 0; i < 6; ++i) dr.KeyForTest(VK_RIGHT); Check(dr.FocusForTest() == option(3) && positionChanges == 1, "→ stops at the last option and only moves the focus"); dr.KeyForTest(VK_RETURN); Check(st.tabsPosition == TabsPosition::Compact && st.direction == Direction::Rail, "Entrée chooses « Icônes seules »");
        dr.ActivateForTest(option(1), false); Check(st.tabsPosition == TabsPosition::Top && st.direction == Direction::Frameless, "« Une rangée »: the tabs back at the top"); dr.ActivateForTest(option(0), false); Check(st.tabsPosition == TabsPosition::Top && st.direction == Direction::Classic && SettingsUI::LayoutOf(st) == 0, "« En haut »");
        // Large: the sections, the search and the settings share one centred column.
        dr.SizeForTest(1904, 966); dr.SettleForTest(); Check(SettingsUI::Layout::columnLeft == 374 && SettingsUI::Layout::columnRight == 1530 && SettingsUI::Layout::sideLeft == 374 && SettingsUI::Layout::slotRight == 1530, "1920: one column of 1156, centred"); dr.SizeForTest(1164, 586);
        for (const View v : {View::Main, View::Privacy, View::Passwords, View::Performance}) { dr.Show(v); dr.SettleForTest(); Check(!OfKind(dr.SlotsForTest(), Kind::Preview), "no picture where it would show nothing"); }
        dr.ActivateForTest(SettingsUI::TasksHit, false); Check(tasks == 0 || tasks == 1, "the task manager is asked for"); { dr.Show(View::Performance); const auto now = dr.SlotsForTest(); const auto* s = Hit(now, SettingsUI::TasksHit); Check(s && s->value.find(L"536") != std::wstring::npos && tasks == 1, "Performances: what Fae uses now, its task manager"); }
        dr.Show(View::Extensions); dr.SettleForTest(); Check(Hit(dr.SlotsForTest(), SettingsUI::ScriptRowBase), "Extensions: the user scripts are listed");
        dr.KeyForTest(VK_ESCAPE); Check(left == 1, "Échap on a section: the host closes the tab"); dr.ShowSites(); dr.SettleForTest(); dr.KeyForTest(VK_ESCAPE); dr.SettleForTest(); Check(left == 1 && dr.CurrentViewForTest() == View::Privacy, "Échap on a page: back to its section");
        dr.Hide(); Check(!dr.Visible(), "another tab: hidden"); dr.Show(); Check(dr.CurrentViewForTest() == View::Privacy, "back on the tab: the page where it was"); dr.Forget(); dr.Show(); Check(dr.CurrentViewForTest() == View::Main, "its tab closed: a new one starts on « Général »"); dr.Hide(); dr.Dispose();
    }

    {   // Réglages › Extensions: each row asks for its own icon, a row without one (or disabled) still draws.
        NativeChrome::FilePreview::Service pictures; std::vector<std::wstring> asked; auto h = hooks();
        const std::wstring png = root + L"\\assets\\browser.png";
        h.extensions = [&] { SettingsUI::ExtensionItem a, b, c; a.name = L"Dark Reader"; a.version = L"4.9"; a.icon = png; b.name = L"Sans icône"; c.name = L"Désactivée"; c.enabled = false; c.icon = png; return std::vector<SettingsUI::ExtensionItem>{a, b, c}; };
        h.extensionIcon = [&](const std::wstring& path, HWND to, UINT message) { asked.push_back(path); std::shared_ptr<const FaviconImage> image; for (int i = 0; i < 200 && !image; ++i) { if (const auto look = pictures.Get(path, L"image/png", true, to, message)) image = look->image; if (!image) Sleep(10); } Check(image != nullptr, "the icon file decodes"); return image; };
        SettingsUI::Drawer dr; dr.Create(hi, owner, root, &st, h); dr.Show(View::Extensions); shot(dr, L"fr-extensions-icons");
        Check(!asked.empty() && std::all_of(asked.begin(), asked.end(), [&](const std::wstring& p) { return p == png; }), "Extensions: the icon asked for is the extension's own, none for a row without one");
        dr.Hide(); dr.Dispose();
    }

    {   // 1: « Tout retirer » — removed at once, the sentence in the drawer, « Annuler » in the host's toast.
        status = 1; SettingsUI::Drawer dr; dr.Create(hi, owner, root, &st, hooks()); dr.ShowSites(); dr.SettleForTest();
        Check(dr.SlotsForTest().size() >= 4 && Hit(dr.SlotsForTest(), SettingsUI::SiteBase + 2), "1: three sites listed");
        shot(dr, L"fr-01-before");
        dr.ActivateForTest(SettingsUI::ResetAll, false);
        Check(removedPermissions.size() == 1 && removedPermissions[0].first.empty() && removedPermissions[0].second == 3, "1: « Tout retirer »: removed at once, the host told 3 sites (its toast)");
        Check(dr.RemovalPendingForTest(), "1: « Annuler » stands");
        dr.SettleForTest(); auto slots = dr.SlotsForTest();
        const auto* note = OfKind(slots, Kind::Note);
        Check(note && Joined(*note) == L"Autorisations retirées pour 3 sites." && !Hit(slots, SettingsUI::SiteBase), "1: the drawer says only « Autorisations retirées pour 3 sites. »");
        Check(!InOrder(dr, SettingsUI::ResetAll), "1: « Tout retirer » inactive while the list is empty");
        shot(dr, L"fr-01-after");
        dr.PermissionsUndoEnded(false); dr.SettleForTest(); slots = dr.SlotsForTest(); note = OfKind(slots, Kind::Note);
        Check(!dr.RemovalPendingForTest() && note && Joined(*note) == L"Aucun site n’a demandé d’accès.", "1: 10 s later: the normal empty state");
        shot(dr, L"fr-01-empty");
        dr.Hide(); dr.Dispose();
    }
    {   // 1: one site — back to the list of 2 with the sentence above it.
        using namespace BrowserSettings;
        sites = {{L"https://meet.google.com", {{Permission::Camera, PermissionState::Allow}}}, {L"https://maps.example.com", {{Permission::Location, PermissionState::Allow}}}, {L"https://news.example.com", {{Permission::Notifications, PermissionState::Block}}}};
        removedPermissions.clear();
        SettingsUI::Drawer dr; dr.Create(hi, owner, root, &st, hooks()); dr.ShowSites(); dr.SettleForTest();
        dr.ActivateForTest(SettingsUI::SiteBase, false); dr.SettleForTest();
        dr.ActivateForTest(SettingsUI::ResetSite, false); dr.SettleForTest();
        Check(removedPermissions.size() == 1 && removedPermissions[0].first == L"https://meet.google.com" && removedPermissions[0].second == 1, "1: « Retirer les autorisations »: that site, at once");
        const auto slots = dr.SlotsForTest(); const auto* note = OfKind(slots, Kind::Note);
        Check(dr.CurrentViewForTest() == SettingsUI::View::Sites && note && Joined(*note) == L"Autorisations retirées pour meet.google.com." && Hit(slots, SettingsUI::SiteBase + 1) && !Hit(slots, SettingsUI::SiteBase + 2),
              "1: back on the list of 2 sites, the sentence above it");
        shot(dr, L"fr-01-one-site");
        const int before = loads; dr.PermissionsUndoEnded(true); Check(loads == before + 1 && !dr.RemovalPendingForTest(), "1: « Annuler »: the list read again (the rows come back)");
        dr.Hide(); dr.Dispose();
    }
    {   // 1: the page of the removed site keeps reading THAT site while it slides away (first, middle, last), even interrupted.
        using namespace BrowserSettings;
        const std::vector<Site> three = {{L"https://meet.google.com", {{Permission::Camera, PermissionState::Allow}}}, {L"https://maps.example.com", {{Permission::Location, PermissionState::Allow}}}, {L"https://news.example.com", {{Permission::Notifications, PermissionState::Block}}}};
        const wchar_t* hosts[] = {L"meet.google.com", L"maps.example.com", L"news.example.com"};
        const wchar_t* names[] = {L"Caméra", L"Position", L"Notifications"};
        for (int i = 0; i < 3; ++i) {
            sites = three; removedPermissions.clear();
            SettingsUI::Drawer dr; dr.Create(hi, owner, root, &st, hooks()); dr.ShowSites(); dr.SettleForTest();
            dr.ActivateForTest(SettingsUI::SiteBase + i, false); dr.SettleForTest();
            dr.ActivateForTest(SettingsUI::ResetSite, false);   // no settle: mid-slide
            const auto page = dr.SitePageSlotsForTest(); const auto* perm = Hit(page, SettingsUI::PermissionBase);
            std::printf("     site %d leaving: title %ls, row %ls, page moving %d\n", i, dr.SitePageTitleForTest().c_str(), perm ? perm->text.c_str() : L"none", dr.PageMovingForTest(Motion::Now()) ? 1 : 0);
            Check(dr.CurrentViewForTest() == SettingsUI::View::Sites && dr.SitePageTitleForTest() == hosts[i] && perm && perm->text == names[i] && !Hit(page, SettingsUI::PermissionBase + 1),
                  i == 0 ? "1: mid-slide, the first site's page still reads that site" : i == 1 ? "1: mid-slide, the middle site's page still reads that site" : "1: mid-slide, the last site's page still reads that site (never empty)");
            Check(!Hit(dr.SlotsForTest(), SettingsUI::SiteBase + 2), "1: the list underneath has already lost it");
            if (i == 1) {   // interrupted: another site opened mid-slide reads its own name at once
                dr.ActivateForTest(SettingsUI::SiteBase, false);
                Check(dr.SitePageTitleForTest() == hosts[0], "1: interrupted by opening another site: that page reads the new site");
            }
            dr.SettleForTest(); dr.Hide(); dr.Dispose();
        }
    }

    {   // Conteneurs: the list, one container's page, each row asking the host for its own action.
        using namespace SettingsUI; Drawer dr; dr.Create(hi, owner, root, &st, hooks()); dr.SizeForTest(1164, 586); dr.Show(View::Containers); dr.SettleForTest();
        { const auto l = dr.SlotsForTest(); const auto* a = ::Hit(l, ContainerRowBase); Check(a && a->text == L"Perso" && ::Hit(l, ContainerRowBase + 1) && ::Hit(l, ContainerAdd), "containers: listed, with « Nouveau conteneur »"); }
        Check(Node(dr.AccessibleNodesForTest(), ContainerRowBase + 1) != nullptr, "containers: UIA reads the rows");
        dr.ActivateForTest(ContainerAdd, true); Check(jarAsked.size() == 1 && jarAsked[0] == std::make_pair(0, static_cast<int>(ContainerCreate)), "containers: create");
        dr.ActivateForTest(ContainerRowBase + 1, true); dr.SettleForTest(); Check(dr.CurrentViewForTest() == View::Container, "containers: a row opens its page");
        for (int hit : {ContainerNameHit, ContainerColourHit, ContainerClear}) dr.ActivateForTest(hit, true);
        Check(jarAsked.size() == 4 && jarAsked[1] == std::make_pair(2, static_cast<int>(ContainerRename)) && jarAsked[2] == std::make_pair(2, static_cast<int>(ContainerRecolour)) && jarAsked[3] == std::make_pair(2, static_cast<int>(ContainerWipe)), "containers: rename, colour, clear");
        dr.ActivateForTest(ContainerDelete, true); dr.SettleForTest();
        Check(jarAsked.back() == std::make_pair(2, static_cast<int>(ContainerRemove)) && dr.CurrentViewForTest() == View::Containers && !::Hit(dr.SlotsForTest(), ContainerRowBase + 1), "containers: deleted, back to the list");
        dr.Hide(); dr.Dispose(); jars.push_back({2, L"Travail", L"Rouge", 0xff5555});
    }
    for (const auto lang : {I18n::Locale::Fr, I18n::Locale::En}) {   // 3: Mots de passe › « Adresses e‑mail »
        I18n::SetForProcess(lang); const std::wstring L = lang == I18n::Locale::Fr ? L"fr" : L"en"; const bool fr = lang == I18n::Locale::Fr;
        emails = {L"van@atelier-lumen.example", L"valerian.m@example.com", L"contact@atelier-lumen.example", L"v.martin@studio-nord.example"}; removedEmails.clear();
        st.autofill = true; status = 1;
        SettingsUI::Drawer dr; dr.Create(hi, owner, root, &st, hooks()); dr.Show(SettingsUI::View::Passwords); dr.SettleForTest();
        const auto listed = dr.SlotsForTest(); const auto* row = Hit(listed, SettingsUI::EmailsHit);
        Check(row && row->kind == Kind::Nav && row->value == L"4", "3: Mots de passe lists « Adresses e‑mail · 4 › »");
        shot(dr, L + L"-03-privacy");
        dr.ActivateForTest(SettingsUI::EmailsHit, false); dr.SettleForTest();
        auto slots = dr.SlotsForTest();
        Check(dr.CurrentViewForTest() == SettingsUI::View::Emails && dr.DepthForTest() == 1, "3: the row opens the sub-view (Retour: Mots de passe)");
        int rows = 0; for (const auto& s : slots) rows += s.kind == Kind::EmailRow && s.hit ? 1 : 0;
        const auto* first = Hit(slots, SettingsUI::EmailBase);
        Check(rows == 4 && first && first->text == L"van@atelier-lumen.example" && std::abs(first->height - 44) < .01f, "3: four 44 DIP rows, in the host's order (most recent first)");
        const auto* count = OfKind(slots, Kind::Label); Check(count && count->text == (fr ? L"4 adresses" : L"4 addresses"), "3: « 4 adresses »");
        const auto nodes = dr.AccessibleNodesForTest(); const auto* n = Node(nodes, SettingsUI::EmailBase);
        Check(n && n->name == L"van@atelier-lumen.example" && n->help == (fr ? L"adresse, 1 sur 4, Suppr pour retirer" : L"address, 1 of 4, press Delete to remove"), "3: read « adresse, 1 sur 4, Suppr pour retirer »");
        const auto x = SettingsUI::Layout::EmailRemoveBox(first->top);
        Check(dr.HitForTest((x.left + x.right) / 2, (x.top + x.bottom) / 2) == SettingsUI::EmailRemoveBase, "3: the ✕ answers the pointer");
        dr.HoverForTest(SettingsUI::EmailRemoveBase); shot(dr, L + L"-03-hover");
        const auto tip = dr.TipForTest(SettingsUI::EmailRemoveBase); Check(tip.second == (fr ? L"Retirer" : L"Remove"), "3: the ✕'s tip « Retirer »");
        dr.HoverForTest(0);
        dr.FocusForTest(SettingsUI::EmailBase, true); dr.KeyForTest(VK_DELETE);
        Check(removedEmails.size() == 1 && removedEmails[0] == std::vector<std::wstring>{L"van@atelier-lumen.example"}, "3: Suppr removes that address at once (the host keeps the copy)");
        Check(dr.FocusForTest() == SettingsUI::EmailBase, "3: the focus moves to the next address");
        { const int f = toastFocus; dr.KeyForTest(VK_F6); Check(toastFocus == f + 1, "3: F6 goes to the e-mail notice (« Annuler »), as for the permissions"); }
        Check(dr.AnnouncedForTest() == (fr ? L"Adresse retirée. Ctrl+Z pour annuler." : L"Address removed. Press Ctrl+Z to undo."), "3: removing says Ctrl+Z once, in the drawer's words (the notice stays silent)");
        {   // the search finds « Adresses e‑mail » (normal or no-break hyphen), only where the row is shown
            auto found = [](const std::wstring& q, bool shown) { return Finds(q, SettingsUI::EmailsHit, true, false, shown); };
            Check(found(L"e-mail", true) && found(L"e\u2011mail", true) && found(fr ? L"adresses" : L"email", true) && found(L"courriel", true) == fr, "3: search: « Adresses e‑mail » found, typed with a normal or a no-break hyphen");
            Check(!found(L"e-mail", false), "3: search: no row (private window), no result");
        }
        dr.SettleForTest(); rows = 0; for (const auto& s : dr.SlotsForTest()) rows += s.kind == Kind::EmailRow && s.hit ? 1 : 0;
        Check(rows == 3, "3: three addresses left");
        shot(dr, L + L"-03-after-remove");
        st.autofill = false; dr.Changed(); dr.SettleForTest();
        const auto offSlots = dr.SlotsForTest(); const auto* off = OfKind(offSlots, Kind::Note); int kept = 0; for (const auto& s : offSlots) kept += s.kind == Kind::EmailRow && s.hit ? 1 : 0;
        if (off) std::printf("     off note: %ls\n", Joined(*off).c_str()); else std::printf("     off note: none (view %d)\n", static_cast<int>(dr.CurrentViewForTest()));
        const auto* firstRow = Hit(offSlots, SettingsUI::EmailBase);
        Check(off && firstRow && off->top < firstRow->top && Joined(*off).find(fr ? L"La saisie automatique est éteinte" : L"Autofill is off") == 0 && kept == 3, "3: switch off: the note above the list, the list stays");
        shot(dr, L + L"-03-switch-off");
        st.autofill = true; dr.Changed();
        dr.ActivateForTest(SettingsUI::EmailsResetAll, false); dr.SettleForTest();
        Check(removedEmails.size() == 2 && removedEmails[1].size() == 3, "3: « Tout retirer »: all three at once");
        slots = dr.SlotsForTest(); bool empty = false; for (const auto& s : slots) empty = empty || (s.kind == Kind::EmailRow && s.text == TR(settings_emails_empty));
        Check(empty && !InOrder(dr, SettingsUI::EmailsResetAll), "3: empty: « Aucune adresse retenue », « Tout retirer » inactive");
        shot(dr, L + L"-03-empty");
        dr.Hide(); dr.Dispose();
    }
    {   // 3: a private window (no hook): no row, nothing kept.
        I18n::SetForProcess(I18n::Locale::Fr);
        auto h = hooks(); h.emails = nullptr; h.removeEmails = nullptr; h.undoEmails = nullptr;
        SettingsUI::Drawer dr; dr.Create(hi, owner, root, &st, h); dr.Show(SettingsUI::View::Passwords); dr.SettleForTest();
        Check(!Hit(dr.SlotsForTest(), SettingsUI::EmailsHit), "3: no hook (private window): no « Adresses e‑mail » row");
        dr.Hide(); dr.Dispose();
    }
    for (const auto lang : {I18n::Locale::Fr, I18n::Locale::En}) {   // 3 (Designer 17/12): the e-mail file unusable — damaged, newer
        I18n::SetForProcess(lang); const std::wstring L = lang == I18n::Locale::Fr ? L"fr" : L"en"; const bool fr = lang == I18n::Locale::Fr;
        for (int trouble = 1; trouble <= 2; ++trouble) {
            int started = 0; const std::wstring tip = trouble == 1 ? L"form-entries \u00B7 code 1 (damaged)" : L"form-entries \u00B7 code 2 (version 2)";
            auto h = hooks(); h.emails = [&](std::vector<std::wstring>& out) { out.clear(); return started > 0; };   // after the new start: a readable empty list
            h.emailsTrouble = [&](std::wstring& t) { t = tip; return started ? 0 : trouble; };
            h.emailsStartEmpty = [&] { ++started; };
            st.autofill = true;
            SettingsUI::Drawer dr; dr.Create(hi, owner, root, &st, h); dr.Show(SettingsUI::View::Passwords); dr.SettleForTest();
            const auto* row = Hit(dr.SlotsForTest(), SettingsUI::EmailsHit);
            Check(row && row->value == (fr ? L"Illisible" : L"Can\u2019t be read"), "3: unusable file: the row stays, « Illisible » in place of the count");
            if (trouble == 1) shot(dr, L + L"-03-privacy-unreadable");
            dr.ActivateForTest(SettingsUI::EmailsHit, false); dr.SettleForTest();
            const auto slots = dr.SlotsForTest(); const SettingsUI::Slot* title = nullptr; const SettingsUI::Slot* note = nullptr;
            for (const auto& s : slots) { if (s.kind == Kind::EmailRow && s.tall) title = &s; if (s.kind == Kind::Note && s.index == SettingsUI::EmailsTroubleTip) note = &s; }
            const auto* b = Hit(slots, SettingsUI::EmailsStartEmpty);
            const std::wstring wantTitle = trouble == 1 ? (fr ? L"Les adresses retenues sont illisibles" : L"Saved addresses can\u2019t be read") : (fr ? L"Ces adresses viennent d\u2019une version plus récente de Fae" : L"These addresses come from a newer version of Fae");
            std::printf("     %ls trouble %d: title %zu line(s), note %zu line(s), button %ls\n", L.c_str(), trouble, title ? title->lines.size() : 0, note ? note->lines.size() : 0, b ? b->text.c_str() : L"none");
            Check(title && title->text == wantTitle && !title->lines.empty() && title->lines.size() <= 2, trouble == 1 ? "3: damaged: « Les adresses retenues sont illisibles », fits in 2 lines" : "3: newer: « Ces adresses viennent d’une version plus récente de Fae », fits in 2 lines");
            Check(note && title && note->lines.size() <= 3 && note->top > title->top, "3: its sentence under the title, at most 3 lines");
            Check(trouble == 1 ? b && note && b->kind == Kind::Button && b->top > note->top && InOrder(dr, SettingsUI::EmailsStartEmpty) : !b, trouble == 1 ? "3: damaged: the neutral button « Repartir d’une liste vide »" : "3: newer: nothing that erases");
            Check(!InOrder(dr, SettingsUI::EmailsResetAll), "3: « Tout retirer » inactive");
            Check(dr.TipForTest(SettingsUI::EmailsTroubleTip).second == tip, "3: the raw detail (file name, code) in the sentence's tooltip only");
            bool raw = false; for (const auto& s : slots) raw = raw || s.text.find(L"form-entries") != std::wstring::npos || Joined(s).find(L"code") != std::wstring::npos; Check(!raw, "3: no file name or code in the text");
            shot(dr, L + (trouble == 1 ? L"-03-damaged" : L"-03-newer"));
            if (trouble == 1) {
                dr.ActivateForTest(SettingsUI::EmailsStartEmpty, false); dr.SettleForTest();
                bool emptyState = false; for (const auto& s : dr.SlotsForTest()) emptyState = emptyState || (s.kind == Kind::EmailRow && s.text == TR(settings_emails_empty));
                Check(started == 1 && emptyState, "3: « Repartir d’une liste vide »: the host asked once, then the empty state");
            }
            dr.Hide(); dr.Dispose();
        }
    }
    I18n::SetForProcess(I18n::Locale::Fr);
    DestroyWindow(owner);
    std::printf("%s Réglages: %d checks, %d failed\n", failures ? "FAIL" : "PASS", checks, failures);
    CoUninitialize();
    return failures ? 1 : 0;
}
