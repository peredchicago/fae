#pragma once
// Which tabs out of sight keep their page (begun as « Mode Plume »). One policy for the
// three presets of Réglages › Performances (BrowserSettings::PlanOf): Fluide, Équilibré, Plume. Included once by main.cpp.
//  - A tab out of sight stays as it is (hidden only: back at once), may sleep (TrySuspend: its page stops, its private
//    memory stays), or is unloaded: its WebView is closed, so its renderer goes. The strip keeps its address, title and
//    icon; shown again it loads again, at its scroll position, with its Back / Forward and its sessionStorage.
//  - Unloaded, the tab left longest ago first: past MemoryPlan::live tabs; past a memory budget; when Windows says memory
//    is low (every preset). The tab left last always stays, and none goes before its grace has passed.
//  - Never unloaded: a tab in use (TabInUse), pinned, « Ne pas décharger » (Tab::keepLoaded), in fullscreen, still starting, the sandbox. A page holding typed
//    text only sleeps, as one its address alone does not bring back (TabCannotReload); one that would ask « leave this
//    page? » (an upload, an unsaved document) or holds a call, is left alone. So is one its site may notify from (a mail, a
//    chat): only a page that runs can tell. Restored at the start, it loads by itself (TabsThatNotify).
// Logs name tabs by serial, never by address. The « PLUME » of the log lines is what the benches read.
constexpr UINT_PTR TabMemoryTimerId=0x504D; constexpr UINT LowMemoryMessage=WM_APP+113;
constexpr ULONGLONG PlumeGraceMs=1500,GraceMs=60*1000,BudgetAgeMs=5*60*1000,LowMemoryAgeMs=10*1000,PlumeSleepAfterMs=5*60*1000,RefusedAgainMs=5*60*1000,BudgetPollMs=60*1000,BudgetStepMs=3000;
constexpr ULONGLONG QuietMs=10*60*1000; constexpr UINT AskMs=5000,LeaveMs=500;
constexpr size_t SessionStorageLimit=256*1024; constexpr size_t TabHistoryLimit=30;
ULONGLONG tabMemoryDue=0;   // when the armed timer runs; 0: none

long TabTestNumber(const wchar_t* name){
#ifndef BROWSER_CHANNEL_RELEASE
    wchar_t v[8]{};if(GetEnvironmentVariableW(name,v,8)>0)return std::max(0l,std::wcstol(v,nullptr,10));
#endif
    (void)name;return 0;
}
ULONGLONG TabGrace(){if(const long n=TabTestNumber(L"BROWSER_TEST_TAB_GRACE_MS"))return n;return settings.plume?PlumeGraceMs:GraceMs;}
// A sound that stopped out of sight (a podcast paused from the panel, the gap between two songs) keeps its tab this long.
ULONGLONG TabQuiet(){if(const long n=TabTestNumber(L"BROWSER_TEST_TAB_GRACE_MS"))return 2*n;return QuietMs;}
// The timer at `at` (GetTickCount64), unless it already runs sooner.
void TabMemoryAt(ULONGLONG at){
    if(halted||!window||WorkspaceParked()||(tabMemoryDue&&tabMemoryDue<=at))return;
    const ULONGLONG now=GetTickCount64();if(SetTimer(window,TabMemoryTimerId,(UINT)(at>now?at-now:10),nullptr))tabMemoryDue=at;
}
void TabMemorySchedule(){TabMemoryAt(GetTickCount64()+TabGrace());}

// A download this tab started, running or paused: closing or suspending its page would cut it. One without a known tab
// (opened from the list again) holds no tab.
bool TabDownloading(const Tab& t){
    for(auto& [id,op]:downloadOps)if(op&&op->tab==t.serial){const auto* item=FindDownload(id);if(!item||item->state==DL::State::InProgress||item->state==DL::State::Paused)return true;}
    return false;
}
// Something of the tab goes on out of sight: neither asleep nor unloaded, in any preset.
bool TabInUse(const std::shared_ptr<Tab>& t){
    if(t->pip||t->sharing||t->hermesSpace||TabDownloading(*t))return true;   // hermesSpace: Hermès works there
    Com<ICoreWebView2_8> v8;BOOL audio=FALSE;
    return t->view.p&&SUCCEEDED(t->view->QueryInterface(IID_ICoreWebView2_8,(void**)&v8.p))&&v8.p&&SUCCEEDED(v8->get_IsDocumentPlayingAudio(&audio))&&audio;
}
// Why a tab out of sight keeps its WebView. (Asleep with plumeAsleep 1, its page was asked: it can go.)
bool TabKept(const std::shared_ptr<Tab>& t,const std::shared_ptr<Tab>& active){
    if(!t||t==active||t->closed||t->unloaded||t->shown||!t->controller.p||!t->view.p||t->pinned||t->keepLoaded)return true;
    if((t->sleeping&&t->plumeAsleep!=1)||t->popupSetup||t->sandbox||t->sandboxPending||t->pageFullscreen||t->navigationHeld||t->hang.probing||t->hang.reloading)return true;
    return TabInUse(t);
}

// A page its address alone does not bring back: one the opener's site wrote or made (about:blank, blob:, data:), the
// answer to a form (asked again, it would be a plain GET). It may sleep, never go.
bool TabCannotReload(const Tab& t){return !t.home&&(t.fromPost||t.uri==L"about:blank"||t.uri.rfind(L"blob:",0)==0||t.uri.rfind(L"data:",0)==0);}
// NavigationStarting: a request with a body says its Content-Type; the redirection after it no longer does.
void TabNavigationStarting(const std::shared_ptr<Tab>& t,ICoreWebView2NavigationStartingEventArgs* args,UINT64 id){
    Com<ICoreWebView2HttpRequestHeaders> h;BOOL body=FALSE;t->postNav=SUCCEEDED(args->get_RequestHeaders(&h.p))&&h.p&&SUCCEEDED(h->Contains(L"Content-Type",&body))&&body?id:0;
}
// ContentLoading: the new document is there. (Not NavigationStarting: a link that becomes a download leaves the page, and
// its screen sharing, as they are.)
void TabContentLoading(const std::shared_ptr<Tab>& t,ICoreWebView2ContentLoadingEventArgs* a){
    UINT64 id=0;if(!t||t->closed||FAILED(a->get_NavigationId(&id)))return;
    t->fromPost=t->postNav&&t->postNav==id;t->pip=t->sharing=t->mediaAsked=false;if(t->quietAt>1)t->quietAt=0;
}

