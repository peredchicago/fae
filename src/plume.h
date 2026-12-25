#pragma once
// « Mode Plume »: Fae in the least memory, a preset of Réglages › Performances
// (settings.plume, per profile). Included once by main.cpp, after src/tab-memory.h.
//  1. Few live tabs: a tab left is unloaded at once, except the last ones (src/tab-memory.h, shared with the other
//     presets). Under Plume it also leaves a low-definition picture (when left with the pointer), drawn while it reloads.
//  2. A restored session starts only the tab on screen (createUnloaded in RestoreSession).
//  3. Leaner engine arguments (EngineArgumentsFor): applied when the profile's engine next starts, hence « Redémarrer
//     Fae » in the toast.
//  4. The ad blocker's extra lists (PlumeAdBlock).
// Logs name tabs by serial, never by address.

// A restored tab that does not start: its title from the history (else its readable address), its remembered site icon.
void PlumeRestoredLook(const std::shared_ptr<Tab>& t){
    if(!t||t->uri.empty())return;
    if(t->title.empty()||t->title==TR(tab_new)){for(const auto& v:history.Items())if(v.url==t->uri&&!v.title.empty()){t->title=v.title;break;}}
    if(t->title.empty()||t->title==TR(tab_new))t->title=AddressBar::MatchText(t->uri);
    if(!t->favicon.image)if(auto icon=SiteIcon(AddressBar::SiteOf(t->uri)))t->favicon.image=icon;
}

// The picture of the page, drawn while the tab reloads: PrintWindow (PW_RENDERFULLCONTENT) of the tab's WebView host window,
// 640 px wide at most. A hidden page draws nothing more, so it has to be taken before the switch; taken by the switch itself
// it held every change of tab (26 ms at rest, up to 890 with the GPU busy), for a picture most of them never use. Mission
// 20: taken off the UI thread, as the pointer reaches another tab. A switch from the keyboard has none: the page area
// waits plain, as with the other presets.
HWND PageHostWindow(Tab& t);
constexpr size_t PlumePictures=4;   // about 1 MB each: only the tabs left last keep theirs
constexpr ULONGLONG PlumePictureFreshMs=1000,PlumePictureStaleMs=5000;   // not taken again before; too old to show once the tab is left
struct PlumePicture{unsigned serial=0;std::uint64_t navStamp=0;std::shared_ptr<NativeChrome::FaviconImage> image;};
std::mutex plumePictureLock;std::vector<PlumePicture> plumePictures;bool plumePictureBusy=false;   // the results; one at a time (UI thread)
// Any thread. Null: no picture, or the page left the screen meanwhile.
std::shared_ptr<NativeChrome::FaviconImage> PlumeTakePicture(HWND host){
    RECT r{};GetClientRect(host,&r);const int w=r.right,h=r.bottom;if(w<=0||h<=0||(long long)w*h>3840LL*2160)return nullptr;
    const int sw=std::min(w,640),sh=std::max(1,(int)((long long)h*sw/w));
    HDC screen=GetDC(nullptr),full=CreateCompatibleDC(screen),reduced=CreateCompatibleDC(screen);
    auto dib=[&](int dw,int dh,void** bits){BITMAPINFO bi{};bi.bmiHeader.biSize=sizeof(bi.bmiHeader);bi.bmiHeader.biWidth=dw;bi.bmiHeader.biHeight=-dh;bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;return CreateDIBSection(screen,&bi,DIB_RGB_COLORS,bits,nullptr,0);};
    void *a=nullptr,*b=nullptr;HBITMAP page=dib(w,h,&a),out=dib(sw,sh,&b);std::shared_ptr<NativeChrome::FaviconImage> image;
    if(page&&out){
        HGDIOBJ oldPage=SelectObject(full,page),oldOut=SelectObject(reduced,out);
        if(PrintWindow(host,full,2 /* PW_RENDERFULLCONTENT */)&&IsWindowVisible(host)){
            SetStretchBltMode(reduced,HALFTONE);SetBrushOrgEx(reduced,0,0,nullptr);
            if(StretchBlt(reduced,0,0,sw,sh,full,0,0,w,h,SRCCOPY)){GdiFlush();
                image=std::make_shared<NativeChrome::FaviconImage>();image->width=(UINT)sw;image->height=(UINT)sh;image->stride=(UINT)sw*4;image->pixels.resize((size_t)image->stride*sh);
                memcpy(image->pixels.data(),b,image->pixels.size());for(size_t k=3;k<image->pixels.size();k+=4)image->pixels[k]=0xFF;}}   // opaque: the page's own pixels
        SelectObject(full,oldPage);SelectObject(reduced,oldOut);}
    if(page)DeleteObject(page);if(out)DeleteObject(out);DeleteDC(full);DeleteDC(reduced);ReleaseDC(nullptr,screen);return image;
}
// The pointer reached a tab that is not the one on screen.
void PlumeAim(){
    auto t=Active();if(!settings.plume||plumePictureBusy||!window||halted||WorkspaceParked()||!t||t->closed||t->unloaded||!t->view.p||!t->shown)return;
    if(t->snapshot&&GetTickCount64()-t->snapshotAt<PlumePictureFreshMs)return;
    HWND host=PageHostWindow(*t);if(!host||!IsWindowVisible(host))return;
    plumePictureBusy=true;
    try{std::thread([host,to=window,serial=t->serial,stamp=t->navStamp]{PlumePicture p{serial,stamp,PlumeTakePicture(host)};{std::lock_guard<std::mutex> lock(plumePictureLock);plumePictures.push_back(std::move(p));}PostMessageW(to,PlumePictureMessage,0,0);}).detach();}
    catch(...){plumePictureBusy=false;}
}
void PlumePictureArrived(){
    std::vector<PlumePicture> done;{std::lock_guard<std::mutex> lock(plumePictureLock);done.swap(plumePictures);}plumePictureBusy=false;
    for(auto& p:done)for(auto& t:pages){if(t->serial!=p.serial)continue;if(t->closed||t->navStamp!=p.navStamp||!p.image)break;
        t->snapshot=p.image;t->snapshotAt=GetTickCount64();Log(L"PLUME tab "+std::to_wstring(t->serial)+L" picture "+std::to_wstring(p.image->width)+L"x"+std::to_wstring(p.image->height));
        std::vector<std::shared_ptr<Tab>> with;for(auto& o:pages)if(o!=t&&o->snapshot)with.push_back(o);std::sort(with.begin(),with.end(),[](const auto& x,const auto& y){return x->hiddenAt>y->hiddenAt;});for(size_t k=PlumePictures-1;k<with.size();++k)with[k]->snapshot.reset();
        break;}
}
// Select, before the switch: a picture from a while ago may show the page scrolled elsewhere.
void PlumeLeft(const std::shared_ptr<Tab>& t){if(t&&t->snapshot&&GetTickCount64()-t->snapshotAt>PlumePictureStaleMs)t->snapshot.reset();}

