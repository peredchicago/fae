// Real engine: what a private window (InPrivate controller, profile « browser-private ») does with extensions.
// Nothing runs there, not even an extension added to that profile: the guarantee Fae relies on today, and why a
// « allowed in private browsing » switch cannot be offered with InPrivate controllers (no WebView2 API for it).
// Needs the WebView2 runtime; opens no visible window. Usage: private_extensions_test.exe <work folder>
#include <windows.h>
#include <WebView2.h>
#include <string>
#include <cstdio>
#include <functional>
#include <filesystem>
#include <fstream>
template<class I,class... A> struct H:I{long r=1;std::function<HRESULT(A...)> f;H(std::function<HRESULT(A...)> f):f(f){}
 HRESULT STDMETHODCALLTYPE QueryInterface(REFIID,void** o)override{*o=static_cast<I*>(this);++r;return S_OK;}ULONG STDMETHODCALLTYPE AddRef()override{return ++r;}ULONG STDMETHODCALLTYPE Release()override{ULONG n=--r;if(!n)delete this;return n;}
 HRESULT STDMETHODCALLTYPE Invoke(A... a)override{return f(a...);}};
std::wstring work;
template<class F>void wait(F done){MSG m;DWORD start=GetTickCount();while(!done()&&GetTickCount()-start<20000){while(PeekMessageW(&m,0,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessageW(&m);}Sleep(5);}}
ICoreWebView2Environment* env;
struct Opt:ICoreWebView2EnvironmentOptions,ICoreWebView2EnvironmentOptions6{long r=1;
 HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** o)override{if(id==IID_ICoreWebView2EnvironmentOptions6)*o=static_cast<ICoreWebView2EnvironmentOptions6*>(this);else if(id==IID_IUnknown||id==IID_ICoreWebView2EnvironmentOptions)*o=static_cast<ICoreWebView2EnvironmentOptions*>(this);else{*o=0;return E_NOINTERFACE;}++r;return S_OK;}
 ULONG STDMETHODCALLTYPE AddRef()override{return ++r;}ULONG STDMETHODCALLTYPE Release()override{return --r;}
 static HRESULT s(const wchar_t* v,LPWSTR* o){*o=(LPWSTR)CoTaskMemAlloc((wcslen(v)+1)*2);wcscpy(*o,v);return S_OK;}
 HRESULT STDMETHODCALLTYPE get_AdditionalBrowserArguments(LPWSTR* v)override{return s(L"",v);}HRESULT STDMETHODCALLTYPE put_AdditionalBrowserArguments(LPCWSTR)override{return S_OK;}
 HRESULT STDMETHODCALLTYPE get_Language(LPWSTR* v)override{return s(L"",v);}HRESULT STDMETHODCALLTYPE put_Language(LPCWSTR)override{return S_OK;}
 HRESULT STDMETHODCALLTYPE get_TargetCompatibleBrowserVersion(LPWSTR* v)override{return s(L"143.0.0.0",v);}HRESULT STDMETHODCALLTYPE put_TargetCompatibleBrowserVersion(LPCWSTR)override{return S_OK;}
 HRESULT STDMETHODCALLTYPE get_AllowSingleSignOnUsingOSPrimaryAccount(BOOL* v)override{*v=0;return S_OK;}HRESULT STDMETHODCALLTYPE put_AllowSingleSignOnUsingOSPrimaryAccount(BOOL)override{return S_OK;}
 HRESULT STDMETHODCALLTYPE get_AreBrowserExtensionsEnabled(BOOL* v)override{*v=1;return S_OK;}HRESULT STDMETHODCALLTYPE put_AreBrowserExtensionsEnabled(BOOL)override{return S_OK;}};
struct View{ICoreWebView2Controller* c=0;ICoreWebView2* v=0;ICoreWebView2Profile7* p=0;};
View open(HWND h,const wchar_t* name,bool priv){
 View out;ICoreWebView2Environment10* e10;env->QueryInterface(IID_ICoreWebView2Environment10,(void**)&e10);ICoreWebView2ControllerOptions* o;e10->CreateCoreWebView2ControllerOptions(&o);o->put_ProfileName(name);o->put_IsInPrivateModeEnabled(priv);
 bool done=false;e10->CreateCoreWebView2ControllerWithOptions(h,o,new H<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler,HRESULT,ICoreWebView2Controller*>([&](HRESULT hr,ICoreWebView2Controller* c){if(c){c->AddRef();out.c=c;}else printf("controller fail %lx\n",hr);done=true;return S_OK;}));wait([&]{return done;});
 if(!out.c)exit(2);out.c->get_CoreWebView2(&out.v);ICoreWebView2_13* v13;out.v->QueryInterface(IID_ICoreWebView2_13,(void**)&v13);ICoreWebView2Profile* pr;v13->get_Profile(&pr);pr->QueryInterface(IID_ICoreWebView2Profile7,(void**)&out.p);
 out.v->AddWebResourceRequestedFilter(L"https://probe.test/*",COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);EventRegistrationToken t;
 out.v->add_WebResourceRequested(new H<ICoreWebView2WebResourceRequestedEventHandler,ICoreWebView2*,ICoreWebView2WebResourceRequestedEventArgs*>([](ICoreWebView2*,ICoreWebView2WebResourceRequestedEventArgs* a){IStream* s;CreateStreamOnHGlobal(0,TRUE,&s);const char* html="<title>x</title><body>p</body>";s->Write(html,strlen(html),0);LARGE_INTEGER z{};s->Seek(z,STREAM_SEEK_SET,0);ICoreWebView2WebResourceResponse* r;env->CreateWebResourceResponse(s,200,L"OK",L"Content-Type: text/html",&r);a->put_Response(r);return S_OK;}),&t);
 return out;}
