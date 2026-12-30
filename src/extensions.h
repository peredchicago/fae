#pragma once
// Chrome extensions and Chrome themes in Fae, and the personalisation file. Included by main.cpp after the ad
// blocker (it shares its profile calls); UI thread unless said otherwise.
//
// Extensions: the engine (WebView2, AreBrowserExtensionsEnabled) loads unpacked folders into the profile and keeps them
// across restarts (ICoreWebView2Profile7). Fae adds what the engine has no UI for:
//   - installing: from a Chrome Web Store page (« Ajouter à Fae », the CRX the store gives Chrome), from a .crx (Réglages,
//     or dropped on the window / the page) or from an unpacked folder; the CRX is unpacked under <profile>\user-extensions
//     (src/extension-package.h), its key written into the manifest so the folder keeps the store's id;
//   - <profile>\user-extensions\installed.txt: « id \t pinned \t folder » per extension Fae installed (the engine does not
//     say where a folder is: icons, popup and options come from its manifest), plus the pin of the built-in blocker;
//   - Réglages › Extensions (on / off, options, pin, remove), the toolbar's puzzle menu and pinned icons, and the popup:
//     action.default_popup in a small WebView2 window under the icon, closed when it loses the focus.
// A manifest with « theme » is a Chrome theme: it is not given to the engine, its colours and frame image become the
// interface's (src/chrome-theme.h); <profile>\theme names the theme folder in use. <profile>\fae-theme.json (commented
// JSON) is read over it, and read again whenever it changes (checked every second).
// Nothing of this in a private window (it would write the profile). The log names extensions by id only, never a page.
#include "chrome-theme.h"
#include "extension-update.h"
RECT RegionScreen(int id);int ShowMenu(const std::vector<NativeChrome::ContextMenu::Item>& items,int anchor);void ShowSettingsAt(NativeChrome::SettingsUI::View v);
namespace EP=ExtensionPackage;
struct UserExtension{std::wstring id,name,folder,version,popup,options,icon,sidePanel;bool enabled=true,pinned=false,builtIn=false;};
std::vector<UserExtension> userExtensions;   // as last read from the engine, in install order
struct ExtensionRecord{std::wstring id,folder;bool pinned=false;};
std::wstring ExtensionsRoot(){return dataDir+L"\\user-extensions";}
std::vector<ExtensionRecord> ExtensionRecords(){
    std::vector<ExtensionRecord> out;std::string text;if(!EP::ReadFile(ExtensionsRoot()+L"\\installed.txt",text,1u<<20))return out;
    size_t at=0;while(at<text.size()){size_t nl=text.find('\n',at);if(nl==std::string::npos)nl=text.size();std::string line=text.substr(at,nl-at);at=nl+1;if(!line.empty()&&line.back()=='\r')line.pop_back();
        const size_t a=line.find('\t'),b=a==std::string::npos?a:line.find('\t',a+1);if(b==std::string::npos)continue;
        ExtensionRecord r{EP::Widen(line.substr(0,a)),EP::Widen(line.substr(b+1)),line.substr(a+1,b-a-1)=="1"};if(EP::IsId(r.id))out.push_back(r);}
    return out;
}
void SaveExtensionRecords(const std::vector<ExtensionRecord>& records){
    CreateDirectoryW(ExtensionsRoot().c_str(),nullptr);std::string text;for(const auto& r:records)text+=Utf8(r.id)+"\t"+(r.pinned?"1":"0")+"\t"+Utf8(r.folder)+"\n";
    const std::wstring file=ExtensionsRoot()+L"\\installed.txt";{std::ofstream out(std::filesystem::path(file+L".tmp"),std::ios::binary|std::ios::trunc);out<<text;}
    MoveFileExW((file+L".tmp").c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING);
}
bool UserExtensionKnown(const std::wstring& id){for(const auto& r:ExtensionRecords())if(r.id==id&&!r.folder.empty())return true;return false;}
// A folder Fae made (under user-extensions): removed with its extension. A folder the person loaded is never touched.
bool OwnedFolder(const std::wstring& folder){const auto root=ExtensionsRoot()+L"\\";return folder.size()>root.size()&&_wcsnicmp(folder.c_str(),root.c_str(),root.size())==0;}
void RemoveFolderLater(const std::wstring& folder){if(!OwnedFolder(folder))return;std::error_code ec;std::filesystem::remove_all(std::filesystem::path(folder),ec);if(ec)Log(L"EXTENSIONS an old folder stays (in use): removed at the next start");}
std::string ExtensionLanguage(){return I18n::Current()==I18n::Locale::En?"en":"fr";}
// The manifest's part of an extension: its name in the interface language, popup, options page, icon.
void ReadExtensionManifest(UserExtension& e){
    if(e.folder.empty())return;EP::Manifest m;std::string error;if(!EP::ReadManifest(e.folder,m,error))return;
    const auto name=EP::Localized(e.folder,m,ExtensionLanguage(),m.name);if(!name.empty()&&name.rfind("__MSG_",0)!=0)e.name=EP::Widen(name);
    e.version=EP::Widen(m.version);e.popup=EP::Widen(m.popup);e.options=EP::Widen(m.options);e.sidePanel=EP::Widen(m.sidePanel);
    std::wstring rel;if(!m.icon.empty()&&EP::SafeRelative(m.icon,rel))e.icon=e.folder+L"\\"+rel;
}
// ---- The engine's list ---------------------------------------------------------------------------------------------
bool UserExtensionsAvailable(){return !privateWindow&&!smoke;}
void PublishExtensions();
void WithProfile(int id,std::function<void(ICoreWebView2Profile*,std::function<void()> release)> use);   // src/containers-integration.h
void ContainersExtensionsChanged();void ExtensionIconsFollow();void ExtensionIconsClose(int container=-1);void ExtensionIconsDrop(const std::wstring& id,int container=0);void DressExtensionButton(NativeChrome::Chrome::ExtensionButton& b,const std::wstring& id);   // src/container-extensions.h, src/extension-icons.h
// The profile's own extensions to change them, even when only container tabs are open: `release` once the engine answered.
using OwnExtensions=std::function<void(ICoreWebView2BrowserExtensionList*,Com<ICoreWebView2Profile7>,std::function<void()> release)>;
void WithOwnExtensions(OwnExtensions then){
    if(!UserExtensionsAvailable()||halted){then(nullptr,{},[]{});return;}
    WithProfile(0,[then](ICoreWebView2Profile* own,std::function<void()> release){
        Com<ICoreWebView2Profile7> p7;if(!own||FAILED(own->QueryInterface(IID_ICoreWebView2Profile7,(void**)&p7.p))||!p7.p){then(nullptr,{},release);return;}
        auto listed=Callback<ICoreWebView2ProfileGetBrowserExtensionsCompletedHandler,HRESULT,ICoreWebView2BrowserExtensionList*>([then,p7,release](HRESULT hr,ICoreWebView2BrowserExtensionList* list)->HRESULT{then(SUCCEEDED(hr)?list:nullptr,p7,release);return S_OK;});
        const HRESULT asked=p7->GetBrowserExtensions(listed);listed->Release();if(FAILED(asked))then(nullptr,p7,release);});
}
// Reads the profile's extensions, then `then` (UI thread). Without a live profile yet: nothing (called again later).
void WithEngineExtensions(std::function<void(ICoreWebView2BrowserExtensionList*)> then){
    Com<ICoreWebView2Profile7> profile;if(!UserExtensionsAvailable()||halted||!LiveProfile(IID_ICoreWebView2Profile7,(void**)&profile.p)){then(nullptr);return;}
    auto listed=Callback<ICoreWebView2ProfileGetBrowserExtensionsCompletedHandler,HRESULT,ICoreWebView2BrowserExtensionList*>([then](HRESULT hr,ICoreWebView2BrowserExtensionList* list)->HRESULT{then(SUCCEEDED(hr)?list:nullptr);return S_OK;});
    if(FAILED(profile->GetBrowserExtensions(listed)))then(nullptr);listed->Release();
}
Com<ICoreWebView2BrowserExtension> FindExtension(ICoreWebView2BrowserExtensionList* list,const std::wstring& id){
    Com<ICoreWebView2BrowserExtension> found;UINT count=0;if(!list)return found;list->get_Count(&count);
    for(UINT i=0;i<count;++i){Com<ICoreWebView2BrowserExtension> ext;LPWSTR x=nullptr;if(FAILED(list->GetValueAtIndex(i,&ext.p))||!ext.p)continue;if(SUCCEEDED(ext->get_Id(&x))&&x){if(id==x)found.set(ext.p);CoTaskMemFree(x);}}
    return found;
}
void ExtensionUpdatesLoaded(const std::vector<std::wstring>& present);NativeChrome::SettingsUI::ExtensionUpdateState ExtensionUpdateOf(const std::wstring& id);void ReviewExtensionRights(std::wstring id);void CheckExtensionUpdates(bool manual);   // src/extension-update-host.h
void ReadExtensionList(ICoreWebView2BrowserExtensionList* list);void ExtensionsSettle();
void RefreshExtensions(){WithEngineExtensions(ReadExtensionList);}
// After a change: read again, and every container follows.
void ExtensionsDiffer(){WithOwnExtensions([](ICoreWebView2BrowserExtensionList* list,Com<ICoreWebView2Profile7>,std::function<void()> release){if(list)ReadExtensionList(list);release();});ContainersExtensionsChanged();}
void ReadExtensionList(ICoreWebView2BrowserExtensionList* list){
    {
        if(!list){   // no live page to ask the engine (all unloaded, a settings tab in front): Fae's own records
            if(!UserExtensionsAvailable()||!userExtensions.empty())return;
            for(const auto& r:ExtensionRecords()){if(r.folder.empty())continue;UserExtension e;e.id=r.id;e.name=r.id;e.folder=r.folder;e.pinned=r.pinned;e.enabled=true;ReadExtensionManifest(e);if(!e.version.empty())userExtensions.push_back(e);}
            if(!userExtensions.empty()){Log(L"EXTENSIONS listed from Fae's records (no live page)");PublishExtensions();}
            return;}
        // Fae's own installs (recorded with their folder), in the records' order, then the built-in blocker: an install
        // Fae did not record and named as it (AdBlockSync tells it so), shown in the toolbar menu only (its popup is
        // useful), never in Réglages › Extensions. The engine's own extensions (Microsoft's PDF viewer...) stay hidden.
        const auto records=ExtensionRecords();std::vector<UserExtension> known,blocker;UINT count=0;list->get_Count(&count);std::wstring ids;std::vector<std::wstring> present;
        for(UINT i=0;i<count;++i){Com<ICoreWebView2BrowserExtension> ext;LPWSTR id=nullptr,name=nullptr;BOOL on=FALSE;
            if(FAILED(list->GetValueAtIndex(i,&ext.p))||!ext.p||FAILED(ext->get_Id(&id))||!id)continue;
            UserExtension e;e.id=id;CoTaskMemFree(id);ids+=L' '+e.id;present.push_back(e.id);if(SUCCEEDED(ext->get_Name(&name))&&name){e.name=name;CoTaskMemFree(name);}ext->get_IsEnabled(&on);e.enabled=!!on;
            for(const auto& r:records)if(r.id==e.id){e.folder=r.folder;e.pinned=r.pinned;}
            if(!e.folder.empty()){ReadExtensionManifest(e);known.push_back(e);continue;}
            if(e.name!=AdBlockName||!e.enabled)continue;
            e.builtIn=true;e.folder=AdBlockSource(0);ReadExtensionManifest(e);e.name=TRF(extension_builtin,std::wstring(AdBlockName));blocker.push_back(e);
        }
        Log(L"EXTENSIONS engine has "+std::to_wstring(count)+L":"+ids);
        // The records' order is the toolbar's (drag and drop rewrites it); what has no record comes last.
        known.insert(known.end(),blocker.begin(),blocker.end());std::vector<UserExtension> ordered;
        for(const auto& r:records)for(const auto& e:known)if(e.id==r.id)ordered.push_back(e);
        for(const auto& e:known)if(std::none_of(records.begin(),records.end(),[&](const ExtensionRecord& r){return r.id==e.id;}))ordered.push_back(e);
        userExtensions=std::move(ordered);PublishExtensions();ExtensionUpdatesLoaded(present);ExtensionsSettle();
    }
}
// The profile's own copies have had the time to welcome the person: the containers may have them, silently (WorkerSettled).
// Fae's part of its worker has changed: added again over itself, its data kept (WorkerTag). Off: at a start where it is on.
void ReloadWorker(const ExtensionRecord& r){
    bool on=false;for(const auto& e:userExtensions)on|=e.id==r.id&&e.enabled;Com<ICoreWebView2Profile7> profile;
    if(!on||!LiveProfile(IID_ICoreWebView2Profile7,(void**)&profile.p))return;
    auto done=Callback<ICoreWebView2ProfileAddBrowserExtensionCompletedHandler,HRESULT,ICoreWebView2BrowserExtension*>([id=r.id,folder=r.folder](HRESULT hr,ICoreWebView2BrowserExtension*)->HRESULT{
        Log((FAILED(hr)?L"EXTENSIONS worker not read again ":L"EXTENSIONS worker read again ")+id);if(SUCCEEDED(hr))EP::WorkerLoaded(folder);ExtensionIconsDrop(id);return S_OK;});
    profile->AddBrowserExtension(r.folder.c_str(),done);done->Release();
}
void ExtensionsSettle(){
    static std::map<std::wstring,unsigned> asked;const unsigned mine=++asked[dataDir];
    DeferAfter(5000,[mine]{if(halted||mine!=asked[dataDir]||!UserExtensionsAvailable())return;bool fresh=false;
        for(const auto& r:ExtensionRecords())if(OwnedFolder(r.folder))fresh|=EP::WorkerSettled(r.folder);
        for(const auto& r:ExtensionRecords())if(OwnedFolder(r.folder)&&EP::WorkerStale(r.folder))ReloadWorker(r);
        if(fresh)ContainersExtensionsChanged();});
}
void SetExtensionPinned(const std::wstring& id,bool pinned){
    auto records=ExtensionRecords();bool found=false;for(auto& r:records)if(r.id==id){r.pinned=pinned;found=true;}
    if(!found)records.push_back({id,L"",pinned});SaveExtensionRecords(records);
    for(auto& e:userExtensions)if(e.id==id)e.pinned=pinned;PublishExtensions();
}
// ---- Toolbar and Réglages -------------------------------------------------------------------------------------------
void PublishExtensions(){
    chrome.extensionsButton=UserExtensionsAvailable();chrome.extensionButtons.clear();
    for(const auto& e:userExtensions)if(e.pinned&&e.enabled){NativeChrome::Chrome::ExtensionButton b;b.icon=e.icon;b.tip=e.name;b.letter=e.name.empty()?L"?":e.name.substr(0,1);DressExtensionButton(b,e.id);chrome.extensionButtons.push_back(b);}
    ExtensionIconsFollow();
    RefreshTools();InvalidateChrome();settingsDrawer.ExtensionsChanged();extensionsPage.Changed();
}
// The toolbar button k → its extension.
const UserExtension* PinnedExtension(int k){int n=0;for(const auto& e:userExtensions)if(e.pinned&&e.enabled){if(n==k)return &e;++n;}return nullptr;}
// ---- Reordering the pinned icons --------------------------------------------------------------------------------------
// Puts the pinned icon `id` in toolbar slot `slot`; the others, unpinned ones included, keep their order.
void MovePinnedExtension(const std::wstring& id,int slot){
    std::vector<int> pins;for(int i=0;i<(int)userExtensions.size();++i)if(userExtensions[i].pinned&&userExtensions[i].enabled)pins.push_back(i);
    int from=-1;for(int k=0;k<(int)pins.size();++k)if(userExtensions[pins[k]].id==id)from=k;
    if(from<0)return;slot=std::clamp(slot,0,(int)pins.size()-1);if(slot==from)return;
    const auto moved=userExtensions[pins[from]];userExtensions.erase(userExtensions.begin()+pins[from]);userExtensions.insert(userExtensions.begin()+pins[slot],moved);
    PublishExtensions();
}
void SaveExtensionOrder(){
    auto records=ExtensionRecords();std::vector<ExtensionRecord> out;
    for(const auto& e:userExtensions){auto r=std::find_if(records.begin(),records.end(),[&](const ExtensionRecord& x){return x.id==e.id;});
        if(r==records.end())out.push_back({e.id,L"",e.pinned});else{out.push_back(*r);records.erase(r);}}
    out.insert(out.end(),records.begin(),records.end());SaveExtensionRecords(out);
}
// A press on a pinned icon; past the drag threshold it moves under the pointer, saved at the release.
struct PinDrag{std::wstring id;POINT start{};int origin=-1;bool active=false;}pinDrag;
void StartPinDrag(int k,POINT at){pinDrag={};if(const auto* e=PinnedExtension(k))pinDrag={e->id,at,k,false};}
// Returns the dragged icon's slot, -1 while it is still a click.
int MovePinDrag(POINT at){
    if(pinDrag.origin<0)return -1;
    if(!pinDrag.active){if(std::abs(at.x-pinDrag.start.x)<std::max<int>(S(6),GetSystemMetrics(SM_CXDRAG)+1))return -1;pinDrag.active=true;}
    const float d=GetDpiForWindow(window)/96.f;float x=at.x/d,y=at.y/d;chrome.Local(x,y);
    int slot=0;for(const auto& r:chrome.regions)if(NativeChrome::IsExtensionButton(r.id)&&x>=r.rect.left)slot=std::max(slot,r.id-NativeChrome::ExtensionButtonBase);
    MovePinnedExtension(pinDrag.id,slot);return slot;
}
// True when a drag was under way (the release is then no click). Not committed: back where it was.
bool EndPinDrag(bool commit){
    const auto drag=pinDrag;pinDrag={};if(!drag.active)return false;
    if(commit)SaveExtensionOrder();else MovePinnedExtension(drag.id,drag.origin);
    return true;
}
std::vector<const UserExtension*> ListedExtensions(){std::vector<const UserExtension*> out;for(const auto& e:userExtensions)if(!e.builtIn)out.push_back(&e);return out;}
void ShowExtensionToast(const std::wstring& message,const std::wstring& detail,bool error){
    namespace CT=NativeChrome::ContextToast;CT::Spec s;s.automationId=L"ExtensionToast";s.subject=L"extension";s.icon=error?CT::Icon::Error:CT::Icon::Success;s.error=error;
    s.message=message;s.detail=detail;s.durationMs=error?8000:4000;contextToast.Show(s,PageScreenRect(),[](bool){});
}
// ---- The popup (action.default_popup) -------------------------------------------------------------------------------
struct ExtensionPopup{HWND hwnd=nullptr;Com<ICoreWebView2Controller> controller;std::wstring id;unsigned job=0;bool wasActive=false;int polls=0;RECT anchor{};int jar=0;/* the container whose page it was opened on */};
ExtensionPopup extensionPopup;
std::map<std::wstring,SIZE> extensionPopupSizes;   // a popup reopens at its last size, shown at once
void ShowExtensionPopup(){auto& p=extensionPopup;if(!p.hwnd||IsWindowVisible(p.hwnd))return;ShowWindow(p.hwnd,SW_SHOW);SetForegroundWindow(p.hwnd);if(p.controller.p)p.controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);}
// The engine dies when the page that asked for a new tab goes while that tab is being made (measured, engine 159:
// NordVPN's « Log in »): the popup leaves the screen at once, its page once no request is waiting (10 s at most).
void DropPopupLater(std::shared_ptr<Com<ICoreWebView2Controller>> page,HWND window,int calm,int left){
    calm=popups.Size()?0:calm+1;if(calm<3&&left>0){DeferAfter(200,[page,window,calm,left]{DropPopupLater(page,window,calm,left-1);});return;}
    (*page)->Close();page->set(nullptr);DestroyWindow(window);
}
void CloseExtensionPopup(){
    auto& p=extensionPopup;++p.job;
    if(p.controller.p&&p.hwnd&&popups.Size()&&!halted){auto page=std::make_shared<Com<ICoreWebView2Controller>>();page->set(p.controller.p);p.controller.set(nullptr);
        HWND h=p.hwnd;p.hwnd=nullptr;p.wasActive=false;ShowWindow(h,SW_HIDE);DropPopupLater(page,h,0,50);return;}
    if(p.controller.p){p.controller->Close();p.controller.set(nullptr);}
    if(p.hwnd){HWND h=p.hwnd;p.hwnd=nullptr;ShowWindow(h,SW_HIDE);DestroyWindow(h);}p.wasActive=false;
}
// The engine's own prompt (chrome.permissions.request: NordPass asks at each copy) is a modal window owned by the popup:
// it takes the activation and disables the popup. Destroying its owner under it loses the answer: the popup waits for it.
bool ExtensionPromptOpen(){return extensionPopup.hwnd&&!IsWindowEnabled(extensionPopup.hwnd);}
void LeaveExtensionPopup(unsigned job,bool prompted=false){
    if(job!=extensionPopup.job||!extensionPopup.hwnd)return;
    if(ExtensionPromptOpen()){DeferAfter(250,[job]{LeaveExtensionPopup(job,true);});return;}
    if(GetForegroundWindow()!=extensionPopup.hwnd&&!(prompted&&SetForegroundWindow(extensionPopup.hwnd)))CloseExtensionPopup();   // answered: back to the popup, unless another application is in front
}
LRESULT CALLBACK ExtensionPopupProc(HWND h,UINT m,WPARAM w,LPARAM l){
    switch(m){
    case WM_ACTIVATE:if(LOWORD(w)==WA_INACTIVE){if(extensionPopup.wasActive&&h==extensionPopup.hwnd)Defer([job=extensionPopup.job]{LeaveExtensionPopup(job);});}else extensionPopup.wasActive=true;return 0;
    case WM_SIZE:if(extensionPopup.controller.p&&h==extensionPopup.hwnd){RECT r;GetClientRect(h,&r);extensionPopup.controller->put_Bounds(r);}return 0;
    case WM_CLOSE:Defer([]{CloseExtensionPopup();});return 0;
    case WM_ERASEBKGND:return 1;
    case WM_KEYDOWN:if(w==VK_ESCAPE){Defer([]{CloseExtensionPopup();});return 0;}break;
    }
    return DefWindowProcW(h,m,w,l);
}
// The popup's own size (its page's), 25..800 × 25..600 like Chrome's, under the icon and right-aligned on it (left-aligned
// when it would leave the screen).
void PlaceExtensionPopup(int cssW,int cssH){
    auto& p=extensionPopup;if(!p.hwnd)return;const UINT dpi=GetDpiForWindow(window);
    const int w=MulDiv(std::clamp(cssW,25,800),dpi,96)+2,h=MulDiv(std::clamp(cssH,25,600),dpi,96)+2;
    MONITORINFO mi{sizeof(mi)};GetMonitorInfoW(MonitorFromRect(&p.anchor,MONITOR_DEFAULTTONEAREST),&mi);
    int x=p.anchor.right-w,y=p.anchor.bottom+MulDiv(4,dpi,96);if(x<mi.rcWork.left)x=std::min<int>(p.anchor.left,mi.rcWork.right-w);x=std::max<int>(x,mi.rcWork.left);if(y+h>mi.rcWork.bottom)y=std::max<int>(mi.rcWork.top,mi.rcWork.bottom-h);
    SetWindowPos(p.hwnd,nullptr,x,y,w,h,SWP_NOZORDER|SWP_NOACTIVATE);
}
// The page lays itself out, often after its scripts ran: its size is read again for 3 s. The width is the page's own
// (max-content, as Chrome's popup sizes itself), not the one the small window first forced on it.
void MeasureExtensionPopup(unsigned job){
    auto& p=extensionPopup;if(job!=p.job||!p.controller.p)return;Com<ICoreWebView2> view;if(FAILED(p.controller->get_CoreWebView2(&view.p))||!view.p)return;
    auto read=Callback<ICoreWebView2ExecuteScriptCompletedHandler,HRESULT,LPCWSTR>([job](HRESULT r,LPCWSTR json)->HRESULT{
        auto& p=extensionPopup;if(job!=p.job)return S_OK;int w=0,h=0;
        if(SUCCEEDED(r)&&json&&swscanf(json,L"[%d,%d]",&w,&h)==2&&w>0&&h>0){PlaceExtensionPopup(w,h);extensionPopupSizes[p.id]={w,h};ShowExtensionPopup();}
        if(++p.polls<12)DeferAfter(250,[job]{MeasureExtensionPopup(job);});return S_OK;});
    view->ExecuteScript(L"(()=>{const d=document.documentElement,b=document.body||d,s=d.style.width;d.style.width='max-content';const w=Math.max(d.getBoundingClientRect().width,b.scrollWidth);d.style.width=s;return [Math.ceil(w),Math.ceil(Math.max(d.scrollHeight,b.scrollHeight,b.offsetHeight))]})()",read);read->Release();
}
// A tab an extension asks for (tabs.create, windows.create, a link of its popup). The engine asks the last page it made,
// often one of ours (a popup, a hidden button page: src/extension-icons.h) and not a tab. From a tab of the same
// container, the new tab is linked: the extension gets its id back, which a sign-in that follows its tab needs (NordVPN).
HRESULT NewWindowRequested(const std::shared_ptr<Tab>& opener,ICoreWebView2NewWindowRequestedEventArgs* a);
HRESULT ExtensionOpens(ICoreWebView2NewWindowRequestedEventArgs* a,int jar){
    LPWSTR u=nullptr;std::wstring uri;if(halted||!a)return S_OK;if(SUCCEEDED(a->get_Uri(&u))&&u){uri=u;CoTaskMemFree(u);}a->put_Handled(TRUE);if(uri.empty())return S_OK;
    auto from=Active();if(WorkspaceParked()||!from||from->closed||from->sandbox||from->hermesSpace||from->container!=jar||!from->view.p)from=nullptr;
    Log(std::wstring(L"EXTENSIONS open a tab")+(from?L"":L" (unlinked)"));
    if(from&&PopupHost::AdmitInitialUri(uri,IsSandboxUri))return NewWindowRequested(from,a);
    Defer([uri,jar]{nextTabContainer=jar;NewTab(uri);nextTabContainer=-1;Select(OwnCount()-1);});return S_OK;
}
std::wstring PopupTabsShim(const std::wstring& pageUrl){
    return L"" FAE_WINDOW_GUARD FAE_ACTION_TOLD L"(()=>{globalThis.__faeTab="+Vault::JsonString(pageUrl)+L";const T=chrome&&chrome.tabs;if(!T||!T.query)return;const own=T.query.bind(T);"   // __faeTab: src/side-panel.h keeps it on the tab in front
           L"const pick=async q=>{const url=globalThis.__faeTab;if(!url||!q||!q.active||!(q.currentWindow||q.lastFocusedWindow||q.windowId===-2))return own(q);"
           L"const me=chrome.windows?(await chrome.windows.getCurrent()).id:-1,r={...q};delete r.currentWindow;delete r.lastFocusedWindow;if(r.windowId===-2)delete r.windowId;"
           L"const all=(await own(r)).filter(t=>t.windowId!==me),hit=all.filter(t=>t.url===url||t.pendingUrl===url);"
           L"return hit.length?hit.sort((a,b)=>(b.lastAccessed||0)-(a.lastAccessed||0)).slice(0,1):own(q);};"
           L"T.query=(q,cb)=>{const p=pick(q);if(typeof cb==='function'){p.then(cb,()=>cb([]));return;}return p;};"
           L"T.getCurrent=cb=>{if(typeof cb==='function'){cb(undefined);return;}return Promise.resolve(undefined);};})();";   // a popup is no tab (Chrome: undefined)
}
void OpenExtensionPopup(const UserExtension& e,RECT anchor){
    if(ExtensionPromptOpen()){SetForegroundWindow(GetWindow(extensionPopup.hwnd,GW_ENABLEDPOPUP));return;}
    CloseExtensionPopup();if(!environment.p||e.popup.empty())return;
    static bool registered=false;if(!registered){WNDCLASSW wc{};wc.lpfnWndProc=ExtensionPopupProc;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"FaeExtensionPopup";wc.hCursor=LoadCursor(nullptr,IDC_ARROW);RegisterClassW(&wc);registered=true;}
    auto& p=extensionPopup;p.id=e.id;p.anchor=anchor;p.polls=0;const unsigned job=++p.job;
    p.hwnd=CreateWindowExW(WS_EX_TOOLWINDOW,L"FaeExtensionPopup",e.name.c_str(),WS_POPUP|WS_BORDER,anchor.left,anchor.bottom,50,50,window,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!p.hwnd)return;NativeUI::RoundNatively(p.hwnd);PlaceExtensionPopup(25,25);
    const std::wstring url=L"chrome-extension://"+e.id+L"/"+e.popup;
    std::wstring target;if(auto t=Active();t&&!t->home)target=t->uri;
    auto created=Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler,HRESULT,ICoreWebView2Controller*>([job,url,target](HRESULT hr,ICoreWebView2Controller* c)->HRESULT{
        auto& p=extensionPopup;if(job!=p.job||!p.hwnd||halted){if(c)c->Close();return S_OK;}
        if(FAILED(hr)||!c){Log(L"EXTENSIONS popup: no WebView");CloseExtensionPopup();return S_OK;}
        p.controller.set(c);RECT r;GetClientRect(p.hwnd,&r);c->put_Bounds(r);c->put_IsVisible(TRUE);
        Com<ICoreWebView2> view;if(FAILED(c->get_CoreWebView2(&view.p))||!view.p){CloseExtensionPopup();return S_OK;}
        EventRegistrationToken token{};
        auto done=Callback<ICoreWebView2NavigationCompletedEventHandler,ICoreWebView2*,ICoreWebView2NavigationCompletedEventArgs*>([job](ICoreWebView2*,ICoreWebView2NavigationCompletedEventArgs* a)->HRESULT{
            BOOL ok=FALSE;if(a)a->get_IsSuccess(&ok);if(!ok)Log(L"EXTENSIONS popup page did not load");MeasureExtensionPopup(job);return S_OK;});
        view->add_NavigationCompleted(done,&token);done->Release();
        auto closing=Callback<ICoreWebView2WindowCloseRequestedEventHandler,ICoreWebView2*,IUnknown*>([](ICoreWebView2*,IUnknown*)->HRESULT{Defer([]{CloseExtensionPopup();});return S_OK;});
        view->add_WindowCloseRequested(closing,&token);closing->Release();
        // A link or window.open from the popup: a tab of this window (the popup closes, as Chrome's does).
        auto opening=Callback<ICoreWebView2NewWindowRequestedEventHandler,ICoreWebView2*,ICoreWebView2NewWindowRequestedEventArgs*>([](ICoreWebView2*,ICoreWebView2NewWindowRequestedEventArgs* a)->HRESULT{
            const int jar=extensionPopup.jar;const HRESULT r=ExtensionOpens(a,jar);Defer([]{CloseExtensionPopup();});return r;});
        view->add_NewWindowRequested(opening,&token);opening->Release();
        auto keys=Callback<ICoreWebView2AcceleratorKeyPressedEventHandler,ICoreWebView2Controller*,ICoreWebView2AcceleratorKeyPressedEventArgs*>([](ICoreWebView2Controller*,ICoreWebView2AcceleratorKeyPressedEventArgs* a)->HRESULT{
            UINT key=0;COREWEBVIEW2_KEY_EVENT_KIND kind;a->get_VirtualKey(&key);a->get_KeyEventKind(&kind);if(key==VK_ESCAPE&&kind==COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN){a->put_Handled(TRUE);Defer([]{CloseExtensionPopup();});}return S_OK;});
        c->add_AcceleratorKeyPressed(keys,&token);keys->Release();
        // WebView2 makes this popup a window of its own: « the active tab of the current window » is the popup itself.
        // Before the page's scripts, that query is pointed at Fae's active tab (found by its address).
        // The script counts only once added: the page is opened after that.
        auto added=Callback<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler,HRESULT,LPCWSTR>([job,url](HRESULT,LPCWSTR)->HRESULT{
            auto& p=extensionPopup;Com<ICoreWebView2> v;if(job==p.job&&p.controller.p&&SUCCEEDED(p.controller->get_CoreWebView2(&v.p))&&v.p)v->Navigate(url.c_str());return S_OK;});
        if(FAILED(view->AddScriptToExecuteOnDocumentCreated(PopupTabsShim(target).c_str(),added)))view->Navigate(url.c_str());added->Release();
        if(const auto known=extensionPopupSizes.find(p.id);known!=extensionPopupSizes.end()){PlaceExtensionPopup(known->second.cx,known->second.cy);ShowExtensionPopup();}
        else DeferAfter(600,[job=p.job]{if(job==extensionPopup.job)ShowExtensionPopup();});   // the page keeps the engine's focus until a click: « the last focused window's tab » stays the page's
        return S_OK;});
    p.jar=privateWindow?0:ActiveContainer();
    if(FAILED(PageController(p.hwnd,p.jar,created))){Log(L"EXTENSIONS popup: no controller");CloseExtensionPopup();}created->Release();
    Log(L"EXTENSIONS popup "+e.id);
}
void OpenExtensionOptions(const UserExtension& e){if(e.options.empty())return;NewTab(L"chrome-extension://"+e.id+L"/"+e.options);Select(OwnCount()-1);Log(L"EXTENSIONS options "+e.id);}
void OpenExtensionPanel(const UserExtension& e){SidePanel::Open(L"chrome-extension://"+e.id+L"/"+e.sidePanel,e.name);}
// Click on an extension (toolbar, menu): its popup, else its side panel, else its options page.
void ActivateExtension(const UserExtension& e,RECT anchor){if(!e.popup.empty())OpenExtensionPopup(e,anchor);else if(!e.sidePanel.empty())OpenExtensionPanel(e);else OpenExtensionOptions(e);}
// ---- Enable, remove, install ---------------------------------------------------------------------------------------
void EnableExtension(std::wstring id,bool on){
    if(!on&&extensionPopup.id==id)CloseExtensionPopup();
    WithOwnExtensions([id,on](ICoreWebView2BrowserExtensionList* list,Com<ICoreWebView2Profile7>,std::function<void()> release){
        auto ext=FindExtension(list,id);if(!ext.p){release();return;}
        auto done=Callback<ICoreWebView2BrowserExtensionEnableCompletedHandler,HRESULT>([id,on,release](HRESULT hr)->HRESULT{Log(std::wstring(L"EXTENSIONS ")+(on?L"enabled ":L"disabled ")+id+(FAILED(hr)?L" (failed)":L""));release();ExtensionIconsDrop(id);ExtensionsDiffer();return S_OK;});
        if(FAILED(ext->Enable(on?TRUE:FALSE,done)))release();done->Release();});
}
void RemoveUserExtension(std::wstring id){
    std::wstring name=id;for(const auto& e:userExtensions)if(e.id==id)name=e.name;
    if(extensionPopup.id==id)CloseExtensionPopup();
    WithOwnExtensions([id,name](ICoreWebView2BrowserExtensionList* list,Com<ICoreWebView2Profile7>,std::function<void()> release){
        auto ext=FindExtension(list,id);
        auto forget=[id,name,release](bool ok){release();
            auto records=ExtensionRecords();std::wstring folder;records.erase(std::remove_if(records.begin(),records.end(),[&](const ExtensionRecord& r){if(r.id!=id)return false;folder=r.folder;return true;}),records.end());SaveExtensionRecords(records);
            if(!folder.empty())RemoveFolderLater(folder);ExtensionUpdate::Forget(ExtensionsRoot(),id);DeleteFileW((dataDir+L"\\extension-settings\\"+id).c_str());Log(L"EXTENSIONS removed "+id+(ok?L"":L" (engine refused)"));
            ShowExtensionToast(TRF(extension_removed,name),L"",false);ExtensionsDiffer();};
        if(!ext.p){forget(true);return;}
        auto done=Callback<ICoreWebView2BrowserExtensionRemoveCompletedHandler,HRESULT>([forget](HRESULT hr)->HRESULT{forget(SUCCEEDED(hr));return S_OK;});
        if(FAILED(ext->Remove(done)))forget(false);done->Release();});
}
void ApplyTheme(const std::wstring& folder,bool announce);
// Gives the engine an unpacked folder; `expected`: the id the CRX gives (a previous install of it is replaced first).
void AddUserExtension(std::wstring folder,std::wstring expected,std::wstring label,bool owned){
    auto failed=[label,folder,owned](const std::wstring& why){ShowExtensionToast(TRF(extension_install_failed,label),why,true);if(owned)RemoveFolderLater(folder);};
    EP::Manifest m;std::string error;
    if(!EP::ReadManifest(folder,m,error)){Log(L"EXTENSIONS manifest unreadable: "+EP::Widen(error));failed(TR(extension_failed_package));return;}
    if(m.theme){ApplyTheme(folder,true);return;}
    WithOwnExtensions([folder,expected,label,failed](ICoreWebView2BrowserExtensionList* list,Com<ICoreWebView2Profile7> profile,std::function<void()> release){
        if(!list||!profile.p){release();failed(TR(extension_failed_engine));return;}
        auto add=[folder,label,failed,profile,release]{
            auto done=Callback<ICoreWebView2ProfileAddBrowserExtensionCompletedHandler,HRESULT,ICoreWebView2BrowserExtension*>([folder,label,failed,release](HRESULT hr,ICoreWebView2BrowserExtension* ext)->HRESULT{
                release();LPWSTR id=nullptr;
                if(FAILED(hr)||!ext||FAILED(ext->get_Id(&id))||!id){wchar_t code[16];swprintf(code,16,L"0x%08lX",(unsigned long)hr);Log(std::wstring(L"EXTENSIONS install refused by the engine ")+code);failed(TR(extension_failed_engine));return S_OK;}
                const std::wstring x=id;CoTaskMemFree(id);std::wstring name=label;LPWSTR n=nullptr;if(SUCCEEDED(ext->get_Name(&n))&&n){name=n;CoTaskMemFree(n);}
                auto records=ExtensionRecords();std::wstring previous;bool found=false;
                for(auto& r:records)if(r.id==x){previous=r.folder;r.folder=folder;found=true;}
                if(!found)records.push_back({x,folder,true});SaveExtensionRecords(records);
                if(!previous.empty()&&_wcsicmp(previous.c_str(),folder.c_str())!=0)DeferAfter(20000,[previous]{if(!halted)RemoveFolderLater(previous);});   /* the containers still run it until they follow; else swept at the next start */
                ExtensionUpdate::Forget(ExtensionsRoot(),x);   // what an update left waiting is for the former folder
                Log(L"EXTENSIONS installed "+x);ShowExtensionToast(TRF(extension_installed,name),L"",false);ExtensionIconsDrop(x);ExtensionsDiffer();return S_OK;});
            if(FAILED(profile->AddBrowserExtension(folder.c_str(),done))){release();Log(L"EXTENSIONS AddBrowserExtension call failed");failed(TR(extension_failed_engine));}done->Release();};
        // Already there: added over itself, never removed first. Remove erases its data (chrome.storage, IndexedDB), and
        // the engine takes another folder with the same id as a new version (measured, engine 159).
        Log((FindExtension(list,expected).p?L"EXTENSIONS replacing ":L"EXTENSIONS adding ")+folder.substr(folder.rfind(L'\\')+1));
        if(!expected.empty()&&extensionPopup.id==expected)CloseExtensionPopup();
        add();});
}
#ifndef BROWSER_CHANNEL_RELEASE
// Tests (tests/ui/extensions_e2e.py): the lines « on|off|remove <id> », « add <folder> » of this file, run once each.
void ExtensionTestSteps(){
    wchar_t file[512]{};const DWORD n=GetEnvironmentVariableW(L"BROWSER_TEST_EXTENSION_STEPS",file,512);if(!n||n>=512||halted)return;
    std::string text;if(EP::ReadFile(file,text,1u<<16)&&!text.empty()&&DeleteFileW(file)){std::istringstream lines(text);
        for(std::string line;std::getline(lines,line);){const size_t at=line.find(' ');if(at==std::string::npos)continue;const std::string what=line.substr(0,at);const std::wstring to=EP::Widen(line.substr(at+1));
            if(what=="add")AddUserExtension(to,L"",L"test",false);else if(what=="remove")RemoveUserExtension(to);else EnableExtension(to,what=="on");}}
    DeferAfter(300,[]{ExtensionTestSteps();});
}
#endif
// Off the UI thread: download (store), read, unpack, key; the UI thread polls `done` (as the ad blocker's folder).
struct ExtensionJob{std::atomic<bool> done{false};std::wstring storeId,crx,label,folder,id;int failure=0;};   // 1 download, 2 package
std::wstring EngineVersion(){LPWSTR v=nullptr;std::wstring s=L"143.0.0.0";if(environment.p&&SUCCEEDED(environment->get_BrowserVersionString(&v))&&v){s=v;CoTaskMemFree(v);}const size_t sp=s.find(L' ');if(sp!=std::wstring::npos)s.resize(sp);return s;}
void InstallExtensionPoll(std::shared_ptr<ExtensionJob> job){
    if(halted)return;if(!job->done.load(std::memory_order_acquire)){DeferAfter(100,[job]{InstallExtensionPoll(job);});return;}
    contextToast.Hide(L"ExtensionProgress");
    if(job->failure){Log(L"EXTENSIONS install failed ("+std::to_wstring(job->failure)+L")");ShowExtensionToast(TRF(extension_install_failed,job->label),job->failure==1?TR(extension_failed_download):TR(extension_failed_package),true);return;}
    AddUserExtension(job->folder,job->id,job->label,true);
}
void InstallExtension(std::wstring storeId,std::wstring crx,std::wstring label){
    if(!UserExtensionsAvailable())return;
    auto job=std::make_shared<ExtensionJob>();job->storeId=storeId;job->crx=crx;job->label=label.empty()?storeId:label;
    namespace CT=NativeChrome::ContextToast;CT::Spec s;s.automationId=L"ExtensionProgress";s.subject=L"extension";s.icon=CT::Icon::Progress;s.message=TRF(extension_installing,job->label);s.durationMs=0;s.closable=false;contextToast.Show(s,PageScreenRect(),[](bool){});
    const std::wstring root=ExtensionsRoot(),version=EngineVersion();
    Log(L"EXTENSIONS install started"+(storeId.empty()?std::wstring(L" (file)"):L" "+storeId));
    auto work=[job,root,version]{
        CreateDirectoryW(root.c_str(),nullptr);std::string bytes;
        if(!job->storeId.empty()){
            // The store's package over https (redirects followed, never to http; no cookie, no credentials), at most 256 MB.
            HINTERNET session=ImportIcons::OpenSession();
            bytes=ImportIcons::Get(session,EP::CrxUrl(job->storeId,version),256u<<20,false,L"application/x-chrome-extension,*/*;q=0.5");   // i18n-exempt: HTTP header value
            ImportIcons::CloseSession(session);
            if(bytes.empty()){job->failure=1;job->done.store(true,std::memory_order_release);return;}
        }else if(!EP::ReadFile(job->crx,bytes,256u<<20)){job->failure=2;job->done.store(true,std::memory_order_release);return;}
        EP::Crx crx;std::string error;EP::Manifest m;
        if(!EP::ParseCrx(bytes,crx,error)||(!job->storeId.empty()&&EP::Widen(crx.id)!=job->storeId)){job->failure=2;job->done.store(true,std::memory_order_release);return;}
        const std::wstring id=EP::Widen(crx.id),staging=root+L"\\.unpack-"+id;std::error_code ec;std::filesystem::remove_all(std::filesystem::path(staging),ec);
        if(!EP::ExtractZip(bytes,crx.zip,staging,error)||!EP::ReadManifest(staging,m,error)||!EP::AddKey(staging,crx.key)){std::filesystem::remove_all(std::filesystem::path(staging),ec);job->failure=2;job->done.store(true,std::memory_order_release);return;}
        EP::WrapWorker(staging);
        std::wstring version;for(wchar_t c:EP::Widen(m.version))if(iswalnum(c)||c==L'.')version+=c;
        std::wstring folder=root+L"\\"+id+L"-"+version;
        for(int n=2;GetFileAttributesW(folder.c_str())!=INVALID_FILE_ATTRIBUTES&&n<50;++n){std::filesystem::remove_all(std::filesystem::path(folder),ec);if(GetFileAttributesW(folder.c_str())==INVALID_FILE_ATTRIBUTES)break;folder=root+L"\\"+id+L"-"+version+L"-"+std::to_wstring(n);}
        if(!MoveFileW(staging.c_str(),folder.c_str())){std::filesystem::remove_all(std::filesystem::path(staging),ec);job->failure=2;job->done.store(true,std::memory_order_release);return;}
        job->folder=folder;job->id=id;if(job->label==job->storeId||job->label.empty())job->label=EP::Widen(EP::Localized(folder,m,ExtensionLanguage(),m.name));
        job->done.store(true,std::memory_order_release);};
    try{std::thread(work).detach();}catch(...){work();}
    InstallExtensionPoll(job);
}
bool IsCrxPath(const std::wstring& path){return path.size()>4&&_wcsicmp(path.c_str()+path.size()-4,L".crx")==0;}
std::wstring FileLabel(const std::wstring& path){return std::filesystem::path(path).stem().wstring();}
// A .crx dropped on the page (file:///…crx): installed instead of opened. True when the navigation was taken.
bool ExtensionCrxNavigation(ICoreWebView2NavigationStartingEventArgs* args,const std::wstring& uri){
    if(!UserExtensionsAvailable()||uri.rfind(L"file:///",0)!=0||!IsCrxPath(uri))return false;
    wchar_t path[MAX_PATH*2];DWORD n=MAX_PATH*2;if(FAILED(PathCreateFromUrlW(uri.c_str(),path,&n,0)))return false;
    args->put_Cancel(TRUE);const std::wstring file=path;Defer([file]{InstallExtension(L"",file,FileLabel(file));});return true;
}
// ---- The Chrome Web Store page: « Ajouter à Fae » ------------------------------------------------------------------
std::wstring storeOffered;unsigned storeOfferedTab=0;
void OfferStoreInstall(){
    if(!UserExtensionsAvailable()||WorkspaceParked())return;auto t=Active();if(!t)return;
    const std::wstring id=EP::StoreIdFromUrl(t->uri);if(id.empty()){if(t->serial==storeOfferedTab&&!storeOffered.empty()){storeOffered.clear();contextToast.Hide(L"StoreOffer");}return;}
    std::wstring name=t->title;for(auto& c:name)if(c==L'\u00a0'||c==L'\u202f')c=L' ';   // the store writes « Chrome\u00a0Web\u00a0Store »
    bool named=false;for(const wchar_t* suffix:{L" - Chrome Web Store",L" \u2013 Chrome Web Store"}){const size_t at=name.rfind(suffix);if(at!=std::wstring::npos&&at+wcslen(suffix)==name.size()){name.resize(at);named=true;break;}}
    if(name.empty()||!named)return;   // the page's title is not this extension's yet
    if(id==storeOffered&&t->serial==storeOfferedTab)return;storeOffered=id;storeOfferedTab=t->serial;
    namespace CT=NativeChrome::ContextToast;CT::Spec s;s.automationId=L"StoreOffer";s.subject=L"extension";s.icon=CT::Icon::Info;s.message=TRF(store_offer,name);s.action=TR(store_offer_action);s.durationMs=0;
    contextToast.Show(s,PageScreenRect(),[id,name](bool acted){if(acted)InstallExtension(id,L"",name);});
}
// ---- Pickers ---------------------------------------------------------------------------------------------------------
std::wstring PickPath(bool folder){
    std::wstring out;IFileOpenDialog* d=nullptr;if(FAILED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&d)))||!d)return out;
    FILEOPENDIALOGOPTIONS o=0;d->GetOptions(&o);d->SetOptions(o|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST|(folder?FOS_PICKFOLDERS:FOS_FILEMUSTEXIST));
    d->SetTitle(folder?TR(extension_pick_folder):TR(extension_pick_crx));
    COMDLG_FILTERSPEC types[]={{TR(extension_pick_crx),L"*.crx"}};if(!folder)d->SetFileTypes(1,types);
    IShellItem* item=nullptr;if(SUCCEEDED(d->Show(window))&&SUCCEEDED(d->GetResult(&item))&&item){LPWSTR p=nullptr;if(SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&p))&&p){out=p;CoTaskMemFree(p);}item->Release();}
    d->Release();return out;
}
void LoadUnpackedExtension(){const auto folder=PickPath(true);if(folder.empty())return;AddUserExtension(folder,L"",FileLabel(folder),false);}
void InstallCrxFile(){const auto file=PickPath(false);if(!file.empty())InstallExtension(L"",file,FileLabel(file));}
// ---- Toolbar commands ------------------------------------------------------------------------------------------------
void ShowExtensionsManager(){settingsDrawer.ExtensionsChanged();ShowSettingsAt(NativeChrome::SettingsUI::View::Extensions);}
// The puzzle's panel (src/extension-sheet.h): Fae's blocker, the extensions, the page scripts, and what Brave still has.
std::vector<UserExtension> BraveExtensions();   // src/browser-import-integration.h; a worker's job (manifests read on disk)
struct ScriptRow{std::wstring name;bool on;};std::vector<ScriptRow> UserScriptRows();bool UserScriptCommand(int id);extern const int ScriptCommand;   // src/user-scripts-host.h
struct BraveFound{std::mutex lock;std::vector<UserExtension> all;bool reading=false;};std::shared_ptr<BraveFound> braveFound=std::make_shared<BraveFound>();
std::vector<UserExtension> BraveMissing(){std::vector<UserExtension> v;{std::lock_guard<std::mutex> hold(braveFound->lock);v=braveFound->all;}
    v.erase(std::remove_if(v.begin(),v.end(),[](const UserExtension& b){return std::any_of(userExtensions.begin(),userExtensions.end(),[&](const UserExtension& u){return u.id==b.id;});}),v.end());return v;}
