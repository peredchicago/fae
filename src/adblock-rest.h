#pragma once
// UBlock Origin Lite's process (58 MB) put to sleep once its install is over. Included once by main.cpp.
// A new install runs its service worker: half a second of work, then the engine waits 30 s without an event before it ends
// the worker, and with it the extension's process. (The next launches of a profile start it for a few seconds only.) Its
// network rules are the engine's and its page scripts are registered: neither needs the worker, which starts again by itself
// for whatever does (its own pages, a filter that asks for a style). Stopped too early, it registers what is missing the
// next time it starts, and does its start-up work again at the next launch.
// AdBlockRestMs (8 s, main.cpp): ten times the work measured, on a loaded machine
struct AdBlockRestWatch{Com<ICoreWebView2DevToolsProtocolEventReceiver> receiver;EventRegistrationToken token{};bool stopped=false;};
void AdBlockCdp(ICoreWebView2* view,const wchar_t* method,const std::wstring& params){
    auto done=Callback<ICoreWebView2CallDevToolsProtocolMethodCompletedHandler,HRESULT,LPCWSTR>([](HRESULT,LPCWSTR)->HRESULT{return S_OK;});
    view->CallDevToolsProtocolMethod(method,params.c_str(),done);done->Release();
}
void AdBlockRest(const std::wstring& id){
    if(halted||!AdBlockWanted(0))return;
    if(WorkspaceParked()||plumeAdBlockBusy||adSitesBusyUntil>GetTickCount64()){DeferAfter(AdBlockRestMs,[id]{AdBlockRest(id);});return;}   // one of its pages is at work
    std::shared_ptr<Tab> t;for(auto& p:pages)if(p&&!p->closed&&!p->sleeping&&p->view.p){t=p;break;}
    if(!t)return;
    auto w=std::make_shared<AdBlockRestWatch>();if(FAILED(t->view->GetDevToolsProtocolEventReceiver(L"ServiceWorker.workerVersionUpdated",&w->receiver.p))||!w->receiver.p)return;
    std::weak_ptr<Tab> weak=t;const std::string prefix="chrome-extension://"+Utf8(id)+"/";
    auto seen=Callback<ICoreWebView2DevToolsProtocolEventReceivedEventHandler,ICoreWebView2*,ICoreWebView2DevToolsProtocolEventReceivedEventArgs*>([weak,prefix,seenBy=std::weak_ptr<AdBlockRestWatch>(w)](ICoreWebView2* v,ICoreWebView2DevToolsProtocolEventReceivedEventArgs* a)->HRESULT{
        auto w=seenBy.lock();auto tab=weak.lock();LPWSTR j=nullptr;if(halted||!w||w->stopped||!tab||tab->closed||!v||!a||FAILED(a->get_ParameterObjectAsJson(&j))||!j)return S_OK;
        const std::string json=Utf8(j);CoTaskMemFree(j);StrictJson::Value doc;if(!StrictJson::Parse(json,doc))return S_OK;
        const auto* list=doc.Get("versions");if(!list||!list->IsArray())return S_OK;
        for(const auto& one:list->items){const auto *url=one.Get("scriptURL"),*state=one.Get("runningStatus"),*version=one.Get("versionId");
            if(!url||!url->IsString()||url->string.compare(0,prefix.size(),prefix)||!state||!state->IsString()||state->string!="running"||!version||!version->IsString()||version->string.empty()||version->string.find_first_not_of("0123456789")!=std::string::npos)continue;
            w->stopped=true;AdBlockCdp(v,L"ServiceWorker.stopWorker",L"{\"versionId\":\""+std::wstring(version->string.begin(),version->string.end())+L"\"}");Log(L"SETTINGS adblock installed: its process may rest");break;}
        return S_OK;});
    if(FAILED(w->receiver->add_DevToolsProtocolEventReceived(seen,&w->token))){seen->Release();return;}
    seen->Release();AdBlockCdp(t->view.p,L"ServiceWorker.enable",L"{}");   // reports every worker of the profile, then their changes
    DeferAfter(2000,[w,weak]{w->receiver->remove_DevToolsProtocolEventReceived(w->token);auto tab=weak.lock();if(tab&&!tab->closed&&tab->view.p)AdBlockCdp(tab->view.p,L"ServiceWorker.disable",L"{}");});
}
