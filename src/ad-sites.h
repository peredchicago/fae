#pragma once
// The sites the ad blocker leaves alone, one list for both blockers. Included once by fae-tools.h.
// <profile>\adblock-sites (src/ad-hosts.h) is the list; each blocker keeps its own rules from it, brought up to date by one of its own
// pages, only when the list changed since (adblock-sites.<blocker>: « <extension id>\n<list> » as last applied):
//  - uBlock Origin Lite: its filtering mode « none » for the site, as its own popup sets it;
//  - Fae's rules: one dynamic rule that lets everything of the site's pages through.
// A private window has no blocker (ApplyAdBlock), so no list either. Logs count the sites, never name them.
AdHosts::List AdSites(bool* read=nullptr){std::string b;bool ok=true;if(!smoke&&!privateWindow&&!dataDir.empty())ok=ProfileStore::ReadAll(dataDir+L"\\adblock-sites",b);if(read)*read=ok;return AdHosts::Parse(b);}
bool AdSiteOff(const std::wstring& uri){return AdHosts::Has(AdSites(),AdHosts::HostOf(uri));}
std::wstring AdSitesScript(int b,const AdHosts::List& want,const AdHosts::List& had){
    auto list=[](const AdHosts::List& l){std::wstring s;for(const auto& h:l)s+=(s.empty()?L"'":L",'")+h+L"'";return L"["+s+L"]";};   // valid hosts only: no quote in them
    if(b==1)return L"(async()=>{const want="+list(want)+LR"JS(,dnr=chrome.declarativeNetRequest,old=await dnr.getDynamicRules();
await dnr.updateDynamicRules({removeRuleIds:old.map(r=>r.id),addRules:want.length?[{id:1,priority:2000000,action:{type:'allowAllRequests'},condition:{requestDomains:want,resourceTypes:['main_frame']}},{id:2,priority:2000000,action:{type:'allow'},condition:{initiatorDomains:want}}]:[]});
return (await dnr.getDynamicRules()).length===(want.length?2:0)?'fae-ok':'fae-no'})())JS";
    return L"(async()=>{const want="+list(want)+L",had="+list(had)+LR"JS(,ask=m=>chrome.runtime.sendMessage(m),usual=await ask({what:'getDefaultFilteringMode'});
for(const hostname of had)if(!want.includes(hostname))await ask({what:'setFilteringMode',hostname,level:usual});
for(const hostname of want)await ask({what:'setFilteringMode',hostname,level:0});
for(const hostname of want)if(await ask({what:'getFilteringMode',hostname})!==0)return 'fae-no';return 'fae-ok'})())JS";
}
ULONGLONG adSitesBusyUntil=0;   // one page at a time; the page answers or gives up well before
void SyncAdSites(std::function<void(bool)> then){
    if(smoke||privateWindow||halted||!environment.p||!window||WorkspaceParked())return;
    if(adSitesBusyUntil>GetTickCount64()){DeferAfter(150,[then]{SyncAdSites(then);});return;}
    const int b=AdBlockWanted(1)?1:0;const auto id=AdBlockId(b);
    if(!AdBlockWanted(b)||id.empty()){if(then)then(false);return;}   // brought up to date when it is back on (AdBlockDone)
    bool read=true;const auto want=AdSites(&read);if(!read){if(then)then(false);return;}const std::string text=Utf8(id)+"\n"+AdHosts::Text(want);const std::wstring file=dataDir+(b?L"\\adblock-sites.fae":L"\\adblock-sites.ubol");
    std::string last;ProfileStore::ReadAll(file,last);const size_t nl=last.find('\n');const bool same=nl!=std::string::npos&&last.compare(0,nl,Utf8(id))==0;
    const auto had=same?AdHosts::Parse(last.substr(nl+1)):AdHosts::List();
    if(last==text||(!same&&want.empty())){if(then)then(true);return;}
    adSitesBusyUntil=GetTickCount64()+ExtensionPageMaxMs+2000;
    RunInExtension(L"chrome-extension://"+id+(b?L"/sites.html":L"/dashboard.html"),AdSitesScript(b,want,had),[then,text,file,b,n=want.size()](const std::wstring& json){
        adSitesBusyUntil=0;const bool ok=ExtensionPageOk(json)&&ProfileStore::WriteAtomic(file,text);
        Log(std::wstring(L"ADBLOCK sites left alone: ")+std::to_wstring(n)+(b?L" (Fae Shield)":L" (uBlock Origin Lite)")+(ok?L"":L", not applied"));if(then)then(ok);});
}
// Reloads the open tabs of `host`: what they show follows the change.
void SetAdSite(const std::wstring& host,bool off){
    if(privateWindow||host.empty())return;bool ok=false;
    {ProfileStore::Lock lock(dataDir,1000);if(lock.Held()){auto list=AdSites(&ok);AdHosts::Set(list,host,off);ok=ok&&ProfileStore::WriteAtomic(dataDir+L"\\adblock-sites",AdHosts::Text(list));}}
    if(!ok){Tell(L"AdSiteToast",TR(tools_not_saved),L"",true);return;}
    if(!settings.adBlock)return;
    SyncAdSites([host](bool done){
        if(!done){Tell(L"AdSiteToast",TR(ad_site_failed),TR(ad_site_failed_detail),true);return;}
        for(auto& t:pages)if(t&&!t->closed&&!t->unloaded&&t->view.p&&AdHosts::Covers(host,AdHosts::HostOf(t->uri)))t->view->Reload();});
}
void ToggleAdSite(){auto t=Active();if(!WebPage(t)||privateWindow)return;const auto host=AdHosts::HostOf(t->uri);if(!host.empty())SetAdSite(host,!AdSiteOff(t->uri));}

// ---- YouTube: no more quality than the player shows (src/youtube-cap.h) ----------------------------------------------
void AddYouTubeCap(const std::shared_ptr<Tab>& t){
    std::weak_ptr<Tab> weak=t;t->youtubeCap.clear();
    auto added=Callback<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler,HRESULT,LPCWSTR>([weak](HRESULT hr,LPCWSTR id)->HRESULT{
        auto t=weak.lock();if(!t||t->closed||!t->view.p)return S_OK;if(FAILED(hr)||!id){Log(L"YOUTUBE quality limit not added");return S_OK;}
        t->youtubeCap=id;if(!settings.youtubeCap){t->view->RemoveScriptToExecuteOnDocumentCreated(id);t->youtubeCap.clear();}return S_OK;});   // turned off meanwhile
    t->view->AddScriptToExecuteOnDocumentCreated(YouTubeCap::Script,added);added->Release();
}
void ApplyYouTubeCap(){
    Log(settings.youtubeCap?L"YOUTUBE quality limit on":L"YOUTUBE quality limit off");
    for(auto& t:pages){
        if(!t||t->closed||!t->view.p)continue;
        if(settings.youtubeCap){if(t->youtubeCap.empty())AddYouTubeCap(t);RunInPage(t,std::wstring(YouTubeCap::Script)+L";window.__faeCap&&__faeCap(true)");}
        else{if(!t->youtubeCap.empty()){t->view->RemoveScriptToExecuteOnDocumentCreated(t->youtubeCap.c_str());t->youtubeCap.clear();}RunInPage(t,L"window.__faeCap&&__faeCap(false)");}
    }
}