// « Redémarrer Fae » (the toast): this window closes and opens again on its session once closed (RunPendingRelaunch).
extern bool engineRelaunchPending,closeWithoutPrompt;bool plumeRelaunch=false;
void PlumeRestart(){if(halted||!window)return;Log(L"PLUME restart asked");plumeRelaunch=true;engineRelaunchPending=true;closeWithoutPrompt=true;PostMessageW(window,WM_CLOSE,0,0);}
bool OtherWindowsOpen(){if(privateWindow)return false;for(const auto& e:WindowSessions::List(dataDir))if(e.id!=windowId&&WindowSessions::Live(dataDir,e.id))return true;return false;}
void PlumeAdBlock();
// The switch: on, the tabs out of sight unload now; off, unloaded tabs simply reload when shown. The engine part waits
// for a restart, offered by the toast.
void ApplyPlume(bool announce){
    chrome.SetPlume(settings.plume,announce&&!motion.ReducedMotion());   // the feather lands / lifts away
    RefreshTools();   // its tooltip says the new state
    Log(settings.plume?L"SETTINGS plume on":L"SETTINGS plume off");
    TabMemorySchedule();
    ApplyMemorySaver();   // background tabs: memory target LOW under Plume
    PlumeAdBlock();InvalidateChrome();
    if(!announce||WorkspaceParked())return;
    namespace CT=NativeChrome::ContextToast;CT::Spec s;s.automationId=L"PlumeToast";s.icon=CT::Icon::Success;
    s.message=settings.plume?TR(toast_plume_on):TR(toast_plume_off);s.detail=OtherWindowsOpen()?TR(plume_restart_others):settings.plume?TR(toast_plume_detail):TR(toast_plume_off_detail);
    s.action=TR(plume_restart);s.durationMs=12000;s.wrap=true;
    contextToast.Show(s,PageScreenRect(),[](bool acted){if(acted)PlumeRestart();});
}

// The feather (toolbar / column, PlumeButtonId), Ctrl+Maj+P and the gear's menu switch the mode, as the
// former switch of Réglages did (ApplyPlume: its toast when the engine part waits for a restart).
void SettingChanged(BrowserSettings::Change change);int ShowMenu(const std::vector<CM::Item>& items,int anchor);
void PlumeToggle(){if(WorkspaceParked())return;settings.plume=!settings.plume;SettingChanged(BrowserSettings::Change::Plume);}
void PlumeButtonShown(bool shown){if(settings.plumeButton==shown)return;settings.plumeButton=shown;SaveSettings();Log(shown?L"PLUME feather shown in the toolbar":L"PLUME feather hidden from the toolbar");Layout();RefreshTools();InvalidateChrome();}
// Right click (or the menu key) on the feather: hide it (the mode stays reachable by Ctrl+Maj+P and the gear's menu).
void PlumeButtonMenu(){
    const int chosen=ShowMenu({CM::Command(1,TR(plume_hide_button))},NativeChrome::PlumeButtonId);
    if(chosen==1)PlumeButtonShown(false);
}
// Right click (or the menu key) on the gear: Fae's main menu for the mode, the feather shown or not, the page tools
// (src/fae-tools.h), and Réglages.
std::vector<CM::Item> GearToolsItems();bool RunTool(int id);
void SettingsButtonMenu(){
    std::vector<CM::Item> items{CM::Command(1,TR(settings_plume),TR(key_ctrl_shift_p),true,settings.plume),CM::Command(2,TR(plume_show_button),L"",true,settings.plumeButton),CM::Separator()};
    for(auto& i:GearToolsItems())items.push_back(i);items.push_back(CM::Separator());items.push_back(CM::Command(3,TR(chrome_tip_settings)));
    const int chosen=ShowMenu(items,'S');
    if(chosen==1)PlumeToggle();else if(chosen==2)PlumeButtonShown(!settings.plumeButton);else if(chosen==3)Command('S');else RunTool(chosen);
}
