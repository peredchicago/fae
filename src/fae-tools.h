#pragma once
// Fae's page tools, reached from the page's menu and the gear's menu (right click). Included once by
// main.cpp, after extensions.h.
//  - links without tracking parameters (src/clean-links.h), at the navigation and when a link is copied;
//  - dark pages, per site: the engine's own automatic dark mode (CDP Emulation.setAutoDarkModeOverride), no extension;
//  - translation on demand (src/translate.h);
//  - picture in picture, the engine's task manager, the notifications of the sites;
//  - daily copies of the profile (src/profile-backup.h).
// A tab with none of these on costs nothing: no script, no timer. Logs name tabs by serial, never a site.
#include "clean-links.h"
#include "translate.h"
#include "reader.h"
#include "profile-backup.h"

enum FaeItem{ToolTranslate=0x11000,ToolPip,ToolDark,ToolPanel,ToolApp,ToolAppShortcut,ToolTasks,ToolCleanLinks,ToolBackupNow,ToolCopyLink,ToolAdBlock,ToolReader,ToolSiteData,ToolBackupBase=0x11100};
void Tell(const wchar_t* id,const std::wstring& message,const std::wstring& detail=L"",bool error=false){
    namespace CT=NativeChrome::ContextToast;CT::Spec s;s.automationId=id;s.subject=L"tools";s.icon=error?CT::Icon::Error:CT::Icon::Info;s.error=error;s.message=message;s.detail=detail;s.durationMs=error?8000:5000;
    contextToast.Show(s,PageScreenRect(),[](bool){});
}
void RunInPage(const std::shared_ptr<Tab>& t,const std::wstring& script,std::function<void(const std::wstring&)> then=nullptr){
    if(!t||t->closed||!t->view.p)return;
    auto done=Callback<ICoreWebView2ExecuteScriptCompletedHandler,HRESULT,LPCWSTR>([then](HRESULT hr,LPCWSTR json)->HRESULT{if(then&&!halted)then(SUCCEEDED(hr)&&json?json:L"");return S_OK;});
    t->view->ExecuteScript(script.c_str(),done);done->Release();
}
void CallEngine(const std::shared_ptr<Tab>& t,const wchar_t* method,const std::wstring& params,std::function<void(const std::wstring&)> then=nullptr){
    if(!t||t->closed||!t->view.p)return;
    auto done=Callback<ICoreWebView2CallDevToolsProtocolMethodCompletedHandler,HRESULT,LPCWSTR>([then](HRESULT hr,LPCWSTR json)->HRESULT{if(then&&!halted)then(SUCCEEDED(hr)&&json?json:L"");return S_OK;});
    t->view->CallDevToolsProtocolMethod(method,params.c_str(),done);done->Release();
}
bool WebPage(const std::shared_ptr<Tab>& t){return t&&!t->closed&&!t->home&&t->view.p&&(t->uri.rfind(L"https://",0)==0||t->uri.rfind(L"http://",0)==0);}

// ---- Links without tracking ------------------------------------------------------------------------------------------
std::wstring SharedLink(const std::wstring& uri){return settings.cleanLinks?CleanLinks::Clean(uri):uri;}
// First of NavigationStarting: true when the navigation was replaced by the clean address. Left alone: history and
// reload, a form's POST, a script-opened target being set up, and a site that puts its parameter back (no loop).
bool CleanNavigation(const std::shared_ptr<Tab>& t,ICoreWebView2NavigationStartingEventArgs* a){
    if(!settings.cleanLinks||t->popupSetup)return false;
    LPWSTR u=nullptr;if(FAILED(a->get_Uri(&u))||!u)return false;const std::wstring uri=u;CoTaskMemFree(u);
    const std::wstring clean=CleanLinks::Clean(uri);if(clean==uri)return false;
    {Com<ICoreWebView2NavigationStartingEventArgs3> a3;COREWEBVIEW2_NAVIGATION_KIND kind=COREWEBVIEW2_NAVIGATION_KIND_NEW_DOCUMENT;
     if(SUCCEEDED(a->QueryInterface(IID_ICoreWebView2NavigationStartingEventArgs3,(void**)&a3.p))&&a3.p)a3->get_NavigationKind(&kind);if(kind!=COREWEBVIEW2_NAVIGATION_KIND_NEW_DOCUMENT)return false;}
    {Com<ICoreWebView2HttpRequestHeaders> h;BOOL posted=FALSE;if(SUCCEEDED(a->get_RequestHeaders(&h.p))&&h.p&&SUCCEEDED(h->Contains(L"Content-Type",&posted))&&posted)return false;}
    const ULONGLONG now=GetTickCount64();if(t->cleaned.uri==clean&&now-t->cleaned.at<5000)return false;
    if(FAILED(a->put_Cancel(TRUE)))return false;
    t->cleaned.uri=clean;t->cleaned.at=now;Log(L"LINKS tab "+std::to_wstring(t->serial)+L" opened without its tracking parameters");
    std::weak_ptr<Tab> weak=t;Defer([weak,clean]{auto tab=weak.lock();if(tab&&!tab->closed)Navigate(tab,clean);});return true;
}

