#pragma once
// The padlock's menu: the site's permissions, and « Effacer les données du site… ». Included once by main.cpp.
// What goes, through the tab's own WebView, so in its profile or its container only: what the page's origin stored
// (DevTools Storage.clearDataForOrigin: local storage, IndexedDB, its offline cache, service workers), its sessionStorage,
// and every cookie the site receives, those of its parent domain included (a cookie of another of its subdomains stays).
// The engine cannot empty its HTTP cache for one site: nothing says it does. The page loads again without using it.
std::wstring SiteDataHost(const std::wstring& uri){return SiteZoom::HostOf(uri);}
// Cookies know no port: « localhost:8080 » is « localhost » to them.
std::wstring CookieHost(const std::wstring& site){const size_t colon=site.rfind(L':'),bracket=site.rfind(L']');return colon==std::wstring::npos||(bracket!=std::wstring::npos&&bracket>colon)?site:site.substr(0,colon);}
// The site at `host` receives the cookies of `domain`: « .example.com » goes to the subdomains too, « example.com » does not.
bool CookieOfSite(const std::string& host,std::string domain){
    const bool shared=!domain.empty()&&domain[0]=='.';if(shared)domain.erase(0,1);if(domain.empty())return false;
    return host==domain||(shared&&host.size()>domain.size()&&host[host.size()-domain.size()-1]=='.'&&host.compare(host.size()-domain.size(),domain.size(),domain)==0);
}
// Network.deleteCookies parameters for each cookie of the site; empty and false when the engine did not answer.
bool SiteCookies(const std::string& json,const std::string& host,std::vector<std::wstring>& out){
    StrictJson::Limits large;large.maxBytes=64u<<20;large.maxItems=1u<<20;   // every cookie of the profile
    StrictJson::Value doc;if(!StrictJson::Parse(json,doc,nullptr,large))return false;const auto* list=doc.Get("cookies");if(!list||!list->IsArray())return false;
    auto text=[](const StrictJson::Value& v,const char* key){const auto* s=v.Get(key);std::wstring w;if(s&&s->IsString())NativeChrome::Downloads::FromUtf8(s->string,w);return w;};
    for(const auto& c:list->items){
        const auto* domain=c.Get("domain");if(!domain||!domain->IsString()||!CookieOfSite(host,domain->string))continue;
        std::wstring p=L"{\"name\":"+Vault::JsonString(text(c,"name"))+L",\"domain\":"+Vault::JsonString(text(c,"domain"))+L",\"path\":"+Vault::JsonString(text(c,"path"));
        if(const auto* key=c.Get("partitionKey");key&&key->Get("topLevelSite")){const auto* cross=key->Get("hasCrossSiteAncestor");
            p+=L",\"partitionKey\":{\"topLevelSite\":"+Vault::JsonString(text(*key,"topLevelSite"))+L",\"hasCrossSiteAncestor\":"+(cross&&cross->IsBool()&&cross->boolean?L"true":L"false")+L"}";}
        out.push_back(p+L"}");}
    return true;
}
void ClearSiteData(const std::shared_ptr<Tab>& t){
    const std::wstring origin=OriginOf(t->uri),name=SiteDataHost(t->uri);const std::string host=Utf8(CookieHost(name));const EngineTab weak(t);
    auto failed=[]{Log(L"SITE DATA not cleared");Tell(L"SiteDataToast",TR(site_data_failed),L"",true);};
    RunInPage(t,L"try{sessionStorage.clear()}catch(_){}");
    CallEngine(t,L"Storage.clearDataForOrigin",L"{\"origin\":"+Vault::JsonString(origin)+L",\"storageTypes\":\"all\"}",[=](const std::wstring& json){
        auto tab=weak.lock();if(!tab)return;if(json.empty()){failed();return;}
        CallEngine(tab,L"Storage.getCookies",L"{}",[=](const std::wstring& json){
            auto tab=weak.lock();if(!tab)return;std::vector<std::wstring> cookies;if(!SiteCookies(Utf8(json),host,cookies)){failed();return;}
            // Read again once the last one is gone: what is said is what happened.
            auto recount=[=,had=cookies.size()]{auto tab=weak.lock();if(!tab)return;
                CallEngine(tab,L"Storage.getCookies",L"{}",[=](const std::wstring& json){
                    auto tab=weak.lock();if(!tab)return;std::vector<std::wstring> left;const bool read=SiteCookies(Utf8(json),host,left);
                    Log(L"SITE DATA cleared: "+std::to_wstring(had)+L" cookie(s), "+std::to_wstring(left.size())+L" left");
                    CallEngine(tab,L"Page.reload",L"{\"ignoreCache\":true}",nullptr);
                    if(!read||!left.empty()){failed();return;}Tell(L"SiteDataToast",TRF(site_data_done,name));});};
            if(cookies.empty()){recount();return;}
            auto waiting=std::make_shared<size_t>(cookies.size());
            for(const auto& c:cookies)CallEngine(tab,L"Network.deleteCookies",c,[=](const std::wstring&){if(!--*waiting)recount();});});});
}
void AskClearSiteData(){
    auto t=Active();if(!WebPage(t))return;namespace MD=NativeChrome::Modal;
    MD::Spec s;s.scope=MD::Scope::Page;s.automationId=L"ClearSiteData";s.title=TRF(site_data_title,SiteDataHost(t->uri));s.body=TR(site_data_body);
    s.buttons={MD::Make(MD::CancelButton,TR(common_cancel),MD::Role::Secondary,false,true,true,L"DialogCancel"),MD::Make(MD::AcceptButton,TR(clear_data_action),MD::Role::Danger,true,false,false,L"DialogAccept")};
    const std::wstring origin=OriginOf(t->uri);const EngineTab weak(t);
    AskModal(std::move(s),t,[weak,origin](const MD::Result& r){auto tab=weak.lock();if(r.button==MD::AcceptButton&&WebPage(tab)&&OriginOf(tab->uri)==origin)ClearSiteData(tab);});
}
// The padlock (or « Non sécurisé ») at the left of the address. Not a web page: the address, as before.
void SiteMenu(bool keyboard){
    auto t=Active();const auto region=std::find_if(chrome.regions.begin(),chrome.regions.end(),[](const NativeChrome::Region& r){return r.id=='I';});
    if(!WebPage(t)||region==chrome.regions.end()){FocusAddress();return;}
    enum{Permissions=1,Clear};
    const std::vector<CM::Item> items{CM::Section(NativeUI::EscapeMenuText(SiteDataHost(t->uri))),CM::With(CM::Command(Permissions,TR(settings_site_permissions)),L"reg"),CM::With(CM::Command(Clear,TR(site_data_clear)),L"corbeille")};
    HideSuggestions();ChromeTipHide();auto place=PlaceMenu(ChromeClient(region->rect),chrome.ClientWidth(),GetDpiForWindow(window));MapWindowPoints(window,nullptr,(POINT*)&place.control,2);
    const int chosen=menuChoiceForTest?menuChoiceForTest(items):(contextMenu.attach=!chrome.sidebar,contextMenu.Track(items,{place.control.left,place.control.bottom},&place.control,keyboard,motion.ReducedMotion()));
    if(chosen==Permissions)ShowSettingsAt(NativeChrome::SettingsUI::View::Sites);else if(chosen==Clear)AskClearSiteData();
}
