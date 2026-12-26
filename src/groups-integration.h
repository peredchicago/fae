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
bool RunTabGroupMenu(const std::shared_ptr<Tab>& tab,int chosen){   // on the whole selection when `tab` is in it
    if(chosen==TabGroupNewItem){int id=0;for(auto& t:SelectionOf(tab)){const int made=AddToTabGroup(t,id);if(made)id=made;}if(id)RenameTabGroup(id);return true;}
    if(chosen==TabGroupRemoveItem){for(auto& t:SelectionOf(tab))RemoveFromTabGroup(t);return true;}
    const int i=chosen-TabGroupAddBase;if(i<0||i>=(int)tabGroupMenuIds.size())return false;
    for(auto& t:SelectionOf(tab))AddToTabGroup(t,tabGroupMenuIds[i]);return true;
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
// ---- Multi-selection (Ctrl+click, Shift+click) -----------------------------------------------------------------------
std::vector<std::shared_ptr<Tab>> PickedTabs(){std::vector<std::shared_ptr<Tab>> out;for(auto& t:pages)if(t->picked)out.push_back(t);return out;}
std::vector<std::shared_ptr<Tab>> SelectionOf(const std::shared_ptr<Tab>& tab){auto s=PickedTabs();if(!tab->picked||s.size()<2)return {tab};return s;}
void ClearPicked(){for(auto& t:pages)t->picked=false;}
// The active tab is always part of a selection; one tab alone is no selection.
void ClickSelect(int index,bool ctrl,bool shift){
    if(index<0||index>=(int)pages.size()||pages[index]->hermesSpace||!Active())return;
    const auto t=pages[index];auto set=PickedTabs();if(set.empty())set={Active()};
    unsigned anchor=pickAnchor?pickAnchor:Active()->serial;auto show=t;
    const auto in=[&](const std::shared_ptr<Tab>& o){return std::find(set.begin(),set.end(),o)!=set.end();};
    if(shift){
        int from=current;for(int i=0;i<(int)pages.size();++i)if(pages[i]->serial==anchor)from=i;
        if(!ctrl)set.clear();
        for(int i=std::min(from,index);i<=std::max(from,index);++i){const int l=pages[i]->label;if(!pages[i]->hermesSpace&&!(l&&tabGroups[l].collapsed)&&!in(pages[i]))set.push_back(pages[i]);}
    }else if(in(t)){
        if(set.size()<2)return;set.erase(std::find(set.begin(),set.end(),t));show=t==Active()?set.back():Active();anchor=t->serial;
    }else{set.push_back(t);anchor=t->serial;}
    if(show!=Active())Select(TabIndexOf(show));
    ClearPicked();if(set.size()>1)for(auto& o:set)o->picked=true;
    pickAnchor=anchor;motion.ClearInteractions();hover=pressed=0;BuildChrome();InvalidateChrome();
}
void CloseSelection(){for(auto& t:PickedTabs()){const int i=TabIndexOf(t);if(i>=0)CloseByUser(i);}}   // a pinned one says why it stays
// ---- Dragging several tabs or a whole group, and tabs around groups --------------------------------------------------
void BeginBlockDrag(){
    auto grabbed=tabDrag.tab;if(!grabbed)return;
    if(!grabbed->picked)ClearPicked();
    if(grabbed->pinned)return;   // shortcut: pinned tiles move one at a time, as before
    std::vector<std::shared_ptr<Tab>> block;
    if(tabDrag.chip){for(auto& t:pages)if(t->label==tabDrag.chip)block.push_back(t);}
    else{
        for(auto& t:SelectionOf(grabbed))if(!t->pinned&&!t->hermesSpace)block.push_back(t);
        if(block.size()>1){std::set<int> split;for(auto& t:block)if(t->group)split.insert(t->group);   // a split view moves whole
            block.clear();for(auto& t:pages)if(!t->pinned&&!t->hermesSpace&&(t->picked||(t->group&&split.count(t->group))))block.push_back(t);}
    }
    if(block.empty())return;tabDrag.block=block;
    if(!BlockDragging())return;
    tabDrag.before.clear();for(auto& t:pages)tabDrag.before.push_back({t,t->label});tabDrag.groups=tabGroups;
    if(block.size()<2)return;
    // Gathered at the grabbed tab's place (they may be apart).
    const auto active=Active();const int label=grabbed->label;std::vector<std::shared_ptr<Tab>> next;
    for(auto& t:pages){const bool in=std::find(block.begin(),block.end(),t)!=block.end();if(t==grabbed)next.insert(next.end(),block.begin(),block.end());else if(!in)next.push_back(t);}
    if(!tabDrag.chip)for(auto& t:block)t->label=label;
    pages.swap(next);current=TabIndexOf(active);Update();
}
// Is this drag placed by TabGroups::Drop? (A lone tab without groups, a split member alone, a pinned tile: as before.)
bool BlockDragging(){
    const auto& t=tabDrag.tab;return t&&!tabDrag.block.empty()&&!t->pinned&&!t->hermesSpace&&(tabDrag.chip||tabDrag.block.size()>1||(!tabGroups.empty()&&!t->group));
}
void BlockDragMove(POINT point){
    namespace D=NativeChrome::Design;
    const float k=96.f/GetDpiForWindow(window);const bool side=chrome.sidebar;
    float x=point.x*k,y=point.y*k;
    auto& block=tabDrag.block;const int count=(int)block.size();
    const auto first=TabIndexOf(block.front()),grabbed=TabIndexOf(tabDrag.tab);
    if(first<0||grabbed<0){CancelTabDrag();return;}
    int own0=0;for(auto& [t,label]:tabDrag.before)if(t==tabDrag.tab)own0=label;   // its group at the press
    // Onto another group's chip (the head's row in the column), folded or not: it joins, wherever the chip is.
    tabDrag.join=0;
    if(!tabDrag.chip)for(float dx:{0.f,-6.f,6.f}){const int id=chrome.Hit(x+dx,y);if(!NativeChrome::IsTabGroup(id))continue;
        const size_t i=id-NativeChrome::TabGroupBase;if(i<chrome.groupChips.size()&&chrome.groupChips[i]!=own0){tabDrag.join=chrome.groupChips[i];break;}}
    x-=ChromeOrigin().x;y-=ChromeOrigin().y;
    if(!tabDrag.join){
        const auto& L=chrome.SideColumn();if(side&&(int)L.tabs.size()!=(int)pages.size())return;
        const float gap=side?SBar::Rows(L.mode).gap:D::Space::tabGap;
        const auto size=[&](int i){return side?L.tabs[i].Height():chrome.strip.W(i);};
        const int pinned=PinnedCount(),own=OwnCount();
        float headH=0;if(side)for(const auto& h:L.heads)if(!h.Empty()){headH=h.Height()+gap;break;}
        const auto headOf=[&](int label){return side?headH:chrome.ChipWidth(label)+D::Space::tabGap;};
        std::vector<TabGroups::Other> others;std::vector<std::shared_ptr<Tab>> rest;
        float before=0;int homeAt=-1;
        for(int i=pinned;i<own;++i){
            const auto& t=pages[i];
            if(std::find(block.begin(),block.end(),t)!=block.end()){if(homeAt<0)homeAt=(int)rest.size();if(i<grabbed&&size(i)>0)before+=size(i)+gap;continue;}
            TabGroups::Other o;o.group=t->label;o.folded=t->label&&tabGroups[t->label].collapsed;o.size=size(i);
            if(t->label&&(rest.empty()||rest.back()->label!=t->label))o.head=headOf(t->label);
            o.joined=t->group&&!rest.empty()&&rest.back()->group==t->group;
            others.push_back(o);rest.push_back(t);
        }
        float origin=0;
        if(pinned<own){
            if(side){const auto& r=L.tabs[pinned];origin=pinned<(int)L.heads.size()&&!L.heads[pinned].Empty()?L.heads[pinned].top:r.top;}
            else origin=D::TabStrip::Left()+chrome.strip.X(pinned)-chrome.strip.Lead(pinned)-chrome.strip.scroll;
        }
        const float lead=side?y-tabDrag.grabY-before:x-tabDrag.grab-before-(tabDrag.chip?0.f:D::Space::tabGap);
        int home=tabDrag.chip?0:tabDrag.tab->label;for(auto& t:rest)if(t->label==home)home=0;
        const auto place=TabGroups::Drop(others,origin,gap,side?24.f:32.f,lead,tabDrag.chip!=0,home,std::max(0,homeAt),home?headOf(home):0.f);
        std::vector<std::shared_ptr<Tab>> next(pages.begin(),pages.begin()+pinned);
        next.insert(next.end(),rest.begin(),rest.begin()+place.at);next.insert(next.end(),block.begin(),block.end());next.insert(next.end(),rest.begin()+place.at,rest.end());
        next.insert(next.end(),pages.begin()+own,pages.end());
        // Another group's chip is crossed only once the pointer has crossed it: till then it stays put, to be dropped on.
        const int now=TabIndexOf(block.front()),then=(int)(std::find(next.begin(),next.end(),block.front())-next.begin());
        bool blocked=false;
        for(int f=pinned;f<own&&!blocked;++f){
            const int g=pages[f]->label;if(!g||g==own0||g==tabDrag.chip||(f&&pages[f-1]->label==g))continue;
            const int after=(int)(std::find(next.begin(),next.end(),pages[f])-next.begin());const bool was=now<f,will=then<after;
            if(was==will)continue;
            float lo,hi,p=side?y:x;if(side){const auto& r=L.heads[f];lo=r.top;hi=r.bottom;}else{const auto r=chrome.ChipRect(f);lo=r.left;hi=r.right;}
            blocked=was?p<=hi:p>=lo;
        }
        const bool relabel=!tabDrag.chip&&std::any_of(block.begin(),block.end(),[&](const auto& t){return t->label!=place.group;});
        if(!blocked&&(next!=pages||relabel)){
            const auto active=Active();
            if(!tabDrag.chip){if(place.group&&!tabGroups.count(place.group))tabGroups[place.group]=tabDrag.groups[place.group];for(auto& t:block)t->label=place.group;}
            pages.swap(next);current=TabIndexOf(active);motion.ClearInteractions();hover=pressed=keyboardFocus=0;Update();
        }
    }
    chrome.dropGroup=tabDrag.chip?tabDrag.chip:tabDrag.join?tabDrag.join:tabDrag.tab->label;
    const int at=TabIndexOf(block.front());
    if(side){
        if(!tabDrag.chip){const auto& L=chrome.SideColumn();const int i=TabIndexOf(tabDrag.tab);if(i<0||i>=(int)L.tabs.size())return;
            const float h=std::max(L.tabs[i].Height(),32.f),raw=y-tabDrag.grabY,lo=L.tabsView.top-h/2,hi=L.tabsView.bottom-h/2;
            chrome.sidebarDrag=i;chrome.sidebarInsert=-1;chrome.sidebarDragY=raw<lo?lo-SBar::Resize::Rubber(lo-raw)*.5f:raw>hi?hi+SBar::Resize::Rubber(raw-hi)*.5f:raw;}
        SidebarAutoScroll(y);
    }else{
        chrome.dragIndex=at;chrome.dragCount=count;chrome.dragChip=tabDrag.chip;
        const float left=tabDrag.chip?chrome.ChipRect(at).left:chrome.strip.Surface(at).left;
        float want=x-tabDrag.grab;if(!tabDrag.chip)for(int i=at;i<TabIndexOf(tabDrag.tab);++i)want-=chrome.strip.W(i)+D::Space::tabGap;
        const float width=chrome.strip.Surface(at+count-1).right-left;
        chrome.dragOffset=std::clamp(want,chrome.strip.ViewLeft(),std::max(chrome.strip.ViewLeft(),chrome.strip.ViewRight()-width))-left;
    }
    InvalidateChrome();
}
// The release: the live order already stands; a drop on a chip joins that group (it stays folded unless the tab on screen
// is among them).
void FinishBlockDrag(){
    const int id=tabDrag.join;if(!id||!tabGroups.count(id))return;
    const auto block=tabDrag.block;const bool folded=tabGroups[id].collapsed;
    for(auto& t:block)AddToTabGroup(t,id);
    if(folded&&tabGroups.count(id)&&Active()&&Active()->label!=id){tabGroups[id].collapsed=true;TabGroupsChanged();}
}
// Escape, a lost capture: the order and the groups of before the drag.
void RestoreTabOrder(){
    const auto active=Active();std::vector<std::shared_ptr<Tab>> next;
    for(auto& [t,label]:tabDrag.before)if(std::find(pages.begin(),pages.end(),t)!=pages.end()){t->label=label;next.push_back(t);}
    for(auto& t:pages)if(std::find(next.begin(),next.end(),t)==next.end())next.push_back(t);
    for(auto& [id,g]:tabDrag.groups)if(!tabGroups.count(id))tabGroups[id]=g;
    pages.swap(next);current=TabIndexOf(active);tabDrag.before.clear();Update();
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
