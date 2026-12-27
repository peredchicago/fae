// The « Privé » jar (included after src/containers-integration.h). Extensions never run in InPrivate
// (tests/private_extensions_test.cpp), so it is a normal engine profile with a throwaway name, « fae-tmp-<pid>-<n> »:
// the blocker and the enabled extensions are installed in it before its first page, it is deleted when its last page
// closes and at quit, and a folder left by a killed Fae is removed before the next engine start. In a --private
// window the jar stays InPrivate, as the rest of that window.
#pragma once

struct PrivateJar{std::wstring name;int state=0;/* 1 installing, 2 ready */Com<ICoreWebView2Profile> profile;};
std::map<std::wstring,std::shared_ptr<PrivateJar>> privateJars;   // per engine folder (`profileDir`)
std::vector<HANDLE> privateEngines;   // engine processes that held a jar, awaited at quit

PrivateJar& JarHere(){
    auto& jar=privateJars[profileDir];
    if(!jar){static unsigned serial=0;jar=std::make_shared<PrivateJar>();jar->name=L"fae-tmp-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64())+L"-"+std::to_wstring(++serial);}
    return *jar;
}
std::wstring PrivateJarName(){return JarHere().name;}
// True when `uri` has to wait: nothing loads in the jar before the blocker and the extensions are in it.
bool PrivateJarHold(const std::shared_ptr<Tab>& t,const std::wstring& uri){
    if(privateWindow||!InPrivateJar(t)||uri.empty()||JarHere().state==2)return false;
    t->navigationHeld=true;t->heldUri=uri;t->loading.Wait(NativeChrome::Motion::Now());return true;
}

// The enabled extensions of the profile's own engine list, one after the other.
void PrivateJarAdd(std::shared_ptr<Com<ICoreWebView2Profile7>> into,std::shared_ptr<std::vector<std::wstring>> folders,size_t i,std::function<void()> then){
    if(i>=folders->size()){then();return;}
    auto added=Callback<ICoreWebView2ProfileAddBrowserExtensionCompletedHandler,HRESULT,ICoreWebView2BrowserExtension*>([into,folders,i,then](HRESULT hr,ICoreWebView2BrowserExtension*)->HRESULT{
        if(FAILED(hr))Log(L"PRIVATE extension install failed "+HrText(hr));PrivateJarAdd(into,folders,i+1,then);return S_OK;});
    const HRESULT asked=into->p->AddBrowserExtension((*folders)[i].c_str(),added);added->Release();if(FAILED(asked))PrivateJarAdd(into,folders,i+1,then);
}
void PrivateJarExtensions(std::shared_ptr<Com<ICoreWebView2Profile7>> into,std::function<void()> then){
    if(!into->p||!UserExtensionsAvailable()){then();return;}
    WithProfile(0,[into,then](ICoreWebView2Profile* own,std::function<void()> release){
        Com<ICoreWebView2Profile7> p7;
        if(!own||FAILED(own->QueryInterface(IID_ICoreWebView2Profile7,(void**)&p7.p))||!p7.p){release();then();return;}
        auto listed=Callback<ICoreWebView2ProfileGetBrowserExtensionsCompletedHandler,HRESULT,ICoreWebView2BrowserExtensionList*>([into,then,release](HRESULT hr,ICoreWebView2BrowserExtensionList* list)->HRESULT{
            auto folders=std::make_shared<std::vector<std::wstring>>();
            if(SUCCEEDED(hr)&&list)for(const auto& r:ExtensionRecords()){if(r.folder.empty())continue;auto ext=FindExtension(list,r.id);BOOL on=FALSE;if(ext.p&&SUCCEEDED(ext->get_IsEnabled(&on))&&on){if(OwnedFolder(r.folder))EP::WorkerKnown(r.folder);folders->push_back(r.folder);}}
            release();PrivateJarAdd(into,folders,0,then);return S_OK;});
        const HRESULT asked=p7->GetBrowserExtensions(listed);listed->Release();if(FAILED(asked)){release();then();}});
}
// A jar tab's controller is there: install once per jar, then load every page that waited.
void PrivateJarReady(const std::shared_ptr<Tab>& t,const std::wstring& uri){
    PrivateJar& jar=JarHere();const std::shared_ptr<PrivateJar> held=privateJars[profileDir];
    if(jar.state==2){NavigateOrHold(t,uri);return;}
    PrivateJarHold(t,uri);if(jar.state==1)return;
    Com<ICoreWebView2_13> view13;Com<ICoreWebView2Profile> profile;
    if(FAILED(t->view->QueryInterface(IID_ICoreWebView2_13,(void**)&view13.p))||!view13.p||FAILED(view13->get_Profile(&profile.p))||!profile.p){Log(L"PRIVATE profile unavailable: page not opened");return;}
    jar.state=1;jar.profile.set(profile.p);
    UINT32 pid=0;if(SUCCEEDED(t->view->get_BrowserProcessId(&pid))&&pid)if(HANDLE h=OpenProcess(SYNCHRONIZE,FALSE,pid))privateEngines.push_back(h);
    auto into=std::make_shared<Com<ICoreWebView2Profile7>>();profile->QueryInterface(IID_ICoreWebView2Profile7,(void**)&into->p);
    auto base=std::make_shared<Com<ICoreWebView2Profile>>();base->set(profile.p);
    auto done=[held]{
        auto now=privateJars.find(profileDir);if(halted||now==privateJars.end()||now->second!=held)return;   // closed meanwhile
        held->state=2;Log(L"PRIVATE ready");
        for(auto& tab:pages)if(tab&&!tab->closed&&InPrivateJar(tab)&&tab->navigationHeld){const std::wstring to=tab->heldUri;NavigateOrHold(tab,to);}
    };
    ContainerBlocker(base->p,Containers::PrivateId,0,[base,into,done]{PrivateJarExtensions(into,done);});
}

// A jar name with no owner: a dead process's, or one of ours already dropped. `name` starts at « fae-tmp- ».
bool PrivateJarDead(const std::wstring& name){
    const DWORD pid=wcstoul(name.c_str()+8,nullptr,10);
    if(pid==GetCurrentProcessId()){for(const auto& [dir,jar]:privateJars)if(jar&&_wcsicmp(jar->name.c_str(),name.c_str())==0)return false;return true;}
    // shortcut: a reused pid keeps a dead jar until that process ends; a named mutex if it ever matters.
    HANDLE h=OpenProcess(SYNCHRONIZE,FALSE,pid);if(!h)return true;const bool dead=WaitForSingleObject(h,0)!=WAIT_TIMEOUT;CloseHandle(h);return dead;
}
// The engine's « Local State » keeps each profile it made (and recreates the folder of the one « last_used »): the
// dead jars' members and list entries are cut out of its compact JSON.
std::string PrivateJarScrub(std::string s){
    for(size_t at=0;(at=s.find("\"WV2Profile_fae-tmp-",at))!=std::string::npos;){
        const size_t quote=s.find('"',at+1);if(quote==std::string::npos)break;
        const std::string name=s.substr(at+12,quote-at-12);if(!PrivateJarDead(std::wstring(name.begin(),name.end()))){at=quote+1;continue;}
        size_t end=quote+1;
        if(at>=12&&s.compare(at-12,12,"\"last_used\":")==0){s.replace(at,end-at,"\"Default\"");continue;}
        if(end<s.size()&&s[end]==':'){int depth=0;bool text=false;   // a member: its value goes with it
            for(++end;end<s.size();++end){const char c=s[end];
                if(text){if(c=='\\')++end;else if(c=='"')text=false;}
                else if(c=='"')text=true;else if(c=='{'||c=='[')++depth;
                else if(c=='}'||c==']'){if(!depth)break;--depth;}else if(c==','&&!depth)break;}}
        size_t from=at;if(end<s.size()&&s[end]==',')++end;else if(from&&s[from-1]==',')--from;
        s.erase(from,end-from);at=from;
    }
    return s;
}
// Everything of the dead jars under `engineDir`. False: something is still held (the engine has not let go yet).
bool PrivateJarSweep(const std::wstring& engineDir){
    const std::wstring engine=engineDir+L"\\EBWebView";bool clean=true;std::error_code ec;std::vector<std::filesystem::path> gone;
    for(const auto& entry:std::filesystem::directory_iterator(std::filesystem::path(engine),ec)){
        const std::wstring name=entry.path().filename().wstring();const size_t at=name.find(L"fae-tmp-");
        if(at!=std::wstring::npos&&PrivateJarDead(name.substr(at)))gone.push_back(entry.path());
    }
    for(const auto& path:gone){std::error_code failed;std::filesystem::remove_all(path,failed);if(failed)clean=false;}
    std::string state;
    if(ProfileStore::ReadAll(engine+L"\\Local State",state)){const std::string cut=PrivateJarScrub(state);if(cut!=state&&!ProfileStore::WriteAtomic(engine+L"\\Local State",cut))clean=false;}
    // The engine's own diagnostic file of the default profile names every profile it met.
    const std::wstring diagnostic=engine+L"\\Default\\favorites_diagnostic.log";std::string noted;
    if(ProfileStore::ReadAll(diagnostic,noted)&&noted.find("fae-tmp-")!=std::string::npos&&!DeleteFileW(diagnostic.c_str()))clean=false;
    return clean;
}
void PrivateJarSweepSoon(std::wstring engineDir,int tries){
    if(!PrivateJarSweep(engineDir)&&tries>0)DeferAfter(1000,[engineDir,tries]{if(!halted)PrivateJarSweepSoon(engineDir,tries-1);});
}
void PrivateJarDelete(std::shared_ptr<PrivateJar> jar){
    Com<ICoreWebView2Profile8> p8;
    if(jar->profile.p&&SUCCEEDED(jar->profile->QueryInterface(IID_ICoreWebView2Profile8,(void**)&p8.p))&&p8.p)p8->Delete();
    jar->profile.set(nullptr);Log(L"PRIVATE closed");
}
// After a page or a private download ended: the jar goes with its last one.
void PrivateJarClosed(){
    auto found=privateJars.find(profileDir);if(privateWindow||halted||found==privateJars.end()||!found->second)return;
    for(auto& t:pages)if(t&&!t->closed&&InPrivateJar(t))return;
    for(auto& d:privateDownloads)if(d->view)return;
    if(extensionPopup.privateJar)CloseExtensionPopup();
    if(SidePanel::PrivateOpen())SidePanel::Close();
    const auto jar=found->second;found->second.reset();   // the folder stays listed for the sweep at quit
   PrivateJarDelete(jar);
    DeferAfter(1000,[dir=profileDir]{if(!halted)PrivateJarSweepSoon(dir,10);});   // the engine removes its files first
}
// Quitting: delete every jar while the engine is there; after the message loop, wait for it and remove what is left.
void PrivateJarsQuit(){
    CloseExtensionPopup();SidePanel::Close();
    for(auto& [dir,jar]:privateJars)if(jar){PrivateJarDelete(jar);jar.reset();}
}
void PrivateJarsAfterEngine(){
    if(privateEngines.empty())return;
    const DWORD n=(DWORD)std::min<size_t>(privateEngines.size(),MAXIMUM_WAIT_OBJECTS);
    WaitForMultipleObjects(n,privateEngines.data(),TRUE,5000);for(HANDLE h:privateEngines)CloseHandle(h);privateEngines.clear();
    for(const auto& [dir,jar]:privateJars)for(int i=0;i<20&&!PrivateJarSweep(dir);++i)Sleep(100);
}
// A panel or an extension popup opened from a jar page lives in the jar (the person's extensions, same session).
HRESULT PageController(HWND parent,bool jar,ICoreWebView2CreateCoreWebView2ControllerCompletedHandler* done){
    if(!jar)return environment->CreateCoreWebView2Controller(parent,done);
    Com<ICoreWebView2Environment10> env10;Com<ICoreWebView2ControllerOptions> options;
    if(!ContainerOptions(environment.p,Containers::PrivateId,env10,options))return E_FAIL;
    return env10->CreateCoreWebView2ControllerWithOptions(parent,options.p,done);
}
