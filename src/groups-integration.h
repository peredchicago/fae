// Tab groups: the host side (rules and colours: src/tab-groups.h). Included at the end of src/main.cpp.
#pragma once

NativeUI::InlineRename tabGroupRename; HFONT tabGroupRenameFont=nullptr;

// The invariants, before every chrome build: pinned, Hermès' and « Réglages » tabs are in no group, a split view's
// tabs share one, a group is one run, an empty group is gone, the tab on screen is never folded away.
void NormalizeTabGroups(){
    if(tabGroups.empty()){for(auto& t:pages)t->label=0;return;}
    std::map<int,int> split;
    for(auto& t:pages){
        if(t->pinned||t->hermesSpace||t->settingsPage||!tabGroups.count(t->label))t->label=0;
        else if(t->group&&!split.count(t->group))split[t->group]=t->label;
    }
    for(auto& t:pages)if(t->group&&split.count(t->group)&&!t->pinned&&!t->hermesSpace&&!t->settingsPage)t->label=split[t->group];
    std::vector<int> ids;for(auto& t:pages)ids.push_back(t->label);
    const auto order=TabGroups::Gather(ids);
    if(!std::is_sorted(order.begin(),order.end())){
        auto active=Active();std::vector<std::shared_ptr<Tab>> next;for(int i:order)next.push_back(pages[i]);
        pages.swap(next);current=TabIndexOf(active);
    }
    for(auto it=tabGroups.begin();it!=tabGroups.end();){
        if(std::none_of(pages.begin(),pages.end(),[&](const auto& t){return t->label==it->first;}))it=tabGroups.erase(it);else ++it;}
    if(auto t=Active();t&&t->label)tabGroups[t->label].collapsed=false;
}
// A drop never lands inside a folded group: it goes past it, the way it was going.
int SkipFolded(int from,int to){
    if(to<0||to>=(int)pages.size())return to;
    const int g=pages[to]->label;if(!g||g==pages[from]->label||!tabGroups.count(g)||!tabGroups[g].collapsed)return to;
    const int step=to>from?1:-1;while(to+step>=0&&to+step<OwnCount()&&pages[to+step]->label==g)to+=step;return to;
}
// The tab now at `index` was just moved there: it joins the group around it, or leaves its own.
void RegroupMoved(int index){
    if(index<0||index>=(int)pages.size())return;auto& t=pages[index];
    const int left=index>0?pages[index-1]->label:0,right=index+1<(int)pages.size()?pages[index+1]->label:0;
    const bool alone=std::count_if(pages.begin(),pages.end(),[&](const auto& o){return o->label==t->label;})<2;
    t->label=t->pinned?0:TabGroups::Moved(left,t->label,right,alone);
}
void TabGroupsChanged(){motion.ClearInteractions();hover=pressed=0;Update();InvalidateChrome();SessionWatch();}
// Adds `tab` (and its split view) to `id` (0: a new group). Returns the group.
int AddToTabGroup(const std::shared_ptr<Tab>& tab,int id){
    if(!tab||tab->closed||tab->pinned||tab->hermesSpace||tab->settingsPage)return 0;
    if(!tabGroups.count(id)){id=nextTabGroup++;TabGroups::Info g;g.colour=(id-1)%(TabGroups::ColourCount-1)+1;tabGroups[id]=g;}
    std::vector<std::shared_ptr<Tab>> moved={tab};if(tab->group)moved=Members(tab->group);
    // Out of its place first, then after the group's last tab.
    for(auto& t:moved){t->label=0;}
    int last=-1;for(int i=0;i<(int)pages.size();++i)if(pages[i]->label==id)last=i;
    if(last>=0){auto active=Active();auto after=pages[last];
        for(auto& t:moved)pages.erase(std::find(pages.begin(),pages.end(),t));
        pages.insert(std::find(pages.begin(),pages.end(),after)+1,moved.begin(),moved.end());current=TabIndexOf(active);}
    for(auto& t:moved){t->label=id;t->pinned=false;}
    tabGroups[id].collapsed=false;TabGroupsChanged();return id;
}
void RemoveFromTabGroup(const std::shared_ptr<Tab>& tab){
    if(!tab||!tab->label)return;const int id=tab->label;std::vector<std::shared_ptr<Tab>> moved={tab};if(tab->group)moved=Members(tab->group);
    for(auto& t:moved)t->label=0;
    int last=-1;for(int i=0;i<(int)pages.size();++i)if(pages[i]->label==id)last=i;
    if(last>=0){auto active=Active();auto after=pages[last];   // it leaves by the group's end
        for(auto& t:moved)pages.erase(std::find(pages.begin(),pages.end(),t));
        pages.insert(std::find(pages.begin(),pages.end(),after)+1,moved.begin(),moved.end());current=TabIndexOf(active);}
    TabGroupsChanged();
}
void ToggleTabGroup(int id){
    if(!tabGroups.count(id))return;auto& g=tabGroups[id];
    if(!g.collapsed&&Active()&&Active()->label==id){   // the tab on screen leaves first: the next one in sight, else a new one
        int next=-1;
        for(int i=current+1;i<OwnCount()&&next<0;++i){const int l=pages[i]->label;if(l!=id&&!(l&&tabGroups[l].collapsed))next=i;}
        for(int i=current-1;i>=0&&next<0;--i){const int l=pages[i]->label;if(l!=id&&!(l&&tabGroups[l].collapsed))next=i;}
        if(next>=0)Select(next);else{nextTabLabel=0;NewTab(NewTabTarget(),OwnCount());nextTabLabel=-1;}
        if(!Active()||Active()->label==id)return;
    }
    g.collapsed=!g.collapsed;TabGroupsChanged();
    // Each page is asked first (typed text: asleep only; a call, an unsaved document: left alone), as tab memory does.
    if(g.collapsed&&settings.unloadCollapsed)for(auto& t:pages)if(t->label==id&&!TabKept(t,Active()))TabRest(t,true);
}
void CloseTabGroup(int id){
    std::vector<std::shared_ptr<Tab>> doomed;for(auto& t:pages)if(t->label==id)doomed.push_back(t);
    for(auto& t:doomed){const int i=TabIndexOf(t);if(i>=0)CloseByUser(i);}   // an unsaved document asks first
}
std::wstring TabGroupName(int id){return !tabGroups.count(id)||tabGroups[id].name.empty()?std::wstring(TR(tab_group_unnamed)):tabGroups[id].name;}
void RenameTabGroup(int id){
    if(!tabGroups.count(id)||!window)return;tabGroupRename.Cancel();chrome.renamingGroup=id;motion.ClearInteractions();BuildChrome();InvalidateChrome();
    RECT box{};for(size_t i=0;i<chrome.groupChips.size();++i)if(chrome.groupChips[i]==id){box=RegionScreen(NativeChrome::TabGroupBase+(int)i);MapWindowPoints(nullptr,window,(POINT*)&box,2);}
    if(IsRectEmpty(&box)){chrome.renamingGroup=0;BuildChrome();return;}
    box.left+=S(6);box.right-=S(4);
    if(tabGroupRenameFont)DeleteObject(tabGroupRenameFont);
    tabGroupRenameFont=CreateFontW(-S(13),0,0,0,FW_MEDIUM,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Geist");
    namespace D=NativeChrome::Design;NativeUI::InlineRename::Style style;style.font=tabGroupRenameFont;style.text=D::NativeGray(D::Text::primary);style.back=D::NativeGray(D::Surface::piece);
    tabGroupRename.Begin(window,id,box,tabGroups[id].name,style,TR(tab_group_name_field),[](unsigned long long group,bool ok,const std::wstring& text){
        chrome.renamingGroup=0;auto it=tabGroups.find((int)group);if(ok&&it!=tabGroups.end())it->second.name=text.substr(0,64);InvalidateRect(window,nullptr,FALSE);TabGroupsChanged();});
}
// ---- Menus -----------------------------------------------------------------------------------------------------------
constexpr int TabGroupNewItem=700,TabGroupRemoveItem=701,TabGroupAddBase=710,TabGroupAddLimit=64;
const wchar_t* TabGroupColourName(int c){
    switch(c){case 1:return TR(colour_blue);case 2:return TR(colour_red);case 3:return TR(colour_orange);case 4:return TR(colour_green);case 5:return TR(colour_pink);case 6:return TR(colour_purple);case 7:return TR(colour_cyan);default:return TR(colour_grey);}
}
std::vector<int> tabGroupMenuIds;   // the groups listed by the menu on screen
// The tab menu's rows: « Ajouter au groupe › » and « Retirer du groupe ».
std::vector<CM::Item> TabGroupMenuRows(const std::shared_ptr<Tab>& tab){
    auto add=CM::With(CM::Command(TabGroupNewItem-1,TR(tab_group_add),L"",!tab->pinned),L"ranger");
    add.children.push_back(CM::With(CM::Command(TabGroupNewItem,TR(tab_group_new)),L"plus"));
    tabGroupMenuIds.clear();
    for(auto& [id,g]:tabGroups){if(id==tab->label||(int)tabGroupMenuIds.size()>=TabGroupAddLimit)continue;
        auto row=CM::Command(TabGroupAddBase+(int)tabGroupMenuIds.size(),TabGroupName(id));row.image=TabGroups::Dot(TabGroups::Rgb(g.colour));add.children.push_back(row);tabGroupMenuIds.push_back(id);}
    std::vector<CM::Item> rows{add};
    if(tab->label)rows.push_back(CM::With(CM::Command(TabGroupRemoveItem,TR(tab_group_remove)),L"croix"));
    return rows;
}
bool RunTabGroupMenu(const std::shared_ptr<Tab>& tab,int chosen){
    if(chosen==TabGroupNewItem){if(const int id=AddToTabGroup(tab,0))RenameTabGroup(id);return true;}
    if(chosen==TabGroupRemoveItem){RemoveFromTabGroup(tab);return true;}
    const int i=chosen-TabGroupAddBase;if(i<0||i>=(int)tabGroupMenuIds.size())return false;
    AddToTabGroup(tab,tabGroupMenuIds[i]);return true;
}
void TabGroupMenu(int id,int anchor){
    if(!tabGroups.count(id))return;enum{NewTabIn=1,Rename,Fold,Ungroup,CloseAll,ColourBase=10};
    const auto g=tabGroups[id];
    auto colour=CM::With(CM::Command(ColourBase-1,TR(tab_group_colour)),L"ranger");colour.image=TabGroups::Dot(TabGroups::Rgb(g.colour));
    for(int c=0;c<TabGroups::ColourCount;++c){auto row=CM::Command(ColourBase+c,TabGroupColourName(c),L"",true,c==g.colour);row.image=TabGroups::Dot(TabGroups::Rgb(c));colour.children.push_back(row);}
    const std::vector<CM::Item> items{CM::With(CM::Command(NewTabIn,TR(tab_group_new_tab)),L"plus"),CM::With(CM::Command(Rename,TR(tab_group_rename)),L"copier"),colour,
        CM::Command(Fold,g.collapsed?TR(tab_group_expand):TR(tab_group_collapse)),CM::Separator(),
        CM::Command(Ungroup,TR(tab_group_ungroup)),CM::With(CM::Command(CloseAll,TR(tab_group_close)),L"croix")};
    const int chosen=ShowMenu(items,anchor);
    if(chosen==NewTabIn){tabGroups[id].collapsed=false;int at=-1;for(int i=0;i<(int)pages.size();++i)if(pages[i]->label==id)at=i+1;if(at>=0){nextTabLabel=id;NewTab(NewTabTarget(),at);nextTabLabel=-1;}}
    else if(chosen==Rename)RenameTabGroup(id);
    else if(chosen==Fold)ToggleTabGroup(id);
    else if(chosen==Ungroup){tabGroups.erase(id);for(auto& t:pages)if(t->label==id)t->label=0;TabGroupsChanged();}
    else if(chosen==CloseAll)CloseTabGroup(id);
    else if(chosen>=ColourBase&&chosen<ColourBase+TabGroups::ColourCount){tabGroups[id].colour=chosen-ColourBase;TabGroupsChanged();}
}
// ---- Session ---------------------------------------------------------------------------------------------------------
void FillSessionGroups(BrowserSession::State& state,int own){
    for(auto& [id,g]:tabGroups){
        BrowserSession::TabGroup out;out.colour=g.colour;out.collapsed=g.collapsed;out.name=Utf8(g.name);
        for(int i=0;i<own&&i<(int)pages.size();++i)if(pages[i]->label==id&&!pages[i]->settingsPage)out.members.push_back(SessionPlace(i));
        if(!out.members.empty())state.tabGroups.push_back(std::move(out));
    }
}
void ApplySessionTabGroups(const std::vector<BrowserSession::TabGroup>& groups){
    for(const auto& g:groups){
        const int id=nextTabGroup++;TabGroups::Info info;info.colour=g.colour;info.collapsed=g.collapsed;info.name=WindowSessions::Closed::FromUtf8(g.name);tabGroups[id]=info;
        for(int m:g.members)if(m>=0&&m<(int)pages.size())pages[m]->label=id;
    }
}
