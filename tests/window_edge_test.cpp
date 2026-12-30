// The browser window's edge: Windows' own border (src/native-ui.h EdgeOf), and a square window's line (src/resize-border.h).
#include "../src/native-ui.h"
#include "../src/resize-border.h"
#include <cstdio>
static int failed=0;
static void Check(bool ok,const char* what){std::printf("%s %s\n",ok?"OK  ":"FAIL",what);if(!ok)++failed;}
int main(){
    using namespace NativeUI;constexpr COLORREF byWindows=0xFFFFFFFF,none=0xFFFFFFFE;
    const auto round=EdgeOf(false,2,true),square=EdgeOf(false,1,false),full=EdgeOf(true,2,true);
    Check(round.border==byWindows&&round.corner==2&&round.dark,"rounded: Windows' border");
    Check(square.border==byWindows&&square.corner==1&&!square.dark,"square, light");
    Check(full.border==none&&full.corner==1,"fullscreen: no border, no corner");
    namespace B=NativeChrome::ResizeBorder;
    for(const auto size:{SIZE{300,200},SIZE{40,9}})for(const unsigned dpi:{96u,144u}){
        const int W=size.cx,H=size.cy;std::vector<int> seen(W*H);bool line=true,plain=true;const auto strips=B::Strips(W,H,dpi);
        for(int i=0;i<4;++i){const RECT s=strips[i];const int w=s.right-s.left,h=s.bottom-s.top;
            for(int y=0;y<h;++y)for(int x=0;x<w;++x){const int X=s.left+x,Y=s.top+y;++seen[Y*W+X];const bool edge=X==0||Y==0||X==W-1||Y==H-1;
                line=line&&B::Pixel(i,x,y,w,h,true)==(edge?B::linePixel:B::gripPixel);plain=plain&&B::Pixel(i,x,y,w,h,false)==B::gripPixel;}}
        bool whole=true;for(int x=0;x<W;++x)whole=whole&&seen[x]==1&&seen[(H-1)*W+x]==1;for(int y=0;y<H;++y)whole=whole&&seen[y*W]==1&&seen[y*W+W-1]==1;
        Check(line&&whole,"square: one line, all the way round, one pixel wide");Check(plain,"rounded: the grips stay invisible");}
    std::printf("%d failed\n",failed);return failed?1:0;}
