#pragma once
// « Pont Hermès »: Hermès' spaces, their tabs and what it may do in them. Included once by main.cpp; the
// server is src/hermes-bridge.h, the pages' side src/hermes-page.h, the drawings src/hermes-ui.h.
//  - A space is one goal, by name. Its tabs are ordinary tabs of the window and the profile, always after the person's
//    own (OwnCount), opened behind: they never become the active tab, take no focus, move no pointer. 5 at most.
//  - An action only ever reaches a tab of the space it names; of the person's tabs, `tabs` gives title and site.
//  - Who holds the hand (Space::hand): while the person has it every action is refused, reading included. « Reprendre la
//    main » and « Arrêter » end what runs at once, the middle of a script included (Run::End). Only the person gives back.
//    What runs is always ended BEFORE a cursor is hidden: hiding it lets a glide under way arrive, and so its click go.
//  - An answer given in advance to a page's question (« dialog ») belongs to the one action it came with (Run::answer).
//  - While Hermès holds the hand a page of its tabs puts nothing in front of the person: its dialogs, permission
//    questions, file choosers and windows are answered here and told to Hermès (« notes »).
//  - Waits are on a condition, looked at again every 40 to 100 ms while they last. At rest: no timer, no script, no window.
//  - A page out of sight has no picture and loads nothing « when seen »: for a picture, a scroll or a hover it is drawn
//    beside the window for a second (Stage), as a page that opens is.
//  - A file goes to a page only by `upload`, by its full path, never one of Fae's own folder but its downloads. The
//    band and the cursor name it.
// Logs never hold a name, an address, a text or the token.
#include "hermes-bridge.h"
#include "hermes-page.h"
#include "hermes-ui.h"
void CreateTab(std::wstring uri,int index,std::wstring title,const PopupHost::RequestPtr& popup);