// ---- Dark pages, per site --------------------------------------------------------------------------------------------
// <profile>\dark-sites: one host per line, read again only when it changed. A private window keeps its own list.
struct DarkSites{std::wstring path;ProfileStore::Stamp stamp;std::vector<std::wstring> hosts;bool valid=false;} darkSites;std::vector<std::wstring> darkPrivate;
std::wstring DarkFile(){return dataDir+L"\\dark-sites";}
std::vector<std::wstring> ReadHosts(const std::string& bytes){std::vector<std::wstring> out;std::istringstream in(bytes);for(std::string l;std::getline(in,l);){if(!l.empty()&&l.back()=='\r')l.pop_back();if(!l.empty())out.push_back(EP::Widen(l));}return out;}
const std::vector<std::wstring>& DarkHosts(){
    static const std::vector<std::wstring> none;if(PrivateContext())return darkPrivate;if(smoke||dataDir.empty())return none;
    auto& c=darkSites;const auto path=DarkFile();const auto stamp=ProfileStore::StampOf(path);
    if(!c.valid||c.path!=path||!(c.stamp==stamp)){std::string b;ProfileStore::ReadAll(path,b);c.path=path;c.stamp=stamp;c.hosts=ReadHosts(b);c.valid=true;}
    return c.hosts;
}
bool DarkSite(const std::wstring& uri){const auto& h=DarkHosts();if(h.empty())return false;const auto host=SiteZoom::HostOf(uri);return !host.empty()&&std::find(h.begin(),h.end(),host)!=h.end();}
// Google Docs draws its pages in canvases, which the engine does not darken: inverted by style.
const wchar_t* const DarkDocsScript=LR"JS(((on)=>{if(location.host!=='docs.google.com')return;let s=document.getElementById('fae-dark');if(!on){s&&s.remove();return}
if(s)return;s=document.createElement('style');s.id='fae-dark';s.textContent='canvas.kix-canvas-tile-content{filter:invert(.9) hue-rotate(180deg)}';document.documentElement.append(s)}))JS";
void ApplyDark(const std::shared_ptr<Tab>& t,const std::wstring& uri){
    if(!t||!t->view.p)return;const bool want=DarkSite(uri);if(want==t->dark)return;t->dark=want;
    CallEngine(t,L"Emulation.setAutoDarkModeOverride",want?L"{\"enabled\":true}":L"{}");Log(L"DARK tab "+std::to_wstring(t->serial)+(want?L" on":L" off"));
}
void DarkPageLoaded(const std::shared_ptr<Tab>& t){if(t&&t->dark)RunInPage(t,std::wstring(DarkDocsScript)+L"(true)");}
void ToggleDark(){
    auto t=Active();if(!WebPage(t))return;const auto host=SiteZoom::HostOf(t->uri);if(host.empty())return;const bool on=!DarkSite(t->uri);
    auto edit=[&](std::vector<std::wstring>& v){v.erase(std::remove(v.begin(),v.end(),host),v.end());if(on)v.push_back(host);};
    if(PrivateContext())edit(darkPrivate);
    else{ProfileStore::Lock lock(dataDir,1000);std::string b,out;bool ok=lock.Held();if(ok&&(ok=ProfileStore::ReadAll(DarkFile(),b))){auto v=ReadHosts(b);edit(v);for(const auto& h:v)out+=Utf8(h)+"\n";ok=ProfileStore::WriteAtomic(DarkFile(),out);}
        darkSites.valid=false;if(!ok){Tell(L"DarkToast",TR(tools_not_saved),L"",true);return;}}
    for(auto& o:pages)if(!o->closed&&SiteZoom::HostOf(o->uri)==host){ApplyDark(o,o->uri);PageBaseColor(o,o->dark);RunInPage(o,std::wstring(DarkDocsScript)+(on?L"(true)":L"(false)"));}
}

