// The person's extensions in the containers (included by src/containers-integration.h). An extension belongs to a
// WebView2 profile: the profile's own list (which one is there, its folder, on or off) is carried to each container
// before its first page, and again to the open ones after a change. The engine keeps them there across restarts, their
// data too: nothing is installed twice, an extension already there is only added again over itself for a new version.
#pragma once

// ---- One job at a time in a container ------------------------------------------------------------------------------
// Two tabs opened together must not both install. A job that never answers lets the page go after 20 s.
struct ContainerTurns{unsigned running=0;std::vector<std::function<void()>> next;};
std::map<std::wstring,ContainerTurns> containerTurns;
void ContainerTurn(int id,std::function<void(std::function<void()> end)> job,std::function<void()> after){
    const std::wstring key=ContainerKey(id);auto& turn=containerTurns[key];
    if(turn.running){turn.next.push_back([id,job,after]{ContainerTurn(id,job,after);});return;}
    static unsigned serial=0;const unsigned run=turn.running=++serial;
    auto end=[key,run,after]{
        auto& turn=containerTurns[key];if(turn.running!=run)return;turn.running=0;auto next=std::move(turn.next);turn.next.clear();
        after();for(auto& go:next)go();};
    DeferAfter(20000,[key,run,end]{if(containerTurns[key].running==run){Log(L"CONTAINER set-up too long: the page goes");end();}});
    job(end);
}

// ---- What Fae put in a container -----------------------------------------------------------------------------------
// <profile>\extensions-c<id>: « id \t version \t folder » per extension. « Privé » writes nothing: kept in memory.
struct ContainerMark{std::wstring id,version,folder;bool operator==(const ContainerMark& o)const{return id==o.id&&version==o.version&&folder==o.folder;}};
std::map<std::wstring,std::vector<ContainerMark>> privateMarks;   // per `dataDir`
std::wstring ContainerExtensionsFile(int id){return dataDir+L"\\extensions-c"+std::to_wstring(id);}
std::vector<ContainerMark> ContainerMarks(int id){
    if(id==Containers::PrivateId)return privateMarks[dataDir];
    std::vector<ContainerMark> out;std::string text;if(!EP::ReadFile(ContainerExtensionsFile(id),text,1u<<20))return out;
    std::istringstream lines(text);for(std::string line;std::getline(lines,line);){const size_t a=line.find('\t'),b=a==std::string::npos?a:line.find('\t',a+1);if(b==std::string::npos)continue;
        ContainerMark m{EP::Widen(line.substr(0,a)),EP::Widen(line.substr(a+1,b-a-1)),EP::Widen(line.substr(b+1))};if(EP::IsId(m.id))out.push_back(m);}
    return out;
}
void SaveContainerMarks(int id,const std::vector<ContainerMark>& marks){
    if(id==Containers::PrivateId){privateMarks[dataDir]=marks;return;}
    std::string text;for(const auto& m:marks)text+=Utf8(m.id)+"\t"+Utf8(m.version)+"\t"+Utf8(m.folder)+"\n";
    if(!ProfileStore::WriteAtomic(ContainerExtensionsFile(id),text))Log(L"CONTAINER extensions list not written");
}

