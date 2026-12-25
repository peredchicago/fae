#pragma once
// `fae.exe --app=<address>`: a local tool (127.0.0.1, localhost) in a window of its own, without
// tabs or bars. Local addresses only: any other site belongs in a tab, where its address shows. Here: which address
// qualifies, the command line, the desktop shortcut. The window itself: src/app-window.h.
#include <shlobj.h>
#include <shobjidl.h>
#include <propkey.h>
#include "taskbar-identity.h"

namespace AppLinks {
bool Local(const std::wstring& uri){
    if(uri.rfind(L"http://",0)!=0&&uri.rfind(L"https://",0)!=0)return false;
    for(wchar_t c:uri)if(c<=0x20||c==L'"'||c==L'\\')return false;
    const size_t from=uri.find(L"://")+3,end=uri.find_first_of(L"/?#",from);std::wstring host=uri.substr(from,end==std::wstring::npos?std::wstring::npos:end-from);
    if(host.find(L'@')!=std::wstring::npos)return false;
    if(host.rfind(L"[::1]",0)==0)return host.size()==5||host[5]==L':';
    if(const size_t port=host.find(L':');port!=std::wstring::npos)host.resize(port);for(auto& c:host)c=(wchar_t)towlower(c);
    const std::wstring sub=L".localhost";return host==L"127.0.0.1"||host==L"localhost"||(host.size()>sub.size()&&host.compare(host.size()-sub.size(),sub.size(),sub)==0);
}
// http://host:port: windows, taskbar group and shortcut of one local tool share it.
std::wstring Origin(const std::wstring& uri){const size_t end=uri.find_first_of(L"/?#",uri.find(L"://")+3);return uri.substr(0,end);}
std::wstring Identity(const std::wstring& uri){std::wstring id=L"Fae.app.";for(wchar_t c:Origin(uri))id+=iswalnum(c)?c:L'.';return id;}
std::wstring Executable(){std::wstring exe(32768,L'\0');exe.resize(GetModuleFileNameW(nullptr,exe.data(),(DWORD)exe.size()));return exe;}
std::wstring Arguments(const std::wstring& uri){return L"--app="+uri+ProfileArgument();}
bool Open(const std::wstring& uri){
    if(!Local(uri))return false;std::wstring command=L"\""+Executable()+L"\" "+Arguments(uri);STARTUPINFOW si{};si.cb=sizeof si;PROCESS_INFORMATION pi{};
    if(!CreateProcessW(nullptr,command.data(),nullptr,nullptr,FALSE,0,nullptr,base.c_str(),&si,&pi)){Log(L"APP window not started");return false;}
    AllowSetForegroundWindow(pi.dwProcessId);CloseHandle(pi.hThread);CloseHandle(pi.hProcess);return true;
}
bool Shortcut(const std::wstring& uri,std::wstring name){
    if(!Local(uri))return false;for(auto& c:name)if(c<0x20||wcschr(L"\\/:*?\"<>|",c))c=L' ';name=AddressBar::Trim(name).substr(0,60);if(name.empty())name=L"Fae";
    PWSTR desktop=nullptr;if(FAILED(SHGetKnownFolderPath(FOLDERID_Desktop,0,nullptr,&desktop)))return false;std::wstring file=std::wstring(desktop)+L"\\"+name;CoTaskMemFree(desktop);
    std::wstring path=file+L".lnk";for(int n=2;GetFileAttributesW(path.c_str())!=INVALID_FILE_ATTRIBUTES&&n<100;++n)path=file+L" ("+std::to_wstring(n)+L").lnk";   // never over another file
    Com<IShellLinkW> link;if(FAILED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_IShellLinkW,(void**)&link.p)))return false;
    link->SetPath(Executable().c_str());link->SetArguments(Arguments(uri).c_str());link->SetWorkingDirectory(base.c_str());
    if(Com<IPropertyStore> props;SUCCEEDED(link->QueryInterface(IID_IPropertyStore,(void**)&props.p))){TaskbarIdentity::SetString(props.p,PKEY_AppUserModel_ID,Identity(uri));props->Commit();}
    Com<IPersistFile> saved;return SUCCEEDED(link->QueryInterface(IID_IPersistFile,(void**)&saved.p))&&SUCCEEDED(saved->Save(path.c_str(),TRUE));
}
}