namespace Hermes {
using SJ=StrictJson::Value;
constexpr int MaxTabs=5,MaxSpaces=5;constexpr UINT ActionMs=30000,OpenMs=45000,AwakeMs=5000;
struct Answer{bool ok=true;SJ value;std::string code,error;};
Answer No(std::string code,std::string error){Answer a;a.ok=false;a.code=std::move(code);a.error=std::move(error);return a;}
struct ScriptHost{Com<ICoreWebView2Controller> controller;Com<ICoreWebView2> view;bool closed=false;};
void CloseHost(const std::shared_ptr<ScriptHost>& h){if(!h||h->closed)return;h->closed=true;Defer([h]{if(h->controller.p)h->controller->Close();h->view.set(nullptr);h->controller.set(nullptr);});}   // never inside one of its own events
// One thing asked for, until its answer. A script is a run whose actions are runs of their own (`child`).
// What it started for itself (`inner`: a script's actions, the looks of a wait) ends with it.
struct Run{
    bool over=false,waits=false;unsigned serial=0;std::shared_ptr<ScriptHost> host;std::function<void(Answer)> done;
    std::weak_ptr<Run> parent;std::vector<std::weak_ptr<Run>> inner;std::optional<std::wstring> answer;   // answer: what the next confirm / prompt of its page gets
    void Adopt(const std::shared_ptr<Run>& r){inner.erase(std::remove_if(inner.begin(),inner.end(),[](const auto& w){auto i=w.lock();return !i||i->over;}),inner.end());inner.push_back(r);}
    void End(Answer a){if(over)return;over=true;CloseHost(host);host=nullptr;auto kids=std::move(inner);inner.clear();auto f=std::move(done);done=nullptr;for(auto& w:kids)if(auto r=w.lock())r->End(a);if(f)f(std::move(a));}
};
using RunPtr=std::shared_ptr<Run>;
struct Space{
    int id=0;std::string name;std::wstring task,doing,asks;std::vector<std::wstring> done;bool mine=true;   // mine: Hermès holds the hand
    int numbers=0;unsigned last=0;std::vector<RunPtr> runs;std::vector<std::string> notes;
};
using SpacePtr=std::shared_ptr<Space>;
struct PageData{int number=0;long long next=1;bool awake=false;ULONGLONG usedAt=0;UINT64 domNav=0;bool prepared=false;std::weak_ptr<Run> acting;ULONGLONG stagedAt=0;std::function<bool(const SJ&)> chooser;};   // acting: the last action that touched the page; chooser: the `upload` that waits for the page's file chooser (false: it is over)
HermesBridge::Server server;Workspace* owner=nullptr;std::vector<SpacePtr> spaces;std::map<unsigned,PageData> data;std::vector<std::string> stopped;int nextSpace=1,opening=0;
std::vector<std::pair<std::shared_ptr<HermesBridge::Call>,RunPtr>> calls;
NativeChrome::HermesUI::Ghost ghost;NativeChrome::HermesUI::Bar bar;unsigned ghostSerial=0;bool drawn=false;

// For Réglages › Hermès, in memory only: when it last called, the tasks that ended (the latest first).
struct Ended{std::wstring name;bool done=true;std::int64_t at=0;};
std::vector<Ended> ended;std::int64_t lastCall=0;
std::wstring TaskName(const Space& s){return s.task.empty()?EP::Widen(s.name):s.task;}
void Note(const Space& s,bool done){ended.insert(ended.begin(),{TaskName(s),done,NativeChrome::DownloadsUI::UnixNowMs()});if(ended.size()>5)ended.resize(5);}

SpacePtr ById(int id){for(auto& s:spaces)if(s->id==id)return s;return nullptr;}
SpacePtr Of(const std::shared_ptr<Tab>& t){return t&&t->hermesSpace?ById(t->hermesSpace):nullptr;}
std::vector<std::shared_ptr<Tab>> TabsOf(const Space& s){std::vector<std::shared_ptr<Tab>> v;for(auto& t:pages)if(t&&!t->closed&&t->hermesSpace==s.id)v.push_back(t);return v;}
int TabCount(){int n=0;for(auto& t:pages)n+=t&&!t->closed&&t->hermesSpace;return n;}
std::string PageName(const std::shared_ptr<Tab>& t){return "p"+std::to_string(data[t->serial].number);}
std::string Short(const std::wstring& s,size_t max){std::wstring o;for(wchar_t c:s)o+=c<32||c==0x2028||c==0x2029?L' ':c;if(o.size()>max){o.resize(max);if(o.back()>=0xD800&&o.back()<=0xDBFF)o.pop_back();o+=L"…";}return Utf8(o);}
const std::string* Text(const SJ& a,const char* key){const auto* v=a.Get(key);return v&&v->IsString()?&v->string:nullptr;}
double Number(const SJ& a,const char* key,double fallback,double lo,double hi){const auto* v=a.Get(key);return v&&v->IsNumber()?std::clamp(v->number,lo,hi):fallback;}
SJ Object(std::initializer_list<std::pair<const char*,SJ>> list){SJ o=SJ::Obj();for(auto& p:list)o.Set(p.first,p.second);return o;}

// ---- Who sees what ----------------------------------------------------------------------------------------------------
NativeChrome::HermesUI::Kit Kit(){return {instance,window,chrome.Factory(),chrome.WriteFactory(),chrome.FontCollection()};}
void Past(Space& s){if(!s.doing.empty()&&(s.done.empty()||s.done.back()!=s.doing)){s.done.push_back(s.doing);if(s.done.size()>8)s.done.erase(s.done.begin());}s.doing.clear();}   // the band's steps: what Hermès said it was doing, once it is over
void PlaceBar(RECT page){
    auto t=Active();auto s=Of(t);if(!s||InFullscreen()||halted||WorkspaceParked()){if(drawn){bar.Hide();if(!s||t->serial!=ghostSerial||InFullscreen())ghost.Hide();}return;}
    if(!drawn){drawn=true;ghost.Init(Kit());bar.Init(Kit());bar.onButton=[](int id){Defer([id]{HermesBarButton(id);});};}
    if(t->serial!=ghostSerial)ghost.Hide();
    NativeChrome::HermesUI::BarText b;b.name=TR(hermes_bar_name);b.waiting=!s->mine;b.primary=s->mine?TR(hermes_take_over):TR(hermes_give_back);b.stop=TR(hermes_stop);
    const std::wstring task=TaskName(*s);b.title=TR(hermes_title);b.done=s->done;b.phrase=s->mine||s->asks.empty()?task:s->asks;
    b.now=s->mine?(s->doing.empty()?std::wstring(TR(hermes_pill_working)):s->doing):std::wstring(s->asks.empty()?TR(hermes_bar_hand):TR(hermes_pill_waiting));if(s->mine&&s->doing.empty()&&!b.done.empty())b.now.clear();
    bar.Show(page,b);
}
void Say(const SpacePtr& s,const std::wstring& doing){if(s->doing==doing)return;Past(*s);s->doing=doing;if(auto t=Active();t&&t->hermesSpace==s->id)PlaceBar(PixelRect(ContentBox()));}
// The pill, the marks and the band. Their profile may be hidden in this window: the pill is there in every profile of it.
void OnScreen(std::function<void()> job){unownedCallbacks=true;Defer(std::move(job));unownedCallbacks=false;}   // runs in the profile on screen, whichever it is
void Changed(){if(halted||windowClosing)return;if(WorkspaceParked()){OnScreen([]{if(!WorkspaceParked()&&!windowClosing)Layout();});return;}Layout();settingsDrawer.Changed();}
// Three to six words beside the cursor.
std::wstring Label(const SJ& args,std::wstring fallback){
    std::wstring s=fallback;if(const auto* l=Text(args,"label"))if(!l->empty())s=EP::Widen(Short(EP::Widen(*l),80));
    int words=0;for(size_t i=0;i<s.size();++i)if(s[i]==L' '&&++words==6){s.resize(i);s+=L"…";break;}return s;
}
void ShowGhost(const SpacePtr& s,const std::shared_ptr<Tab>& t,double x,double y,const std::wstring& label,std::function<void()> then){
    Say(s,label);double zoom=1;if(t->controller.p)t->controller->get_ZoomFactor(&zoom);const double k=zoom*GetDpiForWindow(window)/96;
    if(x<0||t!=Active()||!t->shown||WorkspaceParked()||IsIconic(window)||!IsWindowVisible(window)){then();return;}
    ghostSerial=t->serial;ghost.Move({t->placed.left+static_cast<LONG>(std::lround(x*k)),t->placed.top+static_cast<LONG>(std::lround(y*k))},label,!motion.ReducedMotion(),std::move(then));
}

// ---- A page out of sight keeps running while Hermès uses it, and only then ---------------------------------------------
void Sleepy(unsigned serial){
    DeferAfter(AwakeMs,[serial]{auto it=data.find(serial);auto t=TabBySerial(serial);if(it==data.end()||!it->second.awake||!t)return;
        if(GetTickCount64()-it->second.usedAt<AwakeMs-100){Sleepy(serial);return;}
        it->second.awake=false;CallEngine(t,L"Emulation.setFocusEmulationEnabled",L"{\"enabled\":false}");if(ghostSerial==serial)ghost.Hide();if(auto s=Of(t))Say(s,L"");});
}
void Wake(const std::shared_ptr<Tab>& t){auto& d=data[t->serial];d.usedAt=GetTickCount64();if(d.awake)return;d.awake=true;CallEngine(t,L"Emulation.setFocusEmulationEnabled",L"{\"enabled\":true}");Sleepy(t->serial);}
constexpr UINT StageMs=900;
void Unstage(unsigned serial,UINT ms){
    DeferAfter(ms,[serial]{auto it=data.find(serial);auto t=TabBySerial(serial);if(it==data.end()||!t||!t->hermesStaged)return;
        if(const auto since=GetTickCount64()-it->second.stagedAt;since+50<StageMs){Unstage(serial,static_cast<UINT>(StageMs-since));return;}
        t->hermesStaged=false;ApplyPages();});
}
// True: the page draws now (on screen, or beside the window).
bool Stage(const std::shared_ptr<Tab>& t){if(t->shown)return true;if(WorkspaceParked()||IsIconic(window)||!IsWindowVisible(window))return false;data[t->serial].stagedAt=GetTickCount64();if(!t->hermesStaged){t->hermesStaged=true;ApplyPages();Unstage(t->serial,StageMs);}return true;}
void Choosers(const std::shared_ptr<Tab>& t,bool held){CallEngine(t,L"Page.setInterceptFileChooserDialog",held?L"{\"enabled\":true}":L"{\"enabled\":false}");}
void Prepare(const std::shared_ptr<Tab>& t){
    auto& d=data[t->serial];if(d.prepared||!t->view.p)return;d.prepared=true;std::weak_ptr<Tab> weak=t;
    Com<ICoreWebView2_2> v2;if(SUCCEEDED(t->view->QueryInterface(IID_ICoreWebView2_2,(void**)&v2.p))&&v2.p){EventRegistrationToken token{};
        auto loaded=Callback<ICoreWebView2DOMContentLoadedEventHandler,ICoreWebView2*,ICoreWebView2DOMContentLoadedEventArgs*>([weak](ICoreWebView2*,ICoreWebView2DOMContentLoadedEventArgs* a)->HRESULT{
            auto t=weak.lock();UINT64 id=0;if(t&&t->hermesSpace&&a&&SUCCEEDED(a->get_NavigationId(&id)))data[t->serial].domNav=id;return S_OK;});
        v2->add_DOMContentLoaded(loaded,&token);loaded->Release();}
    Com<ICoreWebView2DevToolsProtocolEventReceiver> asks;if(SUCCEEDED(t->view->GetDevToolsProtocolEventReceiver(L"Page.fileChooserOpened",&asks.p))&&asks.p){EventRegistrationToken token{};
        auto opened=Callback<ICoreWebView2DevToolsProtocolEventReceivedEventHandler,ICoreWebView2*,ICoreWebView2DevToolsProtocolEventReceivedEventArgs*>([weak](ICoreWebView2*,ICoreWebView2DevToolsProtocolEventReceivedEventArgs* a)->HRESULT{
            auto t=weak.lock();LPWSTR j=nullptr;if(halted||!HermesDrives(t)||!a||FAILED(a->get_ParameterObjectAsJson(&j))||!j)return S_OK;const std::string json=Utf8(j);CoTaskMemFree(j);
            SJ v;auto f=std::move(data[t->serial].chooser);data[t->serial].chooser=nullptr;if(!f||!StrictJson::Parse(json,v)||!f(v))HermesNote(t,"la page demande un fichier : joins-le avec upload (rien n'a été choisi)");return S_OK;});
        asks->add_DevToolsProtocolEventReceived(opened,&token);opened->Release();}
    CallEngine(t,L"Page.enable",L"{}");auto s=Of(t);Choosers(t,s&&s->mine);
    if(IsRectEmpty(&t->placed)&&t->controller.p){RECT r;GetClientRect(window,&r);if(r.right<S(400))r={0,0,S(1280),S(800)};t->controller->put_Bounds(r);}   // its profile is hidden in this window: no layout gave it a size
}

// ---- Runs -------------------------------------------------------------------------------------------------------------
void Forget(const SpacePtr& s){s->runs.erase(std::remove_if(s->runs.begin(),s->runs.end(),[](const RunPtr& r){return r->over;}),s->runs.end());}
// `but`: that run and the script it belongs to go on.
void EndAll(const SpacePtr& s,const Answer& a,bool waiters,const RunPtr& but=nullptr){const auto script=but?but->parent.lock():nullptr;auto runs=s->runs;for(auto& r:runs)if((waiters||!r->waits)&&r!=but&&r!=script)r->End(a);Forget(s);}
RunPtr NewRun(const SpacePtr& s,const RunPtr& parent,UINT ms,std::function<void(Answer)> done){
    auto r=std::make_shared<Run>();r->done=std::move(done);if(parent){r->parent=parent;parent->Adopt(r);}Forget(s);s->runs.push_back(r);
    if(ms)DeferAfter(ms,[w=std::weak_ptr<Run>(r)]{if(auto r=w.lock())r->End(No("delai","La page n'a pas répondu à temps."));});
    return r;
}
// The isolated world the page's library lives in. Asked for at each call: the engine gives the same one back for the same
// document, and another once the page has changed.
void World(const RunPtr& run,const std::shared_ptr<Tab>& t,std::function<void(long long)> then,int tries=0){
    if(run->over)return;if(!t||t->closed||!t->view.p){run->End(No("onglet_ferme","L'onglet a été fermé."));return;}
    Wake(t);auto again=[=]{if(run->over)return;if(tries>=50){run->End(No("page","La page ne se laisse pas lire."));return;}DeferAfter(40,[=]{World(run,t,then,tries+1);});};
    CallEngine(t,L"Page.getFrameTree",L"{}",[=](const std::wstring& tree){
        if(run->over)return;const auto frame=tree.empty()?std::wstring():Vault::MainFrameId(tree);if(frame.empty()){again();return;}
        CallEngine(t,L"Page.createIsolatedWorld",L"{\"frameId\":"+Vault::JsonString(frame)+L",\"worldName\":\"fae-hermes\"}",[=](const std::wstring& world){
            if(run->over)return;const long long context=world.empty()?0:Vault::ContextIdOf(world);if(!context){again();return;}then(context);});});
}
void InPage(const RunPtr& run,const std::shared_ptr<Tab>& t,const std::string& op,const SJ& args,std::function<void(const SJ&)> then){
    World(run,t,[=](long long context){
            std::string list=StrictJson::Serialize(args);list=list.substr(1,list.size()-2);   // the array's items
            const std::wstring call=std::wstring(L"(globalThis.__faeHermes=globalThis.__faeHermes||")+HermesPageLib+L")("+std::to_wstring(data[t->serial].next)+L","+Vault::JsonString(EP::Widen(op))+(list.empty()?L"":L","+EP::Widen(list))+L")";
            CallEngine(t,L"Runtime.evaluate",L"{\"contextId\":"+std::to_wstring(context)+L",\"returnByValue\":true,\"expression\":"+Vault::JsonString(call)+L"}",[=](const std::wstring& json){
                if(run->over)return;SJ all;StrictJson::Limits l;l.maxBytes=16u<<20;l.maxStringBytes=8u<<20;l.maxItems=1u<<18;
                const SJ* r=!json.empty()&&StrictJson::Parse(Utf8(json),all,nullptr,l)?all.Get("result"):nullptr;const SJ* v=r?r->Get("value"):nullptr;const SJ* ok=v?v->Get("ok"):nullptr;
                if(!ok){run->End(No("page_changee","La page a changé pendant l'action : relis-la (read) avant de recommencer."));return;}
                if(const auto* n=v->Get("next");n&&n->integral&&!t->closed)data[t->serial].next=std::max<long long>(data[t->serial].next,n->integer);
                if(!ok->boolean){const auto* c=Text(*v,"code");const auto* e=Text(*v,"error");run->End(No(c?*c:"page",e?*e:""));return;}
                const SJ* value=v->Get("value");then(value?*value:SJ());});});
}
// The document asked for is there: its navigation started (`from`: the stamp it must reach) and its content is parsed.
void Settled(const RunPtr& run,const std::shared_ptr<Tab>& t,std::uint64_t from,std::function<void()> then){
    if(run->over)return;if(!t||t->closed){run->End(No("onglet_ferme","L'onglet a été fermé."));return;}
    auto& d=data[t->serial];const bool there=t->view.p&&!t->popupSetup&&t->navStamp>=from&&(!t->navInFlight||d.domNav==t->navInFlight);
    if(!there){DeferAfter(40,[=]{Settled(run,t,from,then);});return;}
    if(!t->errorPage.shown.empty()){run->End(No("page_injoignable","La page ne s'est pas ouverte : "+Utf8(t->errorPage.code.empty()?std::wstring(L"adresse injoignable"):t->errorPage.code)));return;}
    if(!t->https.shown.empty()){run->End(No("page_non_securisee","Le site n'a pas de connexion sécurisée : passe la main à l'utilisateur (handOff)."));return;}
    then();
}
void Where(const RunPtr& run,const std::shared_ptr<Tab>& t){InPage(run,t,"where",SJ::Arr(),[run,t](const SJ& v){SJ o=v;o.Set("page",SJ::Str(PageName(t)));Answer a;a.value=o;run->End(a);});}

// ---- Hands ------------------------------------------------------------------------------------------------------------
// The tasks the person stopped, one name a line, the newest last: kept for the profile, so neither a restart nor the
// setting turned off and on makes Fae forget them. 200 at most.
std::wstring StoppedFile(){return dataDir+L"\\hermes-stopped";}
void ReadStopped(){stopped.clear();std::string b;if(!ProfileStore::ReadAll(StoppedFile(),b))return;std::istringstream in(b);for(std::string l;std::getline(in,l);)if(!l.empty())stopped.push_back(l);}
bool Stopped(const std::string& name){return std::find(stopped.begin(),stopped.end(),name)!=stopped.end();}
void SetStopped(const std::string& name,bool on){
    if(!on&&!Stopped(name))return;stopped.erase(std::remove(stopped.begin(),stopped.end(),name),stopped.end());if(on)stopped.push_back(name);
    if(stopped.size()>200)stopped.erase(stopped.begin(),stopped.end()-200);std::string out;for(auto& n:stopped)out+=n+"\n";
    if(!ProfileStore::WriteAtomic(StoppedFile(),out))Log(L"HERMES stopped tasks not saved: kept for this session only");
}
void Release(const std::shared_ptr<Tab>& t){   // an Hermès tab becomes one of the person's, right after them; its mark stays
    if(!t||!t->hermesSpace)return;if(auto it=data.find(t->serial);it!=data.end()){if(it->second.awake)CallEngine(t,L"Emulation.setFocusEmulationEnabled",L"{\"enabled\":false}");data.erase(it);}
    t->hermesStaged=false;Choosers(t,false);if(ghostSerial==t->serial)ghost.Hide();
    auto active=Active();const int own=OwnCount(),at=TabIndexOf(t);t->hermesSpace=0;if(!t->shown)t->hiddenAt=GetTickCount64();TabMemorySchedule();   /* the memory policy sees it from now on (src/tab-memory.h) */if(at>own){pages.erase(pages.begin()+at);pages.insert(pages.begin()+own,t);if(active)current=TabIndexOf(active);}
}
void Remove(const SpacePtr& s){spaces.erase(std::remove(spaces.begin(),spaces.end(),s),spaces.end());}
void TakeOver(const SpacePtr& s,const std::wstring& asks,const RunPtr& asked=nullptr){   // asked: the handOff itself; none: the person took over
    if(!s->mine)return;const bool byPerson=!asked;s->mine=false;s->asks=asks;Past(*s);
    EndAll(s,No("main_utilisateur",byPerson?"L'utilisateur a repris la main : attends qu'il la rende (waitForControl).":"La main est à l'utilisateur : attends qu'il la rende (waitForControl)."),false,asked);
    for(auto& t:TabsOf(*s)){Choosers(t,false);if(auto& d=data[t->serial];d.awake)d.usedAt=0;}
    ghost.Hide();Log(byPerson?L"HERMES the person took over":L"HERMES handed over");Changed();
}
void GiveBack(const SpacePtr& s){
    if(s->mine)return;s->mine=true;s->asks.clear();for(auto& t:TabsOf(*s))Choosers(t,true);
    Answer a;a.value=Object({{"control",SJ::Str("hermes")}});auto runs=s->runs;for(auto& r:runs)if(r->waits)r->End(a);Forget(s);Log(L"HERMES handed back");Changed();
}
void Stop(const SpacePtr& s){   // the person's: the pages stay, as theirs
    Note(*s,false);Remove(s);SetStopped(s->name,true);EndAll(s,No("arrete","L'utilisateur a arrêté cette tâche."),true);for(auto& t:TabsOf(*s))Release(t);Log(L"HERMES stopped by the person");Changed();
}

// ---- Actions ----------------------------------------------------------------------------------------------------------
void Perform(const SpacePtr& s,const std::string& op,const SJ& args,const RunPtr& run);
bool WebAddress(const std::wstring& u){return (u.rfind(L"http://",0)==0||u.rfind(L"https://",0)==0)&&AddressBar::Navigable(u);}
std::shared_ptr<Tab> PageArg(const Space& s,const SJ& a){
    const auto tabs=TabsOf(s);const auto* name=Text(a,"page");
    for(auto& t:tabs)if(name?PageName(t)==*name:t->serial==s.last)return t;return name||tabs.empty()?nullptr:tabs.back();
}
SJ TabRow(const std::shared_ptr<Tab>& t){return Object({{"page",SJ::Str(PageName(t))},{"title",SJ::Str(Short(t->title,200))},{"url",SJ::Str(Utf8(t->uri))}});}
SJ TabList(const Space& s){SJ a=SJ::Arr();for(auto& t:TabsOf(s))a.Push(TabRow(t));return a;}
void Mouse(const std::shared_ptr<Tab>& t,const wchar_t* type,double x,double y,std::function<void(const std::wstring&)> then){
    std::ostringstream at;at.imbue(std::locale::classic());at<<"\"x\":"<<x<<",\"y\":"<<y;const bool move=!wcscmp(type,L"mouseMoved");
    CallEngine(t,L"Input.dispatchMouseEvent",std::wstring(L"{\"type\":\"")+type+L"\","+EP::Widen(at.str())+(move?L"}":L",\"button\":\"left\",\"clickCount\":1}"),std::move(then));
}
// A real click. Stopped between the two: the button goes up away from the target, which is then not clicked.
void Hit(const RunPtr& run,const std::shared_ptr<Tab>& t,double x,double y,std::function<void()> then){
    data[t->serial].acting=run;Mouse(t,L"mouseMoved",x,y,nullptr);   // a page out of sight never answers this one: not waited for
    Mouse(t,L"mousePressed",x,y,[=](const std::wstring&){const bool off=run->over;Mouse(t,L"mouseReleased",off?-1:x,off?-1:y,[=](const std::wstring&){if(!run->over)then();});});
}
// ---- Files ------------------------------------------------------------------------------------------------------------
std::wstring RealPath(const std::wstring& path,bool folder){   // links and short names resolved, in lower case; "" when it cannot be read
    HANDLE f=CreateFileW(path.c_str(),folder?FILE_READ_ATTRIBUTES:GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,folder?FILE_FLAG_BACKUP_SEMANTICS:FILE_ATTRIBUTE_NORMAL,nullptr);if(f==INVALID_HANDLE_VALUE)return {};
    std::wstring s(32768,L'\0');const DWORD n=GetFileType(f)==FILE_TYPE_DISK?GetFinalPathNameByHandleW(f,s.data(),static_cast<DWORD>(s.size()),FILE_NAME_NORMALIZED|VOLUME_NAME_DOS):0;CloseHandle(f);s.resize(n<s.size()?n:0);if(!s.empty())CharLowerBuffW(s.data(),static_cast<DWORD>(s.size()));return s;
}
// The paths of `upload`, checked: what stands in the way, else nothing and `out`.
std::optional<Answer> FilesArg(const SJ& args,std::vector<std::wstring>& out){
    const auto* l=args.Get("files");if(!l||!l->IsArray()||l->items.empty()||l->items.size()>20)return No("fichier","Il faut de 1 à 20 chemins complets (files).");
    auto within=[](const std::wstring& path,const std::wstring& folder){return !folder.empty()&&path.size()>folder.size()&&path.compare(0,folder.size(),folder)==0&&(folder.back()==L'\\'||path[folder.size()]==L'\\');};
    const auto own=RealPath(base,true),saved=RealPath(EffectiveDownloadFolder(),true);
    for(auto& i:l->items){
        std::wstring p=i.IsString()?EP::Widen(i.string):L"";std::replace(p.begin(),p.end(),L'/',L'\\');const std::string name=Short(p.substr(p.find_last_of(L'\\')+1),80);
        if(p.size()<4||!iswalpha(p[0])||p[1]!=L':'||p[2]!=L'\\'||p.find(L':',2)!=std::wstring::npos)return No("fichier","Il faut le chemin complet d'un fichier de ce PC : « C:\\…\\nom.ext ».");
        const auto real=RealPath(p,false);if(real.empty())return No("fichier","« "+name+" » n'existe pas ou ne se laisse pas lire.");
        if(own.empty()||(within(real,own)&&!(within(saved,own)&&within(real,saved))))return No("fichier_refuse","« "+name+" » est dans le dossier de Fae : ces fichiers ne partent pas.");
        out.push_back(p);}
    return std::nullopt;
}
void GiveFiles(const RunPtr& run,const std::shared_ptr<Tab>& t,const std::wstring& field,const std::vector<std::wstring>& files,std::function<void()> then){
    std::wstring list;for(auto& f:files)list+=(list.empty()?L"":L",")+Vault::JsonString(f);data[t->serial].acting=run;
    CallEngine(t,L"DOM.setFileInputFiles",L"{"+field+L",\"files\":["+list+L"]}",[=](const std::wstring& r){if(run->over)return;if(r.empty()){run->End(No("fichier","La page n'a pas pris le fichier : relis-la (read)."));return;}then();});
}
void Attach(const RunPtr& run,const std::shared_ptr<Tab>& t,const SJ& found,const std::vector<std::wstring>& files,std::function<void()> then){
    const auto* field=found.Get("field");const auto* mark=found.Get("mark");
    if(field&&field->boolean&&mark){World(run,t,[=](long long context){
        CallEngine(t,L"Runtime.evaluate",L"{\"contextId\":"+std::to_wstring(context)+L",\"objectGroup\":\"fae-hermes\",\"expression\":\"globalThis.__faeHermes?.el("+std::to_wstring(mark->integer)+L")\"}",[=](const std::wstring& json){
            if(run->over)return;SJ v;const auto* r=StrictJson::Parse(Utf8(json),v)?v.Get("result"):nullptr;const auto* id=r?Text(*r,"objectId"):nullptr;if(!id){run->End(No("page_changee","La page a changé pendant l'action : relis-la (read) avant de recommencer."));return;}
            GiveFiles(run,t,L"\"objectId\":"+Vault::JsonString(EP::Widen(*id)),files,[=]{CallEngine(t,L"Runtime.releaseObjectGroup",L"{\"objectGroup\":\"fae-hermes\"}");then();});});});return;}
    // A button: clicked, the page then asks for a file, which is answered here and never shown.
    const auto* x=found.Get("x");const auto* y=found.Get("y");if(!x||!y){run->End(No("invisible","Ce bouton n'a pas de place dans la page."));return;}
    data[t->serial].chooser=[=](const SJ& v){if(run->over)return false;const auto* node=v.Get("backendNodeId");const auto* mode=Text(v,"mode");
        if(!node||!node->integral){run->End(No("utilise_handoff","Cette page ouvre sa propre fenêtre de fichiers : passe la main à l'utilisateur (handOff)."));return true;}
        if(files.size()>1&&(!mode||*mode!="selectMultiple")){run->End(No("un_seul_fichier","Ce bouton ne prend qu'un fichier."));return true;}
        GiveFiles(run,t,L"\"backendNodeId\":"+std::to_wstring(node->integer),files,then);return true;};
    Hit(run,t,x->number,y->number,[=]{DeferAfter(6000,[=]{auto it=data.find(t->serial);if(run->over||it==data.end()||!it->second.chooser)return;it->second.chooser=nullptr;run->End(No("pas_de_fichier","Le clic est parti, mais la page n'a pas demandé de fichier : relis-la (read)."));});});
}
// The page as it is drawn, in JPEG. What its secret fields hold is hidden meanwhile, as in a reading.
void Shot(const RunPtr& run,const std::shared_ptr<Tab>& t){
    if(!Stage(t)){run->End(No("fenetre_reduite","Pas d'image tant que la fenêtre de Fae est réduite ou montre un autre profil : lis la page (read)."));return;}
    SJ on=SJ::Arr();on.Push(SJ::Bool(true));InPage(run,t,"veil",on,[=](const SJ& v){const auto* n=v.Get("veiled");const bool veiled=n&&n->number>0;Stage(t);
        DeferAfter(10000,[w=std::weak_ptr<Run>(run)]{if(auto r=w.lock())r->End(No("image","La page n'a pas donné d'image : lis-la (read)."));});
        CallEngine(t,L"Page.captureScreenshot",L"{\"format\":\"jpeg\",\"quality\":80}",[=](const std::wstring& json){
            if(veiled&&!t->closed){SJ off=SJ::Arr();off.Push(SJ::Bool(false));InPage(std::make_shared<Run>(),t,"veil",off,[](const SJ&){});}   // a run of its own: done even when this one was stopped
            if(run->over)return;const std::wstring key=L"\"data\":\"";const auto at=json.find(key);const auto end=at==std::wstring::npos?at:json.find(L'"',at+key.size());std::string image;
            if(end!=std::wstring::npos)for(size_t i=at+key.size();i<end;++i)if(json[i]!=L'\\')image+=static_cast<char>(json[i]);
            if(image.empty()){run->End(No("image","La page n'a pas donné d'image : lis-la (read)."));return;}
            Answer a;a.value=Object({{"page",SJ::Str(PageName(t))},{"title",SJ::Str(Short(t->title,200))},{"url",SJ::Str(Utf8(t->uri))},{"type",SJ::Str("image/jpeg")},{"image",SJ::Str(image)}});run->End(a);});});
}
struct KeyInfo{const char* name;int code;const wchar_t* text;};
constexpr KeyInfo Keys[]={{"Enter",13,L"\r"},{"Escape",27,L""},{"Tab",9,L""},{"Backspace",8,L""},{"Delete",46,L""},{"Space",32,L" "},{"ArrowUp",38,L""},{"ArrowDown",40,L""},{"ArrowLeft",37,L""},{"ArrowRight",39,L""},{"Home",36,L""},{"End",35,L""},{"PageUp",33,L""},{"PageDown",34,L""}};
void Press(const RunPtr& run,const std::shared_ptr<Tab>& t,const KeyInfo& k){
    const std::wstring name=EP::Widen(k.name),key=name==L"Space"?L" ":name,common=L"\"key\":"+Vault::JsonString(key)+L",\"code\":"+Vault::JsonString(name)+L",\"windowsVirtualKeyCode\":"+std::to_wstring(k.code)+L"}";
    data[t->serial].acting=run;CallEngine(t,L"Input.dispatchKeyEvent",(*k.text?L"{\"type\":\"keyDown\",\"text\":"+Vault::JsonString(k.text)+L",":std::wstring(L"{\"type\":\"rawKeyDown\","))+common,[=](const std::wstring&){
        CallEngine(t,L"Input.dispatchKeyEvent",L"{\"type\":\"keyUp\","+common,[=](const std::wstring&){if(!run->over)Settled(run,t,0,[=]{Where(run,t);});});});
}
void WaitFor(const RunPtr& run,const std::shared_ptr<Tab>& t,const SJ& conditions){   // its time limit is the run's own (Perform), whatever the page does
    auto check=std::make_shared<Run>();run->Adopt(check);check->done=[=](Answer a){   // a page that changes meanwhile is looked at again
        if(run->over)return;if(!a.ok&&a.code!="page_changee"&&a.code!="page"){run->End(a);return;}
        const auto* met=a.value.Get("met");if(a.ok&&met&&met->boolean){Where(run,t);return;}
        DeferAfter(100,[=]{if(!run->over)WaitFor(run,t,conditions);});};
    SJ list=SJ::Arr();list.Push(conditions);Settled(check,t,0,[=]{InPage(check,t,"check",list,[check](const SJ& v){Answer a;a.value=v;check->End(a);});});
}
void ScriptMessage(const SpacePtr& s,const RunPtr& run,const std::wstring& json){
    SJ m;StrictJson::Limits l;l.maxBytes=16u<<20;l.maxStringBytes=8u<<20;l.maxItems=1u<<18;if(run->over)return;
    if(!StrictJson::Parse(Utf8(json),m,nullptr,l)){run->End(No("script","La réponse du script est trop grande ou trop profonde pour Fae : rends-en moins (des lignes filtrées, pas toute la page)."));return;}auto host=run->host;
    if(const auto* end=m.Get("end");end&&end->boolean){
        const auto* ok=m.Get("ok");const auto* log=m.Get("log");const auto* v=m.Get("value");SJ o=SJ::Obj();if(log&&!log->items.empty())o.Set("log",*log);
        if(ok&&ok->boolean){o.Set("value",v?*v:SJ());Answer a;a.value=o;run->End(a);}
        else{const auto* c=Text(m,"code");const auto* e=Text(m,"error");auto a=No(c?*c:"script",e?*e:"");a.value=o;run->End(a);}return;}
    const auto* id=m.Get("id");const auto* op=Text(m,"op");const auto* args=m.Get("args");if(!id||!id->integral||!op||!host)return;
    const SJ given=args&&args->IsObject()?*args:SJ::Obj();const SJ number=*id;
    auto child=NewRun(s,run,*op=="open"||*op=="goto"?OpenMs:*op=="wait"||*op=="waitForControl"?0:ActionMs,[host,number](Answer a){if(host->closed||!host->view.p)return;
        SJ o=Object({{"id",number},{"ok",SJ::Bool(a.ok)},{"result",a.value},{"code",SJ::Str(a.code)},{"error",SJ::Str(a.error)}});host->view->PostWebMessageAsJson(EP::Widen(StrictJson::Serialize(o)).c_str());});
    if(*op=="script"||*op=="finish"||*op=="space"){child->End(No("script","« "+*op+" » se demande hors d'un script."));return;}
    Perform(s,*op,given,child);
}
void ScriptLimit(const SpacePtr& s,const RunPtr& run,UINT ms){DeferAfter(ms,[=]{if(run->over)return;if(!s->mine){ScriptLimit(s,run,15000);return;}run->End(No("delai","Le script n'a pas fini à temps."));});}   // not while the person has the hand
void StartScript(const SpacePtr& s,const RunPtr& run,const std::string& code){
    auto host=std::make_shared<ScriptHost>();run->host=host;
    auto created=Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler,HRESULT,ICoreWebView2Controller*>([=](HRESULT hr,ICoreWebView2Controller* c)->HRESULT{
        if(host->closed||run->over||halted){if(c)c->Close();return S_OK;}
        if(FAILED(hr)||!c||FAILED(c->get_CoreWebView2(&host->view.p))||!host->view.p){run->End(No("script","Fae n'a pas pu préparer le script."));return S_OK;}
        host->controller.set(c);c->put_IsVisible(FALSE);EventRegistrationToken token{};std::weak_ptr<Run> weak=run;
        auto message=Callback<ICoreWebView2WebMessageReceivedEventHandler,ICoreWebView2*,ICoreWebView2WebMessageReceivedEventArgs*>([s,weak](ICoreWebView2*,ICoreWebView2WebMessageReceivedEventArgs* a)->HRESULT{
            LPWSTR j=nullptr;if(auto r=weak.lock();r&&a&&SUCCEEDED(a->get_WebMessageAsJson(&j))&&j){std::wstring json=j;CoTaskMemFree(j);ScriptMessage(s,r,json);}return S_OK;});
        host->view->add_WebMessageReceived(message,&token);message->Release();
        auto window2=Callback<ICoreWebView2NewWindowRequestedEventHandler,ICoreWebView2*,ICoreWebView2NewWindowRequestedEventArgs*>([](ICoreWebView2*,ICoreWebView2NewWindowRequestedEventArgs* a)->HRESULT{a->put_Handled(TRUE);return S_OK;});
        host->view->add_NewWindowRequested(window2,&token);window2->Release();
        // Nothing of it reaches the person's screen or disk: no dialog, no download.
        {Com<ICoreWebView2Settings> quiet;if(SUCCEEDED(host->view->get_Settings(&quiet.p))&&quiet.p)quiet->put_AreDefaultScriptDialogsEnabled(FALSE);}
        {Com<ICoreWebView2_4> v4;if(SUCCEEDED(host->view->QueryInterface(IID_ICoreWebView2_4,(void**)&v4.p))&&v4.p){
            auto download=Callback<ICoreWebView2DownloadStartingEventHandler,ICoreWebView2*,ICoreWebView2DownloadStartingEventArgs*>([](ICoreWebView2*,ICoreWebView2DownloadStartingEventArgs* a)->HRESULT{a->put_Cancel(TRUE);a->put_Handled(TRUE);return S_OK;});
            v4->add_DownloadStarting(download,&token);download->Release();}}
        auto first=std::make_shared<bool>(true);   // its own empty page, then nothing else
        auto leaving=Callback<ICoreWebView2NavigationStartingEventHandler,ICoreWebView2*,ICoreWebView2NavigationStartingEventArgs*>([first](ICoreWebView2*,ICoreWebView2NavigationStartingEventArgs* a)->HRESULT{if(!*first)a->put_Cancel(TRUE);*first=false;return S_OK;});
        host->view->add_NavigationStarting(leaving,&token);leaving->Release();
        auto begun=std::make_shared<bool>(false);
        auto ready=Callback<ICoreWebView2NavigationCompletedEventHandler,ICoreWebView2*,ICoreWebView2NavigationCompletedEventArgs*>([=](ICoreWebView2*,ICoreWebView2NavigationCompletedEventArgs*)->HRESULT{
            auto r=weak.lock();if(!r||r->over||*begun)return S_OK;*begun=true;
            const std::wstring text=std::wstring(L"(()=>{\"use strict\";")+HermesScriptLib+L"__run(async()=>{"+EP::Widen(code)+L"\n})})()";
            auto done=Callback<ICoreWebView2CallDevToolsProtocolMethodCompletedHandler,HRESULT,LPCWSTR>([weak](HRESULT,LPCWSTR json)->HRESULT{   // only a syntax error shows here: the rest comes as messages
                auto r=weak.lock();SJ v;if(!r||r->over||!json||!StrictJson::Parse(Utf8(json),v))return S_OK;const auto* x=v.Get("exceptionDetails");if(!x)return S_OK;
                const auto* e=x->Get("exception");const auto* d=e?Text(*e,"description"):nullptr;r->End(No("script",d?*d:"Le script ne se lit pas."));return S_OK;});
            host->view->CallDevToolsProtocolMethod(L"Runtime.evaluate",(L"{\"expression\":"+Vault::JsonString(text)+L"}").c_str(),done);done->Release();return S_OK;});
        host->view->add_NavigationCompleted(ready,&token);ready->Release();
        auto shut=Callback<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler,HRESULT,LPCWSTR>([=](HRESULT hr,LPCWSTR)->HRESULT{   // no page, so no script, before it is in place
            if(host->closed||run->over)return S_OK;if(FAILED(hr)||FAILED(host->view->NavigateToString(HermesScriptPage)))run->End(No("script","Fae n'a pas pu préparer le script."));return S_OK;});
        if(FAILED(host->view->AddScriptToExecuteOnDocumentCreated(HermesScriptShut,shut)))run->End(No("script","Fae n'a pas pu préparer le script."));shut->Release();
        return S_OK;});
    const HRESULT hr=environment.p?environment->CreateCoreWebView2Controller(window,created):E_FAIL;created->Release();if(FAILED(hr))run->End(No("script","Fae n'a pas pu préparer le script."));
}
void Finish(const SpacePtr& s,const SJ& args,const RunPtr& run){
    std::set<std::string> keep;if(const auto* k=args.Get("keep"))for(auto& i:k->items)if(i.IsString())keep.insert(i.string);
    SJ kept=SJ::Arr();int closed=0;Note(*s,true);Remove(s);EndAll(s,No("fini","L'espace est fini."),true,run);
    for(auto& t:TabsOf(*s)){if(keep.count(PageName(t))){kept.Push(TabRow(t));Release(t);}}
    for(auto& t:TabsOf(*s)){++closed;CloseAt(TabIndexOf(t),CloseReason::Agent);}
    Answer a;a.value=Object({{"closed",SJ::Int(closed)},{"kept",kept}});run->End(a);Log(L"HERMES space finished: "+std::to_wstring(closed)+L" tab(s) closed");Changed();
}
Answer AllTabs(bool person){   // the spaces and their tabs; of the person's own, title and site alone
    SJ list=SJ::Arr(),mine=SJ::Arr();for(auto& s:spaces)list.Push(Object({{"space",SJ::Str(s->name)},{"state",SJ::Str(s->mine?"prêt":"main à l'utilisateur")},{"tabs",TabList(*s)}}));
    for(auto& t:pages)if(t&&!t->closed&&!t->hermesSpace&&!InPrivateJar(t))mine.Push(Object({{"title",SJ::Str(Short(t->title,200))},{"site",SJ::Str(t->home?"":Utf8(SiteHost(t->uri)))}}));
    Answer a;a.value=Object({{"spaces",list}});if(person)a.value.Set("utilisateur",mine);return a;
}
// What a page says, between two marks no page can know: nothing inside is Fae's or Hermès' own.
std::string Framed(const std::string& text){
    UCHAR r[6]{};BCryptGenRandom(nullptr,r,sizeof r,BCRYPT_USE_SYSTEM_PREFERRED_RNG);std::string n;for(UCHAR b:r){n+="0123456789abcdef"[b>>4];n+="0123456789abcdef"[b&15];}
    return "<<page "+n+"\n"+text+(text.empty()||text.back()=='\n'?"":"\n")+"page "+n+">>\n";
}
void Perform(const SpacePtr& s,const std::string& op,const SJ& args,const RunPtr& run){
    if(run->over)return;Answer a;
    if(op=="tabs"){run->End(AllTabs(true));return;}
    if(op=="waitForControl"){if(s->mine){a.value=Object({{"control",SJ::Str("hermes")}});run->End(a);return;}
        run->waits=true;DeferAfter(static_cast<UINT>(Number(args,"timeout",600,1,3600)*1000),[run]{run->End(No("attente","L'utilisateur n'a pas encore rendu la main."));});return;}
    if(!s->mine){run->End(No("main_utilisateur","L'utilisateur a la main : attends qu'il la rende (waitForControl)."));return;}
    if(op=="finish"){Finish(s,args,run);return;}
    if(op=="handOff"){const auto* why=Text(args,"reason");if(!why||why->empty()){run->End(No("raison","Dis à l'utilisateur ce qu'il doit faire (reason)."));return;}
        const std::wstring said=EP::Widen(Short(EP::Widen(*why),160));if(auto t=PageArg(*s,args))s->last=t->serial;TakeOver(s,said,run);
        if(auto t=Active();WorkspaceParked()||!t||t->hermesSpace!=s->id)OnScreen([said]{Tell(L"HermesToast",TR(hermes_toast_asks),said);});a.value=Object({{"control",SJ::Str("utilisateur")}});run->End(a);return;}
    if(op=="open"||op=="goto"){
        const auto* given=Text(args,"url");const std::wstring url=given?EP::Widen(*given):L"";if(!WebAddress(url)){run->End(No("adresse","Il faut une adresse complète en http:// ou https://."));return;}
        std::shared_ptr<Tab> t;std::uint64_t from=1;
        if(op=="open"){
            if(TabCount()>=MaxTabs){std::string list;for(auto& x:spaces)for(auto& p:TabsOf(*x))list+=(list.empty()?"":", ")+x->name+"/"+PageName(p);run->End(No("trop_d_onglets","5 onglets au plus pour Hermès : ferme-en un (close) ou finis un espace (finish). Ouverts : "+list));return;}
            opening=s->id;CreateTab(url,-1,TR(tab_new),nullptr);opening=0;t=pages.empty()?nullptr:pages.back();if(!t||t->hermesSpace!=s->id){run->End(No("moteur","Fae n'est pas prêt : réessaie."));return;}
        }else{t=PageArg(*s,args);if(!t||!t->view.p){run->End(No("onglet","Cet onglet n'est pas dans l'espace."));return;}from=t->navStamp+1;Navigate(t,url);}
        s->last=run->serial=t->serial;Settled(run,t,from,[=]{Where(run,t);});return;}
    auto t=PageArg(*s,args);
    if(op=="script"){const auto* code=Text(args,"code");if(!code||code->empty()){run->End(No("script","Il manque le script (code)."));return;}
        ScriptLimit(s,run,static_cast<UINT>(Number(args,"timeout",120,1,900)*1000));StartScript(s,run,*code);return;}
    if(!t){run->End(No("onglet",Text(args,"page")?"Cet onglet n'est pas dans l'espace.":"L'espace n'a pas d'onglet : ouvre-en un (open)."));return;}
    if(op=="close"){a.value=Object({{"closed",SJ::Str(PageName(t))}});CloseAt(TabIndexOf(t),CloseReason::Agent);run->End(a);return;}
    s->last=run->serial=t->serial;
    if(op=="read"){Say(s,Label(args,TR(hermes_label_read)));SJ l=SJ::Arr();l.Push(Object({{"from",SJ::Int(static_cast<int>(Number(args,"from",0,0,1e6)))},{"max",SJ::Int(static_cast<int>(Number(args,"max",40000,200,400000)))}}));
        Settled(run,t,0,[=]{InPage(run,t,"read",l,[=](const SJ& v){SJ o=v;o.Set("page",SJ::Str(PageName(t)));if(const auto* text=Text(v,"text"))o.Set("text",SJ::Str(Framed(*text)));Answer a;a.value=o;run->End(a);});});return;}
    if(op=="wait"){SJ c=SJ::Obj();for(const char* k:{"text","gone","selector","url"})if(const auto* v=Text(args,k))c.Set(k,SJ::Str(*v));
        DeferAfter(static_cast<UINT>(Number(args,"timeout",15,1,300)*1000),[w=std::weak_ptr<Run>(run)]{if(auto r=w.lock())r->End(No("attente","La condition attendue n'est pas arrivée : relis la page (read)."));});WaitFor(run,t,c);return;}
    if(const auto* d=args.Get("dialog")){if(d->IsString())run->answer=EP::Widen(d->string);else if(d->IsBool()&&d->boolean)run->answer=L"";}
    const auto* target=Text(args,"target");
    // Where the page is after `op`, with what that did.
    auto after=[=](UINT ms,SJ said){DeferAfter(ms,[=]{if(!run->over)Settled(run,t,0,[=]{InPage(run,t,"where",SJ::Arr(),[=](const SJ& w){SJ o=said;for(const char* k:{"title","url"})if(const auto* v=w.Get(k))o.Set(k,*v);o.Set("page",SJ::Str(PageName(t)));Answer a;a.value=o;run->End(a);});});});};
    if(op=="shot"){Say(s,Label(args,TR(hermes_label_shot)));Settled(run,t,0,[=]{Shot(run,t);});return;}
    if(op=="scroll"){const auto* to=Text(args,"to");const auto* by=args.Get("by");if((to&&*to!="top"&&*to!="bottom")||(by&&!by->IsNumber())){run->End(No("defilement","« to » vaut top ou bottom ; « by » est un nombre d'écrans, négatif pour remonter."));return;}
        SJ how=SJ::Obj();if(target&&!target->empty())how.Set("target",SJ::Str(*target));if(to)how.Set("to",SJ::Str(*to));if(by)how.Set("by",*by);SJ l=SJ::Arr();l.Push(how);
        Say(s,Label(args,TR(hermes_label_scroll)));Settled(run,t,0,[=]{Stage(t);data[t->serial].acting=run;InPage(run,t,"scroll",l,[=](const SJ& r){after(400,r);});});return;}   // the time for what loads « when seen » to start
    if(op=="upload"){std::vector<std::wstring> files;if(auto no=FilesArg(args,files)){run->End(*no);return;}
        SJ names=SJ::Arr();for(auto& f:files)names.Push(SJ::Str(Utf8(f.substr(f.find_last_of(L'\\')+1))));SJ l=SJ::Arr();l.Push(target&&!target->empty()?SJ::Str(*target):SJ());l.Push(SJ::Int(static_cast<int>(files.size())));
        const std::wstring label=TRF(hermes_label_upload,EP::Widen(Short(files[0].substr(files[0].find_last_of(L'\\')+1),40)))+(files.size()>1?L" +"+std::to_wstring(files.size()-1):L"");   // the name itself, whatever Hermès would rather say
        Settled(run,t,0,[=]{InPage(run,t,"attach",l,[=](const SJ& r){const auto *x=r.Get("x"),*y=r.Get("y");ShowGhost(s,t,x?x->number:-1,y?y->number:-1,label,[=]{if(!run->over)Attach(run,t,r,files,[=]{after(300,Object({{"attached",names}}));});});});});return;}
    auto point=[](const SJ& v,const char* k){const auto* n=v.Get(k);return n?n->number:-1;};auto name=[](const SJ& v){const auto* n=Text(v,"name");return n?EP::Widen(Short(EP::Widen(*n),40)):std::wstring();};
    if(op=="press"){const auto* key=Text(args,"key");const KeyInfo* k=nullptr;for(auto& i:Keys)if(key&&*key==i.name)k=&i;if(!k){std::string l;for(auto& i:Keys)l+=(l.empty()?"":", ")+std::string(i.name);run->End(No("touche","Touches possibles : "+l));return;}
        Say(s,Label(args,TRF(hermes_label_press,EP::Widen(k->name))));Settled(run,t,0,[=]{if(!target||target->empty()){Wake(t);Press(run,t,*k);return;}SJ l=SJ::Arr();l.Push(SJ::Str(*target));InPage(run,t,"focus",l,[=](const SJ&){Press(run,t,*k);});});return;}
    if(!target||target->empty()){run->End(No("cible",op=="click"||op=="fill"||op=="hover"?"Il manque la cible : un repère « @N » ou le nom visible.":"Action inconnue : "+Short(EP::Widen(op),40)));return;}
    SJ list=SJ::Arr();list.Push(SJ::Str(*target));
    if(op=="fill"){const auto* v=args.Get("value");if(!v||v->IsNull()||v->IsArray()||v->IsObject()){run->End(No("valeur","Il manque la valeur (value)."));return;}list.Push(*v);
        Settled(run,t,0,[=]{data[t->serial].acting=run;InPage(run,t,"fill",list,[=](const SJ& r){const auto* now=r.Get("value");Answer a;a.value=Object({{"filled",SJ::Str(Utf8(name(r)))},{"value",now?*now:SJ()}});ShowGhost(s,t,point(r,"x"),point(r,"y"),Label(args,TRF(hermes_label_fill,name(r))),[=]{run->End(a);});});});return;}
    if(op=="hover"){list.Push(SJ::Bool(true));Settled(run,t,0,[=]{Stage(t);InPage(run,t,"aim",list,[=](const SJ& r){const double x=point(r,"x"),y=point(r,"y");
        ShowGhost(s,t,x,y,Label(args,TRF(hermes_label_hover,name(r))),[=]{if(run->over)return;data[t->serial].acting=run;Stage(t);Mouse(t,L"mouseMoved",x,y,nullptr);after(350,Object({{"hovered",SJ::Str(Utf8(name(r)))}}));});});});return;}   // the time for a menu to unfold
    if(op=="click"){Settled(run,t,0,[=]{InPage(run,t,"aim",list,[=](const SJ& r){const double x=point(r,"x"),y=point(r,"y");
        auto press=[=](double x,double y){
            Hit(run,t,x,y,[=]{
                if(t->closed){Answer a;a.value=Object({{"clicked",SJ::Str(Utf8(name(r)))}});run->End(a);return;}
                Settled(run,t,0,[=]{InPage(run,t,"where",SJ::Arr(),[=](const SJ& w){SJ o=w;o.Set("clicked",SJ::Str(Utf8(name(r))));o.Set("page",SJ::Str(PageName(t)));Answer a;a.value=o;run->End(a);});});});};
        // The cursor took its time to get there: the page may have moved or changed. The same thing is looked for again.
        const ULONGLONG aimed=GetTickCount64();
        ShowGhost(s,t,x,y,Label(args,TRF(hermes_label_click,name(r))),[=]{if(run->over)return;
            const auto* mark=r.Get("mark");if(GetTickCount64()-aimed<30||!mark){press(x,y);return;}
            SJ again=SJ::Arr();again.Push(SJ::Str("@"+std::to_string(mark->integer)));InPage(run,t,"aim",again,[=](const SJ& now){
                if(name(now)!=name(r)){run->End(No("cible_changee","« "+Utf8(name(r))+" » est devenu « "+Utf8(name(now))+" » juste avant le clic : rien n'a été cliqué. Relis la page (read)."));return;}
                press(point(now,"x"),point(now,"y"));});});});});return;}
    run->End(No("action","Action inconnue : "+Short(EP::Widen(op),40)));
}

// ---- Requests ---------------------------------------------------------------------------------------------------------
std::string StateLine(const std::string& name){
    if(name.empty())return "[pont] prêt";
    SpacePtr s;for(auto& x:spaces)if(x->name==name)s=x;if(!s)return "["+name+"] fini";
    std::string line="["+name+"] "+(s->mine?"prêt":"main à l'utilisateur");const char* sep=" · ";for(auto& t:TabsOf(*s)){line+=sep+PageName(t)+" « "+Short(t->title,60)+" »";sep=", ";}return line;
}
std::string Format(const std::string& name,Answer a){
    SJ o=SJ::Obj();o.Set("ok",SJ::Bool(a.ok));if(!a.value.IsNull())o.Set("result",a.value);if(!a.ok){o.Set("code",SJ::Str(a.code));o.Set("error",SJ::Str(a.error));}
    for(auto& s:spaces)if(s->name==name&&!s->notes.empty()){SJ n=SJ::Arr();for(auto& x:s->notes)n.Push(SJ::Str(x));o.Set("notes",n);s->notes.clear();}
    return StrictJson::Serialize(o)+"\n"+StateLine(name)+"\n";
}
void Begin(const std::shared_ptr<HermesBridge::Call>& call){
    const bool first=!lastCall;lastCall=NativeChrome::DownloadsUI::UnixNowMs();if(first)settingsDrawer.Changed();
    SJ body;const bool read=StrictJson::Parse(call->body,body)&&body.IsObject();const auto* op=read?Text(body,"op"):nullptr;
    if(!op){call->Finish(400,Format("",No("requete","Il faut un objet JSON avec « op »."))); return;}
    const auto* given=Text(body,"space");const std::string name=given?Short(EP::Widen(*given),60):"";
    auto answer=[call](const std::string& n,Answer a){call->Finish(200,Format(n,std::move(a)));};
    if(*op=="tabs"||*op=="status"){
        answer("",AllTabs(*op=="tabs"));return;}
    if(name.empty()||name.find_first_not_of(' ')==std::string::npos){answer("",No("espace","Il manque le nom de l'espace (space)."));return;}
    SpacePtr s;for(auto& x:spaces)if(x->name==name)s=x;
    if(*op=="space"){
        const auto* fresh=body.Get("new");const bool again=fresh&&fresh->boolean;const bool found=s!=nullptr;
        if(!s){
            if(Stopped(name)&&!again){answer(name,No("arrete","L'utilisateur a arrêté cette tâche : ne la reprends que s'il le demande (new: true)."));return;}
            if(spaces.size()>=MaxSpaces){answer(name,No("trop_d_espaces","5 espaces au plus : finis-en un (finish)."));return;}
            SetStopped(name,false);s=std::make_shared<Space>();s->id=nextSpace++;s->name=name;spaces.push_back(s);Log(L"HERMES space opened");
        }
        if(const auto* t=Text(body,"task")){const auto task=EP::Widen(Short(EP::Widen(*t),120));if(task!=s->task){s->task=task;s->done.clear();}}Changed();
        Answer a;a.value=Object({{"space",SJ::Str(name)},{"resumed",SJ::Bool(found)},{"tabs",TabList(*s)}});answer(name,a);return;}
    if(!s){answer(name,Stopped(name)?No("arrete","L'utilisateur a arrêté cette tâche."):No("espace_inconnu","Cet espace n'existe pas : commence par « space »."));return;}
    const UINT limit=*op=="open"||*op=="goto"?OpenMs:*op=="wait"||*op=="waitForControl"||*op=="script"?0:ActionMs;
    auto run=NewRun(s,nullptr,limit,[answer,name](Answer a){answer(name,std::move(a));});calls.push_back({call,run});Perform(s,*op,body,run);
}
void Close();
void Handle(){
    if(!server.Running())return;if(!owner||WorkspaceDead(owner)||halted){Close();Changed();return;}   // the spaces go with the server
    WorkspaceScope scope(owner);
    for(auto& c:calls)if(c.first->gone&&!c.second->over)c.second->End(No("parti",""));
    calls.erase(std::remove_if(calls.begin(),calls.end(),[](const auto& c){return c.second->over;}),calls.end());
    while(auto call=server.Next())if(!call->gone)Begin(call);
}
void Close(){   // the setting is off, or the window goes
    if(!server.Running())return;{WorkspaceScope scope(owner);auto all=spaces;for(auto& s:all){Remove(s);EndAll(s,No("pont","Le pont est coupé."),true);if(!windowClosing)for(auto& t:TabsOf(*s))Release(t);}}
    server.Stop();calls.clear();data.clear();stopped.clear();ended.clear();lastCall=0;owner=nullptr;ghost.Dispose();bar.Dispose();drawn=false;Log(L"HERMES bridge stopped");
}
void Sync(){
    if(privateWindow||smoke||motionLabMode)return;
    if(server.Running()){bool on=false;if(owner&&!WorkspaceDead(owner)){WorkspaceScope scope(owner);on=settings.hermesBridge;}if(!on||halted){Close();Changed();}return;}
    if(halted||windowClosing||!window||WorkspaceParked()||dataDir.empty())return;
    std::wstring key=dataDir;std::transform(key.begin(),key.end(),key.begin(),::towlower);key=EP::Widen(ProfileBackup::Md5(Utf8(key)));bool taken=false;
    if(!settings.hermesBridge){if(HermesBridge::Server::DropLeftover(dataDir,key))Log(L"HERMES an old address file was removed");return;}
    if(!environment.p)return;
    if(server.Start(dataDir,key,window,HermesCallMessage,&taken)){owner=WorkspaceNow();ReadStopped();settingsDrawer.Changed();Log(L"HERMES bridge started");}
    else if(!taken){Log(L"HERMES bridge could not start");Tell(L"HermesToast",TR(hermes_not_started),L"",true);}
}
SpacePtr Shown(){SpacePtr best;for(auto& s:spaces)if(!s->mine)return s;for(auto& s:spaces)best=s;return best;}   // the one that waits, else the newest
void InOwner(const std::function<void()>& job){if(!owner||WorkspaceDead(owner))return;WorkspaceScope scope(owner);job();}   // the spaces' tabs are in their profile's list, maybe not the one on screen
void See(const SpacePtr& s){
    if(owner!=WorkspaceNow()){if(!owner||WorkspaceDead(owner))return;const std::wstring id=owner->id;if(!SwitchWorkspace(id)||owner!=WorkspaceNow())return;}
    auto tabs=TabsOf(*s);if(tabs.empty())return;auto t=tabs.back();for(auto& x:tabs)if(x->serial==s->last)t=x;Select(TabIndexOf(t));}
// `of` by value: the menu lets messages through, spaces come and go meanwhile; the line chosen stays the one read.
void Menu(const std::vector<SpacePtr> of,int anchor,const std::shared_ptr<Tab>& tab){
    std::set<int> seen;InOwner([&]{for(auto& s:of)if(!TabsOf(*s).empty())seen.insert(s->id);});
    std::vector<CM::Item> items;for(size_t i=0;i<of.size();++i){auto& s=of[i];const int id=static_cast<int>(i)*4;if(i)items.push_back(CM::Separator());auto with=[&](const wchar_t* t){return of.size()>1?std::wstring(t)+L" · "+NativeUI::EscapeMenuText(EP::Widen(s->name)):std::wstring(t);};
        if(!tab)items.push_back(CM::Command(id+1,with(TR(hermes_menu_see)),L"",seen.count(s->id)!=0));items.push_back(CM::Command(id+2,with(s->mine?TR(hermes_take_over):TR(hermes_give_back))));items.push_back(CM::Command(id+3,with(TR(hermes_stop))));}
    if(tab){items.push_back(CM::Separator());items.push_back(CM::Command(1000,TR(hermes_close_tab)));}
    const int chosen=ShowMenu(items,anchor);if(chosen==1000){if(const int i=TabIndexOf(tab);i>=0)CloseAt(i);return;}
    if(chosen<=0||static_cast<size_t>(chosen/4)>=of.size())return;auto s=of[static_cast<size_t>(chosen/4)];if(ById(s->id)!=s)return;
    if(chosen%4==1){See(s);return;}InOwner([&]{if(chosen%4==3)Stop(s);else if(s->mine)TakeOver(s,L"");else GiveBack(s);});
}
}

