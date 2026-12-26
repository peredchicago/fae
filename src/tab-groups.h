#pragma once
// Tab groups (as Chrome): a named, coloured, collapsible run of tabs. Not the split view's `group` (src/split-view.h).
// Pure rules and the colour dot; the host's side is src/groups-integration.h.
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
