// One field for everything, in the window: what src/omni.h ranks (this window's tabs, the bookmarks, the actions below)
// and what a chosen row does. Included by src/main.cpp after everything it calls.
#pragma once
namespace OmniActions {
enum Id { NewWindow = 0x21000, Vault, Section = 0x21100 };   // the others are Command()'s own ids; Section + a settings section
std::vector<Omni::Action> All() {
    using V = NativeChrome::SettingsUI::View; const auto t = Active(); const bool page = t && WebPage(t); std::vector<Omni::Action> v;
    auto add = [&](int id, std::wstring label, const wchar_t* icon, std::wstring keys = L"", std::wstring words = L"") { v.push_back({id, std::move(label), icon, std::move(keys), std::move(words)}); };
    if (page) {
        add(PrintActive, TR(shortcut_print), L"imprimer", L"Ctrl+P", TR(omni_words_print));
        add(FindPage, TR(find_title), L"loupe", L"Ctrl+F");
        add(CapturePageCommand, TR(cmd_capture_page), L"image", TR(key_ctrl_shift_s), TR(omni_words_capture));
        add('K', TR(a11y_add_bookmark), L"etoile", L"Ctrl+D");
        add(ToolReader, TR(tools_reader), L"livre", L"", TR(omni_words_reader));
        add(ToolTranslate, t->translation.on ? TR(translate_undo) : TR(translate_page), L"texte");
        add(ToolDark, TR(tools_dark), L"appa", L"", TR(omni_words_dark));
        add(ToolPip, TR(tools_pip), L"fenetre", L"", TR(omni_words_pip));
        add(DuplicateTabCommand, TR(cmd_duplicate_tab), L"copier", TR(key_ctrl_shift_k));
        add(ToolSiteData, TR(site_data_clear), L"corbeille", L"", L"cookies" /* i18n-exempt: same word */);
    }
    add('S', TR(settings_title), L"reg", L"", TR(omni_words_settings));
    add('Y', TR(history_title), L"histo", L"Ctrl+H");
    add('D', TR(downloads_title), L"tele", L"Ctrl+J");
    add(BookmarksDrawerCommand, TR(bookmarks_title), L"signet", TR(key_ctrl_shift_o), TR(omni_words_bookmarks));
    add(Vault, TR(settings_passwords), L"cle", L"", TR(omni_words_passwords));
    add(NativeChrome::ExtensionsMenuId, TR(extensions_title), L"ext");
    if (!closedTabs.empty()) add('U', TR(cmd_reopen_tab), L"annuler", TR(key_ctrl_shift_t));
    add('T', TR(tab_new), L"plus", L"Ctrl+T");
    if (profilesEnabled && !privateWindow) add(NewWindow, TR(menu_new_window), L"fenetre");
    add('P', TR(a11y_new_private_window), L"prive", TR(key_ctrl_shift_n), TR(omni_words_private));
    add(NativeChrome::PlumeButtonId, TR(settings_plume), L"plume", TR(key_ctrl_shift_p));
    add(FocusModeCommand, TR(focus_mode_title), L"ecran");
    add(FullscreenCommand, TR(fullscreen_title), L"plein", L"F11");
    add(ToolTasks, TR(tools_tasks), L"vitesse", TR(key_shift_escape), TR(omni_words_tasks));
    if (!privateWindow) add(ToolBackupNow, TR(backup_now), L"ranger");
    add(ShortcutsCommand, TR(shortcuts_title), L"clavier", L"Ctrl+/");
    auto section = [&](V view, const wchar_t* name, const wchar_t* icon, std::wstring words = L"") { add(Section + static_cast<int>(view), TRF(omni_settings_section, name), icon, L"", std::move(words)); };
    section(V::Display, TR(settings_display), L"appa", TR(omni_words_look)); section(V::Tabs, TR(settings_tabs), L"onglet");
    section(V::Privacy, TR(settings_privacy), L"bouclier", TR(search_kw_clear_data)); section(V::Downloads, TR(settings_downloads), L"tele");
    section(V::Performance, TR(settings_performance), L"vitesse"); section(V::Hermes, TR(settings_hermes), L"hermes");
    return v;
}
void Run(int id) {
    if (id >= Section) { ShowSettingsAt(static_cast<NativeChrome::SettingsUI::View>(id - Section)); return; }
    switch (id) {
    case NewWindow: OpenProfileInNewWindow(profileId); break;
    case Vault: ShowVaultManager(keyboardModality); break;
    default: Command(id);
    }
    // What only changes the page or the window gives the keyboard back to the page.
    for (int stays : std::initializer_list<int>{PrintActive, CapturePageCommand, ToolReader, ToolTranslate, ToolDark, ToolPip, NativeChrome::PlumeButtonId, FocusModeCommand, FullscreenCommand, ToolBackupNow}) if (id == stays && GetFocus() == window) { FocusPage(); break; }
}
}
AddressBar::Suggestions OmniSuggest(const std::wstring& typed, bool inlineAllowed) {
    auto data = AddressBar::Suggest(typed, history, inlineAllowed, &popularSites);
    if (!settings.searchSuggestions || data.rows.empty()) return data;   // the list stays closed
    std::vector<Omni::Tab> tabs;
    for (int i = 0; i < OwnCount(); ++i) if (const auto& t = pages[i]; i != current && !t->closed && !t->home && !t->settingsPage && !t->uri.empty()) tabs.push_back({t->serial, t->title, t->uri, t->usedAt});
    Omni::Add(data, typed, tabs, [](auto&& add) {
        for (BM::Id root : {BM::BarRoot, BM::OtherRoot}) for (BM::Id id : bookmarks.Subtree(root)) if (const auto* n = bookmarks.Find(id); n && n->kind == BM::Kind::Link && !BM::IsSeparator(*n)) add(n->title, n->url);
    }, OmniActions::All());
    return data;
}
// A tab or an action was chosen; the field is closed already.
void OmniRun(const AddressBar::Suggestion& row) {
    if (row.kind == AddressBar::Kind::Action) { OmniActions::Run(row.action); return; }
    const auto to = TabBySerial(row.tab); const int index = to && !to->closed ? TabIndexOf(to) : -1;
    if (index < 0 || index >= OwnCount()) { Navigate(Active(), row.url); FocusPage(); return; }   // closed meanwhile
    const auto from = Active(); Select(index);
    // The new tab opened only to find the other one goes, as in Chrome: never one that has been somewhere.
    if (!from || from == to || !from->home || from->pinned || from->group || from->label || from->closed) return;
    BOOL back = FALSE; if (!from->view.p || FAILED(from->view->get_CanGoBack(&back)) || back) return;
    if (const int blank = TabIndexOf(from); blank >= 0) CloseAt(blank);
}
// The home page's own search field (assets/home/extras.js): the page keeps the keyboard and says what is typed and where
// its field is; the list is the address field's, hung under it. Only a home document of this process gets here (HomeExtras::Gate).
bool OmniHomeMessage(const std::shared_ptr<Tab>& t, const std::wstring& payload) {
    const bool ours = omniHome.serial && omniHome.serial == t->serial;
    if (payload == L"unlist") { if (ours) HideSuggestions(); return true; }
    if (payload == L"move:1" || payload == L"move:-1") {
        if (ours && suggestions.Visible()) { const int n = static_cast<int>(suggestions.Data().rows.size()); suggestions.SetActive((suggestions.Active() + (payload == L"move:1" ? 1 : n - 1)) % n); AnnounceSuggestion(); }
        return true;
    }
    if (payload.rfind(L"list:", 0) != 0) return false;
    int l = 0, top = 0, r = 0, b = 0, used = 0;
    if (swscanf(payload.c_str(), L"list:%d,%d,%d,%d:%n", &l, &top, &r, &b, &used) != 4 || !used || payload.size() > 2400) return true;
    if (t != Active() || editing || halted || !t->controller.p || r <= l || b <= top) return true;
    RECT bounds{}; HWND parent = nullptr; if (FAILED(t->controller->get_Bounds(&bounds)) || FAILED(t->controller->get_ParentWindow(&parent)) || !parent) return true;
    RECT field{bounds.left + l, bounds.top + top, bounds.left + r, bounds.top + b}, inside{}; if (!IntersectRect(&inside, &field, &bounds)) return true;
    MapWindowPoints(parent, nullptr, reinterpret_cast<POINT*>(&inside), 2);
    addressTyped = payload.substr(used); auto data = OmniSuggest(addressTyped, false);
    if (data.rows.empty()) { HideSuggestions(); return true; }
    omniHome = {t->serial, inside}; PlaceSuggestions(std::move(data), 0); AnnounceSuggestion(); return true;
}
