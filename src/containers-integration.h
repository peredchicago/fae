// Containers: the host side (the list and the rules: src/containers.h). Included at the end of src/main.cpp.
#pragma once

std::wstring ContainersFor;Containers::List containerList;   // the list of the profile at `ContainersFor`
const Containers::List& ContainerList(bool reload=false){
    if(reload||ContainersFor!=dataDir){ContainersFor=dataDir;containerList=privateWindow?Containers::List{}:Containers::Load(dataDir);}
    return containerList;
}
template<class Change> void ChangeContainers(Change change){if(!privateWindow&&!Containers::Update(dataDir,change))Log(L"CONTAINER list not written");ContainerList(true);}
bool PrivateContext(){return privateWindow||InPrivateJar(Active());}
int ActiveContainer(){auto t=Active();return t&&!t->hermesSpace?t->container:0;}
unsigned ContainerRgb(int id){if(!id)return 0;if(id==Containers::PrivateId)return 0x8B7BD8;const auto* c=ContainerList().Find(id);return TabGroups::Rgb(c?c->colour:0);}
std::wstring ContainerName(int id){
    if(id==Containers::PrivateId)return TR(container_private);
    const auto* c=ContainerList().Find(id);if(c&&!c->name.empty())return WindowSessions::Closed::FromUtf8(c->name);
    return TRF(container_numbered,std::to_wstring(id));
}
int RestoreContainer(int id){
    if(privateWindow)return 0;int kept=ContainerList(true).Find(id)?id:0;
    if(!kept)ChangeContainers([&](Containers::List& l){kept=l.Restore(id);});
    return kept;
}

// ---- A WebView2 profile reached with or without a tab --------------------------------------------------------------
// `id` 0: the Fae profile's own. A live tab's when there is one, else a hidden controller, closed after `use` says so.
void WithProfile(int id,std::function<void(ICoreWebView2Profile*,std::function<void()> release)> use){
    for(auto& t:pages){if(!t||t->closed||!t->view.p||t->container!=id)continue;Com<ICoreWebView2_13> view13;Com<ICoreWebView2Profile> profile;
        if(SUCCEEDED(t->view->QueryInterface(IID_ICoreWebView2_13,(void**)&view13.p))&&view13.p&&SUCCEEDED(view13->get_Profile(&profile.p))&&profile.p){use(profile.p,[]{});return;}}
    auto none=[use]{use(nullptr,[]{});};
    if(!environment.p||halted||privateWindow){none();return;}   // a private window never reaches the real profile
    auto done=Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler,HRESULT,ICoreWebView2Controller*>([use](HRESULT hr,ICoreWebView2Controller* c)->HRESULT{
        auto held=std::make_shared<Com<ICoreWebView2Controller>>();Com<ICoreWebView2> view;Com<ICoreWebView2_13> view13;Com<ICoreWebView2Profile> profile;
        if(SUCCEEDED(hr)&&c){held->set(c);c->put_IsVisible(FALSE);
            if(SUCCEEDED(c->get_CoreWebView2(&view.p))&&view.p&&SUCCEEDED(view->QueryInterface(IID_ICoreWebView2_13,(void**)&view13.p))&&view13.p)view13->get_Profile(&profile.p);}
        auto release=[held]{Defer([held]{if(held->p){held->p->Close();held->set(nullptr);}});};
        use(profile.p,release);if(!profile.p)release();return S_OK;});
    HRESULT hr=E_FAIL;Com<ICoreWebView2Environment10> env10;Com<ICoreWebView2ControllerOptions> options;
    if(!id)hr=environment->CreateCoreWebView2Controller(window,done);
    else if(ContainerOptions(environment.p,id,env10,options))hr=env10->CreateCoreWebView2ControllerWithOptions(window,options.p,done);
    done->Release();if(FAILED(hr))none();
}
// `kinds` 0: everything. `done` after the engine answered.
void ClearProfileData(ICoreWebView2Profile* profile,int kinds,double start,double end,std::function<void(HRESULT)> done){
    Com<ICoreWebView2Profile2> p2;
    if(!profile||FAILED(profile->QueryInterface(IID_ICoreWebView2Profile2,(void**)&p2.p))||!p2.p){done(E_NOINTERFACE);return;}
    auto handler=Callback<ICoreWebView2ClearBrowsingDataCompletedHandler,HRESULT>([done](HRESULT hr)->HRESULT{done(hr);return S_OK;});
    const HRESULT hr=kinds?p2->ClearBrowsingDataInTimeRange((COREWEBVIEW2_BROWSING_DATA_KINDS)kinds,start,end,handler):p2->ClearBrowsingDataAll(handler);
    handler->Release();if(FAILED(hr))done(hr);
}
void ClearNext(std::shared_ptr<std::vector<int>> ids,size_t i,int kinds,double start,double end,HRESULT worst,std::function<void(HRESULT)> done){
    if(i>=ids->size()){done(worst);return;}
    const int id=(*ids)[i];
    WithProfile(id,[=](ICoreWebView2Profile* profile,std::function<void()> release){
        ClearProfileData(profile,kinds,start,end,[=](HRESULT hr){
            release();if(FAILED(hr))Log(L"SETTINGS clear data failed, container "+std::to_wstring(id)+L" "+HrText(hr));
            else if(id&&!kinds)ChangeContainers([id](Containers::List& l){if(auto* c=l.Find(id))c->wipe=false;});
            ClearNext(ids,i+1,kinds,start,end,FAILED(hr)?hr:worst,done);});});
}
// The profile's own data and every container's, one after the other; `done` gets the first failure.
void ClearProfiles(int kinds,double start,double end,std::function<void(HRESULT)> done){
    auto ids=std::make_shared<std::vector<int>>(1,0);
    for(const auto& c:ContainerList(true).items)ids->push_back(c.id);
    // A full clear is owed until it happened (a timeout at quitting, a crash): cleared before the next page there.
    if(!kinds&&ids->size()>1)ChangeContainers([](Containers::List& l){for(auto& c:l.items)c.wipe=true;});
    ClearNext(ids,0,kinds,start,end,S_OK,std::move(done));
}

