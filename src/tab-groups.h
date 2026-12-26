#pragma once
// Tab groups (as Chrome): a named, coloured, collapsible run of tabs. Not the split view's `group` (src/split-view.h).
// Pure rules and the colour dot; the host's side is src/groups-integration.h.
#include <algorithm>
#include <cmath>
#include <memory>
#include <set>
#include <string>
#include <vector>
#include "favicon.h"

namespace TabGroups {
inline constexpr unsigned Colours[8]={0xA99FBC,0x6EA8FF,0xFF7A7A,0xFF9F43,0x5FD08A,0xFF8AC4,0xB48CFF,0x4FD1E0};
inline constexpr int ColourCount=8;
inline unsigned Rgb(int colour){return Colours[colour>=0&&colour<ColourCount?colour:0];}
struct Info { std::wstring name; int colour=0; bool collapsed=false; };
// The order that makes every group one run, at its first member's place (ids: per tab, 0 = no group).
inline std::vector<int> Gather(const std::vector<int>& ids){
    std::vector<int> order;std::set<int> done;
    for(int i=0;i<(int)ids.size();++i){
        if(!ids[i]){order.push_back(i);continue;}
        if(!done.insert(ids[i]).second)continue;
        for(int j=i;j<(int)ids.size();++j)if(ids[j]==ids[i])order.push_back(j);
    }
    return order;
}
// The group of a tab just dropped between `left` and `right`: between two members it joins them; it keeps its own
// while a member is beside it (or it is the whole group), else it has left it.
inline int Moved(int left,int own,int right,bool alone){
    if(left&&left==right)return left;
    return own&&(alone||own==left||own==right)?own:0;
}
// Drag and drop: where a dragged block (a tab, a selection, a whole group) lands among the other tabs, along the strip or
// the column. `others` in order; `head`: the chip's room before the first of its group, `folded`: takes no room,
// `joined`: nothing goes between it and the one before (split view). `lead`: the block's leading edge now.
struct Other{int group=0;float size=0,head=0;bool folded=false,joined=false;};
struct Place{int at=0,group=0;};
// `out`: how far past a group's last member the block goes before it has left. `whole`: a group never lands in another.
// `home` / `homeAt`: the block is all of its own group, which it can keep at its old place.
inline Place Drop(const std::vector<Other>& others,float origin,float gap,float out,float lead,bool whole,int home=0,int homeAt=0,float homeHead=0){
    Place best{};float bestAway=1e30f,cursor=origin;const int n=(int)others.size();
    // Past the block's own place, its chip's room still counts: leaving takes half a tab, not the few DIP the chip frees.
    auto offer=[&](float pos,int at,int group){if(home&&at>homeAt)pos+=homeHead;const float away=std::fabs(pos-lead);if(away<bestAway){bestAway=away;best={at,group};}};
    for(int k=0;k<=n;++k){
        const int prev=k?others[k-1].group:0,next=k<n?others[k].group:0;
        if(!(k<n&&others[k].joined)){
            if(prev&&prev==next){if(!whole&&!others[k].folded)offer(cursor,k,prev);}
            else{
                const bool after=prev&&!whole&&!others[k-1].folded;
                if(after)offer(cursor,k,prev);
                offer(cursor+(after?out:0),k,0);
                if(next&&!whole&&!others[k].folded)offer(cursor+(after?std::max(others[k].head,2*out):others[k].head),k,next);
            }
            if(home&&k==homeAt&&!whole)offer(cursor+homeHead,k,home);
        }
        if(k<n)cursor+=others[k].head+(others[k].folded?0:others[k].size+gap);
    }
    return best;
}
// A round swatch for menu rows.
inline std::shared_ptr<const NativeChrome::FaviconImage> Dot(unsigned rgb){
    auto image=std::make_shared<NativeChrome::FaviconImage>();image->width=image->height=32;image->stride=128;image->pixels.assign(128*32,0);
    for(int y=0;y<32;++y)for(int x=0;x<32;++x){
        const float dx=x-15.5f,dy=y-15.5f;float a=11.f-std::sqrt(dx*dx+dy*dy);a=a<0?0:a>1?1:a;
        unsigned char* p=&image->pixels[y*128+x*4];p[0]=(unsigned char)((rgb&255)*a);p[1]=(unsigned char)(((rgb>>8)&255)*a);p[2]=(unsigned char)(((rgb>>16)&255)*a);p[3]=(unsigned char)(255*a);
    }
    return image;
}
}
