#pragma once
#include <cmath>
#include <istream>
#include <ostream>
#include <set>
#include <string>
#include <vector>
#include <iomanip>

namespace BrowserSession {
// Split view groups: tab indices in panel order, their
// orientation (0 side by side, 1 stacked) and relative weights.
struct Group { int orientation=0; std::vector<int> members; std::vector<float> weights; };
// Tab groups (src/tab-groups.h), not the split view's: colour, collapsed, UTF-8 name, tab indices.
struct TabGroup { int colour=0; bool collapsed=false; std::string name; std::vector<int> members; };
struct State { std::vector<std::string> urls; int active=0; std::vector<Group> groups; int pinned=0; /* the first `pinned` tabs are pinned */
    std::vector<TabGroup> tabGroups; std::vector<int> containers; /* per tab, 0 none; empty: no tab has one (src/containers.h) */
    std::vector<int> muted; /* the tabs muted from their menu, by index */
    std::vector<int> kept; /* the tabs never unloaded (« Ne pas décharger »), by index */
};
// An address longer than this (a `data:` image or document of several megabytes) is never written and, in an older
// file, read as a new tab: the other tabs always come back (before: one such address cost the whole session).
inline constexpr size_t MaxUrlBytes=1024*1024;
// Format 2 = format 1 + a trailing group list, then an optional « pins N » line (the first N tabs are
// pinned; a reader without it stops before and keeps the tabs). Format 1 files are still read.
inline void Write(std::ostream& out,const State& state){
    out << "browser-session-2\n" << state.active << '\n' << state.urls.size() << '\n';
    for(const auto& url:state.urls)out << std::quoted(url.size()>MaxUrlBytes?std::string():url) << '\n';
    out << state.groups.size() << '\n';
    for(const auto& g:state.groups){
        out << g.orientation << ' ' << g.members.size();
        for(size_t i=0;i<g.members.size();++i)out << ' ' << g.members[i] << ' ' << (i<g.weights.size()?g.weights[i]:1.f);
        out << '\n';
    }
    if(state.pinned>0)out << "pins " << state.pinned << '\n';
    // Tagged records after the pins: an older Fae stops at the first it does not know and keeps the tabs.
    for(const auto& g:state.tabGroups){
        out << "tabgroup " << g.colour << ' ' << (g.collapsed?1:0) << ' ' << std::quoted(g.name) << ' ' << g.members.size();
        for(int m:g.members)out << ' ' << m;
        out << '\n';
    }
    size_t contained=0;for(int c:state.containers)if(c>0)++contained;
    if(contained){out << "containers " << contained;for(size_t i=0;i<state.containers.size();++i)if(state.containers[i]>0)out << ' ' << i << ' ' << state.containers[i];out << '\n';}
    if(!state.muted.empty()){out << "muted " << state.muted.size();for(int m:state.muted)out << ' ' << m;out << '\n';}
    if(!state.kept.empty()){out << "kept " << state.kept.size();for(int k:state.kept)out << ' ' << k;out << '\n';}
}
inline State Read(std::istream& in){
    State state;std::string version;int count=0;
    if(!std::getline(in,version))return {};
    const bool v2=version=="browser-session-2";
    if((!v2&&version!="browser-session-1")||!(in>>state.active>>count)||count<1||count>128||state.active<0||state.active>=count)return {};
    for(int i=0;i<count;++i){std::string url;if(!(in>>std::quoted(url)))return {};if(url.size()>MaxUrlBytes)url.clear();state.urls.push_back(std::move(url));}
    if(!v2)return state;
    // A damaged group list never costs the tabs: the groups alone are dropped.
    int groups=0;if(!(in>>groups)||groups<0||groups>64)return state;
    std::set<int> used;std::vector<Group> parsed;
    for(int g=0;g<groups;++g){
        Group group;int n=0;if(!(in>>group.orientation>>n)||(group.orientation!=0&&group.orientation!=1)||n<2||n>count)return state;
        for(int i=0;i<n;++i){int m=0;float w=0;if(!(in>>m>>w)||m<0||m>=count||!std::isfinite(w)||w<=0||!used.insert(m).second)return state;group.members.push_back(m);group.weights.push_back(w);}
        parsed.push_back(std::move(group));
    }
    state.groups=std::move(parsed);
    std::string tag;std::set<int> grouped;
    while(in>>tag){
        if(tag=="pins"){int pins=0;if(!(in>>pins))break;if(pins>0&&pins<=count)state.pinned=pins;}
        else if(tag=="tabgroup"){
            TabGroup g;int collapsed=0,n=0;if(!(in>>g.colour>>collapsed>>std::quoted(g.name)>>n)||n<1||n>count||g.name.size()>512||state.tabGroups.size()>=128)break;
            g.collapsed=collapsed!=0;bool ok=true;
            for(int i=0;i<n;++i){int m=0;if(!(in>>m)||m<0||m>=count||!grouped.insert(m).second){ok=false;break;}g.members.push_back(m);}
            if(!ok)break;state.tabGroups.push_back(std::move(g));
        }else if(tag=="containers"){
            int n=0;if(!(in>>n)||n<1||n>count)break;std::vector<int> per(count,0);bool ok=true;
            for(int i=0;i<n;++i){int tab=0,id=0;if(!(in>>tab>>id)||tab<0||tab>=count||id<1){ok=false;break;}per[tab]=id;}
            if(!ok)break;state.containers=std::move(per);
        }else if(tag=="muted"||tag=="kept"){
            int n=0;if(!(in>>n)||n<1||n>count)break;std::set<int> tabs;bool ok=true;
            for(int i=0;i<n;++i){int tab=0;if(!(in>>tab)||tab<0||tab>=count){ok=false;break;}tabs.insert(tab);}
            if(!ok)break;(tag=="muted"?state.muted:state.kept).assign(tabs.begin(),tabs.end());
        }else break;
    }
    return state;
}
}