// ---- The ad blocker in a container ---------------------------------------------------------------------------------
// Extensions belong to a WebView2 profile: the built-in blocker, then the person's own (src/container-extensions.h), are
// put in each container before its first page. The site exceptions and « Mode Plume » lists are not.
std::map<std::wstring,int> containerBlocked;   // « dataDir|id » -> what was wanted there when it was set up
int extensionsChange=0;   // one more at each change of the person's extensions
int ContainerWanted(){return (settings.adBlock?1+(int)settings.adBlocker:0)|extensionsChange<<4;}
// Which install is in that container: an update of Fae brings a new folder, the old one is then replaced.
std::wstring ContainerMarkerFile(int id,int b){return AdBlockMarkerFile(b)+L"-c"+std::to_wstring(id);}
std::wstring ContainerKey(int id){return dataDir+L"|"+std::to_wstring(id);}
void ContainerBlocker(ICoreWebView2Profile* profile,int id,int b,std::function<void()> then){
    if(b>=2){then();return;}   // `dataDir` is the tab's: callbacks run in its workspace
    auto held=std::make_shared<Com<ICoreWebView2Profile7>>();
    if(!profile||FAILED(profile->QueryInterface(IID_ICoreWebView2Profile7,(void**)&held->p))||!held->p){then();return;}
    auto base=std::make_shared<Com<ICoreWebView2Profile>>();base->set(profile);
    auto after=[base,id,b,then]{ContainerBlocker(base->p,id,b+1,then);};
    if(!AdBlockNeedsSource(b)&&GetFileAttributesW(ContainerMarkerFile(id,b).c_str())==INVALID_FILE_ATTRIBUTES){after();return;}
    if(!AdBlockSourceReady(b)){AdBlockSourceStart(b);DeferAfter(50,[base,id,b,then]{if(!halted)ContainerBlocker(base->p,id,b,then);});return;}
    const std::wstring file=id==Containers::PrivateId?std::wstring():ContainerMarkerFile(id,b);   // « Privé »: nothing written
    auto add=[held,id,b,file,after]{
        if(!AdBlockWanted(b)){after();return;}
        auto added=Callback<ICoreWebView2ProfileAddBrowserExtensionCompletedHandler,HRESULT,ICoreWebView2BrowserExtension*>([b,file,after](HRESULT r,ICoreWebView2BrowserExtension* ext)->HRESULT{
            LPWSTR extId=nullptr;if(FAILED(r)||!ext||FAILED(ext->get_Id(&extId))||!extId)Log(L"CONTAINER adblock install failed "+HrText(r));
            else if(file.empty())CoTaskMemFree(extId);else{std::ofstream f(std::filesystem::path(file),std::ios::binary|std::ios::trunc);f<<AdBlockMarker(b,extId);CoTaskMemFree(extId);}
            after();return S_OK;});
        const HRESULT asked=held->p->AddBrowserExtension(AdBlockSource(b).c_str(),added);added->Release();if(FAILED(asked))after();};
    auto listed=Callback<ICoreWebView2ProfileGetBrowserExtensionsCompletedHandler,HRESULT,ICoreWebView2BrowserExtensionList*>([b,file,add,after](HRESULT hr,ICoreWebView2BrowserExtensionList* list)->HRESULT{
        std::string marker;{std::ifstream in(std::filesystem::path(file),std::ios::binary);marker.assign(std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>());}
        UINT count=0;if(SUCCEEDED(hr)&&list)list->get_Count(&count);
        for(UINT i=0;i<count;++i){Com<ICoreWebView2BrowserExtension> ext;LPWSTR name=nullptr,extId=nullptr;
            if(FAILED(list->GetValueAtIndex(i,&ext.p))||!ext.p||FAILED(ext->get_Name(&name))||!name)continue;
            const bool ours=std::wstring(name)==adBlockers[b].name;CoTaskMemFree(name);if(!ours||FAILED(ext->get_Id(&extId))||!extId)continue;
            if(UserExtensionKnown(extId)){CoTaskMemFree(extId);continue;}   // the person's own uBlock
            const bool current=file.empty()||marker==AdBlockMarker(b,extId);   /* « Privé »: made in this run */CoTaskMemFree(extId);
            if(current){auto enabled=Callback<ICoreWebView2BrowserExtensionEnableCompletedHandler,HRESULT>([after](HRESULT)->HRESULT{after();return S_OK;});
                const HRESULT asked=ext->Enable(AdBlockWanted(b)?TRUE:FALSE,enabled);enabled->Release();if(FAILED(asked))after();return S_OK;}
            auto removed=Callback<ICoreWebView2BrowserExtensionRemoveCompletedHandler,HRESULT>([add](HRESULT)->HRESULT{add();return S_OK;});
            const HRESULT asked=ext->Remove(removed);removed->Release();if(FAILED(asked))after();return S_OK;}
        add();return S_OK;});
    const HRESULT asked=held->p->GetBrowserExtensions(listed);listed->Release();if(FAILED(asked))after();
}
#include "container-extensions.h"
// « Bloqueur de publicités » changed: the containers already open follow.
void ContainersAdBlockChanged(){containerBlocked.clear();ContainersFollow();}
// A container tab's first page: once an owed wipe is done, the blocker and the extensions in its profile.
void ContainerReady(const std::shared_ptr<Tab>& t,const std::wstring& uri){
    const int id=t->container;const std::weak_ptr<Tab> weak=t;const unsigned gen=t->engineGen;
    auto go=[weak,uri,gen]{auto tab=weak.lock();if(!tab||tab->closed||halted||tab->engineGen!=gen||!tab->view.p)return;
        LPWSTR now=nullptr;const bool untouched=SUCCEEDED(tab->view->get_Source(&now))&&now&&std::wstring(now)==L"about:blank";if(now)CoTaskMemFree(now);
        if(untouched)NavigateOrHold(tab,uri);   // not when the person already typed somewhere else
    };
    const auto* c=ContainerList().Find(id);const bool wipe=c&&c->wipe;
    const int wanted=ContainerWanted();auto done=containerBlocked.find(ContainerKey(id));
    if(!wipe&&done!=containerBlocked.end()&&done->second==wanted){NavigateOrHold(t,uri);return;}
    Com<ICoreWebView2_13> view13;Com<ICoreWebView2Profile> profile;
    if(FAILED(t->view->QueryInterface(IID_ICoreWebView2_13,(void**)&view13.p))||!view13.p||FAILED(view13->get_Profile(&profile.p))||!profile.p){if(!wipe)NavigateOrHold(t,uri);return;}
    auto held=std::make_shared<Com<ICoreWebView2Profile>>();held->set(profile.p);
    auto block=[held,id,go]{ContainerTurn(id,[held,id](std::function<void()> end){ContainerSetUp(held,id,end);},go);};
    if(!wipe){block();return;}
    ClearProfileData(held->p,0,0,0,[id,block](HRESULT hr){
        if(FAILED(hr)){Log(L"CONTAINER owed wipe failed: page not opened");return;}
        ChangeContainers([id](Containers::List& l){if(auto* c=l.Find(id))c->wipe=false;});block();});
}