// ---- The rest of Fae asks -----------------------------------------------------------------------------------------------
bool HermesDrives(const std::shared_ptr<Tab>& t){auto s=Hermes::Of(t);return s&&s->mine;}
bool HermesDrives(unsigned serial){return !Hermes::spaces.empty()&&HermesDrives(TabBySerial(serial));}
void HermesNote(const std::shared_ptr<Tab>& t,const std::string& text){if(auto s=Hermes::Of(t);s&&s->notes.size()<20)s->notes.push_back(Hermes::PageName(t)+" : "+text);}
int HermesOpening(const PopupHost::RequestPtr& popup){if(!popup)return Hermes::opening;auto t=TabBySerial(popup->opener);return t?t->hermesSpace:0;}
void HermesTabOpened(const std::shared_ptr<Tab>& t){auto s=Hermes::Of(t);if(!s)return;t->hermesOpened=t->hermesUnseen=true;Hermes::data[t->serial].number=++s->numbers;s->last=t->serial;}
void HermesTabReady(const std::shared_ptr<Tab>& t){if(t&&t->hermesSpace)Hermes::Prepare(t);}
void HermesTabClosed(const std::shared_ptr<Tab>& t){
    if(!t||!t->hermesSpace)return;Hermes::data.erase(t->serial);if(Hermes::ghostSerial==t->serial)Hermes::ghost.Hide();auto s=Hermes::Of(t);if(!s)return;if(s->last==t->serial)s->last=0;
    Defer([s,serial=t->serial]{auto runs=s->runs;for(auto& r:runs)if(r->serial==serial&&!r->over)r->End(Hermes::No("onglet_ferme","L'onglet a été fermé."));});
}
// A window the page opens: a tab of the same space, behind, while there is room; an application's link never.
bool HermesPopupAllowed(const std::shared_ptr<Tab>& opener,const std::wstring& uri){
    const bool web=uri==L"about:blank"||uri.rfind(L"http://",0)==0||uri.rfind(L"https://",0)==0||uri.rfind(L"blob:",0)==0;
    if(web&&Hermes::TabCount()<Hermes::MaxTabs){HermesNote(opener,"la page a ouvert un onglet, dans cet espace");return true;}
    HermesNote(opener,web?"la page voulait ouvrir un onglet : refusé, déjà 5":"la page voulait ouvrir une application : refusé");return false;
}
// alert: read and accepted. confirm / prompt: refused unless the action under way came with its answer (« dialog »), good
// for one question of that action and gone with it. Leaving: accepted.
bool HermesDialog(const std::shared_ptr<Tab>& t,ICoreWebView2ScriptDialogOpeningEventArgs* a,COREWEBVIEW2_SCRIPT_DIALOG_KIND kind,const std::wstring& message){
    if(!HermesDrives(t))return false;auto run=Hermes::data[t->serial].acting.lock();auto* given=run&&!run->over&&run->answer?&*run->answer:nullptr;const bool asks=kind==COREWEBVIEW2_SCRIPT_DIALOG_KIND_CONFIRM||kind==COREWEBVIEW2_SCRIPT_DIALOG_KIND_PROMPT,yes=!asks||given;
    if(yes){if(kind==COREWEBVIEW2_SCRIPT_DIALOG_KIND_PROMPT)a->put_ResultText(given->c_str());a->Accept();}if(asks&&given)run->answer.reset();
    if(kind!=COREWEBVIEW2_SCRIPT_DIALOG_KIND_BEFOREUNLOAD)HermesNote(t,std::string(asks?"question":"message")+" de la page « "+Hermes::Short(message,300)+" » : "+(!asks?"lu":yes?"accepté":"refusé (pour accepter : dialog)"));
    return true;
}
void HermesPlace(RECT page){Hermes::PlaceBar(page);}
void HermesFollow(){if(Hermes::drawn)Hermes::ghost.Follow();}
int HermesPill(){for(auto& s:Hermes::spaces)if(!s->mine)return 2;return !Hermes::spaces.empty();}   // in every profile of the window: what works stays seen, and can be stopped
bool HermesWorksIn(const Workspace* w){return w&&w==Hermes::owner&&!Hermes::spaces.empty();}
void HermesPillClick(){if(auto s=Hermes::Shown())Hermes::See(s);}
void HermesPillMenu(){if(!Hermes::spaces.empty())Hermes::Menu(Hermes::spaces,NativeChrome::HermesPillId,nullptr);}
void HermesTabMenu(const std::shared_ptr<Tab>& t,int anchor){if(auto s=Hermes::Of(t))Hermes::Menu({s},anchor,t);}
void HermesBarButton(int id){auto s=Hermes::Of(Active());if(!s)return;using B=NativeChrome::HermesUI::Bar;if(id==B::StopId)Hermes::Stop(s);else if(s->mine)Hermes::TakeOver(s,L"");else Hermes::GiveBack(s);if(!s->mine||id==B::StopId)FocusPage();}
void HermesHandle(){Hermes::Handle();}
void HermesBridgeSync(){Hermes::Sync();}
void HermesBridgeStop(){Hermes::Close();}
NativeChrome::SettingsUI::HermesInfo HermesInfoNow(){
    using namespace Hermes;NativeChrome::SettingsUI::HermesInfo i;const auto clock=[](std::int64_t at){return NativeChrome::HistoryView::ClockText(at,NativeChrome::DownloadsUI::LocalOffsetMs());};
    if(!settings.hermesBridge){i.state=TR(hermes_state_off);return i;}
    if(!server.Running()||owner!=WorkspaceNow()){i.state=TR(hermes_state_elsewhere);return i;}
    const bool asks=std::any_of(spaces.begin(),spaces.end(),[](const SpacePtr& s){return !s->mine;});
    i.state=asks?std::wstring(TR(hermes_pill_waiting)):!spaces.empty()?std::wstring(TR(hermes_pill_working)):lastCall?TRF(hermes_state_last,clock(lastCall)):std::wstring(TR(hermes_state_ready));
    for(auto s=spaces.rbegin();s!=spaces.rend();++s)i.tasks.push_back({TaskName(**s),TR(hermes_task_running)});
    for(const auto& e:ended)if(i.tasks.size()<5)i.tasks.push_back({e.name,e.done?TRF(hermes_task_done,clock(e.at)):std::wstring(TR(hermes_task_stopped))});
    return i;
}
// Every window of the profile follows the switch, whichever one holds the server: told by a message without content,
// each reads the profile's own file.
UINT HermesSettingMessage(){static const UINT m=RegisterWindowMessageW(L"FaeHermesSetting");return m;}
void HermesSettingChanged(){Log(settings.hermesBridge?L"SETTINGS Hermès bridge on":L"SETTINGS Hermès bridge off");Hermes::Sync();settingsDrawer.Changed();PostMessageW(HWND_BROADCAST,HermesSettingMessage(),0,0);}
void HermesSettingRead(){
    auto read=[]{std::string b;if(privateWindow||smoke||settingsFile.empty()||!ProfileStore::ReadAll(settingsFile,b))return;std::istringstream in(b);settings.hermesBridge=settingsBase.hermesBridge=BrowserSettings::Read(in).hermesBridge;};
    if(Hermes::owner&&!WorkspaceDead(Hermes::owner)){WorkspaceScope scope(Hermes::owner);read();}read();Hermes::Sync();
}