// In every document (StartTabEngine): remembers the fields the person really typed in (trusted input only), which the
// field's own values do not tell: React copies the value into defaultValue at each key, an editor left for another field
// has no focus, a shadow tree is out of querySelectorAll's reach. Each keeps the text it had before; a sent single-line
// field takes what was sent as its own. « doubt »: the keyboard went into a frame of another site, which cannot be read.
const wchar_t* const TypedScript=LR"JS((()=>{try{const K=Symbol.for('fae.typed');if(Object.prototype.hasOwnProperty.call(window,K))return;
const list=[],before=new WeakMap,kinds=['text','email','search','url','tel','number','password','date','time','datetime-local','month','week','file'];let doubt=false;
const field=n=>{const e=n&&n.nodeType===1?n:n&&n.parentElement;if(!e)return null;if(e.tagName==='TEXTAREA')return e;if(e.tagName==='INPUT')return kinds.includes(e.type)?e:null;if(e.tagName==='SELECT')return null;
if(!e.isContentEditable)return e;let a=e;while(a.parentElement&&a.parentElement.isContentEditable)a=a.parentElement;return a};
const read=e=>e.tagName==='INPUT'&&e.type==='file'?(e.files.length?'f':''):e.tagName==='INPUT'||e.tagName==='TEXTAREA'?e.value:e.isContentEditable?(e.textContent||'').trim()||(e.querySelector('img,video,canvas')?'i':''):null;
const of=e=>field(e.composedPath()[0]||e.target);
addEventListener('focusin',e=>{const f=of(e);if(f&&!before.has(f)){const v=read(f);if(v!==null)before.set(f,v)}},true);
addEventListener('input',e=>{if(!e.isTrusted)return;const f=of(e);if(!f||list.some(r=>r.deref()===f))return;if(!before.has(f))before.set(f,'');list.push(new WeakRef(f));if(list.length>400)list.shift()},true);
addEventListener('submit',e=>{if(e.isTrusted)for(const r of list){const f=r.deref();if(f&&f.tagName==='INPUT'&&f.type!=='file'&&f.form===e.target)before.set(f,f.value)}},true);
addEventListener('blur',e=>{if(e.target!==window)return;const a=document.activeElement;if(a&&a.tagName==='IFRAME'&&!a.contentDocument)doubt=true},true);
Object.defineProperty(window,K,{value:()=>doubt||list.some(r=>{const f=r.deref();if(!f)return false;const v=read(f);return v===null?f.isConnected:v!==''&&v!==before.get(f)})})}catch(_){}})())JS";