// ---- Translation -----------------------------------------------------------------------------------------------------
struct TranslateJob{std::atomic<bool> done{false};std::vector<std::string> texts;std::string target;Translate::Answer answer;};
std::string TranslateTarget(){return I18n::Current()==I18n::Locale::En?"en":"fr";}
void TranslateRound(std::weak_ptr<Tab> weak,unsigned run);void ToggleTranslate();
void TranslateLater(std::weak_ptr<Tab> weak,unsigned run,UINT ms){DeferAfter(ms,[weak,run]{TranslateRound(weak,run);});}
void TranslatePoll(std::weak_ptr<Tab> weak,unsigned run,std::shared_ptr<TranslateJob> job){
    auto t=weak.lock();if(!t||t->closed||!t->translation.on||t->translation.run!=run)return;
    if(!job->done.load(std::memory_order_acquire)){DeferAfter(30,[weak,run,job]{TranslatePoll(weak,run,job);});return;}
    const auto& a=job->answer;auto& s=t->translation;
    if(!a.ok){Log(L"TRANSLATE no answer");if(++s.failures<3){TranslateLater(weak,run,1500);return;}s.on=false;Tell(L"TranslateToast",TR(translate_failed),TR(translate_failed_detail),true);return;}
    s.failures=0;const bool first=!s.rounds;if(!s.rounds++&&!a.foreign){s.on=false;RunInPage(t,Translate::UndoScript);Tell(L"TranslateToast",TR(translate_already));return;}
    std::wstring list=L"[";for(const auto& x:a.texts)list+=(list.size()>1?L",":L"")+Vault::JsonString(EP::Widen(x));
    RunInPage(t,Translate::ApplyScript(list+L"]"),[weak,run](const std::wstring&){TranslateRound(weak,run);});
    if(first&&t==Active()){namespace CT=NativeChrome::ContextToast;CT::Spec c;c.automationId=L"TranslateToast";c.subject=L"translate";c.icon=CT::Icon::Success;c.message=TR(translate_done);c.line=true;c.action=TR(translate_undo);c.durationMs=8000;
        contextToast.Show(c,PageScreenRect(),[weak,run](bool acted){auto t=weak.lock();if(acted&&t&&t==Active()&&t->translation.on&&t->translation.run==run)ToggleTranslate();});}
}
void TranslateRound(std::weak_ptr<Tab> weak,unsigned run){
    auto t=weak.lock();if(!t||t->closed||halted||!t->view.p||!t->translation.on||t->translation.run!=run)return;
    if(!t->shown){TranslateLater(weak,run,1500);return;}
    RunInPage(t,Translate::CollectScript,[weak,run](const std::wstring& json){
        auto t=weak.lock();if(!t||!t->translation.on||t->translation.run!=run)return;
        auto job=std::make_shared<TranslateJob>();job->target=TranslateTarget();StrictJson::Value v;StrictJson::Limits l;l.maxBytes=4u<<20;
        if(StrictJson::Parse(Utf8(json),v,nullptr,l))for(const auto& x:v.items)job->texts.push_back(x.string);
        if(job->texts.empty()){if(!t->translation.settled){t->translation.settled=true;Log(L"TRANSLATE tab "+std::to_wstring(t->serial)+L" done in "+std::to_wstring(t->translation.rounds)+L" rounds, "+std::to_wstring(GetTickCount64()-t->translation.began)+L" ms");}TranslateLater(weak,run,1500);return;}   // what the page adds later
        std::thread([job]{job->answer=Translate::Ask(job->texts,job->target);job->done.store(true,std::memory_order_release);}).detach();
        TranslatePoll(weak,run,job);});
}
void ToggleTranslate(){
    auto t=Active();if(!WebPage(t))return;auto& s=t->translation;const unsigned run=s.run+1;const bool on=!s.on;s={};s.run=run;s.on=on;
    if(!on){RunInPage(t,Translate::UndoScript);if(contextToast.Visible()&&contextToast.Current().subject==L"translate")contextToast.Hide();Log(L"TRANSLATE original shown");return;}
    s.began=GetTickCount64();Log(L"TRANSLATE asked");TranslateRound(t,run);
}

