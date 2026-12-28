// What an extension draws on its toolbar button: chrome.action.setIcon, badge (text, colours) and title, per tab when the
// extension says so (NordVPN's « FR »). WebView2 tells none of it, and a service worker has no line to the host (its
// fetches are never seen, chrome.webview is not there: measured, engine 159). An extension's own page has both the getters
// and chrome.webview: one hidden page per pinned extension, in the container on screen, on its manifest.json (no file added).
// It is told of each change by the worker's start file (FAE_ACTION_TOLD) and lets the worker sleep.
// An extension the person loaded from a folder is not wrapped: its badge is read when the tab changes or loads.
#pragma once

inline constexpr const wchar_t* IconRelayScript=L"(()=>{if(top!==self)return;" FAE_ACTIVE_TAB FAE_SYNC_STAMP LR"JS(
const G=globalThis.chrome||{},A=G.action,T=G.tabs,W=G.webview;if(!W)return;
const Y=G.storage&&G.storage.sync;if(Y){let wait=0;const text=o=>JSON.stringify(Object.fromEntries(Object.entries(o).sort(([a],[b])=>a<b?-1:1)));
const tell=async at=>{try{W.postMessage('\x1esync'+(at||await __faeStamp())+'\x1f'+text(await Y.get(null)))}catch(_){}};
G.storage.onChanged.addListener((c,area)=>{if(area!=='sync')return;const at=Date.now();clearTimeout(wait);wait=setTimeout(()=>tell(at),600)});
W.addEventListener('message',async e=>{const d=String(e.data);if(!d.startsWith('\x1esync'))return;try{const cut=d.indexOf('\x1f'),want=JSON.parse(d.slice(cut+1)),had=await Y.get(null);
const gone=Object.keys(had).filter(k=>!(k in want));if(gone.length)await Y.remove(gone);await Y.set(want);await __faeStamp(+d.slice(5,cut));W.postMessage('\x1edone')}catch(_){}});tell()}
if(!A||!T||!globalThis.OffscreenCanvas){W.postMessage('none');return}
const C=new BroadcastChannel('fae-action'),icons=new Map;let tab=0,busy=false,due=false,last='';
const others=async q=>{const me=await T.getCurrent().catch(()=>null);return(await T.query(q)).filter(t=>!me||t.id!==me.id)};
const clean=(s,n)=>Array.from(String(s||'')).slice(0,n).join('').replace(/[\x00-\x1f]+/g,' ');
const hex=c=>c&&c[3]?((c[0]<<16|c[1]<<8|c[2])>>>0).toString(16):'';
const png=async i=>{if(i.png!==undefined)return i.png;i.png='';try{let s=i.image||i.path;
if(typeof s!=='string'&&!(s instanceof ImageData)){const k=Object.keys(s).sort((a,b)=>a-b);s=s[k.find(n=>n>=32)||k[k.length-1]]}
const b=await createImageBitmap(typeof s==='string'?await(await fetch(s)).blob():s),n=Math.min(64,Math.max(b.width,b.height)),z=n/Math.max(b.width,b.height);
const c=new OffscreenCanvas(n,n);c.getContext('2d').drawImage(b,(n-b.width*z)/2,(n-b.height*z)/2,b.width*z,b.height*z);
i.png=btoa(String.fromCharCode(...new Uint8Array(await(await c.convertToBlob()).arrayBuffer())))}catch(_){}return i.png};
const read=async()=>{if(busy){due=true;return}busy=true;due=false;
const get=async k=>{if(!A[k])return null;try{return await A[k](tab?{tabId:tab}:{})}catch(_){return A[k]({}).catch(()=>null)}};
const [text,back,ink,title]=await Promise.all(['getBadgeText','getBadgeBackgroundColor','getBadgeTextColor','getTitle'].map(get)),icon=icons.get(tab)||icons.get(0);
const out=[clean(text&&text.startsWith('<<')?'':text,5),hex(back),hex(ink),clean(title,200),icon?await png(icon):''].join('\x1f');
if(out!==last){last=out;W.postMessage(out);return}busy=false;if(due)read()};
W.addEventListener('message',async e=>{if(e.data==='next'){busy=false;if(due)read();return}
const t=e.data==='none'?null:e.data==='first'?await __faeActive(others):(await others({active:true})).sort((a,b)=>(b.lastAccessed||0)-(a.lastAccessed||0))[0];tab=t?t.id:0;read()});
C.onmessage=e=>{if(!e.data||e.data.hello)return;if(e.data.icon){icons.delete(e.data.at);icons.set(e.data.at,e.data.icon);if(icons.size>64)icons.delete([...icons.keys()].find(k=>k))}read()};
T.onUpdated.addListener((id,c)=>{if(c.status==='loading')icons.delete(id);if(id===tab)read()});T.onRemoved.addListener(id=>icons.delete(id));
C.postMessage({hello:1})})();
)JS";