// ---- Create, rename, delete ----------------------------------------------------------------------------------------
int NewContainer(){
    int id=0;ChangeContainers([&](Containers::List& l){if(l.items.size()<64)id=l.Add("",(l.next-1)%(TabGroups::ColourCount-1)+1);});return id;
}
// The name field over its row in Réglages (`row`, screen).
void RenameContainer(int id,RECT box){
    if(!window)return;MapWindowPoints(nullptr,window,(POINT*)&box,2);
    box.left+=(box.right-box.left)/2;box.right-=S(32);
    if(tabGroupRenameFont)DeleteObject(tabGroupRenameFont);
    tabGroupRenameFont=CreateFontW(-S(13),0,0,0,FW_MEDIUM,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Geist");
    namespace D=NativeChrome::Design;NativeUI::InlineRename::Style style;style.font=tabGroupRenameFont;style.text=D::NativeGray(D::Text::primary);style.back=D::NativeGray(D::Surface::piece);
    const auto* c=ContainerList().Find(id);
    tabGroupRename.Begin(window,id,box,c?WindowSessions::Closed::FromUtf8(c->name):L"",style,TR(container_name_field),[](unsigned long long jar,bool ok,const std::wstring& text){
        if(ok)ChangeContainers([&](Containers::List& l){if(auto* c=l.Find((int)jar))c->name=Utf8(text.substr(0,64));});Update();InvalidateRect(window,nullptr,FALSE);settingsDrawer.ContainersChanged();});
}
// Its tabs close, its data is cleared and its WebView2 profile deleted; listed until the clear succeeded.
void DeleteContainer(int id){
    ChangeContainers([id](Containers::List& l){if(auto* c=l.Find(id))c->wipe=true;});
    for(int i=(int)pages.size()-1;i>=0;--i)if(i<(int)pages.size()&&pages[i]->container==id)CloseAt(i);
    closedTabs.erase(std::remove_if(closedTabs.begin(),closedTabs.end(),[id](const ClosedTab& c){return c.container==id;}),closedTabs.end());
    containerBlocked.erase(ContainerKey(id));if(extensionPopup.jar==id)CloseExtensionPopup();if(SidePanel::Jar()==id)SidePanel::Close();
    Defer([id]{WithProfile(id,[id](ICoreWebView2Profile* profile,std::function<void()> release){
        auto held=std::make_shared<Com<ICoreWebView2Profile>>();if(profile)held->set(profile);
        ClearProfileData(profile,0,0,0,[id,held,release](HRESULT hr){
            if(FAILED(hr)){release();Log(L"CONTAINER delete: data not cleared, kept in the list");return;}
            Com<ICoreWebView2Profile8> p8;if(held->p&&SUCCEEDED(held->p->QueryInterface(IID_ICoreWebView2Profile8,(void**)&p8.p))&&p8.p)p8->Delete();
            release();DeleteFileW(ContainerExtensionsFile(id).c_str());ChangeContainers([id](Containers::List& l){l.items.erase(std::remove_if(l.items.begin(),l.items.end(),[id](const Containers::Container& c){return c.id==id;}),l.items.end());});
            Log(L"CONTAINER deleted "+std::to_wstring(id));Update();settingsDrawer.ContainersChanged();});});});
}
// The address of `tab` again, in another container: a new tab beside it (cookies never move with a page).
void OpenInContainer(const std::wstring& uri,int id,int at){
    if(pages.size()>=128){ShowTabLimitToast(uri);return;}
    nextTabContainer=id;NewTab(uri,at);nextTabContainer=-1;
}

// Per saved tab, in the order of its addresses (« Réglages » is not kept).
void FillSessionContainers(BrowserSession::State& state,int own){
    for(int i=0;i<own&&i<(int)pages.size();++i)if(!Unkept(*pages[i])){if(pages[i]->muted)state.muted.push_back((int)state.containers.size());if(pages[i]->keepLoaded)state.kept.push_back((int)state.containers.size());state.containers.push_back(pages[i]->container);}
}

// ---- Réglages › Conteneurs (the only place they are managed) ------------------------------------------------------
std::vector<NativeChrome::SettingsUI::ContainerItem> SettingsContainers(){
    std::vector<NativeChrome::SettingsUI::ContainerItem> out;
    out.push_back({Containers::PrivateId,TR(container_private),L"",ContainerRgb(Containers::PrivateId),true});
    for(const auto& c:ContainerList(true).items)out.push_back({c.id,ContainerName(c.id),TabGroupColourName(c.colour%TabGroups::ColourCount),TabGroups::Rgb(c.colour)});
    return out;
}
void SettingsContainerAction(int id,NativeChrome::SettingsUI::ContainerAction action,RECT row,bool keyboard){
    namespace SU=NativeChrome::SettingsUI;keyboardModality=keyboard;
    if(action==SU::ContainerCreate){NewContainer();return;}
    const auto* c=ContainerList(true).Find(id);if(!c)return;
    if(action==SU::ContainerRename)Defer([id,row]{RenameContainer(id,row);});   // once the page has taken its focus back: a field losing it closes
    else if(action==SU::ContainerRecolour){
        std::vector<CM::Item> items;
        for(int k=0;k<TabGroups::ColourCount;++k){auto item=CM::Command(k+1,TabGroupColourName(k),L"",true,k==c->colour);item.image=TabGroups::Dot(TabGroups::Rgb(k));items.push_back(item);}
        const int k=contextMenu.Track(items,{row.right,row.bottom},nullptr,keyboard,motion.ReducedMotion())-1;
        if(k>=0){ChangeContainers([&](Containers::List& l){if(auto* c=l.Find(id))c->colour=k;});Update();InvalidateChrome();}
    }else if(action==SU::ContainerWipe){
        if(!ConfirmDialog(TR(settings_clear_data),TRF(container_clear_title,ContainerName(id)).c_str(),TR(container_clear_body),TR(clear_data_action),false))return;
        // Owed until it happened, as « Effacer les données… » does for every container.
        ChangeContainers([id](Containers::List& l){if(auto* c=l.Find(id))c->wipe=true;});
        ClearNext(std::make_shared<std::vector<int>>(1,id),0,0,0,0,S_OK,[](HRESULT){});
    }else if(action==SU::ContainerRemove&&ConfirmDialog(TR(container_delete),TRF(container_delete_title,ContainerName(id)).c_str(),TR(container_delete_body),TR(container_delete),false))DeleteContainer(id);
}

// ---- Menus ---------------------------------------------------------------------------------------------------------
constexpr int ContainerNone=800,ContainerManage=801,ContainerPick=810,ContainerLinkBase=1700;
std::vector<int> containerMenuIds;
// « Aucun » and each container, ids from `base`; with none yet, the way to make one (Réglages).
std::vector<CM::Item> ContainerChoices(int base,int current){
    containerMenuIds.clear();std::vector<CM::Item> rows{CM::Command(base,TR(container_none),L"",true,current==0)};
    auto own=CM::Command(base+10,TR(container_private),L"",true,current==Containers::PrivateId);own.image=TabGroups::Dot(ContainerRgb(Containers::PrivateId));rows.push_back(own);containerMenuIds.push_back(Containers::PrivateId);
    for(const auto& c:ContainerList(true).items){auto row=CM::Command(base+10+(int)containerMenuIds.size(),ContainerName(c.id),L"",true,c.id==current);row.image=TabGroups::Dot(TabGroups::Rgb(c.colour));rows.push_back(row);containerMenuIds.push_back(c.id);}
    if(containerMenuIds.size()==1){rows.push_back(CM::Separator());rows.push_back(CM::With(CM::Command(base+1,TR(container_manage)),L"ranger"));}
    return rows;
}
// The container chosen among ContainerChoices: -1 none of them (« Gérer » opens Réglages).
int ContainerChosen(int base,int chosen){
    if(chosen==base)return 0;if(chosen==base+1){Defer([]{ShowSettingsAt(NativeChrome::SettingsUI::View::Containers);});return -1;}
    const int i=chosen-base-10;return i>=0&&i<(int)containerMenuIds.size()?containerMenuIds[i]:-1;
}
std::vector<CM::Item> ContainerMenuRows(const std::shared_ptr<Tab>& tab){
    if(privateWindow)return {};
    auto open=CM::With(CM::Command(ContainerNone-1,TR(container_open_in),L"",!tab->settingsPage),L"fenetre");open.children=ContainerChoices(ContainerNone,tab->container);
    return {open};
}
bool RunContainerMenu(const std::shared_ptr<Tab>& tab,int chosen){
    if(chosen<ContainerNone||chosen>=ContainerPick+65)return false;
    const int id=ContainerChosen(ContainerNone,chosen);if(id<0)return true;
    for(auto& t:SelectionOf(tab)){const bool blank=t->home||t->uri.empty()||IsSandboxUri(t->uri);const int at=TabIndexOf(t);
        nextTabLabel=t->label;OpenInContainer(blank?L"":t->uri,id,at<0?-1:at+1);nextTabLabel=-1;}
    return true;
}
// Right click (or the Menu key) on « + ».
void NewTabContainerMenu(int anchor){
    const int chosen=ShowMenu(ContainerChoices(ContainerNone,-1),anchor);const int id=chosen?ContainerChosen(ContainerNone,chosen):-1;
    if(id>=0)OpenInContainer(NewTabTarget(),id,-1);
}
CM::Item LinkContainerRow(){
    auto row=CM::With(CM::Command(ContainerLinkBase-1,TR(container_open_link_in)),L"fenetre");row.children=ContainerChoices(ContainerLinkBase,-1);return row;
}
// A favourite, in the container chosen: in front, as its « Ouvrir dans un nouvel onglet ».
CM::Item BookmarkContainerRow(){auto row=LinkContainerRow();row.label=TR(container_open_in);return row;}
bool OpenBookmarkIn(int chosen,const std::wstring& url){
    if(chosen<ContainerLinkBase||chosen>=ContainerLinkBase+75)return false;
    const int id=ContainerChosen(ContainerLinkBase,chosen);if(id>=0&&BM::Admissible(url)){Log(L"BOOKMARKS open in a container");OpenInContainer(url,id,-1);}
    return true;
}
bool RunLinkContainerMenu(int chosen,const std::wstring& link){
    if(chosen<ContainerLinkBase||chosen>=ContainerLinkBase+75)return false;
    const int id=ContainerChosen(ContainerLinkBase,chosen);if(id<0)return true;
    const int previous=current;nextTabLabel=Active()?Active()->label:0;OpenInContainer(link,id,current+1);nextTabLabel=-1;if(previous>=0&&previous<(int)pages.size())Select(previous);   // behind, as « nouvel onglet »
    return true;
}