// Asked of a page before it sleeps or goes. « T »: a text field of the page (or of a same-origin frame) holds text the
// person typed and did not send: TypedScript says so, or a value differs from the page's own, or the focused editable area has text
// (checkboxes, radios and lists are left out: pages flip them by script, and losing one costs nothing to redo).
// « G »: the page guards against being left (its own beforeunload handlers, run on an event nothing else sees).
// Only once the person has touched the page, as the engine itself asks (else the handler's own effects would show for nothing).
// « O »: a window its opener's site named or sized, that site still open: they may talk to each other.
// Else « S » and its sessionStorage, given back when it loads again. Anything else is no answer.
// « N » (`rests` only): the person lets this site notify. YouTube's notices come from its server to the engine's service
// worker, never from the page: its tabs would stay for nothing.
const wchar_t* const TabAskScript=LR"JS(((sized,rests)=>{try{if(rests&&window.Notification&&Notification.permission==='granted'&&!/(^|\.)youtube\.com$/.test(location.hostname))return 'N'}catch(_){}
const text=['','text','email','search','url','tel','number','password'];
const held=w=>{try{const f=w&&w[Symbol.for('fae.typed')];return !!f&&f()}catch(_){return false}};
const typed=d=>{if(held(d.defaultView))return true;for(const e of d.querySelectorAll('input,textarea')){if(e.disabled||e.readOnly)continue;
if(e.tagName==='INPUT'&&!text.includes((e.getAttribute('type')||'').toLowerCase()))continue;
if(e.value&&e.value!==e.defaultValue)return true}
const a=d.activeElement;if(a&&a.isContentEditable&&(a.textContent||'').trim())return true;
for(const f of d.querySelectorAll('iframe')){try{if(f.contentDocument&&typed(f.contentDocument))return true}catch(_){}}return false};
try{if(typed(document))return 'T'}catch(_){}
try{if(!navigator.userActivation||navigator.userActivation.hasBeenActive){const e=document.createEvent('BeforeUnloadEvent');e.initEvent('beforeunload',false,true);window.dispatchEvent(e);if(e.defaultPrevented||e.returnValue!=='')return 'G'}}catch(_){}
try{if(window.opener&&!window.opener.closed&&(sized||window.name))return 'O'}catch(_){}
try{if(sessionStorage.length)return 'S'+JSON.stringify([location.origin,Object.entries(sessionStorage)])}catch(_){}return 'S'}))JS";
enum class TabAnswer{Free,Typed,Guarded};
void CallEngine(const std::shared_ptr<Tab>& t,const wchar_t* method,const std::wstring& params,std::function<void(const std::wstring&)> then);   // src/fae-tools.h
// A call or a recording under way: a peer connection that carries sound or picture, a live camera or microphone. Neither
// makes a sound when nobody speaks, so the engine's « playing audio » does not tell. Read by the engine's own inspector,
// in the page's main frame (a call inside another site's frame is not seen).
// Looking for them walks the whole memory of the page's process (200 to 770 ms on Wikipedia, its tabs of the same site
// held too): done only if there can be one, `kinds` 1 peer connections | 2 microphone, camera (TabCalls below).
void TabCallsLook(const std::shared_ptr<Tab>& t,int kinds,std::function<void(bool)> then,int kind=0){
    static const wchar_t* const proto[]={L"window.RTCPeerConnection&&RTCPeerConnection.prototype",L"window.MediaStream&&MediaStream.prototype",L"window.MediaStreamTrack&&MediaStreamTrack.prototype"};   // a page often keeps the stream alone, and its track is then not found
    static const wchar_t* const live[]={L"function(){return this.some(p=>{try{return /^connect/.test(p.connectionState)&&p.getTransceivers().some(t=>/^(send|recv)/.test(t.currentDirection||''))}catch(_){return false}})}",
        L"function(){return [...this,...[...document.querySelectorAll('video,audio')].map(e=>e.srcObject)].some(s=>{try{return s.getTracks().some(m=>m.readyState==='live'&&'groupId' in m.getSettings())}catch(_){return false}})}",
        L"function(){return this.some(m=>{try{return m.readyState==='live'&&'groupId' in m.getSettings()}catch(_){return false}})}"};
    while(kind<3&&!(kinds&(kind?2:1)))++kind;
    if(kind>2){then(false);return;}
    auto id=[](const std::wstring& json,const char* in){StrictJson::Value v;const StrictJson::Value* o=StrictJson::Parse(Utf8(json),v)?v.Get(in):nullptr;const auto* i=o?o->Get("objectId"):nullptr;return i&&i->IsString()?std::wstring(i->string.begin(),i->string.end()):std::wstring();};
    const EngineTab weak(t);auto next=[weak,then,kinds,kind]{if(auto tab=weak.lock())TabCallsLook(tab,kinds,then,kind+1);};
    CallEngine(t,L"Runtime.evaluate",std::wstring(L"{\"objectGroup\":\"fae-calls\",\"expression\":\"")+proto[kind]+L"\"}",[=](const std::wstring& json){
        auto tab=weak.lock();if(!tab)return;if(json.empty()){then(true);return;}const auto from=id(json,"result");if(from.empty()){next();return;}
        CallEngine(tab,L"Runtime.queryObjects",L"{\"objectGroup\":\"fae-calls\",\"prototypeObjectId\":"+Vault::JsonString(from)+L"}",[=](const std::wstring& json){
            auto tab=weak.lock();if(!tab)return;if(json.empty()){then(true);return;}const auto all=id(json,"objects");if(all.empty()){next();return;}
            CallEngine(tab,L"Runtime.callFunctionOn",L"{\"returnByValue\":true,\"objectId\":"+Vault::JsonString(all)+L",\"functionDeclaration\":"+Vault::JsonString(live[kind])+L"}",[=](const std::wstring& json){
                auto tab=weak.lock();if(!tab)return;CallEngine(tab,L"Runtime.releaseObjectGroup",L"{\"objectGroup\":\"fae-calls\"}",nullptr);
                if(json.find(L"\"value\":true")!=std::wstring::npos){Log(L"PLUME tab "+std::to_wstring(tab->serial)+L" in a call");then(true);}else next();});});});
}
// First what costs nothing: the engine's own count of peer connections, then whether the site may use the microphone or the
// camera (or asked for them in this page). No answer counts as yes.
void TabCalls(const std::shared_ptr<Tab>& t,std::function<void(bool)> then){
    const EngineTab weak(t);CallEngine(t,L"Performance.enable",L"{}",nullptr);
    CallEngine(t,L"Performance.getMetrics",L"{}",[=](const std::wstring& json){
        auto tab=weak.lock();if(!tab)return;CallEngine(tab,L"Performance.disable",L"{}",nullptr);
        int kinds=1;StrictJson::Value v;if(StrictJson::Parse(Utf8(json),v))if(const auto* list=v.Get("metrics");list&&list->IsArray())for(const auto& m:list->items)
            if(const auto *name=m.Get("name"),*count=m.Get("value");name&&name->IsString()&&name->string=="RTCPeerConnections"&&count&&count->IsNumber()&&count->number==0)kinds=0;
        if(tab->mediaAsked){TabCallsLook(tab,kinds|2,then);return;}
        CallEngine(tab,L"Runtime.evaluate",L"{\"returnByValue\":true,\"awaitPromise\":true,\"expression\":\"navigator.permissions?Promise.all(['microphone','camera'].map(n=>navigator.permissions.query({name:n}).then(s=>s.state==='granted'))).then(l=>l.includes(true)):false\"}",[=](const std::wstring& json){
            auto tab=weak.lock();if(!tab)return;TabCallsLook(tab,kinds|(json.find(L"\"value\":false")==std::wstring::npos?2:0),then);});});
}
std::uint64_t tabAsks=0;
// `then` runs once, unless the tab closed. A page that does not answer within AskMs, or answers anything else, never
// blocks the others: its tab stays as it is. `resting`: before it sleeps or goes (a call, a page that cannot load again).
bool TabAsk(const std::shared_ptr<Tab>& t,std::function<void(const std::shared_ptr<Tab>&,TabAnswer)> then,bool resting=false){
    if(!t||!t->view.p||t->plumeChecking)return false;
    t->plumeChecking=true;const auto asked=t->askAt=++tabAsks;const EngineTab weak(t);
    auto end=[weak,asked,then=std::move(then)](TabAnswer a){auto tab=weak.lock();if(!tab||tab->askAt!=asked)return;tab->askAt=0;tab->plumeChecking=false;if(!halted&&!tab->closed)then(tab,a);};
    auto done=Callback<ICoreWebView2ExecuteScriptCompletedHandler,HRESULT,LPCWSTR>([weak,asked,end,resting](HRESULT hr,LPCWSTR json)->HRESULT{
        auto tab=weak.lock();if(!tab||tab->askAt!=asked||halted||tab->closed)return S_OK;
        const std::wstring said=SUCCEEDED(hr)&&json?json:L"";   // a JSON string literal: a JavaScript one too
        if(said.rfind(L"\"S[",0)==0&&said.size()>SessionStorageLimit){Log(L"PLUME tab "+std::to_wstring(tab->serial)+L" session too big to keep: tab kept");end(TabAnswer::Guarded);return S_OK;}
        tab->sessionLiteral=said.rfind(L"\"S[",0)==0?said:L"";
        if(said==L"\"N\"")Log(L"PLUME tab "+std::to_wstring(tab->serial)+L" may notify");   // Guarded, below
        TabAnswer answer=said==L"\"T\""?TabAnswer::Typed:said==L"\"O\""||said.rfind(L"\"S",0)==0?TabAnswer::Free:TabAnswer::Guarded;
        if(!resting||answer==TabAnswer::Guarded){end(answer);return S_OK;}
        if(said==L"\"O\""||TabCannotReload(*tab))answer=TabAnswer::Typed;
        if(tab->home)end(answer);else TabCalls(tab,[end,answer](bool call){end(call?TabAnswer::Guarded:answer);});return S_OK;});
    const HRESULT hr=t->view->ExecuteScript((std::wstring(TabAskScript)+(t->sizedPopup?L"(1,":L"(0,")+(resting?L"1)":L"0)")).c_str(),done);done->Release();
    DeferAfter(AskMs,[end]{end(TabAnswer::Guarded);});
    if(FAILED(hr)){t->plumeChecking=false;t->askAt=0;Log(L"PLUME typed-text check failed: tab kept");return false;}
    return true;
}