// ---- Reading mode ----------------------------------------------------------------------------------------------------
void ToggleReader(){
    auto t=Active();if(!WebPage(t))return;namespace D=NativeChrome::Design;auto word=[](const wchar_t* k,const std::wstring& v){return std::wstring(L",\"")+k+L"\":"+Vault::JsonString(v);};
    const bool themed=!D::Palette::Current().ramp.empty()&&!D::Palette::PrivateNight();   // a light theme: dark words
    const std::wstring colours=L"{\"piece\":"+Vault::JsonString(Reader::Css(D::ToneRgb(D::Surface::panel)))+word(L"hollow",Reader::Css(D::ToneRgb(D::Surface::raised)))+word(L"hover",Reader::Css(D::ToneRgb(D::Surface::hover)))+word(L"press",Reader::Css(D::ToneRgb(D::Surface::pressed)))+word(L"line",Reader::Css(D::ToneRgb(D::Surface::line)))+word(L"rc",std::to_wstring(std::lround(D::Radius::control))+L"px")+word(L"rf",std::to_wstring(std::lround(D::Radius::field))+L"px")
        +word(L"text",Reader::Css(themed?D::ToneRgb(1):D::Hex(D::Palette::text)))+word(L"label",Reader::Css(themed?D::ToneRgb(179/255.f):D::Hex(D::Palette::text2)))+word(L"lavender",Reader::Css(D::Hex(D::Palette::LavenderInk())))+word(L"sans",PageFontWeight(400))+word(L"bold",PageFontWeight(600))+word(L"serif",PageTitleFont())
        +word(L"name",TR(tools_reader))+word(L"leave",TR(reader_leave))+word(L"smaller",TR(reader_smaller))+word(L"larger",TR(reader_larger))+word(L"minutes",TR(reader_minutes))+L"}";
    RunInPage(t,std::wstring(Reader::Script)+L"("+colours+L")",[](const std::wstring& r){Log(L"READER "+r.substr(0,20));if(r!=L"\"on\""&&r!=L"\"off\"")Tell(L"ReaderToast",TR(reader_none));});
}

