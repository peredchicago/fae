#include "../src/session.h"
#include "../src/address.h"
#include <cassert>
#include <sstream>
int main(){
    using namespace BrowserSession;
    State original{{"https://example.org/a?x=1&y=2","","https://example.org/été","about:blank","https://example.org/\"quoted\""},2,{}};
    std::stringstream stream;Write(stream,original);auto restored=Read(stream);
    assert(restored.urls==original.urls&&restored.active==2);
    for(const auto* bad:{"","garbage","browser-session-1\n0\n129\n","browser-session-1\n-1\n1\n\"url\"","browser-session-1\n1\n1\n\"url\"","browser-session-1\n0\n2\n\"url\""}){std::istringstream input(bad);assert(Read(input).urls.empty());}
    State maximum;maximum.urls.resize(128,"https://example.org");maximum.active=127;
    std::stringstream full;Write(full,maximum);assert(Read(full).urls==maximum.urls);
    // Split view groups (format 2): orientation, panel order and weights survive.
    State split{{"https://a.test/","https://b.test/","","https://c.test/"},1,{{0,{1,0},{2.5f,1}},{1,{2,3},{1,1}}}};
    std::stringstream s2;Write(s2,split);auto back=Read(s2);
    assert(back.urls==split.urls&&back.active==1&&back.groups.size()==2);
    assert(back.groups[0].orientation==0&&back.groups[0].members==std::vector<int>({1,0})&&back.groups[0].weights[0]==2.5f);
    assert(back.groups[1].orientation==1&&back.groups[1].members==std::vector<int>({2,3}));
    // Format 1 files still restore their tabs (no groups).
    {std::istringstream v1("browser-session-1\n0\n2\n\"https://a.test/\"\n\"\"\n");auto old=Read(v1);assert(old.urls.size()==2&&old.groups.empty());}
    // A damaged group list drops the groups, never the tabs.
    for(const auto* bad:{"browser-session-2\n0\n2\n\"a\"\n\"b\"\n1\n0 2 0 1 0 1\n",   // same tab twice
                         "browser-session-2\n0\n2\n\"a\"\n\"b\"\n1\n0 2 0 1 5 1\n",   // index out of range
                         "browser-session-2\n0\n2\n\"a\"\n\"b\"\n1\n2 2 0 1 1 1\n",   // unknown orientation
                         "browser-session-2\n0\n2\n\"a\"\n\"b\"\n1\n0 1 0 1\n",       // a group of one
                         "browser-session-2\n0\n2\n\"a\"\n\"b\"\n1\n0 2 0 -1 1 1\n"}){ // negative weight
        std::istringstream input(bad);auto partial=Read(input);assert(partial.urls.size()==2&&partial.groups.empty());}
    // Quality review 16/12, « Onglets » 14: one address over 1 MB (a big `data:` image) never costs the other tabs. Written:
    // a new tab in its place; an older file holding one: read as a new tab, the rest kept (before: an empty session).
    {const std::string huge="data:image/png;base64,"+std::string(MaxUrlBytes,'A');
     State saved{{"https://a.test/",huge,"https://c.test/"},2,{{0,{0,2},{1,1}}}};std::stringstream file;Write(file,saved);
     assert(file.str().size()<4096);auto back=Read(file);
     assert(back.urls==std::vector<std::string>({"https://a.test/","","https://c.test/"})&&back.active==2&&back.groups.size()==1);
     std::stringstream old;old<<"browser-session-2\n1\n3\n"<<std::quoted(std::string("https://a.test/"))<<'\n'<<std::quoted(huge)<<'\n'<<std::quoted(std::string("https://c.test/"))<<"\n0\n";
     auto kept=Read(old);assert(kept.urls==std::vector<std::string>({"https://a.test/","","https://c.test/"})&&kept.active==1);
     const std::string edge(MaxUrlBytes,'b');State exact{{edge},0,{}};std::stringstream e;Write(e,exact);assert(Read(e).urls==exact.urls);}   // exactly 1 MB: kept
    // Tab groups: colour, collapsed, name and members survive, beside split views and pins.
    {State s{{"a","b","c","d"},0,{{0,{2,3},{1,1}}},1,{{3,true,"Travail \"été\"",{1,2}},{1,false,"",{3}}}};std::stringstream f;Write(f,s);auto r=Read(f);
     assert(r.pinned==1&&r.groups.size()==1&&r.tabGroups.size()==2&&r.tabGroups[0].colour==3&&r.tabGroups[0].collapsed&&r.tabGroups[0].name==s.tabGroups[0].name&&r.tabGroups[0].members==std::vector<int>({1,2}));
     assert(r.tabGroups[1].name.empty()&&r.tabGroups[1].members==std::vector<int>({3}));
     // No pins: the group record follows the split views directly. A damaged one is dropped, the tabs kept.
     std::istringstream bad("browser-session-2\n0\n2\n\"a\"\n\"b\"\n0\ntabgroup 1 0 \"x\" 2 0 7\n");auto k=Read(bad);assert(k.urls.size()==2&&k.tabGroups.empty());}
    // Containers: per tab, beside pins and groups; a damaged record is dropped, the tabs kept.
    {State s{{"a","b","c"},0,{},1,{{2,false,"g",{1}}},{0,3,1}};std::stringstream f;Write(f,s);auto r=Read(f);
     assert(r.containers==s.containers&&r.pinned==1&&r.tabGroups.size()==1);
     State none{{"a","b"},0,{},0,{},{0,0}};std::stringstream f2;Write(f2,none);assert(f2.str().find("containers")==std::string::npos&&Read(f2).containers.empty());
     std::istringstream bad("browser-session-2\n0\n1\n\"a\"\n0\ncontainers 1 4 2\n");auto k=Read(bad);assert(k.urls.size()==1&&k.containers.empty());}
    // Muted tabs, after the containers; none: no record; a damaged one is dropped, the tabs kept.
    {State s{{"a","b","c"},0,{},0,{},{0,3,0},{0,2}};std::stringstream f;Write(f,s);auto r=Read(f);assert(r.muted==s.muted&&r.containers==s.containers);
     State none{{"a"},0,{}};std::stringstream f2;Write(f2,none);assert(f2.str().find("muted")==std::string::npos&&Read(f2).muted.empty());
     std::istringstream bad("browser-session-2\n0\n1\n\"a\"\n0\nmuted 1 4\n");auto k=Read(bad);assert(k.urls.size()==1&&k.muted.empty());}
    // Tabs never unloaded: written only when there is one, a wrong index is dropped.
    {State s{{"a","b","c"},0,{}};s.kept={0,2};std::stringstream f;Write(f,s);assert(f.str().find("kept 2 0 2")!=std::string::npos);auto r=Read(f);assert(r.kept==s.kept&&r.muted.empty());
     State none{{"a"},0,{}};std::stringstream f2;Write(f2,none);assert(f2.str().find("kept")==std::string::npos);
     std::istringstream bad("browser-session-2\n0\n1\n\"a\"\n0\nkept 1 4\n");auto k=Read(bad);assert(k.urls.size()==1&&k.kept.empty());}
    // SEC-21: a saved address the engine refuses is restored as a new tab (RestoreSession's filter), not replayed into
    // Navigate at every start; the other tabs and the tab count (so the split groups) are kept.
    {State saved{{"http://","https://ok.test/","https://a b/","https://1.2.3.4.5/",""},1,{}};std::stringstream file;Write(file,saved);auto back=Read(file);
     std::vector<std::wstring> restored;for(const auto& url:back.urls){std::wstring uri;NativeChrome::Downloads::FromUtf8(url,uri);if(!AddressBar::Navigable(uri))uri.clear();restored.push_back(uri);}
     assert(restored==std::vector<std::wstring>({L"",L"https://ok.test/",L"",L"",L""}));}
}
