// User scripts, the browser side (src/user-scripts.h). Included by fae-tools.h. A page whose address ends in « .user.js »
// offers to install what it shows; nothing is installed without that click. Files: <profile data>\user-scripts\<id>.user.js
// (« .off » after it: turned off), the @require libraries written in front of the script. No script: no work per page.
namespace US=UserScripts;
// userScripts / userScriptsRead: this profile's (main.cpp, swapped with it: src/profile-workspace.h).
std::wstring ScriptFolder(){return dataDir+L"\\user-scripts";}
std::wstring ScriptFile(const US::Script& s,bool on){return ScriptFolder()+L"\\"+s.id+(on?L".user.js":L".user.js.off");}
std::vector<US::Script>& Scripts(){
    if(userScriptsRead)return userScripts;userScriptsRead=true;std::error_code ec;
    for(std::filesystem::directory_iterator it(std::filesystem::path(ScriptFolder()),ec),end;!ec&&it!=end;it.increment(ec)){
        const auto name=it->path().filename().wstring();const bool off=name.size()>4&&name.compare(name.size()-4,4,L".off")==0;std::string bytes;US::Script s;
        if(name.find(L".user.js")==std::wstring::npos||name.find(L".tmp")!=std::wstring::npos||!EP::ReadFile(it->path().wstring(),bytes)||!US::Read(EP::Widen(bytes),s).empty())continue;
        s.enabled=!off;if(name==s.id+(off?L".user.js.off":L".user.js"))userScripts.push_back(std::move(s));}
    return userScripts;
}
struct ScriptJob{US::Script script;std::atomic<bool> done{false};bool ok=true;std::string text;};
void ScriptReady(std::shared_ptr<ScriptJob> job){
    if(halted)return;if(!job->done.load(std::memory_order_acquire)){DeferAfter(100,[job]{ScriptReady(job);});return;}
    auto& s=job->script;if(!job->ok){Log(L"SCRIPTS a library could not be downloaded");Tell(L"ScriptToast",TRF(script_failed,s.name),TR(script_failed_library),true);return;}
    s.source=EP::Widen(job->text);CreateDirectoryW(ScriptFolder().c_str(),nullptr);
    if(!ProfileStore::WriteAtomic(ScriptFile(s,true),job->text)){Tell(L"ScriptToast",TRF(script_failed,s.name),L"",true);return;}
    DeleteFileW(ScriptFile(s,false).c_str());auto& all=Scripts();all.erase(std::remove_if(all.begin(),all.end(),[&](const US::Script& o){return o.id==s.id;}),all.end());
    Log(L"SCRIPTS installed, "+std::to_wstring(s.require.size())+L" libraries");const auto name=s.name;all.push_back(std::move(s));Tell(L"ScriptToast",TRF(script_installed,name),TR(script_installed_detail));
}
void InstallScript(US::Script s){
    auto job=std::make_shared<ScriptJob>();job->script=std::move(s);
    auto work=[job]{
        // The block first (it is read again at each start), then the libraries, then the script.
        const std::wstring close=L"// ==/UserScript==";const auto& src=job->script.source;const size_t cut=src.find(close)+close.size();std::string libs;
        if(!job->script.require.empty()){HINTERNET session=ImportIcons::OpenSession();
            for(const auto& u:job->script.require){const auto b=u.rfind(L"https://",0)==0?ImportIcons::Get(session,u,4u<<20,false,L"text/javascript,*/*;q=0.5"):std::string();if(b.empty()){job->ok=false;break;}libs+="\n"+b+"\n;";}   // i18n-exempt: HTTP header value
            ImportIcons::CloseSession(session);}
        job->text=Utf8(src.substr(0,cut))+"\n"+libs+Utf8(src.substr(cut));job->done.store(true,std::memory_order_release);};
    try{std::thread(work).detach();}catch(...){work();}
    ScriptReady(job);
}
unsigned long long scriptOfferTab=0;
void ScriptOfferFollow(){if(scriptOfferTab){auto t=Active();if(!t||t->serial!=scriptOfferTab||t->uri.find(L".user.js")==std::wstring::npos){scriptOfferTab=0;contextToast.Hide(L"ScriptOffer");}}}   // from Update
void OfferScript(const std::shared_ptr<Tab>& t){
    std::weak_ptr<Tab> weak=t;RunInPage(t,L"document.body&&document.body.childElementCount===1&&document.body.firstElementChild.tagName==='PRE'?document.body.firstElementChild.textContent:''",[weak](const std::wstring& json){
        auto t=weak.lock();if(!t||t!=Active())return;StrictJson::Value v;StrictJson::Limits l;l.maxBytes=16u<<20;l.maxStringBytes=8u<<20;US::Script s;if(!StrictJson::Parse(Utf8(json),v,nullptr,l)||!v.IsString())return;
        const auto why=US::Read(EP::Widen(v.string),s);if(why=="header")return;if(!why.empty()){Log(L"SCRIPTS refused: "+EP::Widen(why));Tell(L"ScriptToast",TR(script_unusable),L"",true);return;}
        std::wstring where;for(const auto* list:{&s.match,&s.include})for(const auto& m:*list)if(where.size()<160)where+=(where.empty()?L"":L", ")+m;
        namespace CT=NativeChrome::ContextToast;CT::Spec c;c.automationId=L"ScriptOffer";c.subject=L"tools";c.icon=CT::Icon::Info;c.message=TRF(script_offer,s.name);c.detail=TRF(script_offer_detail,where);c.action=TR(script_install);c.durationMs=0;
        scriptOfferTab=t->serial;contextToast.Show(c,PageScreenRect(),[s](bool acted){if(acted)InstallScript(s);});});
}
void WatchUserScripts(const std::shared_ptr<Tab>& t){
    if(privateWindow||InPrivateJar(t)||smoke)return;Com<ICoreWebView2_2> v;EventRegistrationToken token{};const EngineTab weak(t);if(FAILED(t->view->QueryInterface(IID_ICoreWebView2_2,(void**)&v.p))||!v.p)return;
    auto read=Callback<ICoreWebView2DOMContentLoadedEventHandler,ICoreWebView2*,ICoreWebView2DOMContentLoadedEventArgs*>([weak](ICoreWebView2* view,ICoreWebView2DOMContentLoadedEventArgs*)->HRESULT{
        auto t=weak.lock();if(!t||t->closed||halted)return S_OK;LPWSTR s=nullptr;std::wstring url;if(SUCCEEDED(view->get_Source(&s))&&s){url=s;CoTaskMemFree(s);}   // the document's own address, not the one an error page shows
        const auto path=US::Split(url).path;const auto bare=path.substr(0,path.find(L'?'));if(bare.size()>8&&bare.compare(bare.size()-8,8,L".user.js")==0&&WebPage(t))OfferScript(t);
        int n=0;for(const auto& x:Scripts())if(US::Runs(x,url)){RunInPage(t,US::Wrapped(x,[](const std::wstring& q){return Vault::JsonString(q);},url));++n;}
        if(n)Log(L"SCRIPTS "+std::to_wstring(n)+L" run in tab "+std::to_wstring(t->serial));return S_OK;});
    v->add_DOMContentLoaded(read,&token);read->Release();
}
// The extensions panel: one row per script (on / off, remove).
extern const int ScriptCommand=2000;
std::vector<ScriptRow> UserScriptRows(){std::vector<ScriptRow> v;if(!privateWindow)for(const auto& s:Scripts())v.push_back({s.name,s.enabled});return v;}
bool UserScriptCommand(int id){
    auto& all=Scripts();const int k=(id-ScriptCommand)/2;if(id<ScriptCommand||k>=(int)all.size())return false;auto& s=all[k];
    if((id-ScriptCommand)%2==0){if(MoveFileExW(ScriptFile(s,s.enabled).c_str(),ScriptFile(s,!s.enabled).c_str(),MOVEFILE_REPLACE_EXISTING)){s.enabled=!s.enabled;Log(s.enabled?L"SCRIPTS one turned on":L"SCRIPTS one turned off");}}
    else if(DeleteFileW(ScriptFile(s,s.enabled).c_str())){all.erase(all.begin()+k);Log(L"SCRIPTS one removed");}
    return true;
}
