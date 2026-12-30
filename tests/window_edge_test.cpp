// The browser window's edge: Windows' own border (src/native-ui.h EdgeOf), and a square window's line (src/resize-border.h).
#include "../src/native-ui.h"
#include "../src/resize-border.h"
#include <cstdio>
static int failed=0,inset=0;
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
    // The old visual style's cut: a window like Fae's, never shown on screen (placed far outside), keeps its whole rectangle.
    WNDCLASSW wc{};wc.lpfnWndProc=[](HWND h,UINT m,WPARAM w,LPARAM l)->LRESULT{if(m==WM_NCCALCSIZE&&w&&inset)InflateRect(&reinterpret_cast<NCCALCSIZE_PARAMS*>(l)->rgrc[0],-inset,-inset);return m==WM_NCCALCSIZE||m==WM_NCPAINT?0:DefWindowProcW(h,m,w,l);};wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"WindowEdgeTest";RegisterClassW(&wc);
    HWND h=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,wc.lpszClassName,L"",WS_POPUP|WS_CAPTION|WS_THICKFRAME|WS_SYSMENU,-20000,-20000,300,200,nullptr,nullptr,wc.hInstance,nullptr);
    ConfigureFullClientFrame(h);DropOldStyle(h);EdgeNatively(h,false);ShowWindow(h,SW_SHOWNOACTIVATE);SetWindowPos(h,nullptr,0,0,320,220,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
    HRGN cut=CreateRectRgn(0,0,0,0);const int kind=GetWindowRgn(h,cut);Check(kind==0/*ERROR: no region*/||(PtInRegion(cut,0,0)&&PtInRegion(cut,319,0)),"no corner cut out of the window");DeleteObject(cut);
    // Maximized: cut to its client, as the old style did; whole again once restored. Hidden, so that nothing shows on screen.
    ShowWindow(h,SW_HIDE);SetWindowLongPtrW(h,GWL_STYLE,GetWindowLongPtrW(h,GWL_STYLE)|WS_MAXIMIZE);inset=8;SetWindowPos(h,nullptr,0,0,336,236,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);CutOverhang(h);
    RECT box{};int cutKind=GetWindowRgnBox(h,&box);Check(IsZoomed(h)&&cutKind==SIMPLEREGION&&box.left==8&&box.top==8&&box.right==328&&box.bottom==228,"maximized: nothing shows outside the client");
    SetWindowLongPtrW(h,GWL_STYLE,GetWindowLongPtrW(h,GWL_STYLE)&~WS_MAXIMIZE);inset=0;SetWindowPos(h,nullptr,0,0,300,200,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);CutOverhang(h);
    Check(GetWindowRgnBox(h,&box)==ERROR,"restored: the window is whole");DestroyWindow(h);
    std::printf("%d failed\n",failed);return failed?1:0;}