// ---- Back and Forward of a tab loaded again --------------------------------------------------------------------------
// A new WebView starts an empty history. The addresses before and after the page are read from the engine as the tab goes
// (Tab::past / ahead, « » for a page of Fae's own) and used once the engine has nothing of its own in that direction.
bool TabPast(const Tab& t,bool engineBack){return !engineBack&&!t.past.empty();}
bool TabAhead(const Tab& t,bool engineBack,bool engineForward){return !engineBack&&!engineForward&&!t.ahead.empty();}   // a new page opened since: the engine can go back
void TabKeepHistory(Tab& t,const std::string& json){
    StrictJson::Value doc;if(!StrictJson::Parse(json,doc))return;
    const auto* at=doc.Get("currentIndex");const auto* list=doc.Get("entries");if(!at||!at->integral||!list||!list->IsArray())return;
    const auto here=at->integer,n=(std::int64_t)list->items.size();if(here<0||here>=n)return;
    std::vector<std::wstring> after;
    for(std::int64_t k=0;k<n;++k){if(k==here)continue;
        const auto* u=list->items[(size_t)k].Get("url");std::wstring uri;if(!u||!u->IsString()||!NativeChrome::Downloads::FromUtf8(u->string,uri))continue;
        if(OwnDocumentUri(uri))uri.clear();(k<here?t.past:after).push_back(uri);}
    if(here>0||here+1<n)t.ahead=std::move(after);   // else the engine never left the page it came back on: what was ahead still is
    if(t.past.size()>TabHistoryLimit)t.past.erase(t.past.begin(),t.past.end()-TabHistoryLimit);
}

