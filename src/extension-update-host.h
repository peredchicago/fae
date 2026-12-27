// The store's extensions kept up to date, the browser side (the files: src/extension-update.h). Included by
// main.cpp after extensions.h; UI thread unless said otherwise.
//   once a day (updates.txt), well after the start: the versions asked for in one request, the newer packages downloaded,
//   checked and unpacked beside the installed ones, on a thread of their own;
//   at the next start, before the engine and only when nobody else runs it: the folder's content swapped (renames);
//   once the engine lists the extension: the former content erased. It does not list it: the former content comes back.
// A version that asks for more rights is never put in place without an answer. A private window, a folder the person
// loaded, an extension the store does not know, no network: nothing, and no message. The log names extensions by id.
namespace EU=ExtensionUpdate;
std::wstring updateService=EU::Service;bool updateTest=false,updateCut=false;
// Tests (dev builds): another service, on this machine only; the first check 2 s after the start; a cut while placing.
void ExtensionUpdateTest(const std::wstring& service,bool cut){if(service.rfind(L"http://127.0.0.1:",0)==0){updateService=service;updateTest=true;}updateCut=cut&&updateTest;}
// updates.txt read, changed and written as one step (another window may hold this profile).
void ChangeUpdateState(const std::function<void(EU::State&)>& change){ProfileStore::Lock lock(dataDir);auto s=EU::ReadState(ExtensionsRoot());change(s);if(!EU::WriteState(ExtensionsRoot(),s))Log(L"EXTENSIONS updates.txt not written");}
NativeChrome::SettingsUI::ExtensionUpdateState ExtensionUpdateOf(const std::wstring& id){
    using S=NativeChrome::SettingsUI::ExtensionUpdateState;const auto root=ExtensionsRoot();
    return EU::Exists(EU::Next(root,id))?S::Ready:EU::Exists(EU::Ask(root,id))?S::Rights:S::None;
}
// The engine's list may not be read yet when the question comes (a busy machine): then the name in the manifest.
void ReadExtensionManifest(UserExtension& e);
std::wstring ExtensionName(const std::wstring& id){
    for(const auto& e:userExtensions)if(e.id==id)return e.name;
    UserExtension e;e.name=id;for(const auto& r:ExtensionRecords())if(r.id==id)e.folder=r.folder;ReadExtensionManifest(e);return e.name;
}
// ---- Before the engine ----------------------------------------------------------------------------------------------
// Called with this profile's engine just leased to this process alone, under the profile's lock. The engine of a Fae that
// has just closed may still be going: its lock file says so, and the update waits for another start.
void PlaceExtensionUpdates(){
    const auto root=ExtensionsRoot();
    for(const auto& r:ExtensionRecords()){
        if(!OwnedFolder(r.folder)||(!EU::Exists(EU::Next(root,r.id))&&!EU::Exists(EU::Old(root,r.id))))continue;
        if(GetFileAttributesW((profileDir+L"\\EBWebView\\lockfile").c_str())!=INVALID_FILE_ATTRIBUTES){Log(L"EXTENSIONS updates wait: the engine still runs");return;}
        auto s=EU::ReadState(root);const auto done=EU::Place(root,r.id,r.folder,s,updateCut);
        if(updateCut&&done==EU::Placed::Failed){Log(L"EXTENSIONS test: cut while placing "+r.id);ExitProcess(3);}
        if(done!=EU::Placed::Nothing)Log((done==EU::Placed::Done?L"EXTENSIONS new version in place ":done==EU::Placed::PutBack?L"EXTENSIONS former version put back ":L"EXTENSIONS update not placed (files in use) ")+r.id);
    }
}
// The static blocking rules of a swapped folder are only read at the engine's next load (measured, engine 159: none at
// work during the first run). Its own folder added again loads it a second time, its data and all else as they are; one
// that is turned off reads them when it is turned on.
void ReloadBlockingRules(const ExtensionRecord& r){
    EP::Manifest m;std::string error;bool on=false;for(const auto& e:userExtensions)on|=e.id==r.id&&e.enabled;
    if(!on||!EP::ReadManifest(r.folder,m,error)||!m.json.Get("declarative_net_request"))return;
    Com<ICoreWebView2Profile7> profile;if(!LiveProfile(IID_ICoreWebView2Profile7,(void**)&profile.p))return;
    auto done=Callback<ICoreWebView2ProfileAddBrowserExtensionCompletedHandler,HRESULT,ICoreWebView2BrowserExtension*>([id=r.id](HRESULT hr,ICoreWebView2BrowserExtension*)->HRESULT{Log((FAILED(hr)?L"EXTENSIONS blocking rules not read again ":L"EXTENSIONS blocking rules read again ")+id);ExtensionIconsDrop(id);return S_OK;});
    profile->AddBrowserExtension(r.folder.c_str(),done);done->Release();
}
// ---- Once the engine answers ----------------------------------------------------------------------------------------
// `present`: the ids the engine lists (RefreshExtensions). The new version is there: it stays. Missing twice, 5 s apart:
// the former content comes back at the next start and this version is not proposed again.
bool updateMissing=false;
void ExtensionUpdatesLoaded(const std::vector<std::wstring>& present){
    const auto root=ExtensionsRoot();const auto s=EU::ReadState(root);if(s.tried.empty())return;
    std::vector<std::wstring> loaded,missing;
    for(const auto& r:ExtensionRecords())if(s.tried.count(Utf8(r.id)))(std::find(present.begin(),present.end(),r.id)!=present.end()?loaded:missing).push_back(r.id);
    if(!loaded.empty()){
        ChangeUpdateState([&](EU::State& x){for(const auto& id:loaded)EU::Confirm(id,x);});
        for(const auto& r:ExtensionRecords())if(std::find(loaded.begin(),loaded.end(),r.id)!=loaded.end())ReloadBlockingRules(r);
        std::vector<std::wstring> old;for(const auto& id:loaded){old.push_back(EU::Old(root,id));Log(L"EXTENSIONS updated "+id);}
        try{std::thread([old]{for(const auto& p:old)EU::Erase(p);}).detach();}catch(...){}   // else erased at the next start
    }
    if(missing.empty())return;
    if(!updateMissing){updateMissing=true;DeferAfter(5000,[]{if(!halted)RefreshExtensions();});return;}
    ChangeUpdateState([&](EU::State& x){for(const auto& id:missing){x.tried[Utf8(id)]=EU::Starts;Log(L"EXTENSIONS the engine refused the new version of "+id);}});updateMissing=false;
}
// ---- Rights -----------------------------------------------------------------------------------------------------------
std::wstring RightText(const std::string& name){
    static const std::pair<const char*,I18n::Id> known[]={{"tabs",I18n::Id::extension_right_tabs},{"history",I18n::Id::extension_right_history},{"topSites",I18n::Id::extension_right_history},{"bookmarks",I18n::Id::extension_right_bookmarks},
        {"downloads",I18n::Id::extension_right_downloads},{"cookies",I18n::Id::extension_right_cookies},{"webRequest",I18n::Id::extension_right_requests},{"webRequestBlocking",I18n::Id::extension_right_requests},{"declarativeNetRequest",I18n::Id::extension_right_requests},
        {"clipboardRead",I18n::Id::extension_right_clipboard_read},{"clipboardWrite",I18n::Id::extension_right_clipboard_write},{"nativeMessaging",I18n::Id::extension_right_native},{"notifications",I18n::Id::extension_right_notifications},
        {"geolocation",I18n::Id::extension_right_location},{"management",I18n::Id::extension_right_management},{"proxy",I18n::Id::extension_right_proxy},{"privacy",I18n::Id::extension_right_privacy},{"debugger",I18n::Id::extension_right_debugger},{"scripting",I18n::Id::extension_right_scripting}};
    for(const auto& [k,id]:known)if(name==k)return I18n::T(id);
    return TRF(extension_right_technical,EP::Widen(name));
}
// What is added, in plain words, every site first; the sites one by one, without their pattern's « *:// » and « /* ».
std::vector<std::wstring> RightsText(const EU::Rights& r){
    std::vector<std::wstring> out;const auto put=[&](const std::wstring& s){if(std::find(out.begin(),out.end(),s)==out.end())out.push_back(s);};
    if(std::any_of(r.sites.begin(),r.sites.end(),EU::AllSites))put(TR(extension_right_all_sites));
    for(const auto& n:r.names)put(RightText(n));
    for(const auto& s:r.sites){if(EU::AllSites(s))continue;auto w=EP::Widen(s);
        for(const wchar_t* p:{L"*://",L"https://",L"http://"})if(w.rfind(p,0)==0){w.erase(0,wcslen(p));break;}
        if(w.size()>2&&w.compare(w.size()-2,2,L"/*")==0)w.resize(w.size()-2);
        put(w==L"*"?std::wstring(TR(extension_right_all_sites)):TRF(extension_right_site,w));}
    return out;
}
void AskModal(NativeChrome::Modal::Spec spec,const std::shared_ptr<Tab>& tab,std::function<void(const NativeChrome::Modal::Result&)> done);void Tell(const wchar_t* id,const std::wstring& message,const std::wstring& detail,bool error);
void OfferExtensionRights();
void ReviewExtensionRights(std::wstring id){
    namespace MD=NativeChrome::Modal;const auto root=ExtensionsRoot(),ask=EU::Ask(root,id);std::wstring folder;for(const auto& r:ExtensionRecords())if(r.id==id)folder=r.folder;
    EP::Manifest had,next;std::string error;if(folder.empty()||!EP::ReadManifest(folder,had,error)||!EP::ReadManifest(ask,next,error))return;
    const auto lines=RightsText(EU::Added(EU::RightsOf(had),EU::RightsOf(next)));const std::string version=next.version;constexpr size_t most=10;
    MD::Spec s;s.kind=MD::Kind::Generic;s.scope=MD::Scope::Window;s.automationId=L"ExtensionRights";s.title=TRF(extension_rights_title,ExtensionName(id));
    s.body=TRF(extension_rights_body,EP::Widen(version));for(size_t i=0;i<lines.size()&&i<most;++i)s.body+=L"\n\u2022 "+lines[i];if(lines.size()>most)s.body+=L"\n"+TRP(extension_rights_more,lines.size()-most);
    // Échap answers nothing: the question stays in Réglages › Extensions and comes back at another start.
    s.buttons={MD::Make(MD::CancelButton,TR(extension_rights_refuse),MD::Role::Secondary,false,false,true,L"DialogCancel"),MD::Make(MD::AcceptButton,TR(extension_rights_accept),MD::Role::Primary,false,false,false,L"DialogAccept")};
    AskModal(std::move(s),nullptr,[id,version](const MD::Result& r){
        const auto root=ExtensionsRoot(),ask=EU::Ask(root,id);if(EU::VersionIn(ask)!=version)return;   // replaced or removed meanwhile
        if(r.button==MD::AcceptButton){EU::Erase(EU::Next(root,id));if(EU::Rename(ask,EU::Next(root,id))){Log(L"EXTENSIONS new rights accepted "+id);Tell(L"ExtensionUpdates",TRP(extension_updates_found,1),TR(extension_updates_found_detail),false);}}
        else if(r.button==MD::CancelButton){ChangeUpdateState([&](EU::State& x){x.refused[Utf8(id)]=version;});EU::Erase(ask);Log(L"EXTENSIONS new rights refused "+id);}
        else return;
        settingsDrawer.ExtensionsChanged();if(r.button==MD::CancelButton)OfferExtensionRights();});
}
void OfferExtensionRights(){
    for(const auto& r:ExtensionRecords()){
        if(ExtensionUpdateOf(r.id)!=NativeChrome::SettingsUI::ExtensionUpdateState::Rights)continue;
        namespace CT=NativeChrome::ContextToast;CT::Spec s;s.automationId=L"ExtensionRightsOffer";s.subject=L"extension-rights";s.icon=CT::Icon::Info;s.wrap=true;s.message=ExtensionName(r.id);s.detail=TR(extension_rights_offer);s.action=TR(extension_rights_see_short);s.durationMs=0;
        contextToast.Show(s,PageScreenRect(),[id=r.id](bool acted){if(acted)Defer([id]{ReviewExtensionRights(id);});});return;}
}
// ---- The check -------------------------------------------------------------------------------------------------------
struct UpdateCheck{std::atomic<bool> done{false};std::wstring root,service,engine;std::vector<EU::Installed> list;EU::State state;bool direct=false,manual=false,reached=false,busy=false;int ready=0,ask=0;std::vector<std::wstring> notes;};
std::shared_ptr<UpdateCheck> updateCheck;   // the one under way, in whichever profile
// Any thread. One check at a time per profile, whatever the window: a file only its owner can open.
void RunUpdateCheck(UpdateCheck& c){
    const HANDLE sole=CreateFileW((c.root+L"\\.checking").c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_HIDDEN|FILE_FLAG_DELETE_ON_CLOSE,nullptr);
    if(sole==INVALID_HANDLE_VALUE){c.busy=true;return;}
    for(auto& e:c.list)e.version=EU::VersionIn(e.folder);
    c.list.erase(std::remove_if(c.list.begin(),c.list.end(),[](const EU::Installed& e){return EU::VersionParts(e.version).empty();}),c.list.end());
    HINTERNET session=ImportIcons::OpenSession(c.direct);c.reached=true;
    for(size_t from=0;from<c.list.size()&&c.reached;from+=EU::PerRequest){
        const auto xml=ImportIcons::Get(session,EU::CheckUrl(c.service,c.engine,c.list,from),1u<<20,false,L"application/xml,text/xml,*/*;q=0.5");   // i18n-exempt: HTTP header value
        if(!EU::IsReply(xml)){c.reached=false;break;}
        for(size_t i=from;i<c.list.size()&&i<from+EU::PerRequest;++i){
            const auto& e=c.list[i];const auto id=Utf8(e.id),offered=EU::OfferedVersion(xml,id);if(!EU::Newer(offered,e.version))continue;
            const auto is=[&](const std::map<std::string,std::string>& m){const auto at=m.find(id);return at!=m.end()&&at->second==offered;};
            if(is(c.state.refused)||is(c.state.failed)){c.notes.push_back(L"EXTENSIONS update left aside (refused or failed before) "+e.id);continue;}   // i18n-exempt: log
            if(EU::VersionIn(EU::Next(c.root,e.id))==offered){++c.ready;continue;}if(EU::VersionIn(EU::Ask(c.root,e.id))==offered){++c.ask;continue;}
            const auto bytes=ImportIcons::Get(session,EU::PackageUrl(c.service,e.id,c.engine),256u<<20,false,L"application/x-chrome-extension,*/*;q=0.5");   // i18n-exempt: HTTP header value
            if(bytes.empty()){c.notes.push_back(L"EXTENSIONS update not downloaded "+e.id);continue;}   // i18n-exempt: log
            std::string error;const auto got=EU::Stage(c.root,e,bytes,error);
            if(got==EU::Fetched::Ready)++c.ready;else if(got==EU::Fetched::More)++c.ask;
            c.notes.push_back((got==EU::Fetched::Ready?L"EXTENSIONS update ready ":got==EU::Fetched::More?L"EXTENSIONS update asks for more rights ":got==EU::Fetched::NotNewer?L"EXTENSIONS update not newer ":L"EXTENSIONS update refused ("+EP::Widen(error)+L") ")+e.id);}   // i18n-exempt: log
    }
    ImportIcons::CloseSession(session);CloseHandle(sole);
}
void UpdateCheckDone(std::shared_ptr<UpdateCheck> c){
    if(halted)return;if(!c->done.load(std::memory_order_acquire)){DeferAfter(250,[c]{UpdateCheckDone(c);});return;}
    if(updateCheck==c)updateCheck.reset();for(const auto& n:c->notes)Log(n);
    if(c->reached){ChangeUpdateState([](EU::State& s){s.checked=(long long)time(nullptr);});Log(L"EXTENSIONS updates looked at: "+std::to_wstring(c->list.size())+L" extension(s), "+std::to_wstring(c->ready)+L" ready, "+std::to_wstring(c->ask)+L" to ask");}
    settingsDrawer.ExtensionsChanged();if(c->ask)OfferExtensionRights();if(!c->manual||c->busy)return;
    if(!c->reached)Tell(L"ExtensionUpdates",TR(extension_updates_unreachable),TR(extension_updates_unreachable_detail),true);
    else if(c->ready)Tell(L"ExtensionUpdates",TRP(extension_updates_found,c->ready),TR(extension_updates_found_detail),false);
    else if(!c->ask)Tell(L"ExtensionUpdates",TR(extension_updates_none),L"",false);
}
void CheckExtensionUpdates(bool manual){
    if(!UserExtensionsAvailable()||halted||!environment.p)return;if(updateCheck){if(manual)updateCheck->manual=true;return;}
    auto c=std::make_shared<UpdateCheck>();c->root=ExtensionsRoot();c->service=updateService;c->direct=updateTest;c->manual=manual;c->engine=EngineVersion();c->state=EU::ReadState(c->root);
    for(const auto& r:ExtensionRecords())if(OwnedFolder(r.folder))c->list.push_back({r.id,r.folder,""});
    if(c->list.empty()&&!manual)return;CreateDirectoryW(c->root.c_str(),nullptr);updateCheck=c;settingsDrawer.ExtensionsChanged();
    auto work=[c]{RunUpdateCheck(*c);c->done.store(true,std::memory_order_release);};try{std::thread(work).detach();}catch(...){work();}
    UpdateCheckDone(c);
}
// From EngineReady: 3 minutes after the start, then looked at every hour (a window stays open for days): a file's date
// compared, nothing else until a day has gone.
void UpdateTick(bool first){
    DeferAfter(first?(updateTest?2000:180000):3600000,[first]{
        if(halted)return;if(first&&UserExtensionsAvailable())OfferExtensionRights();
        if(settings.extensionUpdates&&UserExtensionsAvailable()&&(updateTest||EU::Due(EU::ReadState(ExtensionsRoot()),(long long)time(nullptr))))CheckExtensionUpdates(false);
        UpdateTick(false);});
}
void WatchExtensionUpdates(){if(UserExtensionsAvailable())UpdateTick(true);}
// Turned off: what was waiting goes too (« Vérifier maintenant » still works, by hand).
void ExtensionUpdatesSwitched(){
    Log(settings.extensionUpdates?L"SETTINGS extension updates on":L"SETTINGS extension updates off");
    if(!settings.extensionUpdates){const auto root=ExtensionsRoot();for(const auto& r:ExtensionRecords()){EU::Erase(EU::Next(root,r.id));EU::Erase(EU::Ask(root,r.id));}contextToast.Hide(L"ExtensionRightsOffer");settingsDrawer.ExtensionsChanged();}
}
// « Dernière vérification : 22 déc. 2026 à 14:05 ».
std::wstring CheckedText(long long at){
    if(at<=0)return TR(extension_updates_never);
    ULARGE_INTEGER u;u.QuadPart=(ULONGLONG)(at+11644473600ll)*10000000ull;FILETIME f{u.LowPart,u.HighPart};SYSTEMTIME utc,t;if(!FileTimeToSystemTime(&f,&utc)||!SystemTimeToTzSpecificLocalTime(nullptr,&utc,&t))return TR(extension_updates_never);
    wchar_t day[64]{},hour[32]{};GetDateFormatEx(I18n::Tag(),0,&t,I18n::Current()==I18n::Locale::En?L"MMM d, yyyy":L"d MMM yyyy",day,64,nullptr);GetTimeFormatEx(I18n::Tag(),TIME_NOSECONDS,&t,nullptr,hour,32);   // i18n-exempt: locale date pictures
    return TRF(extension_updates_last,std::wstring(day)+L", "+hour);
}
// Réglages › Extensions
std::wstring ExtensionsChecked(){
    if(!UserExtensionsAvailable())return {};if(updateCheck&&updateCheck->root==ExtensionsRoot())return TR(extension_updates_checking);
    return CheckedText(EU::ReadState(ExtensionsRoot()).checked);
}
