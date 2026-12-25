// Fae keeps itself up to date, the browser side (the files and the signature: src/self-update.h). Included by main.cpp
// after settings-tab.h; UI thread unless said otherwise. Only for a copy put there by the installer.
//   once a day, well after the start: the signed description of the latest release, then its installer when it is newer;
//   when the last window closes, or at « Redémarrer Fae »: the installer runs without a window and replaces the program;
//   Fae opened meanwhile: it leaves its command line to the installer, which opens it when done (SelfUpdateAtStart).
// Nothing about the person goes with the request. A private window neither asks nor says anything.
namespace SU=SelfUpdate;
std::wstring faeReleases=std::wstring(BROWSER_UPDATE_REPO_WIDE).empty()?std::wstring():L"https://github.com/"+std::wstring(BROWSER_UPDATE_REPO_WIDE)+L"/releases";bool faeUpdateTest=false;
// Tests (dev builds): other releases, on this machine only; the first check 2 s after the start.
void SelfUpdateTest(const std::wstring& releases){if(releases.rfind(L"http://127.0.0.1:",0)==0){faeReleases=releases;faeUpdateTest=true;}}
bool SelfUpdateInstalled(){return !smoke&&!faeReleases.empty()&&GetFileAttributesW((base+L"\\unins000.exe").c_str())!=INVALID_FILE_ATTRIBUTES;}
bool SelfUpdateAvailable(){return !privateWindow&&SelfUpdateInstalled();}
void ChangeSelfUpdate(const std::function<void(SU::State&)>& change){ProfileStore::Lock lock(SU::Folder(base));auto s=SU::ReadState(base);change(s);if(!SU::WriteState(base,s))Log(L"UPDATE state not written");}
std::optional<SU::Offer> FaeWaiting(){return SelfUpdateInstalled()?SU::Waiting(base,BROWSER_VERSION_TEXT):std::nullopt;}
// Another process of this very program: a window, a private one, an app window.
bool ProgramStillOpen(){
    wchar_t mine[32768];if(!GetModuleFileNameW(nullptr,mine,32768))return true;bool found=false;
    const HANDLE all=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(all==INVALID_HANDLE_VALUE)return true;PROCESSENTRY32W e{};e.dwSize=sizeof(e);
    for(BOOL more=Process32FirstW(all,&e);more&&!found;more=Process32NextW(all,&e)){
        if(e.th32ProcessID==GetCurrentProcessId()||_wcsicmp(e.szExeFile,PathFindFileNameW(mine))!=0)continue;
        if(const HANDLE p=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,e.th32ProcessID)){wchar_t path[32768];DWORD n=32768;found=QueryFullProcessImageNameW(p,0,path,&n)&&_wcsicmp(path,mine)==0;CloseHandle(p);}}
    CloseHandle(all);return found;
}
// ---- Putting it in place ------------------------------------------------------------------------------------------------
bool StartFaeSetup(const SU::Offer& offer,bool reopen,const std::wstring& line){
    const HANDLE held=SU::Hold(base,offer);if(!held){Log(L"UPDATE installer changed since it was checked: dropped");SU::Drop(base);return false;}
    DeleteFileW(SU::ReopenFile(base).c_str());if(reopen)ProfileStore::WriteAtomic(SU::ReopenFile(base),Utf8(line));
    std::wstring command=L"\""+SU::SetupFile(base)+L"\" /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /NOCLOSEAPPLICATIONS /DIR=\""+base+L"\" /FAEUPDATE=\""+base+L"\" /LOG=\""+SU::Folder(base)+L"\\setup.log\"";   // i18n-exempt: command line
    STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};const bool ok=CreateProcessW(SU::SetupFile(base).c_str(),command.data(),nullptr,nullptr,FALSE,0,nullptr,base.c_str(),&si,&pi)!=0;const DWORD error=GetLastError();CloseHandle(held);
    if(!ok){DeleteFileW(SU::ReopenFile(base).c_str());Log(L"UPDATE installer not started "+std::to_wstring(error));return false;}
    if(reopen)AllowSetForegroundWindow(ASFW_ANY);CloseHandle(pi.hThread);CloseHandle(pi.hProcess);Log(L"UPDATE installer started for "+ExtensionPackage::Widen(offer.version));return true;
}
// After the message loop, everything saved. true: the installer has started, and opens Fae again if `reopen`.
bool SelfUpdatePlace(bool reopen,const std::wstring& line){
    if(!SelfUpdateInstalled()||GetSystemMetrics(SM_SHUTTINGDOWN))return false;
    ProfileStore::Lock lock(SU::Folder(base));const auto offer=FaeWaiting();if(!offer||ProgramStillOpen())return false;
    auto s=SU::ReadState(base);s.tries=s.tried==offer->version?s.tries+1:1;s.tried=offer->version;s.from=BROWSER_VERSION_TEXT;SU::WriteState(base,s);
    return StartFaeSetup(*offer,reopen,line);
}
// The power went while the installer worked: it goes over it again, once per start. true: it has started.
bool SelfUpdateFinish(){
    if(!DeleteFileW(SU::CutFile(base).c_str()))return false;
    std::string text;ProfileStore::ReadAll(SU::OfferFile(base),text);const auto offer=SU::Read(text);
    if(!offer||ExtensionUpdate::Newer(BROWSER_VERSION_TEXT,offer->version)||ProgramStillOpen())return false;
    Log(L"UPDATE was cut short: again");return StartFaeSetup(*offer,true,PathGetArgsW(GetCommandLineW()));
}
// Before anything of the profile is touched. true: this process has nothing more to do.
bool SelfUpdateAtStart(const wchar_t* args){
    if(!SelfUpdateInstalled())return false;const auto file=SU::ReopenFile(base);
    if(wcsstr(args,L"--after-update")){   // from the installer: the command line left for it. Whoever deletes the file opens Fae.
        std::string line;ProfileStore::ReadAll(file,line);if(!DeleteFileW(file.c_str()))return true;
        std::wstring exe(32768,L'\0');exe.resize(GetModuleFileNameW(nullptr,exe.data(),32768));std::wstring command=L"\""+exe+L"\" "+ExtensionPackage::Widen(line);
        STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};if(CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,FALSE,0,nullptr,base.c_str(),&si,&pi)){AllowSetForegroundWindow(pi.dwProcessId);CloseHandle(pi.hThread);CloseHandle(pi.hProcess);}
        return true;}
    auto installing=[]{const HANDLE m=OpenMutexW(SYNCHRONIZE,FALSE,SU::Installing);if(m)CloseHandle(m);return m!=nullptr;};
    // Started, not yet at work, or just done: a moment either way. Opening now would keep it from the program's files.
    for(int i=0;i<150&&!installing()&&SU::SetupRunning(base);++i)Sleep(100);
    if(!installing()){if(SelfUpdateFinish())return true;DeleteFileW(file.c_str());return false;}
    if(GetFileAttributesW(file.c_str())==INVALID_FILE_ATTRIBUTES)ProfileStore::WriteAtomic(file,Utf8(PathGetArgsW(GetCommandLineW())));
    return installing()||!DeleteFileW(file.c_str());   // finished in between: the file is still ours, or the installer took it
}
// « Redémarrer Fae »: an unsaved page or a download under way is asked about, the number of tabs is not.
void SelfUpdateRestart(){if(halted||!window||!FaeWaiting())return;Log(L"UPDATE restart asked");selfUpdateRestart=true;plumeRelaunch=true;engineRelaunchPending=true;PostMessageW(window,WM_CLOSE,0,0);}
// The person kept the window open: a later close is an ordinary one.
void SelfUpdateStays(){if(!selfUpdateRestart)return;selfUpdateRestart=false;plumeRelaunch=false;engineRelaunchPending=false;}
// ---- What is said ---------------------------------------------------------------------------------------------------------
void SelfUpdateToast(const std::wstring& message,const std::wstring& detail,const std::wstring& action,std::function<void()> then,bool error=false){
    namespace CT=NativeChrome::ContextToast;CT::Spec s;s.automationId=L"FaeUpdate";s.subject=L"fae-update";s.icon=error?CT::Icon::Error:CT::Icon::Success;s.error=error;s.wrap=true;s.message=message;s.detail=detail;s.action=action;s.durationMs=12000;
    contextToast.Show(s,PageScreenRect(),[then](bool acted){if(acted&&then&&!halted)Defer(then);});
}
void FaeReleasePage(const std::string& version){NewTab(faeReleases+(version.empty()?L"/latest":L"/tag/v"+ExtensionPackage::Widen(version)));Select(OwnCount()-1);}
void SelfUpdateReadyToast(const std::string& version){
    const bool others=ProgramStillOpen();
    SelfUpdateToast(TRF(fae_updates_ready,ExtensionPackage::Widen(version)),others?TR(fae_updates_ready_others):TR(fae_updates_ready_detail),others?std::wstring():std::wstring(TR(plume_restart)),SelfUpdateRestart);
}
// ---- The check ------------------------------------------------------------------------------------------------------------
struct FaeCheck{enum class End{Unreachable,Refused,Current,Failed,Ready,Busy};std::atomic<bool> done{false};std::wstring base,releases;bool direct=false,manual=false;End end=End::Unreachable;std::string version;};
std::shared_ptr<FaeCheck> faeCheck;
// Any thread. One check at a time for this copy of Fae: a file only its owner can open.
void RunFaeCheck(FaeCheck& c){
    using E=FaeCheck::End;CreateDirectoryW(SU::Folder(c.base).c_str(),nullptr);
    const HANDLE sole=CreateFileW((SU::Folder(c.base)+L"\\.checking").c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_HIDDEN|FILE_FLAG_DELETE_ON_CLOSE,nullptr);
    if(sole==INVALID_HANDLE_VALUE){c.end=E::Busy;return;}
    HINTERNET session=ImportIcons::OpenSession(c.direct);
    c.end=[&]{
        const auto text=ImportIcons::Get(session,c.releases+L"/latest/download/fae-update.txt",4096,false,L"text/plain,*/*;q=0.5");if(text.empty())return E::Unreachable;   // i18n-exempt: HTTP header value
        const auto offer=SU::Read(text);if(!offer)return E::Refused;c.version=offer->version;
        if(!ExtensionUpdate::Newer(offer->version,BROWSER_VERSION_TEXT))return E::Current;
        if(SU::LeftAside(SU::ReadState(c.base),offer->version))return E::Failed;
        if(const auto had=SU::Waiting(c.base,BROWSER_VERSION_TEXT);had&&had->version==offer->version)return E::Ready;
        const auto setup=ImportIcons::Get(session,c.releases+L"/download/v"+ExtensionPackage::Widen(offer->version)+L"/Fae-Setup.exe",static_cast<size_t>(offer->size),false,L"application/octet-stream,*/*;q=0.5");   // i18n-exempt: HTTP header value
        if(setup.size()<offer->size)return E::Unreachable;if(!SU::Matches(*offer,setup))return E::Refused;
        ProfileStore::Lock lock(SU::Folder(c.base));return SU::Keep(c.base,text,setup)?E::Ready:E::Unreachable;}();
    ImportIcons::CloseSession(session);CloseHandle(sole);
}
void FaeCheckDone(std::shared_ptr<FaeCheck> c){
    if(halted)return;if(!c->done.load(std::memory_order_acquire)){DeferAfter(250,[c]{FaeCheckDone(c);});return;}
    using E=FaeCheck::End;if(faeCheck==c)faeCheck.reset();const wchar_t* const ends[]={L"not reached",L"REFUSED: not signed by Fae, or changed",L"up to date",L"left aside: its installer failed twice",L"ready",L"another window is at it"};   // i18n-exempt: log
    Log(L"UPDATE check: "+std::wstring(ends[static_cast<int>(c->end)])+(c->version.empty()?L"":L" ("+ExtensionPackage::Widen(c->version)+L")"));
    if(c->end!=E::Unreachable&&c->end!=E::Busy)ChangeSelfUpdate([](SU::State& s){s.checked=(long long)time(nullptr);});
    settingsDrawer.ExtensionsChanged();
    // Turned off meanwhile: nothing stays that nobody asked for by hand.
    if(c->end==E::Ready){if(!c->manual&&!settings.faeUpdates){SU::Drop(base);return;}SelfUpdateReadyToast(c->version);return;}
    if(!c->manual)return;
    if(c->end==E::Current)Tell(L"FaeUpdate",TR(fae_updates_none));
    else if(c->end==E::Refused)Tell(L"FaeUpdate",TR(fae_updates_refused),TR(fae_updates_refused_detail),true);
    else if(c->end==E::Failed)SelfUpdateToast(TRF(fae_updates_failed,ExtensionPackage::Widen(c->version)),TR(fae_updates_failed_detail),TR(fae_updates_page),[v=c->version]{FaeReleasePage(v);},true);
    else if(c->end==E::Unreachable)Tell(L"FaeUpdate",TR(fae_updates_unreachable),TR(extension_updates_unreachable_detail),true);
}
void CheckFaeUpdate(bool manual){
    if(!SelfUpdateAvailable()||halted)return;if(faeCheck){if(manual)faeCheck->manual=true;return;}
    auto c=std::make_shared<FaeCheck>();c->base=base;c->releases=faeReleases;c->direct=faeUpdateTest;c->manual=manual;faeCheck=c;settingsDrawer.ExtensionsChanged();
    auto work=[c]{RunFaeCheck(*c);c->done.store(true,std::memory_order_release);};try{std::thread(work).detach();}catch(...){work();}
    FaeCheckDone(c);
}
// From EngineReady: 3 minutes after the start, then a date compared every hour.
void FaeUpdateTick(bool first){
    DeferAfter(first?(faeUpdateTest?2000:180000):3600000,[first]{
        if(halted)return;if(settings.faeUpdates&&((first&&faeUpdateTest)||SU::Due(SU::ReadState(base),(long long)time(nullptr))))CheckFaeUpdate(false);
        FaeUpdateTick(false);});
}
void WatchFaeUpdates(){
    if(!SelfUpdateAvailable())return;FaeUpdateTick(true);
    const auto s=SU::ReadState(base);if(s.from.empty())return;
    if(!ExtensionUpdate::Newer(BROWSER_VERSION_TEXT,s.from)){
        Log(L"UPDATE not in place: still "+ExtensionPackage::Widen(s.from)+L", tried "+std::to_wstring(s.tries)+L" time(s), see updates\\setup.log");
        ChangeSelfUpdate([](SU::State& x){x.from.clear();});   // said once
        if(s.tries>=SU::Tries)SelfUpdateToast(TRF(fae_updates_failed,ExtensionPackage::Widen(s.tried)),TR(fae_updates_failed_detail),TR(fae_updates_page),[v=s.tried]{FaeReleasePage(v);},true);
        return;}
    ChangeSelfUpdate([](SU::State& x){x.from.clear();x.tried.clear();x.tries=0;});SU::Drop(base);Log(L"UPDATE in place: "+ExtensionPackage::Widen(s.from)+L" became " BROWSER_VERSION_WIDE);
    SelfUpdateToast(TRF(fae_updates_done,std::wstring(BROWSER_VERSION_WIDE)),L"",TR(fae_updates_news),[]{FaeReleasePage(BROWSER_VERSION_TEXT);});
}
// The switch holds for this copy of Fae, whichever profile it was turned in (LoadSettings reads it back).
void FaeUpdatesSwitched(){
    Log(settings.faeUpdates?L"SETTINGS Fae updates on":L"SETTINGS Fae updates off");ChangeSelfUpdate([](SU::State& s){s.off=!settings.faeUpdates;});
    if(!settings.faeUpdates){SU::Drop(base);contextToast.Hide(L"FaeUpdate");}settingsDrawer.ExtensionsChanged();
}
void SelfUpdateSetting(){if(SelfUpdateInstalled())settings.faeUpdates=!SU::ReadState(base).off;}
NativeChrome::SettingsUI::FaeUpdates FaeUpdatesNow(){
    NativeChrome::SettingsUI::FaeUpdates u;if(!SelfUpdateAvailable())return u;
    u.checked=faeCheck?std::wstring(TR(extension_updates_checking)):CheckedText(SU::ReadState(base).checked);if(const auto o=FaeWaiting())u.ready=ExtensionPackage::Widen(o->version);return u;
}
