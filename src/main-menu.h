// Fae's main menu: what the logo opens in the top bar, under the bookmarks. What plays or downloads now, the
// page (find, print, feather mode, zoom), six doors, then the profiles and the tools. The side layouts have no logo: their
// column keeps its profile and settings buttons. Included by src/main.cpp after everything it calls.
#pragma once
namespace MainMenu{
enum Id{Find=1,Print,Plume,Zoom,NewWindow,Private,Settings,Favorites,Passwords,HermesSpace,Profiles_,PlumeButton,Tab=100,Mute=300,Download=500};
constexpr size_t mediaLimit=3;
// The sites heard, then the downloads under way: real ones only, `mediaLimit` at most (the rest is one click away in
// their panels).
std::vector<CM::Item> Now(std::vector<AU::Row>& rows){
    std::vector<CM::Item> out;rows=AudioRows(NativeChrome::Motion::Now());
    for(size_t i=0;i<rows.size()&&out.size()<mediaLimit;++i){const auto& r=rows[i];if(r.kind==AU::Kind::Silent)continue;
        const auto t=r.tab>=0&&r.tab<(int)pages.size()?pages[r.tab]:nullptr;std::wstring title=r.title;if(title.empty()&&t)title=t->title;
        CM::Item m=CM::Command(Tab+(int)i,NativeUI::EscapeMenuText(title.empty()?r.site:title));m.shape=CM::Shape::Media;m.second=r.artist.empty()?r.site:r.artist;m.image=AudioArtwork(r.artwork);
        m.icons={t&&t->favicon.image?t->favicon.image:SiteIcon(r.site)};m.alt=Mute+(int)i;m.altIcon=r.muted||!r.percent?L"muet":L"son";m.help=r.site;out.push_back(m);}
    for(size_t i=0;i<downloads.size()&&out.size()<mediaLimit;++i){const auto& d=downloads[i];const bool paused=d.state==DL::State::Paused;if(!paused&&(d.state!=DL::State::InProgress||d.held))continue;
        CM::Item m=CM::Command(Download+(int)i,NativeUI::EscapeMenuText(DL::FileName(d.path)));m.shape=CM::Shape::Media;m.icon=L"tele";
        if(d.total>0){m.progress=(float)std::min(1.0,(double)d.received/(double)d.total);m.second=TRF(zoom_pill,std::to_wstring((int)(m.progress*100)));}else m.second=DL::Bytes(d.received,0);
        const auto left=(d.endTime-NativeChrome::DownloadsUI::UnixNowMs())/1000;if(paused)m.second+=L", "+std::wstring(TR(audio_status_paused));else if(d.endTime&&left>0)m.second=TRF(menu_time_left,m.second,DL::Remaining(left));
        out.push_back(m);}
    return out;
}
std::vector<CM::Item> Items(std::vector<AU::Row>& rows){
    const auto t=Active();const bool page=t&&WebPage(t);std::vector<CM::Item> v=Now(rows);if(!v.empty())v.insert(v.begin(),CM::Section(TR(menu_now)));
    v.push_back(CM::Section(TR(menu_this_page)));
    auto find=CM::Cell(Find,TR(menu_find),L"loupe",3),print=CM::Cell(Print,TR(menu_print),L"imprimer",3),plume=CM::Cell(Plume,TR(settings_plume),L"plume",3);find.enabled=print.enabled=page;plume.checked=settings.plume;
    find.help=L"Ctrl+F";print.help=L"Ctrl+P";plume.help=TR(key_ctrl_shift_p);v.insert(v.end(),{find,print,plume});
    if(page){CM::Item z=CM::Command(Zoom,TR(menu_zoom));z.shape=CM::Shape::Step;z.step=[](int dir){return StepSiteZoom(dir);};z.value=TRF(zoom_pill,std::to_wstring(SiteZoom::Percent(t->zoomApplied>0?t->zoomApplied:DefaultZoom())));z.help=TR(menu_zoom_help);v.push_back(z);}
    v.push_back(CM::Separator());
    auto window=CM::Cell(NewWindow,TR(menu_new_window),L"fenetre",3,true);window.enabled=profilesEnabled&&!privateWindow;
    v.insert(v.end(),{window,CM::Cell(Private,TR(a11y_private_window),L"prive",3,true),CM::Cell(Settings,TR(chrome_tip_settings),L"reg",3,true),
        CM::Cell(Favorites,TR(bookmarks_title),L"signet",3,true),CM::Cell(Passwords,TR(settings_passwords),L"cle",3,true),CM::Cell(HermesSpace,L"Hermès" /* i18n-exempt: a name */,L"hermes",3,true)});
    v.push_back(CM::Separator());
    v.push_back(CM::With(CM::Command(Profiles_,privateWindow?TR(a11y_private_window):TR(menu_profiles),TR(key_ctrl_shift_m)),privateWindow?L"prive":L"profil"));
    CM::Item tools=CM::With(CM::Command(0,TR(menu_tools)),L"cote");tools.children=GearToolsItems();
    tools.children.push_back(CM::Separator());tools.children.push_back(CM::Command(PlumeButton,TR(plume_show_button),L"",true,settings.plumeButton));v.push_back(tools);
    return v;
}
void Open(bool keyboard){
    if(contextMenu.Open())return;
    FocusAnchor(L"main menu");   // i18n-exempt: log tag
    HideSuggestions();ChromeTipHide();chrome.menuOpen=true;InvalidateChrome();UpdateWindow(window);
    std::vector<AU::Row> rows;const auto items=Items(rows);RECT anchor=ChromePx(D2D1::RectF(NativeChrome::Design::Page::inset,0,NativeChrome::Design::TabStrip::left,chrome.ContentTop()));MapWindowPoints(window,nullptr,(POINT*)&anchor,2);
    const int chosen=menuChoiceForTest?menuChoiceForTest(items):(contextMenu.attach=!chrome.sidebar,contextMenu.Track(items,{anchor.left,anchor.bottom},&anchor,keyboard,motion.ReducedMotion()));
    chrome.menuOpen=false;InvalidateChrome();keyboardModality=keyboard||(chosen&&contextMenu.LastChoiceKeyboard());
    if(chosen>=Download&&chosen<Download+(int)downloads.size()){ShowDownloads();return;}
    if(chosen>=Mute&&chosen<Mute+(int)rows.size()){const auto& r=rows[chosen-Mute];AudioVolumeChanged(r.site,r.percent?0:AU::DefaultPercent,true);return;}
    if(chosen>=Tab&&chosen<Tab+(int)rows.size()){if(const int i=rows[chosen-Tab].tab;i>=0&&i<(int)pages.size())Select(i);return;}
    switch(chosen){
    case Find:Command(FindPage);break;case Print:Command(PrintActive);break;case Plume:PlumeToggle();break;case PlumeButton:PlumeButtonShown(!settings.plumeButton);break;
    case NewWindow:OpenProfileInNewWindow(profileId);break;case Private:OpenPrivateWindow();break;case Settings:Command('S');break;
    case Favorites:ShowBookmarksDrawer(keyboardModality);break;case Passwords:ShowVaultManager(keyboardModality);break;
    case HermesSpace:if(Hermes::spaces.empty())ShowSettingsAt(NativeChrome::SettingsUI::View::Hermes);else HermesPillClick();break;
    case Profiles_:ProfileMenuOpen(keyboardModality);break;
    case 0:if(keyboard){keyboardFocus=900;SetFocus(window);InvalidateChrome();}break;
    default:RunTool(chosen);break;
    }
}
}
void MainMenuOpen(bool keyboard){MainMenu::Open(keyboard);}