// ---- Picture in picture ----------------------------------------------------------------------------------------------
// While its window is up, the tab is neither put to sleep nor unloaded (TabInUse, src/tab-memory.h).
void PipWatch(std::weak_ptr<Tab> weak){DeferAfter(3000,[weak]{auto t=weak.lock();if(!t||!t->pip)return;RunInPage(t,L"!!document.pictureInPictureElement",[weak](const std::wstring& r){auto t=weak.lock();if(!t)return;t->pip=r==L"true";if(t->pip)PipWatch(weak);else{if(!t->shown)t->quietAt=GetTickCount64();TabMemorySchedule();}});});}
// Its window is the engine's (its own controls, drawn there): Fae gives it its edge and round corners.
void PipFrame(std::weak_ptr<Tab> weak){
    auto t=weak.lock();UINT32 pid=0;if(!t||!t->view.p||FAILED(t->view->get_BrowserProcessId(&pid))||!pid)return;
    EnumWindows([](HWND h,LPARAM p)->BOOL{DWORD id=0;wchar_t c[32]{};GetWindowThreadProcessId(h,&id);if(id!=(DWORD)p||!IsWindowVisible(h)||!(GetWindowLongW(h,GWL_EXSTYLE)&WS_EX_TOPMOST)||!GetClassNameW(h,c,32)||wcsncmp(c,L"Chrome_WidgetWin",16)!=0)return TRUE;
        const auto e=NativeChrome::Design::ToneRgb(NativeChrome::Design::Surface::line);const COLORREF edge=RGB(std::lround(e.r*255),std::lround(e.g*255),std::lround(e.b*255));const DWORD round=NativeUI::WindowCorner();DwmSetWindowAttribute(h,33,&round,sizeof round);DwmSetWindowAttribute(h,34,&edge,sizeof edge);DwmSetWindowAttribute(h,35,&edge,sizeof edge);return TRUE;},(LPARAM)pid);
}
void TogglePip(){
    auto t=Active();if(!WebPage(t))return;std::weak_ptr<Tab> weak=t;
    CallEngine(t,L"Runtime.evaluate",L"{\"userGesture\":true,\"awaitPromise\":true,\"returnByValue\":true,\"expression\":"+Vault::JsonString(
        LR"JS((async()=>{if(document.pictureInPictureElement){await document.exitPictureInPicture();return 'fae-out'}const all=[],add=d=>{all.push(...d.querySelectorAll('video'));for(const f of d.querySelectorAll('iframe'))try{f.contentDocument&&add(f.contentDocument)}catch(_){}};add(document);
const size=v=>{const r=v.getBoundingClientRect();return r.width*r.height};const v=all.filter(v=>v.readyState>0&&size(v)>0).sort((a,b)=>size(b)-size(a))[0];if(!v)return 'fae-none';v.disablePictureInPicture=false;await v.requestPictureInPicture();return 'fae-in'})())JS")+L"}",
        [weak](const std::wstring& r){auto t=weak.lock();if(!t)return;
            if(r.find(L"fae-in")!=std::wstring::npos){t->pip=true;PipWatch(weak);DeferAfter(150,[weak]{PipFrame(weak);});Log(L"PIP on");}
            else if(r.find(L"fae-out")!=std::wstring::npos){t->pip=false;Log(L"PIP off");}
            else{size_t at=r.find(L"Error: ");while(at&&at!=std::wstring::npos&&iswalpha(r[at-1]))--at;Log(L"PIP refused: "+(at==std::wstring::npos?std::wstring(L"no video"):r.substr(at,60)));Tell(L"PipToast",TR(pip_none));}});
}

// ---- Task manager ----------------------------------------------------------------------------------------------------
void OpenTasks(){
    auto t=Active();Com<ICoreWebView2_6> v;if(!t||!t->view.p){for(auto& o:pages)if(o->view.p){t=o;break;}}
    const HRESULT hr=t&&t->view.p&&SUCCEEDED(t->view->QueryInterface(IID_ICoreWebView2_6,(void**)&v.p))&&v.p?v->OpenTaskManagerWindow():E_FAIL;Log(SUCCEEDED(hr)?L"TASKS manager opened":L"TASKS manager unavailable");
}

