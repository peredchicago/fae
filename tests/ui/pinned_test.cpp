// Pinned extension icons reordered by drag and drop (persisted), and pinned tabs as tiles (top strip and column).
#ifndef BROWSER_MAIN_HOST_TESTS
#include "../../src/main.cpp"
#endif
#include <cstdio>
static int failed=0;
#define CHECK(c) do{if(!(c)){std::printf("FAIL line %d: %s\n",__LINE__,#c);++failed;}}while(0)
namespace Sb=NativeChrome::Sidebar;namespace Ts=NativeChrome::Design::TabStrip;
static std::wstring Order(){std::wstring s;for(const auto& e:userExtensions)s+=e.id[0];return s;}
static std::wstring SavedOrder(){std::wstring s;for(const auto& r:ExtensionRecords())s+=r.id[0];return s;}
int wmain(int argc,wchar_t** argv){
    dataDir=argv[argc-1];
    window=CreateWindowExW(0,L"STATIC",L"pinned test",WS_POPUP,0,0,1180,815,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    CHECK(window);chrome.width=1180;chrome.height=815;
    pages={std::make_shared<Tab>()};current=0;
    // ---- Extensions: a b c pinned, d not pinned.
    std::vector<ExtensionRecord> records;
    for(wchar_t c:{L'a',L'b',L'c',L'd'}){UserExtension e;e.id=std::wstring(32,c);e.name=std::wstring(1,c);e.pinned=c!=L'd';userExtensions.push_back(e);records.push_back({e.id,L"C:\\x\\"+e.name,e.pinned});}
    SaveExtensionRecords(records);chrome.extensionsButton=true;
    PublishExtensions();chrome.Build(1,0);
    const UINT dpi=GetDpiForWindow(window);
    auto at=[&](int k){for(const auto& r:chrome.regions)if(r.id==NativeChrome::ExtensionButtonBase+k)return MAKELPARAM((int)((r.rect.left+r.rect.right)/2*dpi/96),(int)((r.rect.top+r.rect.bottom)/2*dpi/96));CHECK(!"no button");return (LPARAM)0;};
    const LPARAM first=at(0),last=at(2);
    WndProc(window,WM_LBUTTONDOWN,MK_LBUTTON,first);
    WndProc(window,WM_MOUSEMOVE,MK_LBUTTON,first+1);CHECK(!pinDrag.active&&Order()==L"abcd");
    WndProc(window,WM_MOUSEMOVE,MK_LBUTTON,last);CHECK(pinDrag.active&&Order()==L"bcad"&&SavedOrder()==L"abcd");
    WndProc(window,WM_LBUTTONUP,0,last);CHECK(!pinDrag.active&&Order()==L"bcad"&&SavedOrder()==L"bcad");
    CHECK(ExtensionRecords()[2].folder==L"C:\\x\\a"&&ExtensionRecords()[2].pinned);
    // Cancelled: back where it was, nothing saved.
    chrome.Build(1,0);
    WndProc(window,WM_LBUTTONDOWN,MK_LBUTTON,at(0));WndProc(window,WM_MOUSEMOVE,MK_LBUTTON,at(2));CHECK(Order()==L"cabd");
    WndProc(window,WM_CANCELMODE,0,0);CHECK(Order()==L"bcad"&&SavedOrder()==L"bcad"&&pinDrag.origin<0);
    chrome.Build(1,0);
    WndProc(window,WM_LBUTTONDOWN,MK_LBUTTON,at(2));WndProc(window,WM_MOUSEMOVE,MK_LBUTTON,at(0));WndProc(window,WM_KEYDOWN,VK_ESCAPE,0);CHECK(Order()==L"bcad"&&!pinDrag.active);
    userExtensions.clear();
    // ---- Top strip: pinned tiles, a gap, the others.
    const auto s=Ts::Layout(1180,5,4,0,0,3);
    CHECK(s.W(0)==NativeChrome::Design::Size::pinTile&&s.W(0)>NativeChrome::Design::Size::tabMin);
    CHECK(s.Surface(3).left-s.Surface(2).right>=NativeChrome::Design::Size::pinSep);
    for(int i=0;i<5;++i)CHECK(s.IndexAt(s.X(i)+s.W(i)/2)==i);
    CHECK(s.IndexAt(s.X(3)-1)==2&&Ts::Layout(1180,3,0,0,0,3).Sep()==0&&Ts::Layout(1180,3,0,0,0,0).Sep()==0);
    // ---- Column: square tiles that wrap, above the list; rows start under them.
    for(float panel:{220.f,248.f,360.f})for(int pins:{1,4,9}){
        Sb::Input in;in.width=1180;in.height=815;in.panel=panel;in.tabs=pins+2;in.pinned=pins;in.grid=true;in.bookmarks=6;in.tools=4;
        const auto L=Sb::Compute(in);
        CHECK(L.pinned==pins&&(int)L.tabs.size()==pins+2);
        for(int i=0;i<pins;++i){const auto& b=L.tabs[i];CHECK(b.Width()==b.Height()&&b.Width()>=40&&b.left>=0&&b.right<=panel&&b.bottom<=L.tabsView.top&&b.top>=L.address.bottom);CHECK(Sb::RowAt(L,b.left+2,b.top+2)==i&&Sb::TileSlot(L,b.left+2,b.top+2)==i);}
        if(pins==9)CHECK(L.tabs[pins-1].top>L.tabs[0].top);
        CHECK(L.tiles.empty()?L.grid.view.top>=L.essentials.bottom:L.tiles[0].top>=L.essentials.bottom);
        CHECK(L.tabs[pins].Height()==Sb::Complete::tabRow&&Sb::DropSlot(L,0)==pins&&Sb::ScrollToShow(L,0)==L.scroll);
    }
    {Sb::Input in;in.mode=Sb::Mode::Compact;in.width=700;in.height=600;in.tabs=4;in.pinned=2;const auto L=Sb::Compute(in);
        CHECK(L.tabs[0].Width()==L.tabs[0].Height()&&L.tabs[1].top>L.tabs[0].bottom&&L.tabs[2].top>=L.tabsView.top);}
    // ---- Column drag: a tile moves among the tiles only; the keyboard order starts with them.
    std::vector<std::shared_ptr<Tab>> t;for(int i=0;i<5;++i){t.push_back(std::make_shared<Tab>());t[i]->serial=i+1;t[i]->pinned=i<3;}
    pages=t;current=3;chrome.sidebar=true;chrome.sidebarColumn=248;chrome.sidebarWidth=248;SyncTabKeys();chrome.Build(5,current);
    CHECK(chrome.SideColumn().pinned==3);
    {const auto order=chrome.FocusOrder();auto pos=[&](int id){return std::find(order.begin(),order.end(),id)-order.begin();};CHECK(pos(NativeChrome::TabBase)<pos(NativeChrome::TabBase+2)&&pos(NativeChrome::TabBase+2)<pos(NativeChrome::TabBase+3));}
    auto mid=[&](int i){const auto& b=chrome.SideColumn().tabs[i];return MAKELPARAM((int)((b.left+b.right)/2*dpi/96),(int)((b.top+b.bottom)/2*dpi/96));};
    {const LPARAM from=mid(0),to=mid(2);WndProc(window,WM_LBUTTONDOWN,MK_LBUTTON,from);WndProc(window,WM_MOUSEMOVE,MK_LBUTTON,to);CHECK(chrome.sidebarDrag==0&&chrome.sidebarInsert==2);
        WndProc(window,WM_LBUTTONUP,0,to);CHECK(pages[0]==t[1]&&pages[1]==t[2]&&pages[2]==t[0]&&pages[3]==t[3]);}
    pages.clear();DestroyWindow(window);window=nullptr;
    std::printf("%s: pinned extensions drag order, pinned tab tiles\n",failed?"FAIL":"PASS");
    return failed?1:0;
}