std::wstring run(View& v,const char* label){std::wstring ran=L"?";
 bool done=false;EventRegistrationToken t;v.v->add_NavigationCompleted(new H<ICoreWebView2NavigationCompletedEventHandler,ICoreWebView2*,ICoreWebView2NavigationCompletedEventArgs*>([&](ICoreWebView2*,ICoreWebView2NavigationCompletedEventArgs*){done=true;return S_OK;}),&t);
 v.v->Navigate(L"https://probe.test/");wait([&]{return done;});v.v->remove_NavigationCompleted(t);DWORD s=GetTickCount();wait([&]{return GetTickCount()-s>1500;});
 done=false;v.v->ExecuteScript(L"Object.keys(document.documentElement.dataset).join(',')",new H<ICoreWebView2ExecuteScriptCompletedHandler,HRESULT,LPCWSTR>([&](HRESULT,LPCWSTR j){printf("     %s: content scripts ran = %ls\n",label,j);ran=j?j:L"";done=true;return S_OK;}));wait([&]{return done;});return ran;}
void add(View& v,const wchar_t* n){bool done=false;HRESULT started=v.p->AddBrowserExtension((work+L"\\"+n).c_str(),new H<ICoreWebView2ProfileAddBrowserExtensionCompletedHandler,HRESULT,ICoreWebView2BrowserExtension*>([&](HRESULT hr,ICoreWebView2BrowserExtension*){printf("add %ls hr=%lx\n",n,hr);done=true;return S_OK;}));if(FAILED(started))printf("add start %lx\n",started);else wait([&]{return done;});}
void list(View& v,const char* label){bool done=false;v.p->GetBrowserExtensions(new H<ICoreWebView2ProfileGetBrowserExtensionsCompletedHandler,HRESULT,ICoreWebView2BrowserExtensionList*>([&](HRESULT hr,ICoreWebView2BrowserExtensionList* l){UINT n=0;if(l)l->get_Count(&n);printf("%s list hr=%lx n=%u:",label,hr,n);for(UINT i=0;i<n;++i){ICoreWebView2BrowserExtension* e;l->GetValueAtIndex(i,&e);LPWSTR nm;e->get_Name(&nm);printf(" [%ls]",nm);}printf("\n");done=true;return S_OK;}));wait([&]{return done;});}
static int failures=0;
static void Check(bool ok,const char* what){failures+=!ok;printf("%s %s\n",ok?"ok  ":"FAIL",what);}
int wmain(int argc,wchar_t** argv){
 if(argc<2)return 2;setvbuf(stdout,0,_IONBF,0);CoInitializeEx(0,COINIT_APARTMENTTHREADED);work=argv[1];
 for(auto n:{L"aaa",L"bbb"}){std::filesystem::create_directories(work+L"\\"+n);std::ofstream(std::filesystem::path(work+L"\\"+n+L"\\manifest.json"))<<"{\"manifest_version\":3,\"name\":\""<<(char)n[0]<<"\",\"version\":\"1\",\"content_scripts\":[{\"matches\":[\"https://probe.test/*\"],\"js\":[\"c.js\"]}]}";std::ofstream(std::filesystem::path(work+L"\\"+n+L"\\c.js"))<<"document.documentElement.dataset."<<(char)n[0]<<"=1";}
 std::string here=__FILE__;const auto loader=std::filesystem::path(here).parent_path().parent_path()/"deps/webview2/build/native/x64/WebView2Loader.dll";
 HMODULE dll=LoadLibraryW(loader.c_str());if(!dll){Check(false,"WebView2Loader.dll");return 1;}
 auto create=(HRESULT(STDAPICALLTYPE*)(PCWSTR,PCWSTR,ICoreWebView2EnvironmentOptions*,ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler*))GetProcAddress(dll,"CreateCoreWebView2EnvironmentWithOptions");
 bool done=false;create(0,(work+L"\\data").c_str(),new Opt,new H<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler,HRESULT,ICoreWebView2Environment*>([&](HRESULT,ICoreWebView2Environment* e){if(e){e->AddRef();env=e;}done=true;return S_OK;}));wait([&]{return done;});
 if(!env){Check(false,"engine started");return 1;}
 HWND h=CreateWindowW(L"STATIC",L"private extensions test",WS_POPUP,0,0,200,200,0,0,0,0);
 View priv=open(h,L"browser-private",true),def=open(h,L"Default",false);
 add(def,L"aaa");Check(run(def,"normal profile")==L"\"a\"","an installed extension runs in the normal profile");
 Check(run(priv,"private")==L"\"\"","it does not run in the private window's engine profile");
 add(priv,L"bbb");list(priv,"private");Check(run(priv,"private, added to it")==L"\"\"","even added to the private profile, the engine does not run it InPrivate");
 priv.c->Close();def.c->Close();DWORD s=GetTickCount();wait([&]{return GetTickCount()-s>1500;});
 printf("%d failures\n",failures);return failures!=0;}
