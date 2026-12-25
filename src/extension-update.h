#pragma once
// Updates of the extensions installed from the Chrome Web Store, as files and text: no UI, no engine, any
// thread. The browser side is src/extension-update-host.h; tests/extension_update_test.cpp.
//
// Why folders are swapped and the engine is never asked to « remove, then add »: Remove erases the extension's own data
// (chrome.storage and IndexedDB, measured, engine 159). The engine keeps an unpacked extension by its path and id: other
// content at the same path is another version of the same extension, its data untouched.
//
// Under <profile>\user-extensions, beside an extension's folder F (which keeps its name, and so the number it had first):
//   .fetch-<id>   being downloaded and unpacked; worth nothing;
//   .ask-<id>     complete, asks for more rights than F: waits for the person's answer;
//   .next-<id>    complete, put in place at the next start (Place), before the engine runs;
//   .old-<id>     what F held, until the engine has loaded the new version (Confirm) or it is put back (RollBack).
// Every step is one rename on one volume: a cut between two leaves F, or .old-<id> that the next start puts back.
// updates.txt, « key \t values », one per line: the last check, the versions refused or that failed, the starts tried.
#include "extension-package.h"
#include <algorithm>
#include <cstdlib>
#include <map>
#include <system_error>

namespace ExtensionUpdate {
namespace EP = ExtensionPackage;
// ---- versions -----------------------------------------------------------------------------------------------------
// Chrome's: one to four numbers separated by dots, each up to 4294967295. Empty: not a version.
inline std::vector<std::uint64_t> VersionParts(std::string_view v){
    std::vector<std::uint64_t> out;size_t at=0;
    while(at<=v.size()){size_t dot=v.find('.',at);if(dot==std::string_view::npos)dot=v.size();const auto part=v.substr(at,dot-at);
        if(part.empty()||part.size()>10||out.size()==4)return {};std::uint64_t n=0;for(char c:part){if(c<'0'||c>'9')return {};n=n*10+std::uint64_t(c-'0');}
        if(n>0xFFFFFFFFull)return {};out.push_back(n);at=dot+1;}
    return out;
}
// Number by number, a missing one is 0; anything unreadable is never newer.
inline bool Newer(std::string_view candidate,std::string_view installed){
    auto a=VersionParts(candidate),b=VersionParts(installed);if(a.empty()||b.empty())return false;a.resize(4);b.resize(4);return a>b;
}
// ---- the store's update service -------------------------------------------------------------------------------------
inline constexpr const wchar_t* Service=L"https://clients2.google.com/service/update2/crx";
inline constexpr size_t PerRequest=20;   // an address stays under 2 048 characters
struct Installed{std::wstring id,folder;std::string version;};
inline std::wstring CheckUrl(const std::wstring& service,const std::wstring& prodversion,const std::vector<Installed>& list,size_t from){
    std::wstring url=service+L"?response=updatecheck&prodversion="+prodversion+L"&acceptformat=crx2,crx3";
    for(size_t i=from;i<list.size()&&i<from+PerRequest;++i)url+=L"&x=id%3D"+list[i].id+L"%26v%3D"+EP::Widen(list[i].version)+L"%26uc";
    return url;
}
inline std::wstring PackageUrl(const std::wstring& service,const std::wstring& id,const std::wstring& prodversion){
    const auto url=EP::CrxUrl(id,prodversion);return service==Service?url:service+url.substr(url.find(L'?'));
}
inline std::string Attribute(std::string_view tag,const std::string& name){
    const std::string key=" "+name+"=\"";const size_t at=tag.find(key);if(at==std::string_view::npos)return {};
    const size_t end=tag.find('"',at+key.size());return end==std::string_view::npos?std::string():std::string(tag.substr(at+key.size(),end-at-key.size()));
}
// The service answered at all (offline, a sign-in page of a hotel: false).
inline bool IsReply(std::string_view xml){return xml.find("<gupdate")!=std::string_view::npos;}
// The version offered for `id`; empty: none, unknown to the store, or unreadable.
inline std::string OfferedVersion(std::string_view xml,const std::string& id){
    for(size_t at=xml.find("<app ");at!=std::string_view::npos;at=xml.find("<app ",at+1)){
        const size_t close=xml.find('>',at);if(close==std::string_view::npos)return {};
        const auto app=xml.substr(at,close-at);if(Attribute(app,"appid")!=id)continue;
        if(Attribute(app,"status")!="ok"||app.back()=='/')return {};
        const size_t end=xml.find("</app>",close),check=xml.find("<updatecheck ",close);if(check==std::string_view::npos||end==std::string_view::npos||check>end)return {};
        const auto tag=xml.substr(check,xml.find('>',check)-check);const auto v=Attribute(tag,"version");
        return Attribute(tag,"status")=="ok"&&!VersionParts(v).empty()?v:std::string();}
    return {};
}
// ---- rights ---------------------------------------------------------------------------------------------------------
struct Rights{std::vector<std::string> names,sites;};   // API names; address patterns (hosts and content scripts)
inline bool IsSite(const std::string& s){return s=="<all_urls>"||s.find("://")!=std::string::npos;}
inline bool AllSites(const std::string& s){return s=="<all_urls>"||s=="*://*/*";}
inline Rights RightsOf(const EP::Manifest& m){
    Rights r;const auto put=[](std::vector<std::string>& v,const std::string& s){if(!s.empty()&&std::find(v.begin(),v.end(),s)==v.end())v.push_back(s);};
    const auto read=[&](const StrictJson::Value* list){if(!list||!list->IsArray())return;for(const auto& v:list->items){
        if(v.IsString())put(IsSite(v.string)?r.sites:r.names,v.string);
        else if(v.IsObject())for(const auto& [k,_]:v.members)put(r.names,k);}};   // {"usbDevices":[…]}: its name
    read(m.json.Get("permissions"));read(m.json.Get("host_permissions"));
    if(const auto* scripts=m.json.Get("content_scripts");scripts&&scripts->IsArray())for(const auto& s:scripts->items)if(s.IsObject())read(s.Get("matches"));
    return r;
}
// What `next` asks for and `now` does not have. A site counts as had when written the same, or when every site already is.
inline Rights Added(const Rights& now,const Rights& next){
    Rights out;const auto has=[](const std::vector<std::string>& v,const std::string& s){return std::find(v.begin(),v.end(),s)!=v.end();};
    const bool all=std::any_of(now.sites.begin(),now.sites.end(),AllSites);
    const auto web=[](const std::string& s){return s.rfind("http://",0)==0||s.rfind("https://",0)==0||s.rfind("*://",0)==0;};
    for(const auto& s:next.names)if(!has(now.names,s))out.names.push_back(s);
    for(const auto& s:next.sites)if(!has(now.sites,s)&&!(all&&(web(s)||(s=="<all_urls>"&&has(now.sites,s)))))out.sites.push_back(s);
    return out;
}
// ---- updates.txt ------------------------------------------------------------------------------------------------------
struct State{long long checked=0;std::map<std::string,std::string> refused,failed;std::map<std::string,int> tried;};
inline std::wstring StateFile(const std::wstring& root){return root+L"\\updates.txt";}
inline State ReadState(const std::wstring& root){
    State s;std::string text;if(!EP::ReadFile(StateFile(root),text,1u<<20))return s;size_t at=0;
    while(at<text.size()){size_t nl=text.find('\n',at);if(nl==std::string::npos)nl=text.size();const std::string line=text.substr(at,nl-at);at=nl+1;
        const size_t a=line.find('\t');if(a==std::string::npos)continue;const auto key=line.substr(0,a);const size_t b=line.find('\t',a+1);
        if(key=="checked"){s.checked=std::atoll(line.c_str()+a+1);continue;}
        if(b==std::string::npos)continue;const auto id=line.substr(a+1,b-a-1),value=line.substr(b+1);if(!EP::IsId(std::string_view(id)))continue;
        if(key=="refused")s.refused[id]=value;else if(key=="failed")s.failed[id]=value;else if(key=="tried")s.tried[id]=std::atoi(value.c_str());}
    return s;
}
inline bool WriteState(const std::wstring& root,const State& s){
    std::string text="checked\t"+std::to_string(s.checked)+"\n";
    for(const auto& [id,v]:s.refused)text+="refused\t"+id+"\t"+v+"\n";for(const auto& [id,v]:s.failed)text+="failed\t"+id+"\t"+v+"\n";for(const auto& [id,n]:s.tried)text+="tried\t"+id+"\t"+std::to_string(n)+"\n";
    const auto file=StateFile(root),part=file+L".tmp";{std::ofstream out(std::filesystem::path(part),std::ios::binary|std::ios::trunc);out<<text;if(!out)return false;}
    return MoveFileExW(part.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
}
inline constexpr long long Day=24*60*60;
// A clock set back never postpones the check.
inline bool Due(const State& s,long long now){return s.checked<=0||now-s.checked>=Day||s.checked>now;}
// ---- the folders -------------------------------------------------------------------------------------------------------
inline std::wstring Fetch(const std::wstring& root,const std::wstring& id){return root+L"\\.fetch-"+id;}
inline std::wstring Ask(const std::wstring& root,const std::wstring& id){return root+L"\\.ask-"+id;}
inline std::wstring Next(const std::wstring& root,const std::wstring& id){return root+L"\\.next-"+id;}
inline std::wstring Old(const std::wstring& root,const std::wstring& id){return root+L"\\.old-"+id;}
inline bool Exists(const std::wstring& p){return GetFileAttributesW(p.c_str())!=INVALID_FILE_ATTRIBUTES;}
inline void Erase(const std::wstring& p){std::error_code ec;std::filesystem::remove_all(std::filesystem::path(p),ec);}
inline bool Rename(const std::wstring& a,const std::wstring& b){return MoveFileExW(a.c_str(),b.c_str(),0)!=0;}
inline std::string VersionIn(const std::wstring& folder){EP::Manifest m;std::string error;return EP::ReadManifest(folder,m,error)?m.version:std::string();}
// The id of a folder named as above (`.fetch-` too); empty for any other name.
inline std::wstring WaitingId(const std::wstring& name){
    for(const wchar_t* p:{L".fetch-",L".ask-",L".next-",L".old-"})if(name.rfind(p,0)==0){const auto id=name.substr(wcslen(p));return EP::IsId(std::wstring_view(id))?id:std::wstring();}
    return {};
}
// Unpacks a downloaded package under the install's own checks (its id, every path, sizes, checksums), then compares its
// rights with the installed folder's. Ready: .next-<id>; More: .ask-<id>. Anything else leaves nothing behind.
enum class Fetched{Ready,More,Bad,NotNewer};
inline Fetched Stage(const std::wstring& root,const Installed& now,const std::string& bytes,std::string& error){
    EP::Crx crx;if(!EP::ParseCrx(bytes,crx,error))return Fetched::Bad;
    if(EP::Widen(crx.id)!=now.id){error="wrong_id";return Fetched::Bad;}
    const auto folder=Fetch(root,now.id);Erase(folder);EP::Manifest m,had;
    const auto bad=[&](const char* why){if(why)error=why;Erase(folder);return Fetched::Bad;};
    if(!EP::ExtractZip(bytes,crx.zip,folder,error)||!EP::ReadManifest(folder,m,error))return bad(nullptr);
    if(m.theme)return bad("theme");
    if(!Newer(m.version,now.version)){Erase(folder);return Fetched::NotNewer;}
    if(!EP::ReadManifest(now.folder,had,error))return bad(nullptr);
    if(!EP::AddKey(folder,crx.key))return bad("key");EP::WrapWorker(folder);
    const auto more=Added(RightsOf(had),RightsOf(m));const bool ask=!more.names.empty()||!more.sites.empty();
    const auto to=ask?Ask(root,now.id):Next(root,now.id);Erase(Ask(root,now.id));Erase(Next(root,now.id));
    if(!Rename(folder,to))return bad("rename");
    return ask?Fetched::More:Fetched::Ready;
}
// ---- putting in place ----------------------------------------------------------------------------------------------------
enum class Placed{Nothing,Done,PutBack,Failed};
// An unconfirmed version gets this many starts (Fae may be closed before the engine has answered), then goes.
inline constexpr int Starts=3;
// F back to what it was; `failed`: this version is not proposed again.
inline bool RollBack(const std::wstring& root,const std::wstring& id,const std::wstring& folder,State& s){
    const auto old=Old(root,id);if(!Exists(old))return false;const auto key=EP::Narrow(id);
    if(Exists(folder)){const std::string version=VersionIn(folder);const std::wstring away=Fetch(root,id);Erase(away);if(!Rename(folder,away))return false;if(!Rename(old,folder)){Rename(away,folder);return false;}if(!version.empty())s.failed[key]=version;Erase(away);}
    else if(!Rename(old,folder))return false;
    s.tried.erase(key);return true;
}
// Before the engine starts, with nobody else on this profile's engine. updates.txt says « tried » before anything moves,
// so a version put in place is never taken for one the engine has loaded. `cut` (tests): stop right after the first
// rename, as a power cut would.
inline Placed Place(const std::wstring& root,const std::wstring& id,const std::wstring& folder,State& s,bool cut=false){
    const auto key=EP::Narrow(id);const auto old=Old(root,id),next=Next(root,id);
    if(Exists(old)){
        if(!Exists(folder)){const bool ok=RollBack(root,id,folder,s);WriteState(root,s);return ok?Placed::PutBack:Placed::Failed;}   // cut between the two renames: the former version runs this time, the new one goes in at the next start
        if(s.tried.count(key)){                                                                          // placed, never confirmed
            if(s.tried[key]<Starts){++s.tried[key];WriteState(root,s);return Placed::Nothing;}
            const bool ok=RollBack(root,id,folder,s);WriteState(root,s);return ok?Placed::PutBack:Placed::Failed;}
        Erase(old);if(Exists(old))return Placed::Failed;}                                                // confirmed, not cleaned up
    if(!Exists(next))return Placed::Nothing;
    if(!Newer(VersionIn(next),VersionIn(folder))){Erase(next);return Placed::Nothing;}
    const auto give=[&]{s.tried.erase(key);WriteState(root,s);return Placed::Failed;};
    s.tried[key]=1;if(!WriteState(root,s))return give();
    if(!Rename(folder,old))return give();   // a file held open: next time
    if(cut)return Placed::Failed;
    if(!Rename(next,folder)){Rename(old,folder);return give();}
    return Placed::Done;
}
// The engine has loaded the new version (the caller writes `s`, then erases .old-<id>).
inline void Confirm(const std::wstring& id,State& s){const auto key=EP::Narrow(id);s.tried.erase(key);s.failed.erase(key);s.refused.erase(key);}
// The extension is removed, or installed again by hand: nothing of an update is left.
inline void Forget(const std::wstring& root,const std::wstring& id){
    for(const auto& p:{Fetch(root,id),Ask(root,id),Next(root,id),Old(root,id)})Erase(p);
    auto s=ReadState(root);const auto key=EP::Narrow(id);if(s.tried.erase(key)+s.failed.erase(key)+s.refused.erase(key))WriteState(root,s);
}
}