// The tab's WebView goes; the tab stays in the strip.
void TabDropEngine(const std::shared_ptr<Tab>& t){
    if(t->scroll.valid&&t->https.shown.empty()&&t->errorPage.shown.empty()&&(t->scroll.x!=0||t->scroll.y!=0))t->duplicateScroll={t->uri,t->scroll.x,t->scroll.y,true};
    else t->duplicateScroll={};
    // What a closed tab gives back (its dialogs, find bar, forms world), without leaving the strip.
    ElementsTabClosed(t);FormsTabClosed(t);
    ++t->engineGen;t->unloaded=true;t->sleeping=false;t->plumeAsleep=0;t->plumeChecking=false;t->askAt=t->postNav=t->quietAt=0;t->fromPost=t->pip=t->sharing=t->leaveAsking=false;
    if(t->controller.p&&!KeepControllerForDownloads(t))t->controller->Close();
    t->controller.set(nullptr);t->view.set(nullptr);t->faviconView.set(nullptr);
    // Engine-side state of the old page: the next WebView starts clean on the tab's real address.
    t->revealed=false;t->contentId=t->drawingId=0;t->placedVisible=-1;t->placed={};t->host=nullptr;t->frozen=false;t->navInFlight=0;t->status.clear();
    t->navigationHeld=false;t->loading.Clear();t->scroll={};t->errorPage={};t->https={};t->crash={};t->hang={};t->audio={};t->audioScript.clear();
    t->favicon.closed=false;
}
void TabUnload(const std::shared_ptr<Tab>& t){
    if(halted||InPrivateJar(t)||TabKept(t,Active()))return;   // « Privé »: its InPrivate data would go with the page
    const EngineTab weak(t);
    auto done=Callback<ICoreWebView2CallDevToolsProtocolMethodCompletedHandler,HRESULT,LPCWSTR>([weak](HRESULT hr,LPCWSTR json)->HRESULT{
        std::string history=SUCCEEDED(hr)&&json?Utf8(json):std::string();
        // Closed from the message loop, never from inside the answer of the WebView that closes: Fae stopped answering in a test.
        Defer([weak,history=std::move(history)]{auto tab=weak.lock();if(!tab)return;tab->plumeChecking=false;
            if(halted||WorkspaceParked()||TabKept(tab,Active()))return;   // shown again meanwhile
            TabKeepHistory(*tab,history);TabDropEngine(tab);Log(L"PLUME tab "+std::to_wstring(tab->serial)+L" unloaded");
            RefreshAudio();InvalidateChrome();});
        return S_OK;});
    t->plumeChecking=true;
    if(FAILED(t->view->CallDevToolsProtocolMethod(L"Page.getNavigationHistory",L"{}",done))){t->plumeChecking=false;Log(L"PLUME history not read: tab kept");}
    done->Release();
}
// Back on screen: a new WebView on the same address (home: the home page).
void PlumeRevive(const std::shared_ptr<Tab>& t){
    if(!t||!t->unloaded||t->settingsPage||t->closed||halted||!environment.p||WorkspaceParked()||t->engineRetryAt>GetTickCount64())return;
    t->unloaded=false;t->revivedAt=GetTickCount64();Log(L"PLUME tab "+std::to_wstring(t->serial)+L" reloading");
    StartTabEngine(t,t->home?L"":t->uri,nullptr);
    if(window)InvalidateRect(window,nullptr,FALSE);
}
// The tabs a session brings back without their page (Plume, Équilibré) stay silent until shown: those whose site may notify
// load by themselves, once the start is over and one at a time. A container's permissions are its own, not read here.
constexpr UINT NotifyStartMs=6000,NotifyStepMs=1500;
struct EnginePermission;void QueryPermissions(std::function<void(std::vector<EnginePermission>)> done);std::wstring OriginOf(const std::wstring& uri);
bool TabWaitsToNotify(const Tab& t){return t.unloaded&&!t.closed&&!t.home&&!t.settingsPage&&!t.container&&!t.hermesSpace&&t.uri.rfind(L"http",0)==0;}
void TabsThatNotify(int tries){
    DeferAfter(NotifyStartMs,[tries]{
        if(halted||smoke||privateWindow||WorkspaceParked()||std::none_of(pages.begin(),pages.end(),[](const auto& t){return t&&TabWaitsToNotify(*t);}))return;
        if(std::none_of(pages.begin(),pages.end(),[](const auto& t){return t&&!t->closed&&t->view.p&&!t->container;})){if(tries>1)TabsThatNotify(tries-1);return;}   // no page yet to read the permissions through
        QueryPermissions([](std::vector<EnginePermission> list){
            std::set<std::wstring> sites;for(auto& e:list)if(e.kind==COREWEBVIEW2_PERMISSION_KIND_NOTIFICATIONS&&e.state==COREWEBVIEW2_PERMISSION_STATE_ALLOW)sites.insert(OriginOf(e.origin+L"/"));
            UINT wait=10;for(auto& t:pages){if(!t||!TabWaitsToNotify(*t))continue;const auto site=OriginOf(t->uri);if(!sites.count(site)||site==L"https://www.youtube.com"||site==L"https://m.youtube.com")continue;
                DeferAfter(wait,[weak=std::weak_ptr<Tab>(t)]{auto tab=weak.lock();if(!tab||halted||WorkspaceParked()||!TabWaitsToNotify(*tab))return;
                    Log(L"PLUME tab "+std::to_wstring(tab->serial)+L" may notify: loaded out of sight");tab->hiddenAt=tab->quietAt=GetTickCount64();PlumeRevive(tab);TabMemorySchedule();});
                wait+=NotifyStepMs;}});});
}
// Its WebView did not start (memory short, the engine going away): that tab waits and tries again, then says so; the other
// tabs go on. false: nothing in this window works yet, it is the engine that fails (Fail).
bool TabEngineFailed(const std::shared_ptr<Tab>& t,HRESULT hr){
    const bool others=std::any_of(pages.begin(),pages.end(),[&](const auto& o){return o&&o!=t&&!o->closed&&o->controller.p;});
    if(!t||t->closed||halted||windowClosing||(!others&&!t->revivedAt))return false;
    static const UINT pause[]={400,1500,4000};
    ++t->engineGen;t->unloaded=true;const int n=t->engineFails++;wchar_t code[32];swprintf(code,32,L"0x%08lX",(unsigned long)hr);Log(L"PLUME tab "+std::to_wstring(t->serial)+L" did not start "+code);
    const bool again=n<(int)std::size(pause);const UINT wait=again?pause[n]:pause[2];t->engineRetryAt=GetTickCount64()+wait;InvalidateChrome();
    if(again){DeferAfter(wait+20,[]{if(!halted&&!WorkspaceParked())ApplyPages();});return true;}
    if(WorkspaceParked())return true;
    namespace CT=NativeChrome::ContextToast;CT::Spec s;s.automationId=L"TabEngineToast";s.icon=CT::Icon::Error;s.message=TR(tab_not_started);s.detail=TR(tab_not_started_detail);s.action=TR(tab_not_started_retry);s.durationMs=0;s.wrap=true;
    contextToast.Show(s,PageScreenRect(),[weak=std::weak_ptr<Tab>(t)](bool acted){auto tab=weak.lock();if(!acted||!tab)return;tab->engineFails=0;tab->engineRetryAt=0;PlumeRevive(tab);});return true;
}
// ---- A tab on screen always gets its page ---------------------------------------------------------------------------
// Three ways it stayed empty for good, or on its picture, which looks like a frozen Fae: the engine never answered the
// tab's start; its first load was stopped, so nothing ever showed it; and « Actualiser » had nothing to act on (no WebView)
// or loaded about:blank again (the only document of a WebView whose first page never came).
constexpr UINT TabWatchMs=10*1000,StoppedMs=300;
constexpr ULONGLONG TabStartingMs=1500;   // « Actualiser » pressed again meanwhile: the start under way goes on
// The tab starts over with a new WebView, on its own address, scroll position and sessionStorage.
void TabRestart(const std::shared_ptr<Tab>& t){
    const auto scroll=t->duplicateScroll;const bool shown=t->revealed;TabDropEngine(t);if(!shown)t->duplicateScroll=scroll;
    t->engineRetryAt=0;t->engineFails=0;t->hiddenAt=GetTickCount64();PlumeRevive(t);
}
// Every start is looked at once (StartTabEngine). A site that is only slow is left alone: its bar goes on.
void TabWatch(const std::shared_ptr<Tab>& t){
    DeferAfter(TabWatchMs,[weak=EngineTab(t)]{
        auto tab=weak.lock();if(!tab||tab->closed||halted||tab->unloaded||tab->revealed||tab->popupSetup)return;
        if(tab->navInFlight){if(tab->snapshot){tab->snapshot.reset();if(window)InvalidateRect(window,nullptr,FALSE);}return;}   // an old picture that answers nothing looks frozen
        if(tab->navigationHeld&&(adBlockHold||InPrivateJar(tab))){TabWatch(tab);return;}   // waits for the blocker, on purpose
        Log(L"PLUME tab "+std::to_wstring(tab->serial)+(tab->controller.p?L" has no page: started again":L" got no answer: started again"));
        TabDropEngine(tab);if(!tab->revivedAt)tab->revivedAt=GetTickCount64();TabEngineFailed(tab,HRESULT_FROM_WIN32(ERROR_TIMEOUT));});
}
// The first load of the tab was stopped: it shows as it is, an empty page at its address, not the picture of the old one.
void TabLoadStopped(const std::shared_ptr<Tab>& t){
    if(t->revealed||t->home||t->popupSetup)return;
    DeferAfter(StoppedMs,[weak=EngineTab(t)]{   // not when another load replaced it (https:// instead of http://)
        auto tab=weak.lock();if(!tab||tab->closed||halted||tab->revealed||tab->navInFlight||tab->navigationHeld)return;
        tab->revealed=true;Log(L"NAVIGATION first load stopped: empty page shown");ApplyPages();if(tab==Active())Update();});
}
// « Actualiser » for a tab without a page. false: it has one, the engine reloads it.
bool TabReloadEmpty(const std::shared_ptr<Tab>& t){
    if(!t||t->closed||halted||t->settingsPage||t->popupSetup||t->sandbox||WorkspaceParked())return false;
    if(!t->view.p||(t->revivedAt&&!t->revealed&&!t->navInFlight)){if(t->unloaded||GetTickCount64()-t->startedAt>=TabStartingMs)TabRestart(t);return true;}
    if(t->home||t->loading.IsLoading()||!t->https.shown.empty()||OwnDocumentUri(t->uri))return false;
    // Our error page is a document of its own: reloading it only drew it again, and a tab that came back without a network
    // (after sleep) stayed on it however often Refresh was pressed. The address is asked again, as its « Réessayer » does.
    if(CrashPageOn(t)){CrashPageReload(t);return true;}
    if(!t->errorPage.shown.empty()){Log(L"ERROR PAGE refresh: address asked again");Navigate(t,t->uri);return true;}
    LPWSTR s=nullptr;const bool empty=SUCCEEDED(t->view->get_Source(&s))&&s&&std::wstring(s)==L"about:blank";CoTaskMemFree(s);
    if(empty)Navigate(t,t->uri);return empty;
}
#ifndef BROWSER_CHANNEL_RELEASE
// Tests: the next n tabs that come back do not start (BROWSER_TEST_CONTROLLER_FAILS).
// ... whose answer never comes (BROWSER_TEST_CONTROLLER_LOST).
bool TestControllerLost(const std::shared_ptr<Tab>& t){static long left=TabTestNumber(L"BROWSER_TEST_CONTROLLER_LOST");return t->revivedAt&&left>0&&left--;}
bool TestControllerFails(const std::shared_ptr<Tab>& t){static long left=TabTestNumber(L"BROWSER_TEST_CONTROLLER_FAILS");return t->revivedAt&&left>0&&left--;}
#endif
// Its first navigation is about to start: the page finds its sessionStorage, once (the script leaves with that page; it
// writes only for the origin it was read from, and never over what is there).
void TabSessionBack(const std::shared_ptr<Tab>& t){
    if(t->sessionLiteral.empty()||!t->view.p)return;
    const std::wstring script=L"(()=>{try{if(window!==top||sessionStorage.length)return;const [o,list]=JSON.parse("+t->sessionLiteral+L".slice(1));if(location.origin!==o)return;for(const [k,v] of list)sessionStorage.setItem(k,v)}catch(_){}})()";
    std::weak_ptr<Tab> weak=t;   // the literal stays until a page took it (TabSessionDone): the first load may be stopped, or start again
    auto added=Callback<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler,HRESULT,LPCWSTR>([weak](HRESULT hr,LPCWSTR id)->HRESULT{auto tab=weak.lock();if(tab&&SUCCEEDED(hr)&&id)tab->sessionScript=id;return S_OK;});
    if(FAILED(t->view->AddScriptToExecuteOnDocumentCreated(script.c_str(),added)))Log(L"PLUME session script not added");added->Release();
}
void TabSessionDone(const std::shared_ptr<Tab>& t){if(t->sessionScript.empty())return;if(t->view.p)t->view->RemoveScriptToExecuteOnDocumentCreated(t->sessionScript.c_str());t->sessionScript.clear();t->sessionLiteral.clear();}
// Back (or Forward) past what the engine holds: the tab starts again on that address. false: nothing there.
bool TabTravel(const std::shared_ptr<Tab>& t,bool back){
    if(!t||t->closed||!t->view.p||halted)return false;
    BOOL b=FALSE,f=FALSE;t->view->get_CanGoBack(&b);t->view->get_CanGoForward(&f);
    if(back?!TabPast(*t,b):!TabAhead(*t,b,f))return false;
    // Asked for its sessionStorage; typed text, or a page that guards against being left: the person is asked first, as the
    // engine would. The engine's own history is read before it goes (the pages ahead of this one).
    auto go=[back,weak=EngineTab(t)]{
        auto tab=weak.lock();if(!tab||halted||tab->closed||tab->plumeChecking||tab->unloaded||!tab->controller.p||(back?tab->past:tab->ahead).empty())return;
        auto& from=back?tab->past:tab->ahead;auto& to=back?tab->ahead:tab->past;
        const std::wstring uri=back?from.back():from.front(),here=tab->home?L"":tab->uri;
        if(back){from.pop_back();to.insert(to.begin(),here);}else{from.erase(from.begin());to.push_back(here);}
        TabDropEngine(tab);tab->duplicateScroll={};tab->uri=uri;tab->home=uri.empty();tab->blankIsHome=tab->home;tab->title=tab->home?std::wstring(TR(tab_new)):AddressBar::MatchText(uri);
        tab->snapshot.reset();Log(L"PLUME tab "+std::to_wstring(tab->serial)+(back?L" back past its reload":L" forward past its reload"));
        ApplyPages();if(tab==Active())Update();InvalidateChrome();};
    auto leave=[weak=EngineTab(t),go]{auto tab=weak.lock();if(tab)CallEngine(tab,L"Page.getNavigationHistory",L"{}",[weak,go](const std::wstring& json){if(auto tab=weak.lock())TabKeepHistory(*tab,Utf8(json));Defer(go);});};
    return TabAsk(t,[leave](const std::shared_ptr<Tab>& tab,TabAnswer answer){
        if(answer==TabAnswer::Free){leave();return;}
        AskModal(MD::BeforeUnloadSpec(OriginLabel(tab->uri),false),tab,[leave](const MD::Result& r){if(r.button==MD::AcceptButton)leave();});});
}
// ---- Closing a tab, or the window, over an unsaved document ------------------------------------------------------------
// Closing a WebView asks its page nothing: its « beforeunload » is run here first, with the engine's own rule (only once the
// person has touched the page). A page that does not answer within LeaveMs does not hold the close.
bool TabMayObject(const std::shared_ptr<Tab>& t){
    if(!t||t->closed||halted||smoke||splitTest||workspaceTest||WorkspaceParked()||!t->view.p||t->home||t->sleeping||t->popupSetup||t->sandbox||t->hermesSpace||t->certificateError)return false;
    return !t->leaveAt||GetTickCount64()-t->leaveAt>10000;
}
void TabProbeLeave(const std::shared_ptr<Tab>& t,std::function<void(bool)> then){
    auto once=std::make_shared<std::function<void(bool)>>(std::move(then));auto end=[once](bool stays){if(auto f=std::move(*once)){*once=nullptr;f(stays);}};
    auto done=Callback<ICoreWebView2ExecuteScriptCompletedHandler,HRESULT,LPCWSTR>([end](HRESULT hr,LPCWSTR json)->HRESULT{const bool stays=SUCCEEDED(hr)&&json&&std::wstring(json)==L"\"G\"";Defer([end,stays]{end(stays);});return S_OK;});   // never from inside the answer of the WebView that closes
    const HRESULT hr=t->view->ExecuteScript(LR"JS((()=>{try{if(navigator.userActivation&&!navigator.userActivation.hasBeenActive)return 'S';const e=document.createEvent('BeforeUnloadEvent');e.initEvent('beforeunload',false,true);window.dispatchEvent(e);if(e.defaultPrevented||e.returnValue!=='')return 'G'}catch(_){}return 'S'})())JS",done);done->Release();
    if(FAILED(hr))Defer([end]{end(false);});else DeferAfter(LeaveMs,[end]{end(false);});
}
void TabConfirmLeave(const std::shared_ptr<Tab>& t,std::function<void(bool)> then){
    if(t!=Active()){const int i=TabIndexOf(t);if(i>=0)Select(i);}
    AskModal(MD::BeforeUnloadSpec(OriginLabel(t->uri),false),t,[t,then](const MD::Result& r){const bool leaves=r.button==MD::AcceptButton;if(leaves)t->leaveAt=GetTickCount64();Defer([then,leaves]{then(leaves);});});
}
// false: nothing to ask, close now. Else `then` runs if the page, or the person, agrees.
bool TabAskLeave(const std::shared_ptr<Tab>& t,std::function<void()> then){
    if(!TabMayObject(t))return false;if(t->leaveAsking)return true;t->leaveAsking=true;
    TabProbeLeave(t,[t,then](bool stays){t->leaveAsking=false;if(t->closed||halted)return;if(!stays||WorkspaceParked()){then();return;}
        TabConfirmLeave(t,[then](bool leaves){if(leaves)then();});});
    return true;
}
bool windowLeaveAsking=false,windowLeaveAgreed=false;
void WindowConfirmLeave(std::shared_ptr<std::vector<std::shared_ptr<Tab>>> stay,size_t k){
    while(k<stay->size()&&((*stay)[k]->closed||!TabMayObject((*stay)[k])))++k;
    if(k>=stay->size()){windowLeaveAsking=false;windowLeaveAgreed=true;PostMessageW(window,WM_CLOSE,0,0);return;}
    TabConfirmLeave((*stay)[k],[stay,k](bool leaves){if(leaves)WindowConfirmLeave(stay,k+1);else{windowLeaveAsking=false;SelfUpdateStays();Log(L"TABS window close cancelled: a page has work under way");}});
}
// WM_CLOSE: true while the pages of this profile are asked; WM_CLOSE comes again once all agree.
bool WindowAskLeave(){
    if(windowLeaveAsking)return true;if(windowLeaveAgreed){windowLeaveAgreed=false;return false;}
    std::vector<std::shared_ptr<Tab>> ask;for(auto& t:pages)if(TabMayObject(t))ask.push_back(t);if(ask.empty())return false;
    windowLeaveAsking=true;auto left=std::make_shared<size_t>(ask.size());auto stay=std::make_shared<std::vector<std::shared_ptr<Tab>>>();
    for(auto& t:ask)TabProbeLeave(t,[t,left,stay](bool stays){if(stays)stay->push_back(t);if(!--*left)WindowConfirmLeave(stay,0);});
    return true;
}
// ApplyPages: the tab shows its page again.
void PlumeShown(const std::shared_ptr<Tab>& t){
    t->plumeAsleep=0;t->refusedUntil=0;if(t->quietAt>1)t->quietAt=0;   // shown: whatever it held, it may be typed in again
    if(t->revivedAt){Log(L"PLUME tab "+std::to_wstring(t->serial)+L" back in "+std::to_wstring(GetTickCount64()-t->revivedAt)+L" ms");t->revivedAt=0;}
    if(t->snapshot){t->snapshot.reset();if(window)InvalidateRect(window,nullptr,FALSE);}
}

