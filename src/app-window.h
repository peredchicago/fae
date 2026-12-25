#pragma once
// The window of `--app=<local address>` (src/app-links.h). A process of its own with one page, on the profile's engine
// (same folder, same leased arguments: same cookies as the tabs). What leaves the local addresses opens in Fae.
namespace AppWindow {
struct State{HWND hwnd=nullptr;Com<ICoreWebView2Environment> environment;Com<ICoreWebView2Controller> controller;Com<ICoreWebView2> view;Com<ICoreWebView2_15> icons;HICON icon=nullptr;std::wstring uri;bool fullscreen=false;WINDOWPLACEMENT before{sizeof(WINDOWPLACEMENT)};} app;
// `--app=` before `--single-argument`: a link handed over by Windows never sets it.
std::wstring Requested(){
    int n=0;LPWSTR* v=CommandLineToArgvW(GetCommandLineW(),&n);std::wstring out;if(!v)return out;
    for(int i=1;i<n&&wcscmp(v[i],LaunchArgs::SingleArgument)!=0;++i)if(wcsncmp(v[i],L"--app=",6)==0){out=v[i]+6;break;}
    LocalFree(v);return out;
}
void OpenInFae(const std::wstring& uri){
    if(uri.rfind(L"http://",0)!=0&&uri.rfind(L"https://",0)!=0)return;if(uri.find(L'"')!=std::wstring::npos)return;
    std::wstring command=L"\""+AppLinks::Executable()+L"\""+ProfileArgument()+L" --single-argument "+uri;STARTUPINFOW si{};si.cb=sizeof si;PROCESS_INFORMATION pi{};
    if(CreateProcessW(nullptr,command.data(),nullptr,nullptr,FALSE,0,nullptr,base.c_str(),&si,&pi)){AllowSetForegroundWindow(pi.dwProcessId);CloseHandle(pi.hThread);CloseHandle(pi.hProcess);}
}
void Fill(){if(app.controller.p){RECT r;GetClientRect(app.hwnd,&r);app.controller->put_Bounds(r);}}
void Fullscreen(bool on){
    if(on==app.fullscreen)return;app.fullscreen=on;const LONG_PTR style=GetWindowLongPtrW(app.hwnd,GWL_STYLE);
    if(on){GetWindowPlacement(app.hwnd,&app.before);MONITORINFO mi{sizeof mi};GetMonitorInfoW(MonitorFromWindow(app.hwnd,MONITOR_DEFAULTTONEAREST),&mi);const RECT r=mi.rcMonitor;
        SetWindowLongPtrW(app.hwnd,GWL_STYLE,style&~WS_OVERLAPPEDWINDOW);SetWindowPos(app.hwnd,HWND_TOP,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_FRAMECHANGED);}
    else{SetWindowLongPtrW(app.hwnd,GWL_STYLE,style|WS_OVERLAPPEDWINDOW);SetWindowPlacement(app.hwnd,&app.before);SetWindowPos(app.hwnd,nullptr,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_FRAMECHANGED);}
}
LRESULT CALLBACK Proc(HWND h,UINT m,WPARAM w,LPARAM l){
    switch(m){
    case WM_SIZE:Fill();return 0;
    case WM_MOVE:if(app.controller.p)app.controller->NotifyParentWindowPositionChanged();return 0;
    case WM_SETFOCUS:if(app.controller.p)app.controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);return 0;
    case WM_DPICHANGED:{const RECT* r=(RECT*)l;SetWindowPos(h,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);return 0;}
    case WM_DESTROY:if(app.controller.p)app.controller->Close();PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(h,m,w,l);
}
void SiteIcon(){
    if(!app.icons.p)return;
    auto got=Callback<ICoreWebView2GetFaviconCompletedHandler,HRESULT,IStream*>([](HRESULT hr,IStream* s)->HRESULT{
        if(FAILED(hr)||!s)return S_OK;std::vector<BYTE> png;BYTE part[4096];ULONG n=0;while(png.size()<(1u<<20)&&SUCCEEDED(s->Read(part,sizeof part,&n))&&n)png.insert(png.end(),part,part+n);
        HICON icon=png.empty()?nullptr:CreateIconFromResourceEx(png.data(),(DWORD)png.size(),TRUE,0x00030000,0,0,LR_DEFAULTCOLOR);if(!icon)return S_OK;
        SendMessageW(app.hwnd,WM_SETICON,ICON_BIG,(LPARAM)icon);SendMessageW(app.hwnd,WM_SETICON,ICON_SMALL,(LPARAM)icon);if(app.icon)DestroyIcon(app.icon);app.icon=icon;return S_OK;});
    app.icons->GetFavicon(COREWEBVIEW2_FAVICON_IMAGE_FORMAT_PNG,got);got->Release();
}
void Ready(ICoreWebView2Controller* c){
    app.controller.set(c);if(FAILED(c->get_CoreWebView2(&app.view.p))||!app.view.p){DestroyWindow(app.hwnd);return;}EventRegistrationToken token{};
    {Com<ICoreWebView2Controller2> c2;if(SUCCEEDED(c->QueryInterface(IID_ICoreWebView2Controller2,(void**)&c2.p))&&c2.p)c2->put_DefaultBackgroundColor({255,0x1A,0x15,0x22});}
    auto starting=Callback<ICoreWebView2NavigationStartingEventHandler,ICoreWebView2*,ICoreWebView2NavigationStartingEventArgs*>([](ICoreWebView2*,ICoreWebView2NavigationStartingEventArgs* a)->HRESULT{
        LPWSTR u=nullptr;if(FAILED(a->get_Uri(&u))||!u)return S_OK;const std::wstring uri=u;CoTaskMemFree(u);if(!AppLinks::Local(uri)&&uri.rfind(L"about:",0)!=0&&uri.rfind(L"blob:",0)!=0){a->put_Cancel(TRUE);OpenInFae(uri);}return S_OK;});
    app.view->add_NavigationStarting(starting,&token);starting->Release();
    auto opening=Callback<ICoreWebView2NewWindowRequestedEventHandler,ICoreWebView2*,ICoreWebView2NewWindowRequestedEventArgs*>([](ICoreWebView2*,ICoreWebView2NewWindowRequestedEventArgs* a)->HRESULT{
        LPWSTR u=nullptr;if(FAILED(a->get_Uri(&u))||!u)return S_OK;const std::wstring uri=u;CoTaskMemFree(u);if(uri.rfind(L"http",0)==0){a->put_Handled(TRUE);OpenInFae(uri);}return S_OK;});
    app.view->add_NewWindowRequested(opening,&token);opening->Release();
    auto title=Callback<ICoreWebView2DocumentTitleChangedEventHandler,ICoreWebView2*,IUnknown*>([](ICoreWebView2* v,IUnknown*)->HRESULT{LPWSTR s=nullptr;if(SUCCEEDED(v->get_DocumentTitle(&s))&&s){SetWindowTextW(app.hwnd,s);CoTaskMemFree(s);}return S_OK;});
    app.view->add_DocumentTitleChanged(title,&token);title->Release();
    auto closing=Callback<ICoreWebView2WindowCloseRequestedEventHandler,ICoreWebView2*,IUnknown*>([](ICoreWebView2*,IUnknown*)->HRESULT{PostMessageW(app.hwnd,WM_CLOSE,0,0);return S_OK;});
    app.view->add_WindowCloseRequested(closing,&token);closing->Release();
    auto keys=Callback<ICoreWebView2AcceleratorKeyPressedEventHandler,ICoreWebView2Controller*,ICoreWebView2AcceleratorKeyPressedEventArgs*>([](ICoreWebView2Controller*,ICoreWebView2AcceleratorKeyPressedEventArgs* a)->HRESULT{
        UINT key=0;COREWEBVIEW2_KEY_EVENT_KIND kind;a->get_VirtualKey(&key);a->get_KeyEventKind(&kind);if(kind!=COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN)return S_OK;
        if(key==VK_F11){a->put_Handled(TRUE);Fullscreen(!app.fullscreen);}else if(key=='W'&&GetKeyState(VK_CONTROL)<0){a->put_Handled(TRUE);PostMessageW(app.hwnd,WM_CLOSE,0,0);}return S_OK;});
    c->add_AcceleratorKeyPressed(keys,&token);keys->Release();
    if(SUCCEEDED(app.view->QueryInterface(IID_ICoreWebView2_15,(void**)&app.icons.p))&&app.icons.p){auto changed=Callback<ICoreWebView2FaviconChangedEventHandler,ICoreWebView2*,IUnknown*>([](ICoreWebView2*,IUnknown*)->HRESULT{SiteIcon();return S_OK;});app.icons->add_FaviconChanged(changed,&token);changed->Release();}
    Fill();c->put_IsVisible(TRUE);app.view->Navigate(app.uri.c_str());if(GetForegroundWindow()==app.hwnd)c->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
}
int Run(const std::wstring& uri,int show){
    if(!AppLinks::Local(uri)){Log(L"APP refused: not a local address");MessageBoxW(nullptr,TR(app_window_local_only),L"Fae",MB_OK|MB_ICONINFORMATION);return 1;}
    Log(L"APP window");app.uri=uri;LoadSettings();const auto identity=AppLinks::Identity(uri);SetCurrentProcessExplicitAppUserModelID(identity.c_str());
    WNDCLASSEXW wc{sizeof wc};wc.hInstance=instance;wc.lpfnWndProc=Proc;wc.lpszClassName=L"FaeAppWindow";wc.hCursor=LoadCursor(nullptr,IDC_ARROW);wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(101));wc.hbrBackground=CreateSolidBrush(BG());RegisterClassExW(&wc);
    app.hwnd=CreateWindowW(wc.lpszClassName,L"Fae",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,nullptr,nullptr,instance,nullptr);if(!app.hwnd)return 1;
    const BOOL dark=TRUE;DwmSetWindowAttribute(app.hwnd,20,&dark,sizeof dark);ShowWindow(app.hwnd,show);
    WR::Stage stage{};HRESULT hr=PrepareLoader(stage);
    if(SUCCEEDED(hr)){
        auto done=Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler,HRESULT,ICoreWebView2Environment*>([](HRESULT hr,ICoreWebView2Environment* env)->HRESULT{
            if(FAILED(hr)||!env){DestroyWindow(app.hwnd);return S_OK;}app.environment.set(env);
            auto made=Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler,HRESULT,ICoreWebView2Controller*>([](HRESULT hr,ICoreWebView2Controller* c)->HRESULT{if(FAILED(hr)||!c)DestroyWindow(app.hwnd);else Ready(c);return S_OK;});
            if(FAILED(env->CreateCoreWebView2Controller(app.hwnd,made)))DestroyWindow(app.hwnd);made->Release();return S_OK;});
        auto options=NewEngineOptions();hr=engineCreate(nullptr,profileDir.c_str(),options,done);options->Release();done->Release();
    }
    if(FAILED(hr)){Log(L"APP engine did not start");DestroyWindow(app.hwnd);}
    MSG msg;while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
    app.icons.set(nullptr);app.view.set(nullptr);app.controller.set(nullptr);app.environment.set(nullptr);EngineDropped(profileRoot,profileId,L"app window closed");return FAILED(hr)?1:0;
}
}
