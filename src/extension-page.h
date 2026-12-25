#pragma once
// A script run once in one of an extension's own pages, for what only its pages may ask (chrome.runtime,
// chrome.declarativeNetRequest). A hidden WebView opens the page, runs the script, waits for its promise, closes.
// `then` gets the engine's JSON answer, « » when there is none within ExtensionPageMaxMs. Included once by main.cpp.
constexpr UINT ExtensionPageMaxMs=10000;
struct ExtensionPage{Com<ICoreWebView2Controller> controller;std::function<void(const std::wstring&)> then;bool ran=false,over=false;};
void ExtensionPageEnd(const std::shared_ptr<ExtensionPage>& p,const std::wstring& json){
    if(p->over)return;p->over=true;
    Defer([p,json]{if(p->controller.p){p->controller->Close();p->controller.set(nullptr);}if(!halted)p->then(json);});   // never closed inside its own answer
}
// `script`: an expression, its promise awaited, its value returned.
void RunInExtension(const std::wstring& page,const std::wstring& script,std::function<void(const std::wstring&)> then){
    auto p=std::make_shared<ExtensionPage>();p->then=std::move(then);
    const std::wstring params=L"{\"awaitPromise\":true,\"returnByValue\":true,\"expression\":"+Vault::JsonString(script)+L"}";
    auto created=Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler,HRESULT,ICoreWebView2Controller*>([p,page,params](HRESULT hr,ICoreWebView2Controller* c)->HRESULT{
        if(halted||p->over){if(c)c->Close();return S_OK;}
        if(FAILED(hr)||!c){ExtensionPageEnd(p,L"");return S_OK;}
        p->controller.set(c);c->put_IsVisible(FALSE);c->put_Bounds(RECT{0,0,1,1});
        Com<ICoreWebView2> view;if(FAILED(c->get_CoreWebView2(&view.p))||!view.p){ExtensionPageEnd(p,L"");return S_OK;}
        EventRegistrationToken token{};
        auto completed=Callback<ICoreWebView2NavigationCompletedEventHandler,ICoreWebView2*,ICoreWebView2NavigationCompletedEventArgs*>([p,params](ICoreWebView2* v,ICoreWebView2NavigationCompletedEventArgs* a)->HRESULT{
            BOOL ok=FALSE;if(a)a->get_IsSuccess(&ok);if(halted||p->over||p->ran)return S_OK;
            if(!ok){ExtensionPageEnd(p,L"");return S_OK;}
            p->ran=true;auto answered=Callback<ICoreWebView2CallDevToolsProtocolMethodCompletedHandler,HRESULT,LPCWSTR>([p](HRESULT r,LPCWSTR json)->HRESULT{ExtensionPageEnd(p,SUCCEEDED(r)&&json?json:L"");return S_OK;});
            const HRESULT asked=v->CallDevToolsProtocolMethod(L"Runtime.evaluate",params.c_str(),answered);answered->Release();if(FAILED(asked))ExtensionPageEnd(p,L"");return S_OK;});
        view->add_NavigationCompleted(completed,&token);completed->Release();
        if(FAILED(view->Navigate(page.c_str())))ExtensionPageEnd(p,L"");
        return S_OK;});
    const HRESULT hr=environment->CreateCoreWebView2Controller(window,created);created->Release();
    if(FAILED(hr)){ExtensionPageEnd(p,L"");return;}
    DeferAfter(ExtensionPageMaxMs,[p]{ExtensionPageEnd(p,L"");});
}
bool ExtensionPageOk(const std::wstring& json){return json.find(L"\"value\":\"fae-ok\"")!=std::wstring::npos;}