// The tab sleeps, or goes (`unload`), if its page agrees.
void TabRest(const std::shared_ptr<Tab>& t,bool unload){
    if(t->sleeping){if(unload)TabUnload(t);return;}   // asked before it slept (TabKept)
    TabAsk(t,[unload](const std::shared_ptr<Tab>& tab,TabAnswer answer){
        if(WorkspaceParked()||(unload?TabKept(tab,Active()):tab==Active()||tab->shown||tab->unloaded||tab->sleeping||TabInUse(tab)))return;   // shown again meanwhile
        if(answer==TabAnswer::Guarded){tab->refusedUntil=GetTickCount64()+RefusedAgainMs;Log(L"PLUME tab "+std::to_wstring(tab->serial)+L" has work under way: left alone");TabMemoryAt(tab->refusedUntil);return;}
        if(answer==TabAnswer::Typed){Log(L"PLUME tab "+std::to_wstring(tab->serial)+L" holds typed text: asleep, not unloaded");tab->plumeAsleep=2;SuspendTab(tab);return;}
        if(unload){TabUnload(tab);return;}
        Log(L"PLUME tab "+std::to_wstring(tab->serial)+L" asleep");tab->plumeAsleep=1;SuspendTab(tab);},true);
}

// Private memory of Fae and its engine, in MB (0: unknown).
int TreeMemoryMb(){
    auto of=[](HANDLE h)->SIZE_T{PROCESS_MEMORY_COUNTERS_EX c{};c.cb=sizeof(c);return h&&K32GetProcessMemoryInfo(h,reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&c),sizeof(c))?c.PrivateUsage:0;};
    Com<ICoreWebView2Environment8> env;Com<ICoreWebView2ProcessInfoCollection> list;UINT n=0;
    if(!environment.p||FAILED(environment->QueryInterface(IID_ICoreWebView2Environment8,(void**)&env.p))||!env.p||FAILED(env->GetProcessInfos(&list.p))||!list.p||FAILED(list->get_Count(&n)))return 0;
    SIZE_T total=of(GetCurrentProcess());
    for(UINT i=0;i<n;++i){Com<ICoreWebView2ProcessInfo> p;INT32 pid=0;if(FAILED(list->GetValueAtIndex(i,&p.p))||!p.p||FAILED(p->get_ProcessId(&pid)))continue;
        if(HANDLE h=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,(DWORD)pid)){total+=of(h);CloseHandle(h);}}
    return (int)(total>>20);
}
// Hidden tabs with a page, the one left last first. Hermès' own are not the person's: they take none of the tabs kept.
std::vector<std::shared_ptr<Tab>> HiddenTabs(){
    auto active=Active();std::vector<std::shared_ptr<Tab>> out;
    for(auto& t:pages)if(t!=active&&!t->closed&&!t->unloaded&&!t->shown&&!t->hermesSpace&&t->view.p)out.push_back(t);
    std::stable_sort(out.begin(),out.end(),[](const auto& a,const auto& b){return a->hiddenAt>b->hiddenAt;});return out;
}
void TabMemoryTick(){
    if(window)KillTimer(window,TabMemoryTimerId);tabMemoryDue=0;
    if(halted||WorkspaceParked())return;
    const auto plan=BrowserSettings::PlanOf(settings);const bool plume=settings.plume,smooth=BrowserSettings::PerformanceOf(settings)==BrowserSettings::Performance::Smooth;
    const ULONGLONG now=GetTickCount64(),grace=TabGrace();const auto active=Active();const auto hidden=HiddenTabs();
    ULONGLONG next=0;const auto wake=[&](ULONGLONG at){next=next?std::min(next,at):at;};
    // Past the number of tabs kept; a new tab page left behind counts for nothing: it opens again as fast as a new one.
    std::vector<std::shared_ptr<Tab>> left;bool going=false;int kept=0;
    for(auto& t:hidden){
        const bool spare=t->home&&!smooth;const bool over=spare||kept>=plan.live;if(!spare)++kept;
        if(t->plumeChecking){going=true;continue;}
        if(TabKept(t,active))continue;
        if(t->refusedUntil>now){wake(t->refusedUntil);continue;}
        if(t->quietAt>1&&now-t->quietAt<TabQuiet()){wake(t->quietAt+TabQuiet());continue;}
        const ULONGLONG age=now-t->hiddenAt;
        if(over){if(age>=grace){TabRest(t,true);going=true;}else wake(t->hiddenAt+grace);continue;}
        if(plume&&!t->sleeping){if(age>=PlumeSleepAfterMs)TabRest(t,false);else wake(t->hiddenAt+PlumeSleepAfterMs);}
        if(t!=hidden.front())left.push_back(t);
    }
    // The memory budget: one tab at a time, the oldest first, measured again once it is gone.
    if(plan.softMb>0&&!left.empty()){
        auto oldest=left.back();const ULONGLONG age=now-oldest->hiddenAt;
        if(going)wake(now+BudgetStepMs);
        else if(age<grace)wake(oldest->hiddenAt+grace);
        else{const int mb=TreeMemoryMb();const bool hard=mb>plan.hardMb,soft=mb>plan.softMb;
            if(hard||(soft&&age>=BudgetAgeMs)){Log(L"MEMORY "+std::to_wstring(mb)+L" MB over the budget ("+std::to_wstring(hard?plan.hardMb:plan.softMb)+L")");TabRest(oldest,true);wake(now+BudgetStepMs);}
            else wake(now+BudgetPollMs);}
    }
    if(next)TabMemoryAt(next);
}

