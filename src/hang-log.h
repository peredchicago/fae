// Fae stuck: where. A thread asks the window to answer every 2 s; 5 s without an answer, the calls the UI thread is in go
// to « fae-gel.txt » beside the log: modules and offsets, the time, the version; no address, no title, no page. Five a
// session at most. A private window writes nothing. Included by main.cpp after Log.
#pragma once
namespace HangLog {
inline HWND target=nullptr;inline HANDLE ui=nullptr;inline std::wstring file;
inline int Frames(DWORD64* out,int most){   // nothing here may allocate: the other thread may hold the heap
    if(SuspendThread(ui)==(DWORD)-1)return 0;int n=0;CONTEXT c{};c.ContextFlags=CONTEXT_FULL;
    if(GetThreadContext(ui,&c))while(n<most&&c.Rip){out[n++]=c.Rip;DWORD64 base=0;auto* f=RtlLookupFunctionEntry(c.Rip,&base,nullptr);
        if(f){void* data=nullptr;DWORD64 frame=0;RtlVirtualUnwind(UNW_FLAG_NHANDLER,base,c.Rip,f,&c,&data,&frame,nullptr);}
        else{SIZE_T got=0;DWORD64 back=0;if(!ReadProcessMemory(GetCurrentProcess(),(void*)c.Rsp,&back,sizeof back,&got)||got!=sizeof back)break;c.Rip=back;c.Rsp+=8;}}
    ResumeThread(ui);return n;
}
inline void Write(const DWORD64* at,int n,const char* version){
    SYSTEMTIME t;GetLocalTime(&t);char line[160];snprintf(line,sizeof line,"%04d-%02d-%02d %02d:%02d:%02d Fae %s: no answer for 5 s\n",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,version);std::string out=line;
    for(int i=0;i<n;++i){HMODULE m=nullptr;wchar_t path[MAX_PATH]=L"?";if(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCWSTR)at[i],&m)&&m)GetModuleFileNameW(m,path,MAX_PATH);
        const wchar_t* name=wcsrchr(path,L'\\');snprintf(line,sizeof line,"  %ls+0x%llx\n",name?name+1:path,(unsigned long long)(at[i]-(DWORD64)m));out+=line;}
    std::ofstream(std::filesystem::path(file),std::ios::app|std::ios::binary)<<out;
}
inline void Start(HWND window,const std::wstring& path,const char* version){
    if(ui||!window||path.empty()||!DuplicateHandle(GetCurrentProcess(),GetCurrentThread(),GetCurrentProcess(),&ui,THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT|THREAD_QUERY_INFORMATION,FALSE,0))return;
    target=window;file=path;
    try{std::thread([version]{
        for(int left=5;left>0;){Sleep(2000);DWORD_PTR r=0;const ULONGLONG from=GetTickCount64();if(!IsWindow(target))return;
            if(SendMessageTimeoutW(target,WM_NULL,0,0,SMTO_NORMAL,5000,&r)||GetTickCount64()-from<4500||GetTickCount64()-from>20000)continue;   // longer: the computer slept
            DWORD64 at[48];const int n=Frames(at,48);Write(at,n,version);--left;
            while(IsWindow(target)&&!SendMessageTimeoutW(target,WM_NULL,0,0,SMTO_NORMAL,5000,&r))Sleep(1000);
            std::ofstream(std::filesystem::path(file),std::ios::app|std::ios::binary)<<"  it answers again after "<<(GetTickCount64()-from)/1000<<" s\n";}
    }).detach();}catch(...){}
}
}