// ---- Notifications of the sites --------------------------------------------------------------------------------------
// In front: Fae's own toast, « Voir » goes to the tab. Behind: a Windows notification. (WebView2 only hands over the
// ones a page sends; those of a service worker without a page never reach the host.)
constexpr UINT TrayMessage=WM_APP+60;constexpr UINT TrayId=1;
struct SiteNote{Com<ICoreWebView2Notification> note;std::weak_ptr<Tab> tab;};std::shared_ptr<SiteNote> trayNote;
void NoteAnswer(const std::shared_ptr<SiteNote>& n,bool clicked){
    if(!n)return;if(!clicked){n->note->ReportClosed();return;}
    n->note->ReportClicked();auto t=n->tab.lock();if(!t||t->closed)return;const int i=TabIndexOf(t);if(i<0)return;if(IsIconic(window))ShowWindow(window,SW_RESTORE);SetForegroundWindow(window);if(t!=Active())Select(i);
}
void TrayGone(){NOTIFYICONDATAW d{};d.cbSize=sizeof d;d.hWnd=window;d.uID=TrayId;Shell_NotifyIconW(NIM_DELETE,&d);}
void TrayEvent(LPARAM l){
    if(l!=NIN_BALLOONUSERCLICK&&l!=NIN_BALLOONTIMEOUT&&l!=NIN_BALLOONHIDE)return;auto n=std::move(trayNote);trayNote.reset();TrayGone();NoteAnswer(n,l==NIN_BALLOONUSERCLICK);
}
void SiteNotification(const std::shared_ptr<Tab>& t,ICoreWebView2NotificationReceivedEventArgs* a){
    if(halted||!t||t->closed||!a)return;auto n=std::make_shared<SiteNote>();n->tab=t;if(FAILED(a->get_Notification(&n->note.p))||!n->note.p||FAILED(a->put_Handled(TRUE)))return;
    auto text=[](HRESULT hr,LPWSTR s){std::wstring v=SUCCEEDED(hr)&&s?s:L"";CoTaskMemFree(s);return v;};LPWSTR s=nullptr;
    HRESULT hr=n->note->get_Title(&s);const auto title=text(hr,s);s=nullptr;hr=n->note->get_Body(&s);const auto body=text(hr,s);s=nullptr;hr=a->get_SenderOrigin(&s);const auto site=SiteZoom::HostOf(text(hr,s)+L"/");
    BOOL silent=FALSE;n->note->get_IsSilent(&silent);const bool front=GetForegroundWindow()==window;
    Log(front?L"NOTIFICATION shown in Fae":L"NOTIFICATION shown by Windows");
    if(front){namespace CT=NativeChrome::ContextToast;CT::Spec c;c.automationId=L"SiteNotification";c.icon=CT::Icon::Info;c.message=title.empty()?site:title;c.detail=body.empty()?site:body+L"\n"+site;c.action=TR(notification_view);c.durationMs=8000;
        contextToast.Show(c,PageScreenRect(),[n](bool acted){NoteAnswer(n,acted);});n->note->ReportShown();return;}
    if(trayNote){NoteAnswer(trayNote,false);TrayGone();}
    trayNote=n;NOTIFYICONDATAW d{};d.cbSize=sizeof d;d.hWnd=window;d.uID=TrayId;d.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP|NIF_INFO;d.uCallbackMessage=TrayMessage;d.hIcon=(HICON)GetClassLongPtrW(window,GCLP_HICONSM);d.dwInfoFlags=NIIF_USER|NIIF_RESPECT_QUIET_TIME|(silent?NIIF_NOSOUND:0);
    lstrcpynW(d.szTip,L"Fae",ARRAYSIZE(d.szTip));lstrcpynW(d.szInfoTitle,title.empty()?site.c_str():title.c_str(),ARRAYSIZE(d.szInfoTitle));lstrcpynW(d.szInfo,(body.empty()?site:body+L"\n"+site).c_str(),ARRAYSIZE(d.szInfo));
    if(Shell_NotifyIconW(NIM_ADD,&d))n->note->ReportShown();else{trayNote.reset();Log(L"NOTIFICATION refused by Windows");}
}
#include "ad-hosts.h"
#include "youtube-cap.h"
#include "ad-sites.h"   // The ad blocker's exceptions, YouTube's quality
#include "user-scripts.h"
#include "user-scripts-host.h"
// StartTabEngine: a new WebView has none of this on.
void ToolsTabStarted(const std::shared_ptr<Tab>& t){
    t->translation={};t->dark=false;t->pip=false;t->cleaned={};const EngineTab weak(t);Com<ICoreWebView2_24> v;EventRegistrationToken token{};
    if(FAILED(t->view->AddScriptToExecuteOnDocumentCreated(PressScript,nullptr)))Log(L"POPUP press script not added");
    WatchUserScripts(t);if(settings.youtubeCap)AddYouTubeCap(t);
    if(FAILED(t->view->QueryInterface(IID_ICoreWebView2_24,(void**)&v.p))||!v.p){Log(L"NOTIFICATION ICoreWebView2_24 unavailable: the engine's own");return;}
    auto got=Callback<ICoreWebView2NotificationReceivedEventHandler,ICoreWebView2*,ICoreWebView2NotificationReceivedEventArgs*>([weak](ICoreWebView2*,ICoreWebView2NotificationReceivedEventArgs* a)->HRESULT{SiteNotification(weak.lock(),a);return S_OK;});
    v->add_NotificationReceived(got,&token);got->Release();
}
// NavigationStarting: another document.
void ToolsNavigationStarting(const std::shared_ptr<Tab>& t,const std::wstring& uri){const unsigned run=t->translation.run+1;t->translation={};t->translation.run=run;ApplyDark(t,uri);if(t->dark)PageBaseColor(t,true);}

