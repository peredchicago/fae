#pragma once
// A web page beside the tabs, on the side where the drawers open: any address (menu « Ce site »), or an
// extension's own side panel (manifest `side_panel`: Claude, Hermès). WebView2 has no chrome.sidePanel: the page is
// opened in a WebView of its own, and its question « which tab is in front? » is answered with Fae's active tab
// (PopupTabsShim). Included by fae-tools.h. One panel per window; it hides under a drawer, in fullscreen and Mode Focus.
namespace SidePanel {
constexpr float Width=380,Header=40;constexpr int CloseId=1,TabId=2;
struct State{HWND hwnd=nullptr,close=nullptr,tab=nullptr;Com<ICoreWebView2Controller> controller;Com<ICoreWebView2> view;std::wstring url,title;unsigned job=0;bool open=false;std::wstring told;Workspace* owner=nullptr;HFONT font=nullptr;int jar=0;} panel;
int Jar(){return panel.open?panel.jar:0;}   // the container it was opened from, whose pages it sees
bool Wanted(){return panel.open&&panel.owner==WorkspaceNow()&&!InFullscreen()&&!chrome.floating;}
float Reserve(){return Wanted()?Width:0;}
std::wstring TabScript(){auto t=Active();return L"globalThis.__faeTab="+Vault::JsonString(t&&!t->home&&ActiveContainer()==panel.jar?t->uri:L"")+L";";}
// The tab in front changed (or its address): an extension's panel asks again at its next query.
void Follow(){   // from Update: said once per address
    if(!panel.open||!panel.view.p||panel.url.rfind(L"chrome-extension://",0)!=0)return;const auto s=TabScript();if(s==panel.told)return;panel.told=s;panel.view->ExecuteScript(s.c_str(),nullptr);
}
void Close(){
    auto& p=panel;if(!p.open)return;p.open=false;++p.job;if(p.controller.p){p.controller->Close();p.controller.set(nullptr);}p.view.set(nullptr);
    if(p.hwnd)ShowWindow(p.hwnd,SW_HIDE);p.url.clear();Log(L"PANEL closed");SyncDrawerReserve();
}
void Place(){
    auto& p=panel;if(!p.hwnd)return;
    if(!Wanted()){if(IsWindowVisible(p.hwnd)){ShowWindow(p.hwnd,SW_HIDE);if(p.controller.p)p.controller->put_IsVisible(FALSE);}return;}
    const float inset=PageInset(),left=chrome.sidebar?chrome.side.drawerDock:chrome.width-Width-inset;
    const int x=S(left),y=S(chrome.ContentTop()),w=S(Width),h=std::max(1,S(chrome.height-inset)-y),head=S(Header);
    SetWindowPos(p.hwnd,HWND_TOP,x,y,w,h,SWP_NOACTIVATE|SWP_SHOWWINDOW);
    const int b=S(28),gap=(head-b)/2,tabWidth=S(150);MoveWindow(p.close,w-gap-S(72),gap,S(72),b,TRUE);MoveWindow(p.tab,w-gap*2-S(72)-tabWidth,gap,tabWidth,b,TRUE);
    if(p.controller.p){RECT r{0,head,w,h};p.controller->put_Bounds(r);p.controller->put_IsVisible(TRUE);}
}
LRESULT CALLBACK Proc(HWND h,UINT m,WPARAM w,LPARAM l){
    switch(m){
    case WM_COMMAND:if(LOWORD(w)==CloseId){Defer([]{Close();if(!halted)FocusPage();});return 0;}
        if(LOWORD(w)==TabId){Defer([url=panel.url]{Close();NewTab(url);Select(OwnCount()-1);});return 0;}break;
    case WM_ERASEBKGND:{RECT r;GetClientRect(h,&r);FillRect((HDC)w,&r,paper);return 1;}
    case WM_PAINT:{PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);RECT r;GetClientRect(h,&r);r.left=S(12);r.right-=S(72+150+24);r.bottom=S(Header);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,NativeChrome::Design::NativeGray(NativeChrome::Design::Text::label));auto old=SelectObject(dc,panel.font);
        DrawTextW(dc,panel.title.c_str(),-1,&r,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);SelectObject(dc,old);EndPaint(h,&ps);return 0;}
    case WM_DRAWITEM:{auto* d=(DRAWITEMSTRUCT*)l;wchar_t text[96];GetWindowTextW(d->hwndItem,text,96);FillRect(d->hDC,&d->rcItem,paper);const bool lit=d->itemState&(ODS_FOCUS|ODS_SELECTED);
        HPEN pen=CreatePen(PS_SOLID,1,lit?NativeChrome::Design::NativeGray(200/255.f):NativeChrome::Design::NativeGray(80/255.f));auto op=SelectObject(d->hDC,pen);auto ob=SelectObject(d->hDC,GetStockObject(NULL_BRUSH));const int round=S(NativeChrome::Design::Radius::control)*2;
        RoundRect(d->hDC,d->rcItem.left,d->rcItem.top,d->rcItem.right,d->rcItem.bottom,round,round);SelectObject(d->hDC,ob);SelectObject(d->hDC,op);DeleteObject(pen);
        SetBkMode(d->hDC,TRANSPARENT);SetTextColor(d->hDC,NativeChrome::Design::NativeGray(NativeChrome::Design::Text::label));auto of=SelectObject(d->hDC,panel.font);DrawTextW(d->hDC,text,-1,&d->rcItem,DT_SINGLELINE|DT_CENTER|DT_VCENTER|DT_END_ELLIPSIS);SelectObject(d->hDC,of);return TRUE;}
    case WM_DESTROY:if(panel.controller.p){panel.controller->Close();panel.controller.set(nullptr);panel.view.set(nullptr);}panel.hwnd=nullptr;panel.open=false;if(panel.font)DeleteObject(panel.font);panel.font=nullptr;return 0;
    }
    return DefWindowProcW(h,m,w,l);
}
bool Window(){
    auto& p=panel;if(p.hwnd)return true;WNDCLASSW wc{};wc.lpfnWndProc=Proc;wc.hInstance=instance;wc.lpszClassName=L"FaeSidePanel";wc.hCursor=LoadCursor(nullptr,IDC_ARROW);RegisterClassW(&wc);   // again: refused, harmless
    p.hwnd=CreateWindowExW(WS_EX_CONTROLPARENT,L"FaeSidePanel",TR(side_panel_title),WS_CHILD|WS_CLIPCHILDREN|WS_CLIPSIBLINGS,0,0,1,1,window,nullptr,instance,nullptr);if(!p.hwnd)return false;
    p.font=CreateFontW(-S(13),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Geist");
    auto button=[&](const wchar_t* text,int id){return CreateWindowExW(0,L"BUTTON",text,WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,0,0,1,1,p.hwnd,(HMENU)(INT_PTR)id,instance,nullptr);};
    p.tab=button(TR(side_panel_open_tab),TabId);p.close=button(TR(common_close),CloseId);return true;
}
void Open(const std::wstring& url,const std::wstring& title){
    auto& p=panel;if(!environment.p||url.empty()||!Window())return;
    if(p.open&&p.owner==WorkspaceNow()&&p.url==url){Close();return;}   // the same button again closes it
    if(p.open)Close();
    historyDrawer.Hide(false,true);bookmarksDrawer.Hide(false,true);CloseDownloadSurfaces(false);audioPanel.Hide(false,false);
    p.open=true;p.owner=WorkspaceNow();p.url=url;p.title=title;p.told.clear();SetWindowTextW(p.hwnd,title.c_str());const unsigned job=++p.job;SyncDrawerReserve();Place();InvalidateRect(p.hwnd,nullptr,TRUE);Log(L"PANEL opened");
    auto created=Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler,HRESULT,ICoreWebView2Controller*>([job](HRESULT hr,ICoreWebView2Controller* c)->HRESULT{
        auto& p=panel;if(job!=p.job||!p.open||halted){if(c)c->Close();return S_OK;}
        if(FAILED(hr)||!c||FAILED(c->get_CoreWebView2(&p.view.p))||!p.view.p){Log(L"PANEL no WebView");Close();return S_OK;}
        p.controller.set(c);EventRegistrationToken token{};
        auto opening=Callback<ICoreWebView2NewWindowRequestedEventHandler,ICoreWebView2*,ICoreWebView2NewWindowRequestedEventArgs*>([](ICoreWebView2*,ICoreWebView2NewWindowRequestedEventArgs* a)->HRESULT{
            if(panel.url.rfind(L"chrome-extension://",0)==0)return ExtensionOpens(a,panel.jar);
            LPWSTR u=nullptr;std::wstring uri;if(SUCCEEDED(a->get_Uri(&u))&&u){uri=u;CoTaskMemFree(u);}a->put_Handled(TRUE);if(!uri.empty())Defer([uri]{NewTab(uri);Select(OwnCount()-1);});return S_OK;});
        p.view->add_NewWindowRequested(opening,&token);opening->Release();
        auto closing=Callback<ICoreWebView2WindowCloseRequestedEventHandler,ICoreWebView2*,IUnknown*>([](ICoreWebView2*,IUnknown*)->HRESULT{Defer([]{Close();});return S_OK;});
        p.view->add_WindowCloseRequested(closing,&token);closing->Release();
        // Fae's shortcuts work from the panel too.
        auto keys=Callback<ICoreWebView2AcceleratorKeyPressedEventHandler,ICoreWebView2Controller*,ICoreWebView2AcceleratorKeyPressedEventArgs*>([](ICoreWebView2Controller*,ICoreWebView2AcceleratorKeyPressedEventArgs* a)->HRESULT{
            UINT key=0;COREWEBVIEW2_KEY_EVENT_KIND kind;a->get_VirtualKey(&key);a->get_KeyEventKind(&kind);if(kind==COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN||kind==COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_DOWN)if(const int cmd=Key(key)){a->put_Handled(TRUE);PostMessageW(window,Shortcut,cmd,0);}return S_OK;});
        c->add_AcceleratorKeyPressed(keys,&token);keys->Release();Place();
        auto go=[job]{auto& p=panel;if(job==p.job&&p.view.p)p.view->Navigate(p.url.c_str());};
        if(p.url.rfind(L"chrome-extension://",0)!=0){go();return S_OK;}
        auto added=Callback<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler,HRESULT,LPCWSTR>([go](HRESULT,LPCWSTR)->HRESULT{go();return S_OK;});
        auto t=Active();if(FAILED(p.view->AddScriptToExecuteOnDocumentCreated(PopupTabsShim(t&&!t->home?t->uri:L"").c_str(),added)))go();added->Release();return S_OK;});
    p.jar=privateWindow?0:ActiveContainer();
    if(FAILED(PageController(p.hwnd,p.jar,created))){Log(L"PANEL no controller");Close();}created->Release();
}
}