// ---- The sync ------------------------------------------------------------------------------------------------------
struct ContainerStep{enum What{Add,On,Off,Remove} what;ContainerMark mark;Com<ICoreWebView2BrowserExtension> ext;};
struct ContainerSync{int id=0;Com<ICoreWebView2Profile7> profile;std::vector<ContainerStep> steps;std::vector<ContainerMark> marks;std::function<void()> then;};
void ContainerStepNext(std::shared_ptr<ContainerSync> sync,size_t i){
    if(i>=sync->steps.size()){sync->then();return;}
    auto& step=sync->steps[i];
    auto next=[sync,i](HRESULT hr){
        const auto& s=sync->steps[i];static const wchar_t* const names[]={L"added ",L"on ",L"off ",L"removed "};
        Log(L"CONTAINER extension "+(FAILED(hr)?L"failed, not "+std::wstring(names[s.what]):std::wstring(names[s.what]))+(sync->id==Containers::PrivateId?std::wstring():s.mark.id));
        if(SUCCEEDED(hr)&&(s.what==ContainerStep::Add||s.what==ContainerStep::Remove)){
            auto& marks=sync->marks;marks.erase(std::remove_if(marks.begin(),marks.end(),[&](const ContainerMark& m){return m.id==s.mark.id;}),marks.end());
            if(s.what==ContainerStep::Add)marks.push_back(s.mark);SaveContainerMarks(sync->id,marks);ExtensionIconsDrop(s.mark.id,sync->id);}   // at each one: a crash repeats none
        ContainerStepNext(sync,i+1);};
    HRESULT asked=E_FAIL;
    if(step.what==ContainerStep::Add){
        // Over an existing one the engine keeps its data, and keeps it off if it was, while the one it returns says « on »
        // (measured, engine 159): it is turned on whatever it says.
        auto done=Callback<ICoreWebView2ProfileAddBrowserExtensionCompletedHandler,HRESULT,ICoreWebView2BrowserExtension*>([next](HRESULT hr,ICoreWebView2BrowserExtension* ext)->HRESULT{
            if(FAILED(hr)||!ext){next(FAILED(hr)?hr:E_POINTER);return S_OK;}
            auto enabled=Callback<ICoreWebView2BrowserExtensionEnableCompletedHandler,HRESULT>([next](HRESULT r)->HRESULT{next(r);return S_OK;});
            const HRESULT asked=ext->Enable(TRUE,enabled);enabled->Release();if(FAILED(asked))next(asked);return S_OK;});
        asked=sync->profile->AddBrowserExtension(step.mark.folder.c_str(),done);done->Release();
    }else if(step.what==ContainerStep::Remove){
        auto done=Callback<ICoreWebView2BrowserExtensionRemoveCompletedHandler,HRESULT>([next](HRESULT hr)->HRESULT{next(hr);return S_OK;});
        asked=step.ext->Remove(done);done->Release();
    }else{
        auto done=Callback<ICoreWebView2BrowserExtensionEnableCompletedHandler,HRESULT>([next](HRESULT hr)->HRESULT{next(hr);return S_OK;});
        asked=step.ext->Enable(step.what==ContainerStep::On?TRUE:FALSE,done);done->Release();
    }
    if(FAILED(asked))next(asked);
}
struct WantedExtension{ContainerMark mark;bool on=false;};
// The profile's own extensions, on or off as its engine says. `known` false: the engine did not answer, nothing changes.
void WantedExtensions(std::function<void(bool known,std::vector<WantedExtension>)> then){
    WithOwnExtensions([then](ICoreWebView2BrowserExtensionList* list,Com<ICoreWebView2Profile7>,std::function<void()> release){
        std::vector<WantedExtension> out;
        if(list)for(const auto& r:ExtensionRecords()){if(r.folder.empty())continue;auto ext=FindExtension(list,r.id);if(!ext.p)continue;
            // Just installed: the profile's own copy welcomes the person first (ExtensionsSettle), the containers follow in silence.
            if(OwnedFolder(r.folder)&&!EP::IsKnown(r.folder))continue;
            EP::Manifest m;std::string error;if(!EP::ReadManifest(r.folder,m,error))continue;
            BOOL on=FALSE;ext->get_IsEnabled(&on);out.push_back({{r.id,EP::Widen(m.version)+(OwnedFolder(r.folder)&&EP::WorkerWrapped(r.folder)?L"+"+EP::Widen(EP::WorkerTag()):L""),r.folder},!!on});}
        release();then(list!=nullptr,std::move(out));});
}
void ContainerExtensions(ICoreWebView2Profile* base,int id,std::function<void()> then){
    auto sync=std::make_shared<ContainerSync>();sync->id=id;sync->then=then;
    if(!UserExtensionsAvailable()||!base||FAILED(base->QueryInterface(IID_ICoreWebView2Profile7,(void**)&sync->profile.p))||!sync->profile.p){then();return;}
    sync->marks=ContainerMarks(id);const auto records=ExtensionRecords();
    if(sync->marks.empty()&&std::none_of(records.begin(),records.end(),[](const ExtensionRecord& r){return !r.folder.empty();})){then();return;}
    WantedExtensions([sync](bool known,std::vector<WantedExtension> wanted){
        if(!known){sync->then();return;}
        auto listed=Callback<ICoreWebView2ProfileGetBrowserExtensionsCompletedHandler,HRESULT,ICoreWebView2BrowserExtensionList*>([sync,wanted](HRESULT hr,ICoreWebView2BrowserExtensionList* list)->HRESULT{
            if(FAILED(hr)||!list){sync->then();return S_OK;}
            for(const auto& w:wanted){
                auto ext=FindExtension(list,w.mark.id);BOOL on=FALSE;if(ext.p)ext->get_IsEnabled(&on);
                const bool same=std::find(sync->marks.begin(),sync->marks.end(),w.mark)!=sync->marks.end();
                if(!w.on){if(ext.p&&on)sync->steps.push_back({ContainerStep::Off,w.mark,ext});}   // a new version waits for it to be turned on
                else if(!ext.p||!same)sync->steps.push_back({ContainerStep::Add,w.mark,{}});
                else if(!on)sync->steps.push_back({ContainerStep::On,w.mark,ext});}
            for(const auto& m:sync->marks)if(!UserExtensionKnown(m.id))if(auto ext=FindExtension(list,m.id);ext.p)sync->steps.push_back({ContainerStep::Remove,m,ext});
            ContainerStepNext(sync,0);return S_OK;});
        const HRESULT asked=sync->profile->GetBrowserExtensions(listed);listed->Release();if(FAILED(asked))sync->then();});
}

// ---- When ----------------------------------------------------------------------------------------------------------
// The blocker, then the person's extensions; nothing to do when another tab of the container has just had it done.
void ContainerSetUp(std::shared_ptr<Com<ICoreWebView2Profile>> held,int id,std::function<void()> end){
    const int wanted=ContainerWanted();const std::wstring key=ContainerKey(id);
    if(const auto done=containerBlocked.find(key);done!=containerBlocked.end()&&done->second==wanted){end();return;}
    ContainerBlocker(held->p,id,0,[held,id,key,wanted,end]{ContainerExtensions(held->p,id,[held,key,wanted,end]{containerBlocked[key]=wanted;end();});});
}
// The containers with a page open follow; the others at their next first page.
void ContainersFollow(){
    if(privateWindow)return;std::set<int> ids;for(auto& t:pages)if(t&&!t->closed&&t->view.p&&t->container)ids.insert(t->container);
    for(int id:ids)WithProfile(id,[id](ICoreWebView2Profile* profile,std::function<void()> release){
        auto held=std::make_shared<Com<ICoreWebView2Profile>>();if(profile)held->set(profile);if(!held->p){release();return;}
        ContainerTurn(id,[held,id](std::function<void()> end){ContainerSetUp(held,id,end);},release);});
}
void ContainersExtensionsChanged(){++extensionsChange;ContainersFollow();}