// ---- Copies of the profile -------------------------------------------------------------------------------------------
std::wstring RestoreMarker(){return dataDir+L"\\restore-backup";}
struct BackupJob{std::atomic<bool> done{false};std::wstring name;std::string why;};
void BackupPoll(std::shared_ptr<BackupJob> job){
    if(!job->done.load(std::memory_order_acquire)){DeferAfter(100,[job]{BackupPoll(job);});return;}
    if(!job->name.empty())Tell(L"BackupToast",TR(backup_done),TRF(backup_done_detail,ProfileBackup::Label(job->name)));
    else if(job->why=="unchanged")Tell(L"BackupToast",TR(backup_unchanged));else Tell(L"BackupToast",TR(backup_failed),L"",true);
}
void BackupNow(bool asked){
    if(smoke||privateWindow||dataDir.empty())return;auto job=std::make_shared<BackupJob>();
    std::thread([job,dir=dataDir]{job->name=ProfileBackup::Create(dir,false,&job->why);Log(job->name.empty()?L"BACKUP not made: "+EP::Widen(job->why):L"BACKUP made");job->done.store(true,std::memory_order_release);}).detach();
    if(asked)BackupPoll(job);
}
// One copy a day, a minute after the start, then checked every four hours while Fae stays open.
void BackupDaily(){
    if(smoke||privateWindow||dataDir.empty())return;const auto known=ProfileBackup::List(dataDir);
    SYSTEMTIME t;GetLocalTime(&t);wchar_t today[16];swprintf(today,16,L"%04d-%02d-%02d",t.wYear,t.wMonth,t.wDay);
    if(known.empty()||known[0].compare(0,10,today)!=0)BackupNow(false);
    DeferAfter(4*60*60*1000,[]{BackupDaily();});
}
void AskRestore(const std::wstring& name){
    if(OtherWindowsOpen()){Tell(L"BackupToast",TR(backup_other_windows),L"",true);return;}
    namespace CT=NativeChrome::ContextToast;CT::Spec s;s.automationId=L"BackupRestore";s.subject=L"tools";s.icon=CT::Icon::Info;s.message=TRF(backup_restore_question,ProfileBackup::Label(name));s.detail=TR(backup_restore_detail);s.action=TR(backup_restore_action);s.durationMs=15000;
    contextToast.Show(s,PageScreenRect(),[name](bool acted){if(!acted)return;if(ProfileStore::WriteAtomic(RestoreMarker(),ProfileBackup::Narrow(name)))PlumeRestart();else Tell(L"BackupToast",TR(tools_not_saved),L"",true);});
}
// At the start, before any profile file is read: the copy asked for (the menu's marker, or --restore-backup <name|latest>).
void RestoreAtStart(const std::wstring& wanted){
    if(smoke||privateWindow||dataDir.empty())return;std::wstring name=wanted;
    if(name.empty()){std::string b;if(!ProfileStore::ReadAll(RestoreMarker(),b)||b.empty())return;name=EP::Widen(b);}
    DeleteFileW(RestoreMarker().c_str());   // once only, whatever comes of it
    if(name==L"latest"){const auto known=ProfileBackup::List(dataDir);name=known.empty()?L"":known[0];}
    if(!Profiles::ActiveIn(profileRoot,profileId).empty()){Log(L"BACKUP restore refused: the profile has an open window");return;}
    std::string why;const bool ok=ProfileBackup::Restore(dataDir,name,&why);Log(ok?L"BACKUP restored, every file checked":L"BACKUP restore failed: "+EP::Widen(why));
    restoreNotice=ok?1:2;
}