void ReadBraveExtensions(){
    if(privateWindow)return;{std::lock_guard<std::mutex> hold(braveFound->lock);if(braveFound->reading)return;braveFound->reading=true;}
    std::thread([found=braveFound,to=sheet.Handle()]{auto all=BraveExtensions();bool changed;{std::lock_guard<std::mutex> hold(found->lock);changed=found->all.size()!=all.size();found->all=std::move(all);found->reading=false;}if(changed)PostMessageW(to,NativeChrome::Sheet::RefreshMessage,0,0);}).detach();
}
UserExtension* ExtensionAt(int i){return i>=0&&i<(int)userExtensions.size()?&userExtensions[i]:nullptr;}
std::vector<int> extensionOrder;   // the panel's rows: an extension's index, or -1-k for a page script
std::vector<NativeChrome::ExtensionSheet::Item> ExtensionPanelItems(){
    std::vector<NativeChrome::ExtensionSheet::Item> out;extensionOrder.clear();
    if(settings.adBlocker==BrowserSettings::AdBlocker::Ubol){NativeChrome::ExtensionSheet::Item i;i.name=AdBlockName;i.detail=TR(extension_builtin_short);i.on=settings.adBlock;i.card=true;int at=-1;for(size_t k=0;k<userExtensions.size();++k)if(userExtensions[k].builtIn){at=(int)k;i.icon=userExtensions[k].icon;i.opens=i.more=settings.adBlock;}
        out.push_back(i);extensionOrder.push_back(at<0?1000000:at);}
    for(size_t k=0;k<userExtensions.size();++k){const auto& e=userExtensions[k];if(e.builtIn)continue;NativeChrome::ExtensionSheet::Item i;i.name=e.name;i.icon=e.icon;i.on=e.enabled;i.more=true;i.opens=e.enabled&&(!e.popup.empty()||!e.sidePanel.empty()||!e.options.empty());
        const auto update=ExtensionUpdateOf(e.id);i.detail=update==NativeChrome::SettingsUI::ExtensionUpdateState::Ready?TR(extension_update_ready):update==NativeChrome::SettingsUI::ExtensionUpdateState::Rights?TR(extension_update_rights):!e.enabled?TR(extension_off):e.version.empty()?std::wstring():TRF(extension_version,e.version);out.push_back(i);extensionOrder.push_back((int)k);}
    int k=0;for(const auto& s:UserScriptRows()){NativeChrome::ExtensionSheet::Item i;i.name=s.name;i.detail=TR(script_detail);i.on=s.on;i.more=true;out.push_back(i);extensionOrder.push_back(-1-k++);}
    return out;
}
void ExtensionMenuFor(const UserExtension& e,POINT at,const RECT* anchor,bool keyboard){
    std::vector<CM::Item> items;if(!e.options.empty())items.push_back(CM::With(CM::Command(1,TR(extension_options)),L"reg"));if(!e.sidePanel.empty())items.push_back(CM::With(CM::Command(5,TR(extension_side_panel)),L"cote"));
    if(e.enabled)items.push_back(CM::With(CM::Command(2,e.pinned?TR(extension_unpin):TR(extension_pin_action)),L"epingle"));if(!e.builtIn){auto r=CM::With(CM::Command(3,TR(extension_remove)),L"corbeille");r.danger=true;items.push_back(CM::Separator());items.push_back(r);}
    switch(contextMenu.Track(items,at,anchor,keyboard,motion.ReducedMotion())){case 1:extensionsPanel.Hide(false,true);OpenExtensionOptions(e);break;case 2:SetExtensionPinned(e.id,!e.pinned);break;case 3:RemoveUserExtension(e.id);break;case 5:extensionsPanel.Hide(false,true);OpenExtensionPanel(e);break;default:break;}
}
void ExtensionsMenu(bool keyboard){
    if(extensionsPanel.Open()){extensionsPanel.Hide(keyboard,true);return;}
    static bool bound=false;if(!bound){bound=true;NativeChrome::ExtensionSheet::Hooks h;
        h.list=ExtensionPanelItems;h.brave=[]{ReadBraveExtensions();return (int)BraveMissing().size();};h.manage=[]{Defer([]{extensionsPanel.Hide(false,true);ShowExtensionsManager();});};
        h.add=[]{Defer([]{extensionsPanel.Hide(false,true);NewTab(L"https://chromewebstore.google.com/");Select(OwnCount()-1);});};
        h.turn=[](int i,bool on){if(i>=(int)extensionOrder.size())return;const int k=extensionOrder[i];if(k<0){UserScriptCommand(ScriptCommand+(-1-k)*2);return;}if(const auto* e=ExtensionAt(k);e&&!e->builtIn){EnableExtension(e->id,on);return;}settings.adBlock=on;SettingChanged(BrowserSettings::Change::AdBlock);};
        h.open=[](int i){if(i>=(int)extensionOrder.size()||extensionOrder[i]<0)return;if(const auto* e=ExtensionAt(extensionOrder[i])){const auto copy=*e;extensionsPanel.Hide(false,true);ActivateExtension(copy,BarAnchor(NativeChrome::ExtensionsMenuId));}};
        h.menu=[](int i,POINT at,const RECT* anchor,bool keyboard){if(i>=(int)extensionOrder.size())return;const int k=extensionOrder[i];if(k<0){auto r=CM::With(CM::Command(1,TR(script_remove)),L"corbeille");r.danger=true;if(contextMenu.Track({r},at,anchor,keyboard,motion.ReducedMotion())==1){UserScriptCommand(ScriptCommand+(-1-k)*2+1);extensionsPage.Changed();}return;}if(const auto* e=ExtensionAt(k)){const auto copy=*e;ExtensionMenuFor(copy,at,anchor,keyboard);}};
        h.fromBrave=[](const RECT& r,bool keyboard){const auto brave=BraveMissing();std::vector<CM::Item> items;for(size_t i=0;i<brave.size();++i)items.push_back(CM::Command((int)i+1,NativeUI::EscapeMenuText(brave[i].name)));if(items.empty())return;const int chosen=contextMenu.Track(items,{r.left,r.bottom},&r,keyboard,motion.ReducedMotion());
            if(chosen>0&&chosen<=(int)brave.size()){extensionsPanel.Hide(false,true);NewTab(L"https://chromewebstore.google.com/detail/"+brave[chosen-1].id);Select(OwnCount()-1);Log(L"EXTENSIONS store page of a Brave extension");}};
        extensionsPage.Bind(std::move(h));}
    FocusAnchor(L"extensions");DrawerOpening();CloseOtherDrawers();CloseAudioDrawer();chrome.latched=NativeChrome::ExtensionsMenuId;InvalidateChrome();extensionsPanel.Show(keyboard);SyncDrawerReserve();
}
// Right click on a pinned extension's button.
void ExtensionButtonMenu(int k){
    const auto* p=PinnedExtension(k);if(!p)return;const auto e=*p;
    std::vector<CM::Item> items;if(!e.options.empty())items.push_back(CM::Command(1,TR(extension_options)));if(!e.sidePanel.empty())items.push_back(CM::Command(5,TR(extension_side_panel)));
    // The drag's keyboard and screen reader equivalent.
    items.push_back(CM::Command(6,TR(extension_move_left),L"",k>0));items.push_back(CM::Command(7,TR(extension_move_right),L"",PinnedExtension(k+1)!=nullptr));
    items.push_back(CM::Command(2,TR(extension_unpin)));if(!e.builtIn)items.push_back(CM::Command(3,TR(extension_remove)));
    items.push_back(CM::Separator());items.push_back(CM::Command(4,TR(extensions_manage)));
    switch(ShowMenu(items,NativeChrome::ExtensionButtonBase+k)){case 1:OpenExtensionOptions(e);break;case 2:SetExtensionPinned(e.id,false);break;case 3:RemoveUserExtension(e.id);break;case 4:ShowExtensionsManager();break;case 5:OpenExtensionPanel(e);break;case 6:MovePinnedExtension(e.id,k-1);SaveExtensionOrder();break;case 7:MovePinnedExtension(e.id,k+1);SaveExtensionOrder();break;default:break;}
}
// From Command / ExtraCommand: true when `cmd` was an extensions button.
bool ExtensionCommand(int cmd){
    if(cmd==NativeChrome::ExtensionsMenuId){if(extensionsDismissClick){extensionsDismissClick=false;return true;}ExtensionsMenu(KeyboardAnchor()!=0||keyboardModality);return true;}
    if(NativeChrome::IsExtensionButton(cmd)){if(const auto* e=PinnedExtension(cmd-NativeChrome::ExtensionButtonBase)){const auto copy=*e;ActivateExtension(copy,RegionScreen(cmd));}return true;}
    return false;
}
// ---- Réglages › Extensions ----------------------------------------------------------------------------------------
std::vector<NativeChrome::SettingsUI::ExtensionItem> ExtensionItems(){
    std::vector<NativeChrome::SettingsUI::ExtensionItem> out;
    for(const auto* e:ListedExtensions())out.push_back({e->name,e->version,e->enabled,!e->options.empty(),e->pinned,!e->popup.empty(),ExtensionUpdateOf(e->id),e->icon});
    return out;
}
void ExtensionAction(int index,int action){
    using D=NativeChrome::SettingsUI::Drawer;const auto listed=ListedExtensions();if(index<0||index>=(int)listed.size())return;const auto e=*listed[index];
    switch(action){
    case D::ExtToggle:EnableExtension(e.id,!e.enabled);break;
    case D::ExtOptions:OpenExtensionOptions(e);break;
    case D::ExtPopup:{RECT r=RegionScreen(NativeChrome::ExtensionsMenuId);OpenExtensionPopup(e,r);break;}
    case D::ExtPin:SetExtensionPinned(e.id,!e.pinned);break;
    case D::ExtRemove:RemoveUserExtension(e.id);break;
    case D::ExtRights:ReviewExtensionRights(e.id);break;
    default:break;
    }
}
// ---- Themes and the personalisation file ----------------------------------------------------------------------------
std::wstring ThemeMarker(){return dataDir+L"\\theme";}
std::wstring UserLookFile(){return dataDir+L"\\fae-theme.json";}
std::wstring themeFolder;ChromeTheme::Theme activeTheme;bool themeActive=false;
ChromeTheme::User userLook;bool userLookActive=false;ULONGLONG userLookStamp=0;bool lookAccent=false;
// An image's average colour (a theme's frame or toolbar image without its colour).
std::optional<ChromeTheme::Rgb> AverageImage(const std::wstring& path){
    IWICImagingFactory* wic=nullptr;std::optional<ChromeTheme::Rgb> out;if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&wic)))||!wic)return out;
    IWICBitmapDecoder* dec=nullptr;IWICBitmapFrameDecode* frame=nullptr;IWICFormatConverter* conv=nullptr;
    if(SUCCEEDED(wic->CreateDecoderFromFilename(path.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnLoad,&dec))&&SUCCEEDED(dec->GetFrame(0,&frame))&&SUCCEEDED(wic->CreateFormatConverter(&conv))&&SUCCEEDED(conv->Initialize(frame,GUID_WICPixelFormat32bppBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom))){
        UINT w=0,h=0;conv->GetSize(&w,&h);if(w&&h&&(unsigned long long)w*h<=(64ull<<20)){std::vector<BYTE> px((size_t)w*h*4);if(SUCCEEDED(conv->CopyPixels(nullptr,w*4,(UINT)px.size(),px.data()))){
            double r=0,g=0,b=0,a=0;for(size_t i=0;i<px.size();i+=4){const double k=px[i+3]/255.0;b+=px[i]*k;g+=px[i+1]*k;r+=px[i+2]*k;a+=k;}
            if(a>0)out=ChromeTheme::Rgb{float(r/a/255),float(g/a/255),float(b/a/255)};}}}
    if(conv)conv->Release();if(frame)frame->Release();if(dec)dec->Release();wic->Release();return out;
}
std::wstring ThemeName(){return themeActive?activeTheme.name:L"";}
void RefreshHomeTabs();
std::optional<NativeChrome::Design::Rgb> HomeThemeInk(const char* key){
    if(userLookActive)if(const auto it=userLook.colors.find(key);it!=userLook.colors.end())return NativeChrome::Design::Rgb{it->second.r,it->second.g,it->second.b};
    return std::nullopt;
}
// Builds the look from what is active and lays it on the interface (every surface reads it at its next paint).
void ApplyLook(){
    namespace Dz=NativeChrome::Design;
    const float before[]={Dz::Radius::control,Dz::Radius::field,Dz::Radius::panel,Dz::Radius::popup};
    const auto look=ChromeTheme::Build(themeActive?&activeTheme:nullptr,userLookActive?&userLook:nullptr,AverageImage);
    Dz::Palette::Current()=look.live;++Dz::Palette::Generation();Dz::Danger::Set(look.live.danger);chrome.themeFrameImage=look.frameImage;
    Dz::Radius::control=look.radius[0];Dz::Radius::field=look.radius[1];Dz::Radius::panel=look.radius[2];Dz::Radius::popup=look.radius[3];Dz::Size::PinSize(look.pinned);NativeChrome::Motion::TabSleep::lookTheme=look.sleeping;
    if(Dz::FontFamily()!=look.fontFamily||Dz::FontScale()!=look.fontScale){Dz::FontFamily()=look.fontFamily;Dz::FontScale()=look.fontScale;++Dz::FontGeneration();}
    if(look.live.peach>=0){Dz::Accent::Set((unsigned long)look.live.peach);Dz::Accent::SetInk((unsigned long)look.live.peach);lookAccent=true;}
    else if(lookAccent){Dz::Accent::Set(settings.accent);Dz::Accent::SetInk(settings.accent);lookAccent=false;}
    if(!std::equal(std::begin(before),std::end(before),std::begin(look.radius))&&window&&!halted)Layout();   // the page keeps corners of its own
    FullscreenCorners(InFullscreen());   // and so does the window; its border is light or dark with the theme
    chrome.DropFade();if(address)InvalidateRect(address,nullptr,TRUE);
    if(window){DeleteObject(paper);paper=CreateSolidBrush(BG());SetClassLongPtrW(window,GCLP_HBRBACKGROUND,(LONG_PTR)paper);}
    RefreshTools();InvalidateRect(window,nullptr,FALSE);settingsDrawer.ExtensionsChanged();
    RefreshHomeTabs();   // the home page follows the theme at once
}
bool LoadThemeFolder(const std::wstring& folder,ChromeTheme::Theme& out){EP::Manifest m;std::string error;return !folder.empty()&&EP::ReadManifest(folder,m,error)&&ChromeTheme::ReadTheme(folder,m,ExtensionLanguage(),out);}
void SetTheme(const std::wstring& folder){
    ChromeTheme::Theme t;themeActive=LoadThemeFolder(folder,t);if(themeActive){activeTheme=t;themeFolder=folder;}else themeFolder.clear();
    if(themeFolder.empty())DeleteFileW(ThemeMarker().c_str());else{std::ofstream out(std::filesystem::path(ThemeMarker()),std::ios::binary|std::ios::trunc);out<<Utf8(themeFolder);}
    ApplyLook();
}
// A theme folder (installed from the store or a .crx): applied, with « Annuler » back to the look before.
void ApplyTheme(const std::wstring& folder,bool announce){
    const std::wstring before=themeFolder;SetTheme(folder);
    if(!themeActive){ShowExtensionToast(TRF(extension_install_failed,FileLabel(folder)),TR(extension_failed_package),true);return;}
    Log(L"THEME applied");if(!announce)return;
    namespace CT=NativeChrome::ContextToast;CT::Spec s;s.automationId=L"ThemeToast";s.subject=L"extension";s.icon=CT::Icon::Success;s.message=TRF(theme_applied,activeTheme.name);s.action=TR(theme_undo);s.durationMs=8000;
    contextToast.Show(s,PageScreenRect(),[before](bool acted){if(acted){SetTheme(before);Log(L"THEME undone");}});
}
void ResetTheme(){SetTheme(L"");Log(L"THEME back to Nuit violette");ShowExtensionToast(TR(theme_reset_done),L"",false);}
ULONGLONG FileStamp(const std::wstring& path){WIN32_FILE_ATTRIBUTE_DATA a{};if(!GetFileAttributesExW(path.c_str(),GetFileExInfoStandard,&a))return 0;return ((ULONGLONG)a.ftLastWriteTime.dwHighDateTime<<32|a.ftLastWriteTime.dwLowDateTime)^a.nFileSizeLow;}
// fae-theme.json read again when it changed (or appeared, or went): an error keeps the look as it was and says why.
bool ReadUserLook(bool announce){
    const ULONGLONG stamp=FileStamp(UserLookFile());if(stamp==userLookStamp)return false;userLookStamp=stamp;
    if(!stamp){if(!userLookActive)return false;userLookActive=false;userLook={};Log(L"THEME personalisation file removed");return true;}
    std::string text,error;ChromeTheme::User u;
    if(!EP::ReadFile(UserLookFile(),text,1u<<20)||!ChromeTheme::ReadUser(text,u,error,dataDir)){Log(L"THEME personalisation file not applied");if(announce)ShowExtensionToast(TRF(theme_file_error,EP::Widen(error.empty()?"?":error)),L"",true);return false;}
    for(const auto& k:u.unknown)Log(L"THEME ignored, unknown key: "+EP::Widen(k));
    for(const auto& w:u.wrong)Log(L"THEME ignored, value not usable: "+EP::Widen(w));
    userLook=u;userLookActive=true;Log(L"THEME personalisation file applied");
    if(announce)ShowExtensionToast(u.wrong.empty()?TR(theme_file_applied):TRF(theme_file_partly,EP::Widen(u.wrong.front())),L"",!u.wrong.empty());return true;
}
// The welcome window comes before the browser's: it takes the file's corners (its colours are its own), StartLook lays the rest.
void OnboardingCorners(){
    if(!UserExtensionsAvailable())return;ReadUserLook(false);if(!userLookActive)return;
    namespace R=NativeChrome::Design::Radius;const auto look=ChromeTheme::Build(nullptr,&userLook,AverageImage);R::control=look.radius[0];R::field=look.radius[1];R::panel=look.radius[2];R::popup=look.radius[3];
}
void WatchUserLook(){DeferAfter(1000,[]{if(halted)return;if(ReadUserLook(true))ApplyLook();WatchUserLook();});}
// At startup, before any install: what Fae unpacked and nothing uses any more (an extension removed while the engine
// still held its files, a theme left for « Annuler », an install cut short) goes. Extensions' own data lives in the
// engine's profile, not here.
void SweepExtensionFolders(){
    const auto records=ExtensionRecords();std::error_code ec;std::vector<std::filesystem::path> unused;
    for(const auto& entry:std::filesystem::directory_iterator(std::filesystem::path(ExtensionsRoot()),ec)){
        const std::wstring path=entry.path().wstring(),name=entry.path().filename().wstring(),waiting=ExtensionUpdate::WaitingId(name);if(_wcsicmp(name.c_str(),L"installed.txt")==0||name.rfind(L"updates.txt",0)==0||name==L".checking"||_wcsicmp(path.c_str(),themeFolder.c_str())==0)continue;
        bool used=false;for(const auto& r:records)used|=_wcsicmp(path.c_str(),r.folder.c_str())==0||(!waiting.empty()&&r.id==waiting);   // an update under way
        if(!used)unused.push_back(entry.path());
    }
    for(const auto& path:unused){std::error_code gone;std::filesystem::remove_all(path,gone);Log(gone?L"EXTENSIONS an unused folder stays (in use)":L"EXTENSIONS unused folder removed");}
}
// At startup, once the window exists: the theme in use and the personalisation file.
void StartLook(){
    if(!UserExtensionsAvailable())return;
    chrome.extensionsButton=true;   // the puzzle from the first frame; the pinned icons come with the engine's list
    std::string marker;if(EP::ReadFile(ThemeMarker(),marker,4096)){ChromeTheme::Theme t;const auto folder=EP::Widen(marker);if(LoadThemeFolder(folder,t)){activeTheme=t;themeFolder=folder;themeActive=true;}}
    ReadUserLook(false);if(themeActive||userLookActive)ApplyLook();
    WatchUserLook();SweepExtensionFolders();
}
// « Ouvrir le fichier de personnalisation »: created from the commented example the first time, opened in the editor
// Windows has for .json, else Notepad.
void OpenUserLookFile(){
    const auto file=UserLookFile();
    if(GetFileAttributesW(file.c_str())==INVALID_FILE_ATTRIBUTES&&!CopyFileW((base+L"\\assets\\fae-theme.example.json").c_str(),file.c_str(),TRUE)){std::ofstream out(std::filesystem::path(file),std::ios::binary);out<<"{\n}\n";}
    if((INT_PTR)ShellExecuteW(window,L"open",file.c_str(),nullptr,nullptr,SW_SHOWNORMAL)<=32)ShellExecuteW(window,nullptr,L"notepad.exe",(L"\""+file+L"\"").c_str(),nullptr,SW_SHOWNORMAL);
    Log(L"THEME personalisation file opened");
}
void ExtensionSettingsCommand(int what){
    namespace S=NativeChrome::SettingsUI;using D=S::Drawer;
    switch(what){
    case S::ExtStoreHit:case D::ThemeStore:NewTab(what==D::ThemeStore?L"https://chromewebstore.google.com/category/themes":L"https://chromewebstore.google.com/category/extensions");Select(OwnCount()-1);break;
    case S::ExtUnpackedHit:LoadUnpackedExtension();break;
    case S::ExtCrxHit:case D::ThemeCrx:InstallCrxFile();break;
    case S::ExtCheckNow:CheckExtensionUpdates(true);break;
    case S::ThemeResetHit:case D::ThemeNight:if(themeActive)ResetTheme();break;
    case S::ThemeFileHit:OpenUserLookFile();break;
    default:break;
    }
}
