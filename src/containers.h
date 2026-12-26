#pragma once
// Containers: named, coloured cookie and site-storage jars inside one Fae profile. Each is a WebView2 profile
// (« fae-c<id> ») of the same user data folder, so deleting the Fae profile deletes them all. This is the list
// (<data>\\containers); ids are never reused, so a deleted container's data never comes back under another name.
#include <windows.h>
#include <sstream>
#include <iomanip>
#include <string>
#include <vector>
#include "profile-store.h"

namespace Containers {
// The built-in « Privé » jar: never in the list file (nothing to delete or rename); a throwaway engine profile (src/private-jar.h).
constexpr int PrivateId=0x7fffffff;
struct Container { int id=0; std::string name; /* UTF-8 */ int colour=0; bool wipe=false; /* a full clear still owed */ };
struct List {
    int next=1; std::vector<Container> items;
    Container* Find(int id){for(auto& c:items)if(c.id==id)return &c;return nullptr;}
    const Container* Find(int id)const{for(auto& c:items)if(c.id==id)return &c;return nullptr;}
    int Add(const std::string& name,int colour){const int id=next++;items.push_back({id,name,colour,false});return id;}
    // A tab saved in container `id`: 0 when that container was deleted (its page must not open anywhere else);
    // an id this list never issued (a lost file) is listed again, so its cookies are found again.
    int Restore(int id){if(id<=0)return 0;if(Find(id))return id;if(id<next)return 0;items.push_back({id,"",id%8,false});next=id+1;return id;}
};
inline std::wstring ProfileName(int id){return L"fae-c"+std::to_wstring(id);}
inline std::string Text(const List& list){
    std::ostringstream o;o<<"fae-containers-1\n"<<list.next<<'\n';
    for(const auto& c:list.items)o<<c.id<<' '<<c.colour<<' '<<(c.wipe?1:0)<<' '<<std::quoted(c.name)<<'\n';
    return o.str();
}
inline List Parse(const std::string& text){
    List list;std::istringstream in(text);std::string version;int next=1;
    if(!std::getline(in,version)||version!="fae-containers-1"||!(in>>next))return list;
    Container c;int wipe=0;
    while(in>>c.id>>c.colour>>wipe>>std::quoted(c.name)){if(c.id<1||c.id>=PrivateId||list.Find(c.id)||list.items.size()>=64)continue;c.wipe=wipe!=0;list.items.push_back(c);if(c.id>=next)next=c.id+1;}
    list.next=next>0?next:1;return list;
}
inline std::wstring File(const std::wstring& dataDir){return dataDir+L"\\containers";}
inline List Load(const std::wstring& dataDir){std::string text;ProfileStore::ReadAll(File(dataDir),text);return Parse(text);}
// Read, change, write under the profile lock: two windows never lose each other's containers.
template<class Change> bool Update(const std::wstring& dataDir,Change change){
    ProfileStore::Lock lock(dataDir,10000);if(!lock.Held())return false;
    List list=Load(dataDir);change(list);return ProfileStore::WriteAtomic(File(dataDir),Text(list));
}
}