// ---- Windows short of memory -----------------------------------------------------------------------------------------
HANDLE lowMemoryEvent=nullptr,lowMemoryWait=nullptr;
// One wait at a time, on a thread of the system's pool; armed again a minute after it was answered.
void LowMemoryArm(){
    if(halted||!window)return;
    if(!lowMemoryEvent)lowMemoryEvent=CreateMemoryResourceNotification(LowMemoryResourceNotification);
    if(lowMemoryWait){UnregisterWait(lowMemoryWait);lowMemoryWait=nullptr;}
    if(!lowMemoryEvent||!RegisterWaitForSingleObject(&lowMemoryWait,lowMemoryEvent,[](PVOID to,BOOLEAN){PostMessageW((HWND)to,LowMemoryMessage,0,0);},window,INFINITE,WT_EXECUTEONLYONCE))Log(L"MEMORY low-memory notice unavailable");
}
void LowMemory(){
    if(halted)return;
    DeferAfter(60*1000,[]{LowMemoryArm();});if(WorkspaceParked())return;
    const ULONGLONG now=GetTickCount64();const auto active=Active();const auto hidden=HiddenTabs();int n=0;
    for(size_t k=1;k<hidden.size();++k){auto& t=hidden[k];if(t->plumeChecking||t->refusedUntil>now||now-t->hiddenAt<LowMemoryAgeMs||(t->quietAt>1&&now-t->quietAt<LowMemoryAgeMs)||TabKept(t,active))continue;TabRest(t,true);++n;}
    Log(L"MEMORY low in Windows: "+std::to_wstring(n)+L" tab(s) let go");
}
// Réglages › Performances.
void ApplyPerformance(){
    const auto plan=BrowserSettings::PlanOf(settings);const auto p=BrowserSettings::PerformanceOf(settings);
    Log(std::wstring(L"SETTINGS performance ")+(p==BrowserSettings::Performance::Plume?L"plume":p==BrowserSettings::Performance::Smooth?L"smooth":L"balanced")+L", tabs "+std::to_wstring(plan.live)+L", budget "+std::to_wstring(plan.softMb)+L" / "+std::to_wstring(plan.hardMb)+L" MB");
    TabMemorySchedule();
}