// ---- The menus -------------------------------------------------------------------------------------------------------
#include "side-panel.h"
#include "app-links.h"
std::vector<CM::Item> SiteItems(const std::shared_ptr<Tab>& t){
    const bool web=WebPage(t);
    const bool ads=web&&!PrivateContext()&&settings.adBlock&&!AdHosts::HostOf(t->uri).empty();
    std::vector<CM::Item> v{CM::Command(ToolAdBlock,TR(tools_ad_block),L"",ads,ads&&!AdSiteOff(t->uri)),CM::Command(ToolDark,TR(tools_dark),L"",web,web&&DarkSite(t->uri)),CM::Command(ToolPanel,TR(tools_side_panel),L"",web)};
    if(web&&AppLinks::Local(t->uri)){v.push_back(CM::Command(ToolApp,TR(tools_app_window)));v.push_back(CM::Command(ToolAppShortcut,TR(tools_app_shortcut)));}
    v.push_back(CM::Command(ToolSiteData,TR(site_data_clear),L"",web));return v;   // the padlock's own row: the padlock is not reached with the keyboard
}
CM::Item TranslateItem(const std::shared_ptr<Tab>& t){return CM::With(CM::Command(ToolTranslate,t&&t->translation.on?TR(translate_undo):TR(translate_page),L"",WebPage(t)),L"texte");}
CM::Item ReaderItem(const std::shared_ptr<Tab>& t){return CM::With(CM::Command(ToolReader,TR(tools_reader),L"",WebPage(t)),L"livre");}
// The page's own menu, before its last group: reading mode, translation, picture in picture, « Ce site ».
std::vector<CM::Item> PageToolsGroup(const std::shared_ptr<Tab>& t){
    CM::Item site;site.label=TR(tools_site);site.icon=L"globe";site.children=SiteItems(t);return {CM::Separator(),ReaderItem(t),TranslateItem(t),CM::With(CM::Command(ToolPip,TR(tools_pip),L"",true,t->pip),L"fenetre"),site};
}
std::vector<std::wstring> backupsListed;
std::vector<CM::Item> GearToolsItems(){
    auto t=Active();std::vector<CM::Item> v{ReaderItem(t),TranslateItem(t),CM::Command(ToolPip,TR(tools_pip),L"",WebPage(t),t&&t->pip)};for(auto& i:SiteItems(t))v.push_back(i);
    v.push_back(CM::Separator());v.push_back(CM::Command(ToolTasks,TR(tools_tasks),TR(key_shift_escape)));v.push_back(CM::Command(ToolCleanLinks,TR(tools_clean_links),L"",true,settings.cleanLinks));
    if(!privateWindow){CM::Item b;b.label=TR(tools_backups);b.children.push_back(CM::Command(ToolBackupNow,TR(backup_now)));backupsListed=ProfileBackup::List(dataDir);if(!backupsListed.empty())b.children.push_back(CM::Separator());
        for(size_t i=0;i<backupsListed.size();++i)b.children.push_back(CM::Command(ToolBackupBase+(int)i,TRF(backup_restore_item,ProfileBackup::Label(backupsListed[i]))));v.push_back(b);}
    return v;
}
void AskClearSiteData();   // src/site-data.h
bool RunTool(int id){
    switch(id){
    case ToolTranslate:ToggleTranslate();return true;case ToolPip:TogglePip();return true;case ToolReader:ToggleReader();return true;case ToolDark:ToggleDark();return true;case ToolAdBlock:ToggleAdSite();return true;
    case ToolPanel:if(auto t=Active();WebPage(t))SidePanel::Open(t->uri,t->title);return true;
    case ToolApp:if(auto t=Active();WebPage(t))AppLinks::Open(t->uri);return true;
    case ToolAppShortcut:if(auto t=Active();WebPage(t)){if(AppLinks::Shortcut(t->uri,t->title))Tell(L"AppToast",TR(tools_app_shortcut_done));else Tell(L"AppToast",TR(tools_not_saved),L"",true);}return true;
    case ToolSiteData:AskClearSiteData();return true;
    case ToolTasks:OpenTasks();return true;case ToolBackupNow:BackupNow(true);return true;
    case ToolCleanLinks:settings.cleanLinks=!settings.cleanLinks;SaveSettings();Log(settings.cleanLinks?L"LINKS cleaning on":L"LINKS cleaning off");return true;
    }
    if(id>=ToolBackupBase&&id<ToolBackupBase+(int)backupsListed.size()){AskRestore(backupsListed[id-ToolBackupBase]);return true;}
    return false;
}