struct IconRelay{std::wstring id;int container=0;Workspace* owner=nullptr;Com<ICoreWebView2Controller> controller;Com<ICoreWebView2> view;bool ready=false;
    std::wstring badge,title,picture;unsigned back=NativeChrome::Chrome::ExtensionButton::Own,ink=NativeChrome::Chrome::ExtensionButton::Own;std::shared_ptr<const NativeChrome::FaviconImage> image;
    void Close(){ready=false;view.set(nullptr);if(controller.p){controller->Close();controller.set(nullptr);}}
};
std::vector<std::shared_ptr<IconRelay>> iconRelays;
std::map<std::pair<std::wstring,int>,std::pair<int,ULONGLONG>> sharedGiven;   // how many times this session, and when last
IconRelay* IconRelayOf(const std::wstring& id,int container){for(auto& r:iconRelays)if(r->owner==WorkspaceNow()&&r->container==container&&r->id==id)return r.get();return nullptr;}
void DressExtensionButton(NativeChrome::Chrome::ExtensionButton& b,const std::wstring& id){
    const auto* r=IconRelayOf(id,ActiveContainer());if(!r)return;
    b.image=r->image;b.badge=r->badge;b.badgeBack=r->back;b.badgeInk=r->ink;if(!r->title.empty())b.tip=r->title;if(!r->badge.empty())b.tip+=L" \u00b7 "+r->badge;
}
// The buttons as the relays of the container on screen say; the list itself is PublishExtensions'.
void DressExtensionButtons(){
    if(WorkspaceParked())return;int k=0;
    for(const auto& e:userExtensions){if(!e.pinned||!e.enabled)continue;if(k>=(int)chrome.extensionButtons.size())break;
        auto& b=chrome.extensionButtons[k++];NativeChrome::Chrome::ExtensionButton fresh;fresh.icon=b.icon;fresh.letter=b.letter;fresh.tip=e.name;DressExtensionButton(fresh,e.id);b=std::move(fresh);}
    RefreshTools();InvalidateChrome();
}
void IconRelayTold(IconRelay& r,const std::wstring& text){
    if(text==L"none"){r.Close();return;}   // no button of its own: the entry stays, so it is not asked again
    std::vector<std::wstring> part;for(size_t at=0;;){const size_t end=text.find(L'\x1f',at);part.push_back(text.substr(at,end==std::wstring::npos?end:end-at));if(end==std::wstring::npos)break;at=end+1;}
    if(part.size()!=5)return;
    auto colour=[](const std::wstring& s){return s.empty()?NativeChrome::Chrome::ExtensionButton::Own:(unsigned)wcstoul(s.c_str(),nullptr,16)&0xFFFFFF;};
    r.badge=part[0];r.back=colour(part[1]);r.ink=colour(part[2]);r.title=part[3];
    if(part[4]!=r.picture){r.picture=part[4];r.image.reset();std::string bytes;
        if(!r.picture.empty()&&Vault::Unbase64(Utf8(r.picture),bytes))if(IStream* s=SHCreateMemStream(reinterpret_cast<const BYTE*>(bytes.data()),(UINT)bytes.size())){r.image=chrome.DecodeFavicon(s);s->Release();}}
    if(r.container!=Containers::PrivateId)Log(L"EXTENSIONS button "+r.id+L" badge="+std::to_wstring(r.badge.size())+(r.image?L" own icon":L""));
    if(r.container==ActiveContainer())DressExtensionButtons();
}
// ---- One set of settings for the profile and its containers ----------------------------------------------------------
// chrome.storage.sync is what an extension means to be the same everywhere (Dark Reader's settings); each container had
// its own. The button pages tell it, the newest change wins and goes to the others: <profile>\extension-settings\<id>,
// « stamp \n containers that have had it \n JSON ». A container's first time takes the common one, whatever it says.
// Not a sign-in (NordPass, NordVPN): kept in storage.local, sealed or renewed by turns, two copies would end each other.
// « Privé » takes them and gives nothing back.
struct SharedSettings{unsigned long long at=0;std::set<int> had;std::string json;};
std::wstring SharedSettingsFile(const std::wstring& id){return dataDir+L"\\extension-settings\\"+id;}
bool ReadSharedSettings(const std::wstring& id,SharedSettings& s){
    std::string t;if(!EP::ReadFile(SharedSettingsFile(id),t,1u<<20))return false;const size_t a=t.find('\n'),b=a==std::string::npos?a:t.find('\n',a+1);if(b==std::string::npos)return false;
    s.at=strtoull(t.c_str(),nullptr,10);std::istringstream ids(t.substr(a+1,b-a-1));for(int n;ids>>n;)s.had.insert(n);s.json=t.substr(b+1);return !s.json.empty();
}
void WriteSharedSettings(const std::wstring& id,const SharedSettings& s){
    CreateDirectoryW((dataDir+L"\\extension-settings").c_str(),nullptr);std::string t=std::to_string(s.at)+"\n";for(int n:s.had)t+=std::to_string(n)+" ";
    if(!ProfileStore::WriteAtomic(SharedSettingsFile(id),t+"\n"+s.json))Log(L"EXTENSIONS shared settings not written "+id);
}
void GiveSharedSettings(IconRelay& r,const SharedSettings& s){
    auto& given=sharedGiven[{r.id,r.container}];if(++given.first>8)return;given.second=GetTickCount64();   // one that never agrees with itself
    if(r.view.p)r.view->PostWebMessageAsString((L"\x1esync"+std::to_wstring(s.at)+L"\x1f"+EP::Widen(s.json)).c_str());
}
void OpenIconRelay(const std::wstring& id,int container);
void SharedSettingsTold(IconRelay& r,const std::wstring& text){
    const size_t cut=text.find(L'\x1f');if(cut==std::wstring::npos)return;const auto at=wcstoull(text.c_str()+5,nullptr,10);const std::string json=Utf8(text.substr(cut+1));
    SharedSettings s;const bool known=ReadSharedSettings(r.id,s);
    if(!known){   // the profile's own come first
        if(r.container){if(!IconRelayOf(r.id,0))OpenIconRelay(r.id,0);return;}
        s={at,{0},json};WriteSharedSettings(r.id,s);
    }else if(json==s.json){if(r.container!=Containers::PrivateId&&s.had.insert(r.container).second)WriteSharedSettings(r.id,s);return;}
    else{
        const auto given=sharedGiven.find({r.id,r.container});const bool settling=given!=sharedGiven.end()&&GetTickCount64()-given->second.second<10000;   // what it writes as it starts
        if(settling)return;
        if(r.container==Containers::PrivateId||(r.container&&!s.had.count(r.container))||at<=s.at){GiveSharedSettings(r,s);return;}
        s.at=at;s.json=json;WriteSharedSettings(r.id,s);Log(L"EXTENSIONS settings shared "+r.id);
    }
    for(auto& o:iconRelays)if(o.get()!=&r&&o->owner==r.owner&&o->id==r.id&&o->ready)GiveSharedSettings(*o,s);
}
// Written there: an extension reads its settings as it starts, so it starts again, its data kept.
void SharedSettingsTaken(IconRelay& r){
    Com<ICoreWebView2_13> v;Com<ICoreWebView2Profile> base;Com<ICoreWebView2Profile7> profile;std::wstring folder;for(const auto& x:ExtensionRecords())if(x.id==r.id)folder=x.folder;
    if(r.container!=Containers::PrivateId){SharedSettings s;if(ReadSharedSettings(r.id,s)&&s.had.insert(r.container).second)WriteSharedSettings(r.id,s);}
    if(folder.empty()||!r.view.p||FAILED(r.view->QueryInterface(IID_ICoreWebView2_13,(void**)&v.p))||FAILED(v->get_Profile(&base.p))||!base.p||FAILED(base->QueryInterface(IID_ICoreWebView2Profile7,(void**)&profile.p)))return;
    auto done=Callback<ICoreWebView2ProfileAddBrowserExtensionCompletedHandler,HRESULT,ICoreWebView2BrowserExtension*>([id=r.id,container=r.container,owner=r.owner](HRESULT hr,ICoreWebView2BrowserExtension*)->HRESULT{
        if(container!=Containers::PrivateId)Log((FAILED(hr)?L"EXTENSIONS settings taken, not started again ":L"EXTENSIONS settings taken ")+id);
        Defer([id,container,owner]{if(!halted&&owner==WorkspaceNow())ExtensionIconsDrop(id,container);});return S_OK;});
    profile->AddBrowserExtension(folder.c_str(),done);done->Release();
}
bool IconTabLive(){auto t=Active();return t&&!t->closed&&t->view.p&&!t->home&&!t->settingsPage&&!t->hermesSpace;}
bool ContainerLive(int id){for(auto& t:pages)if(t&&!t->closed&&t->view.p&&!t->hermesSpace&&t->container==id)return true;return false;}
void OpenIconRelay(const std::wstring& id,int container){
    auto r=std::make_shared<IconRelay>();r->id=id;r->container=container;r->owner=WorkspaceNow();iconRelays.push_back(r);const std::weak_ptr<IconRelay> weak=r;
    auto created=Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler,HRESULT,ICoreWebView2Controller*>([weak](HRESULT hr,ICoreWebView2Controller* c)->HRESULT{
        auto r=weak.lock();if(!r||halted||FAILED(hr)||!c){if(c)c->Close();return S_OK;}
        r->controller.set(c);c->put_IsVisible(FALSE);if(FAILED(c->get_CoreWebView2(&r->view.p))||!r->view.p){r->Close();return S_OK;}
        EventRegistrationToken token{};
        auto told=Callback<ICoreWebView2WebMessageReceivedEventHandler,ICoreWebView2*,ICoreWebView2WebMessageReceivedEventArgs*>([weak](ICoreWebView2*,ICoreWebView2WebMessageReceivedEventArgs* a)->HRESULT{
            LPWSTR raw=nullptr;auto r=weak.lock();if(!r||halted||FAILED(a->TryGetWebMessageAsString(&raw))||!raw)return S_OK;const std::wstring text=raw;CoTaskMemFree(raw);
            if(text.rfind(L"\x1esync",0)==0){SharedSettingsTold(*r,text);return S_OK;}if(text==L"\x1e""done"){SharedSettingsTaken(*r);return S_OK;}
            IconRelayTold(*r,text);DeferAfter(100,[weak]{auto r=weak.lock();if(r&&r->view.p)r->view->PostWebMessageAsString(L"next");});return S_OK;});   // an animated icon: ten a second at most
        r->view->add_WebMessageReceived(told,&token);told->Release();
        auto opening=Callback<ICoreWebView2NewWindowRequestedEventHandler,ICoreWebView2*,ICoreWebView2NewWindowRequestedEventArgs*>([weak](ICoreWebView2*,ICoreWebView2NewWindowRequestedEventArgs* a)->HRESULT{
            auto r=weak.lock();return ExtensionOpens(a,r?r->container:0);});
        r->view->add_NewWindowRequested(opening,&token);opening->Release();
        auto loaded=Callback<ICoreWebView2NavigationCompletedEventHandler,ICoreWebView2*,ICoreWebView2NavigationCompletedEventArgs*>([weak](ICoreWebView2* v,ICoreWebView2NavigationCompletedEventArgs* a)->HRESULT{
            auto r=weak.lock();BOOL ok=FALSE;if(!r||halted)return S_OK;a->get_IsSuccess(&ok);if(!ok){Log(L"EXTENSIONS button page did not load "+r->id);Defer([weak]{if(auto r=weak.lock())r->Close();});return S_OK;}
            r->ready=true;v->PostWebMessageAsString(r->container==ActiveContainer()&&IconTabLive()?L"first":L"none");return S_OK;});
        r->view->add_NavigationCompleted(loaded,&token);loaded->Release();
        auto go=[weak]{if(auto r=weak.lock();r&&r->view.p)r->view->Navigate((L"chrome-extension://"+r->id+L"/manifest.json").c_str());};
        auto added=Callback<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler,HRESULT,LPCWSTR>([go](HRESULT,LPCWSTR)->HRESULT{go();return S_OK;});
        if(FAILED(r->view->AddScriptToExecuteOnDocumentCreated(IconRelayScript,added)))go();added->Release();return S_OK;});
    if(FAILED(PageController(window,container,created)))Log(L"EXTENSIONS button page: no controller");created->Release();
}
// One at a time, a moment after the page: nothing of it weighs on a start or on a container's first page.
void OpenIconRelays(){
    static std::set<Workspace*> waiting;auto* here=WorkspaceNow();if(!waiting.insert(here).second)return;
    DeferAfter(1200,[here]{waiting.erase(here);if(halted||WorkspaceParked()||!environment.p)return;const int id=ActiveContainer();if(!ContainerLive(id))return;
        for(const auto& e:userExtensions)if(e.pinned&&e.enabled&&!e.builtIn&&!IconRelayOf(e.id,id)){OpenIconRelay(e.id,id);OpenIconRelays();return;}});
}
// From Update: the tab on screen, or its container, is another one. A relay goes with the last page of its container.
void ExtensionIconsFollow(){
    if(!UserExtensionsAvailable()||halted||(userExtensions.empty()&&iconRelays.empty()))return;auto* here=WorkspaceNow();
    for(size_t i=iconRelays.size();i-->0;){auto r=iconRelays[i];if(r->owner!=here)continue;
        const bool pinned=std::any_of(userExtensions.begin(),userExtensions.end(),[&](const UserExtension& e){return e.id==r->id&&e.pinned&&e.enabled;});
        if(!pinned||!ContainerLive(r->container)){iconRelays.erase(iconRelays.begin()+i);r->Close();}}
    const int id=ActiveContainer();
    if(ContainerLive(id))for(const auto& e:userExtensions)if(e.pinned&&e.enabled&&!e.builtIn&&!IconRelayOf(e.id,id)){OpenIconRelays();break;}
    struct Shown{Workspace* owner=nullptr;unsigned tab=0,engine=0;int container=0;bool live=false;bool operator==(const Shown& o)const{return owner==o.owner&&tab==o.tab&&engine==o.engine&&container==o.container&&live==o.live;}};
    static Shown last;auto t=Active();const Shown now{here,t?t->serial:0,t?t->engineGen:0,id,IconTabLive()};if(now==last)return;last=now;
    DressExtensionButtons();
    // Once the page is on screen: the extension's page then finds it as the last one shown.
    DeferAfter(60,[now]{for(auto& r:iconRelays)if(r->owner==now.owner&&r->container==now.container&&r->ready&&r->view.p&&now==last)r->view->PostWebMessageAsString(now.live?L"tab":L"none");});
}
// The engine has just loaded this extension again: its page went with it, another one opens.
void ExtensionIconsDrop(const std::wstring& id,int container){
    for(size_t i=iconRelays.size();i-->0;){auto r=iconRelays[i];if(r->owner==WorkspaceNow()&&r->container==container&&r->id==id){iconRelays.erase(iconRelays.begin()+i);r->Close();}}
    ExtensionIconsFollow();
}
// -1: every one of this profile (it closes).
void ExtensionIconsClose(int container){
    for(size_t i=iconRelays.size();i-->0;){auto r=iconRelays[i];if(r->owner!=WorkspaceNow()||(container>=0&&r->container!=container))continue;iconRelays.erase(iconRelays.begin()+i);r->Close();}
}
